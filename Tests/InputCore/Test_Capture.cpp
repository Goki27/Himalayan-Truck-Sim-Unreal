#include "HtsTest.h"

#include <cmath>
#include <limits>

#include "Input/Core/HtsInpCapture.h"
#include "Input/Core/HtsInpSlots.h"

using namespace HtsInp;

namespace
{
	constexpr double NaN = std::numeric_limits<double>::quiet_NaN();

	/** A scripted desk: the resting values of a wheel (HtsDev0_Axis1), three pedals (Axis3..5) and a noisy dead axis (Axis6), moved by a function of time. */
	struct Desk
	{
		double T = 0.0;
		double Wheel = 0.0, Clutch = 1.0, Brake = 1.0, Throttle = 1.0;    // pedals rest at +1 (reversed)
		double Noise = 0.0;
		std::vector<KeyValue> Frame()
		{
			Noise = std::sin(T * 91.0) * 0.12;
			return { { AxisKey(0, 0), Wheel }, { AxisKey(0, 2), Clutch }, { AxisKey(0, 3), Brake }, { AxisKey(0, 4), Throttle }, { AxisKey(0, 5), Noise }, { ButtonKey(0, 4), 0.0 } };
		}
	};

	void Run(Capture& C, Desk& D, double Seconds, double Dt = 1.0 / 60.0)
	{
		for (double T = 0.0; T < Seconds && !C.Done(); T += Dt) { D.T += Dt; C.Feed(Dt, D.Frame()); }
	}
}

HTS_TEST(Capture_FindsThePedalThatWasPressed)
{
	Capture C;
	C.Start(CaptureKind::Axis);
	Desk D;
	Run(C, D, 0.5);                                    // quiet: baseline and waiting
	HTS_CHECK(C.State() == CaptureState::Waiting);
	for (int I = 0; I <= 30; ++I) { D.Clutch = 1.0 - I * (2.0 / 30.0); D.T += 1.0 / 60.0; C.Feed(1.0 / 60.0, D.Frame()); }   // the clutch goes from +1 to -1
	Run(C, D, 0.5);
	HTS_REQUIRE(C.State() == CaptureState::Found);
	HTS_CHECK_EQ(C.Key(), AxisKey(0, 2));
	HTS_CHECK_NEAR(C.Rest(), 1.0, 1e-9);
	HTS_CHECK_NEAR(C.Active(), -1.0, 1e-9);
}

HTS_TEST(Capture_NoisyAxisIsNeverTheAnswer)
{
	Capture C;
	C.Start(CaptureKind::Axis, 3.0);
	Desk D;
	Run(C, D, 4.0);                                    // nothing is touched, the dead axis wanders by 0.24 peak to peak
	HTS_CHECK(C.State() == CaptureState::TimedOut);
	HTS_CHECK(C.Key().empty());
}

HTS_TEST(Capture_TwoMovesAtOnceTheBiggerWins)
{
	Capture C;
	C.Start(CaptureKind::Axis);
	Desk D;
	Run(C, D, 0.4);
	for (int I = 0; I <= 20; ++I) { D.Wheel = I * 0.02; D.Brake = 1.0 - I * 0.1; D.T += 1.0 / 60.0; C.Feed(1.0 / 60.0, D.Frame()); }   // wheel moves 0.4, brake moves 2.0
	Run(C, D, 0.5);
	HTS_REQUIRE(C.State() == CaptureState::Found);
	HTS_CHECK_EQ(C.Key(), AxisKey(0, 3));
}

HTS_TEST(Capture_ABriefTouchBelowTheHoldTimeDoesNotCount)
{
	Capture C;
	C.Start(CaptureKind::Axis, 2.0);
	Desk D;
	Run(C, D, 0.5);
	D.Throttle = -1.0; D.T += 1.0 / 60.0; C.Feed(1.0 / 60.0, D.Frame());    // one frame of a bump
	D.Throttle = 1.0;
	Run(C, D, 2.5);
	HTS_CHECK(C.State() == CaptureState::TimedOut);
}

HTS_TEST(Capture_ButtonFindsTheFirstPressed)
{
	Capture C;
	C.Start(CaptureKind::Button);
	std::vector<KeyValue> F = { { ButtonKey(0, 4), 0.0 }, { ButtonKey(0, 5), 0.0 }, { AxisKey(0, 0), 0.7 } };
	for (int I = 0; I < 10; ++I) C.Feed(0.016, F);
	HTS_CHECK(C.State() == CaptureState::Waiting || C.State() == CaptureState::Baseline);
	F[1].Value = 1.0;
	C.Feed(0.016, F);
	HTS_REQUIRE(C.State() == CaptureState::Found);
	HTS_CHECK_EQ(C.Key(), ButtonKey(0, 5));            // an axis that sits at 0.7 is not a button press
}

HTS_TEST(Capture_ButtonAlreadyHeldAtStartIsNotAPress)
{
	Capture C;
	C.Start(CaptureKind::Button, 1.0);
	std::vector<KeyValue> F = { { ButtonKey(0, 0), 1.0 } };    // a stuck button, or the key that was pressed to open the screen
	for (int I = 0; I < 120; ++I) C.Feed(0.016, F);
	HTS_CHECK(C.State() == CaptureState::TimedOut);
}

HTS_TEST(Capture_NaNAndEmptyFramesAreHarmless)
{
	Capture C;
	C.Start(CaptureKind::Axis, 1.0);
	for (int I = 0; I < 30; ++I) C.Feed(0.016, { { "a", NaN }, { "b", NaN } });
	for (int I = 0; I < 100; ++I) C.Feed(0.016, {});
	HTS_CHECK(C.State() == CaptureState::TimedOut);
	C.Feed(0.016, { { "a", 1.0 } });                   // a frame after the end changes nothing
	HTS_CHECK(C.State() == CaptureState::TimedOut);
}

HTS_TEST(Capture_CancelAndRestart)
{
	Capture C;
	C.Start(CaptureKind::Axis);
	C.Cancel();
	HTS_CHECK(C.State() == CaptureState::Idle);
	C.Feed(0.016, { { "a", 0.0 } });
	HTS_CHECK(C.State() == CaptureState::Idle);
	C.Start(CaptureKind::Axis);
	HTS_CHECK(C.State() == CaptureState::Baseline);
}

HTS_TEST(Capture_ADeviceThatAppearsLateGetsItsOwnBaseline)
{
	Capture C;
	C.Start(CaptureKind::Axis);
	for (int I = 0; I < 40; ++I) C.Feed(0.016, { { "a", 0.0 } });
	for (int I = 0; I < 20; ++I) C.Feed(0.016, { { "a", 0.0 }, { "late", 1.0 } });    // plugged in during the capture, resting at +1
	HTS_CHECK(C.State() == CaptureState::Waiting);     // it must not look like a press
	for (int I = 0; I < 30; ++I) C.Feed(0.016, { { "a", 0.0 }, { "late", 1.0 - I * 0.07 } });
	for (int I = 0; I < 20; ++I) C.Feed(0.016, { { "a", 0.0 }, { "late", -1.0 } });
	HTS_CHECK(C.State() == CaptureState::Found);
	HTS_CHECK_EQ(C.Key(), "late");
}
