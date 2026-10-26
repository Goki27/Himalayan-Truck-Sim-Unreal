// Wheel hop (Spec::UnsprungMassKg > 0): every wheel is a small mass on the suspension spring standing on a tyre spring. Here the ways to break it: ISO class E and F roads and cobbles at 5-100 km/h, a drop, a curb,
// a hard landing. The frequency, the rough-road numbers and the rest state are in Test_Ride.cpp. Plain C++, no Unreal.
#include "HtsTest.h"
#include "RoughRoad.h"
#include "Vehicle/Core/HtsVehFeel.h"

using namespace HtsVeh;

#define HTS_BAND(Label, Value, Lo, Hi) \
	do { const double V_ = (Value); std::printf("    %-84s %9.3f   band %.3f .. %.3f%s\n", Label, V_, static_cast<double>(Lo), static_cast<double>(Hi), (V_ >= (Lo) && V_ <= (Hi)) ? "" : "   <== OUT"); \
		HTS_CHECK_MSG(V_ >= (Lo) && V_ <= (Hi), std::string(Label) + " = " + HtsTest::Show(V_) + ", band " + HtsTest::Show(static_cast<double>(Lo)) + " .. " + HtsTest::Show(static_cast<double>(Hi))); } while (false)

namespace
{
	struct Run
	{
		bool bFinite = true;
		double MaxHubSpeed = 0.0, MaxLoadOverStatic = 0.0, MaxOverCap = 0.0, MaxRollDeg = 0.0, EndSpeed = 0.0;       // MaxOverCap: the tyre load / (the impact guard's cap x the weight the tyre carries at rest)
		long long Steps = 0, HubSpeedHigh = 0;
	};

	/** The Yak (empty or laden) with the unsprung mass on, set up on a terrain at a speed. */
	void SetUp(Rig& R, const Terrain& G, double Kmh, bool bLaden, double DropHeight = 0.12, double UnsprungKg = 320.0)
	{
		Spec S = MakeKrazSpec(true);
		ApplyFeel(S, FeelProfile());
		S.UnsprungMassKg = UnsprungKg;
		V3 Cog = YakCog(S);
		double Mass = YakMassKg();
		if (bLaden) { Cog = (Cog * YakKerbT + YakCargoAt() * YakCargoT) / (YakKerbT + YakCargoT); Mass = YakMassKg(YakCargoT); }
		R.Init(S, Mass, Cog, G, 0.0, 0.0, 0.0, DropHeight);
		const double V0 = Kmh / 3.6;
		R.B.V = V3(V0, 0.0, 0.0); R.Veh->OnTeleport(V0);
		R.In.bAutomatic = false; R.In.ForceGear = Kmh > 50.0 ? 8 : (Kmh > 30.0 ? 6 : (Kmh > 12.0 ? 4 : 2));
	}

	/** The load of a tyre at rest: what its spring carries plus its own wheel (valid after the first step). */
	double TyreStatic(const Rig& R, int32_t Wheel) { return R.Veh->StaticLoadOfWheel(Wheel) + WheelUnsprungKg(R.S, R.S.Axles[Wheel / 2]) * Gravity; }

	/** Drives at Kmh for Seconds and watches the hubs: finite, the speed of a hub, the tyre load against the static load, the roll of the body. */
	Run Watch(const Terrain& G, double Kmh, bool bLaden, double Seconds)
	{
		Rig R;
		SetUp(R, G, Kmh, bLaden);
		const double V0 = Kmh / 3.6;
		R.Step();                                              // the static loads are worked out in the first step
		std::vector<double> Static, Prev;
		for (int32_t Wi = 0; Wi < R.Veh->NumWheels(); ++Wi) { Static.push_back(TyreStatic(R, Wi)); Prev.push_back(R.Veh->Output().Wheels[Wi].Compression); }
		Run Out;
		while (R.Time < Seconds)
		{
			R.In.Throttle = Clamp(0.3 + 0.6 * (V0 - R.SpeedMs()), 0.0, 1.0);
			R.Step();
			++Out.Steps;
			const auto& W = R.Veh->Output().Wheels;
			for (size_t Wi = 0; Wi < W.size(); ++Wi)
			{
				if (!std::isfinite(W[Wi].Load) || !std::isfinite(W[Wi].Compression)) Out.bFinite = false;
				const double Hub = std::fabs(W[Wi].Compression - Prev[Wi]) / R.Dt;
				Prev[Wi] = W[Wi].Compression;
				Out.MaxHubSpeed = std::max(Out.MaxHubSpeed, Hub);
				if (Hub > 5.0) ++Out.HubSpeedHigh;
				Out.MaxLoadOverStatic = std::max(Out.MaxLoadOverStatic, W[Wi].Load / std::max(1.0, Static[Wi]));
				Out.MaxOverCap = std::max(Out.MaxOverCap, W[Wi].Load / (R.S.SpringForceCap * Static[Wi]));
			}
			if (!std::isfinite(R.B.Origin.X + R.B.Origin.Y + R.B.Origin.Z + R.B.V.X + R.B.V.Y + R.B.V.Z + R.B.W.X + R.B.W.Y + R.B.W.Z)) { Out.bFinite = false; break; }
			Out.MaxRollDeg = std::max(Out.MaxRollDeg, std::fabs(R.RollDeg()));
		}
		Out.EndSpeed = R.SpeedMs() * 3.6;
		return Out;
	}

	double Rms(const std::vector<double>& V)
	{
		double M = 0.0, Q = 0.0;
		for (const double X : V) M += X;
		M /= std::max<size_t>(1, V.size());
		for (const double X : V) Q += (X - M) * (X - M);
		return std::sqrt(Q / std::max<size_t>(1, V.size()));
	}
}

HTS_TEST(Hop_Is_Stable_At_Any_Speed_On_The_Worst_Roads)
{
	// a stiff small mass on a strong damper stepped at 120 Hz is where an explicit integrator blows up: ISO class E and F roads and the cobbles, 5 to 100 km/h, empty and laden, 12 s each (the load of a tyre may
	// be more than the cap of the impact guard, 5 x the weight it carries at rest; a hub that moves at more than 5 m/s for more than 1 % of the steps is the sign of a wheel that rattles on its stops)
	const RoughProfile PE(Iso8608Gd('E')), PF(Iso8608Gd('F'));
	const Terrain GE = MakeRoughTerrain(PE), GF = MakeRoughTerrain(PF), GCobble = MakeCobbleTerrain();
	const Terrain* Roads[] = { &GE, &GF, &GCobble };
	const char* Names[] = { "class E", "class F", "cobbles" };
	double WorstHub = 0.0, WorstLoad = 0.0, WorstRoll = 0.0, WorstHigh = 0.0;
	int Bad = 0, Runs = 0;
	for (int Ri = 0; Ri < 3; ++Ri)
		for (const double Kmh : { 5.0, 10.0, 20.0, 40.0, 60.0, 80.0, 100.0 })
			for (const bool bLaden : { false, true })
			{
				const Run X = Watch(*Roads[Ri], Kmh, bLaden, 12.0);
				++Runs;
				WorstHub = std::max(WorstHub, X.MaxHubSpeed); WorstLoad = std::max(WorstLoad, X.MaxLoadOverStatic); WorstRoll = std::max(WorstRoll, X.MaxRollDeg);
				const double High = 100.0 * X.HubSpeedHigh / std::max<long long>(1, X.Steps);
				WorstHigh = std::max(WorstHigh, High);
				if (!X.bFinite || X.MaxOverCap > 1.001 || X.MaxRollDeg > 30.0 || High > 1.0 || X.EndSpeed < 0.5 * Kmh - 3.0)
				{
					++Bad;
					std::printf("    UNSTABLE: %s %.0f km/h %s: finite %d, hub %.1f m/s, load %.1f x static (%.2f of the cap), roll %.1f deg, %.2f %% of steps over 5 m/s, end speed %.0f km/h\n", Names[Ri], Kmh, bLaden ? "laden" : "empty", X.bFinite, X.MaxHubSpeed, X.MaxLoadOverStatic, X.MaxOverCap, X.MaxRollDeg, High, X.EndSpeed);
				}
			}
	std::printf("    %d runs of 12 s: the fastest hub %.1f m/s, the highest tyre load %.1f x its static load, the most roll %.1f deg, the most steps with a hub over 5 m/s %.2f %%\n", Runs, WorstHub, WorstLoad, WorstRoll, WorstHigh);
	HTS_CHECK_MSG(Bad == 0, "no run is unstable (finite, load under the cap, roll under 30 deg, hubs not rattling, the truck keeps going)");
}

HTS_TEST(Hop_Drop_Curb_And_Hard_Landing_Settle)
{
	// 1. a 0.08 m drop at 40 km/h: the front tyre load dips (the wheel runs ahead of the body), comes back without a ring and is quiet after 2 s (the axle is damped at about 0.45 of critical: a measured step
	// response shows one dip and no oscillation at the axle frequency, so this test does not ask for one); 2. a 0.10 m curb hit at 30 km/h: no launch, the load stays under the cap; 3. the truck set down from
	// 0.35 m: it settles at the rest ride height (+-8 mm) within 4 s and the tyres carry its weight again
	{
		Terrain Drop;
		Drop.Height = [](double X, double) { return X > 60.0 ? -0.08 : 0.0; };
		Rig R;
		SetUp(R, Drop, 40.0, false);
		const double V0 = 40.0 / 3.6;
		std::vector<double> Early, Late;
		double T0 = -1.0, MinLoad = 1e9, MaxLoad = 0.0, Static = 0.0;
		while (R.Time < 12.0)
		{
			R.In.Throttle = Clamp(0.3 + 0.6 * (V0 - R.SpeedMs()), 0.0, 1.0);
			R.Step();
			if (Static == 0.0) Static = TyreStatic(R, 0);
			if (T0 < 0.0 && R.B.Origin.X + 2.7 > 60.0) T0 = R.Time;          // the front axle is 2.7 m ahead of the origin
			const double Fl = R.Veh->Output().Wheels[0].Load;
			if (T0 >= 0.0 && R.Time > T0 && R.Time < T0 + 0.6) { MinLoad = std::min(MinLoad, Fl); MaxLoad = std::max(MaxLoad, Fl); }
			if (T0 >= 0.0 && R.Time > T0 && R.Time < T0 + 0.4) Early.push_back(Fl);
			if (T0 >= 0.0 && R.Time > T0 + 2.0 && R.Time < T0 + 2.4) Late.push_back(Fl);
		}
		std::printf("    drop of 8 cm at 40 km/h: the front tyre load goes down to %.0f %% of its static load and up to %.0f %% in the first 0.6 s, %.0f N rms in the first 0.4 s, %.0f N at 2.0-2.4 s\n", 100.0 * MinLoad / Static, 100.0 * MaxLoad / Static, Rms(Early), Rms(Late));
		HTS_BAND("the dip of the front tyre load after the drop / its static load", MinLoad / Static, 0.3, 0.95);
		HTS_BAND("the highest front tyre load after the drop / its static load", MaxLoad / Static, 1.0, 1.6);
		HTS_BAND("quiet after 2 s: rms of the load at 2.0-2.4 s / first 0.4 s", Rms(Late) / std::max(1.0, Rms(Early)), 0.0, 0.25);
	}
	{
		Terrain Curb;
		Curb.Height = [](double X, double) { return (X > 60.0 && X < 62.0) ? 0.10 : 0.0; };
		const Run X = Watch(Curb, 30.0, false, 8.0);
		std::printf("    curb of 10 cm at 30 km/h: tyre load up to %.1f x static, hub up to %.1f m/s, roll up to %.1f deg\n", X.MaxLoadOverStatic, X.MaxHubSpeed, X.MaxRollDeg);
		HTS_CHECK_MSG(X.bFinite && X.MaxOverCap <= 1.001 && X.MaxRollDeg < 20.0, "the curb hit stays inside the caps");
		// one side only (the left wheels climb a 15 cm kerb at 40 km/h): the truck rolls, but within what a truck does, and does not blow up
		Terrain Kerb;
		Kerb.Height = [](double X, double Y) { return (X > 60.0 && X < 63.0 && Y < 0.0) ? 0.15 : 0.0; };
		const Run K = Watch(Kerb, 40.0, true, 8.0);
		std::printf("    kerb of 15 cm under the left wheels at 40 km/h, laden: tyre load up to %.2f of the cap, hub up to %.1f m/s, roll up to %.1f deg\n", K.MaxOverCap, K.MaxHubSpeed, K.MaxRollDeg);
		HTS_CHECK_MSG(K.bFinite && K.MaxOverCap <= 1.001 && K.MaxRollDeg < 30.0, "a one-sided kerb stays inside the caps and does not roll the truck over");
	}
	{
		const Terrain Flat = FlatGround();
		Rig R, Ref;
		SetUp(R, Flat, 0.0, false, 0.35);
		SetUp(Ref, Flat, 0.0, false);
		R.In.bParkingBrake = true; Ref.In.bParkingBrake = true;
		double MaxWheelT = 0.0;
		while (R.Time < 4.0) { R.Step(); for (const WheelOut& W : R.Veh->Output().Wheels) MaxWheelT = std::max(MaxWheelT, W.Load / Gravity / 1000.0); }
		while (Ref.Time < 4.0) Ref.Step();
		double Sum = 0.0;
		for (const WheelOut& W : R.Veh->Output().Wheels) Sum += W.Load / Gravity;
		std::printf("    set down from 0.35 m: after 4 s the ride height is %.3f m (at rest %.3f m), the tyres carry %.0f kg of %.0f kg, the highest wheel load in the landing %.1f t\n", R.B.Origin.Z, Ref.B.Origin.Z, Sum, YakMassKg(), MaxWheelT);
		HTS_BAND("ride height after the landing minus the rest ride height (m)", std::fabs(R.B.Origin.Z - Ref.B.Origin.Z), 0.0, 0.008);
		HTS_BAND("tyre loads / weight after 4 s", Sum / YakMassKg(), 0.97, 1.03);
		HTS_BAND("the highest single wheel load in the landing (t)", MaxWheelT, 1.0, 12.0);
	}
}
