#include "HtsTest.h"

#include "HtsSignals.h"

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
