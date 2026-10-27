// Hts.Ui.Mouse: the front end answers the mouse. Every screen is shown in the real Slate root, drawn offscreen into a virtual window, and a click is routed the way Slate routes it
// (hit test at the middle of each button, then the bubble path from the widget under the pointer up to the root). A button that lies under an invisible layer fails here, as it does for a player.
// Run in the editor with a renderer (AutomationTestToolset > RunTests "Hts.Ui.Mouse"); without a renderer the test warns and passes nothing.
#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/HittestGrid.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Slate/SceneViewport.h"
#include "Slate/WidgetRenderer.h"
#include "UObject/StrongObjectPtr.h"
#include "Jobs/HtsEconomySubsystem.h"
#include "UI/HtsUiStyle.h"
#include "UI/HtsUiSubsystem.h"
#include "UI/SHtsJobScreens.h"
#include "UI/SHtsMenuScreens.h"
#include "UI/SHtsSettingsScreen.h"
#include "UI/SHtsUiControls.h"
#include "UI/SHtsUiRoot.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SVirtualWindow.h"

namespace
{
	UGameInstance* UiMouseGameInstance()
	{
		static TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
		return Instance.Get();
	}

	void UiMouseCollect(const TSharedRef<SWidget>& W, TArray<TSharedRef<SWidget>>& Out)
	{
		const FName Type = W->GetType();
		if (Type == FName(TEXT("SHtsButton")) || Type == FName(TEXT("SHtsRow"))) Out.Add(W);
		if (FChildren* Kids = W->GetChildren())
			for (int32 I = 0; I < Kids->Num(); ++I) UiMouseCollect(Kids->GetChildAt(I), Out);
	}

	/** One offscreen window with a hit test grid; Show() draws the root twice (wrapped text needs a second frame). */
	struct FUiMouseWindow
	{
		FIntPoint Size;
		TSharedPtr<SVirtualWindow> Window;
		FHittestGrid Grid;
		TStrongObjectPtr<UTextureRenderTarget2D> Target;
		TUniquePtr<FWidgetRenderer> Renderer;

		explicit FUiMouseWindow(FIntPoint InSize) : Size(InSize)
		{
			Window = SNew(SVirtualWindow).Size(FVector2D(Size));
			Target.Reset(NewObject<UTextureRenderTarget2D>());
			Target->InitCustomFormat(Size.X, Size.Y, PF_B8G8R8A8, false);
			Renderer = MakeUnique<FWidgetRenderer>(true, true);
		}

		void Show(const TSharedRef<SWidget>& Content)
		{
			Window->SetContent(Content);
			Window->Resize(FVector2D(Size));
			for (int32 Frame = 0; Frame < 3; ++Frame) Renderer->DrawWindow(Target.Get(), Grid, Window.ToSharedRef(), 1.f, FVector2D(Size), 0.f);
		}

		TArray<FWidgetAndPointer> PathAt(const FVector2f& P) { return Grid.GetBubblePath(FVector2D(P), 0.f, false); }

		/** The click as Slate routes it: the widget under the pointer first, then its parents, until one handles the press (and the release). Returns true when a handler took the press. */
		bool Click(const FVector2f& P, const FKey& Button = EKeys::LeftMouseButton)
		{
			const TArray<FWidgetAndPointer> Path = PathAt(P);
			const FPointerEvent Down(0, 0, P, P, TSet<FKey>({ Button }), Button, 0.f, FModifierKeysState());
			const FPointerEvent Up(0, 0, P, P, TSet<FKey>(), Button, 0.f, FModifierKeysState());
			bool bTaken = false;
			for (int32 I = Path.Num() - 1; I >= 0 && !bTaken; --I) bTaken = Path[I].Widget->OnMouseButtonDown(Path[I].Geometry, Down).IsEventHandled();
			for (int32 I = Path.Num() - 1; I >= 0; --I) if (Path[I].Widget->OnMouseButtonUp(Path[I].Geometry, Up).IsEventHandled()) break;
			return bTaken;
		}
	};

	FVector2f UiMouseCentre(const TSharedRef<SWidget>& W)
	{
		return FVector2f(W->GetCachedGeometry().GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f)));
	}

	/** A control inside a scroll box and out of its window is scrolled away: nobody can click it (the wheel brings it in). */
	bool UiMouseScrolledAway(const TSharedRef<SWidget>& W, const FVector2f& P)
	{
		for (TSharedPtr<SWidget> Up = W->GetParentWidget(); Up.IsValid(); Up = Up->GetParentWidget())
		{
			if (Up->GetType() != FName(TEXT("SScrollBox"))) continue;
			const FGeometry G = Up->GetCachedGeometry();
			const FVector2f Min = FVector2f(G.GetAbsolutePosition()), Max = Min + FVector2f(G.GetAbsoluteSize());
			if (P.X < Min.X || P.Y < Min.Y || P.X >= Max.X || P.Y >= Max.Y) return true;
		}
		return false;
	}

	bool UiMouseIsUnder(const TArray<FWidgetAndPointer>& Path, const TSharedRef<SWidget>& W)
	{
		for (const FWidgetAndPointer& P : Path) if (P.Widget == W) return true;
		return false;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsUiMouseTest, "Hts.Ui.Mouse", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHtsUiMouseTest::RunTest(const FString& Parameters)
{
	if (!FSlateApplication::IsInitialized() || !FApp::CanEverRender())
	{
		AddWarning(TEXT("no renderer in this run: the mouse was not tried"));
		return true;
	}
	UHtsUiSubsystem* Ui = NewObject<UHtsUiSubsystem>(UiMouseGameInstance());
	Ui->AddToRoot();
	Ui->InitializeForTesting();
	if (!Ui->IsReady()) { AddError(Ui->GetLoadProblem()); Ui->RemoveFromRoot(); return false; }
	UHtsEconomySubsystem* Econ = NewObject<UHtsEconomySubsystem>(UiMouseGameInstance());
	Econ->AddToRoot();
	Econ->InitializeForTesting();
	Ui->SetEconomyForTesting(Econ);
	Econ->BeginCareer(FName(TEXT("almora")), TEXT("Gokul"), 0, 1, false);
	Ui->InitializeRootForTesting();
	const TSharedPtr<SHtsUiRoot> Root = Ui->GetRootForTesting();
	const TWeakObjectPtr<UHtsUiSubsystem> Weak(Ui);

	// a job taken, so that the preparation screen has its card
	for (const HtsJobs::Job& Job : Econ->GetBoard())
	{
		if (!Econ->WhyNot(Job).empty()) continue;
		Econ->SelectJob(Job.Id);
		break;
	}
	Econ->AcceptSelected();

	struct FScreen { const TCHAR* Name; TFunction<TSharedRef<SWidget>()> Make; };
	const TArray<FScreen> Screens = {
		{ TEXT("main_menu"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsMainMenu).Host(Weak); } },
		{ TEXT("new_driver"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsProfileCreate).Host(Weak); } },
		{ TEXT("depot"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsHub).Host(Weak); } },
		{ TEXT("job_board"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsJobBoard).Host(Weak); } },
		{ TEXT("prep"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsPrep).Host(Weak); } },
		{ TEXT("garage"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsGarage).Host(Weak); } },
		{ TEXT("pause"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsPauseMenu).Host(Weak); } },
		{ TEXT("credits"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsCredits).Host(Weak); } },
		{ TEXT("settings_graphics"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsSettings).Host(Weak).Tab(0); } },
		{ TEXT("settings_controls"), [&]() -> TSharedRef<SWidget> { return SNew(SHtsSettings).Host(Weak).Tab(2); } },
	};

	FUiMouseWindow Win(FIntPoint(1920, 1080));
	int32 Tried = 0;
	for (const FScreen& S : Screens)
	{
		Root->SetModal(nullptr);
		Root->SetLoading(nullptr);
		Root->SetScreen(S.Make());
		Win.Show(Root.ToSharedRef());
		TArray<TSharedRef<SWidget>> Controls;
		UiMouseCollect(Root.ToSharedRef(), Controls);
		TestTrue(FString::Printf(TEXT("%s has buttons or rows"), S.Name), Controls.Num() > 0);
		int32 Reached = 0, Inside = 0;
		for (const TSharedRef<SWidget>& C : Controls)
		{
			const FVector2f P = UiMouseCentre(C);
			if (P.X < 0.f || P.Y < 0.f || P.X >= Win.Size.X || P.Y >= Win.Size.Y || UiMouseScrolledAway(C, P)) continue;   // scrolled out of the window or of its scroll box
			++Inside;
			const TArray<FWidgetAndPointer> Path = Win.PathAt(P);
			if (UiMouseIsUnder(Path, C)) ++Reached;
			else if (Path.Num() > 0) AddInfo(FString::Printf(TEXT("%s: the control at (%.0f, %.0f) is covered by %s"), S.Name, P.X, P.Y, *Path.Last().Widget->GetType().ToString()));
		}
		++Tried;
		TestTrue(FString::Printf(TEXT("%s: at least one control is on the screen"), S.Name), Inside > 0);
		TestEqual(FString::Printf(TEXT("%s: every control on the screen is reached by the mouse (%d of %d)"), S.Name, Reached, Inside), Reached, Inside);
	}

	// the click itself: "Free driving" of the depot posts its flow event, and a click on a locked or empty spot posts nothing
	Root->SetScreen(SNew(SHtsHub).Host(Weak));
	Win.Show(Root.ToSharedRef());
	TArray<TSharedRef<SWidget>> Controls;
	UiMouseCollect(Root.ToSharedRef(), Controls);
	TSharedPtr<SHtsButton> FreeDrive;
	for (const TSharedRef<SWidget>& C : Controls)
		if (C->GetType() == FName(TEXT("SHtsButton")) && StaticCastSharedRef<SHtsButton>(C)->GetLabel() == Ui->T("hub.free_drive")) FreeDrive = StaticCastSharedRef<SHtsButton>(C);
	if (TestTrue(TEXT("the depot has a Free driving button"), FreeDrive.IsValid()))
	{
		const int32 Before = Ui->QueuedEventCount();
		TestTrue(TEXT("the click on Free driving is taken"), Win.Click(UiMouseCentre(FreeDrive.ToSharedRef())));
		TestEqual(TEXT("the click on Free driving queued one event"), Ui->QueuedEventCount(), Before + 1);
	}
	const int32 Before = Ui->QueuedEventCount();
	Win.Click(FVector2f(3.f, 3.f));   // the corner: nothing there
	TestEqual(TEXT("a click on empty space queues nothing"), Ui->QueuedEventCount(), Before);

	// the right button and the thumb button go back
	Root->SetScreen(SNew(SHtsCredits).Host(Weak));
	Win.Show(Root.ToSharedRef());
	const int32 BeforeBack = Ui->QueuedEventCount();
	Win.Click(FVector2f(960.f, 540.f), EKeys::RightMouseButton);
	TestEqual(TEXT("the right mouse button queues Back"), Ui->QueuedEventCount(), BeforeBack + 1);
	Win.Click(FVector2f(960.f, 540.f), EKeys::ThumbMouseButton);
	TestEqual(TEXT("the mouse back button queues Back"), Ui->QueuedEventCount(), BeforeBack + 2);

	// the mechanism of the dead mouse of 27 Oct: an empty box that is Visible and lies over a button takes the click (the root once had three of them); a box that is not hit-testable itself does not
	for (const EVisibility Over : { EVisibility::Visible, EVisibility::SelfHitTestInvisible })
	{
		TSharedPtr<SHtsButton> Under;
		Win.Show(SNew(SOverlay)
			+ SOverlay::Slot()[ SAssignNew(Under, SHtsButton).Label(TEXT("Under")) ]
			+ SOverlay::Slot()[ SNew(SBox).Visibility(Over) ]);
		const bool bReached = UiMouseIsUnder(Win.PathAt(UiMouseCentre(Under.ToSharedRef())), Under.ToSharedRef());
		TestEqual(Over == EVisibility::Visible ? TEXT("an empty visible box over a button takes the click") : TEXT("an empty box that is not hit-testable lets the click through"), bReached, Over != EVisibility::Visible);
	}

	AddInfo(FString::Printf(TEXT("%d screens tried"), Tried));
	Ui->SetEconomyForTesting(nullptr);
	Econ->RemoveFromRoot();
	Ui->RemoveFromRoot();
	return true;
}

#endif
