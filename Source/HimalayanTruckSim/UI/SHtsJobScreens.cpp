#include "UI/SHtsJobScreens.h"

#include "InputCoreTypes.h"
#include "Jobs/HtsEconomySubsystem.h"
#include "UI/HtsUiStyle.h"
#include "UI/HtsUiSubsystem.h"
#include "UI/SHtsUiControls.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	TSharedRef<SWidget> UiJobText(const FString& Text, HtsUiStyle::EFont Role, int32 Size, const FLinearColor& Colour, bool bWrap = true)
	{
		return SNew(STextBlock).Text(FText::FromString(Text)).Font(HtsUiStyle::Font(Role, Size)).ColorAndOpacity(FSlateColor(Colour)).AutoWrapText(bWrap).LineHeightPercentage(Role == HtsUiStyle::EFont::Display ? 0.82f : 1.f);
	}

	/** A line of a statement: the label at the left, the value at the right. */
	TSharedRef<SWidget> UiJobPair(const FString& Label, const FString& Value, const FLinearColor& ValueColour, int32 Size = 26, bool bBold = false)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				UiJobText(Label, HtsUiStyle::EFont::Ui, Size, HtsUiStyle::Muted())
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				UiJobText(Value, bBold ? HtsUiStyle::EFont::UiBold : HtsUiStyle::EFont::UiSemi, Size, ValueColour, false)
			];
	}

	/** The whole screen: a dark veil over the world, the two bands and the content with room around it. */
	TSharedRef<SWidget> UiJobFrame(const TSharedRef<SWidget>& Content)
	{
		return SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SBorder).BorderImage(HtsUiStyle::White()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Veil(0.93f))).Padding(0.f)
			]
			+ SOverlay::Slot().Padding(FMargin(84.f, 62.f, 84.f, 52.f))
			[
				Content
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

	TSharedRef<SWidget> UiJobPanel(const TSharedRef<SWidget>& Content)
	{
		return SNew(SBorder).BorderImage(HtsUiStyle::Rounded14()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Panel())).Padding(FMargin(30.f, 24.f))
		[
			SNew(SScrollBox).ScrollBarVisibility(EVisibility::Collapsed)
			+ SScrollBox::Slot()[ Content ]
		];
	}

	TSharedRef<SWidget> UiJobHints(UHtsUiSubsystem* S, const FString& SelectText, bool bBack = true)
	{
		TArray<FHtsHint> Hints;
		Hints.Add({ TEXT("Up Down"), TEXT("D-pad"), S->T("hint.move") });
		Hints.Add({ TEXT("Enter"), TEXT("A"), SelectText });
		if (bBack) Hints.Add({ TEXT("Esc"), TEXT("B"), S->T("hint.back") });
		return SNew(SHtsHintBar).Hints(Hints);
	}

	FSimpleDelegate UiJobPost(const TWeakObjectPtr<UHtsUiSubsystem>& W, HtsUi::FlowEvent E)
	{
		return FSimpleDelegate::CreateLambda([W, E]()
		{
			if (UHtsUiSubsystem* S = W.Get()) S->Post(E);
		});
	}

	/** Why the picked truck cannot take the job, in words. */
	FString UiJobReason(UHtsUiSubsystem* S, UHtsEconomySubsystem* Econ, const HtsJobs::Job& J, const std::string& Key)
	{
		if (Key == "job.licence_needed")
		{
			const HtsJobs::TruckDef* Truck = Econ->SelectedTruckDef();
			const int32 Needed = FMath::Max(J.Licence, Truck ? Truck->Licence : 1);
			return S->TF("job.licence_needed", { S->Num(Needed, 0) });
		}
		if (Key == "job.truck_needed")
		{
			const HtsJobs::Cargo* C = Econ->Data().FindCargo(J.CargoId);
			const FString Body = C && !C->Body.empty() ? S->T(("body." + C->Body.front()).c_str()) : FString();
			return S->TF("job.truck_needed", { Body });
		}
		return S->T(Key.c_str());
	}

	/** The card of a job: what, where, how far, how long, how much, and whether the picked truck can take it. */
	TSharedRef<SWidget> UiJobCard(UHtsUiSubsystem* S, UHtsEconomySubsystem* Econ, const HtsJobs::Job& J)
	{
		TSharedRef<SVerticalBox> Col = SNew(SVerticalBox);
		Col->AddSlot().AutoHeight()[ UiJobText(S->CargoName(J.CargoId), HtsUiStyle::EFont::Display, 64, HtsUiStyle::Marigold()) ];
		FString Chips;
		if (J.bUrgent) Chips += S->T("job.urgent") + TEXT("   ");
		if (J.bFragile) Chips += S->T("job.fragile") + TEXT("   ");
		if (J.bHazard) Chips += S->T("job.hazard");
		if (!Chips.IsEmpty()) Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))[ UiJobText(Chips, HtsUiStyle::EFont::UiBold, 24, HtsUiStyle::Red()) ];
		Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))
		[
			UiJobText(S->PlaceName(J.From) + TEXT("  >  ") + S->PlaceName(J.To), HtsUiStyle::EFont::UiSemi, 30, HtsUiStyle::Cream())
		];
		const auto Line = [&Col](const FString& Label, const FString& Value, const FLinearColor& C = HtsUiStyle::Cream()) { Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))[ UiJobPair(Label, Value, C) ]; };
		Line(S->T("job.distance"), S->Km(J.Km));
		Line(S->T("job.weight"), S->Num(J.WeightT, 1) + TEXT(" t"));
		Line(S->T("job.deadline"), S->Duration(J.DeadlineMin));
		Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
		[
			UiJobText(S->TF("job.climb", { S->Num(J.ClimbUpM, 0) + TEXT(" m"), S->Num(J.MaxGradePct, 0) + TEXT(" %") }), HtsUiStyle::EFont::Ui, 22, HtsUiStyle::Muted())
		];
		Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
		[
			UiJobText(S->TF("job.fuel_estimate", { S->Num(J.FuelEstimateL, 0) + TEXT(" L") }), HtsUiStyle::EFont::Ui, 22, HtsUiStyle::Muted())
		];
		Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 6.f, 0.f, 0.f))
		[
			UiJobPair(S->T("job.pay"), S->Rupees(J.Pay), HtsUiStyle::Marigold(), 40, true)
		];
		Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 12.f))
		[
			UiJobText(J.Kind == HtsJobs::JobKind::Company ? S->T("job.company_pays") : S->T("job.price") + TEXT(": ") + S->Rupees(J.Price), HtsUiStyle::EFont::Ui, 22, HtsUiStyle::Muted())
		];
		const std::vector<std::string> Why = Econ->WhyNot(J);
		if (Why.empty()) Col->AddSlot().AutoHeight()[ UiJobText(S->T("job.can"), HtsUiStyle::EFont::UiBold, 26, HtsUiStyle::Leaf()) ];
		else
		{
			Col->AddSlot().AutoHeight()[ UiJobText(S->T("job.cannot"), HtsUiStyle::EFont::UiBold, 26, HtsUiStyle::Red()) ];
			for (const std::string& Key : Why) Col->AddSlot().AutoHeight()[ UiJobText(UiJobReason(S, Econ, J, Key), HtsUiStyle::EFont::Ui, 24, HtsUiStyle::Cream()) ];
		}
		return Col;
	}
}

// ------------------------------------------------------------------------------------------------ the job board

void SHtsJobBoard::Construct(const FArguments& InArgs)
{
	Host = InArgs._Host;
	UHtsUiSubsystem* S = Host.Get();
	UHtsEconomySubsystem* Econ = S ? S->GetEconomy() : nullptr;
	if (!S || !Econ) return;
	const TWeakObjectPtr<UHtsUiSubsystem> W = Host;
	static const char* const SortKeys[4] = { "job.sort.pay", "job.sort.pay_per_km", "job.sort.distance", "job.sort.deadline" };

	ListBox = SNew(SVerticalBox);
	DetailBox = SNew(SBox);
	CountText = SNew(STextBlock).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiSemi, 24)).ColorAndOpacity(FSlateColor(HtsUiStyle::Muted()));

	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	Left->AddSlot().AutoHeight()[ UiJobText(S->T("job.title"), HtsUiStyle::EFont::Display, 92, HtsUiStyle::Cream(), false) ];
	Left->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))[ UiJobText(S->T("job.subtitle"), HtsUiStyle::EFont::UiBold, 22, HtsUiStyle::Marigold(), false) ];
	Left->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 12.f))
	[
		UiJobText(S->TF("job.here", { S->PlaceName(Econ->GetCareer().Place), S->Num(Econ->GetCareer().Day, 0) }), HtsUiStyle::EFont::UiSemi, 28, HtsUiStyle::Cream())
	];
	Left->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
	[
		SNew(SBorder).BorderImage(HtsUiStyle::Rounded8()).BorderBackgroundColor(FSlateColor(HtsUiStyle::PanelRaised())).Padding(FMargin(22.f, 8.f))
		[
			SAssignNew(FilterBox, SEditableText)
			.HintText(FText::FromString(S->T("job.filter_town")))
			.Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiBold, 26))
			.ColorAndOpacity(FSlateColor(HtsUiStyle::Cream()))
			.OnTextChanged_Lambda([this](const FText& NewText)
			{
				Typed = NewText.ToString();
				RebuildList();
			})
		]
	];
	Left->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
	[
		SNew(SHtsRow).Kind(EHtsRowKind::Choice).Label(S->T("job.sort"))
		.Value_Lambda([W, this]() { const UHtsUiSubsystem* U = W.Get(); return U ? U->T(SortKeys[SortIndex]) : FString(); })
		.OnStep(SHtsRow::FOnStep::CreateLambda([this](int32 Dir) { SortIndex = (SortIndex + Dir + 4) % 4; RebuildList(); }))
	];
	Left->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))
	[
		SNew(SHtsRow).Kind(EHtsRowKind::Toggle).Label(S->T("job.urgent_only"))
		.Value_Lambda([W, this]() { const UHtsUiSubsystem* U = W.Get(); return U ? U->T(bUrgentOnly ? "common.on" : "common.off") : FString(); })
		.On_Lambda([this]() { return bUrgentOnly; })
		.OnStep(SHtsRow::FOnStep::CreateLambda([this](int32) { bUrgentOnly = !bUrgentOnly; RebuildList(); }))
	];
	Left->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))[ CountText.ToSharedRef() ];
	Left->AddSlot().FillHeight(1.f)
	[
		SNew(SScrollBox).ScrollBarVisibility(EVisibility::Collapsed)
		+ SScrollBox::Slot()[ ListBox.ToSharedRef() ]
	];

	TSharedRef<SHorizontalBox> Body = SNew(SHorizontalBox);
	Body->AddSlot().FillWidth(1.15f).Padding(FMargin(0.f, 0.f, 36.f, 0.f))[ Left ];
	Body->AddSlot().FillWidth(0.95f)[ UiJobPanel(DetailBox.ToSharedRef()) ];

	TSharedRef<SVerticalBox> Page = SNew(SVerticalBox);
	Page->AddSlot().FillHeight(1.f)[ Body ];
	Page->AddSlot().AutoHeight().Padding(FMargin(0.f, 14.f, 0.f, 0.f))[ UiJobHints(S, S->T("job.accept")) ];
	ChildSlot[ UiJobFrame(Page) ];
	RebuildList();
}

void SHtsJobBoard::RebuildList()
{
	UHtsUiSubsystem* S = Sys();
	UHtsEconomySubsystem* Econ = S ? S->GetEconomy() : nullptr;
	if (!S || !Econ || !ListBox.IsValid()) return;
	const TWeakObjectPtr<UHtsUiSubsystem> W = Host;

	HtsJobs::JobFilter Filter;
	Filter.Destination = HtsUiStyle::ToUtf8(Typed);
	Filter.bUrgentOnly = bUrgentOnly;
	Shown = HtsJobs::FilterJobs(Econ->Data(), Econ->GetBoard(), Filter);
	static const HtsJobs::SortKey Keys[4] = { HtsJobs::SortKey::Pay, HtsJobs::SortKey::PayPerKm, HtsJobs::SortKey::Distance, HtsJobs::SortKey::Deadline };
	HtsJobs::SortJobs(Shown, Keys[FMath::Clamp(SortIndex, 0, 3)], SortIndex >= 2);   // pay high first; the nearest and the tightest deadline first

	ListBox->ClearChildren();
	TSharedPtr<SWidget> First;
	for (const HtsJobs::Job& J : Shown)
	{
		const FString Id = HtsUiStyle::FromUtf8(J.Id);
		const std::string IdUtf8 = J.Id;
		const FString Label = S->PlaceName(J.From) + TEXT("  >  ") + S->PlaceName(J.To);
		const FString Sub = S->CargoName(J.CargoId) + TEXT("  ·  ") + S->Num(J.WeightT, 1) + TEXT(" t");
		const FString Extra = S->Km(J.Km) + TEXT("  ·  ") + S->Duration(J.DeadlineMin);
		TSharedRef<SHtsRow> Row = SNew(SHtsRow).Kind(EHtsRowKind::Card).Label(Label).Sub(Sub).Extra(Extra).bUrgent(J.bUrgent).Value(S->Rupees(J.Pay)).Detail(Id)
			.OnFocused(SHtsRow::FOnDetail::CreateLambda([this](const FString& D) { ShowDetail(D); }))
			.OnActivate(FSimpleDelegate::CreateLambda([W, IdUtf8]()
			{
				UHtsUiSubsystem* U = W.Get();
				if (!U || !U->GetEconomy()) return;
				U->GetEconomy()->SelectJob(IdUtf8);
				U->Post(HtsUi::FlowEvent::JobAccepted);
			}));
		ListBox->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))[ Row ];
		if (!First.IsValid()) First = Row;
	}
	CountText->SetText(FText::FromString(Shown.empty() ? FString() : S->TF("job.count", { S->Num(static_cast<double>(Shown.size()), 0) })));
	if (Shown.empty())
	{
		const bool bFiltered = !Typed.IsEmpty() || bUrgentOnly;
		ListBox->AddSlot().AutoHeight()[ UiJobText(S->T(bFiltered ? "job.none_match" : "job.none"), HtsUiStyle::EFont::Ui, 26, HtsUiStyle::Muted()) ];
		DetailBox->SetContent(SNullWidget::NullWidget);
		Econ->SelectJob(std::string());
		FocusedId.Reset();
		return;
	}
	bool bKept = false;
	for (const HtsJobs::Job& J : Shown) if (HtsUiStyle::FromUtf8(J.Id) == FocusedId) bKept = true;
	ShowDetail(bKept ? FocusedId : HtsUiStyle::FromUtf8(Shown.front().Id));
	if (!FilterBox.IsValid() || !FilterBox->HasKeyboardFocus()) SetInitialFocus(First);
}

void SHtsJobBoard::ShowDetail(const FString& JobId)
{
	UHtsUiSubsystem* S = Sys();
	UHtsEconomySubsystem* Econ = S ? S->GetEconomy() : nullptr;
	if (!S || !Econ) return;
	for (const HtsJobs::Job& J : Shown)
	{
		if (HtsUiStyle::FromUtf8(J.Id) != JobId) continue;
		FocusedId = JobId;
		Econ->SelectJob(J.Id);   // the job on the card is the job the flow will take
		const TWeakObjectPtr<UHtsUiSubsystem> W = Host;
		const std::string IdUtf8 = J.Id;
		TSharedRef<SVerticalBox> Detail = SNew(SVerticalBox);
		Detail->AddSlot().AutoHeight()[ UiJobCard(S, Econ, J) ];
		Detail->AddSlot().AutoHeight().Padding(FMargin(0.f, 18.f, 0.f, 0.f))
		[
			SNew(SHtsButton).Label(S->T("job.accept_btn")).bPrimary(true).bCentered(true).FontSize(32)
			.OnClicked(FSimpleDelegate::CreateLambda([W, IdUtf8]()
			{
				UHtsUiSubsystem* U = W.Get();
				if (!U || !U->GetEconomy()) return;
				U->GetEconomy()->SelectJob(IdUtf8);
				U->Post(HtsUi::FlowEvent::JobAccepted);
			}))
		];
		DetailBox->SetContent(Detail);
		return;
	}
}

FReply SHtsJobBoard::OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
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

// ------------------------------------------------------------------------------------------------ the preparation

void SHtsPrep::Construct(const FArguments& InArgs)
{
	Host = InArgs._Host;
	Build();
}

void SHtsPrep::Build()
{
	UHtsUiSubsystem* S = Host.Get();
	UHtsEconomySubsystem* Econ = S ? S->GetEconomy() : nullptr;
	if (!S || !Econ) return;
	const TWeakObjectPtr<UHtsUiSubsystem> W = Host;
	const HtsJobs::Job Spec = Econ->GetCareer().Active.Spec;
	BuiltFor = Spec.Id;

	TSharedRef<SVerticalBox> Info = SNew(SVerticalBox);
	Info->AddSlot().AutoHeight()[ UiJobText(S->T("prep.title"), HtsUiStyle::EFont::Display, 92, HtsUiStyle::Marigold(), false) ];
	Info->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 4.f))
	[
		UiJobText(S->TF("prep.job", { S->CargoName(Spec.CargoId), S->PlaceName(Spec.From), S->PlaceName(Spec.To) }), HtsUiStyle::EFont::UiSemi, 28, HtsUiStyle::Cream())
	];
	Info->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 18.f))
	[
		UiJobText(S->TF("prep.deadline", { S->Duration(Spec.DeadlineMin) }), HtsUiStyle::EFont::Ui, 24, HtsUiStyle::Muted())
	];

	// the truck: a choice among the owned trucks
	Info->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))
	[
		SNew(SHtsRow).Kind(EHtsRowKind::Choice).Label(S->T("prep.truck_change"))
		.Value_Lambda([W]() { const UHtsUiSubsystem* U = W.Get(); const UHtsEconomySubsystem* E = U ? U->GetEconomy() : nullptr; const HtsJobs::TruckDef* T = E ? E->SelectedTruckDef() : nullptr; return (U && T) ? U->TruckName(T->Id) : FString(); })
		.OnStep(SHtsRow::FOnStep::CreateLambda([W](int32 Dir)
		{
			UHtsUiSubsystem* U = W.Get();
			UHtsEconomySubsystem* E = U ? U->GetEconomy() : nullptr;
			if (!E) return;
			const std::vector<std::string> Own = E->OwnedTrucks();
			if (Own.size() < 2) return;
			const HtsJobs::TruckDef* Now = E->SelectedTruckDef();
			size_t At = 0;
			for (size_t I = 0; I < Own.size(); ++I) if (Now && Own[I] == Now->Id) At = I;
			E->SelectTruck(Own[(At + Own.size() + (Dir < 0 ? Own.size() - 1 : 1)) % Own.size()]);
		}))
	];

	// the tank
	Info->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 4.f))
	[
		SNew(STextBlock).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiSemi, 26)).ColorAndOpacity(FSlateColor(HtsUiStyle::Cream()))
		.Text_Lambda([W]() { const UHtsUiSubsystem* U = W.Get(); const UHtsEconomySubsystem* E = U ? U->GetEconomy() : nullptr; return FText::FromString((U && E) ? U->TF("fuel.tank", { U->Num(E->TankLitres(), 0) + TEXT(" L"), U->Num(E->TankCapacity(), 0) + TEXT(" L") }) : FString()); })
	];
	Info->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
	[
		SNew(SHtsBar).Height(16.f)
		.Fraction_Lambda([W]() { const UHtsUiSubsystem* U = W.Get(); const UHtsEconomySubsystem* E = U ? U->GetEconomy() : nullptr; return E ? static_cast<float>(E->TankFraction()) : 0.f; })
		.FillColour_Lambda([W]() { const UHtsUiSubsystem* U = W.Get(); const UHtsEconomySubsystem* E = U ? U->GetEconomy() : nullptr; return (E && E->TankFraction() < 0.2) ? HtsUiStyle::Red() : HtsUiStyle::Marigold(); })
	];
	Info->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 18.f))
	[
		SNew(STextBlock).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 24)).ColorAndOpacity(FSlateColor(HtsUiStyle::Muted())).AutoWrapText(true)
		.Text_Lambda([W, Spec]() { const UHtsUiSubsystem* U = W.Get(); const UHtsEconomySubsystem* E = U ? U->GetEconomy() : nullptr; return FText::FromString((U && E) ? U->TF("prep.range", { U->Km(E->RangeKm()), U->Km(Spec.Km) }) : FString()); })
	];

	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	Left->AddSlot().FillHeight(1.f)[ SNew(SScrollBox).ScrollBarVisibility(EVisibility::Collapsed) + SScrollBox::Slot()[ Info ] ];
	StartButton = SNew(SHtsButton).Label(S->T("prep.start")).bPrimary(true).OnClicked(UiJobPost(W, HtsUi::FlowEvent::StartDrive));
	Left->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))[ StartButton.ToSharedRef() ];
	if (Econ->PumpPlaceId().size())
		Left->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))[ SNew(SHtsButton).Label(S->T("prep.refuel")).OnClicked(UiJobPost(W, HtsUi::FlowEvent::OpenFuel)) ];
	Left->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))[ SNew(SHtsButton).Label(S->T("prep.give_back")).OnClicked(UiJobPost(W, HtsUi::FlowEvent::Back)) ];

	// the right card: the job again and whether the truck can take it (it changes with the truck picked)
	TSharedRef<SBox> Card = SNew(SBox);
	Card->SetContent(UiJobCard(S, Econ, Spec));

	TSharedRef<SHorizontalBox> Body = SNew(SHorizontalBox);
	Body->AddSlot().FillWidth(1.f).Padding(FMargin(0.f, 0.f, 36.f, 0.f))[ Left ];
	Body->AddSlot().FillWidth(1.f)
	[
		UiJobPanel(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ Card ]
			+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(0.f, 16.f, 0.f, 0.f))
			[
				SNew(STextBlock).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiBold, 26)).AutoWrapText(true)
				.ColorAndOpacity_Lambda([W]() { const UHtsUiSubsystem* U = W.Get(); const UHtsEconomySubsystem* E = U ? U->GetEconomy() : nullptr; return FSlateColor((E && E->IsReadyToStart()) ? HtsUiStyle::Leaf() : HtsUiStyle::Red()); })
				.Text_Lambda([W]() { const UHtsUiSubsystem* U = W.Get(); const UHtsEconomySubsystem* E = U ? U->GetEconomy() : nullptr; if (!U || !E) return FText(); return FText::FromString(E->IsReadyToStart() ? U->T("prep.ready") : (E->TankLitres() <= 0.0 ? U->T("prep.no_fuel") : U->T("prep.not_ready"))); })
			])
	];

	TSharedRef<SVerticalBox> Page = SNew(SVerticalBox);
	Page->AddSlot().FillHeight(1.f)[ Body ];
	Page->AddSlot().AutoHeight().Padding(FMargin(0.f, 14.f, 0.f, 0.f))[ UiJobHints(S, S->T("hint.select")) ];
	ChildSlot[ UiJobFrame(Page) ];
	SetInitialFocus(StartButton);
}

void SHtsPrep::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SHtsScreenBase::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	UHtsUiSubsystem* S = Sys();
	const UHtsEconomySubsystem* Econ = S ? S->GetEconomy() : nullptr;
	if (Econ && Econ->HasAcceptedJob() && Econ->GetCareer().Active.Spec.Id != BuiltFor) { Build(); return; }
	if (!Econ || !StartButton.IsValid()) return;
	const bool bReady = Econ->IsReadyToStart();
	if (StartButton->IsLocked() == bReady) StartButton->SetLocked(!bReady);
}

// ------------------------------------------------------------------------------------------------ the fuel stop

void SHtsFuelStop::Construct(const FArguments& InArgs)
{
	Host = InArgs._Host;
	UHtsUiSubsystem* S = Host.Get();
	UHtsEconomySubsystem* Econ = S ? S->GetEconomy() : nullptr;
	if (!S || !Econ) return;
	const TWeakObjectPtr<UHtsUiSubsystem> W = Host;
	const std::string Pump = Econ->PumpPlaceId();

	TSharedRef<SVerticalBox> Col = SNew(SVerticalBox);
	Col->AddSlot().AutoHeight()[ UiJobText(S->T("fuel.title"), HtsUiStyle::EFont::Display, 92, HtsUiStyle::Marigold(), false) ];
	if (Pump.empty())
	{
		Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 10.f, 0.f, 24.f))[ UiJobText(S->T("fuel.no_pump"), HtsUiStyle::EFont::UiSemi, 30, HtsUiStyle::Cream()) ];
		TSharedRef<SHtsButton> Back = SNew(SHtsButton).Label(S->T("common.back")).bPrimary(true).OnClicked(UiJobPost(W, HtsUi::FlowEvent::Back));
		Col->AddSlot().AutoHeight()[ Back ];
		ChildSlot[ UiJobFrame(SNew(SBox).WidthOverride(900.f)[ Col ]) ];
		SetInitialFocus(Back);
		return;
	}
	Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))[ UiJobText(S->TF("fuel.station", { S->PlaceName(Pump) }), HtsUiStyle::EFont::UiSemi, 30, HtsUiStyle::Cream()) ];
	Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 18.f))
	[
		SNew(STextBlock).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiBold, 34)).ColorAndOpacity(FSlateColor(HtsUiStyle::Marigold()))
		.Text_Lambda([W]() { const UHtsUiSubsystem* U = W.Get(); const UHtsEconomySubsystem* E = U ? U->GetEconomy() : nullptr; return FText::FromString((U && E) ? U->TF("fuel.price", { U->Rupees(E->PumpPrice()) }) : FString()); })
	];
	Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 4.f))
	[
		SNew(STextBlock).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiSemi, 28)).ColorAndOpacity(FSlateColor(HtsUiStyle::Cream()))
		.Text_Lambda([W]() { const UHtsUiSubsystem* U = W.Get(); const UHtsEconomySubsystem* E = U ? U->GetEconomy() : nullptr; return FText::FromString((U && E) ? U->TF("fuel.tank", { U->Num(E->TankLitres(), 0) + TEXT(" L"), U->Num(E->TankCapacity(), 0) + TEXT(" L") }) : FString()); })
	];
	Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))
	[
		SNew(SHtsBar).Height(18.f)
		.Fraction_Lambda([W]() { const UHtsUiSubsystem* U = W.Get(); const UHtsEconomySubsystem* E = U ? U->GetEconomy() : nullptr; return E ? static_cast<float>(E->TankFraction()) : 0.f; })
	];
	Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 20.f))
	[
		SNew(STextBlock).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 24)).ColorAndOpacity(FSlateColor(HtsUiStyle::Muted())).AutoWrapText(true)
		.Text_Lambda([W]() { const UHtsUiSubsystem* U = W.Get(); const UHtsEconomySubsystem* E = U ? U->GetEconomy() : nullptr; if (!U || !E) return FText(); return FText::FromString(E->CompanyPaysFuel() ? U->T("fuel.company_pays") : U->TF("fuel.balance", { U->Rupees(E->Balance()) })); })
	];

	const auto Buy = [W](double Litres)
	{
		UHtsUiSubsystem* U = W.Get();
		UHtsEconomySubsystem* E = U ? U->GetEconomy() : nullptr;
		if (!E) return;
		const HtsJobs::RefuelResult R = E->BuyFuel(Litres);
		if (R.bBadPrice) U->Notify("fuel.no_pump", TArray<FString>(), HtsUi::NoteKind::Warning, 2, 3.0, 1.0);
		else if (R.Litres > 0.0)
		{
			U->Notify("fuel.bought", { U->Num(R.Litres, 1) + TEXT(" L"), U->Rupees(R.Cost) }, HtsUi::NoteKind::Success, 1, 3.0, 0.5);
			if (R.bMoneyLimited) U->Notify("fuel.not_enough_money", { U->Num(R.Litres, 1) + TEXT(" L") }, HtsUi::NoteKind::Warning, 2, 3.5, 1.0);
		}
		else if (R.bMoneyLimited) U->Notify("fuel.not_enough_money", { U->Num(0.0, 1) + TEXT(" L") }, HtsUi::NoteKind::Warning, 2, 3.5, 1.0);
		else if (R.bTankFull) U->Notify("fuel.full", TArray<FString>(), HtsUi::NoteKind::Info, 1, 2.5, 1.0);
	};
	TSharedRef<SVerticalBox> Btns = SNew(SVerticalBox);
	TSharedRef<SHtsButton> Fill = SNew(SHtsButton).Label(S->T("fuel.fill")).bPrimary(true).OnClicked(FSimpleDelegate::CreateLambda([Buy]() { Buy(-1.0); }));
	Btns->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))[ Fill ];
	for (const double Amount : { 20.0, 50.0, 100.0 })
	{
		Btns->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 10.f))
		[
			SNew(SHtsButton).Label(S->TF("fuel.add", { S->Num(Amount, 0) + TEXT(" L") })).OnClicked(FSimpleDelegate::CreateLambda([Buy, Amount]() { Buy(Amount); }))
		];
	}
	Btns->AddSlot().AutoHeight().Padding(FMargin(0.f, 6.f, 0.f, 20.f))[ SNew(SHtsButton).Label(S->T("fuel.done")).OnClicked(UiJobPost(W, HtsUi::FlowEvent::Back)) ];
	Btns->AddSlot().AutoHeight()[ UiJobHints(S, S->T("hint.select")) ];
	TSharedRef<SVerticalBox> Outer = SNew(SVerticalBox);
	Outer->AddSlot().FillHeight(1.f)[ SNew(SScrollBox).ScrollBarVisibility(EVisibility::Collapsed) + SScrollBox::Slot()[ Col ] ];
	Outer->AddSlot().AutoHeight()[ Btns ];
	ChildSlot[ UiJobFrame(SNew(SBox).WidthOverride(900.f)[ Outer ]) ];
	SetInitialFocus(Fill);
}

// ------------------------------------------------------------------------------------------------ the delivery statement

void SHtsDelivery::Construct(const FArguments& InArgs)
{
	Host = InArgs._Host;
	Build();
}

void SHtsDelivery::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SHtsScreenBase::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	UHtsUiSubsystem* S = Sys();
	const UHtsEconomySubsystem* Econ = S ? S->GetEconomy() : nullptr;
	if (Econ && Econ->GetLastJob().Id != BuiltFor) Build();   // the delivery was settled after the screen came up
}

void SHtsDelivery::Build()
{
	UHtsUiSubsystem* S = Host.Get();
	UHtsEconomySubsystem* Econ = S ? S->GetEconomy() : nullptr;
	if (!S || !Econ) return;
	const TWeakObjectPtr<UHtsUiSubsystem> W = Host;
	const HtsJobs::Settlement& St = Econ->GetLastSettlement();
	const HtsJobs::Job& J = Econ->GetLastJob();
	BuiltFor = J.Id;
	const bool bFailed = Econ->WasLastFailed();

	TSharedRef<SVerticalBox> Col = SNew(SVerticalBox);
	Col->AddSlot().AutoHeight()[ UiJobText(S->T(bFailed ? "delivery.failed_title" : "delivery.title"), HtsUiStyle::EFont::Display, 92, bFailed ? HtsUiStyle::Red() : HtsUiStyle::Marigold(), false) ];
	Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 4.f))
	[
		UiJobText(S->TF("delivery.summary", { S->CargoName(J.CargoId), S->PlaceName(J.From), S->PlaceName(J.To) }), HtsUiStyle::EFont::UiSemi, 28, HtsUiStyle::Cream())
	];
	if (!bFailed)
	{
		const FString When = St.LateMinutes > 0.0 ? S->TF("delivery.late_by", { S->Duration(St.LateMinutes) }) : (St.bEarly ? S->T("delivery.early") : S->T("delivery.on_time"));
		Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 16.f))[ UiJobText(When, HtsUiStyle::EFont::UiBold, 26, St.LateMinutes > 0.0 ? HtsUiStyle::Red() : HtsUiStyle::Leaf()) ];
	}
	else Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 16.f))[ SNullWidget::NullWidget ];

	const auto Line = [&Col](const FString& Label, const FString& Value, const FLinearColor& C = HtsUiStyle::Cream(), int32 Size = 26, bool bBold = false) { Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))[ UiJobPair(Label, Value, C, Size, bBold) ]; };
	if (!bFailed)
	{
		Line(S->T("delivery.base"), S->Rupees(St.Base));
		if (St.EarlyBonus > 0.0) Line(S->T("delivery.bonus"), TEXT("+ ") + S->Rupees(St.EarlyBonus), HtsUiStyle::Leaf());
		if (St.LatePenalty > 0.0) Line(S->T("delivery.late"), TEXT("- ") + S->Rupees(St.LatePenalty), HtsUiStyle::Red());
		if (St.DamageLoss > 0.0) Line(S->T("delivery.damage"), TEXT("- ") + S->Rupees(St.DamageLoss), HtsUiStyle::Red());
	}
	else Line(S->T("delivery.fee"), TEXT("- ") + S->Rupees(St.Fee), HtsUiStyle::Red());
	if (St.Fines > 0.0) Line(S->T("delivery.fines"), TEXT("- ") + S->Rupees(St.Fines), HtsUiStyle::Red());
	if (!bFailed && St.FuelCost > 0.0) Line(J.Kind == HtsJobs::JobKind::Company ? S->T("delivery.company_fuel") : S->T("delivery.fuel"), (J.Kind == HtsJobs::JobKind::Company ? FString() : TEXT("- ")) + S->Rupees(St.FuelCost), HtsUiStyle::Muted(), 22);
	Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 10.f, 0.f, 0.f))[ UiJobPair(S->T(St.Profit < 0.0 ? "delivery.net_loss" : "delivery.net"), S->Rupees(FMath::Abs(St.Profit)), St.Profit < 0.0 ? HtsUiStyle::Red() : HtsUiStyle::Marigold(), 44, true) ];
	Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 10.f, 0.f, 0.f))[ UiJobPair(S->T("delivery.balance"), S->Rupees(Econ->Balance()), HtsUiStyle::Cream(), 28) ];
	Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 24.f))
	[
		UiJobText(S->TF("delivery.reputation", { S->Num(Econ->GetCareer().Reputation, 0) }) + TEXT("   |   ") + S->TF("garage.licence", { S->Num(Econ->Licence(), 0) }), HtsUiStyle::EFont::Ui, 22, HtsUiStyle::Muted(), false)
	];
	TSharedRef<SHtsButton> Next = SNew(SHtsButton).Label(S->T("delivery.back")).bPrimary(true).OnClicked(UiJobPost(W, HtsUi::FlowEvent::DeliveryContinue));
	TSharedRef<SVerticalBox> Outer = SNew(SVerticalBox);
	Outer->AddSlot().FillHeight(1.f)[ SNew(SScrollBox).ScrollBarVisibility(EVisibility::Collapsed) + SScrollBox::Slot()[ Col ] ];
	Outer->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))[ Next ];
	Outer->AddSlot().AutoHeight()[ UiJobHints(S, S->T("hint.select"), false) ];
	ChildSlot[ UiJobFrame(SNew(SBox).WidthOverride(980.f)[ Outer ]) ];
	SetInitialFocus(Next);
}

// ------------------------------------------------------------------------------------------------ the garage and the company

void SHtsGarage::Construct(const FArguments& InArgs)
{
	Host = InArgs._Host;
	Build();
}

void SHtsGarage::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SHtsScreenBase::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (bRebuild) { bRebuild = false; Build(); }   // a click must not rebuild the screen it came from
}

void SHtsGarage::Build()
{
	UHtsUiSubsystem* S = Host.Get();
	UHtsEconomySubsystem* Econ = S ? S->GetEconomy() : nullptr;
	if (!S || !Econ) return;
	const TWeakObjectPtr<UHtsUiSubsystem> W = Host;
	const HtsJobs::CareerState& C = Econ->GetCareer();

	DetailBox = SNew(SBox);
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	TSharedPtr<SWidget> First;
	const HtsJobs::TruckDef* InUse = Econ->SelectedTruckDef();
	for (const HtsJobs::TruckDef& T : Econ->Data().Trucks())
	{
		const std::string Id = T.Id;
		const bool bOwned = C.OwnsTruck(Id);
		FString State;
		if (bOwned) State = (InUse && InUse->Id == Id) ? S->T("garage.in_use") : S->T("garage.owned");
		else if (Econ->Licence() < T.Licence) State = S->TF("job.licence_needed", { S->Num(T.Licence, 0) });
		else State = S->TF("garage.buy", { S->Rupees(T.Price) });
		TSharedRef<SHtsRow> Row = SNew(SHtsRow).Kind(EHtsRowKind::Action).Label(S->TruckName(Id)).Value(State).Detail(HtsUiStyle::FromUtf8(Id))
			.OnFocused(SHtsRow::FOnDetail::CreateLambda([this](const FString& D) { ShowTruck(D); }))
			.OnActivate(FSimpleDelegate::CreateLambda([this, W, Id, bOwned]()
			{
				UHtsUiSubsystem* U = W.Get();
				UHtsEconomySubsystem* E = U ? U->GetEconomy() : nullptr;
				if (!E) return;
				if (bOwned)
				{
					E->SelectTruck(Id);
					U->Post(HtsUi::FlowEvent::TruckChosen);
					bRebuild = true;
					return;
				}
				switch (E->BuyTruck(Id))
				{
				case HtsJobs::BuyResult::Ok: U->Notify("garage.bought", { U->TruckName(Id) }, HtsUi::NoteKind::Success, 1, 3.5, 0.0); bRebuild = true; break;
				case HtsJobs::BuyResult::LicenceTooLow: U->Notify("job.licence_needed", { U->Num(E->Data().FindTruck(Id) ? E->Data().FindTruck(Id)->Licence : 2, 0) }, HtsUi::NoteKind::Warning, 2, 3.5, 1.0); break;
				case HtsJobs::BuyResult::NotEnoughMoney: U->Notify("garage.not_enough", TArray<FString>(), HtsUi::NoteKind::Warning, 2, 3.5, 1.0); break;
				default: break;
				}
			}));
		List->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))[ Row ];
		if (!First.IsValid()) First = Row;
	}

	TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	Left->AddSlot().AutoHeight()[ UiJobText(S->T("garage.company_title"), HtsUiStyle::EFont::Display, 92, HtsUiStyle::Marigold(), false) ];
	Left->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 14.f))
	[
		UiJobText(S->T(C.Company.c_str()) + TEXT("  |  ") + HtsUiStyle::FromUtf8(C.DriverName), HtsUiStyle::EFont::UiSemi, 26, HtsUiStyle::Cream())
	];
	Left->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))[ UiJobText(S->T("garage.truck"), HtsUiStyle::EFont::UiSemi, 24, HtsUiStyle::Muted(), false) ];
	Left->AddSlot().FillHeight(1.f)[ SNew(SScrollBox).ScrollBarVisibility(EVisibility::Collapsed) + SScrollBox::Slot()[ List ] ];

	// the right side: the truck in focus, then the money and the last entries of the ledger
	TSharedRef<SVerticalBox> Money = SNew(SVerticalBox);
	Money->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))[ UiJobPair(S->T("garage.balance"), S->Rupees(Econ->Balance()), Econ->Balance() < 0.0 ? HtsUiStyle::Red() : HtsUiStyle::Marigold(), 34, true) ];
	Money->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 4.f))[ UiJobPair(S->T("garage.reputation"), S->Num(C.Reputation, 0), HtsUiStyle::Cream(), 24) ];
	Money->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 4.f))[ UiJobPair(S->TF("garage.licence", { S->Num(Econ->Licence(), 0) }), TEXT(""), HtsUiStyle::Cream(), 24) ];
	Money->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 4.f))[ UiJobPair(S->T("garage.deliveries"), S->Num(C.Deliveries, 0), HtsUiStyle::Cream(), 24) ];
	Money->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 12.f))[ UiJobPair(S->T("garage.km"), S->Km(C.KmDriven), HtsUiStyle::Cream(), 24) ];
	Money->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))[ UiJobText(S->T("garage.ledger"), HtsUiStyle::EFont::UiSemi, 24, HtsUiStyle::Muted(), false) ];
	const std::vector<HtsJobs::Tx>& Entries = C.Money.Entries();
	if (Entries.empty()) Money->AddSlot().AutoHeight()[ UiJobText(S->T("garage.ledger_empty"), HtsUiStyle::EFont::Ui, 22, HtsUiStyle::Muted()) ];
	for (size_t I = Entries.size(), Shown = 0; I > 0 && Shown < 7; --I, ++Shown)
	{
		const HtsJobs::Tx& T = Entries[I - 1];
		Money->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 2.f))
		[
			UiJobPair(S->TF("garage.day", { S->Num(T.Day, 0) }) + TEXT("  ") + S->T((std::string("tx.") + HtsJobs::TxKindName(T.Kind)).c_str()), (T.Amount >= 0.0 ? TEXT("+ ") : TEXT("- ")) + S->Rupees(FMath::Abs(T.Amount)), T.Amount >= 0.0 ? HtsUiStyle::Leaf() : HtsUiStyle::Red(), 21)
		];
	}

	TSharedRef<SVerticalBox> Right = SNew(SVerticalBox);
	Right->AddSlot().AutoHeight()[ DetailBox.ToSharedRef() ];
	Right->AddSlot().AutoHeight().Padding(FMargin(0.f, 18.f, 0.f, 0.f))[ Money ];

	TSharedRef<SHorizontalBox> Body = SNew(SHorizontalBox);
	Body->AddSlot().FillWidth(1.f).Padding(FMargin(0.f, 0.f, 36.f, 0.f))[ Left ];
	Body->AddSlot().FillWidth(1.f)[ UiJobPanel(Right) ];
	TSharedRef<SVerticalBox> Page = SNew(SVerticalBox);
	Page->AddSlot().FillHeight(1.f)[ Body ];
	Page->AddSlot().AutoHeight().Padding(FMargin(0.f, 14.f, 0.f, 0.f))[ UiJobHints(S, S->T("hint.select")) ];
	ChildSlot[ UiJobFrame(Page) ];
	ShowTruck(FocusedTruck.IsEmpty() && InUse ? HtsUiStyle::FromUtf8(InUse->Id) : FocusedTruck);
	SetInitialFocus(First);
}

void SHtsGarage::ShowTruck(const FString& TruckId)
{
	UHtsUiSubsystem* S = Host.Get();
	UHtsEconomySubsystem* Econ = S ? S->GetEconomy() : nullptr;
	if (!S || !Econ || !DetailBox.IsValid()) return;
	const HtsJobs::TruckDef* T = Econ->Data().FindTruck(HtsUiStyle::ToUtf8(TruckId));
	if (!T) return;
	FocusedTruck = TruckId;
	TSharedRef<SVerticalBox> Col = SNew(SVerticalBox);
	Col->AddSlot().AutoHeight()[ UiJobText(S->TruckName(T->Id), HtsUiStyle::EFont::Display, 52, HtsUiStyle::Marigold(), true) ];
	Col->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 4.f))[ UiJobText(S->TF("garage.carries", { S->Num(T->MaxT, 1) + TEXT(" t") }) + TEXT("   |   ") + S->TF("garage.tank_size", { S->Num(T->TankL, 0) + TEXT(" L") }), HtsUiStyle::EFont::Ui, 24, HtsUiStyle::Cream()) ];
	if (!Econ->GetCareer().OwnsTruck(T->Id))
	{
		const double Missing = T->Price - Econ->Balance();
		Col->AddSlot().AutoHeight()[ UiJobText(Missing > 0.0 ? S->TF("garage.need_more", { S->Rupees(Missing) }) : S->TF("garage.buy", { S->Rupees(T->Price) }), HtsUiStyle::EFont::UiBold, 24, Missing > 0.0 ? HtsUiStyle::Red() : HtsUiStyle::Leaf()) ];
	}
	DetailBox->SetContent(Col);
}
