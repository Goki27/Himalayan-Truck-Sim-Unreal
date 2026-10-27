// Hts.Input.Devices: the device layer in the real engine without any hardware. A simulated steering wheel with a shifter and a simulated pedal box are plugged in and moved through the same path a real
// DirectInput device takes: published as engine keys (HtsDev0_Axis1 ...), read by the mapper, calibrated, turned into a DriveFrame, and answered with force feedback. The key state is a real UPlayerInput.
// What it does NOT prove: that DirectInput delivers the right numbers for a real wheel and that the wheel's motor follows the effects (no wheel was attached); see Docs/INPUT_DEVICES.md.
// Run in the editor: AutomationTestToolset > RunTests "Hts.Input".
#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Components/InputComponent.h"
#include "GameFramework/PlayerInput.h"
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#include "Input/HtsInputDevices.h"

namespace
{
	UGameInstance* InputTestGameInstance()
	{
		static TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
		return Instance.Get();
	}

	HtsInp::DeviceInfo InpTestWheel()
	{
		HtsInp::DeviceInfo I;
		I.Vendor = 0x046d; I.Product = 0xc24f; I.Instance = 0; I.KindHint = HtsInp::DeviceKind::Wheel; I.Axes = 3; I.Buttons = 24; I.Hats = 1; I.bFfb = true;
		return I;
	}

	HtsInp::DeviceInfo InpTestPedals()
	{
		HtsInp::DeviceInfo I;
		I.Vendor = 0x1234; I.Product = 0x0001; I.Instance = 0; I.KindHint = HtsInp::DeviceKind::Unknown; I.Axes = 3; I.Buttons = 0;
		return I;
	}

	FString InpK(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsInputDevicesTest, "Hts.Input.Devices", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHtsInputDevicesTest::RunTest(const FString& Parameters)
{
	// 1. the keys exist, with the right shape
	UHtsInputDevices::RegisterKeys();
	TestTrue(TEXT("axis key registered"), FKey(*InpK(HtsInp::AxisKey(3, 7))).IsValid());
	TestTrue(TEXT("axis key is an analogue key"), FKey(*InpK(HtsInp::AxisKey(0, 0))).IsAxis1D());
	TestTrue(TEXT("button key registered"), FKey(*InpK(HtsInp::ButtonKey(0, 127))).IsValid());
	TestFalse(TEXT("button key is not analogue"), FKey(*InpK(HtsInp::ButtonKey(0, 0))).IsAxis1D());
	TestTrue(TEXT("hat key registered"), FKey(*InpK(HtsInp::HatKey(2, 3, 3))).IsValid());
	TestFalse(TEXT("a fifth device slot does not exist"), FKey(TEXT("HtsDev4_Axis1")).IsValid());

	// 2. a real player controller with a real input system in a transient world: the device keys are injected with APlayerController::InputKey, the way the game does it
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("HtsInputTestWorld"));
	if (!TestNotNull(TEXT("test world"), World)) return false;
	APlayerController* PC = World->SpawnActor<APlayerController>();
	if (!TestNotNull(TEXT("player controller"), PC)) { World->DestroyWorld(false); return false; }
	PC->InitInputSystem();
	if (!TestNotNull(TEXT("player input"), PC->PlayerInput.Get())) { World->DestroyWorld(false); return false; }
	UHtsInputDevices* D = NewObject<UHtsInputDevices>(InputTestGameInstance());
	D->InitializeForTesting();

	// 3. plug in a wheel (it gets its steering axis by itself) and a pedal box (it gets nothing: the player presses the pedals)
	D->SimulateDevice(InpTestWheel(), TEXT("test wheel"));
	D->SimulateDevice(InpTestPedals(), TEXT("test pedals"));
	TestEqual(TEXT("two devices listed"), D->GetDevices().Num(), 2);
	const HtsInp::InputProfile& P0 = D->GetProfile();
	TestEqual(TEXT("only the wheel's steering is bound by default"), static_cast<int32>(P0.Axes.size()), 1);
	TestTrue(TEXT("steer bound"), P0.Axes.count(HtsInp::Role::Steer) == 1);
	const int32 WheelSlot = D->GetSlots().Find("046d:c24f#0");
	const int32 PedalSlot = D->GetSlots().Find("1234:0001#0");
	TestEqual(TEXT("wheel in slot 0"), WheelSlot, 0);
	TestEqual(TEXT("pedals in slot 1"), PedalSlot, 1);
	for (const FHtsDeviceRow& Row : D->GetDevices()) TestTrue(TEXT("no brand in the name the player sees"), Row.Name.Contains(TEXT("(USB)")) || Row.Name == TEXT("USB device"));

	// 4. "press the pedal you want for the clutch": the pedal box rests at +1 and the clutch goes to -1
	const FString ClutchKey = InpK(HtsInp::AxisKey(PedalSlot, 2));
	auto SetPedals = [&](double Clutch, double Brake, double Throttle)
	{
		D->SimulateValue(InpK(HtsInp::AxisKey(PedalSlot, 2)), Clutch);
		D->SimulateValue(InpK(HtsInp::AxisKey(PedalSlot, 1)), Brake);
		D->SimulateValue(InpK(HtsInp::AxisKey(PedalSlot, 0)), Throttle);
	};
	SetPedals(1.0, 1.0, 1.0);
	D->StartCapture(HtsInp::CaptureKind::Axis, 10.f);
	for (int32 I = 0; I < 40; ++I) D->TickNow(PC);
	TestTrue(TEXT("waiting for a move"), D->GetCaptureState() == HtsInp::CaptureState::Waiting);
	for (int32 I = 0; I <= 30; ++I) { SetPedals(1.0 - I * (2.0 / 30.0), 1.0, 1.0); D->TickNow(PC); }
	for (int32 I = 0; I < 30; ++I) D->TickNow(PC);
	HtsInp::Source Found; double Rest = 0.0, Active = 0.0;
	TestTrue(TEXT("the moved pedal was found"), D->GetCaptureResult(Found, Rest, Active));
	TestEqual(TEXT("it is the clutch pedal"), InpK(Found.Key), FString(TEXT("Axis3")));
	TestEqual(TEXT("on the pedal box"), InpK(Found.Device), FString(TEXT("1234:0001#0")));
	TestTrue(TEXT("rest read +1, pressed -1"), FMath::IsNearlyEqual(Rest, 1.0, 1e-6) && FMath::IsNearlyEqual(Active, -1.0, 1e-6));

	// 5. calibrate it (press and release a few times), bind it, and the other two pedals the same way
	D->BeginLearn(ClutchKey);
	for (int32 Rep = 0; Rep < 2; ++Rep)
	{
		for (int32 I = 0; I <= 20; ++I) { SetPedals(1.0 - I * 0.1, 1.0, 1.0); D->TickNow(PC); }
		for (int32 I = 0; I <= 20; ++I) { SetPedals(-1.0 + I * 0.1, 1.0, 1.0); D->TickNow(PC); }
	}
	HtsInp::AxisCal Cal;
	TestTrue(TEXT("calibration found a range"), D->FinishLearn(HtsInp::Role::Clutch, Cal));
	TestTrue(TEXT("a pedal that reads +1 at rest is reversed by itself"), Cal.RawMin > Cal.RawMax);
	HtsInp::InputProfile P = D->GetProfile();
	HtsInp::BindAxis(P, HtsInp::Role::Clutch, Found, Cal);
	HtsInp::AxisCal Pedal; Pedal.Mode = HtsInp::AxisMode::Pedal; Pedal.RawMin = 1.0; Pedal.RawMax = -1.0;
	HtsInp::BindAxis(P, HtsInp::Role::Brake, { "1234:0001#0", "Axis2" }, Pedal);
	HtsInp::BindAxis(P, HtsInp::Role::Throttle, { "1234:0001#0", "Axis1" }, Pedal);
	// an H-pattern lever on the wheel's buttons 10..13, reverse 14, range switch 15
	for (int32 G = 0; G < 4; ++G) P.Shifter.Gates.push_back({ "046d:c24f#0", "Btn" + std::to_string(10 + G) });
	P.Shifter.Reverse = { "046d:c24f#0", "Btn14" };
	P.Shifter.Range = { "046d:c24f#0", "Btn15" };
	P.Shifter.Cfg.Positions = 4; P.Shifter.Cfg.bRange = true;
	D->SetProfile(P);
	TestEqual(TEXT("four roles bound"), static_cast<int32>(D->GetProfile().Axes.size()), 4);
	TestTrue(TEXT("shifter kept"), D->GetProfile().Shifter.Present());

	// 6. drive: wheel, pedals, lever through the whole path
	HtsInp::VehicleFeedback Fb; Fb.bClutchRequired = true; Fb.CurrentGear = 0;
	HtsInp::FfbInput Force; Force.SpeedMs = 10.0; Force.bEngineRunning = true; Force.EngineRpm = 1200.0;
	auto Frame = [&](float Dt = 0.016f) { D->TickNow(PC); PC->PlayerInput->ProcessInputStack(TArray<UInputComponent*>(), Dt, false); return D->Update(Dt, PC, Fb, Force, false); };   // ProcessInputStack: what the player controller does every tick with the injected keys
	D->SimulateValue(InpK(HtsInp::AxisKey(WheelSlot, 0)), 0.5);
	SetPedals(-1.0, 1.0, 0.0);                                              // clutch down, brake up, throttle half
	HtsInp::DriveFrame F;
	for (int32 I = 0; I < 5; ++I) F = Frame();
	TestTrue(TEXT("steer / throttle / brake / clutch present"), F.bHasSteer && F.bHasThrottle && F.bHasBrake && F.bHasClutch);
	TestTrue(TEXT("wheel is absolute"), F.bSteerAbsolute);
	TestTrue(TEXT("steer is half"), FMath::IsNearlyEqual(F.Steer, 0.5, 1e-6));
	TestTrue(TEXT("clutch is down"), FMath::IsNearlyEqual(F.Clutch, 1.0, 1e-6));
	TestTrue(TEXT("brake is up"), FMath::IsNearlyEqual(F.Brake, 0.0, 1e-6));
	TestTrue(TEXT("throttle is half"), FMath::IsNearlyEqual(F.Throttle, 0.5, 1e-6));
	TestTrue(TEXT("the key state of the engine agrees: axis key"), FMath::IsNearlyEqual(PC->PlayerInput->GetRawKeyValue(FKey(*InpK(HtsInp::AxisKey(WheelSlot, 0)))), 0.5f, 1e-4f));
	D->SimulateValue(InpK(HtsInp::ButtonKey(WheelSlot, 11)), 1.0);        // the lever to the third gate
	for (int32 I = 0; I < 6; ++I) F = Frame();
	TestEqual(TEXT("lever reads gear 3"), F.LeverGear, 3);
	TestTrue(TEXT("button key is down in the engine"), PC->PlayerInput->IsPressed(FKey(*InpK(HtsInp::ButtonKey(WheelSlot, 11)))));
	bool bRequested = false;
	for (int32 I = 0; I < 30 && !bRequested; ++I) { F = Frame(); bRequested = F.GearRequest == 3; }
	TestTrue(TEXT("a gear request for gear 3 was sent with the clutch down"), bRequested);
	SetPedals(1.0, 1.0, 1.0);                                              // clutch up: nothing more may be requested while Pure real needs the clutch
	Fb.CurrentGear = 0;
	bool bSent = false;
	for (int32 I = 0; I < 30; ++I) bSent = bSent || Frame().GearRequest != INT_MIN;
	TestFalse(TEXT("no request without the clutch in Pure real"), bSent);

	// 7. force feedback: a right turn pushes back, a stall cuts, a pause fades out
	Force.SelfAligningNm = -900.0;
	for (int32 I = 0; I < 120; ++I) Frame(1.f / 120.f);
	TestTrue(TEXT("the self-aligning torque of a right turn pushes the wheel left"), D->LastForce().Constant < -0.1);
	TestTrue(TEXT("never above the safe clamp"), FMath::Abs(D->LastForce().Constant) <= HtsInp::FfbHardCap + 1e-9);
	D->Update(0.6f, PC, Fb, Force, false);
	TestTrue(TEXT("a stalled frame gives no force"), FMath::IsNearlyZero(D->LastForce().Constant));
	Force.bPaused = true;
	for (int32 I = 0; I < 120; ++I) Frame(1.f / 120.f);
	TestTrue(TEXT("paused: no force"), FMath::IsNearlyZero(D->LastForce().Constant));
	Force.bPaused = false;

	// 8. the break tests: pull the pedal box out in the middle of a shift, NaN on the wheel, a third and fourth device, and a replug
	SetPedals(-1.0, 1.0, 1.0);
	for (int32 I = 0; I < 5; ++I) F = Frame();
	D->SimulateUnplug(TEXT("1234:0001#0"));
	F = Frame();
	TestTrue(TEXT("unplugging reports a lost device"), F.bDeviceLost);
	TestTrue(TEXT("the clutch fades, it does not snap"), F.bHasClutch && F.Clutch < 1.0 && F.Clutch > 0.8);
	for (int32 I = 0; I < 60; ++I) F = Frame();
	TestFalse(TEXT("after the fade the pedals are gone and the keyboard takes over"), F.bHasClutch || F.bHasThrottle || F.bHasBrake);
	TestTrue(TEXT("the wheel is still there"), F.bHasSteer);
	D->SimulateValue(InpK(HtsInp::AxisKey(WheelSlot, 0)), std::numeric_limits<double>::quiet_NaN());
	for (int32 I = 0; I < 10; ++I) F = Frame();
	TestTrue(TEXT("a few NaN frames keep the last steering"), F.bHasSteer && FMath::IsFinite(F.Steer));
	D->SimulateValue(InpK(HtsInp::AxisKey(WheelSlot, 0)), 0.0);
	D->SimulateDevice(InpTestPedals(), TEXT("test pedals again"));
	SetPedals(1.0, 1.0, -1.0);
	for (int32 I = 0; I < 5; ++I) F = Frame();
	TestEqual(TEXT("the pedal box is back in its old slot"), D->GetSlots().Find("1234:0001#0"), 1);
	TestTrue(TEXT("and its bindings work again"), F.bHasThrottle && FMath::IsNearlyEqual(F.Throttle, 1.0, 1e-6));
	for (int32 N = 0; N < 6; ++N)
	{
		HtsInp::DeviceInfo Extra = InpTestWheel(); Extra.Vendor = 0x2000 + N; Extra.Product = 1;
		D->SimulateDevice(Extra, TEXT("extra"));
	}
	int32 Connected = 0;
	for (const FHtsDeviceRow& Row : D->GetDevices()) if (Row.bConnected) ++Connected;
	TestTrue(TEXT("no more than four connected"), Connected <= HtsInp::MaxSlots);

	// 9. profile text round trip through the subsystem
	const FString Json = D->GetProfileJson();
	D->SetProfileJson(Json);
	TestEqual(TEXT("profile text is stable"), D->GetProfileJson(), Json);
	D->SetProfileJson(TEXT("{ not json"));
	TestEqual(TEXT("damaged text changes nothing"), D->GetProfileJson(), Json);

	D->ClearSimulation();
	World->DestroyWorld(false);
	return true;
}

#endif
