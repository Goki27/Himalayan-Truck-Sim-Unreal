// Hts.Ui.Flow: the whole front end walked with the real UHtsUiSubsystem (the real flow, the real economy, the real effects and screens; only the map subsystem and the player are not there):
//   main menu -> new career -> loading -> depot -> free driving -> drive
//   depot -> job board -> take job -> preparation -> start -> drive (the job is driving)
//   drive -> pause -> resume, pause -> main menu (with its question), a refused start, a Back at the depot
// Each step checks the screen, the input mode the effect asked for (menu or game) and the economy. The pure state machine is tested by Tests/UiCore; this is the same walk through the engine objects.
#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"
#include "Jobs/HtsEconomySubsystem.h"
#include "UI/HtsUiSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsUiFlowTest, "Hts.Ui.Flow", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHtsUiFlowTest::RunTest(const FString& Parameters)
{
	if (!FSlateApplication::IsInitialized())
	{
		AddWarning(TEXT("no Slate in this run: the flow was not walked"));
		return true;
	}
	static TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
	UHtsUiSubsystem* Ui = NewObject<UHtsUiSubsystem>(Instance.Get());
	Ui->AddToRoot();
	Ui->InitializeForTesting();
	if (!Ui->IsReady()) { AddError(Ui->GetLoadProblem()); Ui->RemoveFromRoot(); return false; }
	UHtsEconomySubsystem* Econ = NewObject<UHtsEconomySubsystem>(Instance.Get());
	Econ->AddToRoot();
	Econ->InitializeForTesting();
	if (!Econ->IsReady()) { AddError(Econ->GetLoadProblem()); Econ->RemoveFromRoot(); Ui->RemoveFromRoot(); return false; }
	Ui->SetEconomyForTesting(Econ);
	Ui->InitializeRootForTesting();
	Ui->AssumeCareerForTesting(true);

	TArray<HtsUi::Cue> Cues;
	Ui->OnUiCue.AddLambda([&Cues](HtsUi::Cue C, HtsUi::Screen) { Cues.Add(C); });

	using E = HtsUi::FlowEvent;
	using S = HtsUi::Screen;
	const auto Go = [&](E Event, S Expect, int32 ExpectMode, const TCHAR* What)
	{
		Ui->RunFlowNow(Event);
		TestEqual(FString::Printf(TEXT("%s: the screen"), What), static_cast<int32>(Ui->CurrentScreen()), static_cast<int32>(Expect));
		if (ExpectMode >= 0) TestEqual(FString::Printf(TEXT("%s: the input mode (0 game, 1 menu)"), What), Ui->LastInputMode(), ExpectMode);
	};

	// the walk of a new player
	Go(E::BootDone, S::MainMenu, 1, TEXT("boot"));
	Go(E::NewCareer, S::ProfileCreate, 1, TEXT("new career"));
	Go(E::ProfileConfirmed, S::WorldMap, -1, TEXT("name confirmed"));
	Econ->BeginCareer(FName(TEXT("almora")), TEXT("Gokul"), 0, 1, false);   // the effect of the loading screen starts the career with the map; here the economy is started directly
	Go(E::StartChosen, S::Loading, 1, TEXT("start town chosen"));
	Go(E::LoadingDone, S::Hub, 1, TEXT("loading done"));

	// free driving: the truck is handed to the player, the game owns the keys
	Go(E::FreeDrive, S::Drive, 0, TEXT("free driving"));
	TestFalse(TEXT("free driving starts no job"), Econ->HasAcceptedJob());
	Go(E::PauseKey, S::Pause, 1, TEXT("pause from free driving"));
	TestTrue(TEXT("the pause menu is shown"), Ui->IsPauseMenuShown());
	Go(E::Resume, S::Drive, 0, TEXT("resume"));
	Go(E::PauseKey, S::Pause, 1, TEXT("pause again"));
	Ui->RunFlowNow(E::ToMenu);
	TestEqual(TEXT("to the menu asks first"), static_cast<int32>(Ui->CurrentScreen()), static_cast<int32>(S::Pause));
	TestEqual(TEXT("the question is the menu one"), static_cast<int32>(Ui->CurrentModal()), static_cast<int32>(HtsUi::Modal::ConfirmMenu));
	Go(E::ConfirmYes, S::MainMenu, 1, TEXT("yes to the menu"));

	// the walk of a job
	Go(E::Continue, S::Loading, 1, TEXT("continue"));
	Go(E::LoadingDone, S::Hub, 1, TEXT("loading done again"));
	Cues.Reset();
	Go(E::StartDrive, S::Hub, -1, TEXT("start without a job is refused"));
	TestTrue(TEXT("a refused start makes the refusal sound"), Cues.Contains(HtsUi::Cue::Refused));
	Go(E::OpenJobBoard, S::JobBoard, 1, TEXT("job board"));
	TestTrue(TEXT("a job on the board can be taken"), Ui->DebugPickFirstJob());
	Go(E::JobAccepted, S::Prep, 1, TEXT("take job"));
	TestTrue(TEXT("the job is accepted by the economy"), Econ->HasAcceptedJob());
	TestTrue(TEXT("taking the job made its sound"), Cues.Contains(HtsUi::Cue::JobTaken));
	Go(E::StartDrive, S::Drive, 0, TEXT("start"));
	TestTrue(TEXT("the job is driving"), Econ->IsDriving());
	Go(E::PauseKey, S::Pause, 1, TEXT("pause in a job"));
	Go(E::Resume, S::Drive, 0, TEXT("resume in a job"));
	TestTrue(TEXT("the job still drives after the pause"), Econ->IsDriving());

	// the arrival: the statement, then the depot
	Go(E::Arrived, S::Delivery, 1, TEXT("arrived"));
	TestFalse(TEXT("the job is closed"), Econ->HasAcceptedJob());
	Go(E::DeliveryContinue, S::Hub, 1, TEXT("statement closed"));

	// Back at the depot asks before leaving; No stays
	Go(E::Back, S::Hub, -1, TEXT("back at the depot"));
	TestEqual(TEXT("it asks"), static_cast<int32>(Ui->CurrentModal()), static_cast<int32>(HtsUi::Modal::ConfirmMenu));
	Go(E::ConfirmNo, S::Hub, -1, TEXT("no"));
	TestEqual(TEXT("the question is gone"), static_cast<int32>(Ui->CurrentModal()), static_cast<int32>(HtsUi::Modal::None));

	TestTrue(TEXT("screens made sounds"), Cues.Contains(HtsUi::Cue::ScreenShown) && Cues.Contains(HtsUi::Cue::Confirmed));

	Ui->OnUiCue.Clear();
	Ui->SetEconomyForTesting(nullptr);
	Econ->RemoveFromRoot();
	Ui->RemoveFromRoot();
	return true;
}

#endif
