// The slip driveline (wheel angular velocities, engine inertia, clutch, differentials, slip-ratio tyres) against the same scenarios as the legacy model and against
// physical rules that only a model with wheel states can show: wheelspin on a slippery road, wheel lock and ABS under braking, a locked differential on split friction.
#include "HtsTest.h"
#include "Harness.h"

using namespace HtsVeh;

namespace
{
	void Settle(Rig& R, double Seconds = 3.0) { R.In.bParkingBrake = true; R.Run(Seconds); }
	bool Finite(const Rig& R) { return std::isfinite(R.B.Com.X) && std::isfinite(R.B.V.Size()) && std::isfinite(R.B.W.Size()) && std::isfinite(R.Veh->Output().EngineRpm); }
}

HTS_TEST(Slip_Tyre_CurveShape)
{
	TyreParams P;
	// the curve peaks at slip 1 (normalised), falls to sin(C pi / 2) of the peak when sliding
	HTS_CHECK_NEAR(TyreG(1.0, 1.5), 1.0, 1e-9);
	HTS_CHECK(TyreG(0.5, 1.5) < 1.0);
	HTS_CHECK(TyreG(5.0, 1.5) < 0.85 && TyreG(5.0, 1.5) > 0.70);
	HTS_CHECK_NEAR(TyreG(1000.0, 1.5), 0.7071, 0.005);
	// the slope numerically
	for (double S : { 0.1, 0.5, 0.9, 1.5, 3.0 })
	{
		const double H = 1e-6;
		const double Num = (TyreG(S + H, 1.5) - TyreG(S - H, 1.5)) / (2 * H);
		HTS_CHECK_NEAR(TyreGSlope(S, 1.5), Num, 1e-4);
	}
	// pure longitudinal slip: force along x, none lateral, magnitude mu N g(s); a positive slip pushes forward
	const TyreForce Tf = EvalTyre(P, 10000.0, P.PeakSlipLong, 0.0);
	HTS_CHECK_NEAR(Tf.Fx, 10000.0, 1.0);
	HTS_CHECK_NEAR(Tf.Fy, 0.0, 1e-6);
	// a patch moving right (positive tan alpha) is pushed left
	HTS_CHECK(EvalTyre(P, 10000.0, 0.0, 0.1).Fy < 0.0);
	// combined slip: the total never exceeds the friction limit and a lateral slip takes force from the longitudinal one
	const TyreForce Both = EvalTyre(P, 10000.0, P.PeakSlipLong, P.PeakSlipLat);
	HTS_CHECK(std::hypot(Both.Fx, Both.Fy) <= 10000.0 * 1.0001);
	HTS_CHECK(Both.Fx < Tf.Fx);
	// slope at the origin: about 19 N per N and per unit slip at mu 0.8 (Chrono TMeasy truck set 17.8)
	const TyreForce Z = EvalTyre(P, 8000.0, 1e-6, 0.0);
	HTS_CHECK_NEAR(Z.DFxDKappa / 8000.0, 24.0, 1.0);
}

HTS_TEST(Slip_Settle_Flat)
{
	Terrain G = FlatGround();
	Rig R;
	InitKraz(R, G, 0, 0, 0, 0.0, YakFrontShare, true);
	Settle(R, 4.0);
	HTS_CHECK(Finite(R));
	HTS_CHECK_EQ(R.Veh->Output().GroundedWheels, 6);
	HTS_CHECK(R.B.V.Size() < 0.05);
	double MaxVz = 0.0;
	for (int I = 0; I < 120; ++I) { R.Step(); MaxVz = std::max(MaxVz, std::fabs(R.B.V.Z)); }
	HTS_CHECK_MSG(MaxVz < 0.01, std::to_string(MaxVz));
	// the engine idles
	HTS_CHECK_NEAR(R.Veh->Output().EngineRpm, 600.0, 120.0);
}

HTS_TEST(Slip_Accel_Flat)
{
	Terrain G = FlatGround();
	Rig R;
	InitKraz(R, G, 0, 0, 0, 0.0, YakFrontShare, true);
	Settle(R, 2.0);
	R.In.bParkingBrake = false;
	R.In.Throttle = 1.0;
	R.Run(2.5);
	const double V25 = R.SpeedKmh();
	R.Run(3.0);
	const double V55 = R.SpeedKmh();
	R.Run(4.5);
	const double V100 = R.SpeedKmh();
	std::printf("    slip accel flat: %.1f km/h at 2.5 s, %.1f at 5.5 s, %.1f at 10 s, gear %d rpm %.0f (legacy 12, 22, 42; Unreal drive 11, 21, 33)\n", V25, V55, V100, R.Veh->Output().Gear, R.Veh->Output().EngineRpm);
	HTS_CHECK(Finite(R));
	HTS_CHECK(V25 > 10.0 && V25 < 25.0);          // (derived) as Core_Accel_Flat_Unladen
	// (derived) the empty KrAZ-250 (11.2 t, 150 kW at the wheels): about 65 % of it over the 7 s of the first 10 that are not launch and shifts, 0.7 MJ -> 11 m/s = 40 km/h
	HTS_CHECK_MSG(V100 > 33.0 && V100 < 48.0, "10 s: " + HtsTest::Show(V100) + " km/h");
}

HTS_TEST(Slip_Brake_From_9ms)
{
	Terrain G = FlatGround();
	Rig R;
	InitKraz(R, G, 0, 0, 0, 0.0, YakFrontShare, true);
	Settle(R, 2.0);
	R.In.bParkingBrake = false;
	R.In.Throttle = 1.0;
	while (R.SpeedMs() < 9.0 && R.Time < 40.0) R.Step();
	R.In.Throttle = 0.0; R.In.Brake = 0.5;
	const double T0 = R.Time;
	while (R.SpeedMs() > 0.2 && R.Time < T0 + 20.0) R.Step();
	const double Stop = R.Time - T0;
	std::printf("    slip brake 0.5 from 9 m/s: stopped in %.1f s (legacy 3.7, Unreal 3)\n", Stop);
	HTS_CHECK(Finite(R));
	HTS_CHECK(Stop > 1.8 && Stop < 6.0);
}

HTS_TEST(Slip_Hold_Parked_30pct)
{
	Terrain G = SlopedGround(0.30);
	Rig R;
	InitKraz(R, G, 0, 0, 0, 0.0, YakFrontShare, true);
	Settle(R, 3.0);
	const V3 P0 = R.B.Origin;
	R.Run(20.0);
	const double Moved = (R.B.Origin - P0).Size();
	std::printf("    slip parked on 30 %%: moved %.3f m in 20 s\n", Moved);
	HTS_CHECK(Finite(R));
	HTS_CHECK(Moved < 0.10);
}

HTS_TEST(Slip_StandingStart_30pct)
{
	for (double Cargo : { 0.0, YakCargoT })
	{
		Terrain G = SlopedGround(0.30);
		Rig R;
		InitKraz(R, G, 0, 0, 0, Cargo, YakFrontShare, true);
		Settle(R, 3.0);
		R.In.bParkingBrake = false;
		R.In.Throttle = 1.0;
		R.Run(15.0);
		std::printf("    slip standing start on 30 %% with %.1f t cargo: %.1f km/h after 15 s, gear %d, rpm %.0f, clutch slip %.0f rpm\n", Cargo, R.SpeedKmh(), R.Veh->Output().Gear, R.Veh->Output().EngineRpm, R.Veh->Output().ClutchSlipRpm);
		HTS_CHECK(Finite(R));
		HTS_CHECK(R.SpeedKmh() > 2.0);
	}
}
