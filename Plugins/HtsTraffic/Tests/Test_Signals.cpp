#include "HtsTest.h"

#include "HtsSignals.h"

#include <cmath>

using namespace Hts;
using HtsTest::Show;

// What the traffic's horns and lamps do on screen and in the ears (the core says who honks, flashes or indicates; HtsSignals says how
// that looks and sounds; the engine layer plays it).

HTS_TEST(Signals_EachKindOfVehicleHasItsOwnHorn)
{
	HTS_CHECK(HornClassOf(VehicleCategory::Motorbike) == HornClass::Bike);
	HTS_CHECK(HornClassOf(VehicleCategory::Scooter) == HornClass::Bike);
	HTS_CHECK(HornClassOf(VehicleCategory::ThreeWheeler) == HornClass::Small);
	HTS_CHECK(HornClassOf(VehicleCategory::Tractor) == HornClass::Small);
	for (const VehicleCategory C : { VehicleCategory::Hatchback, VehicleCategory::Suv, VehicleCategory::Mpv, VehicleCategory::Van, VehicleCategory::Pickup })
		HTS_CHECK(HornClassOf(C) == HornClass::Car);
	HTS_CHECK(HornClassOf(VehicleCategory::Bus) == HornClass::Bus);
	for (const VehicleCategory C : { VehicleCategory::Truck, VehicleCategory::Tanker, VehicleCategory::MiniTruck })
		HTS_CHECK(HornClassOf(C) == HornClass::Truck);
}

HTS_TEST(Signals_AHonkIsATapAndADoubleHonkTwo)
{
	// a honk: one tap; a double honk ("horn please", overtaking): two shorter taps with a gap; a flash makes no sound
	const SignalShape Honk = ShapeOf(DriverEvent::Kind::Honk);
	const SignalShape Double = ShapeOf(DriverEvent::Kind::DoubleHonk);
	const SignalShape Flash = ShapeOf(DriverEvent::Kind::Flash);
	HTS_CHECK_EQ(Honk.Taps, 1);
	HTS_CHECK(Honk.TapSeconds >= 0.25 && Honk.TapSeconds <= 0.6);
	HTS_CHECK_EQ(Double.Taps, 2);
	HTS_CHECK(Double.TapSeconds < Honk.TapSeconds && Double.GapSeconds > 0.08);
	HTS_CHECK_EQ(Flash.Taps, 0);
	HTS_CHECK(Flash.LampSeconds > 0.2 && Flash.LampSeconds < 0.6); // dipped and back
	HTS_CHECK(Honk.LampSeconds == 0.0);
	// when the horn sounds within a double honk
	HTS_CHECK(HornOn(Double, 0.05));
	HTS_CHECK(!HornOn(Double, Double.TapSeconds + Double.GapSeconds * 0.5));
	HTS_CHECK(HornOn(Double, Double.TapSeconds + Double.GapSeconds + 0.02));
	HTS_CHECK(!HornOn(Double, 2.0 * Double.TapSeconds + Double.GapSeconds + 0.01));
	HTS_CHECK(!HornOn(Honk, -0.1) && !HornOn(Honk, NoValue));
	HTS_CHECK_NEAR(SignalLength(Double), 2.0 * Double.TapSeconds + Double.GapSeconds, 1e-9);
	HTS_CHECK_NEAR(SignalLength(Flash), Flash.LampSeconds, 1e-9);
}

HTS_TEST(Signals_AnIndicatorBlinksAboutOnceAndAHalfASecond)
{
	// Indian vehicles: 60-120 flashes a minute (CMVR 102); half on, half off
	int On = 0, Changes = 0;
	bool Last = IndicatorLampOn(0.0);
	for (int I = 0; I < 6000; ++I) // 60 s at 100 Hz
	{
		const bool B = IndicatorLampOn(I * 0.01);
		On += B ? 1 : 0;
		Changes += B != Last ? 1 : 0;
		Last = B;
	}
	const double FlashesPerMinute = Changes / 2.0;
	HTS_CHECK_MSG(FlashesPerMinute >= 60.0 && FlashesPerMinute <= 120.0, Show(FlashesPerMinute) + " flashes a minute");
	HTS_CHECK_NEAR(On / 6000.0, 0.5, 0.02);
	HTS_CHECK(!IndicatorLampOn(NoValue));
}

HTS_TEST(Signals_TheBrakeLampsShowTheBrakeNotTheSpeed)
{
	// lit while the driver brakes (more than the drag of a lifted foot) and while he holds the vehicle standing; never from the speed
	// alone, and without flicker at the edge (hysteresis)
	HTS_CHECK(!BrakeLampOn(0.0, 12.0, false));     // cruising
	HTS_CHECK(!BrakeLampOn(-0.3, 12.0, false));    // lifting off: the engine's drag, no pedal
	HTS_CHECK(BrakeLampOn(-1.5, 12.0, false));     // braking
	HTS_CHECK(BrakeLampOn(-1.5, 0.5, false));      // braking to the stop line
	HTS_CHECK(BrakeLampOn(0.0, 0.0, false));       // standing: foot on the brake
	HTS_CHECK(!BrakeLampOn(1.0, 0.0, true));       // pulling away
	HTS_CHECK(BrakeLampOn(-0.45, 10.0, true));     // already lit: stays lit until the braking is really over
	HTS_CHECK(!BrakeLampOn(-0.2, 10.0, true));
	HTS_CHECK(!BrakeLampOn(NoValue, 10.0, false) && !BrakeLampOn(-2.0, NoValue, false));
	// a jerk-limited brake ramp from cruising to -3 m/s2 and back: the lamp switches on once and off once
	int Switches = 0;
	bool On = false;
	for (int I = 0; I <= 400; ++I)
	{
		const double T = I * 0.01, A = T < 2.0 ? -1.5 * T : -3.0 + 1.5 * (T - 2.0);
		const bool Now = BrakeLampOn(A, 10.0, On);
		Switches += Now != On ? 1 : 0;
		On = Now;
	}
	HTS_CHECK_EQ(Switches, 2);
}

HTS_TEST(Signals_HeadlightsComeOnAtDuskEachDriverAtHisOwnTime)
{
	// by the daylight (0 night .. 1 full day): on at night, off by day; at dusk each driver switches at a level of his own, so a column
	// does not light up as one; in fog on whatever the hour; a passing cloud does not flick them (hysteresis)
	int OnAtDusk = 0;
	for (unsigned Id = 0; Id < 200; ++Id)
	{
		HTS_CHECK(HeadlightsByLight(0.0, 10000.0, Id, false));
		HTS_CHECK(!HeadlightsByLight(1.0, 10000.0, Id, false));
		HTS_CHECK(HeadlightsByLight(0.9, 120.0, Id, false)); // fog
		OnAtDusk += HeadlightsByLight(0.35, 10000.0, Id, false) ? 1 : 0;
	}
	HTS_CHECK_MSG(OnAtDusk > 40 && OnAtDusk < 160, Show(OnAtDusk) + " of 200 drivers with their lights on at a daylight of 0.35");
	for (unsigned Id = 0; Id < 50; ++Id)
	{
		bool On = false;
		int Switches = 0;
		for (int I = 0; I < 1000; ++I) // dusk falling slowly, with a 0.02 flicker of cloud on top
		{
			const double Light = 0.6 - 0.4 * I / 1000.0 + 0.02 * std::sin(I * 0.7);
			const bool Now = HeadlightsByLight(Light, 10000.0, Id, On);
			Switches += Now != On ? 1 : 0;
			On = Now;
		}
		HTS_CHECK_MSG(Switches == 1, "driver " + Show(static_cast<int>(Id)) + " switched " + Show(Switches) + " times at dusk");
	}
	HTS_CHECK(!HeadlightsByLight(NoValue, 10000.0, 1u, false) || HeadlightsByLight(NoValue, 10000.0, 1u, false)); // defined, never a crash
}
