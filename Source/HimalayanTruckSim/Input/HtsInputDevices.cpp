#include "Input/HtsInputDevices.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Widgets/SWindow.h"

#include "Input/HtsDirectInput.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsApplication.h"
#include <atomic>
#endif

DEFINE_LOG_CATEGORY_STATIC(LogHtsInput, Log, All);

#if PLATFORM_WINDOWS
/** Windows sends WM_DEVICECHANGE to every top-level window when a device is plugged in or pulled out. This only raises a flag; the scan runs on the game thread at the next
 *  tick, when HtsInp::ScanSchedule allows it. It never swallows the message: the engine's own pad input reacts to the same one. */
class FHtsDeviceChangeListener : public IWindowsMessageHandler
{
public:
	virtual bool ProcessMessage(HWND, uint32 Msg, WPARAM, LPARAM, int32&) override
	{
		if (Msg == WM_DEVICECHANGE) bChanged.store(true);
		return false;
	}
	bool Consume() { return bChanged.exchange(false); }

private:
	std::atomic<bool> bChanged{ false };
};
#endif

namespace
{
	FString InpToFString(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }
	std::string InpToStd(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }

	/** Engine keys that carry a calibrated-able analogue value without being one of ours: the pad's sticks and triggers and, when their plugins are on, the racing wheel and flight stick keys. */
	const TArray<FName>& InpExtraAxisKeys()
	{
		static const TArray<FName> Names = {
			"Gamepad_LeftX", "Gamepad_LeftY", "Gamepad_RightX", "Gamepad_RightY", "Gamepad_LeftTriggerAxis", "Gamepad_RightTriggerAxis",
			"RacingWheel_Wheel", "RacingWheel_Throttle", "RacingWheel_Brake", "RacingWheel_Clutch", "RacingWheel_Handbrake", "FlightStick_Roll", "FlightStick_Pitch", "FlightStick_Yaw", "FlightStick_Throttle" };
		return Names;
	}

	bool InpIsDeviceKey(const FString& Key) { return Key.StartsWith(TEXT("HtsDev")); }
}

void UHtsInputDevices::RegisterKeys()
{
	static bool bDone = false;
	if (bDone) return;
	bDone = true;
	const FName Category(TEXT("HtsDevices"));
	for (int32 S = 0; S < HtsInp::MaxSlots; ++S)
	{
		for (int32 A = 0; A < HtsInp::MaxAxes; ++A)
		{
			const FString Name = InpToFString(HtsInp::AxisKey(S, A));
			EKeys::AddKey(FKeyDetails(FKey(*Name), FText::FromString(FString::Printf(TEXT("Device %d Axis %d"), S + 1, A + 1)), FKeyDetails::Axis1D | FKeyDetails::NotBlueprintBindableKey, Category));
		}
		for (int32 B = 0; B < HtsInp::MaxButtons; ++B)
		{
			const FString Name = InpToFString(HtsInp::ButtonKey(S, B));
			EKeys::AddKey(FKeyDetails(FKey(*Name), FText::FromString(FString::Printf(TEXT("Device %d Button %d"), S + 1, B + 1)), FKeyDetails::NotBlueprintBindableKey, Category));
		}
		for (int32 H = 0; H < HtsInp::MaxHats; ++H)
			for (int32 D = 0; D < 4; ++D)
			{
				const FString Name = InpToFString(HtsInp::HatKey(S, H, D));
				static const TCHAR* const Dir[4] = { TEXT("Up"), TEXT("Right"), TEXT("Down"), TEXT("Left") };
				EKeys::AddKey(FKeyDetails(FKey(*Name), FText::FromString(FString::Printf(TEXT("Device %d Hat %d %s"), S + 1, H + 1, Dir[D])), FKeyDetails::NotBlueprintBindableKey, Category));
			}
	}
}

UHtsInputDevices* UHtsInputDevices::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UHtsInputDevices>() : nullptr;
}

FString UHtsInputDevices::ProfilePath() const
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Config"), TEXT("HtsDevices.json"));
}

void UHtsInputDevices::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	RegisterKeys();
	FString Text;
	if (FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Data/Input/device_profiles.json"))))
	{
		std::vector<std::string> Problems;
		if (!Db.Load(InpToStd(Text), &Problems)) UE_LOG(LogHtsInput, Warning, TEXT("Data/Input/device_profiles.json could not be read: every device is handled as a generic one"));
		for (const std::string& P : Problems) UE_LOG(LogHtsInput, Warning, TEXT("device_profiles.json: %s"), *InpToFString(P));
	}
	LoadProfile();
	Slots.Set(Profile.Slots);
#if PLATFORM_WINDOWS
	if (!IsRunningDedicatedServer() && !IsRunningCommandlet()) Di = MakeShared<FHtsDirectInput>();
#endif
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UHtsInputDevices::Tick), 0.f);
}

void UHtsInputDevices::InitializeForTesting()
{
	RegisterKeys();
	bPersist = false;
	FString Text;
	if (FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Data/Input/device_profiles.json")))) Db.Load(InpToStd(Text));
}

void UHtsInputDevices::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
#if PLATFORM_WINDOWS
	if (bListening && DeviceChange && FSlateApplication::IsInitialized())
		if (const TSharedPtr<GenericApplication> App = FSlateApplication::Get().GetPlatformApplication())
			static_cast<FWindowsApplication*>(App.Get())->RemoveMessageHandler(*DeviceChange);
	bListening = false;
	if (Di) Di->StopAllForce();
#endif
	if (APlayerController* PC = LastPc.Get()) SendPadVibration(PC, HtsInp::FfbOut(), false);
	Di.Reset();
	Super::Deinitialize();
}

void UHtsInputDevices::LoadProfile()
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *ProfilePath())) return;
	HtsInp::ProfileLoad L = HtsInp::ProfileFromJson(InpToStd(Text));
	for (const std::string& P : L.Problems) UE_LOG(LogHtsInput, Warning, TEXT("HtsDevices.json: %s"), *InpToFString(P));
	if (L.bUsable) Profile = L.Value;
}

void UHtsInputDevices::SaveProfile() const
{
	if (!bPersist) return;
	const FString Path = ProfilePath();
	const FString Tmp = Path + TEXT(".tmp");
	if (!FFileHelper::SaveStringToFile(InpToFString(HtsInp::ProfileToJson(Profile)), *Tmp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { UE_LOG(LogHtsInput, Warning, TEXT("the device settings could not be saved (%s)"), *Tmp); return; }
	if (!IFileManager::Get().Move(*Path, *Tmp, true)) { UE_LOG(LogHtsInput, Warning, TEXT("the device settings could not be saved (move to %s failed)"), *Path); IFileManager::Get().Delete(*Tmp); }
}

void UHtsInputDevices::SetProfile(const HtsInp::InputProfile& NewProfile)
{
	HtsInp::ProfileLoad L = HtsInp::ProfileFromJson(HtsInp::ProfileToJson(NewProfile));     // the same clamps and conflict rules as a file
	Profile = L.Value;
	Profile.Slots = Slots.Ids();
	Mapper.Reset();
	SaveProfile();
}

FString UHtsInputDevices::GetProfileJson() const
{
	HtsInp::InputProfile P = Profile;
	P.Slots = Slots.Ids();
	return InpToFString(HtsInp::ProfileToJson(P));
}

void UHtsInputDevices::SetProfileJson(const FString& Text)
{
	HtsInp::ProfileLoad L = HtsInp::ProfileFromJson(InpToStd(Text));
	if (!L.bUsable) return;
	Profile = L.Value;
	Slots.Set(Profile.Slots);
	Mapper.Reset();
	SaveProfile();
}

TArray<FHtsDeviceRow> UHtsInputDevices::GetDevices() const
{
	TArray<FHtsDeviceRow> Rows;
	for (const FLive& L : Live)
	{
		FHtsDeviceRow R;
		R.Id = InpToFString(L.Info.Id());
		const HtsInp::DeviceTemplate& T = Db.Match(L.Info);
		R.Name = InpToFString(T.Name);
		R.Kind = T.Kind != HtsInp::DeviceKind::Unknown ? T.Kind : L.Info.KindHint;
		R.Slot = L.Slot; R.Axes = L.Info.Axes; R.Buttons = L.Info.Buttons; R.Hats = L.Info.Hats;
		R.bConnected = true; R.bForceFeedback = L.Info.bFfb; R.bSimulated = L.bSimulated;
		Rows.Add(R);
	}
	for (int32 S = 0; S < HtsInp::MaxSlots; ++S)                       // devices that were here before and are unplugged now keep their row
	{
		const std::string& Id = Slots.IdOf(S);
		if (Id.empty()) continue;
		bool bLive = false;
		for (const FLive& L : Live) bLive = bLive || L.Slot == S;
		if (bLive) continue;
		HtsInp::DeviceInfo Info;
		int Instance = 0;
		if (!HtsInp::ParseDeviceId(Id, Info.Vendor, Info.Product, Instance)) continue;
		Info.Instance = Instance;
		FHtsDeviceRow R;
		R.Id = InpToFString(Id); R.Name = InpToFString(Db.Match(Info).Name); R.Kind = Db.Match(Info).Kind; R.Slot = S;
		Rows.Add(R);
	}
	return Rows;
}

void UHtsInputDevices::ResetDevice(const FString& DeviceId)
{
	for (const FLive& L : Live)
		if (InpToFString(L.Info.Id()) == DeviceId) { HtsInp::ResetDevice(Profile, L.Info, Db.Match(L.Info)); Mapper.Reset(); SaveProfile(); return; }
	HtsInp::DeviceInfo Info;
	int Instance = 0;
	if (HtsInp::ParseDeviceId(InpToStd(DeviceId), Info.Vendor, Info.Product, Instance)) { Info.Instance = Instance; HtsInp::ResetDevice(Profile, Info, Db.Match(Info)); Mapper.Reset(); SaveProfile(); }
}

// ---------------------------------------------------------------------------------------------------- devices come and go

void UHtsInputDevices::AddDevice(const FLive& In, bool bAnnounce)
{
	FLive L = In;
	const std::string Id = L.Info.Id();
	const bool bNew = Slots.Find(Id) < 0;
	L.Slot = Slots.Assign(Id);
	if (L.Slot < 0) { UE_LOG(LogHtsInput, Warning, TEXT("%s: all %d device slots are taken: this device is ignored"), *L.Name, HtsInp::MaxSlots); return; }
	Live.Add(L);
	const HtsInp::DeviceTemplate& T = Db.Match(L.Info);
	if (bNew)
	{
		HtsInp::ApplyDeviceDefaults(Profile, L.Info, T);
		Profile.Slots = Slots.Ids();
		SaveProfile();
	}
	UE_LOG(LogHtsInput, Log, TEXT("device %d connected: %s (%s)"), L.Slot + 1, *InpToFString(T.Name), *InpToFString(Id));
	if (bAnnounce) OnDeviceEvent.Broadcast(true, InpToFString(T.Name));
}

void UHtsInputDevices::RemoveDevice(const FString& Id)
{
	for (int32 I = Live.Num() - 1; I >= 0; --I)
	{
		if (InpToFString(Live[I].Info.Id()) != Id) continue;
		const FString Name = InpToFString(Db.Match(Live[I].Info).Name);
		Live.RemoveAt(I);
		UE_LOG(LogHtsInput, Log, TEXT("device disconnected: %s (%s)"), *Name, *Id);
		OnDeviceEvent.Broadcast(false, Name);
	}
}

void UHtsInputDevices::ListenForDeviceChanges()
{
#if PLATFORM_WINDOWS
	if (bListening || !FSlateApplication::IsInitialized()) return;
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("RenderOffScreen"))) { bListening = true; return; }   // the platform application is the null one then: no window messages, no listener (a test flag: ship gate)
#endif
	const TSharedPtr<GenericApplication> App = FSlateApplication::Get().GetPlatformApplication();
	if (!App.IsValid()) return;
	if (!DeviceChange) DeviceChange = MakeShared<FHtsDeviceChangeListener>();
	static_cast<FWindowsApplication*>(App.Get())->AddMessageHandler(*DeviceChange);
	bListening = true;
#endif
}

bool UHtsInputDevices::RefreshDevices()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(HtsInput_RefreshDevices);
#if PLATFORM_WINDOWS
	if (!Di) return true;                                                // no DirectInput here: nothing to scan
	if (!bDiInitTried)
	{
		void* Hwnd = nullptr;
		if (GEngine && GEngine->GameViewport && GEngine->GameViewport->GetWindow().IsValid() && GEngine->GameViewport->GetWindow()->GetNativeWindow().IsValid())
			Hwnd = GEngine->GameViewport->GetWindow()->GetNativeWindow()->GetOSWindowHandle();
		else if (FSlateApplication::IsInitialized())
		{
			const TSharedPtr<SWindow> Top = FSlateApplication::Get().GetActiveTopLevelWindow();
			if (Top.IsValid() && Top->GetNativeWindow().IsValid()) Hwnd = Top->GetNativeWindow()->GetOSWindowHandle();
		}
		if (!Hwnd) return false;                                         // no window yet: try again shortly
		bDiInitTried = true;
		if (!Di->Init(Hwnd)) { Di.Reset(); return true; }
	}
	const double T0 = FPlatformTime::Seconds();
	Di->Refresh();
	TSet<FString> Present;
	for (int32 I = 0; I < Di->Num(); ++I) Present.Add(InpToFString(Di->Info(I).Id()));
	for (int32 I = Live.Num() - 1; I >= 0; --I)
		if (!Live[I].bSimulated && !Present.Contains(InpToFString(Live[I].Info.Id()))) RemoveDevice(InpToFString(Live[I].Info.Id()));
	for (int32 I = 0; I < Di->Num(); ++I)
	{
		const FString Id = InpToFString(Di->Info(I).Id());
		FLive* Existing = Live.FindByPredicate([&](const FLive& L) { return !L.bSimulated && InpToFString(L.Info.Id()) == Id; });
		if (Existing) { Existing->DiIndex = I; continue; }
		FLive L;
		L.Info = Di->Info(I); L.Name = Di->Name(I); L.DiIndex = I;
		AddDevice(L, true);
	}
	UE_LOG(LogHtsInput, Log, TEXT("device scan %d: %.1f ms on the game thread (DirectInput enumeration %.1f ms), %d device(s)"), ScanSchedule.Scans(), (FPlatformTime::Seconds() - T0) * 1000.0, Di->LastEnumerationMs(), Di->Num());
#endif
	return true;
}

// ---------------------------------------------------------------------------------------------------- the frame

void UHtsInputDevices::Inject(APlayerController* PC, const FString& Key, double Value, bool bAxis)
{
	if (!PC) return;
	const FKey K{ FName(*Key) };
	if (bAxis) PC->InputKey(FInputKeyEventArgs::CreateSimulated(K, IE_Axis, static_cast<float>(Value)));
	else PC->InputKey(FInputKeyEventArgs::CreateSimulated(K, Value > 0.5 ? IE_Pressed : IE_Released, Value > 0.5 ? 1.f : 0.f));
}

bool UHtsInputDevices::Tick(float Dt)
{
	APlayerController* PC = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
	const double Now = FPlatformTime::Seconds();
	// the device list is read at start and after the OS reports a device change, never on a timer: a DirectInput enumeration blocks this thread for
	// hundreds of milliseconds (it froze the game every 1.5 s until 29 Oct 2026, Docs/PERF_INVESTIGATION_REPORT_2026-10-29.md R1)
#if PLATFORM_WINDOWS
	ListenForDeviceChanges();
	if (DeviceChange && DeviceChange->Consume()) ScanSchedule.DeviceChanged(Now);
#endif
	if (ScanSchedule.TakeScan(Now) && !RefreshDevices()) ScanSchedule.DeviceChanged(Now);
	TickNow(PC, Dt);

	// the force must never outlive its driver: no Update() for a quarter of a second (paused, a loading screen, the pawn gone, the game hitching) stops every effect
	if (bForceLive && Now - LastUpdateS > HtsInp::FfbStallS)
	{
		bForceLive = false;
		Model.Reset();
#if PLATFORM_WINDOWS
		if (Di) Di->StopAllForce();
#endif
		if (APlayerController* Last = LastPc.Get()) SendPadVibration(Last, HtsInp::FfbOut(), false);
	}
	return true;
}

void UHtsInputDevices::TickNow(APlayerController* PC, float Dt)
{
	TMap<FString, double> Now;
	for (const FLive& L : Live)
	{
		if (L.bSimulated) continue;
#if PLATFORM_WINDOWS
		if (!Di || L.DiIndex < 0) continue;
		double Axes[8];
		bool Buttons[HtsInp::MaxButtons];
		int32 Hats[HtsInp::MaxHats];
		if (!Di->Poll(L.DiIndex, Axes, Buttons, Hats)) continue;
		for (int32 A = 0; A < 8; ++A) if (FMath::IsFinite(Axes[A])) Now.Add(InpToFString(HtsInp::AxisKey(L.Slot, A)), Axes[A]);
		for (int32 B = 0; B < L.Info.Buttons; ++B) Now.Add(InpToFString(HtsInp::ButtonKey(L.Slot, B)), Buttons[B] ? 1.0 : 0.0);
		for (int32 H = 0; H < L.Info.Hats; ++H)
		{
			bool Dir[4];
			HtsInp::HatToDirections(Hats[H], Dir);
			for (int32 D = 0; D < 4; ++D) Now.Add(InpToFString(HtsInp::HatKey(L.Slot, H, D)), Dir[D] ? 1.0 : 0.0);
		}
#endif
	}
	for (const TPair<FString, double>& P : Simulated) Now.Add(P.Key, P.Value);

	// publish to the engine's key state: axes when they change, buttons on their edges; keys that vanished (unplugged) are released
	for (const TPair<FString, double>& P : Now)
	{
		const double* Old = Values.Find(P.Key);
		HtsInp::ParsedKey K;
		const bool bAxis = HtsInp::ParseKey(InpToStd(P.Key), K) && K.Kind == 'A';
		// an analogue key is accumulated per frame by the engine (like a stick of a pad, which reports every frame while it is off centre): a held pedal must be injected every frame, a key back at 0 once
		if (bAxis) { if (P.Value != 0.0 || (Old && *Old != 0.0)) Inject(PC, P.Key, P.Value, true); }
		else if ((Old ? *Old > 0.5 : false) != P.Value > 0.5) Inject(PC, P.Key, P.Value, false);
	}
	for (const TPair<FString, double>& P : Values)
	{
		if (Now.Contains(P.Key)) continue;
		HtsInp::ParsedKey K;
		const bool bAxis = HtsInp::ParseKey(InpToStd(P.Key), K) && K.Kind == 'A';
		if (bAxis) Inject(PC, P.Key, 0.0, true);
		else if (P.Value > 0.5) Inject(PC, P.Key, 0.0, false);
	}
	Values = MoveTemp(Now);
	if (PC) LastPc = PC;
	FeedCapture(Dt, PC);
}

bool UHtsInputDevices::GetRaw(const FString& Key, double& Out) const
{
	if (InpIsDeviceKey(Key)) { const double* V = Values.Find(Key); if (!V) return false; Out = *V; return true; }
	const APlayerController* PC = LastPc.Get();
	if (!PC) return false;
	Out = PC->GetInputAnalogKeyState(FKey(FName(*Key)));
	return true;
}

bool UHtsInputDevices::Sample(const FString& Key, double& Out) const { return GetRaw(Key, Out); }

HtsInp::DriveFrame UHtsInputDevices::Update(float Dt, APlayerController* PC, const HtsInp::VehicleFeedback& Feedback, const HtsInp::FfbInput& Force, bool bPadVibration)
{
	if (PC) LastPc = PC;
	const HtsInp::Sampler S = [this](const std::string& K, double& V) { return Sample(InpToFString(K), V); };
	const HtsInp::DriveFrame F = Mapper.Update(Dt, Profile, Slots, S, Feedback);
	bWheelActive = F.bHasSteer;

	HtsInp::FfbInput In = Force;
	In.Dt = Dt;
	LastFfb = Model.Step(Profile.Ffb, In);
	bForceClipped = LastFfb.bClipped;
	LastUpdateS = FPlatformTime::Seconds();
	bForceLive = true;
#if PLATFORM_WINDOWS
	if (Di)
	{
		const int32 Index = FfbDeviceIndex();
		if (Index >= 0 && FApp::HasFocus()) Di->SendForce(Index, LastFfb);
		else if (Index >= 0) Di->StopAllForce();                    // the window lost focus: the device would not take it anyway, and nothing may keep pushing
	}
#endif
	SendPadVibration(PC, LastFfb, bPadVibration && !In.bPaused);
	return F;
}

int32 UHtsInputDevices::FfbDeviceIndex() const
{
	const auto Steer = Profile.Axes.find(HtsInp::Role::Steer);
	const std::string Want = Steer != Profile.Axes.end() ? Steer->second.Src.Device : std::string();
	int32 Fallback = -1;
	for (const FLive& L : Live)
	{
		if (L.bSimulated || L.DiIndex < 0 || !L.Info.bFfb) continue;
		if (!Want.empty() && L.Info.Id() == Want) return L.DiIndex;
		if (Fallback < 0 && Want.empty() && L.Info.KindHint == HtsInp::DeviceKind::Wheel) Fallback = L.DiIndex;
	}
	return Fallback;
}

void UHtsInputDevices::SendPadVibration(APlayerController* PC, const HtsInp::FfbOut& Out, bool bOn)
{
	if (!PC) return;
	auto Drive = [&](uint64& Handle, float V, bool bLeftLarge, bool bRightSmall)
	{
		if (!bOn || V < 0.01f)
		{
			if (Handle) { PC->PlayDynamicForceFeedback(0.f, -1.f, false, false, false, false, EDynamicForceFeedbackAction::Stop, Handle); Handle = 0; }
			return;
		}
		if (!Handle) Handle = PC->PlayDynamicForceFeedback(V, -1.f, bLeftLarge, false, false, bRightSmall, EDynamicForceFeedbackAction::Start, 0);
		else PC->PlayDynamicForceFeedback(V, -1.f, bLeftLarge, false, false, bRightSmall, EDynamicForceFeedbackAction::Update, Handle);
	};
	Drive(PadLowHandle, static_cast<float>(Out.PadLow), true, false);
	Drive(PadHighHandle, static_cast<float>(Out.PadHigh), false, true);
}

// ---------------------------------------------------------------------------------------------------- capture and calibration

void UHtsInputDevices::StartCapture(HtsInp::CaptureKind Kind, float TimeoutS)
{
	Capture.Start(Kind, TimeoutS);
}

void UHtsInputDevices::CancelCapture() { Capture.Cancel(); }

void UHtsInputDevices::FeedCapture(float Dt, APlayerController* PC)
{
	if (!LearnKey.IsEmpty())
	{
		double V = 0.0;
		if (GetRaw(LearnKey, V)) Learner.Observe(V);
	}
	if (Capture.State() != HtsInp::CaptureState::Baseline && Capture.State() != HtsInp::CaptureState::Waiting) return;
	std::vector<HtsInp::KeyValue> Samples;
	const bool bAxis = Capture.Kind() == HtsInp::CaptureKind::Axis;
	for (const TPair<FString, double>& P : Values)
	{
		HtsInp::ParsedKey K;
		if (HtsInp::ParseKey(InpToStd(P.Key), K) && (K.Kind == 'A') == bAxis) Samples.push_back({ InpToStd(P.Key), P.Value });
	}
	if (PC && bAxis)
		for (const FName& N : InpExtraAxisKeys())
		{
			const FKey K(N);
			if (K.IsValid()) Samples.push_back({ InpToStd(N.ToString()), static_cast<double>(PC->GetInputAnalogKeyState(K)) });
		}
	Capture.Feed(FMath::Clamp(Dt, 0.f, 0.1f), Samples);
}

bool UHtsInputDevices::GetCaptureResult(HtsInp::Source& OutSource, double& OutRest, double& OutActive) const
{
	if (Capture.State() != HtsInp::CaptureState::Found) return false;
	OutSource = HtsInp::SourceOfKey(Capture.Key(), Slots);
	OutRest = Capture.Rest();
	OutActive = Capture.Active();
	return !OutSource.Empty();
}

void UHtsInputDevices::BeginLearn(const FString& EngineKey)
{
	LearnKey = EngineKey;
	Learner.Begin();
}

bool UHtsInputDevices::FinishLearn(HtsInp::Role Role, HtsInp::AxisCal& OutCal)
{
	HtsInp::AxisCal Base;
	Base.Mode = HtsInp::RoleMode(Role);
	LearnKey.Empty();
	return Learner.Result(Base, OutCal);
}

// ---------------------------------------------------------------------------------------------------- simulation

void UHtsInputDevices::SimulateDevice(const HtsInp::DeviceInfo& Info, const FString& Name)
{
	FLive L;
	L.Info = Info; L.Name = Name; L.bSimulated = true;
	AddDevice(L, true);
}

void UHtsInputDevices::SimulateValue(const FString& EngineKey, double Value)
{
	Simulated.Add(EngineKey, Value);
}

void UHtsInputDevices::SimulateUnplug(const FString& DeviceId)
{
	for (const FLive& L : Live)
	{
		if (InpToFString(L.Info.Id()) != DeviceId || !L.bSimulated) continue;
		const FString Prefix = FString::Printf(TEXT("HtsDev%d_"), L.Slot);
		for (auto It = Simulated.CreateIterator(); It; ++It) if (It.Key().StartsWith(Prefix)) It.RemoveCurrent();
		break;
	}
	RemoveDevice(DeviceId);
}

void UHtsInputDevices::ClearSimulation()
{
	for (int32 I = Live.Num() - 1; I >= 0; --I) if (Live[I].bSimulated) RemoveDevice(InpToFString(Live[I].Info.Id()));
	Simulated.Empty();
}

bool UHtsInputDevices::GetCaptureKey(FString& OutEngineKey) const
{
	if (Capture.State() != HtsInp::CaptureState::Found) return false;
	OutEngineKey = InpToFString(Capture.Key());
	return true;
}
