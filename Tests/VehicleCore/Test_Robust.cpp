// Break it (producer rule 2026-10-24: the builder tests their own feature and tries to break it). The vehicle core gets what a real game produces by accident: NaN from a broken physics step, a zero mass,
// a one second frame, a ground query that fails, a truck on its roof, a truck in a ditch, a hit by a car at 60 km/h, five hundred resets. The rules: no crash, nothing non-finite goes in or out,
// forces stay bounded (never more than 40 times the weight), and a truck that is put right afterwards drives like a new one. Plain C++, no Unreal.
#include "HtsTest.h"
#include "Harness.h"
#include "Vehicle/Core/HtsVehFeel.h"

using namespace HtsVeh;

namespace
{
	bool Fin(double X) { return std::isfinite(X); }
	bool Fin(const V3& V) { return Fin(V.X) && Fin(V.Y) && Fin(V.Z); }

	/** The names of the output fields that are not numbers (empty = all finite). */
	std::string NonFinite(const VehicleOut& O)
	{
		std::string S;
		auto Chk = [&S](const char* Name, double X) { if (!std::isfinite(X)) S += std::string(Name) + " "; };
		Chk("SpeedMs", O.SpeedMs); Chk("EngineRpm", O.EngineRpm); Chk("DriveN", O.DriveN); Chk("BrakeN", O.BrakeN); Chk("ResistN", O.ResistN); Chk("BrakeTempMax", O.BrakeTempMax);
		Chk("BrakeEffectiveness", O.BrakeEffectiveness); Chk("AirBar", O.AirBar); Chk("WheelOmegaMax", O.WheelOmegaMax); Chk("GradePct", O.GradePct);
		for (const WheelOut& W : O.Wheels) { Chk("Load", W.Load); Chk("Compression", W.Compression); Chk("SlipAngle", W.SlipAngle); Chk("SteerRad", W.SteerRad); Chk("SpinAngle", W.SpinAngle); }
		return S;
	}

	bool OutputFinite(const VehicleOut& O) { return NonFinite(O).empty(); }

	/** One step of the rig with the checks every break test shares: finite, bounded. */
	bool SafeStep(Rig& R, const char* What)
	{
		R.Step();
		const double Limit = 40.0 * R.MassKg * Gravity;
		bool bOk = true;
		if (!Fin(R.Force) || !Fin(R.Torque)) { HTS_FAIL(std::string(What) + ": the force or torque is not finite at t = " + HtsTest::Show(R.Time)); bOk = false; }
		else if (R.Force.Size() > Limit) { HTS_FAIL(std::string(What) + ": the force " + HtsTest::Show(R.Force.Size()) + " N is more than 40 times the weight at t = " + HtsTest::Show(R.Time)); bOk = false; }
		if (!OutputFinite(R.Veh->Output())) { HTS_FAIL(std::string(What) + ": the output is not finite at t = " + HtsTest::Show(R.Time)); bOk = false; }
		return bOk;
	}

	void NewRig(Rig& R, const Terrain& G, double CargoT = 0.0)
	{
		InitKraz(R, G, 0.0, 0.0, 0.0, CargoT, YakFrontShare, true);
		R.In.bParkingBrake = false;
	}

	/** Speed after a flat drive-away: the measure of "drives like a new one". */
	double DriveAwaySpeed(Rig& R, double Seconds)
	{
		R.In.bParkingBrake = false; R.In.Throttle = 0.6; R.In.Brake = 0.0; R.In.Steer = 0.0;
		for (int I = 0; I < static_cast<int>(Seconds * 120.0); ++I) { R.Step(); if (HtsTest::Setting("trace") == "2" && I % 240 == 0) std::printf("    drive-away t %.0f speed %.1f gear %d rpm %.0f wheels %d roll %.1f yaw %.1f\n", I / 120.0, R.SpeedMs(), R.Veh->Output().Gear, R.Veh->Output().EngineRpm, R.Veh->Output().GroundedWheels, R.RollDeg(), R.YawDeg()); }
		return R.SpeedMs();
	}

	double FreshDriveAway(double Seconds)
	{
		Terrain G = FlatGround();
		Rig F;
		NewRig(F, G);
		return DriveAwaySpeed(F, Seconds);
	}
}

HTS_TEST(Robust_Nan_Driver_Input)
{
	Terrain G = FlatGround();
	Rig R;
	NewRig(R, G);
	const double NaN = std::nan("");
	const double Bad[] = { NaN, std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(), 1e300 };
	for (const double X : Bad)
	{
		R.In.Throttle = X; R.In.Brake = std::isnan(X) ? X : 0.0; R.In.Steer = X; R.In.AltitudeM = X;       // (an infinite brake pedal is a full pedal: not what this test measures)
		for (int I = 0; I < 120; ++I) if (!SafeStep(R, "bad driver input")) return;
	}
	// back to sane input: the truck drives away like a fresh one (the NaN must not have got into the state of the engine, the clutch or the wheels)
	R.In = DriverInput(); R.In.bParkingBrake = false;
	HTS_CHECK_NEAR(DriveAwaySpeed(R, 20.0), FreshDriveAway(20.0), 4.0);
	HTS_CHECK(R.SpeedMs() > 5.0);
}

HTS_TEST(Robust_Nan_Body_State)
{
	Terrain G = FlatGround();
	Rig R;
	NewRig(R, G);
	R.In.Throttle = 0.5;
	R.Run(5.0);
	const BodyState Good = R.B;
	const double NaN = std::nan("");
	// the physics engine hands over a broken body for three steps (a particle that exploded): the core must answer with nothing, not with NaN, and keep its own state clean
	for (int Case = 0; Case < 5; ++Case)
	{
		BodyState Bad = Good;
		if (Case == 0) Bad.V = V3(NaN, 0, 0);
		if (Case == 1) Bad.W = V3(0, NaN, 0);
		if (Case == 2) Bad.Origin = V3(0, 0, NaN);
		if (Case == 3) Bad.R.Up = V3(NaN, NaN, NaN);
		if (Case == 4) Bad.Mass = NaN;
		for (int I = 0; I < 3; ++I)
		{
			const ForceTorque FT = R.Veh->Step(Bad, R.In, R.Ground->AsFn(), R.Dt);
			HTS_CHECK_MSG(Fin(FT.Force) && Fin(FT.Torque), "case " + HtsTest::Show(Case) + ": the answer to a broken body is finite");
			HTS_CHECK_MSG(OutputFinite(R.Veh->Output()), "case " + HtsTest::Show(Case) + ": the output stays finite");
		}
	}
	R.B = Good;
	R.Run(10.0);
	HTS_CHECK(OutputFinite(R.Veh->Output()));
	HTS_CHECK_MSG(R.SpeedMs() > 3.0, "the truck drives on after the broken steps");
}

HTS_TEST(Robust_Mass_Zero_Negative_Huge)
{
	Terrain G = FlatGround();
	for (const double M : { 0.0, -5.0, 1e-9, 1e12 })
	{
		Rig R;
		NewRig(R, G);
		R.In.Throttle = 0.5;
		R.Run(2.0);
		for (int I = 0; I < 120; ++I)
		{
			BodyState B = R.B; B.Mass = M;
			const ForceTorque FT = R.Veh->Step(B, R.In, G.AsFn(), R.Dt);
			HTS_CHECK_MSG(Fin(FT.Force) && Fin(FT.Torque), "body mass " + HtsTest::Show(M) + ": finite force");
			HTS_CHECK_MSG(FT.Force.Size() < 40.0 * R.MassKg * Gravity, "body mass " + HtsTest::Show(M) + ": bounded force");
			HTS_CHECK_MSG(OutputFinite(R.Veh->Output()), "body mass " + HtsTest::Show(M) + ": finite output");
		}
	}
	// and the layout mass: a vehicle told it weighs nothing or less must not divide by it
	Rig R;
	NewRig(R, G);
	for (const double M : { 0.0, -1.0, 1e-9 }) { R.Veh->SetMassLayout(M, V3(0, 0, 1.25)); for (int I = 0; I < 30; ++I) SafeStep(R, "layout mass"); }
}

HTS_TEST(Robust_Huge_And_Odd_Time_Steps)
{
	Terrain G = FlatGround();
	Rig R;
	NewRig(R, G);
	R.In.Throttle = 0.5;
	R.Run(3.0);
	// the core is called with a frame time that is wrong: it must not blow up (a hitch of the physics thread, a paused game that resumes, a zero or negative or NaN time)
	for (const double Dt : { 0.0, -0.01, std::nan(""), 0.05, 0.2, 1.0, 5.0 })
	{
		const BodyState B = R.B;
		const ForceTorque FT = R.Veh->Step(B, R.In, G.AsFn(), Dt);
		HTS_CHECK_MSG(Fin(FT.Force) && Fin(FT.Torque), "frame time " + HtsTest::Show(Dt) + ": finite force");
		HTS_CHECK_MSG(FT.Force.Size() < 40.0 * R.MassKg * Gravity, "frame time " + HtsTest::Show(Dt) + ": force " + HtsTest::Show(FT.Force.Size()) + " N is bounded");
		HTS_CHECK_MSG(OutputFinite(R.Veh->Output()), "frame time " + HtsTest::Show(Dt) + ": finite output");
	}
	// after it the truck is still a truck
	HTS_CHECK(OutputFinite(R.Veh->Output()));
	R.Run(10.0);
	HTS_CHECK_MSG(R.SpeedMs() > 3.0, "the truck drives on after the odd time steps");
}

HTS_TEST(Robust_Ground_Query_Fails_Or_Lies)
{
	Terrain G = FlatGround();
	Rig R;
	NewRig(R, G);
	R.In.Throttle = 0.5;
	R.Run(4.0);
	// the ground is not there (a landscape tile that is not loaded: the query finds nothing), for a third of the rays at random, then for all of them, then it returns garbage (NaN, a zero normal)
	unsigned Seed = 12345;
	auto Rnd = [&Seed]() { Seed = Seed * 1664525u + 1013904223u; return static_cast<double>(Seed >> 8) / static_cast<double>(1u << 24); };
	enum { Holes, Nothing, Garbage } Mode = Holes;
	GroundFn Flaky = [&](const V3& A, const V3& B, GroundHit& H) -> bool
	{
		if (Mode == Nothing) return false;
		if (Mode == Holes && Rnd() < 0.33) return false;
		const bool bHit = G.Ray(A, B, H);
		if (bHit && Mode == Garbage)
		{
			const double X = Rnd();
			if (X < 0.3) H.Normal = V3(0, 0, 0);
			else if (X < 0.5) H.Dist = std::nan("");
			else if (X < 0.6) H.Normal = V3(std::nan(""), 0, 1);
			else if (X < 0.7) H.Mu = std::nan("");
		}
		return bHit;
	};
	for (const int M : { 0, 1, 2 })
	{
		Mode = static_cast<decltype(Mode)>(M);
		for (int I = 0; I < 240; ++I)
		{
			const ForceTorque FT = R.Veh->Step(R.B, R.In, Flaky, R.Dt);
			HTS_CHECK_MSG(Fin(FT.Force) && Fin(FT.Torque) && FT.Force.Size() < 40.0 * R.MassKg * Gravity, "ground mode " + HtsTest::Show(M) + ": finite, bounded");
			HTS_CHECK_MSG(OutputFinite(R.Veh->Output()), "ground mode " + HtsTest::Show(M) + ": finite output, not finite: " + NonFinite(R.Veh->Output()));
			// advance the body by hand with the good ground so the truck does not fall through while the query fails
			R.Step();
		}
	}
	R.Run(8.0);
	HTS_CHECK(OutputFinite(R.Veh->Output()));
	HTS_CHECK_MSG(R.SpeedMs() > 3.0, "the truck drives on when the ground is back");
}

HTS_TEST(Robust_Upside_Down_And_Put_Right)
{
	Terrain G = FlatGround();
	Rig R;
	NewRig(R, G);
	R.In.Throttle = 1.0;
	// on its roof, 3 m up: no wheel can touch anything. Forces: only the drag and the engine; nothing may push the truck about
	R.B.R.Up = V3(0, 0, -1); R.B.R.Right = V3(0, -1, 0);
	R.B.Origin = V3(0, 0, 3.0);
	R.UpdateCom();
	for (int I = 0; I < 120; ++I) if (!SafeStep(R, "upside down")) return;
	HTS_CHECK_EQ(R.Veh->Output().GroundedWheels, 0);
	HTS_CHECK_MSG(R.Force.Size() < 2.0 * R.MassKg * Gravity, "in the air the vehicle adds no big forces");
	// the ResetUpright of the game: set the pose upright on the ground, no speed, tell the vehicle
	R.B.R = Mat3();
	R.B.Origin = V3(0, 0, 0.6);
	R.B.V = V3(); R.B.W = V3();
	R.UpdateCom();
	R.Veh->OnTeleport();
	R.In.Throttle = 0.0;
	R.Run(2.0);
	HTS_CHECK_MSG(R.Veh->Output().GroundedWheels >= 6, "all six wheels on the ground again");
	HTS_CHECK_NEAR(DriveAwaySpeed(R, 12.0), FreshDriveAway(12.0), 3.0);
}

HTS_TEST(Robust_Stuck_In_A_Ditch)
{
	// a drainage ditch beside the road, 0.8 m deep with 45 degree sides, from y = 1.2 to y = 3.2: the truck (track 2.1 m) drifts to the right at 4 m/s until its right wheels are in it, then the driver steers out
	Terrain G;
	G.Height = [](double, double Y) { const double D = std::min(Y - 1.2, 3.2 - Y); return D > 0.0 ? -std::min(0.8, D) : 0.0; };
	Rig R;
	InitKraz(R, G, 0.0, 0.0, 0.0, 0.0, YakFrontShare, true);
	R.In.bParkingBrake = false;
	R.In.bDiffLock = true; R.In.bInterAxleLock = true;
	R.In.Throttle = 0.5;
	double MaxRoll = 0.0, MaxUp = 0.0;
	for (int I = 0; I < 120 * 20; ++I)
	{
		if (!SafeStep(R, "ditch")) return;
		R.In.Throttle = Clamp(0.4 + 0.3 * (4.0 - R.SpeedMs()), 0.0, 0.6);        // a driver who creeps at 4 m/s
		R.In.Steer = I < 120 * 5 ? 0.05 : (I > 120 * 8 ? -0.12 : 0.0);       // drifts to the right into the ditch for 5 s, then after 8 s steers gently out
		MaxRoll = std::max(MaxRoll, std::fabs(R.RollDeg()));
		if (HtsTest::Setting("trace") == "1" && I % 60 == 0) std::printf("    t %5.1f y %6.2f roll %6.1f speed %5.1f yaw %6.1f wheels %d\n", R.Time, R.B.Origin.Y, R.RollDeg(), R.SpeedMs(), R.YawDeg(), R.Veh->Output().GroundedWheels);
		MaxUp = std::max(MaxUp, R.B.V.Z);
	}
	std::printf("    ditch: the right wheels hang over it: peak roll %.1f deg, peak upward speed %.2f m/s, after 20 s at y = %.1f m, speed %.1f m/s\n", MaxRoll, MaxUp, R.B.Origin.Y, R.SpeedMs());
	HTS_CHECK_MSG(MaxRoll < 35.0, "the truck tips into the ditch but does not roll over");
	HTS_CHECK_MSG(MaxUp < 2.0, "no launch out of the ditch");
	HTS_CHECK_MSG(R.SpeedMs() > 1.0, "the truck is not stuck: it drives on (or out)");
}

HTS_TEST(Robust_Hit_By_A_Car_At_60)
{
	// a 1.4 t car at 60 km/h hits the side of the truck at 50 km/h: the velocity change of the truck is m_car v / (m_car + m_truck) x (1 + e) = 2.0 m/s (empty, e = 0.2) with a yaw and roll kick
	// from the impulse arm; a deliberately harsher 3.5 m/s and 0.3 rad/s as the break case
	for (const double CargoT : { 0.0, YakCargoT })
		for (const double Kick : { 2.0, 3.5 })
		{
			Terrain G = FlatGround();
			Rig R;
			NewRig(R, G, CargoT);
			R.B.V = V3(50.0 / 3.6, 0, 0);
			R.Veh->OnTeleport(50.0 / 3.6);
			R.In.Throttle = 0.4;
			R.Run(4.0);
			const double Heading = R.YawDeg();
			R.B.V += V3(0.0, Kick, 0.0);                              // from the left: the truck is pushed to the right (+y)
			R.B.W += V3(0.0, 0.0, 0.08 * Kick) + V3(-0.04 * Kick, 0.0, 0.0);   // yaw and a roll kick away from the hit
			double MaxRoll = 0.0, MaxUp = 0.0;
			int WheelsDown = 6;
			for (int I = 0; I < 120 * 8; ++I)
			{
				if (!SafeStep(R, "car hit")) return;
				MaxRoll = std::max(MaxRoll, std::fabs(R.RollDeg()));
				MaxUp = std::max(MaxUp, R.B.V.Z);
				if (I > 120 * 3) WheelsDown = std::min(WheelsDown, static_cast<int>(R.Veh->Output().GroundedWheels));
			}
			std::printf("    %s, hit with a velocity change of %.1f m/s: peak roll %.1f deg, peak up %.2f m/s, wheels down after 3 s >= %d, heading change %.0f deg, speed after %.1f m/s\n", CargoT > 0 ? "laden" : "empty", Kick, MaxRoll, MaxUp, WheelsDown, R.YawDeg() - Heading, R.SpeedMs());
			HTS_CHECK_MSG(MaxRoll < 25.0, "the truck leans but does not roll over");
			HTS_CHECK_MSG(MaxUp < 1.5, "the truck is not thrown up");
			HTS_CHECK_MSG(WheelsDown >= 5, "the truck is back on its wheels within 3 s");
		}
}

HTS_TEST(Robust_Hundreds_Of_Resets)
{
	// the game resets and teleports the truck often (recovery, route start, spawn): five hundred of them with random poses, speeds, inputs and ground; the truck must come out of the last one like new
	Terrain G;
	G.Height = [](double X, double Y) { return 0.8 * std::sin(0.05 * X) * std::cos(0.04 * Y); };
	Rig R;
	InitKraz(R, G, 0.0, 0.0, 0.0, 0.0, YakFrontShare, true);
	unsigned Seed = 777;
	auto Rnd = [&Seed]() { Seed = Seed * 1664525u + 1013904223u; return static_cast<double>(Seed >> 8) / static_cast<double>(1u << 24); };
	for (int K = 0; K < 500; ++K)
	{
		const double X = (Rnd() - 0.5) * 400.0, Y = (Rnd() - 0.5) * 400.0, Yaw = Rnd() * 6.283, Speed = Rnd() * 25.0;
		const V3 N = G.NormalAt(X, Y);
		Mat3 M; M.Up = N; M.Fwd = ProjectOnPlane(V3(std::cos(Yaw), std::sin(Yaw), 0), N).Normalized(); M.Right = Cross(M.Up, M.Fwd).Normalized();
		R.B.R = M; R.B.Origin = V3(X, Y, G.Height(X, Y)) + N * (0.3 + 0.5 * Rnd());
		R.B.V = M.Fwd * Speed; R.B.W = V3();
		R.UpdateCom();
		R.Veh->OnTeleport(Speed);
		R.In.Throttle = Rnd(); R.In.Brake = Rnd() < 0.3 ? Rnd() : 0.0; R.In.Steer = (Rnd() - 0.5) * 2.0; R.In.bParkingBrake = Rnd() < 0.1; R.In.bAutomatic = Rnd() < 0.8;
		R.In.EngineBrakeLevel = Rnd() < 0.3 ? 2 : 0; R.In.bDiffLock = Rnd() < 0.2;
		for (int I = 0; I < 12; ++I) if (!SafeStep(R, "reset storm")) return;
	}
	// the last reset: onto flat ground, at rest, normal inputs
	Terrain Flat = FlatGround();
	R.Ground = &Flat;
	R.B.R = Mat3(); R.B.Origin = V3(0, 0, 0.12); R.B.V = V3(); R.B.W = V3(); R.UpdateCom();
	R.Veh->OnTeleport();
	R.In = DriverInput(); R.In.bParkingBrake = false; R.In.bAutomatic = true;
	R.Run(2.0);
	// the storm's brake presses (one reset in three with the pedal down, 500 of them) pump the tank empty and the spring brakes come on by themselves (since 2026-10-26, as in a real truck): the air
	// belongs to the truck, not to the place it was put, so the engine idles until the compressor has built the pressure back, as a driver waits for it
	const double AirAfterStorm = R.Veh->Output().AirBar;
	for (int I = 0; I < 120 * 120 && R.Veh->Output().AirBar < 7.0; ++I) R.Step();
	std::printf("    after 500 resets: tank %.1f bar, %.1f bar when the drive away starts\n", AirAfterStorm, R.Veh->Output().AirBar);
	HTS_CHECK(R.Veh->Output().AirBar >= 7.0);
	HTS_CHECK_NEAR(DriveAwaySpeed(R, 12.0), FreshDriveAway(12.0), 3.0);
	HTS_CHECK(OutputFinite(R.Veh->Output()));
}

namespace
{
	struct SlamResult { double MaxRollDeg = 0.0, MaxLatG = 0.0, SlidAt = 0.0; int MinGrounded = 6; bool bFlipped = false; };

	/** The player holds the steering key for HoldSeconds at Kmh, with the pawn's shaping (the lock the speed allows, the key ramp 0.9 per second, the lag of the road wheels) and no brake. */
	SlamResult SlamSteer(double CargoT, double Kmh, double HoldSeconds, double Sign, double Mu = 1.0)
	{
		Terrain G = FlatGround();
		G.Mu = [Mu](double, double) { return Mu; };
		Rig R;
		NewRig(R, G, CargoT);
		R.B.V = V3(Kmh / 3.6, 0, 0);
		R.Veh->OnTeleport(Kmh / 3.6);
		SlamResult Out;
		double Smooth = 0.0, Lagged = 0.0;
		for (int I = 0; I < 120 * 12; ++I)
		{
			const double T = I / 120.0;
			const double Target = (T > 2.0 && T < 2.0 + HoldSeconds) ? Sign * SteerLimitFor(R.SpeedMs(), R.S.SteerWheelbase, Deg2Rad(R.S.Axles[0].MaxSteerDeg)) : 0.0;
			const double Rate = std::fabs(Target) > 0.01 ? 0.9 : 1.45;
			Smooth += Clamp(Target - Smooth, -Rate * R.Dt, Rate * R.Dt);
			Lagged += (Smooth - Lagged) * Clamp(5.0 * R.Dt, 0.0, 1.0);
			R.In.Steer = Lagged;
			R.In.Throttle = Clamp(0.3 + 0.5 * (Kmh / 3.6 - R.SpeedMs()), 0.0, 1.0);
			R.In.ForceGear = INT32_MIN;
			if (!SafeStep(R, "slam steer")) break;
			Out.MaxRollDeg = std::max(Out.MaxRollDeg, std::fabs(R.RollDeg()));
			Out.MaxLatG = std::max(Out.MaxLatG, R.SpeedMs() * std::fabs(R.B.W.Z) / Gravity);
			if (T > 2.0) Out.MinGrounded = std::min(Out.MinGrounded, static_cast<int>(R.Veh->Output().GroundedWheels));
			if (std::fabs(R.RollDeg()) > 45.0) { Out.bFlipped = true; break; }
		}
		return Out;
	}
}

HTS_TEST(Robust_Player_Slams_The_Steering_At_Speed)
{
	// the player at 80 km/h presses and holds A (or D) for 3 s with the pawn's steering shaping: the truck may slide wide or lean, it must not tip over. (A real driver does not do this; the keyboard player does.)
	for (const double CargoT : { 0.0, YakCargoT })
		for (const double Kmh : { 40.0, 60.0, 80.0 })
			for (const double Sign : { 1.0, -1.0 })
			{
				const SlamResult S = SlamSteer(CargoT, Kmh, 3.0, Sign);
				std::printf("    %s at %.0f km/h, key %s held 3 s: peak roll %.1f deg, peak lateral %.2f g, fewest wheels down %d%s\n", CargoT > 0 ? "laden" : "empty", Kmh, Sign > 0 ? "D" : "A", S.MaxRollDeg, S.MaxLatG, S.MinGrounded, S.bFlipped ? "  FLIPPED" : "");
				HTS_CHECK_MSG(!S.bFlipped, std::string(CargoT > 0 ? "laden" : "empty") + " at " + HtsTest::Show(Kmh) + " km/h: the truck tips over from a held steering key");
				HTS_CHECK_MSG(S.MaxRollDeg < 20.0, std::string(CargoT > 0 ? "laden" : "empty") + " at " + HtsTest::Show(Kmh) + " km/h: roll " + HtsTest::Show(S.MaxRollDeg) + " deg is too much for a steering key");
				HTS_CHECK_MSG(S.MinGrounded >= 4, std::string(CargoT > 0 ? "laden" : "empty") + " at " + HtsTest::Show(Kmh) + " km/h: wheels leave the ground");
			}
}

HTS_TEST(Robust_Player_Abuses_The_Gearbox_And_The_Parking_Brake)
{
	// the keyboard player downshifts with the mouse wheel to first gear at 80 km/h, one click per half second; and pulls the parking brake at 80 km/h. A real box refuses the downshift that would over-rev the engine
	// (a synchroniser or an automated box does); a real truck with spring brakes does lock the rear axles but the driver does not do it. Nothing may spin the truck round, roll it or stop it harder than the tyres allow.
	for (const double CargoT : { 0.0, YakCargoT })
	{
		Terrain G = FlatGround();
		Rig R;
		NewRig(R, G, CargoT);
		R.B.V = V3(80.0 / 3.6, 0, 0);
		R.Veh->OnTeleport(80.0 / 3.6);
		R.In.bAutomatic = false;
		R.In.Throttle = 0.5;
		R.Run(3.0);
		double MaxDecelG = 0.0, MaxRpm = 0.0, MaxYawDeg = 0.0, MaxRoll = 0.0;
		double PrevV = R.SpeedMs();
		for (int I = 0; I < 120 * 14; ++I)
		{
			R.In.ShiftRequest = (I % 60 == 0 && I < 120 * 8) ? -1 : 0;
			R.In.Throttle = 0.0;
			if (!SafeStep(R, "gearbox abuse")) return;
			MaxDecelG = std::max(MaxDecelG, (PrevV - R.SpeedMs()) / R.Dt / Gravity);
			PrevV = R.SpeedMs();
			MaxRpm = std::max(MaxRpm, R.Veh->Output().EngineRpm);
			MaxYawDeg = std::max(MaxYawDeg, std::fabs(R.YawDeg()));
			MaxRoll = std::max(MaxRoll, std::fabs(R.RollDeg()));
		}
		std::printf("    %s, wheel-clicks down to first gear from 80 km/h: peak deceleration %.2f g, peak engine speed %.0f rpm, heading change up to %.1f deg, roll %.1f deg, speed after %.1f m/s, gear %d\n", CargoT > 0 ? "laden" : "empty", MaxDecelG, MaxRpm, MaxYawDeg, MaxRoll, R.SpeedMs(), R.Veh->Output().Gear);
		HTS_CHECK_MSG(MaxRpm < 1.15 * R.S.RedlineRpm, "the engine is not driven past 1.15 x the redline by a downshift");
		HTS_CHECK_MSG(MaxDecelG < 0.9, "no downshift stops the truck harder than the tyres can: " + HtsTest::Show(MaxDecelG) + " g");
		HTS_CHECK_MSG(MaxYawDeg < 15.0 && MaxRoll < 10.0, "the truck stays straight and upright");
	}
	for (const double CargoT : { 0.0, YakCargoT })
	{
		Terrain G = FlatGround();
		Rig R;
		NewRig(R, G, CargoT);
		R.B.V = V3(80.0 / 3.6, 0, 0);
		R.Veh->OnTeleport(80.0 / 3.6);
		R.In.Throttle = 0.5;
		R.Run(3.0);
		R.In.Throttle = 0.0; R.In.bParkingBrake = true;
		double MaxYawDeg = 0.0, MaxRoll = 0.0;
		for (int I = 0; I < 120 * 14; ++I)
		{
			if (!SafeStep(R, "parking brake at speed")) return;
			MaxYawDeg = std::max(MaxYawDeg, std::fabs(R.YawDeg()));
			MaxRoll = std::max(MaxRoll, std::fabs(R.RollDeg()));
		}
		std::printf("    %s, parking brake pulled at 80 km/h: heading change up to %.1f deg, roll %.1f deg, speed after 14 s %.1f m/s\n", CargoT > 0 ? "laden" : "empty", MaxYawDeg, MaxRoll, R.SpeedMs());
		HTS_CHECK_MSG(MaxYawDeg < 25.0 && MaxRoll < 10.0, "the truck does not spin or tip when the parking brake is pulled at speed");
		HTS_CHECK_MSG(R.SpeedMs() < 1.0, "it stops");
	}
}
