#include "UI/SHtsSettingsScreen.h"

#include "Input/HtsInputDevices.h"

#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Kismet/KismetMathLibrary.h"
#include "UI/Core/HtsUiVehBindings.h"
#include "UI/HtsUiStyle.h"
#include "UI/HtsUiSubsystem.h"
#include "UI/SHtsUiControls.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const char* const UiSetTabKeys[7] = { "settings.tab.graphics", "settings.tab.audio", "settings.tab.controls", "settings.tab.gameplay", "settings.tab.access", "settings.tab.language", "settings.tab.devices" };
	const char* const UiSetPresetKeys[5] = { "settings.graphics.preset.low", "settings.graphics.preset.medium", "settings.graphics.preset.high", "settings.graphics.preset.epic", "settings.graphics.preset.custom" };
	const char* const UiSetWindowKeys[3] = { "settings.graphics.window_mode.fullscreen", "settings.graphics.window_mode.borderless", "settings.graphics.window_mode.windowed" };
	const char* const UiSetAaKeys[3] = { "settings.graphics.aa.tsr", "settings.graphics.aa.fxaa", "settings.graphics.aa.off" };
	const char* const UiSetTrafficKeys[4] = { "settings.traffic.0", "settings.traffic.1", "settings.traffic.2", "settings.traffic.3" };
	const char* const UiSetQualityKeys[4] = { "settings.quality.0", "settings.quality.1", "settings.quality.2", "settings.quality.3" };
	const char* const UiSetAssistKeys[3] = { "settings.gameplay.assist.relaxed", "settings.gameplay.assist.normal", "settings.gameplay.assist.strict" };
	const char* const UiSetEconomyKeys[3] = { "settings.gameplay.economy.relaxed", "settings.gameplay.economy.normal", "settings.gameplay.economy.hard" };
	const char* const UiSetHudKeys[2] = { "settings.gameplay.hud.full", "settings.gameplay.hud.minimal" };
	const char* const UiSetBlindKeys[4] = { "settings.access.colour_blind.off", "settings.access.colour_blind.protan", "settings.access.colour_blind.deutan", "settings.access.colour_blind.tritan" };
	const int32 UiSetFpsList[9] = { 0, 30, 60, 75, 90, 120, 144, 165, 240 };

	int32 UiSetWrap(int32 Value, int32 Delta, int32 Count)
	{
		return ((Value + Delta) % Count + Count) % Count;
	}

	FString UiSetPercent(double V)
	{
		return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(static_cast<float>(V * 100.0)));
	}

	FString UiSetMultiplier(double V)
	{
		return FString::Printf(TEXT("%.2fx"), V);
	}

	/** The quality rows and the preset keep each other honest: after any quality change the preset is the one that matches, or Custom. */
	void UiSetGraphicsEdited(UHtsUiSubsystem* U)
	{
		HtsUi::GraphicsSettings& G = U->EditSettings().Graphics;
		G.Preset = U->GetPresets().Detect(G);
		U->SettingsEdited(EHtsUiSettingsPart::Graphics);
	}

	FSimpleDelegate UiSetDelegate(TFunction<void()> Fn)
	{
		return FSimpleDelegate::CreateLambda([Fn]() { Fn(); });
	}
}

// ------------------------------------------------------------------------------------------------ the frame

void SHtsSettings::Construct(const FArguments& InArgs)
{
	Host = InArgs._Host;
	UHtsUiSubsystem* Sub = S();
	if (!Sub) return;
	Tab = FMath::Clamp(InArgs._Tab, 0, TabCount - 1);
	const HtsUi::GraphicsSettings& G = Sub->GetSettings().Graphics;
	PendingMode = G.WindowModeValue;
	PendingResolution = FIntPoint(G.ResX, G.ResY);

	TArray<FHtsHint> Hints;
	Hints.Add({ TEXT("Up Down"), TEXT("D-pad"), Sub->T("hint.move") });
	Hints.Add({ TEXT("Left Right"), TEXT("D-pad"), Sub->T("hint.change") });
	Hints.Add({ TEXT("Q  E"), TEXT("LB  RB"), Sub->T("hint.tabs") });
	Hints.Add({ TEXT("Esc"), TEXT("B"), Sub->T("hint.back") });

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()[ SNew(SBorder).BorderImage(HtsUiStyle::White()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Veil(0.95f))).Padding(0.f) ]
			// the framed card of the settings concept: a dark panel with a marigold outline behind the content
			+ SOverlay::Slot().HAlign(HAlign_Center).Padding(FMargin(0.f, 30.f, 0.f, 30.f))
			[
				SNew(SBox).WidthOverride(1440.f)
				[
					SNew(SBorder).BorderImage(HtsUiStyle::Rounded8()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Hex(0xE8A317, 0.8f))).Padding(1.5f)
					[
						SNew(SBorder).BorderImage(HtsUiStyle::Rounded8()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Hex(0x120D0A, 0.96f))).Padding(0.f)
					]
				]
			]
		+ SOverlay::Slot().HAlign(HAlign_Center)
		[
			SNew(SBox).WidthOverride(1380.f).Padding(FMargin(0.f, 56.f, 0.f, 44.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(FText::FromString(Sub->T("settings.title"))).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Display, 64)).ColorAndOpacity(FSlateColor(HtsUiStyle::Marigold()))
				]
				+ SVerticalBox::Slot().FillHeight(1.f).Padding(FMargin(0.f, 10.f, 0.f, 0.f))
				[
					SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(FMargin(0.f, 0.f, 22.f, 0.f))[ SNew(SBox).WidthOverride(300.f)[ SAssignNew(TabRow, SVerticalBox) ] ]
						+ SHorizontalBox::Slot().FillWidth(1.f)[ SAssignNew(PageBox, SBox) ]
				]
				
				+ SVerticalBox::Slot().AutoHeight().Padding(FMargin(4.f, 12.f, 0.f, 12.f))
				[
					SNew(SBox).MinDesiredHeight(60.f)
					[
						SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(DetailText); }).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 23)).ColorAndOpacity(FSlateColor(HtsUiStyle::Muted())).AutoWrapText(true)
					]
				]
				+ SVerticalBox::Slot().AutoHeight()[ SNew(SHtsHintBar).Hints(Hints) ]
			]
		]
		+ SOverlay::Slot().VAlign(VAlign_Top)[ SNew(SHtsBand).Height(18.f) ]
		+ SOverlay::Slot().VAlign(VAlign_Bottom)[ SNew(SHtsBand).Height(18.f).bFlip(true) ]
		+ SOverlay::Slot()[ SAssignNew(OverlayBox, SBox) ]
	];
	SetTab(Tab);
}

void SHtsSettings::BuildTabs()
{
	UHtsUiSubsystem* Sub = S();
	TabRow->ClearChildren();
	TabButtons.Reset();
	for (int32 I = 0; I < TabCount; ++I)
	{
		TSharedPtr<SHtsButton> Button;
		TabRow->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))
		[
			SAssignNew(Button, SHtsButton).Label(Sub->T(UiSetTabKeys[I])).FontSize(22).bPrimary(I == Tab)
			.OnClicked(UiSetDelegate([this, I]() { SetTab(I); }))
		];
		TabButtons.Add(Button);
	}
}

void SHtsSettings::SetTab(int32 NewTab)
{
	Tab = UiSetWrap(NewTab, 0, TabCount);
	CancelCapture(false);
	DevCancel(false);
	DevResetAsk = -1;
	SlotButtons.Reset();
	BuildTabs();
	PageBox->SetContent(BuildPage(Tab));
	DetailText.Reset();
	SetInitialFocus(TabButtons.IsValidIndex(Tab) ? TabButtons[Tab] : nullptr);
}

TSharedRef<SWidget> SHtsSettings::BuildPage(int32 Page)
{
	switch (Page)
	{
	case 0: return BuildGraphics();
	case 1: return BuildAudio();
	case 2: return BuildControls();
	case 3: return BuildGameplay();
	case 4: return BuildAccess();
	case 6: return BuildDevices();
	default: return BuildLanguage();
	}
}

void SHtsSettings::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SHtsScreenBase::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (Tab == 6) DevicesTick();   // "press the pedal" waits for the device layer, and a plugged-in device changes the page
	if (bCapturing && !bAsking) PollDeviceKeyCapture();
}

FReply SHtsSettings::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Q || Key == EKeys::PageUp || Key == EKeys::Gamepad_LeftShoulder) { SetTab(Tab - 1); return FReply::Handled(); }
	if (Key == EKeys::E || Key == EKeys::PageDown || Key == EKeys::Gamepad_RightShoulder) { SetTab(Tab + 1); return FReply::Handled(); }
	return SHtsScreenBase::OnKeyDown(MyGeometry, InKeyEvent);
}

// ------------------------------------------------------------------------------------------------ rows

TSharedRef<SWidget> SHtsSettings::Heading(const FString& Text) const
{
	return SNew(SBox).Padding(FMargin(6.f, 20.f, 0.f, 6.f))
	[
		SNew(STextBlock).Text(FText::FromString(Text)).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Display, 42)).ColorAndOpacity(FSlateColor(HtsUiStyle::Saffron()))
	];
}

TSharedRef<SWidget> SHtsSettings::ChoiceRow(const FString& Label, TFunction<FString()> Value, TFunction<void(int32)> OnStep, const FString& Detail, TFunction<FString()> DetailFn)
{
	return SNew(SHtsRow).Kind(EHtsRowKind::Choice).Label(Label).Detail(Detail)
		.Value_Lambda([Value]() { return Value(); })
		.OnStep(SHtsRow::FOnStep::CreateLambda([this, OnStep, DetailFn](int32 Dir) { OnStep(Dir); if (DetailFn) DetailText = DetailFn(); }))
		.OnFocused(SHtsRow::FOnDetail::CreateLambda([this, DetailFn](const FString& D) { DetailText = DetailFn ? DetailFn() : D; }));
}

TSharedRef<SWidget> SHtsSettings::ToggleRow(const FString& Label, TFunction<bool()> Get, TFunction<void(bool)> Set, const FString& Detail)
{
	const TWeakObjectPtr<UHtsUiSubsystem> W = Host;
	return SNew(SHtsRow).Kind(EHtsRowKind::Toggle).Label(Label).Detail(Detail)
		.Value_Lambda([Get, W]() { UHtsUiSubsystem* U = W.Get(); return U ? (Get() ? U->T("common.on") : U->T("common.off")) : FString(); })
		.On_Lambda([Get]() { return Get(); })
		.OnStep(SHtsRow::FOnStep::CreateLambda([Get, Set](int32) { Set(!Get()); }))
		.OnFocused(SHtsRow::FOnDetail::CreateLambda([this](const FString& D) { DetailText = D; }));
}

TSharedRef<SWidget> SHtsSettings::SliderRow(const FString& Label, double Min, double Max, double Step, TFunction<double()> Get, TFunction<void(double)> Set, TFunction<FString(double)> Format, const FString& Detail)
{
	const double Span = FMath::Max(1e-9, Max - Min);
	return SNew(SHtsRow).Kind(EHtsRowKind::Slider).Label(Label).Detail(Detail)
		.Value_Lambda([Get, Format]() { return Format(Get()); })
		.Fraction_Lambda([Get, Min, Span]() { return static_cast<float>(FMath::Clamp((Get() - Min) / Span, 0.0, 1.0)); })
		.OnStep(SHtsRow::FOnStep::CreateLambda([Get, Set, Min, Max, Step](int32 Dir) { Set(FMath::Clamp(Get() + Dir * Step, Min, Max)); }))
		.OnFraction(SHtsRow::FOnFraction::CreateLambda([Set, Min, Max, Span, Step](float F)
		{
			const double Raw = Min + F * Span;
			Set(FMath::Clamp(FMath::RoundToDouble(Raw / Step) * Step, Min, Max));   // the mouse lands on the steps, like the keys
		}))
		.OnFocused(SHtsRow::FOnDetail::CreateLambda([this](const FString& D) { DetailText = D; }));
}

TSharedRef<SWidget> SHtsSettings::ActionRow(const FString& Label, const FString& Value, FSimpleDelegate OnActivate, const FString& Detail)
{
	return SNew(SHtsRow).Kind(EHtsRowKind::Action).Label(Label).Detail(Detail).Value(Value).OnActivate(OnActivate)
		.OnFocused(SHtsRow::FOnDetail::CreateLambda([this](const FString& D) { DetailText = D; }));
}

// ------------------------------------------------------------------------------------------------ graphics

TSharedRef<SWidget> SHtsSettings::BuildGraphics()
{
	UHtsUiSubsystem* Sub = S();
	const TWeakObjectPtr<UHtsUiSubsystem> W = Host;
	TSharedRef<SScrollBox> Page = SNew(SScrollBox);
	const auto Add = [&Page](const TSharedRef<SWidget>& Row) { Page->AddSlot().Padding(FMargin(0.f, 0.f, 0.f, 8.f))[ Row ]; };

	Add(ChoiceRow(Sub->T("settings.graphics.preset"),
		[W]() { UHtsUiSubsystem* U = W.Get(); return U ? U->T(UiSetPresetKeys[FMath::Clamp(U->GetSettings().Graphics.Preset, 0, 4)]) : FString(); },
		[W](int32 Dir)
		{
			UHtsUiSubsystem* U = W.Get();
			if (!U) return;
			HtsUi::GraphicsSettings& G = U->EditSettings().Graphics;
			const int32 From = G.Preset >= 4 ? (Dir > 0 ? -1 : 4) : G.Preset;   // from Custom the first step lands on Low or Epic
			U->GetPresets().Apply(G, UiSetWrap(From, Dir, 4));
			U->SettingsEdited(EHtsUiSettingsPart::Graphics);
		},
		Sub->T("settings.graphics.detail.preset")));

	// the display mode and resolution are chosen first and applied together (the game asks to keep them)
	Add(ChoiceRow(Sub->T("settings.graphics.window_mode"),
		[this, W]() { UHtsUiSubsystem* U = W.Get(); return U ? U->T(UiSetWindowKeys[FMath::Clamp(PendingMode, 0, 2)]) : FString(); },
		[this](int32 Dir) { PendingMode = UiSetWrap(PendingMode, Dir, 3); },
		Sub->T("settings.graphics.detail.display")));
	Add(ChoiceRow(Sub->T("settings.graphics.resolution"),
		[this]() { return FString::Printf(TEXT("%d x %d"), PendingResolution.X, PendingResolution.Y); },
		[this, W](int32 Dir)
		{
			UHtsUiSubsystem* U = W.Get();
			if (!U) return;
			const TArray<FIntPoint> List = U->GetResolutions();
			int32 Index = List.IndexOfByKey(PendingResolution);
			if (Index == INDEX_NONE) Index = 0;
			PendingResolution = List[UiSetWrap(Index, Dir, List.Num())];
		},
		Sub->T("settings.graphics.detail.display")));
	Add(ActionRow(Sub->T("settings.graphics.apply_display"), FString(),
		UiSetDelegate([this, W]()
		{
			UHtsUiSubsystem* U = W.Get();
			if (!U) return;
			HtsUi::GraphicsSettings& G = U->EditSettings().Graphics;
			if (G.WindowModeValue == PendingMode && G.ResX == PendingResolution.X && G.ResY == PendingResolution.Y) return;   // nothing to apply
			U->GetRevert().Begin(G, 15.0);
			G.WindowModeValue = PendingMode;
			G.ResX = PendingResolution.X;
			G.ResY = PendingResolution.Y;
			U->ApplyDisplayNow();
			U->Post(HtsUi::FlowEvent::DisplayChanged);
		}),
		Sub->T("settings.graphics.detail.display")));

	Add(SliderRow(Sub->T("settings.graphics.resolution_scale"), 50.0, 100.0, 5.0,
		[W]() { UHtsUiSubsystem* U = W.Get(); return U ? static_cast<double>(U->GetSettings().Graphics.ResolutionScale) : 100.0; },
		[W](double V) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Graphics.ResolutionScale = FMath::RoundToInt(static_cast<float>(V)); UiSetGraphicsEdited(U); },
		[](double V) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(static_cast<float>(V))); },
		Sub->T("settings.graphics.detail.scale")));
	Add(ToggleRow(Sub->T("settings.graphics.vsync"),
		[W]() { UHtsUiSubsystem* U = W.Get(); return U && U->GetSettings().Graphics.bVSync; },
		[W](bool b) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Graphics.bVSync = b; U->SettingsEdited(EHtsUiSettingsPart::Graphics); }));
	Add(ChoiceRow(Sub->T("settings.graphics.fps_cap"),
		[W]() { UHtsUiSubsystem* U = W.Get(); if (!U) return FString(); const int32 C = U->GetSettings().Graphics.FpsCap; return C == 0 ? U->T("settings.graphics.fps_cap.off") : FString::FromInt(C); },
		[W](int32 Dir)
		{
			UHtsUiSubsystem* U = W.Get();
			if (!U) return;
			int32 Index = 0;
			for (int32 I = 0; I < 9; ++I) if (UiSetFpsList[I] == U->GetSettings().Graphics.FpsCap) Index = I;
			U->EditSettings().Graphics.FpsCap = UiSetFpsList[UiSetWrap(Index, Dir, 9)];
			U->SettingsEdited(EHtsUiSettingsPart::Graphics);
		}));
	Add(ChoiceRow(Sub->T("settings.graphics.aa"),
		[W]() { UHtsUiSubsystem* U = W.Get(); return U ? U->T(UiSetAaKeys[FMath::Clamp(U->GetSettings().Graphics.Aa, 0, 2)]) : FString(); },
		[W](int32 Dir) { UHtsUiSubsystem* U = W.Get(); if (!U) return; int32& V = U->EditSettings().Graphics.Aa; V = UiSetWrap(V, Dir, 3); UiSetGraphicsEdited(U); }));

	const auto Quality = [&](const char* LabelKey, int HtsUi::GraphicsSettings::* Member)
	{
		Add(ChoiceRow(Sub->T(LabelKey),
			[W, Member]() { UHtsUiSubsystem* U = W.Get(); return U ? U->T(UiSetQualityKeys[FMath::Clamp(U->GetSettings().Graphics.*Member, 0, 3)]) : FString(); },
			[W, Member](int32 Dir) { UHtsUiSubsystem* U = W.Get(); if (!U) return; int& V = U->EditSettings().Graphics.*Member; V = FMath::Clamp(V + Dir, 0, 3); UiSetGraphicsEdited(U); }));
	};
	Quality("settings.graphics.view_distance", &HtsUi::GraphicsSettings::ViewDistance);
	Quality("settings.graphics.shadows", &HtsUi::GraphicsSettings::Shadows);
	Quality("settings.graphics.textures", &HtsUi::GraphicsSettings::Textures);
	Quality("settings.graphics.effects", &HtsUi::GraphicsSettings::Effects);
	Quality("settings.graphics.foliage", &HtsUi::GraphicsSettings::Foliage);
	Quality("settings.graphics.post", &HtsUi::GraphicsSettings::Post);
	Quality("settings.graphics.mirrors", &HtsUi::GraphicsSettings::Mirrors);
	Add(ChoiceRow(Sub->T("settings.graphics.traffic"),
		[W]() { UHtsUiSubsystem* U = W.Get(); return U ? U->T(UiSetTrafficKeys[FMath::Clamp(U->GetSettings().Graphics.Traffic, 0, 3)]) : FString(); },
		[W](int32 Dir) { UHtsUiSubsystem* U = W.Get(); if (!U) return; int32& V = U->EditSettings().Graphics.Traffic; V = FMath::Clamp(V + Dir, 0, 3); UiSetGraphicsEdited(U); }));
	Add(SliderRow(Sub->T("settings.graphics.fov"), 60.0, 110.0, 1.0,
		[W]() { UHtsUiSubsystem* U = W.Get(); return U ? U->GetSettings().Graphics.Fov : 75.0; },
		[W](double V) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Graphics.Fov = V; U->SettingsEdited(EHtsUiSettingsPart::Graphics); },
		[](double V) { return FString::FromInt(FMath::RoundToInt(static_cast<float>(V))); }));
	Add(ToggleRow(Sub->T("settings.graphics.motion_blur"),
		[W]() { UHtsUiSubsystem* U = W.Get(); return U && U->GetSettings().Graphics.bMotionBlur; },
		[W](bool b) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Graphics.bMotionBlur = b; U->SettingsEdited(EHtsUiSettingsPart::Graphics); }));
	Add(ActionRow(Sub->T("settings.reset_tab"), FString(), UiSetDelegate([this]() { ResetPage(); })));
	return Page;
}

// ------------------------------------------------------------------------------------------------ audio

TSharedRef<SWidget> SHtsSettings::BuildAudio()
{
	UHtsUiSubsystem* Sub = S();
	const TWeakObjectPtr<UHtsUiSubsystem> W = Host;
	TSharedRef<SScrollBox> Page = SNew(SScrollBox);
	const auto Add = [&Page](const TSharedRef<SWidget>& Row) { Page->AddSlot().Padding(FMargin(0.f, 0.f, 0.f, 8.f))[ Row ]; };
	const auto Volume = [&](const char* LabelKey, double HtsUi::AudioSettings::* Member, const FString& Detail)
	{
		Add(SliderRow(Sub->T(LabelKey), 0.0, 1.0, 0.05,
			[W, Member]() { UHtsUiSubsystem* U = W.Get(); return U ? U->GetSettings().Audio.*Member : 0.0; },
			[W, Member](double V) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Audio.*Member = V; U->SettingsEdited(EHtsUiSettingsPart::Audio); },
			[](double V) { return UiSetPercent(V); }, Detail));
	};
	Volume("settings.audio.master", &HtsUi::AudioSettings::Master, Sub->T("settings.audio.detail"));
	Volume("settings.audio.engine", &HtsUi::AudioSettings::Engine, Sub->T("settings.audio.detail"));
	Volume("settings.audio.world", &HtsUi::AudioSettings::World, Sub->T("settings.audio.detail"));
	Volume("settings.audio.music", &HtsUi::AudioSettings::Music, Sub->T("settings.audio.detail"));
	Volume("settings.audio.ui", &HtsUi::AudioSettings::Ui, Sub->T("settings.audio.detail"));
	Volume("settings.audio.voice", &HtsUi::AudioSettings::Voice, Sub->T("settings.audio.detail"));
	Add(ToggleRow(Sub->T("settings.audio.mute_unfocused"),
		[W]() { UHtsUiSubsystem* U = W.Get(); return U && U->GetSettings().Audio.bMuteUnfocused; },
		[W](bool b) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Audio.bMuteUnfocused = b; U->SettingsEdited(EHtsUiSettingsPart::Audio); }));
	Add(ActionRow(Sub->T("settings.reset_tab"), FString(), UiSetDelegate([this]() { ResetPage(); })));
	return Page;
}

// ------------------------------------------------------------------------------------------------ controls

FString SHtsSettings::ActionName(const FString& Action) const
{
	return S()->T(HtsUi::ActionStringKey(HtsUiStyle::ToUtf8(Action)).c_str());
}

FString SHtsSettings::KeyLabel(const FString& KeyName) const
{
	if (KeyName.IsEmpty()) return S()->T("settings.controls.unbound");
	static const TMap<FString, FString> PadWords = {
		{ TEXT("Gamepad_FaceButton_Bottom"), TEXT("A") }, { TEXT("Gamepad_FaceButton_Right"), TEXT("B") }, { TEXT("Gamepad_FaceButton_Left"), TEXT("X") }, { TEXT("Gamepad_FaceButton_Top"), TEXT("Y") },
		{ TEXT("Gamepad_LeftShoulder"), TEXT("LB") }, { TEXT("Gamepad_RightShoulder"), TEXT("RB") }, { TEXT("Gamepad_LeftTriggerAxis"), TEXT("LT") }, { TEXT("Gamepad_RightTriggerAxis"), TEXT("RT") },
		{ TEXT("Gamepad_LeftThumbstick"), TEXT("L3") }, { TEXT("Gamepad_RightThumbstick"), TEXT("R3") }, { TEXT("Gamepad_Special_Left"), TEXT("View") }, { TEXT("Gamepad_Special_Right"), TEXT("Menu") },
		{ TEXT("Gamepad_DPad_Up"), TEXT("D-pad up") }, { TEXT("Gamepad_DPad_Down"), TEXT("D-pad down") }, { TEXT("Gamepad_DPad_Left"), TEXT("D-pad left") }, { TEXT("Gamepad_DPad_Right"), TEXT("D-pad right") },
		{ TEXT("Gamepad_LeftX"), TEXT("Left stick") }, { TEXT("Gamepad_RightX"), TEXT("Right stick") },
	};
	if (const FString* Word = PadWords.Find(KeyName)) return *Word;
	const FKey Key(*KeyName);
	return Key.IsValid() ? Key.GetDisplayName(false).ToString() : KeyName;
}

TSharedRef<SWidget> SHtsSettings::BindingRow(const FString& Action, const FString& Name)
{
	UHtsUiSubsystem* Sub = S();
	const HtsUi::BindingMap& Map = Sub->GetBindings();
	bool bPadIsAxis = false;
	for (const HtsUi::BindingDefault& D : Map.Defaults()) if (D.Action == HtsUiStyle::ToUtf8(Action)) bPadIsAxis = HtsUi::BindingMap::KeyIsAxis(D.Pad);

	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	Row->AddSlot().FillWidth(0.34f).VAlign(VAlign_Center).Padding(FMargin(22.f, 0.f, 8.f, 0.f))
	[
		SNew(STextBlock).Text(FText::FromString(Name)).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiSemi, 23)).ColorAndOpacity(FSlateColor(HtsUiStyle::Cream())).AutoWrapText(true)
	];
	const HtsUi::BindSlot Slots[3] = { HtsUi::BindSlot::Key1, HtsUi::BindSlot::Key2, HtsUi::BindSlot::Pad };
	const char* const SlotNames[3] = { "key1", "key2", "pad" };
	for (int32 I = 0; I < 3; ++I)
	{
		const HtsUi::BindSlot Slot = Slots[I];
		const bool bLockedSlot = Slot == HtsUi::BindSlot::Pad && bPadIsAxis;
		TSharedPtr<SHtsButton> Button;
		Row->AddSlot().FillWidth(0.22f).Padding(FMargin(4.f, 0.f))
		[
			SAssignNew(Button, SHtsButton)
			.Label(bLockedSlot ? Sub->T("settings.controls.axis_fixed") : KeyLabel(HtsUiStyle::FromUtf8(Map.Effective(HtsUiStyle::ToUtf8(Action), Slot))))
			.FontSize(20).bCentered(true).bLocked(bLockedSlot)
			.OnClicked(UiSetDelegate([this, Action, Slot]() { StartCapture(Action, Slot); }))
		];
		SlotButtons.Add(Action + TEXT("|") + FString(SlotNames[I]), Button);
	}
	return SNew(SBorder).BorderImage(HtsUiStyle::Rounded8()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Hex(0x1D1714, 0.80f))).Padding(FMargin(0.f, 4.f))[ Row ];
}

void SHtsSettings::RefreshBindingLabels()
{
	UHtsUiSubsystem* Sub = S();
	const HtsUi::BindingMap& Map = Sub->GetBindings();
	const HtsUi::BindSlot Slots[3] = { HtsUi::BindSlot::Key1, HtsUi::BindSlot::Key2, HtsUi::BindSlot::Pad };
	const char* const SlotNames[3] = { "key1", "key2", "pad" };
	for (const HtsUi::BindingDefault& D : Map.Defaults())
	{
		const FString Action = HtsUiStyle::FromUtf8(D.Action);
		for (int32 I = 0; I < 3; ++I)
		{
			const TSharedPtr<SHtsButton>* Found = SlotButtons.Find(Action + TEXT("|") + FString(SlotNames[I]));
			if (!Found || !Found->IsValid() || (*Found)->IsLocked()) continue;
			(*Found)->SetLabel(KeyLabel(HtsUiStyle::FromUtf8(Map.Effective(D.Action, Slots[I]))));
		}
	}
}

TSharedRef<SWidget> SHtsSettings::BuildControls()
{
	UHtsUiSubsystem* Sub = S();
	const TWeakObjectPtr<UHtsUiSubsystem> W = Host;
	TSharedRef<SScrollBox> Page = SNew(SScrollBox);
	const auto Add = [&Page](const TSharedRef<SWidget>& Row) { Page->AddSlot().Padding(FMargin(0.f, 0.f, 0.f, 8.f))[ Row ]; };

	Add(SliderRow(Sub->T("settings.controls.mouse_sens"), 0.2, 3.0, 0.1,
		[W]() { UHtsUiSubsystem* U = W.Get(); return U ? U->GetSettings().Controls.MouseSens : 1.0; },
		[W](double V) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Controls.MouseSens = V; U->SettingsEdited(EHtsUiSettingsPart::Controls); },
		[](double V) { return UiSetMultiplier(V); }));
	Add(SliderRow(Sub->T("settings.controls.steer_sens"), 0.3, 2.0, 0.05,
		[W]() { UHtsUiSubsystem* U = W.Get(); return U ? U->GetSettings().Controls.SteerSens : 1.0; },
		[W](double V) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Controls.SteerSens = V; U->SettingsEdited(EHtsUiSettingsPart::Controls); },
		[](double V) { return UiSetMultiplier(V); }));
	Add(SliderRow(Sub->T("settings.controls.deadzone"), 0.0, 0.5, 0.01,
		[W]() { UHtsUiSubsystem* U = W.Get(); return U ? U->GetSettings().Controls.Deadzone : 0.15; },
		[W](double V) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Controls.Deadzone = V; U->SettingsEdited(EHtsUiSettingsPart::Controls); },
		[](double V) { return UiSetPercent(V); }));
	Add(ToggleRow(Sub->T("settings.controls.vibration"),
		[W]() { UHtsUiSubsystem* U = W.Get(); return U && U->GetSettings().Controls.bVibration; },
		[W](bool b) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Controls.bVibration = b; U->SettingsEdited(EHtsUiSettingsPart::Controls); }));
	Add(ToggleRow(Sub->T("settings.controls.invert_look"),
		[W]() { UHtsUiSubsystem* U = W.Get(); return U && U->GetSettings().Controls.bInvertLook; },
		[W](bool b) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Controls.bInvertLook = b; U->SettingsEdited(EHtsUiSettingsPart::Controls); }));

	const char* const Groups[4] = { "drive", "view", "system", "pause" };
	const char* const GroupKeys[4] = { "settings.controls.group.drive", "settings.controls.group.view", "settings.controls.group.system", "settings.controls.group.pause" };
	Add(Heading(Sub->T("settings.controls.keyboard")));
	Add(SNew(STextBlock).Text(FText::FromString(Sub->T("settings.controls.detail"))).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 21)).ColorAndOpacity(FSlateColor(HtsUiStyle::Muted())).AutoWrapText(true));
	Add(SNew(STextBlock).Text(FText::FromString(Sub->T("settings.controls.clutch_hint"))).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 21)).ColorAndOpacity(FSlateColor(HtsUiStyle::Muted())).AutoWrapText(true));
	for (int32 G = 0; G < 4; ++G)
	{
		Add(Heading(Sub->T(GroupKeys[G])));
		for (const HtsUi::BindingDefault& D : Sub->GetBindings().Defaults())
		{
			if (D.Group != Groups[G] || (D.Key1.empty() && D.Key2.empty())) continue;   // the look-around action has no key, the parked actions (lights, wipers) are not in the game yet
			const FString Action = HtsUiStyle::FromUtf8(D.Action);
			Add(BindingRow(Action, ActionName(Action)));
		}
	}
	Add(ActionRow(Sub->T("settings.controls.reset_all"), FString(), UiSetDelegate([this]() { ResetPage(); })));
	return Page;
}

void SHtsSettings::ShowCaptureOverlay(const FString& Text, bool bAsk)
{
	UHtsUiSubsystem* Sub = S();
	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);
	Column->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.f, 0.f, 0.f, 12.f))
	[
		SNew(STextBlock).Text(FText::FromString(Text)).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Display, 56)).ColorAndOpacity(FSlateColor(HtsUiStyle::Marigold())).AutoWrapText(true).Justification(ETextJustify::Center)
	];
	if (bAsk)
	{
		Column->AddSlot().AutoHeight().Padding(FMargin(0.f, 18.f, 0.f, 0.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(0.f, 0.f, 10.f, 0.f))[ SAssignNew(SwapYes, SHtsButton).Label(Sub->T("common.yes")).bCentered(true).bPrimary(true).OnClicked(UiSetDelegate([this]() { AnswerSwap(true); })) ]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(FMargin(10.f, 0.f, 0.f, 0.f))[ SAssignNew(SwapNo, SHtsButton).Label(Sub->T("common.no")).bCentered(true).OnClicked(UiSetDelegate([this]() { AnswerSwap(false); })) ]
		];
	}
	else
	{
		Column->AddSlot().AutoHeight().HAlign(HAlign_Center)
		[
			SNew(STextBlock).Text(FText::FromString(Sub->T("settings.controls.rebind_hint"))).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, 25)).ColorAndOpacity(FSlateColor(HtsUiStyle::Muted()))
		];
	}
	OverlayBox->SetContent(
		SNew(SBorder).BorderImage(HtsUiStyle::White()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Veil(0.84f))).Padding(0.f)
		[
			SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(980.f)
				[
					SNew(SBorder).BorderImage(HtsUiStyle::Rounded14()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Panel())).Padding(FMargin(48.f, 38.f))[ Column ]
				]
			]
		]);
	if (bAsk) SetInitialFocus(SwapYes);
}

void SHtsSettings::HideCaptureOverlay()
{
	OverlayBox->SetContent(SNullWidget::NullWidget);
}

void SHtsSettings::StartCapture(const FString& Action, HtsUi::BindSlot Slot)
{
	bCapturing = true;
	bAsking = false;
	CaptureAction = Action;
	CaptureSlot = Slot;
	ShowCaptureOverlay(S()->TF("settings.controls.rebind", { ActionName(Action) }), false);
	if (UHtsInputDevices* Devs = S()->GetInputDevices()) Devs->StartCapture(HtsInp::CaptureKind::Button, 30.f);   // a wheel button or a pad key is not a Slate key event: the device layer watches for it
	FSlateApplication::Get().ClearKeyboardFocus(EFocusCause::SetDirectly);
	FSlateApplication::Get().SetKeyboardFocus(SharedThis(this), EFocusCause::SetDirectly);
}

void SHtsSettings::CancelCapture(bool bTell)
{
	if (!bCapturing && !bAsking) return;
	const FString Key = CaptureAction + TEXT("|") + FString(CaptureSlot == HtsUi::BindSlot::Key1 ? TEXT("key1") : CaptureSlot == HtsUi::BindSlot::Key2 ? TEXT("key2") : TEXT("pad"));
	bCapturing = false;
	bAsking = false;
	if (UHtsInputDevices* Devs = S()->GetInputDevices()) Devs->CancelCapture();
	HideCaptureOverlay();
	if (bTell) S()->Notify("settings.controls.cancelled", TArray<FString>(), HtsUi::NoteKind::Info, 0, 2.0);
	if (const TSharedPtr<SHtsButton>* Button = SlotButtons.Find(Key)) SetInitialFocus(*Button);
}

void SHtsSettings::PollDeviceKeyCapture()
{
	UHtsInputDevices* Devs = S()->GetInputDevices();
	if (!Devs) return;
	const HtsInp::CaptureState State = Devs->GetCaptureState();
	FString Key;
	if (State == HtsInp::CaptureState::Found && Devs->GetCaptureKey(Key)) FinishCapture(Key, false);
	else if (State == HtsInp::CaptureState::TimedOut) Devs->StartCapture(HtsInp::CaptureKind::Button, 30.f);   // the slot keeps waiting until the player cancels
}

void SHtsSettings::FinishCapture(const FString& KeyName, bool bClear)
{
	UHtsUiSubsystem* Sub = S();
	std::string Other;
	const HtsUi::RebindResult R = Sub->GetBindings().Rebind(HtsUiStyle::ToUtf8(CaptureAction), CaptureSlot, bClear ? std::string() : HtsUiStyle::ToUtf8(KeyName), false, &Other);
	switch (R)
	{
	case HtsUi::RebindResult::Ok:
		Sub->BindingsEdited();
		RefreshBindingLabels();
		Sub->Notify("settings.controls.changed", { ActionName(CaptureAction), KeyLabel(bClear ? FString() : KeyName) }, HtsUi::NoteKind::Success, 0, 2.5);
		CancelCapture(false);
		break;
	case HtsUi::RebindResult::Conflict:
		AskSwap(CaptureAction, CaptureSlot, KeyName, HtsUiStyle::FromUtf8(Other));
		break;
	case HtsUi::RebindResult::Unchanged:
		CancelCapture(false);
		break;
	default:
		Sub->Notify("settings.controls.not_allowed", TArray<FString>(), HtsUi::NoteKind::Warning, 1, 2.5);
		CancelCapture(false);
		break;
	}
}

void SHtsSettings::AskSwap(const FString& Action, HtsUi::BindSlot Slot, const FString& Key, const FString& OtherAction)
{
	bCapturing = false;
	bAsking = true;
	CaptureAction = Action;
	CaptureSlot = Slot;
	SwapKey = Key;
	SwapOther = OtherAction;
	ShowCaptureOverlay(S()->TF("settings.controls.conflict", { KeyLabel(Key), ActionName(OtherAction) }), true);
}

void SHtsSettings::AnswerSwap(bool bYes)
{
	UHtsUiSubsystem* Sub = S();
	if (bYes)
	{
		std::string Other;
		if (Sub->GetBindings().Rebind(HtsUiStyle::ToUtf8(CaptureAction), CaptureSlot, HtsUiStyle::ToUtf8(SwapKey), true, &Other) == HtsUi::RebindResult::Swapped)
		{
			Sub->BindingsEdited();
			RefreshBindingLabels();
			Sub->Notify("settings.controls.swapped", { ActionName(CaptureAction), ActionName(SwapOther) }, HtsUi::NoteKind::Success, 0, 2.5);
			CancelCapture(false);
			return;
		}
		Sub->Notify("settings.controls.not_allowed", TArray<FString>(), HtsUi::NoteKind::Warning, 1, 2.5);
	}
	CancelCapture(!bYes);
}

FReply SHtsSettings::OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	SHtsScreenBase::OnPreviewKeyDown(MyGeometry, InKeyEvent);
	const FKey Key = InKeyEvent.GetKey();
	if (bAsking)
	{
		if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right) { AnswerSwap(false); return FReply::Handled(); }
		return FReply::Unhandled();   // the Yes and No buttons take Enter and the clicks
	}
	if (!bCapturing)
	{
		if (Tab == 6 && DevShifterRows.Num() > 0 && (Key == EKeys::BackSpace || Key == EKeys::Delete))
		{
			bool bOnRow = false;
			for (const TSharedPtr<SHtsRow>& Row : DevShifterRows) bOnRow = bOnRow || (Row.IsValid() && Row->HasKeyboardFocus());
			if (bOnRow) { DevUnbindFocused(); return FReply::Handled(); }
		}
		return FReply::Unhandled();
	}
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_Special_Left) { CancelCapture(true); return FReply::Handled(); }
	if (Key == EKeys::BackSpace || Key == EKeys::Delete) { FinishCapture(FString(), true); return FReply::Handled(); }
	FinishCapture(Key.GetFName().ToString(), false);
	return FReply::Handled();
}

FReply SHtsSettings::OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bCapturing) return FReply::Unhandled();
	const FKey Button = MouseEvent.GetEffectingButton();
	if (Button == EKeys::LeftMouseButton) return FReply::Handled();   // the left button keeps clicking the screen, it cannot be bound
	FinishCapture(Button.GetFName().ToString(), false);
	return FReply::Handled();
}

FReply SHtsSettings::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bCapturing) return SCompoundWidget::OnMouseWheel(MyGeometry, MouseEvent);
	FinishCapture(MouseEvent.GetWheelDelta() > 0.f ? TEXT("MouseScrollUp") : TEXT("MouseScrollDown"), false);
	return FReply::Handled();
}

// ------------------------------------------------------------------------------------------------ gameplay, accessibility, language

TSharedRef<SWidget> SHtsSettings::BuildGameplay()
{
	UHtsUiSubsystem* Sub = S();
	const TWeakObjectPtr<UHtsUiSubsystem> W = Host;
	TSharedRef<SScrollBox> Page = SNew(SScrollBox);
	const auto Add = [&Page](const TSharedRef<SWidget>& Row) { Page->AddSlot().Padding(FMargin(0.f, 0.f, 0.f, 8.f))[ Row ]; };
	Add(ChoiceRow(Sub->T("settings.gameplay.assist"),
		[W]() { UHtsUiSubsystem* U = W.Get(); return U ? U->T(UiSetAssistKeys[FMath::Clamp(U->GetSettings().Gameplay.Assist, 0, 2)]) : FString(); },
		[W](int32 Dir) { UHtsUiSubsystem* U = W.Get(); if (!U) return; int32& V = U->EditSettings().Gameplay.Assist; V = UiSetWrap(V, Dir, 3); U->SettingsEdited(EHtsUiSettingsPart::Gameplay); }));
	Add(ChoiceRow(Sub->T("settings.gameplay.economy"),
		[W]() { UHtsUiSubsystem* U = W.Get(); return U ? U->T(UiSetEconomyKeys[FMath::Clamp(U->GetSettings().Gameplay.Economy, 0, 2)]) : FString(); },
		[W](int32 Dir) { UHtsUiSubsystem* U = W.Get(); if (!U) return; int32& V = U->EditSettings().Gameplay.Economy; V = UiSetWrap(V, Dir, 3); U->SettingsEdited(EHtsUiSettingsPart::Gameplay); }));
	Add(ChoiceRow(Sub->T("settings.gameplay.hud"),
		[W]() { UHtsUiSubsystem* U = W.Get(); return U ? U->T(UiSetHudKeys[FMath::Clamp(U->GetSettings().Gameplay.Hud, 0, 1)]) : FString(); },
		[W](int32 Dir) { UHtsUiSubsystem* U = W.Get(); if (!U) return; int32& V = U->EditSettings().Gameplay.Hud; V = UiSetWrap(V, Dir, 2); U->SettingsEdited(EHtsUiSettingsPart::Gameplay); }));
	Add(ToggleRow(Sub->T("settings.gameplay.hints"),
		[W]() { UHtsUiSubsystem* U = W.Get(); return U && U->GetSettings().Gameplay.bHints; },
		[W](bool b) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Gameplay.bHints = b; U->SettingsEdited(EHtsUiSettingsPart::Gameplay); }));
	const auto GearboxNow = [W]() { const UHtsUiSubsystem* U = W.Get(); return U ? U->GetSettings().Gameplay.Gearbox : HtsUi::GearboxMode::Manual; };
	Add(ChoiceRow(Sub->T("settings.gameplay.gearbox_mode"),
		[W, GearboxNow]() { UHtsUiSubsystem* U = W.Get(); return U ? U->T(HtsUi::GearboxModeSettingsKey(GearboxNow())) : FString(); },
		[W, GearboxNow](int32 Dir) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Gameplay.Gearbox = HtsUi::NextGearboxMode(GearboxNow(), Dir); U->SettingsEdited(EHtsUiSettingsPart::Gameplay); },
		Sub->T("settings.gameplay.gearbox_mode.manual.detail"),
		[W, GearboxNow]() { UHtsUiSubsystem* U = W.Get(); if (!U) return FString(); const std::string Key = std::string(HtsUi::GearboxModeSettingsKey(GearboxNow())) + ".detail"; return U->T(Key.c_str()); }));
	Add(SliderRow(Sub->T("settings.gameplay.cab_fov"), 60.0, 110.0, 1.0,
		[W]() { UHtsUiSubsystem* U = W.Get(); return U ? U->GetSettings().Gameplay.CabFovDeg : 89.0; },
		[W](double V) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Gameplay.CabFovDeg = V; U->SettingsEdited(EHtsUiSettingsPart::Gameplay); },
		[](double V) { return FString::Printf(TEXT("%d\u00B0"), FMath::RoundToInt(static_cast<float>(V))); },
		Sub->T("settings.gameplay.cab_fov.detail")));
	Add(ToggleRow(Sub->T("settings.gameplay.look_into_turns"),
		[W]() { UHtsUiSubsystem* U = W.Get(); return U && U->GetSettings().Gameplay.bLookIntoTurns; },
		[W](bool b) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Gameplay.bLookIntoTurns = b; U->SettingsEdited(EHtsUiSettingsPart::Gameplay); },
		Sub->T("settings.gameplay.look_into_turns.detail")));
	Add(ToggleRow(Sub->T("settings.gameplay.engine_running"),
		[W]() { UHtsUiSubsystem* U = W.Get(); return U && U->GetSettings().Gameplay.bEngineRunning; },
		[W](bool b) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Gameplay.bEngineRunning = b; U->SettingsEdited(EHtsUiSettingsPart::Gameplay); }));
	Add(ToggleRow(Sub->T("settings.gameplay.mirrors"),
		[W]() { UHtsUiSubsystem* U = W.Get(); return U && U->GetSettings().Gameplay.bMirrors; },
		[W](bool b) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Gameplay.bMirrors = b; U->SettingsEdited(EHtsUiSettingsPart::Gameplay); }));
	Add(ToggleRow(Sub->T("settings.gameplay.map_tilt"),
		[W]() { UHtsUiSubsystem* U = W.Get(); return U && U->GetSettings().Gameplay.bMapTilt; },
		[W](bool b) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Gameplay.bMapTilt = b; U->SettingsEdited(EHtsUiSettingsPart::Gameplay); }));
	Add(ActionRow(Sub->T("settings.reset_tab"), FString(), UiSetDelegate([this]() { ResetPage(); })));
	return Page;
}

TSharedRef<SWidget> SHtsSettings::BuildAccess()
{
	UHtsUiSubsystem* Sub = S();
	const TWeakObjectPtr<UHtsUiSubsystem> W = Host;
	TSharedRef<SScrollBox> Page = SNew(SScrollBox);
	const auto Add = [&Page](const TSharedRef<SWidget>& Row) { Page->AddSlot().Padding(FMargin(0.f, 0.f, 0.f, 8.f))[ Row ]; };
	// the menu and text sizes rebuild the screens, so the page is reopened at once on the same tab
	const auto Resize = [this, W](double HtsUi::AccessSettings::* Member, double V)
	{
		UHtsUiSubsystem* U = W.Get();
		if (!U) return;
		U->EditSettings().Access.*Member = V;
		U->SetSettingsTab(Tab);
		U->SettingsEdited(EHtsUiSettingsPart::Access);
	};
	Add(SliderRow(Sub->T("settings.access.ui_scale"), 0.8, 1.6, 0.05,
		[W]() { UHtsUiSubsystem* U = W.Get(); return U ? U->GetSettings().Access.UiScale : 1.0; },
		[Resize](double V) { Resize(&HtsUi::AccessSettings::UiScale, V); },
		[](double V) { return UiSetPercent(V); }, Sub->T("settings.access.detail.scale")));
	Add(SliderRow(Sub->T("settings.access.text_scale"), 0.8, 1.6, 0.05,
		[W]() { UHtsUiSubsystem* U = W.Get(); return U ? U->GetSettings().Access.TextScale : 1.0; },
		[Resize](double V) { Resize(&HtsUi::AccessSettings::TextScale, V); },
		[](double V) { return UiSetPercent(V); }, Sub->T("settings.access.detail.scale")));
	Add(SliderRow(Sub->T("settings.access.hud_opacity"), 0.3, 1.0, 0.05,
		[W]() { UHtsUiSubsystem* U = W.Get(); return U ? U->GetSettings().Access.HudOpacity : 1.0; },
		[W](double V) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Access.HudOpacity = V; U->SettingsEdited(EHtsUiSettingsPart::Access); },
		[](double V) { return UiSetPercent(V); }));
	Add(ChoiceRow(Sub->T("settings.access.colour_blind"),
		[W]() { UHtsUiSubsystem* U = W.Get(); return U ? U->T(UiSetBlindKeys[FMath::Clamp(U->GetSettings().Access.ColourBlind, 0, 3)]) : FString(); },
		[W](int32 Dir) { UHtsUiSubsystem* U = W.Get(); if (!U) return; int32& V = U->EditSettings().Access.ColourBlind; V = UiSetWrap(V, Dir, 4); U->SettingsEdited(EHtsUiSettingsPart::Access); }));
	Add(ToggleRow(Sub->T("settings.access.subtitles"),
		[W]() { UHtsUiSubsystem* U = W.Get(); return U && U->GetSettings().Access.bSubtitles; },
		[W](bool b) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Access.bSubtitles = b; U->SettingsEdited(EHtsUiSettingsPart::Access); }));
	Add(ToggleRow(Sub->T("settings.access.reduce_motion"),
		[W]() { UHtsUiSubsystem* U = W.Get(); return U && U->GetSettings().Access.bReduceMotion; },
		[W](bool b) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Access.bReduceMotion = b; U->SettingsEdited(EHtsUiSettingsPart::Access); }));
	Add(ToggleRow(Sub->T("settings.access.high_contrast"),
		[W]() { UHtsUiSubsystem* U = W.Get(); return U && U->GetSettings().Access.bHighContrast; },
		[W](bool b) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Access.bHighContrast = b; U->SettingsEdited(EHtsUiSettingsPart::Access); }));
	Add(ActionRow(Sub->T("settings.reset_tab"), FString(), UiSetDelegate([this]() { ResetPage(); })));
	return Page;
}

TSharedRef<SWidget> SHtsSettings::BuildLanguage()
{
	UHtsUiSubsystem* Sub = S();
	const TWeakObjectPtr<UHtsUiSubsystem> W = Host;
	TSharedRef<SScrollBox> Page = SNew(SScrollBox);
	const auto Add = [&Page](const TSharedRef<SWidget>& Row) { Page->AddSlot().Padding(FMargin(0.f, 0.f, 0.f, 8.f))[ Row ]; };
	Add(ChoiceRow(Sub->T("settings.language.language"),
		[W]()
		{
			UHtsUiSubsystem* U = W.Get();
			if (!U) return FString();
			// each language is written in itself, whatever the menu language is
			return U->GetSettings().Language.Language == HtsUi::Lang::Hi ? HtsUiStyle::FromUtf8(U->GetStrings().Get("settings.language.hi", HtsUi::Lang::Hi)) : HtsUiStyle::FromUtf8(U->GetStrings().Get("settings.language.en", HtsUi::Lang::En));
		},
		[this, W](int32)
		{
			UHtsUiSubsystem* U = W.Get();
			if (!U) return;
			HtsUi::Lang& L = U->EditSettings().Language.Language;
			L = L == HtsUi::Lang::Hi ? HtsUi::Lang::En : HtsUi::Lang::Hi;
			U->SetSettingsTab(Tab);
			U->SettingsEdited(EHtsUiSettingsPart::Language);
		},
		Sub->T("settings.language.detail")));
	Add(ToggleRow(Sub->T("settings.language.digits"),
		[W]() { UHtsUiSubsystem* U = W.Get(); return U && U->GetSettings().Language.bDevanagariDigits; },
		[this, W](bool b) { UHtsUiSubsystem* U = W.Get(); if (!U) return; U->EditSettings().Language.bDevanagariDigits = b; U->SetSettingsTab(Tab); U->SettingsEdited(EHtsUiSettingsPart::Language); }));
	return Page;
}

void SHtsSettings::ResetPage()
{
	UHtsUiSubsystem* Sub = S();
	if (!Sub) return;
	HtsUi::Settings& E = Sub->EditSettings();
	switch (Tab)
	{
	case 0:
	{
		const HtsUi::GraphicsSettings Keep = E.Graphics;   // the window and the resolution stay: resetting must not change the screen under the player
		E.Graphics = HtsUi::GraphicsSettings();
		E.Graphics.WindowModeValue = Keep.WindowModeValue;
		E.Graphics.ResX = Keep.ResX;
		E.Graphics.ResY = Keep.ResY;
		Sub->GetPresets().Apply(E.Graphics, HtsUi::PresetEpic);
		Sub->SettingsEdited(EHtsUiSettingsPart::Graphics);
		break;
	}
	case 1: E.Audio = HtsUi::AudioSettings(); Sub->SettingsEdited(EHtsUiSettingsPart::Audio); break;
	case 2:
		E.Controls = HtsUi::ControlSettings();   // the devices (wheel, pedals) are not in the settings file: Settings > Devices has its own reset per device
		Sub->GetBindings().ResetAll();
		Sub->BindingsEdited();
		Sub->SettingsEdited(EHtsUiSettingsPart::Controls);
		break;
	case 3: E.Gameplay = HtsUi::GameplaySettings(); Sub->SettingsEdited(EHtsUiSettingsPart::Gameplay); break;
	case 4: E.Access = HtsUi::AccessSettings(); Sub->SetSettingsTab(Tab); Sub->SettingsEdited(EHtsUiSettingsPart::Access); return;
	default: return;
	}
	SetTab(Tab);   // the rows show the new values
}
