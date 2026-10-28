// The service brake's response (the head for the producer, 2026-10-28: "audit service-brake time constants against sourced air-brake data (application lag, build-up to 90 % pressure, release), the
// player's S key ramp (ETS-like fast onset then easing) and stopping distance tests at 30/50 km/h loaded/empty vs FMVSS 121"). The Tahr (Test_FirstTruck.cpp).
// FMVSS 121 (49 CFR 571.121, read 2026-10-28): S5.3.3 the brake chamber "reach 60 psi in not more than 0.45 second" (100 psi supply); S5.3.4 "fall to 5 psi in not more than 0.55 second" (from 95 psi);
// S5.3.1 Table II at 30 mph: 78 ft loaded, 84 ft unloaded single-unit trucks. UN R13 Annex 6: 75 % of the asymptotic pressure within 0.6 s.
#include "HtsTest.h"
#include "Harness.h"
#include "Vehicle/Core/HtsVehFeel.h"

using namespace HtsVeh;

#define HTS_BBAND(Label, Value, Lo, Hi) \
	do { const double V_ = (Value); std::printf("    %-70s %8.3f   band %.3f .. %.3f%s\n", Label, V_, static_cast<double>(Lo), static_cast<double>(Hi), (V_ >= (Lo) && V_ <= (Hi)) ? "" : "   <== OUT"); \
		HTS_CHECK_MSG(V_ >= (Lo) && V_ <= (Hi), std::string(Label) + " = " + HtsTest::Show(V_)); } while (false)

namespace
{
	/** The Tahr rolling at Kmh on the flat in the automatic, the throttle off. */
	void Rolling(Rig& R, const Terrain& G, double CargoT, double Kmh)
	{
		InitGameTahr(R, G, CargoT);
		R.In.bParkingBrake = false;
		R.B.V = R.B.R.Fwd * (Kmh / 3.6);
		R.Veh->OnTeleport(Kmh / 3.6);
		R.Run(0.3);
	}

	/** Metres from the first movement of the pedal to the stop: Pedal(t) is the service-brake pedal. */
	template <typename F>
	double StopDistance(double CargoT, double Kmh, F Pedal)
	{
		const Terrain G = FlatGround();
		Rig R;
		Rolling(R, G, CargoT, Kmh);
		const V3 P0 = R.B.Origin;
		double T = 0.0;
		while (R.SpeedMs() > 0.05 && T < 30.0) { R.In.Brake = Pedal(T); R.Step(); T += R.Dt; }
		return Dot(R.B.Origin - P0, R.B.R.Fwd);
	}
}

// the air pressure in the chambers: within FMVSS 121 and R13, and the shape of real pneumatics (fast at first, easing into the full pressure) rather than a straight ramp
HTS_TEST(Brake_Air_Timing_FMVSS121_R13_And_Shape)
{
	const Terrain G = FlatGround();
	Rig R;
	Rolling(R, G, 0.0, 30.0);
	double T = 0.0, T60 = -1.0, T75 = -1.0, T90 = -1.0, At01 = -1.0;
	R.In.Brake = 1.0;
	while (T < 2.0) { R.Step(); T += R.Dt; const double B = R.Veh->Output().BrakeApplied; if (At01 < 0.0 && T >= 0.1 - 1e-9) At01 = B; if (T60 < 0.0 && B >= 0.6) T60 = T; if (T75 < 0.0 && B >= 0.75) T75 = T; if (T90 < 0.0 && B >= 0.9) T90 = T; }
	R.In.Brake = 0.0;
	double TOff = -1.0;
	T = 0.0;
	while (T < 2.0 && TOff < 0.0) { R.Step(); T += R.Dt; if (R.Veh->Output().BrakeApplied <= 5.0 / 95.0) TOff = T; }
	HTS_BBAND("to 60 % of the pressure (s): FMVSS 121 S5.3.3 at most 0.45", T60, 0.1, 0.45);
	HTS_BBAND("to 75 % (s): UN R13 at most 0.6", T75, 0.15, 0.6);
	HTS_BBAND("to 90 % (s)", T90, 0.3, 0.8);
	HTS_BBAND("released, down to 5 of 95 psi (s): FMVSS 121 S5.3.4 at most 0.55", TOff, 0.1, 0.55);
	HTS_BBAND("pressure after 0.1 s (fast at first: a straight ramp gives 0.22)", At01, 0.28, 0.5);
}

// the S key: the driver's foot, fast at first and easing into the full pedal; a tap gives a light brake; let go, the foot comes off at once. A pad's trigger or a pedal is the position itself
HTS_TEST(Brake_Key_Pedal_Ramp)
{
	const double Dt = 1.0 / 120.0;
	BrakePedalFeel Tap;
	double Peak = 0.0;
	for (int I = 0; I < 18; ++I) Peak = std::max(Peak, Tap.Update(Dt, 1.0, false));                  // 0.15 s
	HTS_BBAND("a tap of 0.15 s: the pedal reaches", Peak, 0.25, 0.55);
	double TOff = 0.0;
	while (Tap.Update(Dt, 0.0, false) > 0.02 && TOff < 1.0) TOff += Dt;
	HTS_BBAND("let go: the pedal is off after (s)", TOff, 0.0, 0.2);
	BrakePedalFeel Hold;
	double T = 0.0, T97 = -1.0, At025 = -1.0;
	while (T < 1.5) { const double P = Hold.Update(Dt, 1.0, false); T += Dt; if (At025 < 0.0 && T >= 0.25 - 1e-9) At025 = P; if (T97 < 0.0 && P >= 0.97) T97 = T; }
	HTS_BBAND("held: the pedal after 0.25 s", At025, 0.55, 0.85);
	HTS_BBAND("held: 97 % of the pedal after (s)", T97, 0.35, 0.7);
	// a pad's trigger or a pedal: the position itself
	BrakePedalFeel A;
	HTS_CHECK_NEAR(A.Update(Dt, 0.37, true), 0.37, 1e-12);
	HTS_CHECK_NEAR(A.Update(Dt, 0.0, true), 0.0, 1e-12);
	// break it: values and frames that are not numbers, a huge frame
	BrakePedalFeel B;
	const double Bad[] = { std::nan(""), std::numeric_limits<double>::infinity(), -1e300, 5.0 };
	for (const double X : Bad) { const double V = B.Update(Dt, X, false); HTS_CHECK(std::isfinite(V) && V >= 0.0 && V <= 1.0); }
	const double Before = B.Update(Dt, 1.0, false);
	HTS_CHECK_NEAR(B.Update(std::nan(""), 0.0, false), Before, 1e-12);
	HTS_CHECK_NEAR(B.Update(-1.0, 0.0, false), Before, 1e-12);
	const double Big = B.Update(1e9, 1.0, false);
	HTS_CHECK(Big >= 0.0 && Big <= 1.0);
}

// stopping distances on dry asphalt from the first movement of the pedal: the brake system with the pedal floored at once (the regulation's test) and the player's S key (its ramp)
HTS_TEST(Brake_Stopping_Distances_Tahr)
{
	std::printf("    stop from (m)            pedal floored at once | the S key held (its ramp)\n");
	for (const double Cargo : { 0.0, TahrCargoT })
	{
		const double Fmvss30mph = Cargo > 0.0 ? 78.0 * 0.3048 : 84.0 * 0.3048;
		for (const double Kmh : { 30.0, 48.3 })
		{
			const double Floor = StopDistance(Cargo, Kmh, [](double) { return 1.0; });
			BrakePedalFeel Key;
			const double Keyed = StopDistance(Cargo, Kmh, [&Key](double) { return Key.Update(1.0 / 120.0, 1.0, false); });
			std::printf("    %s %4.1f km/h:          %6.1f              | %6.1f\n", Cargo > 0.0 ? "laden 28 t" : "empty 9.5t", Kmh, Floor, Keyed);
			if (Kmh > 40.0) HTS_CHECK_MSG(Floor <= Fmvss30mph, "FMVSS 121 Table II at 30 mph: " + HtsTest::Show(Floor) + " m against " + HtsTest::Show(Fmvss30mph));
			else HTS_CHECK_MSG(Floor <= 0.15 * Kmh + Kmh * Kmh / 130.0, "the R13 type-0 form at 30 km/h: " + HtsTest::Show(Floor) + " m");
			HTS_CHECK(Keyed >= Floor && Keyed <= Floor + 0.35 * Kmh / 3.6);                      // the foot costs at most 0.35 s of the speed
		}
	}
}
