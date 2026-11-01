// The whole file is a developer tool: nothing of it is in a Shipping build (Docs/SECURITY_POLICY.md; Tests/VehicleCore/Test_ShipGate.cpp checks the file names of the spot file and the travel option).
#include "CoreMinimal.h"
#if !UE_BUILD_SHIPPING
#include "UI/HtsDevSpotMenu.h"

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UI/HtsUiStyle.h"
#include "UI/SHtsUiControls.h"
#include "Vehicle/HtsTruckPawn.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"

DEFINE_LOG_CATEGORY_STATIC(LogHtsDevMenu, Log, All);

namespace
{
	TAutoConsoleVariable<int32> CVarHtsDevMenu(TEXT("hts.Dev.Menu"), 1, TEXT("The developer's jump menu (DEV button, F10): 1 shown (the default in non-Shipping builds), 0 hidden (videos)."), ECVF_Default);

	constexpr float DevMenuStatusSeconds = 6.f;   // how long the line under the DEV button stays

	/** The package of the world's level without the editor's play prefix ("" without a world). */
	std::string DevMenuMapOf(const UWorld* World)
	{
		return World ? HtsUiStyle::ToUtf8(UWorld::RemovePIEPrefix(World->GetOutermost()->GetName())) : std::string();
	}

	AHtsTruckPawn* DevMenuTruck(const UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		return PC ? Cast<AHtsTruckPawn>(PC->GetPawn()) : nullptr;
	}
}

DECLARE_DELEGATE_OneParam(FOnHtsDevSpotPick, const FString&);

/** The DEV button, the status line under it and the list of spots (one SHtsButton per spot, the corridor start on top). */
class SHtsDevSpotMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHtsDevSpotMenu) {}
		SLATE_EVENT(FSimpleDelegate, OnToggle)
		SLATE_EVENT(FOnHtsDevSpotPick, OnPick)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		OnPick = InArgs._OnPick;
		SetVisibility(EVisibility::SelfHitTestInvisible);   // only the button and the list take the mouse: the rest of the screen stays the game's
		ChildSlot
		[
			SNew(SBox).Visibility(EVisibility::SelfHitTestInvisible).HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(12.f))
			[
				SNew(SVerticalBox).Visibility(EVisibility::SelfHitTestInvisible)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
				[
					SNew(SHtsButton).Label(TEXT("DEV")).Hint(TEXT("F10")).FontSize(16).OnClicked(InArgs._OnToggle)
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(FMargin(2.f, 4.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Visibility_Lambda([this]() { return Status.IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
					.Text_Lambda([this]() { return FText::FromString(Status); })
					.Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiSemi, 15))
					.ColorAndOpacity_Lambda([this]() { return FSlateColor(bStatusBad ? HtsUiStyle::Red() : HtsUiStyle::Marigold()); })
					.ShadowOffset(FVector2D(1.f, 1.f))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(FMargin(0.f, 6.f, 0.f, 0.f))
				[
					SAssignNew(ListPanel, SBorder)
					.Visibility(EVisibility::Collapsed)
					.BorderImage(HtsUiStyle::Rounded8())
					.BorderBackgroundColor(HtsUiStyle::Veil(0.9f))
					.Padding(FMargin(10.f))
					[
						SNew(SBox).WidthOverride(480.f)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(4.f, 0.f, 4.f, 6.f))
							[
								SNew(STextBlock).Text(FText::FromString(TEXT("Jump to a place (developer)"))).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiBold, 18)).ColorAndOpacity(FSlateColor(HtsUiStyle::Marigold()))
							]
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(SBox).MaxDesiredHeight(560.f)
								[
									SNew(SScrollBox)
									+ SScrollBox::Slot()
									[
										SAssignNew(Rows, SVerticalBox)
									]
								]
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(4.f, 6.f, 4.f, 0.f))
							[
								SNew(STextBlock).Text(FText::FromString(TEXT("Esc or F10 closes. Data/Dev/dev_spots.json"))).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 13)).ColorAndOpacity(FSlateColor(HtsUiStyle::Muted()))
							]
						]
					]
				]
			]
		];
	}

	/** Fills the list for the map the player is on (a spot of another map says which map it opens) and shows it. */
	void ShowList(const HtsUi::DevSpotFile& File, const std::string& CurrentMap, bool bHaveTruck)
	{
		Rows->ClearChildren();
		FirstRow.Reset();
		if (File.Spots.empty())
			Rows->AddSlot().AutoHeight().Padding(FMargin(4.f))[SNew(STextBlock).Text(FText::FromString(TEXT("No spots: Data/Dev/dev_spots.json is missing or broken (see the log)."))).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 16)).ColorAndOpacity(FSlateColor(HtsUiStyle::Red()))];
		for (const HtsUi::DevSpot& S : File.Spots)
		{
			const HtsUi::DevJump J = HtsUi::DevJumpFor(File, S, CurrentMap, bHaveTruck);
			const FString Id = HtsUiStyle::FromUtf8(S.Id);
			FString Hint;
			if (J == HtsUi::DevJump::OpenMap) Hint = TEXT("opens ") + HtsUiStyle::FromUtf8(S.Map);
			else if (J == HtsUi::DevJump::Unavailable) Hint = TEXT("no level for ") + HtsUiStyle::FromUtf8(S.Map);
			TSharedRef<SHtsButton> B = SNew(SHtsButton)
				.Label(HtsUiStyle::FromUtf8(S.Name)).Hint(Hint).FontSize(18).bLocked(J == HtsUi::DevJump::Unavailable)
				.OnClicked(FSimpleDelegate::CreateLambda([this, Id]() { OnPick.ExecuteIfBound(Id); }));
			if (!FirstRow.IsValid()) FirstRow = B;
			Rows->AddSlot().AutoHeight().Padding(FMargin(0.f, 1.f))[B];
		}
		ListPanel->SetVisibility(EVisibility::Visible);
	}

	void HideList() { ListPanel->SetVisibility(EVisibility::Collapsed); }
	bool IsListShown() const { return ListPanel.IsValid() && ListPanel->GetVisibility() == EVisibility::Visible; }
	/** The widget the keyboard starts on when the list opens (the first spot). */
	TSharedRef<SWidget> FocusTarget()
	{
		if (FirstRow.IsValid()) return FirstRow.ToSharedRef();
		return SharedThis(this);
	}
	void SetStatus(const FString& Text, bool bBad) { Status = Text; bStatusBad = bBad; }

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override
	{
		// Esc closes the list (F10 is not handled here: it reaches the game, whose key state the menu reads, so it toggles the same way with the list focused or not)
		if (InKeyEvent.GetKey() == EKeys::Escape && IsListShown()) { OnEscape.ExecuteIfBound(); return FReply::Handled(); }
		return FReply::Unhandled();
	}

	FSimpleDelegate OnEscape;

private:
	FOnHtsDevSpotPick OnPick;
	TSharedPtr<SVerticalBox> Rows;
	TSharedPtr<SBorder> ListPanel;
	TSharedPtr<SWidget> FirstRow;
	FString Status;
	bool bStatusBad = false;
};

/** Keeps the widget in the game viewport of the running world (a new level clears the viewport: it is added again), reads F10 and runs the picks. */
class FHtsDevMenuRunner : public TSharedFromThis<FHtsDevMenuRunner>
{
public:
	void Begin() { TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateSP(this, &FHtsDevMenuRunner::Tick), 0.f); }
	void End()
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
		Detach();
	}

private:
	bool Tick(float Dt)
	{
		UGameViewportClient* VC = GEngine ? GEngine->GameViewport.Get() : nullptr;
		UWorld* World = VC ? VC->GetWorld() : nullptr;
		if (CVarHtsDevMenu.GetValueOnGameThread() == 0 || !World || !World->IsGameWorld()) { Detach(); return true; }
		if (World != ShownIn.Get() || VC != Viewport.Get() || !Widget.IsValid()) { Detach(); Attach(VC, World); }
		if (APlayerController* PC = World->GetFirstPlayerController())
			if (PC->WasInputKeyJustPressed(EKeys::F10)) Toggle();
		// a jump that waited for the ground: say how it ended
		if (bJumpWatched)
		{
			const AHtsTruckPawn* Truck = DevMenuTruck(World);
			if (!Truck) bJumpWatched = false;
			else if (!Truck->IsDevJumpPending())
			{
				bJumpWatched = false;
				const bool bArrived = FVector2D::Distance(FVector2D(Truck->GetActorLocation()), JumpTargetCm) < 500.0;
				SetStatus(bArrived ? TEXT("arrived: ") + JumpName : TEXT("no ground at ") + JumpName + TEXT(" after 30 s: back where it was"), !bArrived);
			}
		}
		if (StatusLeft > 0.f && !bJumpWatched)
		{
			StatusLeft -= Dt;
			if (StatusLeft <= 0.f) Widget->SetStatus(FString(), false);
		}
		return true;
	}

	void Attach(UGameViewportClient* VC, UWorld* World)
	{
		Widget = SNew(SHtsDevSpotMenu)
			.OnToggle(FSimpleDelegate::CreateSP(this, &FHtsDevMenuRunner::Toggle))
			.OnPick(FOnHtsDevSpotPick::CreateSP(this, &FHtsDevMenuRunner::Pick));
		Widget->OnEscape = FSimpleDelegate::CreateSP(this, &FHtsDevMenuRunner::Close);
		VC->AddViewportWidgetContent(Widget.ToSharedRef(), 3000);   // over the front end's root (2000) and the world map (1000)
		Viewport = VC;
		ShownIn = World;
		bCursorWasShown = false;
		bJumpWatched = false;
	}

	void Detach()
	{
		if (Widget.IsValid())
		{
			if (Widget->IsListShown()) Close();
			if (UGameViewportClient* VC = Viewport.Get()) VC->RemoveViewportWidgetContent(Widget.ToSharedRef());
		}
		Widget.Reset();
		Viewport.Reset();
		ShownIn.Reset();
	}

	void Toggle()
	{
		if (!Widget.IsValid()) return;
		if (Widget->IsListShown()) { Close(); return; }
		UWorld* World = ShownIn.Get();
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		Widget->ShowList(HtsDevMenu::LoadSpots(), DevMenuMapOf(World), DevMenuTruck(World) != nullptr);
		if (!PC) return;
		// the mouse is needed for the list: the cursor shows while it is open and the keys it does not use still reach the game (the truck keeps its controls, F10 closes)
		bCursorWasShown = PC->ShouldShowMouseCursor();
		FInputModeGameAndUI Mode;
		Mode.SetWidgetToFocus(Widget->FocusTarget());
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
		PC->SetShowMouseCursor(true);
	}

	void Close()
	{
		if (!Widget.IsValid() || !Widget->IsListShown()) return;
		Widget->HideList();
		UWorld* World = ShownIn.Get();
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (PC && !bCursorWasShown)
		{
			// back to driving as it was (a menu or the pause screen that showed the cursor before keeps it)
			PC->SetShowMouseCursor(false);
			PC->SetInputMode(FInputModeGameOnly());
		}
	}

	void Pick(const FString& Id)
	{
		UWorld* World = ShownIn.Get();
		FString Message;
		const bool bOk = HtsDevMenu::Go(World, Id, Message);
		SetStatus(Message, !bOk);
		if (!bOk) return;
		const AHtsTruckPawn* Truck = DevMenuTruck(World);
		if (Truck && Truck->IsDevJumpPending())
		{
			bJumpWatched = true;
			JumpName = Message;
			const HtsUi::DevSpotFile File = HtsDevMenu::LoadSpots();
			if (const HtsUi::DevSpot* S = HtsUi::FindDevSpot(File, HtsUiStyle::ToUtf8(Id))) { JumpName = HtsUiStyle::FromUtf8(S->Name); JumpTargetCm = FVector2D(S->X * 100.0, S->Y * 100.0); }
		}
		Close();
	}

	void SetStatus(const FString& Text, bool bBad)
	{
		if (Widget.IsValid()) Widget->SetStatus(Text, bBad);
		StatusLeft = DevMenuStatusSeconds;
		UE_LOG(LogHtsDevMenu, Log, TEXT("%s"), *Text);
	}

	FTSTicker::FDelegateHandle TickHandle;
	TSharedPtr<SHtsDevSpotMenu> Widget;
	TWeakObjectPtr<UGameViewportClient> Viewport;
	TWeakObjectPtr<UWorld> ShownIn;
	bool bCursorWasShown = false;
	bool bJumpWatched = false;
	FString JumpName;
	FVector2D JumpTargetCm = FVector2D::ZeroVector;
	float StatusLeft = 0.f;
};

namespace
{
	TSharedPtr<FHtsDevMenuRunner> GHtsDevMenuRunner;
	int32 GHtsDevMenuUsers = 0;

	FString DevMenuJumpWord(HtsUi::DevJump J)
	{
		switch (J)
		{
		case HtsUi::DevJump::Teleport: return TEXT("teleport");
		case HtsUi::DevJump::OpenMap: return TEXT("opens its map");
		default: return TEXT("unavailable (no level for its map)");
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GHtsDevGo(TEXT("hts.Dev.Go"), TEXT("hts.Dev.Go <id>: puts the player truck at a spot of Data/Dev/dev_spots.json (hts.Dev.List shows them); a spot of another map opens that map first (developer tool, not shipped)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() < 1) { UE_LOG(LogHtsDevMenu, Warning, TEXT("hts.Dev.Go <id>: which spot? (hts.Dev.List)")); return; }
			FString Message;
			const bool bOk = HtsDevMenu::Go(World, Args[0], Message);
			UE_LOG(LogHtsDevMenu, Display, TEXT("hts.Dev.Go %s: %s"), *Args[0], *Message);
			if (!bOk) UE_LOG(LogHtsDevMenu, Warning, TEXT("hts.Dev.Go %s failed"), *Args[0]);
		}));

	FAutoConsoleCommandWithWorldAndArgs GHtsDevList(TEXT("hts.Dev.List"), TEXT("hts.Dev.List: the spots of the developer's jump menu (Data/Dev/dev_spots.json) and what a pick of each does here."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			const HtsUi::DevSpotFile File = HtsDevMenu::LoadSpots();
			const std::string Map = DevMenuMapOf(World);
			const bool bTruck = DevMenuTruck(World) != nullptr;
			UE_LOG(LogHtsDevMenu, Display, TEXT("%d dev spots (this map: %s, truck %s):"), static_cast<int32>(File.Spots.size()), *HtsUiStyle::FromUtf8(Map), bTruck ? TEXT("yes") : TEXT("no"));
			for (const HtsUi::DevSpot& S : File.Spots)
				UE_LOG(LogHtsDevMenu, Display, TEXT("  %-20s %-44s %s  %.1f %.1f yaw %.1f  -> %s"), *HtsUiStyle::FromUtf8(S.Id), *HtsUiStyle::FromUtf8(S.Name), *HtsUiStyle::FromUtf8(S.Map), S.X, S.Y, S.YawDeg,
					*DevMenuJumpWord(HtsUi::DevJumpFor(File, S, Map, bTruck)));
		}));
}

namespace HtsDevMenu
{
	void Start()
	{
		if (GHtsDevMenuUsers++ > 0) return;
		GHtsDevMenuRunner = MakeShared<FHtsDevMenuRunner>();
		GHtsDevMenuRunner->Begin();
	}

	void Stop()
	{
		if (GHtsDevMenuUsers <= 0 || --GHtsDevMenuUsers > 0) return;
		if (GHtsDevMenuRunner.IsValid()) GHtsDevMenuRunner->End();
		GHtsDevMenuRunner.Reset();
	}

	HtsUi::DevSpotFile LoadSpots()
	{
		const FString Path = FPaths::ProjectDir() / TEXT("Data/Dev/dev_spots.json");
		TArray<uint8> Bytes;
		std::vector<std::string> Problems;
		HtsUi::DevSpotFile File;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent)) Problems.push_back("cannot read the file");
		else File = HtsUi::DevSpotsFromJson(std::string_view(reinterpret_cast<const char*>(Bytes.GetData()), static_cast<size_t>(Bytes.Num())), Problems);
		for (const std::string& P : Problems) UE_LOG(LogHtsDevMenu, Warning, TEXT("%s: %s"), *Path, *HtsUiStyle::FromUtf8(P));
		return File;
	}

	bool FindSpotForWorld(const UWorld* World, const FString& Id, HtsUi::DevSpot& Out, FString& OutWhy)
	{
		const HtsUi::DevSpotFile File = LoadSpots();
		const HtsUi::DevSpot* S = HtsUi::FindDevSpot(File, HtsUiStyle::ToUtf8(Id));
		if (!S) { OutWhy = FString::Printf(TEXT("no spot \"%s\" in Data/Dev/dev_spots.json"), *Id); return false; }
		if (!HtsUi::DevSameMap(DevMenuMapOf(World), S->Map)) { OutWhy = FString::Printf(TEXT("the spot \"%s\" is on the map %s, not this one"), *Id, *HtsUiStyle::FromUtf8(S->Map)); return false; }
		Out = *S;
		return true;
	}

	bool Go(UWorld* World, const FString& Id, FString& OutMessage)
	{
		const HtsUi::DevSpotFile File = LoadSpots();
		const HtsUi::DevSpot* S = HtsUi::FindDevSpot(File, HtsUiStyle::ToUtf8(Id));
		if (!S) { OutMessage = FString::Printf(TEXT("no spot \"%s\" in Data/Dev/dev_spots.json"), *Id); return false; }
		const FString Name = HtsUiStyle::FromUtf8(S->Name);
		AHtsTruckPawn* Truck = DevMenuTruck(World);
		switch (HtsUi::DevJumpFor(File, *S, DevMenuMapOf(World), Truck != nullptr))
		{
		case HtsUi::DevJump::Teleport:
		{
			FString Why;
			if (!Truck->DevJumpTo(S->X, S->Y, static_cast<float>(S->YawDeg), Why)) { OutMessage = Name + TEXT(": ") + Why; return false; }
			OutMessage = Truck->IsDevJumpPending() ? TEXT("waiting for the ground at ") + Name : TEXT("jumped to ") + Name;
			return true;
		}
		case HtsUi::DevJump::OpenMap:
		{
			if (!World) { OutMessage = TEXT("no world to open a map from"); return false; }
			// the id passed the core's check (letters, digits, _ and -): safe as a level option; the game mode of the new level reads it (AHtsDriveGameMode::ReadSpawn)
			const FString Level = HtsUiStyle::FromUtf8(HtsUi::DevLevelOf(File, S->Map));
			OutMessage = FString::Printf(TEXT("opening %s for %s"), *HtsUiStyle::FromUtf8(S->Map), *Name);
			UGameplayStatics::OpenLevel(World, FName(*Level), true, FString::Printf(TEXT("HtsDevSpot=%s"), *HtsUiStyle::FromUtf8(S->Id)));
			return true;
		}
		default:
			OutMessage = FString::Printf(TEXT("%s: the map %s has no level in Data/Dev/dev_spots.json"), *Name, *HtsUiStyle::FromUtf8(S->Map));
			return false;
		}
	}
}

#endif
