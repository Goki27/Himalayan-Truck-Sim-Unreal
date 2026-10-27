// Settings > Devices: wheels, pedals, shifters and force feedback. The device layer is Input/ (UHtsInputDevices and its core, the input-devices session); this file is only the page: the list of devices,
// "press the pedal you want" for each role, a live bar, the calibration, the steering and force feedback sliders and the reset of a device. Every change goes through the profile of the device layer
// (SetProfile sanitises it and saves it), so what the page shows is always what the game uses. The text of every line is in Data/Ui/strings.json (input.*, en + hi).
#include "UI/SHtsSettingsScreen.h"

#include "Input/HtsInputDevices.h"
#include "UI/Core/HtsUiDevices.h"
#include "UI/HtsUiStyle.h"
#include "UI/HtsUiSubsystem.h"
#include "UI/SHtsUiControls.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	constexpr int32 DevRoleCount = static_cast<int32>(HtsInp::Role::Count);

	UHtsInputDevices* DevOf(const UHtsUiSubsystem* S) { return S ? S->GetInputDevices() : nullptr; }

	const HtsInp::AxisBinding* DevBinding(const HtsInp::InputProfile& P, int32 Role)
	{
		const auto It = P.Axes.find(static_cast<HtsInp::Role>(Role));
		return It == P.Axes.end() ? nullptr : &It->second;
	}

	FSimpleDelegate DevDelegate(TFunction<void()> Fn) { return FSimpleDelegate::CreateLambda([Fn]() { Fn(); }); }

	/** The translated kind of a device ("Steering wheel (USB)" / its Hindi name); the name of the device database stays as the fallback. */
	FString DevName(const UHtsUiSubsystem* Sub, const FHtsDeviceRow& Row)
	{
		const FString Text = Sub->T(HtsInp::KindTextKey(Row.Kind));
		return Text.StartsWith(TEXT("!")) ? Row.Name : Text;
	}

	FString DevPercent(double V) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(static_cast<float>(V * 100.0))); }
	FString DevNumber(double V) { return FString::Printf(TEXT("%.2f"), V); }
}

// ------------------------------------------------------------------------------------------------ words

FString SHtsSettings::DevRoleName(int32 Role) const
{
	const std::string Key = HtsUi::Devices::RoleTextKey(HtsInp::RoleName(static_cast<HtsInp::Role>(Role)));
	return Key.empty() ? FString() : S()->T(Key.c_str());
}

FString SHtsSettings::DevSourceLabel(const FString& Device, const FString& Key) const
{
	UHtsUiSubsystem* Sub = S();
	if (Device.IsEmpty()) return KeyLabel(Key);   // a plain engine key (a pad trigger): the name the key table uses
	FString Name = Device;
	if (const UHtsInputDevices* Devs = DevOf(Sub))
		for (const FHtsDeviceRow& Row : Devs->GetDevices()) if (Row.Id == Device) Name = DevName(Sub, Row);
	const HtsUi::Devices::KeyParts Parts = HtsUi::Devices::ParseDeviceKey(HtsUiStyle::ToUtf8(Key));
	FString What = Key;
	if (Parts.Kind == HtsUi::Devices::KeyKind::Hat)
		What = Sub->TF(HtsUi::Devices::KindTextKey(Parts.Kind), { FString::FromInt(Parts.Index), Sub->T(HtsUi::Devices::DirectionTextKey(Parts.Direction)) });
	else if (Parts.Kind != HtsUi::Devices::KeyKind::Other)
		What = Sub->TF(HtsUi::Devices::KindTextKey(Parts.Kind), { FString::FromInt(Parts.Index) });
	return Name + TEXT(" - ") + What;
}

FString SHtsSettings::DevBoundLabel(int32 Role) const
{
	const UHtsInputDevices* Devs = DevOf(S());
	const HtsInp::AxisBinding* B = Devs ? DevBinding(Devs->GetProfile(), Role) : nullptr;
	if (!B) return S()->T("input.role.unbound");
	return DevSourceLabel(HtsUiStyle::FromUtf8(B->Src.Device), HtsUiStyle::FromUtf8(B->Src.Key));
}

// ------------------------------------------------------------------------------------------------ the page

TSharedRef<SWidget> SHtsSettings::BuildDevices()
{
	UHtsUiSubsystem* Sub = S();
	const TWeakObjectPtr<UHtsUiSubsystem> W = Host;
	TSharedRef<SScrollBox> Page = SNew(SScrollBox);
	const auto Add = [&Page](const TSharedRef<SWidget>& Row, float Below = 8.f) { Page->AddSlot().Padding(FMargin(0.f, 0.f, 0.f, Below))[ Row ]; };
	const auto Muted = [](const FString& Text, int32 Size = 22) { return SNew(STextBlock).Text(FText::FromString(Text)).Font(HtsUiStyle::Font(HtsUiStyle::EFont::Ui, Size)).ColorAndOpacity(FSlateColor(HtsUiStyle::Muted())).AutoWrapText(true); };
	const TWeakObjectPtr<UHtsInputDevices> WeakDevs = DevOf(Sub);
	const TArray<FHtsDeviceRow> Rows = WeakDevs.IsValid() ? WeakDevs->GetDevices() : TArray<FHtsDeviceRow>();
	DevListSig = DevSignature();

	Add(Heading(Sub->T("input.devices.title")));
	Add(SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(DevStatus); }).Visibility_Lambda([this]() { return DevStatus.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
		.Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiSemi, 24)).ColorAndOpacity(FSlateColor(HtsUiStyle::Marigold())).AutoWrapText(true));

	// ---- what is plugged in
	bool bAnyForce = false, bAnyWheel = false;
	if (Rows.Num() == 0) Add(Muted(Sub->T("input.devices.none")));
	for (int32 I = 0; I < Rows.Num(); ++I)
	{
		const FHtsDeviceRow& R = Rows[I];
		bAnyForce = bAnyForce || R.bForceFeedback;
		bAnyWheel = bAnyWheel || R.Kind == HtsInp::DeviceKind::Wheel;
		const FString Line = FString::Printf(TEXT("%s    %s    %s"), *DevName(Sub, R), *Sub->TF("input.devices.slot", { FString::FromInt(FMath::Max(0, R.Slot) + 1) }), R.bConnected ? *Sub->T("input.devices.connected") : *Sub->T("input.devices.disconnected"));
		Add(SNew(STextBlock).Text(FText::FromString(Line)).Font(HtsUiStyle::Font(HtsUiStyle::EFont::UiSemi, 25)).ColorAndOpacity(FSlateColor(R.bConnected ? HtsUiStyle::Cream() : HtsUiStyle::Muted())), 4.f);
		const FString Id = R.Id;
		Add(SNew(SHtsRow).Kind(EHtsRowKind::Action).Label(Sub->T("input.devices.reset")).Value_Lambda([this, I]() { return DevResetAsk == I ? S()->T("common.yes") : FString(); })
			.OnActivate(DevDelegate([this, I, Id]()
			{
				if (DevResetAsk != I) { DevResetAsk = I; DetailText = S()->T("input.devices.reset_confirm"); return; }
				DevResetAsk = -1;
				DetailText.Reset();
				if (UHtsInputDevices* D = DevOf(S())) D->ResetDevice(Id);
				SetTab(Tab);
			}))
			.OnFocused(SHtsRow::FOnDetail::CreateLambda([this](const FString& D) { DetailText = D; DevResetAsk = -1; })));
	}

	// ---- the controls: press the pedal you want
	Add(Heading(Sub->T("settings.tab.controls")));
	for (int32 Role = 0; Role < DevRoleCount; ++Role)
	{
		const HtsInp::Role R = static_cast<HtsInp::Role>(Role);
		const bool bBipolar = HtsInp::RoleMode(R) == HtsInp::AxisMode::Bipolar;
		Add(SNew(SHtsRow).Kind(EHtsRowKind::Action).Label(DevRoleName(Role))
			.Value_Lambda([this, Role]() { return DevRole == Role ? S()->T("input.bind.cancel") : DevBoundLabel(Role); })
			.OnActivate(DevDelegate([this, Role]() { DevAssign(Role); }))
			.OnFocused(SHtsRow::FOnDetail::CreateLambda([this](const FString& D) { DetailText = D; })), 4.f);

		// below a bound role: the live bar, the calibration and its sliders (hidden while the role has no control)
		const auto Bound = [WeakDevs, Role]() { return WeakDevs.IsValid() && DevBinding(WeakDevs->GetProfile(), Role) != nullptr; };
		const auto Edit = [this, Role](TFunction<void(HtsInp::AxisCal&)> Fn) { DevEditAxis(Role, Fn); };
		const auto CalOf = [WeakDevs, Role]() { const HtsInp::AxisBinding* B = WeakDevs.IsValid() ? DevBinding(WeakDevs->GetProfile(), Role) : nullptr; return B ? B->Cal : HtsInp::AxisCal(); };
		TSharedRef<SVerticalBox> Group = SNew(SVerticalBox).Visibility_Lambda([Bound]() { return Bound() ? EVisibility::Visible : EVisibility::Collapsed; });
		Group->AddSlot().AutoHeight().Padding(FMargin(26.f, 0.f, 0.f, 6.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(FMargin(0.f, 0.f, 18.f, 0.f))[ SNew(SBox).WidthOverride(260.f)[ Muted(Sub->T("input.calib.live")) ] ]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SHtsBar).Height(16.f).Fraction_Lambda([this, Role, bBipolar]() { return static_cast<float>(DevLive(Role, bBipolar)); }).FillColour(HtsUiStyle::Leaf())
			]
		];
		Group->AddSlot().AutoHeight().Padding(FMargin(26.f, 0.f, 0.f, 4.f))
		[
			SNew(SHtsRow).Kind(EHtsRowKind::Action).Label(Sub->T("input.calib.title")).Value_Lambda([this, Role]() { return bDevLearning && DevRole == Role ? S()->T("common.ok") : FString(); })
				.OnActivate(DevDelegate([this, Role]() { DevCalibrate(Role); }))
				.OnFocused(SHtsRow::FOnDetail::CreateLambda([this, bBipolar](const FString&) { DetailText = S()->T(bBipolar ? "input.calib.wheel" : "input.calib.pedal"); }))
		];
		Group->AddSlot().AutoHeight().Padding(FMargin(26.f, 0.f, 0.f, 4.f))
		[
			SliderRow(Sub->T("input.calib.deadzone"), 0.0, 0.5, 0.01, [CalOf]() { return CalOf().Deadzone; }, [Edit](double V) { Edit([V](HtsInp::AxisCal& C) { C.Deadzone = V; }); }, [](double V) { return DevPercent(V); })
		];
		Group->AddSlot().AutoHeight().Padding(FMargin(26.f, 0.f, 0.f, 4.f))
		[
			SliderRow(Sub->T("input.calib.saturation"), 0.5, 1.0, 0.01, [CalOf]() { return CalOf().Saturation; }, [Edit](double V) { Edit([V](HtsInp::AxisCal& C) { C.Saturation = V; }); }, [](double V) { return DevPercent(V); })
		];
		Group->AddSlot().AutoHeight().Padding(FMargin(26.f, 0.f, 0.f, 4.f))
		[
			SliderRow(Sub->T("input.calib.curve"), 0.3, 3.0, 0.05, [CalOf]() { return CalOf().Curve; }, [Edit](double V) { Edit([V](HtsInp::AxisCal& C) { C.Curve = V; }); }, [](double V) { return DevNumber(V); })
		];
		Group->AddSlot().AutoHeight().Padding(FMargin(26.f, 0.f, 0.f, 12.f))
		[
			ToggleRow(Sub->T("input.calib.invert"), [CalOf]() { return CalOf().bInvert; }, [Edit](bool b) { Edit([b](HtsInp::AxisCal& C) { C.bInvert = b; }); })
		];
		Add(Group, 0.f);
	}

	// ---- the gear lever: one row per control, pressed to assign, Backspace clears
	DevShifterRows.Reset();
	DevShifterCodes.Reset();
	if (Rows.Num() > 0)
	{
		Add(Heading(Sub->T("input.shifter.title")));
		const auto ShifterRow = [&](int32 Control, int32 Position, const FString& Label)
		{
			const int32 Code = Control * 16 + Position;
			TSharedPtr<SHtsRow> Row;
			TSharedRef<SWidget> Wrapped = SNew(SBox).Visibility_Lambda([WeakDevs, Control, Position]()
			{
				if (Control != 0 || !WeakDevs.IsValid()) return EVisibility::Visible;
				return static_cast<size_t>(Position) <= WeakDevs->GetProfile().Shifter.Gates.size() + 1 ? EVisibility::Visible : EVisibility::Collapsed;   // the next free gate shows up after the last one
			})
			[
				SAssignNew(Row, SHtsRow).Kind(EHtsRowKind::Action).Label(Label)
					.Value_Lambda([this, Control, Position]() { return DevShifterControl == Control && DevShifterPos == Position ? S()->T("input.bind.cancel") : DevShifterLabel(Control, Position); })
					.OnActivate(DevDelegate([this, Control, Position]() { DevAssignShifter(Control, Position); }))
					.OnFocused(SHtsRow::FOnDetail::CreateLambda([this](const FString&) { DetailText = S()->T("settings.controls.rebind_hint"); }))
			];
			DevShifterRows.Add(Row);
			DevShifterCodes.Add(Code);
			Add(Wrapped, 4.f);
		};
		for (int32 Pos = 1; Pos <= 8; ++Pos) ShifterRow(0, Pos, Sub->TF("input.shifter.gate", { FString::FromInt(Pos) }));
		ShifterRow(1, 0, Sub->T("input.shifter.reverse"));
		ShifterRow(2, 0, Sub->T("input.shifter.range"));
		ShifterRow(3, 0, Sub->T("input.shifter.splitter"));
	}

	// ---- the steering wheel itself
	const auto EditProfile = [this](TFunction<void(HtsInp::InputProfile&)> Fn) { DevEditProfile(Fn); };
	const auto SteerOf = [WeakDevs]() { return WeakDevs.IsValid() ? WeakDevs->GetProfile().Steer : HtsInp::SteerConfig(); };
	TSharedRef<SVerticalBox> Steer = SNew(SVerticalBox).Visibility_Lambda([WeakDevs]() { return WeakDevs.IsValid() && DevBinding(WeakDevs->GetProfile(), 0) ? EVisibility::Visible : EVisibility::Collapsed; });
	Steer->AddSlot().AutoHeight()[ Heading(Sub->T("input.role.steer")) ];
	Steer->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
	[
		SliderRow(Sub->T("input.steer.lock"), 180.0, 1080.0, 10.0, [SteerOf]() { return SteerOf().LockToLockDeg; }, [EditProfile](double V) { EditProfile([V](HtsInp::InputProfile& P) { P.Steer.LockToLockDeg = V; }); },
			[Sub](double V) { return Sub->TF("input.steer.degrees", { FString::FromInt(FMath::RoundToInt(static_cast<float>(V))) }); })
	];
	Steer->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
	[
		SliderRow(Sub->T("input.steer.range"), 90.0, 2520.0, 10.0, [SteerOf]() { return SteerOf().DeviceRangeDeg; }, [EditProfile](double V) { EditProfile([V](HtsInp::InputProfile& P) { P.Steer.DeviceRangeDeg = V; }); },
			[Sub](double V) { return Sub->TF("input.steer.degrees", { FString::FromInt(FMath::RoundToInt(static_cast<float>(V))) }); })
	];
	Steer->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 8.f))
	[
		ToggleRow(Sub->T("input.steer.speed"), [SteerOf]() { return SteerOf().bSpeedSensitive; }, [EditProfile](bool b) { EditProfile([b](HtsInp::InputProfile& P) { P.Steer.bSpeedSensitive = b; }); })
	];
	Add(Steer, 0.f);

	// ---- force feedback and vibration
	const auto FfbOf = [WeakDevs]() { return WeakDevs.IsValid() ? WeakDevs->GetProfile().Ffb : HtsInp::FfbSettings(); };
	const auto FfbSlider = [&](const char* LabelKey, double Min, double Max, double HtsInp::FfbSettings::* Member)
	{
		Add(SliderRow(Sub->T(LabelKey), Min, Max, 0.05, [FfbOf, Member]() { return FfbOf().*Member; }, [EditProfile, Member](double V) { EditProfile([V, Member](HtsInp::InputProfile& P) { P.Ffb.*Member = V; }); }, [](double V) { return DevPercent(V); }));
	};
	Add(Heading(Sub->T("input.ffb.title")));
	if (bAnyWheel && !bAnyForce) Add(Muted(Sub->T("input.ffb.unsupported")));
	if (bAnyForce)
	{
		Add(ToggleRow(Sub->T("input.ffb.enabled"), [FfbOf]() { return FfbOf().bEnabled; }, [EditProfile](bool b) { EditProfile([b](HtsInp::InputProfile& P) { P.Ffb.bEnabled = b; }); }));
		FfbSlider("input.ffb.strength", 0.0, 1.0, &HtsInp::FfbSettings::Strength);
		FfbSlider("input.ffb.self_align", 0.0, 2.0, &HtsInp::FfbSettings::SelfAlign);
		FfbSlider("input.ffb.road", 0.0, 1.0, &HtsInp::FfbSettings::Road);
		FfbSlider("input.ffb.engine", 0.0, 1.0, &HtsInp::FfbSettings::Engine);
		FfbSlider("input.ffb.curb", 0.0, 1.0, &HtsInp::FfbSettings::Curb);
		FfbSlider("input.ffb.collision", 0.0, 1.0, &HtsInp::FfbSettings::Collision);
		FfbSlider("input.ffb.damping", 0.0, 1.0, &HtsInp::FfbSettings::Damping);
		FfbSlider("input.ffb.spring", 0.0, 1.0, &HtsInp::FfbSettings::Spring);
		FfbSlider("input.ffb.limit", 0.2, 0.9, &HtsInp::FfbSettings::MaxForce);
		Add(ToggleRow(Sub->T("input.ffb.invert"), [FfbOf]() { return FfbOf().bInvert; }, [EditProfile](bool b) { EditProfile([b](HtsInp::InputProfile& P) { P.Ffb.bInvert = b; }); }));
		Add(SNew(SBox).Visibility_Lambda([WeakDevs]() { return WeakDevs.IsValid() && WeakDevs->WasForceClipped() ? EVisibility::Visible : EVisibility::Collapsed; })[ Muted(Sub->T("input.ffb.clipping")) ]);
	}
	FfbSlider("input.pad.vibration", 0.0, 1.0, &HtsInp::FfbSettings::PadVibration);
	return Page;
}

FString SHtsSettings::DevSignature() const
{
	FString Sig;
	if (const UHtsInputDevices* Devs = DevOf(S()))
		for (const FHtsDeviceRow& R : Devs->GetDevices()) Sig += R.Id + (R.bConnected ? TEXT("+") : TEXT("-")) + TEXT(";");
	return Sig;
}

double SHtsSettings::DevLive(int32 Role, bool bBipolar) const
{
	const UHtsInputDevices* Devs = DevOf(S());
	const HtsInp::AxisBinding* B = Devs ? DevBinding(Devs->GetProfile(), Role) : nullptr;
	if (!B) return 0.0;
	double Raw = 0.0;
	const std::string Key = HtsInp::ResolveKey(B->Src, Devs->GetSlots());
	if (Key.empty() || !Devs->GetRaw(HtsUiStyle::FromUtf8(Key), Raw)) return 0.0;
	return HtsUi::Devices::LiveFraction(HtsInp::Normalise(B->Cal, Raw), bBipolar);
}

// ------------------------------------------------------------------------------------------------ editing

void SHtsSettings::DevEditProfile(TFunction<void(HtsInp::InputProfile&)> Fn)
{
	UHtsInputDevices* Devs = DevOf(S());
	if (!Devs) return;
	HtsInp::InputProfile P = Devs->GetProfile();
	Fn(P);
	Devs->SetProfile(P);
}

void SHtsSettings::DevEditAxis(int32 Role, TFunction<void(HtsInp::AxisCal&)> Fn)
{
	DevEditProfile([Role, Fn](HtsInp::InputProfile& P)
	{
		const auto It = P.Axes.find(static_cast<HtsInp::Role>(Role));
		if (It != P.Axes.end()) Fn(It->second.Cal);
	});
}

void SHtsSettings::DevCancel(bool bTell)
{
	if (UHtsInputDevices* Devs = DevOf(S()))
		if ((DevRole >= 0 && !bDevLearning) || DevShifterControl >= 0) Devs->CancelCapture();
	DevRole = -1;
	DevShifterControl = -1;
	bDevLearning = false;
	if (bTell && S()) DevStatus = S()->T("input.bind.cancel");
	else DevStatus.Reset();
}

void SHtsSettings::DevAssign(int32 Role)
{
	UHtsUiSubsystem* Sub = S();
	UHtsInputDevices* Devs = DevOf(Sub);
	if (!Devs) return;
	if (DevRole == Role && !bDevLearning) { DevCancel(true); return; }
	DevCancel(false);
	DevRole = Role;
	Devs->StartCapture(HtsInp::CaptureKind::Axis);
	DevStatus = Sub->TF("input.bind.axis_prompt", { DevRoleName(Role) });
}

void SHtsSettings::DevCalibrate(int32 Role)
{
	UHtsUiSubsystem* Sub = S();
	UHtsInputDevices* Devs = DevOf(Sub);
	const HtsInp::AxisBinding* B = Devs ? DevBinding(Devs->GetProfile(), Role) : nullptr;
	if (!B) return;
	if (bDevLearning && DevRole == Role)
	{
		// the second press: the travel that was seen becomes the range of the axis, the player's other settings stay
		HtsInp::AxisCal Found;
		const bool bOk = Devs->FinishLearn(static_cast<HtsInp::Role>(Role), Found);
		bDevLearning = false;
		DevRole = -1;
		if (bOk)
		{
			DevEditAxis(Role, [Found](HtsInp::AxisCal& C) { C.RawMin = Found.RawMin; C.RawMax = Found.RawMax; C.RawCentre = Found.RawCentre; C.bCentreSet = Found.bCentreSet; });
			DevStatus = Sub->T("input.calib.done");
		}
		else DevStatus = Sub->T("input.calib.failed");
		return;
	}
	DevCancel(false);
	const std::string Key = HtsInp::ResolveKey(B->Src, Devs->GetSlots());
	if (Key.empty()) { DevStatus = Sub->T("input.devices.disconnected"); return; }
	Devs->BeginLearn(HtsUiStyle::FromUtf8(Key));
	DevRole = Role;
	bDevLearning = true;
	DevStatus = Sub->T(HtsInp::RoleMode(static_cast<HtsInp::Role>(Role)) == HtsInp::AxisMode::Bipolar ? "input.calib.wheel" : "input.calib.pedal");
}

FString SHtsSettings::DevShifterLabel(int32 Control, int32 Position) const
{
	const UHtsInputDevices* Devs = DevOf(S());
	if (!Devs) return S()->T("input.role.unbound");
	const HtsInp::ShifterBinding& B = Devs->GetProfile().Shifter;
	const HtsInp::Source* Src = nullptr;
	switch (static_cast<HtsInp::ShifterControl>(Control))
	{
	case HtsInp::ShifterControl::Gate: if (Position >= 1 && static_cast<size_t>(Position) <= B.Gates.size()) Src = &B.Gates[Position - 1]; break;
	case HtsInp::ShifterControl::Reverse: Src = &B.Reverse; break;
	case HtsInp::ShifterControl::Range: Src = &B.Range; break;
	case HtsInp::ShifterControl::Split: Src = &B.Split; break;
	}
	if (!Src || Src->Empty()) return S()->T("input.role.unbound");
	return DevSourceLabel(HtsUiStyle::FromUtf8(Src->Device), HtsUiStyle::FromUtf8(Src->Key));
}

void SHtsSettings::DevAssignShifter(int32 Control, int32 Position)
{
	UHtsUiSubsystem* Sub = S();
	UHtsInputDevices* Devs = DevOf(Sub);
	if (!Devs) return;
	if (DevShifterControl == Control && DevShifterPos == Position) { DevCancel(true); return; }
	DevCancel(false);
	DevShifterControl = Control;
	DevShifterPos = Position;
	Devs->StartCapture(HtsInp::CaptureKind::Button);
	DevStatus = Sub->T("input.bind.button_prompt");
}

void SHtsSettings::DevUnbindFocused()
{
	UHtsInputDevices* Devs = DevOf(S());
	if (!Devs) return;
	for (int32 I = 0; I < DevShifterRows.Num(); ++I)
	{
		if (!DevShifterRows[I].IsValid() || !DevShifterRows[I]->HasKeyboardFocus()) continue;
		HtsInp::InputProfile P = Devs->GetProfile();
		if (HtsInp::UnbindShifter(P, static_cast<HtsInp::ShifterControl>(DevShifterCodes[I] / 16))) Devs->SetProfile(P);   // a gate: the last one goes
		DevStatus.Reset();
		return;
	}
}

void SHtsSettings::DevicesTick()
{
	UHtsUiSubsystem* Sub = S();
	UHtsInputDevices* Devs = DevOf(Sub);
	if (!Devs) return;
	if (DevRole >= 0 && !bDevLearning)
	{
		const HtsInp::CaptureState State = Devs->GetCaptureState();
		if (State == HtsInp::CaptureState::TimedOut) { DevRole = -1; DevStatus = Sub->T("input.bind.timeout"); }
		else if (State == HtsInp::CaptureState::Found)
		{
			HtsInp::Source Src;
			double Rest = 0.0, Active = 0.0;
			const int32 Role = DevRole;
			DevRole = -1;
			if (Devs->GetCaptureResult(Src, Rest, Active))
			{
				HtsInp::InputProfile P = Devs->GetProfile();
				HtsInp::AxisCal Cal;
				if (const HtsInp::AxisBinding* Old = DevBinding(P, Role)) Cal = Old->Cal;
				Cal.Mode = HtsInp::RoleMode(static_cast<HtsInp::Role>(Role));
				if (Cal.Mode == HtsInp::AxisMode::Pedal) { Cal.RawMin = Rest; Cal.RawMax = Active; }   // a pedal that reads +1 at rest is reversed by this
				std::vector<int32> HadIt;
				for (const auto& Pair : P.Axes) if (Pair.second.Src == Src && static_cast<int32>(Pair.first) != Role) HadIt.push_back(static_cast<int32>(Pair.first));
				HtsInp::BindAxis(P, static_cast<HtsInp::Role>(Role), Src, Cal);
				Devs->SetProfile(P);
				const FString Label = DevSourceLabel(HtsUiStyle::FromUtf8(Src.Device), HtsUiStyle::FromUtf8(Src.Key));
				DevStatus = HadIt.empty() ? Sub->TF("input.bind.found", { Label }) : Sub->TF("input.bind.moved", { Label, DevRoleName(HadIt[0]), DevRoleName(Role) });
			}
		}
	}
	if (DevShifterControl >= 0)
	{
		const HtsInp::CaptureState State = Devs->GetCaptureState();
		if (State == HtsInp::CaptureState::TimedOut) { DevShifterControl = -1; DevStatus = Sub->T("input.bind.timeout"); }
		else if (State == HtsInp::CaptureState::Found)
		{
			HtsInp::Source Src;
			double Rest = 0.0, Active = 0.0;
			const int32 Control = DevShifterControl, Pos = DevShifterPos;
			DevShifterControl = -1;
			if (Devs->GetCaptureResult(Src, Rest, Active))
			{
				HtsInp::InputProfile P = Devs->GetProfile();
				const std::vector<std::string> Refused = HtsInp::BindShifter(P, static_cast<HtsInp::ShifterControl>(Control), Pos, Src);
				const FString Label = DevSourceLabel(HtsUiStyle::FromUtf8(Src.Device), HtsUiStyle::FromUtf8(Src.Key));
				if (Refused.empty()) { Devs->SetProfile(P); DevStatus = Sub->TF("input.bind.found", { Label }); }
				else DevStatus = HtsUiStyle::FromUtf8(Refused[0]);   // the device layer says why (a control that another job uses is refused, not moved)
			}
		}
	}
	// a device that was plugged in or pulled out: the page is built again (not while something is being assigned or calibrated)
	if (DevRole < 0 && DevShifterControl < 0 && !bDevLearning && DevSignature() != DevListSig) SetTab(Tab);
}
