#include "Input/HtsDirectInput.h"

#if PLATFORM_WINDOWS

#include "HAL/PlatformTime.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Windows/AllowWindowsPlatformTypes.h"
THIRD_PARTY_INCLUDES_START
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
THIRD_PARTY_INCLUDES_END
#include "Windows/HideWindowsPlatformTypes.h"

DEFINE_LOG_CATEGORY_STATIC(LogHtsDirectInput, Log, All);

namespace
{
	/** The old rule of Microsoft: a DirectInput device whose raw-input name holds "IG_" is an XInput pad, which the engine reads itself (it would show up twice otherwise). */
	bool InpIsXInputDevice(const GUID& Product)
	{
		UINT Count = 0;
		if (GetRawInputDeviceList(nullptr, &Count, sizeof(RAWINPUTDEVICELIST)) != 0 || Count == 0) return false;
		TArray<RAWINPUTDEVICELIST> List;
		List.SetNumZeroed(static_cast<int32>(Count));
		if (GetRawInputDeviceList(List.GetData(), &Count, sizeof(RAWINPUTDEVICELIST)) == static_cast<UINT>(-1)) return false;
		for (UINT I = 0; I < Count; ++I)
		{
			if (List[I].dwType != RIM_TYPEHID) continue;
			RID_DEVICE_INFO Info;
			Info.cbSize = sizeof(Info);
			UINT Size = sizeof(Info);
			if (GetRawInputDeviceInfoW(List[I].hDevice, RIDI_DEVICEINFO, &Info, &Size) == static_cast<UINT>(-1)) continue;
			if (static_cast<DWORD>(MAKELONG(Info.hid.dwVendorId, Info.hid.dwProductId)) != Product.Data1) continue;
			WCHAR Name[256] = {};
			UINT NameSize = 255;
			if (GetRawInputDeviceInfoW(List[I].hDevice, RIDI_DEVICENAME, Name, &NameSize) != static_cast<UINT>(-1) && wcsstr(Name, L"IG_") != nullptr) return true;
		}
		return false;
	}

	BOOL CALLBACK InpCollectDevices(const DIDEVICEINSTANCEW* Inst, VOID* Context)
	{
		static_cast<TArray<DIDEVICEINSTANCEW>*>(Context)->Add(*Inst);
		return DIENUM_CONTINUE;
	}

	struct FInpAxisProbe
	{
		IDirectInputDevice8W* Dev = nullptr;
		bool bPresent[8] = {};
		int32 Sliders = 0;
	};

	BOOL CALLBACK InpProbeAxes(const DIDEVICEOBJECTINSTANCEW* Obj, VOID* Context)
	{
		FInpAxisProbe& P = *static_cast<FInpAxisProbe*>(Context);
		int32 Index = -1;
		if (Obj->guidType == GUID_XAxis) Index = 0;
		else if (Obj->guidType == GUID_YAxis) Index = 1;
		else if (Obj->guidType == GUID_ZAxis) Index = 2;
		else if (Obj->guidType == GUID_RxAxis) Index = 3;
		else if (Obj->guidType == GUID_RyAxis) Index = 4;
		else if (Obj->guidType == GUID_RzAxis) Index = 5;
		else if (Obj->guidType == GUID_Slider && P.Sliders < 2) Index = 6 + P.Sliders++;
		if (Index < 0) return DIENUM_CONTINUE;
		P.bPresent[Index] = true;
		DIPROPRANGE Range;
		Range.diph.dwSize = sizeof(DIPROPRANGE);
		Range.diph.dwHeaderSize = sizeof(DIPROPHEADER);
		Range.diph.dwHow = DIPH_BYID;
		Range.diph.dwObj = Obj->dwType;
		Range.lMin = -32768;
		Range.lMax = 32767;
		P.Dev->SetProperty(DIPROP_RANGE, &Range.diph);
		DIPROPDWORD Dead;
		Dead.diph.dwSize = sizeof(DIPROPDWORD);
		Dead.diph.dwHeaderSize = sizeof(DIPROPHEADER);
		Dead.diph.dwHow = DIPH_BYID;
		Dead.diph.dwObj = Obj->dwType;
		Dead.dwData = 0;                                             // the dead zone is ours (calibration), not the driver's
		P.Dev->SetProperty(DIPROP_DEADZONE, &Dead.diph);
		return DIENUM_CONTINUE;
	}

	double InpAxisValue(LONG V) { return FMath::Clamp((static_cast<double>(V) + 0.5) / 32767.5, -1.0, 1.0); }
}

struct FHtsDirectInput::FImpl
{
	struct FDev
	{
		IDirectInputDevice8W* Dev = nullptr;
		GUID Instance = {};
		HtsInp::DeviceInfo Info;
		FString Name;
		bool bAxis[8] = {};
		bool bFfb = false;
		double NextAcquire = 0.0;
		bool bEffectsMade = false, bStarted = false;
		IDirectInputEffect* Constant = nullptr;
		IDirectInputEffect* Spring = nullptr;
		IDirectInputEffect* Damper = nullptr;
		IDirectInputEffect* Road = nullptr;
		IDirectInputEffect* Engine = nullptr;
		LONG SentConstant = 0, SentSpring = -1, SentDamper = -1, SentRoad = -1, SentEngine = -1;
		DWORD SentRoadPeriod = 0, SentEnginePeriod = 0;
	};

	IDirectInput8W* DI = nullptr;
	HWND Hwnd = nullptr;
	TArray<FDev> Devs;
	double LastEnumMs = 0.0;

	static void ReleaseEffects(FDev& D)
	{
		for (IDirectInputEffect** E : { &D.Constant, &D.Spring, &D.Damper, &D.Road, &D.Engine })
			if (*E) { (*E)->Stop(); (*E)->Release(); *E = nullptr; }
		D.bEffectsMade = D.bStarted = false;
	}

	static void CloseDevice(FDev& D)
	{
		if (!D.Dev) return;
		if (D.bFfb) D.Dev->SendForceFeedbackCommand(DISFFC_STOPALL);
		ReleaseEffects(D);
		if (D.bFfb) D.Dev->SendForceFeedbackCommand(DISFFC_RESET);
		D.Dev->Unacquire();
		D.Dev->Release();
		D.Dev = nullptr;
	}

	static IDirectInputEffect* MakeEffect(FDev& D, REFGUID Kind, DIEFFECT& Base, void* Params, DWORD ParamSize)
	{
		Base.cbTypeSpecificParams = ParamSize;
		Base.lpvTypeSpecificParams = Params;
		IDirectInputEffect* Out = nullptr;
		if (FAILED(D.Dev->CreateEffect(Kind, &Base, &Out, nullptr))) return nullptr;
		return Out;
	}

	/** The effects live as long as the device: one of each, started once, then only their parameters change. */
	static void CreateEffects(FDev& D)
	{
		D.bEffectsMade = true;
		DWORD Axes[1] = { DIJOFS_X };
		LONG Dir[1] = { 0 };
		DIEFFECT E;
		ZeroMemory(&E, sizeof(E));
		E.dwSize = sizeof(DIEFFECT);
		E.dwFlags = DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS;
		E.dwDuration = INFINITE;
		E.dwGain = DI_FFNOMINALMAX;
		E.dwTriggerButton = DIEB_NOTRIGGER;
		E.cAxes = 1;
		E.rgdwAxes = Axes;
		E.rglDirection = Dir;
		DICONSTANTFORCE Cf = { 0 };
		D.Constant = MakeEffect(D, GUID_ConstantForce, E, &Cf, sizeof(Cf));
		DICONDITION Cond = { 0, 0, 0, 10000, 10000, 0 };
		D.Spring = MakeEffect(D, GUID_Spring, E, &Cond, sizeof(Cond));
		D.Damper = MakeEffect(D, GUID_Damper, E, &Cond, sizeof(Cond));
		DIPERIODIC Per = { 0, 0, 0, 25000 };
		D.Road = MakeEffect(D, GUID_Sine, E, &Per, sizeof(Per));
		D.Engine = MakeEffect(D, GUID_Sine, E, &Per, sizeof(Per));
		if (!D.Constant) UE_LOG(LogHtsDirectInput, Warning, TEXT("%s: no constant force effect (force feedback limited)"), *D.Name);
	}

	bool Acquire(FDev& D)
	{
		const double Now = FPlatformTime::Seconds();
		if (Now < D.NextAcquire) return false;
		const HRESULT Hr = D.Dev->Acquire();
		if (FAILED(Hr)) { D.NextAcquire = Now + 0.5; return false; }
		if (D.bFfb && !D.bEffectsMade) CreateEffects(D);
		return true;
	}
};

FHtsDirectInput::FHtsDirectInput() : Impl(MakeUnique<FImpl>()) {}

FHtsDirectInput::~FHtsDirectInput()
{
	for (FImpl::FDev& D : Impl->Devs) FImpl::CloseDevice(D);
	if (Impl->DI) { Impl->DI->Release(); Impl->DI = nullptr; }
}

bool FHtsDirectInput::Init(void* Hwnd)
{
	Impl->Hwnd = static_cast<HWND>(Hwnd);
	const HRESULT Hr = DirectInput8Create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8W, reinterpret_cast<void**>(&Impl->DI), nullptr);
	if (FAILED(Hr)) { UE_LOG(LogHtsDirectInput, Warning, TEXT("DirectInput could not be started (0x%08x): wheels and shifters are off"), static_cast<uint32>(Hr)); Impl->DI = nullptr; return false; }
	return true;
}

bool FHtsDirectInput::Refresh()
{
	if (!Impl->DI) return false;
	TArray<DIDEVICEINSTANCEW> Found;
	HRESULT EnumHr;
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(HtsInput_EnumDevices);
		const double T0 = FPlatformTime::Seconds();
		EnumHr = Impl->DI->EnumDevices(DI8DEVCLASS_GAMECTRL, InpCollectDevices, &Found, DIEDFL_ATTACHEDONLY);
		Impl->LastEnumMs = (FPlatformTime::Seconds() - T0) * 1000.0;
	}
	if (FAILED(EnumHr)) return false;
	Found.RemoveAll([](const DIDEVICEINSTANCEW& I) { return InpIsXInputDevice(I.guidProduct); });
	Found.Sort([](const DIDEVICEINSTANCEW& A, const DIDEVICEINSTANCEW& B) { return FMemory::Memcmp(&A.guidInstance, &B.guidInstance, sizeof(GUID)) < 0; });

	bool bChanged = false;
	for (int32 I = Impl->Devs.Num() - 1; I >= 0; --I)
	{
		bool bStill = false;
		for (const DIDEVICEINSTANCEW& F : Found) if (F.guidInstance == Impl->Devs[I].Instance) { bStill = true; break; }
		if (!bStill) { UE_LOG(LogHtsDirectInput, Log, TEXT("device gone: %s"), *Impl->Devs[I].Name); FImpl::CloseDevice(Impl->Devs[I]); Impl->Devs.RemoveAt(I); bChanged = true; }
	}

	TMap<uint32, int32> Seen;                                       // vendor / product -> how many of them so far: the instance number
	for (const DIDEVICEINSTANCEW& F : Found)
	{
		const uint32 Key = F.guidProduct.Data1;
		const int32 Instance = Seen.FindOrAdd(Key)++;
		bool bKnown = false;
		for (FImpl::FDev& D : Impl->Devs) if (D.Instance == F.guidInstance) { D.Info.Instance = Instance; bKnown = true; break; }
		if (bKnown) continue;

		FImpl::FDev D;
		D.Instance = F.guidInstance;
		D.Name = FString(F.tszProductName);
		if (FAILED(Impl->DI->CreateDevice(F.guidInstance, &D.Dev, nullptr)) || !D.Dev) continue;
		D.Dev->SetDataFormat(&c_dfDIJoystick2);
		DIDEVCAPS Caps;
		Caps.dwSize = sizeof(Caps);
		if (FAILED(D.Dev->GetCapabilities(&Caps))) { D.Dev->Release(); continue; }
		D.bFfb = (Caps.dwFlags & DIDC_FORCEFEEDBACK) != 0;
		const DWORD Flags = D.bFfb ? (DISCL_EXCLUSIVE | DISCL_FOREGROUND) : (DISCL_NONEXCLUSIVE | DISCL_BACKGROUND);
		if (FAILED(D.Dev->SetCooperativeLevel(Impl->Hwnd, Flags))) D.Dev->SetCooperativeLevel(Impl->Hwnd, DISCL_NONEXCLUSIVE | DISCL_BACKGROUND);
		FInpAxisProbe Probe;
		Probe.Dev = D.Dev;
		D.Dev->EnumObjects(InpProbeAxes, &Probe, DIDFT_AXIS);
		for (int32 A = 0; A < 8; ++A) D.bAxis[A] = Probe.bPresent[A];
		if (D.bFfb)
		{
			DIPROPDWORD Auto;
			Auto.diph.dwSize = sizeof(DIPROPDWORD); Auto.diph.dwHeaderSize = sizeof(DIPROPHEADER); Auto.diph.dwObj = 0; Auto.diph.dwHow = DIPH_DEVICE;
			Auto.dwData = DIPROPAUTOCENTER_OFF;                     // the game's spring centres the wheel, not the driver's
			D.Dev->SetProperty(DIPROP_AUTOCENTER, &Auto.diph);
			DIPROPDWORD Gain = Auto;
			Gain.dwData = 10000;
			D.Dev->SetProperty(DIPROP_FFGAIN, &Gain.diph);
		}
		D.Info.Vendor = LOWORD(F.guidProduct.Data1);
		D.Info.Product = HIWORD(F.guidProduct.Data1);
		D.Info.Instance = Instance;
		D.Info.Axes = static_cast<int32>(Caps.dwAxes);
		D.Info.Buttons = FMath::Min<int32>(Caps.dwButtons, HtsInp::MaxButtons);
		D.Info.Hats = FMath::Min<int32>(Caps.dwPOVs, HtsInp::MaxHats);
		D.Info.bFfb = D.bFfb;
		switch (GET_DIDEVICE_TYPE(F.dwDevType))
		{
		case DI8DEVTYPE_DRIVING: D.Info.KindHint = HtsInp::DeviceKind::Wheel; break;
		case DI8DEVTYPE_GAMEPAD: D.Info.KindHint = HtsInp::DeviceKind::Pad; break;
		case DI8DEVTYPE_JOYSTICK: case DI8DEVTYPE_FLIGHT: D.Info.KindHint = HtsInp::DeviceKind::Joystick; break;
		default: D.Info.KindHint = HtsInp::DeviceKind::Unknown; break;
		}
		UE_LOG(LogHtsDirectInput, Log, TEXT("device found: %s (%04x:%04x) axes %d buttons %d hats %d ffb %d"), *D.Name, D.Info.Vendor, D.Info.Product, D.Info.Axes, D.Info.Buttons, D.Info.Hats, D.bFfb ? 1 : 0);
		Impl->Devs.Add(D);
		bChanged = true;
	}
	return bChanged;
}

double FHtsDirectInput::LastEnumerationMs() const { return Impl->LastEnumMs; }

int32 FHtsDirectInput::Num() const { return Impl->Devs.Num(); }

const HtsInp::DeviceInfo& FHtsDirectInput::Info(int32 Index) const
{
	static const HtsInp::DeviceInfo None;
	return Impl->Devs.IsValidIndex(Index) ? Impl->Devs[Index].Info : None;
}

FString FHtsDirectInput::Name(int32 Index) const { return Impl->Devs.IsValidIndex(Index) ? Impl->Devs[Index].Name : FString(); }

bool FHtsDirectInput::HasForceFeedback(int32 Index) const { return Impl->Devs.IsValidIndex(Index) && Impl->Devs[Index].bFfb; }

bool FHtsDirectInput::Poll(int32 Index, double* Axes, bool* Buttons, int32* Hats)
{
	if (!Impl->Devs.IsValidIndex(Index)) return false;
	FImpl::FDev& D = Impl->Devs[Index];
	D.Dev->Poll();
	DIJOYSTATE2 S;
	HRESULT Hr = D.Dev->GetDeviceState(sizeof(S), &S);
	if (Hr == DIERR_INPUTLOST || Hr == DIERR_NOTACQUIRED)
	{
		D.bStarted = false;                                         // the effects stop with the acquisition: start them again after it
		if (!Impl->Acquire(D)) return false;
		Hr = D.Dev->GetDeviceState(sizeof(S), &S);
	}
	if (FAILED(Hr)) return false;
	const LONG Raw[8] = { S.lX, S.lY, S.lZ, S.lRx, S.lRy, S.lRz, S.rglSlider[0], S.rglSlider[1] };
	for (int32 A = 0; A < 8; ++A) Axes[A] = D.bAxis[A] ? InpAxisValue(Raw[A]) : std::numeric_limits<double>::quiet_NaN();
	for (int32 B = 0; B < HtsInp::MaxButtons; ++B) Buttons[B] = (S.rgbButtons[B] & 0x80) != 0;
	for (int32 H = 0; H < HtsInp::MaxHats; ++H) Hats[H] = LOWORD(S.rgdwPOV[H]) == 0xFFFF ? -1 : static_cast<int32>(S.rgdwPOV[H]);
	return true;
}

void FHtsDirectInput::SendForce(int32 Index, const HtsInp::FfbOut& Out)
{
	if (!Impl->Devs.IsValidIndex(Index)) return;
	FImpl::FDev& D = Impl->Devs[Index];
	if (!D.bFfb || !D.bEffectsMade) return;
	const DWORD Start = D.bStarted ? 0 : DIEP_START;
	auto Send = [&](IDirectInputEffect* E, DIEFFECT& Eff, DWORD Extra) { if (E) E->SetParameters(&Eff, DIEP_TYPESPECIFICPARAMS | Extra); };
	DIEFFECT Eff;
	ZeroMemory(&Eff, sizeof(Eff));
	Eff.dwSize = sizeof(DIEFFECT);

	const LONG Constant = FMath::Clamp(static_cast<LONG>(Out.Constant * 10000.0), -10000, 10000);
	if (!D.bStarted || FMath::Abs(Constant - D.SentConstant) >= 40)
	{
		DICONSTANTFORCE Cf = { Constant };
		Eff.cbTypeSpecificParams = sizeof(Cf); Eff.lpvTypeSpecificParams = &Cf;
		Send(D.Constant, Eff, Start);
		D.SentConstant = Constant;
	}
	auto Condition = [&](IDirectInputEffect* E, double V, LONG& Sent)
	{
		const LONG L = FMath::Clamp(static_cast<LONG>(V * 10000.0), 0, 10000);
		if (D.bStarted && FMath::Abs(L - Sent) < 100) return;
		DICONDITION C = { 0, L, L, 10000, 10000, 0 };
		Eff.cbTypeSpecificParams = sizeof(C); Eff.lpvTypeSpecificParams = &C;
		Send(E, Eff, Start);
		Sent = L;
	};
	Condition(D.Spring, Out.Spring, D.SentSpring);
	Condition(D.Damper, Out.Damper, D.SentDamper);
	auto Sine = [&](IDirectInputEffect* E, const HtsInp::Vibration& V, LONG& SentAmp, DWORD& SentPeriod)
	{
		const LONG Amp = FMath::Clamp(static_cast<LONG>(V.Amp * 10000.0), 0, 10000);
		const DWORD Period = V.Hz > 1.0 ? static_cast<DWORD>(1000000.0 / V.Hz) : 25000;
		if (D.bStarted && FMath::Abs(Amp - SentAmp) < 100 && Period == SentPeriod) return;
		DIPERIODIC P = { static_cast<DWORD>(Amp), 0, 0, Period };
		Eff.cbTypeSpecificParams = sizeof(P); Eff.lpvTypeSpecificParams = &P;
		Send(E, Eff, Start);
		SentAmp = Amp; SentPeriod = Period;
	};
	Sine(D.Road, Out.Road, D.SentRoad, D.SentRoadPeriod);
	Sine(D.Engine, Out.Engine, D.SentEngine, D.SentEnginePeriod);
	D.bStarted = true;
}

void FHtsDirectInput::StopAllForce()
{
	for (FImpl::FDev& D : Impl->Devs)
		if (D.bFfb && D.Dev) { D.Dev->SendForceFeedbackCommand(DISFFC_STOPALL); D.bStarted = false; D.SentConstant = 0; D.SentSpring = D.SentDamper = D.SentRoad = D.SentEngine = -1; }
}

#endif
