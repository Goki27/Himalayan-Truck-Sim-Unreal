// Hts.Ui.Devices: Settings > Devices in the real engine with a simulated wheel (no hardware): the page is built and drawn offscreen with no device and with a wheel (pictures in claude_temp/out/ui_shots/devices),
// "press the pedal you want" runs through the real device layer (capture, binding, live bar), a calibration is finished, the sliders write the profile, a control that another role takes moves away
// from the first role, and a device pulled out while the page is open does not break it. Needs a renderer (AutomationTestToolset > RunTests "Hts.Ui.Devices").
#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Input/HtsInputDevices.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "UObject/StrongObjectPtr.h"
#include "UI/HtsUiStyle.h"
#include "UI/HtsUiSubsystem.h"
#include "UI/SHtsSettingsScreen.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SOverlay.h"

namespace
{
	UGameInstance* DevTestGameInstance()
	{
		static TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GEngine));
		return Instance.Get();
	}

	int32 DevShoot(const TSharedRef<SWidget>& Screen, const FString& File, FIntPoint Size = FIntPoint(1920, 1080))
	{
		const TSharedRef<SWidget> Framed = SNew(SOverlay)
			+ SOverlay::Slot()[ SNew(SBorder).BorderImage(HtsUiStyle::White()).BorderBackgroundColor(FSlateColor(HtsUiStyle::Hex(0x4A5C70))).Padding(0.f) ]
			+ SOverlay::Slot()[ Screen ];
		FWidgetRenderer Renderer(true, true);
		Renderer.DrawWidget(Framed, FVector2D(Size.X, Size.Y));
		UTextureRenderTarget2D* Target = Renderer.DrawWidget(Framed, FVector2D(Size.X, Size.Y));
		if (!Target) return -1;
		FlushRenderingCommands();
		FTextureRenderTargetResource* Resource = Target->GameThread_GetRenderTargetResource();
		TArray<FColor> Pixels;
		if (!Resource || !Resource->ReadPixels(Pixels) || Pixels.Num() != Size.X * Size.Y) return -1;
		TSet<uint32> Seen;
		for (int32 I = 0; I < Pixels.Num() && Seen.Num() < 60000; I += 5) Seen.Add(Pixels[I].DWColor() & 0x00F8F8F8u);
		for (FColor& P : Pixels) P.A = 255;
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Size.X, Size.Y, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
		FFileHelper::SaveArrayToFile(Png, *File);
		return Seen.Num();
	}

	HtsInp::DeviceInfo DevWheel(int32 Instance)
	{
		HtsInp::DeviceInfo D;
		D.Vendor = 0x1234; D.Product = 0x5678; D.Instance = Instance; D.KindHint = HtsInp::DeviceKind::Wheel; D.Axes = 6; D.Buttons = 24; D.Hats = 1; D.bFfb = true;
		return D;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsUiDevicesTest, "Hts.Ui.Devices", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHtsUiDevicesTest::RunTest(const FString& Parameters)
{
	if (!FSlateApplication::IsInitialized() || !FApp::CanEverRender())
	{
		AddWarning(TEXT("no renderer in this run: the devices page was not drawn"));
		return true;
	}
	UHtsUiSubsystem* Ui = NewObject<UHtsUiSubsystem>(DevTestGameInstance());
	Ui->AddToRoot();
	Ui->InitializeForTesting();
	UHtsInputDevices* Devs = NewObject<UHtsInputDevices>(DevTestGameInstance());
	Devs->AddToRoot();
	Devs->InitializeForTesting();
	Devs->SetPersist(false);                   // a simulated wheel never touches the player's devices file
	Ui->SetInputDevicesForTesting(Devs);
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("../claude_temp/out/ui_shots/devices")));
	const TWeakObjectPtr<UHtsUiSubsystem> Weak(Ui);
	const int32 Throttle = static_cast<int32>(HtsInp::Role::Throttle);

	// no device: the page says so and nothing breaks
	{
		const TSharedRef<SHtsSettings> Empty = SNew(SHtsSettings).Host(Weak).Tab(6);
		TestTrue(TEXT("the empty page is drawn"), DevShoot(Empty, FPaths::Combine(Root, TEXT("devices_none.png"))) >= 60);
		Empty->Tick(FGeometry(), 0.0, 0.016f);
	}

	// a wheel is plugged in: its steering axis is bound by itself
	Devs->SimulateDevice(DevWheel(0), TEXT("Test wheel"));
	Devs->TickNow(nullptr);
	TestEqual(TEXT("one device is listed"), Devs->GetDevices().Num(), 1);
	TestTrue(TEXT("the wheel got its steering axis"), Devs->GetProfile().Axes.count(HtsInp::Role::Steer) == 1);
	const TSharedRef<SHtsSettings> Page = SNew(SHtsSettings).Host(Weak).Tab(6);
	TestTrue(TEXT("the page with a wheel is drawn"), DevShoot(Page, FPaths::Combine(Root, TEXT("devices_wheel.png"))) >= 120);

	// "press the throttle": the capture learns the resting value, then the pedal moves
	const auto Pump = [&](int32 Frames, double Axis3)
	{
		for (int32 I = 0; I < Frames; ++I) { Devs->SimulateValue(TEXT("HtsDev0_Axis3"), Axis3); Devs->TickNow(nullptr, 0.02f); Page->Tick(FGeometry(), 0.0, 0.02f); }
	};
	Page->DevAssign(Throttle);
	TestEqual(TEXT("the page waits for the pedal"), Page->DevRole, Throttle);
	Pump(30, 0.0);
	Pump(20, 0.9);
	TestTrue(TEXT("the throttle is bound"), Devs->GetProfile().Axes.count(HtsInp::Role::Throttle) == 1);
	TestEqual(TEXT("the page is no longer waiting"), Page->DevRole, -1);
	TestTrue(TEXT("the status says what was found"), Page->DevStatus.Contains(TEXT("Axis 3")));
	TestTrue(TEXT("the label of the role is the control"), Page->DevBoundLabel(Throttle).Contains(TEXT("Axis 3")));
	Pump(5, 0.9);
	TestTrue(TEXT("the live bar follows the pedal"), Page->DevLive(Throttle, false) > 0.5);
	Pump(10, 0.0);
	TestTrue(TEXT("and falls back when it is released"), Page->DevLive(Throttle, false) < 0.1);
	TestTrue(TEXT("the page with a pedal is drawn"), DevShoot(Page, FPaths::Combine(Root, TEXT("devices_pedal.png"))) >= 120);

	// calibration: press and release, then the second press ends it
	Page->DevCalibrate(Throttle);
	TestTrue(TEXT("the page is calibrating"), Page->bDevLearning);
	Pump(10, 0.0); Pump(10, 0.8); Pump(10, 0.0);
	Page->DevCalibrate(Throttle);
	TestFalse(TEXT("the calibration ended"), Page->bDevLearning);
	TestTrue(TEXT("with the travel the pedal showed"), Devs->GetProfile().Axes.at(HtsInp::Role::Throttle).Cal.RawMax > 0.7);

	// a calibration of an axis that never moved is refused: the range stays
	Page->DevCalibrate(Throttle);
	Pump(10, 0.0);
	const double Before = Devs->GetProfile().Axes.at(HtsInp::Role::Throttle).Cal.RawMax;
	Page->DevCalibrate(Throttle);
	TestEqual(TEXT("an axis that did not move keeps its range"), Devs->GetProfile().Axes.at(HtsInp::Role::Throttle).Cal.RawMax, Before);

	// the sliders write the profile; values out of range are held by the profile's own sanitising
	Page->DevEditAxis(Throttle, [](HtsInp::AxisCal& C) { C.Deadzone = 0.2; C.Curve = 99.0; });
	TestNearlyEqual(TEXT("dead zone kept"), static_cast<float>(Devs->GetProfile().Axes.at(HtsInp::Role::Throttle).Cal.Deadzone), 0.2f, 0.001f);
	TestTrue(TEXT("a curve of 99 is clamped"), Devs->GetProfile().Axes.at(HtsInp::Role::Throttle).Cal.Curve <= 3.0);
	Page->DevEditProfile([](HtsInp::InputProfile& P) { P.Ffb.Strength = 5.0; P.Steer.LockToLockDeg = 5000.0; P.Ffb.MaxForce = 1.0; });
	TestTrue(TEXT("force strength is clamped"), Devs->GetProfile().Ffb.Strength <= 1.0);
	TestTrue(TEXT("lock to lock is clamped"), Devs->GetProfile().Steer.LockToLockDeg <= 1080.0);
	TestTrue(TEXT("the force limit stays under 0.9"), Devs->GetProfile().Ffb.MaxForce <= 0.9);

	// a control that another role takes moves: the brake takes the throttle's axis
	Page->DevAssign(static_cast<int32>(HtsInp::Role::Brake));
	Pump(30, 0.0);
	Pump(20, 0.9);
	TestTrue(TEXT("the brake has the control now"), Devs->GetProfile().Axes.count(HtsInp::Role::Brake) == 1);
	TestTrue(TEXT("and the throttle lost it"), Devs->GetProfile().Axes.count(HtsInp::Role::Throttle) == 0);

	// nothing moves: the capture times out and the page says so
	Page->DevAssign(static_cast<int32>(HtsInp::Role::Clutch));
	for (int32 I = 0; I < 700; ++I) { Devs->TickNow(nullptr, 0.02f); Page->Tick(FGeometry(), 0.0, 0.02f); }
	TestEqual(TEXT("the page stops waiting"), Page->DevRole, -1);
	TestTrue(TEXT("and says nothing moved"), Page->DevStatus == Ui->T("input.bind.timeout"));

	// the device is named by its translated kind, not by the database name
	TestTrue(TEXT("the label uses the translated kind of device"), Page->DevBoundLabel(static_cast<int32>(HtsInp::Role::Brake)).StartsWith(Ui->T("input.kind.wheel")));

	// the gear lever: each control is assigned by pressing a button of the device, gates are numbered one after another
	const auto PressButton = [&](const TCHAR* Key)
	{
		for (int32 I = 0; I < 30; ++I) { Devs->SimulateValue(Key, 0.0); Devs->TickNow(nullptr, 0.02f); Page->Tick(FGeometry(), 0.0, 0.02f); }
		for (int32 I = 0; I < 12; ++I) { Devs->SimulateValue(Key, 1.0); Devs->TickNow(nullptr, 0.02f); Page->Tick(FGeometry(), 0.0, 0.02f); }
		Devs->SimulateValue(Key, 0.0);
		Devs->TickNow(nullptr, 0.02f);
	};
	Page->DevAssignShifter(0, 1);
	TestEqual(TEXT("the page waits for a lever button"), Page->DevShifterControl, 0);
	PressButton(TEXT("HtsDev0_Btn5"));
	TestEqual(TEXT("gate 1 is bound"), static_cast<int32>(Devs->GetProfile().Shifter.Gates.size()), 1);
	TestTrue(TEXT("and shows the button"), Page->DevShifterLabel(0, 1).Contains(TEXT("Button 5")));
	Page->DevAssignShifter(0, 2);
	PressButton(TEXT("HtsDev0_Btn6"));
	TestEqual(TEXT("gate 2 follows"), static_cast<int32>(Devs->GetProfile().Shifter.Gates.size()), 2);
	Page->DevAssignShifter(0, 3);
	PressButton(TEXT("HtsDev0_Btn5"));   // a button another gate already uses is refused, not moved
	TestEqual(TEXT("a used button is refused"), static_cast<int32>(Devs->GetProfile().Shifter.Gates.size()), 2);
	TestFalse(TEXT("and the page says why"), Page->DevStatus.IsEmpty());
	Page->DevAssignShifter(1, 0);
	PressButton(TEXT("HtsDev0_Btn7"));
	TestFalse(TEXT("reverse is bound"), Devs->GetProfile().Shifter.Reverse.Empty());
	Page->DevAssignShifter(0, 4);                // a gate with a hole before it: the device layer refuses it
	PressButton(TEXT("HtsDev0_Btn8"));
	TestEqual(TEXT("no hole in the gates"), static_cast<int32>(Devs->GetProfile().Shifter.Gates.size()), 2);
	Page->DevAssignShifter(2, 0);
	Page->DevCancel(true);                       // cancelled before anything was pressed
	TestEqual(TEXT("a cancelled assignment leaves no wait"), Page->DevShifterControl, -1);
	TestTrue(TEXT("the lever page is drawn"), DevShoot(Page, FPaths::Combine(Root, TEXT("devices_lever.png")), FIntPoint(1920, 3600)) >= 120);

	// Controls > Keys: a wheel button pressed while a key slot waits goes into the slot
	{
		const TSharedRef<SHtsSettings> Keys = SNew(SHtsSettings).Host(Weak).Tab(2);
		Keys->StartCapture(TEXT("Horn"), HtsUi::BindSlot::Key2);
		TestTrue(TEXT("the key slot waits"), Keys->bCapturing);
		for (int32 I = 0; I < 30; ++I) { Devs->SimulateValue(TEXT("HtsDev0_Btn9"), 0.0); Devs->TickNow(nullptr, 0.02f); Keys->Tick(FGeometry(), 0.0, 0.02f); }
		for (int32 I = 0; I < 12; ++I) { Devs->SimulateValue(TEXT("HtsDev0_Btn9"), 1.0); Devs->TickNow(nullptr, 0.02f); Keys->Tick(FGeometry(), 0.0, 0.02f); }
		TestFalse(TEXT("the slot stopped waiting"), Keys->bCapturing);
		TestEqual(TEXT("and holds the wheel button"), FString(Ui->GetBindings().Effective("Horn", HtsUi::BindSlot::Key2).c_str()), FString(TEXT("HtsDev0_Btn9")));
		Devs->SimulateValue(TEXT("HtsDev0_Btn9"), 0.0);
		Devs->TickNow(nullptr, 0.02f);
	}

	// the same page in Hindi (Devanagari text, longer words)
	Ui->EditSettings().Language.Language = HtsUi::Lang::Hi;
	{
		const TSharedRef<SHtsSettings> HiPage = SNew(SHtsSettings).Host(Weak).Tab(6);
		TestTrue(TEXT("the Hindi page is drawn"), DevShoot(HiPage, FPaths::Combine(Root, TEXT("devices_hi.png"))) >= 120);
	}
	Ui->EditSettings().Language.Language = HtsUi::Lang::En;

	// the device is pulled out: the page notices and does not crash on a missing device
	Devs->SimulateUnplug(Devs->GetDevices()[0].Id);
	Devs->TickNow(nullptr, 0.02f);
	Page->Tick(FGeometry(), 0.0, 0.02f);
	TestTrue(TEXT("the unplugged page is drawn"), DevShoot(Page, FPaths::Combine(Root, TEXT("devices_unplugged.png"))) >= 60);

	Devs->ClearSimulation();
	Devs->RemoveFromRoot();
	Ui->RemoveFromRoot();
	return true;
}

#endif
