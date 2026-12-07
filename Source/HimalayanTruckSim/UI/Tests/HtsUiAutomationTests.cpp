// Automation tests of the front end that need the engine (the plain-C++ core is tested by Tests/UiCore without it):
//   Hts.Ui.Data      the data files load, both languages are complete, the font faces of Hindi and English are found, Hindi text has a width.
//   Hts.Ui.Screens   every screen is built and drawn offscreen (FWidgetRenderer) at 1280x720, 1920x1080, 2560x1080 and 3840x2160, in English and Hindi, at text scale 1.0 and 1.6; the pictures go to claude_temp/out/ui_shots.
// Run in the editor (a real renderer is needed for the pictures): AutomationTestToolset > RunTests "Hts.Ui", or the Session Frontend. The editor lock rule of Docs/Rules/ENGINEERING_RULES.md applies.
#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "UObject/StrongObjectPtr.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RenderingThread.h"
#include "Rendering/SlateRenderer.h"
#include "Slate/WidgetRenderer.h"
#include "Jobs/HtsEconomySubsystem.h"
#include "UI/HtsUiStyle.h"
#include "UI/HtsUiSubsystem.h"
#include "UI/SHtsJobScreens.h"
#include "UI/SHtsMenuScreens.h"
#include "UI/SHtsSettingsScreen.h"
#include "UI/SHtsUiControls.h"
#include "UI/SHtsUiRoot.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SOverlay.h"

namespace
{
	/** The subsystems are made for a game instance (their outer): a bare one stands in for it. */
	UGameInstance* UiTestGameInstance()
	{
		static TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
		return Instance.Get();
	}

	FString UiTestShotFolder()
	{
		return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("../claude_temp/out/ui_shots")));
	}

	/** Draws a widget offscreen at a size like the game does (the DPI scale of the viewport is the height over 1080), saves a PNG and says how many different colours it has (a blank picture has one). */
	bool UiTestRenderPng(const TSharedRef<SWidget>& Screen, FIntPoint Size, const FString& File, int32& OutColours)
	{
		const float Scale = Size.Y / 1080.f;
		// the flat backdrop stands for the live world behind the menu
		const TSharedRef<SWidget> Framed = SNew(SDPIScaler).DPIScale(Scale)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()[ SNew(SBorder).BorderImage(HtsUiStyle::White()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Hex(0x4A5C70))).Padding(0.f) ]
				+ SOverlay::Slot()[ Screen ]
			];
		FWidgetRenderer Renderer(true, true);
		Renderer.DrawWidget(Framed, FVector2D(Size.X, Size.Y));   // the first frame: wrapped text finds its width; the second frame is what the player sees
		UTextureRenderTarget2D* Target = Renderer.DrawWidget(Framed, FVector2D(Size.X, Size.Y));
		if (!Target) return false;
		FlushRenderingCommands();
		FTextureRenderTargetResource* Resource = Target->GameThread_GetRenderTargetResource();
		TArray<FColor> Pixels;
		if (!Resource || !Resource->ReadPixels(Pixels) || Pixels.Num() != Size.X * Size.Y) return false;
		TSet<uint32> Seen;
		for (int32 I = 0; I < Pixels.Num() && Seen.Num() < 4096; I += 7) Seen.Add(Pixels[I].DWColor() | 0xFF000000u);
		OutColours = Seen.Num();
		for (FColor& P : Pixels) P.A = 255;
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Size.X, Size.Y, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
		return FFileHelper::SaveArrayToFile(Png, *File);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsUiDataTest, "Hts.Ui.Data", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHtsUiDataTest::RunTest(const FString& Parameters)
{
	UHtsUiSubsystem* Ui = NewObject<UHtsUiSubsystem>(UiTestGameInstance());
	Ui->AddToRoot();
	Ui->InitializeForTesting();
	TestTrue(TEXT("the UI data loads"), Ui->IsReady());
	if (!Ui->IsReady()) { AddError(Ui->GetLoadProblem()); Ui->RemoveFromRoot(); return false; }
	TestTrue(TEXT("at least 150 texts"), Ui->GetStrings().Size() >= 150);
	TestEqual(TEXT("a flight of the menu camera for each start area"), Ui->GetMenuPathCount(), 3);
	for (const FString& Problem : [&]() { TArray<FString> P; for (const std::string& S : Ui->GetStrings().Problems()) P.Add(HtsUiStyle::FromUtf8(S)); return P; }()) AddError(Problem);

	Ui->EditSettings().Language.Language = HtsUi::Lang::Hi;
	const FString Quit = Ui->T("menu.quit");
	TestTrue(TEXT("Hindi text is Devanagari"), Quit.Len() > 0 && Quit[0] >= 0x0900 && Quit[0] <= 0x097F);
	Ui->EditSettings().Language.Language = HtsUi::Lang::En;
	TestEqual(TEXT("English text"), Ui->T("menu.quit"), FString(TEXT("Quit game")));
	TestEqual(TEXT("a missing key shows itself"), Ui->T("nope.nothing"), FString(TEXT("!nope.nothing!")));
	TestEqual(TEXT("rupees in lakh grouping"), Ui->Rupees(1234567.0), FString(TEXT("Rs 12,34,567")));

	// the fonts: Teko, Rajdhani and the Devanagari face behind them
	TestTrue(TEXT("the imported font faces (Teko, Rajdhani, Noto Sans Devanagari) load"), HtsUiStyle::EnsureFonts());
	if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
	{
		const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		const FVector2f Hindi = Measure->Measure(FString(TEXT("हिमालयन ट्रक")), HtsUiStyle::Font(HtsUiStyle::EFont::UiSemi, 30));
		TestTrue(TEXT("Hindi text has a width with the UI font"), Hindi.X > 60.f);
	}
	Ui->RemoveFromRoot();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsUiScreensTest, "Hts.Ui.Screens", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHtsUiScreensTest::RunTest(const FString& Parameters)
{
	if (!FSlateApplication::IsInitialized() || !FApp::CanEverRender())
	{
		AddWarning(TEXT("no renderer in this run: the screens were not drawn"));
		return true;
	}
	UHtsUiSubsystem* Ui = NewObject<UHtsUiSubsystem>(UiTestGameInstance());
	Ui->AddToRoot();
	Ui->InitializeForTesting();
	if (!Ui->IsReady()) { AddError(Ui->GetLoadProblem()); Ui->RemoveFromRoot(); return false; }
	UHtsEconomySubsystem* Econ = NewObject<UHtsEconomySubsystem>(UiTestGameInstance());
	Econ->AddToRoot();
	Econ->InitializeForTesting();
	if (!Econ->IsReady()) { AddError(Econ->GetLoadProblem()); Econ->RemoveFromRoot(); Ui->RemoveFromRoot(); return false; }
	Ui->SetEconomyForTesting(Econ);
	Econ->BeginCareer(FName(TEXT("almora")), TEXT("Gokul"), 0, 1, false);   // not saved: the test must not touch the career file of the player
	const TWeakObjectPtr<UHtsUiSubsystem> Weak(Ui);
	const FString Root = UiTestShotFolder();

	struct FShot { const TCHAR* Name; TFunction<TSharedRef<SWidget>()> Make; };
	const TArray<FShot> Shots = {
		{ TEXT("main_menu"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsMainMenu).Host(Weak); } },
		{ TEXT("settings_graphics"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsSettings).Host(Weak).Tab(0); } },
		{ TEXT("settings_audio"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsSettings).Host(Weak).Tab(1); } },
		{ TEXT("settings_controls"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsSettings).Host(Weak).Tab(2); } },
		{ TEXT("settings_gameplay"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsSettings).Host(Weak).Tab(3); } },
		{ TEXT("settings_access"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsSettings).Host(Weak).Tab(4); } },
		{ TEXT("settings_language"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsSettings).Host(Weak).Tab(5); } },
		{ TEXT("settings_devices"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsSettings).Host(Weak).Tab(6); } },
		{ TEXT("credits"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsCredits).Host(Weak); } },
		{ TEXT("new_driver"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsProfileCreate).Host(Weak); } },
		{ TEXT("depot"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsHub).Host(Weak); } },
		{ TEXT("pause"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsPauseMenu).Host(Weak); } },
		{ TEXT("loading"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsLoading).Host(Weak); } },
		{ TEXT("confirm_quit"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsConfirm).Host(Weak).Title(Ui->T("confirm.quit_title")).Body(Ui->T("confirm.quit_body")).YesLabel(Ui->T("menu.quit")).NoLabel(Ui->T("common.no")).bDanger(true); } },
	};
	struct FCase { const TCHAR* Folder; FIntPoint Size; HtsUi::Lang Lang; double TextScale; };
	const TArray<FCase> Cases = {
		{ TEXT("en_1080p"), FIntPoint(1920, 1080), HtsUi::Lang::En, 1.0 },
		{ TEXT("hi_1080p"), FIntPoint(1920, 1080), HtsUi::Lang::Hi, 1.0 },
		{ TEXT("en_720p"), FIntPoint(1280, 720), HtsUi::Lang::En, 1.0 },
		{ TEXT("en_4k"), FIntPoint(3840, 2160), HtsUi::Lang::En, 1.0 },
		{ TEXT("en_ultrawide"), FIntPoint(2560, 1080), HtsUi::Lang::En, 1.0 },
		{ TEXT("hi_1080p_text160"), FIntPoint(1920, 1080), HtsUi::Lang::Hi, 1.6 },
	};
	int32 Written = 0;
	for (const FCase& C : Cases)
	{
		Ui->EditSettings().Language.Language = C.Lang;
		Ui->EditSettings().Access.TextScale = C.TextScale;
		HtsUiStyle::SetTextScale(static_cast<float>(C.TextScale));
		for (const FShot& Shot : Shots)
		{
			if (C.Size.X > 1920 && FString(C.Folder) != TEXT("en_ultrawide") && FString(Shot.Name).StartsWith(TEXT("settings_")) && FString(Shot.Name) != TEXT("settings_controls")) continue;   // the 4K pictures of every settings page add nothing
			int32 Colours = 0;
			const FString File = FPaths::Combine(Root, C.Folder, FString(Shot.Name) + TEXT(".png"));
			const bool bOk = UiTestRenderPng(Shot.Make(), C.Size, File, Colours);
			TestTrue(FString::Printf(TEXT("%s / %s is drawn and saved"), C.Folder, Shot.Name), bOk);
			TestTrue(FString::Printf(TEXT("%s / %s is not a blank picture (%d colours)"), C.Folder, Shot.Name, Colours), Colours >= 16);
			if (bOk) ++Written;
		}

		// the working-life screens, in the order of a job: the board, the garage, the job taken, the preparation, the pump, the statement
		const auto Shoot = [&](const TCHAR* Name, const TSharedRef<SWidget>& Widget)
		{
			int32 Colours = 0;
			const bool bOk = UiTestRenderPng(Widget, C.Size, FPaths::Combine(Root, C.Folder, FString(Name) + TEXT(".png")), Colours);
			TestTrue(FString::Printf(TEXT("%s / %s is drawn and saved (%d colours)"), C.Folder, Name, Colours), bOk && Colours >= 16);
			if (bOk) ++Written;
		};
		Econ->BeginCareer(FName(TEXT("almora")), TEXT("Gokul"), 0, 1, false);
		Shoot(TEXT("depot"), SNew(SHtsHub).Host(Weak));
		Shoot(TEXT("job_board"), SNew(SHtsJobBoard).Host(Weak));
		Shoot(TEXT("garage"), SNew(SHtsGarage).Host(Weak));
		Shoot(TEXT("fuel_stop"), SNew(SHtsFuelStop).Host(Weak));
		const std::vector<HtsJobs::Job> Board = Econ->GetBoard();
		TestTrue(TEXT("the board of the first town has jobs"), !Board.empty());
		for (const HtsJobs::Job& Job : Board)
		{
			if (!Econ->WhyNot(Job).empty()) continue;
			Econ->SelectJob(Job.Id);
			break;
		}
		TestTrue(TEXT("a job is taken"), Econ->AcceptSelected());
		Shoot(TEXT("prep"), SNew(SHtsPrep).Host(Weak));
		Shoot(TEXT("depot_with_job"), SNew(SHtsHub).Host(Weak));
		Econ->StartJob();
		Econ->AddFine("speeding", 1.0);
		Econ->SetCargoDamage(0.15);
		Econ->FinishJob(false);
		Shoot(TEXT("delivery"), SNew(SHtsDelivery).Host(Weak));
		Econ->BeginCareer(FName(TEXT("almora")), TEXT("Gokul"), 0, 1, false);
		const std::vector<HtsJobs::Job> Board2 = Econ->GetBoard();
		if (!Board2.empty()) { Econ->SelectJob(Board2.front().Id); Econ->AcceptSelected(); Econ->StartJob(); Econ->FinishJob(true); Shoot(TEXT("delivery_failed"), SNew(SHtsDelivery).Host(Weak)); }
	}
	AddInfo(FString::Printf(TEXT("%d pictures in %s"), Written, *Root));
	HtsUiStyle::SetTextScale(1.f);
	Ui->SetEconomyForTesting(nullptr);
	Econ->RemoveFromRoot();
	Ui->RemoveFromRoot();
	return true;
}

#endif
