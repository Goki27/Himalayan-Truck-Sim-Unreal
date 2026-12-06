#include "UI/SHtsUiRoot.h"

#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "UI/HtsUiStyle.h"
#include "UI/HtsUiSubsystem.h"
#include "UI/SHtsUiControls.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	bool UiRootIsBackKey(const FKey& K)
	{
		return K == EKeys::Escape || K == EKeys::Gamepad_FaceButton_Right || K == EKeys::Gamepad_Special_Left;
	}

	FLinearColor UiRootKindColour(HtsUi::NoteKind K)
	{
		switch (K)
		{
		case HtsUi::NoteKind::Success: return HtsUiStyle::Leaf();
		case HtsUi::NoteKind::Warning: return HtsUiStyle::Marigold();
		case HtsUi::NoteKind::Alert: return HtsUiStyle::Red();
		default: return HtsUiStyle::Sky();
		}
	}
}

// ------------------------------------------------------------------------------------------------ SHtsScreenBase

void SHtsScreenBase::SetInitialFocus(TSharedPtr<SWidget> Widget)
{
	FocusTarget = Widget;
	FocusTries = 0;
}

void SHtsScreenBase::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// a screen fades in over a fifth of a second (not with "reduce screen motion")
	if (ShownFor < 0.25f && InDeltaTime > 0.f)   // a tick without time (an offscreen picture) leaves the screen as it is
	{
		ShownFor += InDeltaTime;
		const UHtsUiSubsystem* Ui = Host.Get();
		const bool bStill = Ui && Ui->GetSettings().Access.bReduceMotion;
		SetRenderOpacity(bStill ? 1.f : FMath::Clamp(ShownFor / 0.2f, 0.f, 1.f));
	}
	if (FocusTries < 30)
	{
		++FocusTries;
		if (const TSharedPtr<SWidget> Target = FocusTarget.Pin())
		{
			if (Target->HasKeyboardFocus() || Target->HasFocusedDescendants()) FocusTries = 30;
			else if (FocusTries >= 2) FSlateApplication::Get().SetKeyboardFocus(Target, EFocusCause::SetDirectly);
		}
	}
}

FReply SHtsScreenBase::OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	HtsUiStyle::SetUsesGamepad(InKeyEvent.GetKey().IsGamepadKey());
	return FReply::Unhandled();
}

FReply SHtsScreenBase::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (WantsBack() && UiRootIsBackKey(InKeyEvent.GetKey()))
	{
		UHtsUiSubsystem* S = Sys();
		if (S && S->UsesCommonUi()) return FReply::Unhandled();   // the key goes on to the viewport, where CommonUI's action router turns it into the back action of the screen
		if (S) S->Post(HtsUi::FlowEvent::Back);
		return FReply::Handled();
	}
	// The arrows, Tab and the pad move the focus from here, not further up: above the screen the game viewport may take the key first (CommonUI blocks the game's input in a menu, a menu over the paused game
	// keeps it), and then nothing would move.
	const EUINavigation Direction = FSlateApplication::Get().GetNavigationDirectionFromKey(InKeyEvent);
	if (Direction != EUINavigation::Invalid)
		return FReply::Handled().SetNavigation(Direction, InKeyEvent.GetKey().IsGamepadKey() ? ENavigationGenesis::Controller : ENavigationGenesis::Keyboard);
	return FReply::Unhandled();
}

FReply SHtsScreenBase::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FKey Button = MouseEvent.GetEffectingButton();
	if (WantsBack() && (Button == EKeys::RightMouseButton || Button == EKeys::ThumbMouseButton))   // the controls take the left button; right click and the back button of the mouse go back
	{
		HtsUiStyle::SetUsesGamepad(false);
		if (UHtsUiSubsystem* S = Sys()) S->Post(HtsUi::FlowEvent::Back);
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SHtsScreenBase::OnAnalogValueChanged(const FGeometry& MyGeometry, const FAnalogInputEvent& InAnalogInputEvent)
{
	if (FMath::Abs(InAnalogInputEvent.GetAnalogValue()) > 0.4f) HtsUiStyle::SetUsesGamepad(true);
	const EUINavigation Direction = FSlateApplication::Get().GetNavigationDirectionFromAnalog(InAnalogInputEvent);   // the left stick moves the focus, as with the arrows
	if (Direction != EUINavigation::Invalid) return FReply::Handled().SetNavigation(Direction, ENavigationGenesis::Controller);
	return FReply::Unhandled();
}

// ------------------------------------------------------------------------------------------------ SHtsUiRoot

void SHtsUiRoot::Construct(const FArguments& InArgs)
{
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()[ SNew(SBorder).Visibility(EVisibility::HitTestInvisible).BorderImage(HtsUiStyle::White()).Padding(0.f).BorderBackgroundColor_Lambda([this]() { return FSlateColor(FLinearColor(0.f, 0.f, 0.f, CurtainAlpha)); }) ]
		// the boxes are not hit-testable themselves: an empty one over the screen would take every click (the mouse did nothing), only what they hold does
		+ SOverlay::Slot()[ SAssignNew(ScreenBox, SBox).Visibility(EVisibility::SelfHitTestInvisible) ]
		+ SOverlay::Slot()[ SAssignNew(ModalBox, SBox).Visibility(EVisibility::SelfHitTestInvisible) ]
		+ SOverlay::Slot()[ SAssignNew(LoadingBox, SBox).Visibility(EVisibility::SelfHitTestInvisible) ]
		+ SOverlay::Slot()[ SNew(SHtsNotifyStack).Host(InArgs._Host) ]
	];
	SetVisibility(EVisibility::HitTestInvisible);
}

void SHtsUiRoot::RefreshVisibility()
{
	SetVisibility((bHasScreen || bHasModal || bHasLoading) ? EVisibility::Visible : EVisibility::HitTestInvisible);
}

void SHtsUiRoot::SetScreen(TSharedPtr<SWidget> Widget)
{
	ScreenWidget = Widget;
	bHasScreen = Widget.IsValid();
	ScreenBox->SetContent(Widget.IsValid() ? Widget.ToSharedRef() : SNullWidget::NullWidget);
	RefreshVisibility();
}

void SHtsUiRoot::SetModal(TSharedPtr<SWidget> Widget)
{
	bHasModal = Widget.IsValid();
	ModalBox->SetContent(Widget.IsValid() ? Widget.ToSharedRef() : SNullWidget::NullWidget);
	RefreshVisibility();
}

void SHtsUiRoot::SetLoading(TSharedPtr<SWidget> Widget)
{
	bHasLoading = Widget.IsValid();
	LoadingBox->SetContent(Widget.IsValid() ? Widget.ToSharedRef() : SNullWidget::NullWidget);
	RefreshVisibility();
}

// ------------------------------------------------------------------------------------------------ SHtsConfirm

void SHtsConfirm::Construct(const FArguments& InArgs)
{
	Host = InArgs._Host;
	UHtsUiSubsystem* S = Host.Get();
	TSharedPtr<SHtsButton> YesButton, NoButton;
	const TAttribute<FString> Body = InArgs._Body;

	ChildSlot
	[
		SNew(SBorder).BorderImage(HtsUiStyle::White()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Veil(0.74f))).Padding(0.f)
		[
			SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(860.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[ SNew(SHtsBand).Height(14.f) ]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBorder).BorderImage(HtsUiStyle::White()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Panel())).Padding(FMargin(44.f, 34.f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(STextBlock).Text(FText::FromString(InArgs._Title)).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Display, 56)).ColorAndOpacity(FSlateColor(HtsUiStyle::Marigold()))
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 10.f, 0.f, 30.f))
							[
								SNew(STextBlock).Text_Lambda([Body]() { return FText::FromString(Body.Get(FString())); }).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 27)).ColorAndOpacity(FSlateColor(HtsUiStyle::Cream())).AutoWrapText(true)
							]
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(0.f, 0.f, 12.f, 0.f))
								[
									SAssignNew(YesButton, SHtsButton).Label(InArgs._YesLabel).bCentered(true).bDanger(InArgs._bDanger).bPrimary(!InArgs._bDanger)
									.OnClicked(FSimpleDelegate::CreateLambda([this]() { if (UHtsUiSubsystem* Sub = Host.Get()) Sub->Post(HtsUi::FlowEvent::ConfirmYes); }))
								]
								+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(12.f, 0.f, 0.f, 0.f))
								[
									SAssignNew(NoButton, SHtsButton).Label(InArgs._NoLabel).bCentered(true)
									.OnClicked(FSimpleDelegate::CreateLambda([this]() { if (UHtsUiSubsystem* Sub = Host.Get()) Sub->Post(HtsUi::FlowEvent::ConfirmNo); }))
								]
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight()[ SNew(SHtsBand).Height(14.f).bFlip(true) ]
				]
			]
		]
	];
	(void)S;
	// a destructive question starts on "No", the others on "Yes"
	SetInitialFocus(InArgs._bDanger ? StaticCastSharedPtr<SWidget>(NoButton) : StaticCastSharedPtr<SWidget>(YesButton));
}

// ------------------------------------------------------------------------------------------------ SHtsLoading

void SHtsLoading::Construct(const FArguments& InArgs)
{
	Host = InArgs._Host;
	const TWeakObjectPtr<UHtsUiSubsystem> W = Host;
	const auto StageText = [W]() -> FText
	{
		UHtsUiSubsystem* S = W.Get();
		if (!S) return FText::GetEmpty();
		const std::string& Key = S->GetLoading().CurrentStageKey();
		return FText::FromString(Key.empty() ? S->T("common.loading") : S->T(Key.c_str()));
	};
	const auto TipText = [W]() -> FText
	{
		UHtsUiSubsystem* S = W.Get();
		if (!S) return FText::GetEmpty();
		const std::string& Tip = S->GetLoading().CurrentTip();
		return FText::FromString(Tip.empty() ? FString() : S->T(Tip.c_str()));
	};
	const auto ProgressNow = [W]() -> float
	{
		UHtsUiSubsystem* S = W.Get();
		return S ? static_cast<float>(S->GetLoading().Progress()) : 0.f;
	};
	const auto KeyPrompt = [W]() -> FText
	{
		UHtsUiSubsystem* S = W.Get();
		return (S && S->GetLoading().NeedsKey()) ? FText::FromString(S->T("common.press_any_key")) : FText::GetEmpty();
	};
	const auto FailText = [W]() -> FText
	{
		UHtsUiSubsystem* S = W.Get();
		return (S && S->GetLoading().HasFailed()) ? FText::FromString(HtsUiStyle::FromUtf8(S->GetLoading().FailReason())) : FText::GetEmpty();
	};
	UHtsUiSubsystem* S = Host.Get();
	const bool bHindi = S && S->GetLanguage() == HtsUi::Lang::Hi;
	const FString Title = S ? S->T("brand.game") : FString(TEXT("Himalayan Truck Sim"));
	const FString Tagline = S ? S->T("brand.tagline") : FString();
	const FString TipLabel = S ? S->T("loading.tip_label") : FString(TEXT("Tip"));
	(void)bHindi;

	ChildSlot
	[
		SNew(SBorder).BorderImage(HtsUiStyle::White()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Ink())).Padding(0.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ SNew(SHtsBand).Height(22.f) ]
			+ SVerticalBox::Slot().FillHeight(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(1100.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(FText::FromString(Title)).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Display, 104)).ColorAndOpacity(FSlateColor(HtsUiStyle::Marigold()))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 70.f))
					[
						SNew(STextBlock).Text(FText::FromString(Tagline)).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 28)).ColorAndOpacity(FSlateColor(HtsUiStyle::Muted()))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 12.f))
					[
						SNew(STextBlock).Text_Lambda(StageText).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiSemi, 28)).ColorAndOpacity(FSlateColor(HtsUiStyle::Cream()))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHtsBar).Height(14.f).Fraction_Lambda(ProgressNow)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 56.f, 0.f, 0.f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(FMargin(0.f, 0.f, 18.f, 0.f))
						[
							SNew(STextBlock).Text(FText::FromString(TipLabel)).Visibility_Lambda([TipText]() { return TipText().IsEmpty() ? EVisibility::Hidden : EVisibility::Visible; }).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Display, 40)).ColorAndOpacity(FSlateColor(HtsUiStyle::Saffron()))
						]
						+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Top)
						[
							SNew(STextBlock).Text_Lambda(TipText).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 27)).ColorAndOpacity(FSlateColor(HtsUiStyle::Cream())).AutoWrapText(true)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 46.f, 0.f, 0.f))
					[
						SNew(STextBlock).Text_Lambda(FailText).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiSemi, 26)).ColorAndOpacity(FSlateColor(HtsUiStyle::Red())).AutoWrapText(true)
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.f, 0.f, 0.f, 22.f))
			[
				SNew(STextBlock).Text_Lambda(KeyPrompt).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiSemi, 26)).ColorAndOpacity(FSlateColor(HtsUiStyle::Marigold()))
			]
			+ SVerticalBox::Slot().AutoHeight()[ SNew(SHtsBand).Height(22.f).bFlip(true) ]
		]
	];
	SetInitialFocus(SharedThis(this));
}

FReply SHtsLoading::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (UHtsUiSubsystem* S = Sys()) S->GetLoading().PressKey();
	return FReply::Handled();
}

// ------------------------------------------------------------------------------------------------ SHtsNotifyStack

void SHtsNotifyStack::Construct(const FArguments& InArgs)
{
	Host = InArgs._Host;
	ChildSlot
	[
		SNew(SBox).HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, 44.f, 44.f, 0.f))
		[
			SNew(SBox).WidthOverride(520.f)
			[
				SAssignNew(Column, SVerticalBox)
			]
		]
	];
	SetVisibility(EVisibility::HitTestInvisible);
}

void SHtsNotifyStack::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	UHtsUiSubsystem* S = Host.Get();
	if (!S) return;
	const TArray<const HtsUi::Note*> Now = [&]()
	{
		TArray<const HtsUi::Note*> Out;
		for (const HtsUi::Note* N : S->GetNotes().Visible()) Out.Add(N);
		return Out;
	}();
	bool bSame = Now.Num() == ShownIds.Num() && ShownLanguage == HtsUi::LangCode(S->GetLanguage());
	for (int32 I = 0; bSame && I < Now.Num(); ++I) bSame = Now[I]->Id == ShownIds[I] && Now[I]->Count == ShownCounts[I];
	if (!bSame) Rebuild();
}

void SHtsNotifyStack::Rebuild()
{
	UHtsUiSubsystem* S = Host.Get();
	Column->ClearChildren();
	ShownIds.Reset();
	ShownCounts.Reset();
	if (!S) return;
	ShownLanguage = HtsUi::LangCode(S->GetLanguage());
	for (const HtsUi::Note* N : S->GetNotes().Visible())
	{
		ShownIds.Add(N->Id);
		ShownCounts.Add(N->Count);
		TArray<FString> Args;
		for (const std::string& A : N->Spec.Args) Args.Add(HtsUiStyle::FromUtf8(A));
		FString Text = S->TF(N->Spec.Key.c_str(), Args);
		if (N->Count > 1) Text += FString::Printf(TEXT("  x%d"), N->Count);
		Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))
		[
			SNew(SBorder).BorderImage(HtsUiStyle::Rounded8()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Hex(0x121C22, 0.96f))).Padding(0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(8.f, 8.f, 0.f, 8.f))
				[
					SNew(SBox).WidthOverride(6.f)[ SNew(SBorder).BorderImage(HtsUiStyle::Rounded8()).BorderBackgroundColor(FSlateColor(UiRootKindColour(N->Spec.Kind))) ]
				]
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(FMargin(18.f, 14.f, 20.f, 14.f))
				[
					SNew(STextBlock).Text(FText::FromString(Text)).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiSemi, 24)).ColorAndOpacity(FSlateColor(HtsUiStyle::Cream())).AutoWrapText(true)
				]
			]
		];
	}
}
