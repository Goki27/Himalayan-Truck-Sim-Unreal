#include "UI/SHtsMenuScreens.h"

#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Misc/App.h"
#include "GeneralProjectSettings.h"
#include "Jobs/HtsEconomySubsystem.h"
#include "UI/Core/HtsUiStrings.h"
#include "UI/HtsUiArt.h"
#include "UI/HtsUiStyle.h"
#include "UI/HtsUiSubsystem.h"
#include "UI/SHtsUiControls.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	/** The left panel that melts into the world, the two bands and the content placed on the panel. */
	TSharedRef<SWidget> UiMenuFrame(const TSharedRef<SWidget>& Content, float PanelWidth)
	{
		return SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SBorder).BorderImage(HtsUiStyle::White()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Veil(0.20f))).Padding(0.f)
			]
			+ SOverlay::Slot().HAlign(HAlign_Left)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(PanelWidth)
					[
						SNew(SBorder).BorderImage(HtsUiStyle::White()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Veil(0.90f))).Padding(0.f)
					]
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SBox).WidthOverride(260.f)
					[
						SNew(SHtsFade).Colour(HtsUiStyle::Veil(0.90f))
					]
				]
			]
			+ SOverlay::Slot().HAlign(HAlign_Left)
			[
				SNew(SBox).WidthOverride(PanelWidth).Padding(FMargin(84.f, 68.f, 56.f, 52.f))
				[
					Content
				]
			]
			+ SOverlay::Slot().VAlign(VAlign_Top)
			[
				SNew(SHtsBand).Height(18.f)
			]
			+ SOverlay::Slot().VAlign(VAlign_Bottom)
			[
				SNew(SHtsBand).Height(18.f).bFlip(true)
			];
	}

	FSimpleDelegate UiMenuPost(const TWeakObjectPtr<UHtsUiSubsystem>& W, HtsUi::FlowEvent E)
	{
		return FSimpleDelegate::CreateLambda([W, E]()
		{
			if (UHtsUiSubsystem* S = W.Get()) S->Post(E);
		});
	}

	TSharedRef<SWidget> UiMenuHints(UHtsUiSubsystem* S, bool bBack)
	{
		TArray<FHtsHint> Hints;
		Hints.Add({ TEXT("Up Down"), TEXT("D-pad"), S->T("hint.move") });
		Hints.Add({ TEXT("Enter"), TEXT("A"), S->T("hint.select") });
		if (bBack) Hints.Add({ TEXT("Esc"), TEXT("B"), S->T("hint.back") });
		return SNew(SHtsHintBar).Hints(Hints);
	}

	TSharedRef<SWidget> UiMenuTitle(UHtsUiSubsystem* S, const FString& Text, int32 Size)
	{
		return SNew(STextBlock).Text(FText::FromString(Text)).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Display, Size)).ColorAndOpacity(FSlateColor(HtsUiStyle::Marigold())).AutoWrapText(true).LineHeightPercentage(0.82f);
	}

	TSharedRef<SHtsButton> UiMenuButton(const TWeakObjectPtr<UHtsUiSubsystem>& W, const FString& Label, HtsUi::FlowEvent E, bool bPrimary = false, bool bDanger = false, bool bLocked = false, const FString& Hint = FString())
	{
		return SNew(SHtsButton).Label(Label).Hint(Hint).bPrimary(bPrimary).bDanger(bDanger).bLocked(bLocked).OnClicked(UiMenuPost(W, E));
	}
}

// ------------------------------------------------------------------------------------------------ main menu

void SHtsMainMenu::Construct(const FArguments& InArgs)
{
	Host = InArgs._Host;
	UHtsUiSubsystem* S = Host.Get();
	if (!S) return;
	const TWeakObjectPtr<UHtsUiSubsystem> W = Host;
	const HtsUi::FlowContext Context = S->BuildContext();
	const bool bHindi = S->GetLanguage() == HtsUi::Lang::Hi;
	const HtsUi::Lang Other = bHindi ? HtsUi::Lang::En : HtsUi::Lang::Hi;
	const FString SecondTitle = HtsUiStyle::FromUtf8(S->GetStrings().Get("brand.game", Other));

	TSharedPtr<SHtsButton> ContinueButton = UiMenuButton(W, S->T("menu.continue"), HtsUi::FlowEvent::Continue, false, false, !Context.bHasSave, Context.bHasSave ? S->ProfileHint() : S->T("menu.no_save"));
	TSharedPtr<SHtsButton> NewButton = UiMenuButton(W, S->T("menu.new_career"), HtsUi::FlowEvent::NewCareer);

	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);
	// the title: the painted logo of the key art; the plain words only when the picture file is missing
	if (const FSlateBrush* Logo = HtsUiArt::TitleLogo())
	{
		Column->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(FMargin(0.f, 0.f, 0.f, 10.f))
		[
			SNew(SBox).WidthOverride(500.f).HeightOverride(500.f * 308.f / 568.f)[ SNew(SImage).Image(Logo) ]
		];
	}
	else
	{
		Column->AddSlot().AutoHeight()[ SNew(STextBlock).Text(FText::FromString(S->T("brand.studio"))).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Display, 38)).ColorAndOpacity(FSlateColor(HtsUiStyle::Saffron())) ];
		Column->AddSlot().AutoHeight()[ UiMenuTitle(S, S->T("brand.game"), bHindi ? 80 : 84) ];
		Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))[ SNew(STextBlock).Text(FText::FromString(SecondTitle)).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Display, 46)).ColorAndOpacity(FSlateColor(HtsUiStyle::Cream())).AutoWrapText(true) ];
	}
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))
	[
		SNew(STextBlock).Text(FText::FromString(S->T("brand.tagline"))).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 25)).ColorAndOpacity(FSlateColor(HtsUiStyle::Cream())).ShadowOffset(FVector2D(1.f, 1.f)).ShadowColorAndOpacity(HtsUiStyle::Ink()).AutoWrapText(true)
	];
	Column->AddSlot().FillHeight(1.f)[ SNullWidget::NullWidget ];
	// the buttons sit on a thin painted rule, as in the concept art: a marigold line with a diamond at each end
	TSharedRef<SVerticalBox> Buttons = SNew(SVerticalBox);
	Buttons->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))[ ContinueButton.ToSharedRef() ];
	Buttons->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))[ NewButton.ToSharedRef() ];
	Buttons->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))[ UiMenuButton(W, S->T("menu.load_career"), HtsUi::FlowEvent::LoadCareer, false, false, !Context.bHasSave) ];
	Buttons->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))[ UiMenuButton(W, S->T("menu.settings"), HtsUi::FlowEvent::OpenSettings) ];
	Buttons->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))[ UiMenuButton(W, S->T("menu.credits"), HtsUi::FlowEvent::OpenCredits) ];
	Buttons->AddSlot().AutoHeight()[ UiMenuButton(W, S->T("menu.quit"), HtsUi::FlowEvent::Quit, false, true) ];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 22.f))
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.f, 6.f, 22.f, 6.f))
		[
			SNew(SBox).WidthOverride(4.f)[ SNew(SBorder).BorderImage(HtsUiStyle::White()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Hex(0xE8A317, 0.75f))) ]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f)[ Buttons ]
	];
	Column->AddSlot().AutoHeight()[ UiMenuHints(S, false) ];

	const FSlateBrush* KeyArt = HtsUiArt::MenuKeyArt();
	ChildSlot
	[
		SNew(SOverlay)
		// the key art fills the screen (the sides are cropped, never stretched); without the file the 3D world behind shows through the same veil as before
		+ SOverlay::Slot()[ SNew(SScaleBox).Stretch(EStretch::ScaleToFill)[ SNew(SImage).Image(KeyArt) ] ]
		+ SOverlay::Slot()[ SNew(SBorder).BorderImage(HtsUiStyle::White()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Veil(KeyArt ? 0.0f : 0.20f))).Padding(0.f) ]
		+ SOverlay::Slot().HAlign(HAlign_Left)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(640.f)[ SNew(SBorder).BorderImage(HtsUiStyle::White()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Veil(0.90f))).Padding(0.f) ] ]
			+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(360.f)[ SNew(SHtsFade).Colour(HtsUiStyle::Veil(0.90f)) ] ]
		]
		+ SOverlay::Slot().HAlign(HAlign_Left)[ SNew(SBox).WidthOverride(640.f).Padding(FMargin(72.f, 44.f, 40.f, 40.f))[ Column ] ]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 40.f, 34.f))
		[
			SNew(SBox).WidthOverride(760.f).HAlign(HAlign_Right)
			[
				SNew(SBorder).BorderImage(HtsUiStyle::Rounded8()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Veil(0.62f))).Padding(FMargin(16.f, 10.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
					[
						SNew(STextBlock).Text(FText::FromString(S->TF("menu.version", { GetDefault<UGeneralProjectSettings>()->ProjectVersion }))).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiSemi, 22)).ColorAndOpacity(FSlateColor(HtsUiStyle::Cream()))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(FText::FromString(S->T("brand.legal"))).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 20)).ColorAndOpacity(FSlateColor(HtsUiStyle::Cream())).AutoWrapText(true).Justification(ETextJustify::Right)
					]
				]
			]
		]
	];
	SetInitialFocus(Context.bHasSave ? StaticCastSharedPtr<SWidget>(ContinueButton) : StaticCastSharedPtr<SWidget>(NewButton));
}

// ------------------------------------------------------------------------------------------------ the depot (hub)

void SHtsHub::Construct(const FArguments& InArgs)
{
	Host = InArgs._Host;
	UHtsUiSubsystem* S = Host.Get();
	if (!S) return;
	const TWeakObjectPtr<UHtsUiSubsystem> W = Host;
	const UHtsEconomySubsystem* Econ = S->GetEconomy();
	const bool bEcon = Econ && Econ->HasCareer();
	const bool bJob = bEcon && Econ->HasAcceptedJob();
	TSharedPtr<SHtsButton> DriveButton = bJob ? UiMenuButton(W, S->T("hub.start_job"), HtsUi::FlowEvent::StartDrive, true) : (bEcon ? UiMenuButton(W, S->T("hub.job_board"), HtsUi::FlowEvent::OpenJobBoard, true) : UiMenuButton(W, S->T("hub.free_drive"), HtsUi::FlowEvent::FreeDrive, true));

	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);
	Column->AddSlot().AutoHeight()
	[
		SNew(STextBlock).Text(FText::FromString(S->T("brand.studio"))).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Display, 34)).ColorAndOpacity(FSlateColor(HtsUiStyle::Saffron()))
	];
	const FString Subtitle = bJob ? S->TF("hub.job_taken", { S->CargoName(Econ->GetCareer().Active.Spec.CargoId), S->PlaceName(Econ->GetCareer().Active.Spec.To) }) : S->T("hub.subtitle");
	Column->AddSlot().AutoHeight()[ UiMenuTitle(S, S->T("hub.title"), 80) ];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
	[
		SNew(STextBlock).Text(FText::FromString(S->ProfileHint())).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiBold, 26)).ColorAndOpacity(FSlateColor(HtsUiStyle::Cream())).AutoWrapText(true)
	];
	Column->AddSlot().AutoHeight()
	[
		SNew(STextBlock).Text(FText::FromString(Subtitle)).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 26)).ColorAndOpacity(FSlateColor(HtsUiStyle::Muted())).AutoWrapText(true)
	];
	Column->AddSlot().FillHeight(1.f)[ SNullWidget::NullWidget ];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))[ DriveButton.ToSharedRef() ];
	if (bEcon)
	{
		if (bJob) Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))[ UiMenuButton(W, S->T("hub.job_board"), HtsUi::FlowEvent::OpenJobBoard) ];
		Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))[ UiMenuButton(W, S->T("hub.company"), HtsUi::FlowEvent::OpenGarage) ];
		if (!Econ->PumpPlaceId().empty()) Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))[ UiMenuButton(W, S->T("hub.fuel"), HtsUi::FlowEvent::OpenFuel) ];
	}
#if !UE_BUILD_SHIPPING
	if (bEcon) Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))[ UiMenuButton(W, S->T("hub.free_drive"), HtsUi::FlowEvent::FreeDrive) ];
#endif
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))[ UiMenuButton(W, S->T("hub.map"), HtsUi::FlowEvent::OpenMap) ];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))[ UiMenuButton(W, S->T("menu.settings"), HtsUi::FlowEvent::OpenSettings) ];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))[ UiMenuButton(W, S->T("hub.back_menu"), HtsUi::FlowEvent::Back) ];
	Column->AddSlot().AutoHeight()[ UiMenuHints(S, true) ];

	ChildSlot[ UiMenuFrame(Column, 760.f) ];
	SetInitialFocus(DriveButton);
}

// ------------------------------------------------------------------------------------------------ new driver

void SHtsProfileCreate::Construct(const FArguments& InArgs)
{
	Host = InArgs._Host;
	UHtsUiSubsystem* S = Host.Get();
	if (!S) return;
	const TWeakObjectPtr<UHtsUiSubsystem> W = Host;
	static const char* const Companies[3] = { "company.kumaon", "company.deodar", "company.kosi" };
	static const char* const Economies[3] = { "settings.gameplay.economy.relaxed", "settings.gameplay.economy.normal", "settings.gameplay.economy.hard" };

	const FSlateFontInfo FieldFont = HtsUiStyle::Font(HtsUiStyle::EFont::UiBold, 30);
	TSharedPtr<SHtsRow> CompanyRow, EconomyRow;
	TSharedPtr<SHtsButton> ConfirmButton;

	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);
	Column->AddSlot().AutoHeight()[ UiMenuTitle(S, S->T("profile.new_title"), 100) ];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 18.f, 0.f, 6.f))
	[
		SNew(STextBlock).Text(FText::FromString(S->T("profile.name"))).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiSemi, 24)).ColorAndOpacity(FSlateColor(HtsUiStyle::Muted()))
	];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
	[
		SNew(SBorder).BorderImage(HtsUiStyle::Rounded8()).BorderBackgroundColor(FSlateColor(HtsUiStyle::PanelRaised())).Padding(FMargin(22.f, 10.f))
		[
			SAssignNew(NameBox, SEditableText)
			.Text(FText::FromString(S->DraftName))
			.HintText(FText::FromString(S->T("profile.name_placeholder")))
			.Font(FieldFont)
			.ColorAndOpacity(FSlateColor(HtsUiStyle::Cream()))
			.SelectAllTextWhenFocused(false)
			.OnTextChanged_Lambda([W, this](const FText& NewText)
			{
				UHtsUiSubsystem* Sub = W.Get();
				if (!Sub) return;
				const FString Typed = NewText.ToString();
				const FString Clean = HtsUiStyle::FromUtf8(HtsUi::CleanPlayerText(HtsUiStyle::ToUtf8(Typed), 24));
				// the name is at most 24 letters; a control character or a longer text is cut at once
				if (Clean != Typed.TrimStart() && NameBox.IsValid()) { NameBox->SetText(FText::FromString(Clean)); }
				Sub->DraftName = Clean;
			})
			.OnTextCommitted_Lambda([W](const FText&, ETextCommit::Type Reason)
			{
				if (Reason == ETextCommit::OnEnter) if (UHtsUiSubsystem* Sub = W.Get()) Sub->Post(HtsUi::FlowEvent::ProfileConfirmed);
			})
		]
	];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 18.f))
	[
		SNew(STextBlock).Text(FText::FromString(S->TF("profile.name_hint", { FString::FromInt(24) }))).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 21)).ColorAndOpacity(FSlateColor(HtsUiStyle::Muted()))
	];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
	[
		SAssignNew(CompanyRow, SHtsRow).Kind(EHtsRowKind::Choice).Label(S->T("profile.company")).bNarrowLabel(true)
		.Value_Lambda([W]() { UHtsUiSubsystem* Sub = W.Get(); return Sub ? Sub->T(Companies[FMath::Clamp(Sub->DraftCompany, 0, 2)]) : FString(); })
		.OnStep_Lambda([W](int32 Dir) { if (UHtsUiSubsystem* Sub = W.Get()) Sub->DraftCompany = (Sub->DraftCompany + Dir + 3) % 3; })
	];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
	[
		SAssignNew(EconomyRow, SHtsRow).Kind(EHtsRowKind::Choice).Label(S->T("profile.difficulty")).bNarrowLabel(true)
		.Value_Lambda([W]() { UHtsUiSubsystem* Sub = W.Get(); return Sub ? Sub->T(Economies[FMath::Clamp(Sub->DraftEconomy, 0, 2)]) : FString(); })
		.OnStep_Lambda([W](int32 Dir) { if (UHtsUiSubsystem* Sub = W.Get()) Sub->DraftEconomy = (Sub->DraftEconomy + Dir + 3) % 3; })
	];
	Column->AddSlot().AutoHeight()
	[
		SNew(STextBlock).Text(FText::FromString(S->T("profile.economy_hint"))).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 21)).ColorAndOpacity(FSlateColor(HtsUiStyle::Muted())).AutoWrapText(true)
	];
	Column->AddSlot().FillHeight(1.f)[ SNullWidget::NullWidget ];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))[ SAssignNew(ConfirmButton, SHtsButton).Label(S->T("profile.confirm")).bPrimary(true).OnClicked(UiMenuPost(W, HtsUi::FlowEvent::ProfileConfirmed)) ];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 26.f))[ UiMenuButton(W, S->T("common.back"), HtsUi::FlowEvent::Back) ];
	Column->AddSlot().AutoHeight()[ UiMenuHints(S, true) ];

	ChildSlot[ UiMenuFrame(Column, 960.f) ];
	SetInitialFocus(NameBox);
}

FReply SHtsProfileCreate::OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	SHtsScreenBase::OnPreviewKeyDown(MyGeometry, InKeyEvent);
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right)
	{
		if (UHtsUiSubsystem* S = Sys()) S->Post(HtsUi::FlowEvent::Back);
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

// ------------------------------------------------------------------------------------------------ credits

void SHtsCredits::Construct(const FArguments& InArgs)
{
	Host = InArgs._Host;
	UHtsUiSubsystem* S = Host.Get();
	if (!S) return;
	const TWeakObjectPtr<UHtsUiSubsystem> W = Host;
	TSharedRef<SScrollBox> Lines = SNew(SScrollBox);
	for (const char* Key : { "credits.studio", "credits.osm", "credits.srtm", "credits.natural_earth", "credits.fonts", "credits.kenney", "credits.gear_sound", "credits.licences" })
	{
		Lines->AddSlot().Padding(FMargin(0.f, 0.f, 0.f, 22.f))
		[
			SNew(STextBlock).Text(FText::FromString(S->T(Key))).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 28)).ColorAndOpacity(FSlateColor(HtsUiStyle::Cream())).AutoWrapText(true)
		];
	}
	TSharedPtr<SHtsButton> BackButton = UiMenuButton(W, S->T("common.back"), HtsUi::FlowEvent::Back, true);
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()[ SNew(SBorder).BorderImage(HtsUiStyle::White()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Veil(0.93f))).Padding(0.f) ]
		+ SOverlay::Slot().HAlign(HAlign_Center)
		[
			SNew(SBox).WidthOverride(1200.f).Padding(FMargin(0.f, 90.f, 0.f, 70.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 30.f))[ UiMenuTitle(S, S->T("credits.title"), 96) ]
				+ SVerticalBox::Slot().FillHeight(1.f)[ Lines ]
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 20.f, 0.f, 0.f))[ SNew(SBox).WidthOverride(420.f)[ BackButton.ToSharedRef() ] ]
			]
		]
		+ SOverlay::Slot().VAlign(VAlign_Top)[ SNew(SHtsBand).Height(18.f) ]
		+ SOverlay::Slot().VAlign(VAlign_Bottom)[ SNew(SHtsBand).Height(18.f).bFlip(true) ]
	];
	SetInitialFocus(BackButton);
}

// ------------------------------------------------------------------------------------------------ pause menu

void SHtsPauseMenu::Construct(const FArguments& InArgs)
{
	Host = InArgs._Host;
	UHtsUiSubsystem* S = Host.Get();
	if (!S) return;
	const TWeakObjectPtr<UHtsUiSubsystem> W = Host;
	const HtsUi::FlowContext Context = S->BuildContext();
	TSharedPtr<SHtsButton> ResumeButton = UiMenuButton(W, S->T("pause.resume"), HtsUi::FlowEvent::Resume);

	TSharedRef<SHtsButton> ControlsButton = SNew(SHtsButton).Label(S->T("pause.controls")).OnClicked(FSimpleDelegate::CreateLambda([W]()
	{
		if (UHtsUiSubsystem* Sub = W.Get()) { Sub->SetSettingsTab(2); Sub->Post(HtsUi::FlowEvent::OpenSettings); }
	}));

	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))[ UiMenuTitle(S, S->T("pause.title"), 72) ];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
	[
		SNew(STextBlock).Text(FText::FromString(Context.bJobAccepted ? S->T("pause.job") : S->T("pause.no_job"))).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiSemi, 26)).ColorAndOpacity(FSlateColor(HtsUiStyle::Muted())).AutoWrapText(true)
	];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
	[
		SNew(STextBlock).Text(FText::FromString(S->TF("pause.gearbox", { S->T(HtsUi::GearboxModeSettingsKey(S->GetSettings().Gameplay.Gearbox)) }))).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiSemi, 26)).ColorAndOpacity(FSlateColor(HtsUiStyle::Muted())).AutoWrapText(true)
	];
	Column->AddSlot().FillHeight(1.f)[ SNullWidget::NullWidget ];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))[ ResumeButton.ToSharedRef() ];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))[ UiMenuButton(W, S->T("pause.map"), HtsUi::FlowEvent::OpenMap) ];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))[ UiMenuButton(W, S->T("pause.settings"), HtsUi::FlowEvent::OpenSettings) ];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))[ ControlsButton ];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))[ UiMenuButton(W, S->T("pause.restart"), HtsUi::FlowEvent::RestartJob) ];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))[ UiMenuButton(W, S->T("pause.abandon"), HtsUi::FlowEvent::AbandonJob, false, true, !Context.bJobAccepted, Context.bJobAccepted ? FString() : S->T("pause.no_job_short")) ];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))[ UiMenuButton(W, S->T("pause.to_menu"), HtsUi::FlowEvent::ToMenu) ];
	Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 26.f))[ UiMenuButton(W, S->T("pause.quit"), HtsUi::FlowEvent::Quit, false, true) ];
	Column->AddSlot().AutoHeight()[ UiMenuHints(S, true) ];

	// a floating card as in the pause concept: dark panel, marigold outline, the lotus on top; well under half the width so the road stays in view
	const FSlateBrush* Lotus = HtsUiArt::Load(TEXT("orn_lotus.png"), FVector2f(150.f, 140.f));
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()[ SNew(SBorder).BorderImage(HtsUiStyle::White()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Veil(0.28f))).Padding(0.f) ]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Fill).Padding(FMargin(56.f, 24.f, 0.f, 24.f))
		[
			SNew(SBox).WidthOverride(660.f)
			[
				SNew(SBorder).BorderImage(HtsUiStyle::Rounded8()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Hex(0xE8A317, 0.85f))).Padding(1.5f)
				[
					SNew(SBorder).BorderImage(HtsUiStyle::Rounded8()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Veil(0.93f))).Padding(FMargin(36.f, 14.f, 36.f, 22.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
						[
							SNew(SBox).WidthOverride(93.f).HeightOverride(87.f)[ SNew(SImage).Image(Lotus) ]
						]
						+ SVerticalBox::Slot().FillHeight(1.f)[ Column ]
					]
				]
			]
		]
	];
	SetInitialFocus(ResumeButton);
}

FReply SHtsPauseMenu::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::P || Key == EKeys::Gamepad_Special_Right)
	{
		if (UHtsUiSubsystem* S = Sys()) S->Post(HtsUi::FlowEvent::Resume);
		return FReply::Handled();
	}
	return SHtsScreenBase::OnKeyDown(MyGeometry, InKeyEvent);
}
