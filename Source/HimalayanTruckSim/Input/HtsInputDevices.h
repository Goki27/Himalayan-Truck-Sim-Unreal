// UHtsInputDevices: wheels, pedals, shifters, button boxes and force feedback (Docs/INPUT_DEVICES.md). The plain-C++ core (Input/Core) decides everything; this object is the engine side of it:
// it finds the devices (DirectInput on Windows, the engine's own pad input for the rest), publishes every control of every device as an engine key (HtsDev0_Axis1, HtsDev0_Btn12 ...) so that the
// ordinary key rebinding, the key polling of the pawn and Enhanced Input all see them, runs the calibration / capture ("press the pedal you want") for the Controls > Devices screen, saves the
// profile, and every frame turns the profile into one HtsInp::DriveFrame for the pawn and sends force feedback back to the wheel and rumble to the pad.
// No wheel hardware existed while this was written: the automation test feeds simulated devices through the same path (Simulate*), see the device matrix in the docs.
#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "Input/Core/HtsInpCapture.h"
#include "Input/Core/HtsInpMapper.h"
#include "Input/Core/HtsInpScan.h"

#include "HtsInputDevices.generated.h"

class APlayerController;
class FHtsDirectInput;
class FHtsDeviceChangeListener;

/** One row of the device list of the Controls > Devices screen. */
struct FHtsDeviceRow
{
	FString Id;                      // "046d:c24f#0"
	FString Name;                    // what the player sees: "Steering wheel (USB)"
	HtsInp::DeviceKind Kind = HtsInp::DeviceKind::Unknown;
	int32 Slot = -1;
	int32 Axes = 0, Buttons = 0, Hats = 0;
	bool bConnected = false;
	bool bForceFeedback = false;
	bool bSimulated = false;
};

DECLARE_MULTICAST_DELEGATE_TwoParams(FHtsDeviceEvent, bool /*bConnected*/, const FString& /*PlayerVisibleName*/);

UCLASS()
class HIMALAYANTRUCKSIM_API UHtsInputDevices : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	static UHtsInputDevices* Get(const UObject* WorldContext);

	/** Registers the engine keys HtsDevN_AxisM / _BtnM / _HatM_Dir once (safe to call again). Public so a test or the key table can rely on it before a game instance exists. */
	static void RegisterKeys();

	/** Every frame from the pawn: the mapper, the force feedback model and the sinks. PC may be null (no pad vibration then). */
	HtsInp::DriveFrame Update(float Dt, APlayerController* PC, const HtsInp::VehicleFeedback& Feedback, const HtsInp::FfbInput& Force, bool bPadVibration);

	// ------------------------------------------------------------------------------------------- profile and devices
	const HtsInp::InputProfile& GetProfile() const { return Profile; }
	/** Replaces the profile (sanitised through its own JSON round trip) and saves it. */
	void SetProfile(const HtsInp::InputProfile& NewProfile);
	/** The profile as the text the settings file carries (the UI session stores it as "controls.devices"). */
	FString GetProfileJson() const;
	void SetProfileJson(const FString& Text);
	TArray<FHtsDeviceRow> GetDevices() const;
	/** "Reset to defaults" of one device (its bindings are removed, its defaults applied) and saves. */
	void ResetDevice(const FString& DeviceId);
	const HtsInp::SlotTable& GetSlots() const { return Slots; }

	// ------------------------------------------------------------------------------------------- "press the control you want"
	void StartCapture(HtsInp::CaptureKind Kind, float TimeoutS = 10.f);
	void CancelCapture();
	HtsInp::CaptureState GetCaptureState() const { return Capture.State(); }
	/** After Found: the control as a profile source (device-relative) and the rest and pressed raw values (to preset the calibration of a pedal). */
	bool GetCaptureResult(HtsInp::Source& OutSource, double& OutRest, double& OutActive) const;
	/** After Found: the engine key the player pressed ("HtsDev0_Btn5", "Gamepad_LeftX"): what the Controls > Keys screen stores in a key slot while it waits for a press. */
	bool GetCaptureKey(FString& OutEngineKey) const;

	// ------------------------------------------------------------------------------------------- calibration
	/** Starts watching one control while the player moves it through its whole travel; FinishLearn gives the calibration (false: the axis did not move). */
	void BeginLearn(const FString& EngineKey);
	bool FinishLearn(HtsInp::Role Role, HtsInp::AxisCal& OutCal);
	/** The raw value of a key now (for the live bars of the screen); false when its device is not there. */
	bool GetRaw(const FString& EngineKey, double& OutValue) const;

	// ------------------------------------------------------------------------------------------- simulation (automation tests, and the dev machine without hardware)
	void SimulateDevice(const HtsInp::DeviceInfo& Info, const FString& Name);
	void SimulateValue(const FString& EngineKey, double Value);
	void SimulateUnplug(const FString& DeviceId);
	void ClearSimulation();
	/** Runs the device bookkeeping now instead of waiting for the next tick (tests). */
	void TickNow(APlayerController* PC, float Dt = 0.016f);

	/** Tests: loads the device table and registers the keys only (no ticker, no DirectInput, never touches the saved devices file); the keys go to the player controller you pass to TickNow / Update. */
	void InitializeForTesting();

	/** Tests set this false so a simulated wheel never overwrites the player's saved devices file. */
	void SetPersist(bool bOn) { bPersist = bOn; }

	/** The last two things that happened to devices (plugged in, unplugged), newest first, for the toast the HUD shows. */
	FHtsDeviceEvent OnDeviceEvent;
	bool WasForceClipped() const { return bForceClipped; }
	bool UsingWheel() const { return bWheelActive; }
	/** Test helper: the force the model produced last (what was handed to the wheel). */
	const HtsInp::FfbOut& LastForce() const { return LastFfb; }

private:
	struct FLive
	{
		HtsInp::DeviceInfo Info;
		FString Name;                // the product name the device reports (log only, never shown)
		int32 Slot = -1;
		int32 DiIndex = -1;          // index into the DirectInput list, -1 = simulated
		bool bSimulated = false;
	};

	bool Tick(float Dt);
	/** Asks DirectInput which devices are attached (expensive: only when ScanSchedule says so). False when it could not run yet (no game window): try again. */
	bool RefreshDevices();
	/** Starts listening for the OS's device-change message once the platform application exists (Windows). */
	void ListenForDeviceChanges();
	void Inject(APlayerController* PC, const FString& Key, double Value, bool bAxis);
	void LoadProfile();
	void SaveProfile() const;
	FString ProfilePath() const;
	void AddDevice(const FLive& L, bool bAnnounce);
	void RemoveDevice(const FString& Id);
	bool Sample(const FString& Key, double& Out) const;
	void FeedCapture(float Dt, APlayerController* PC);
	void SendPadVibration(APlayerController* PC, const HtsInp::FfbOut& Out, bool bOn);
	int32 FfbDeviceIndex() const;

	HtsInp::DeviceDb Db;
	HtsInp::InputProfile Profile;
	HtsInp::SlotTable Slots;
	HtsInp::Mapper Mapper;
	HtsInp::Capture Capture;
	HtsInp::RangeLearner Learner;
	HtsInp::FfbModel Model;
	HtsInp::FfbOut LastFfb;
	FString LearnKey;
	HtsInp::Source CaptureSource;

	TArray<FLive> Live;
	TMap<FString, double> Values;           // engine key -> latest raw value of every control of every device that is present
	TMap<FString, double> Simulated;
	FTSTicker::FDelegateHandle TickHandle;
	TSharedPtr<FHtsDirectInput> Di;
	TWeakObjectPtr<APlayerController> LastPc;
	double LastUpdateS = 0.0;
	bool bForceLive = false;
	bool bPersist = true;
	bool bDiInitTried = false;
	HtsInp::ScanSchedule ScanSchedule;                  // when the device list is read: at start and after a device change, never on a timer
	TSharedPtr<FHtsDeviceChangeListener> DeviceChange;   // Windows: raises a flag on WM_DEVICECHANGE
	bool bListening = false;
	bool bForceClipped = false;
	bool bWheelActive = false;
	uint64 PadLowHandle = 0, PadHighHandle = 0;
};
