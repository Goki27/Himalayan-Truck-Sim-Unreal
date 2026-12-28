// The feel of a real truck (producer 2026-10-24: "the truck does not feel like a truck"): the body rolls with the lateral acceleration, dives under the brake, settles after a bump in one bounce
// (damping ratio about 0.55 of the Unity truck), changes gear slowly. The numbers are those of the FeelProfile (Vehicle/Core/HtsVehTypes.h) over the per-axle numbers of the proof sprint.
#include "HtsTest.h"
#include "Harness.h"

using namespace HtsVeh;

namespace
{
	Spec MakeSpec(bool bFeel, bool bSlip = false)
	{
		Spec S = MakeYakSpec(bSlip);
		if (bFeel) ApplyFeel(S, FeelProfile());
		return S;
	}

	struct Turn { double ALat = 0.0, RollDeg = 0.0; };

	/** Steady circle at 10 m/s with the given steering input; the roll angle and the lateral acceleration after 8 s. */
	Turn SteadyTurn(const Spec& S, double Steer, double CargoT = 0.0)
	{
		Terrain G = FlatGround();
		Rig R;
		const double Mass = YakMassKg(CargoT);
		V3 Cog = YakCog(S);
		if (CargoT > 0.0) Cog = (Cog * YakKerbT + YakCargoAt() * CargoT) / (YakKerbT + CargoT);
		R.Init(S, Mass, Cog, G, 0, 0, 0);
		R.B.V = V3(10.0, 0.0, 0.0);
		R.In.bParkingBrake = false;
		double RollSum = 0.0, ASum = 0.0;
		int N = 0;
		for (int I = 0; I < 120 * 10; ++I)
		{
			R.In.Throttle = Clamp(0.3 + 0.35 * (10.0 - R.SpeedMs()), 0.0, 1.0);
			R.In.Steer = I > 120 ? Steer : 0.0;
			R.Step();
			if (I > 120 * 7) { RollSum += R.RollDeg(); ASum += std::fabs(R.B.V.Size() * R.B.W.Z); ++N; }
		}
		return { ASum / N, RollSum / N };
	}

	/** The steering input that gives the lateral acceleration A (m/s2). */
	double SteerFor(const Spec& S, double A, double CargoT = 0.0)
	{
		double Lo = 0.0, Hi = 1.0;
		for (int K = 0; K < 9; ++K)
		{
			const double M = 0.5 * (Lo + Hi);
			if (SteadyTurn(S, M, CargoT).ALat < A) Lo = M; else Hi = M;
		}
		return 0.5 * (Lo + Hi);
	}

	/** Peak pitch (degrees, nose down positive) of a full brake application from 15 m/s on flat ground. */
	double BrakePitch(const Spec& S, double* DecelG = nullptr)
	{
		Terrain G = FlatGround();
		Rig R;
		R.Init(S, YakMassKg(), YakCog(S), G, 0, 0, 0);
		R.B.V = V3(15.0, 0.0, 0.0);
		R.In.bParkingBrake = false;
		R.Run(0.5);
		R.In.Brake = 1.0;
		double Peak = 0.0;
		for (int I = 0; I < 120 * 4; ++I) { R.Step(); Peak = std::max(Peak, std::fabs(R.PitchDeg())); if (R.SpeedMs() < 0.5) break; }
		if (DecelG) *DecelG = (15.0 - R.SpeedMs()) / R.Time / Gravity;
		return Peak;
	}

	/** Drop from 0.12 m: the number of times the body height crosses its final rest in 3 s, and the largest overshoot over it (m). */
	void DropSettle(const Spec& S, int& Crossings, double& Overshoot, double& SettleS)
	{
		Terrain G = FlatGround();
		Rig R;
		R.Init(S, YakMassKg(), YakCog(S), G, 0, 0, 0, 0.12);
		R.In.bParkingBrake = true;
		R.Run(6.0);
		const double Rest = R.B.Origin.Z;
		// a second, harder drop: lift by 0.15 m
		R.B.Origin.Z += 0.15; R.B.Com.Z += 0.15;
		Crossings = 0; Overshoot = 0.0; SettleS = 0.0;
		double Prev = R.B.Origin.Z - Rest;
		for (int I = 0; I < 120 * 4; ++I)
		{
			R.Step();
			const double Dz = R.B.Origin.Z - Rest;
			if (Dz * Prev < 0.0) ++Crossings;
			Overshoot = std::min(Overshoot, Dz);
			if (std::fabs(Dz) > 0.01) SettleS = R.Time;
			Prev = Dz;
		}
		SettleS -= 6.0;
	}
}

HTS_TEST(Feel_Roll_And_Dive_Of_A_Real_Truck)
{
	for (const bool bFeel : { false, true })
	{
		const Spec S = MakeSpec(bFeel);
		const double Steer = SteerFor(S, 0.3 * Gravity);
		const Turn T = SteadyTurn(S, Steer);
		double Decel = 0.0;
		const double Pitch = BrakePitch(S, &Decel);
		std::printf("    %-22s roll %.1f deg at %.2f g (steer %.2f), brake dive %.1f deg at %.2f g\n", bFeel ? "feel profile" : "proof-sprint numbers", T.RollDeg, T.ALat / Gravity, Steer, Pitch, Decel);
		if (bFeel)
		{
			HTS_CHECK(std::fabs(T.RollDeg) > 1.5 && std::fabs(T.RollDeg) < 7.0);        // GDD: roll up to 6 degrees loaded at 0.3 g (the body mesh and the cab eye add a visual sway on top, see the pawn)
			HTS_CHECK(Pitch > 0.5 && Pitch < 6.0);
		}
	}
}

HTS_TEST(Feel_Body_Settles_In_One_Bounce)
{
	for (const bool bFeel : { false, true })
	{
		int Cross; double Over, Settle;
		DropSettle(MakeSpec(bFeel), Cross, Over, Settle);
		std::printf("    %-22s %d crossings of the rest height, undershoot %.3f m, settled (1 cm) after %.1f s\n", bFeel ? "feel profile" : "proof-sprint numbers", Cross, Over, Settle);
		if (bFeel)
		{
			HTS_CHECK(Over > -0.05);
			HTS_CHECK(Settle < 1.5);
		}
	}
}

HTS_TEST(Feel_Profile_Is_Applied_Over_The_Axles)
{
	Spec S = MakeYakSpec(true);
	ApplyFeel(S, FeelProfile());
	for (const AxleSpec& A : S.Axles) { HTS_CHECK_NEAR(A.Travel, 0.28, 1e-9); HTS_CHECK_NEAR(A.DampingBump, 0.45, 1e-9); HTS_CHECK_NEAR(A.DampingRebound, 0.6, 1e-9); }
	HTS_CHECK_NEAR(S.ShiftTime, 0.9, 1e-9);
	Spec Same = MakeYakSpec(true);
	FeelProfile Off; Off.Travel = Off.DampingBump = Off.DampingRebound = Off.AntiRollScale = Off.ShiftTime = 0.0;
	ApplyFeel(Same, Off);
	HTS_CHECK_NEAR(Same.Axles[0].Travel, 0.22, 1e-9);
	HTS_CHECK_NEAR(Same.ShiftTime, 0.6, 1e-9);
}

// ---- the directions: the producer's rule "write a check that measures the wheel and sway direction" (2026-10-24). Unreal: positive roll = right side down, positive pitch = nose up.
#include "Vehicle/Core/HtsVehFeel.h"

HTS_TEST(Feel_Sway_Leans_Out_Of_A_Bend_And_Dives_Under_The_Brake)
{
	// a RIGHT bend: the acceleration points right (+Y), the body leans left: left side down = NEGATIVE roll
	const SwayTarget Right = SwayTargetFor(0.0, +3.0, 0.55, 0.8, 4.0);
	const SwayTarget Left = SwayTargetFor(0.0, -3.0, 0.55, 0.8, 4.0);
	HTS_CHECK(Right.RollDeg < -1.0);
	HTS_CHECK(Left.RollDeg > 1.0);
	HTS_CHECK_NEAR(Right.RollDeg, -Left.RollDeg, 1e-9);
	// braking: acceleration backwards, nose DOWN = negative pitch; accelerating: nose up
	HTS_CHECK(SwayTargetFor(-4.0, 0.0, 0.55, 0.8, 4.0).PitchDeg < -2.0);
	HTS_CHECK(SwayTargetFor(+2.0, 0.0, 0.55, 0.8, 4.0).PitchDeg > 1.0);
	// the limit holds
	HTS_CHECK_NEAR(SwayTargetFor(-50.0, +50.0, 0.55, 0.8, 4.0).PitchDeg, -4.0, 1e-9);
	HTS_CHECK_NEAR(SwayTargetFor(-50.0, +50.0, 0.55, 0.8, 4.0).RollDeg, -4.0, 1e-9);
}

HTS_TEST(Feel_Physical_Roll_Agrees_With_The_Sway_Direction)
{
	// the physics of the core and the visual sway lean the same way: a steady right bend (steer +) rolls the body to the left in the harness convention (negative roll), the sway target is negative too
	const Spec S = MakeSpec(true);
	const double Steer = SteerFor(S, 0.3 * Gravity);
	const Turn Right = SteadyTurn(S, +Steer);
	const Turn Left = SteadyTurn(S, -Steer);
	std::printf("    right bend: roll %.1f deg, left bend: roll %.1f deg\n", Right.RollDeg, Left.RollDeg);
	HTS_CHECK(Right.RollDeg < -0.5);
	HTS_CHECK(Left.RollDeg > 0.5);
	HTS_CHECK(SwayTargetFor(0.0, +0.3 * Gravity, 0.55, 0.8, 4.0).RollDeg < 0.0);
}

HTS_TEST(Feel_Steering_Wheel_Turns_Clockwise_For_A_Right_Turn)
{
	// the road wheels turned right (+): the wheel turns clockwise for the driver = negative angle about the forward axis; 450 degrees at the full lock of 36 degrees
	HTS_CHECK(SteeringWheelAngle(+0.3) < 0.0);
	HTS_CHECK(SteeringWheelAngle(-0.3) > 0.0);
	HTS_CHECK_NEAR(SteeringWheelAngle(Deg2Rad(36.0)), -Deg2Rad(450.0), 1e-6);
	HTS_CHECK_NEAR(SteeringWheelAngle(0.0), 0.0, 1e-12);
	HTS_CHECK(std::fabs(SteeringWheelAngle(10.0)) <= 7.86);
}

HTS_TEST(Feel_Engine_Starter_Cannot_Be_Broken_By_Key_Spam)
{
	// the E key: off at the start; E cranks 1.5 s, then runs; E while cranking does nothing; E while running stops; spam and odd timing never leave an impossible state
	EngineStarter E;
	HTS_CHECK(!E.Ignition() && !E.Starter());
	E.Toggle();
	HTS_CHECK(E.Starter() && !E.Ignition());
	for (int I = 0; I < 20; ++I) { E.Toggle(); E.Update(0.01); }          // spam while cranking: nothing changes
	HTS_CHECK(E.Starter() && !E.Ignition());
	E.Update(1.4);
	HTS_CHECK(E.Ignition() && !E.Starter());
	E.Toggle();                                                           // stop
	HTS_CHECK(!E.Ignition() && !E.Starter());
	E.Update(10.0);                                                       // time passing while off changes nothing
	HTS_CHECK(!E.Ignition() && !E.Starter());
	E.Toggle(); E.Update(0.5); E.Toggle(); E.Update(0.5);                 // a second start with a press in the middle of the crank
	HTS_CHECK(E.Starter());
	E.Update(0.6);
	HTS_CHECK(E.Ignition());
	E.Update(1e9);                                                        // a hitch of any size
	HTS_CHECK(E.Ignition());
	E.Toggle(); E.Toggle();                                               // stop then start again at once
	HTS_CHECK(E.Starter());
	for (int I = 0; I < 1000; ++I) { E.Toggle(); E.Update(0.07); HTS_CHECK(!(E.Starter() && E.Ignition())); }
}

// ---- the ride on the bumpy road of the real level (editor, 2026-10-24: +-10 degrees of roll at 40 km/h with 2 of 6 wheels on the ground for a moment): cells of 12 m with a step of up to +-5 cm at each joint and a cross slope of up to +-3 %
namespace
{
	struct RoughRoad
	{
		std::vector<double> Step, Cross;
		explicit RoughRoad(uint32_t Seed, int Cells = 40, double StepCm = 5.0, double CrossPct = 3.0)
		{
			uint32_t S = Seed;
			auto Rnd = [&S]() { S = S * 1664525u + 1013904223u; return (static_cast<double>(S >> 8) / 16777216.0) * 2.0 - 1.0; };
			for (int I = 0; I < Cells; ++I) { Step.push_back(Rnd() * StepCm * 0.01); Cross.push_back(Rnd() * CrossPct * 0.01); }
		}
		double Height(double X, double Y) const
		{
			double H = 0.0;
			const double Cell = 12.0;
			for (size_t I = 0; I < Step.size(); ++I)
			{
				const double T = Clamp((X - static_cast<double>(I) * Cell) / 0.3, 0.0, 1.0);
				const double Sm = T * T * (3.0 - 2.0 * T);
				H += Step[I] * Sm;
				if (X >= static_cast<double>(I) * Cell && X < static_cast<double>(I + 1) * Cell) H += Cross[I] * Y;
			}
			return H;
		}
	};

	struct Ride { double PeakRoll = 0.0, PeakPitch = 0.0, PeakUp = 0.0; int MinGrounded = 6; double AirSeconds = 0.0; };

	/** A straight drive at MetersPerSecond over the rough road for 14 s. */
	Ride RoughDrive(const Spec& S, uint32_t Seed, double MetersPerSecond, double StepCm = 5.0)
	{
		const RoughRoad Road(Seed, 40, StepCm);
		Terrain G;
		G.Height = [&Road](double X, double Y) { return Road.Height(X, Y); };
		Rig R;
		R.Init(S, YakMassKg(), YakCog(S), G, 1.0, 0.0, 0.0);
		R.B.V = V3(MetersPerSecond, 0.0, 0.0);
		R.In.bParkingBrake = false;
		Ride Out;
		for (int I = 0; I < 120 * 14; ++I)
		{
			R.In.Throttle = Clamp(0.3 + 0.35 * (MetersPerSecond - R.SpeedMs()), 0.0, 1.0);
			R.Step();
			if (I > 120)
			{
				Out.PeakRoll = std::max(Out.PeakRoll, std::fabs(R.RollDeg()));
				Out.PeakPitch = std::max(Out.PeakPitch, std::fabs(R.PitchDeg()));
				Out.PeakUp = std::max(Out.PeakUp, R.B.V.Z);
				const int Gr = R.Veh->Output().GroundedWheels;
				Out.MinGrounded = std::min(Out.MinGrounded, Gr);
				if (Gr < 4) Out.AirSeconds += R.Dt;
			}
		}
		return Out;
	}
}

HTS_TEST(Feel_Bumpy_Road_Does_Not_Throw_The_Truck_Around)
{
	double WorstRoll = 0.0, WorstPitch = 0.0, WorstAir = 0.0;
	for (const bool bFeel : { false, true })
	{
		double Roll = 0.0, Pitch = 0.0, Air = 0.0, Up = 0.0;
		int Min = 6;
		for (uint32_t Seed = 1; Seed <= 6; ++Seed)
		{
			const Ride R = RoughDrive(MakeSpec(bFeel, true), Seed, 11.5);
			Roll = std::max(Roll, R.PeakRoll); Pitch = std::max(Pitch, R.PeakPitch); Air = std::max(Air, R.AirSeconds); Up = std::max(Up, R.PeakUp); Min = std::min(Min, R.MinGrounded);
		}
		std::printf("    %-22s 41 km/h over cells with 5 cm steps: peak roll %.1f deg, peak pitch %.1f deg, peak up %.2f m/s, fewest wheels on the ground %d, seconds with under 4 wheels down %.2f\n", bFeel ? "feel profile" : "proof-sprint numbers", Roll, Pitch, Up, Min, Air);
		if (bFeel) { WorstRoll = Roll; WorstPitch = Pitch; WorstAir = Air; }
	}
	HTS_CHECK(WorstRoll < 6.0);
	HTS_CHECK(WorstPitch < 6.0);
	HTS_CHECK(WorstAir < 0.15);
}

HTS_TEST(Feel_Bumpy_Road_Sensitivity_To_The_Step_Height)
{
	for (const double Cm : { 10.0, 15.0, 25.0 })
	{
		double Roll = 0.0, Air = 0.0, Up = 0.0; int Min = 6;
		for (uint32_t Seed = 1; Seed <= 4; ++Seed)
		{
			const Ride R = RoughDrive(MakeSpec(true, true), Seed, 11.5, Cm);
			Roll = std::max(Roll, R.PeakRoll); Air = std::max(Air, R.AirSeconds); Up = std::max(Up, R.PeakUp); Min = std::min(Min, R.MinGrounded);
		}
		std::printf("    steps up to %.0f cm at 41 km/h: peak roll %.1f deg, peak up %.2f m/s, fewest wheels down %d, seconds under 4 wheels %.2f\n", Cm, Roll, Up, Min, Air);
	}
}

// ---- the editor drive of the fin4 hero road (2026-10-24): the truck crawled at 2 m/s in first gear at the redline on an 11 % grade for minutes. The automatic box refused the upshift because the speed
// lost during the 0.9 s gear change (1.1 m/s on 11 %) left the engine under 1.3 x idle in the next gear.
HTS_TEST(Feel_Automatic_Box_Gets_Out_Of_First_Gear_On_An_11_Percent_Grade)
{
	for (const double CargoT : { 0.0, 8.0 })
	{
		Terrain G = SlopedGround(0.11);
		Spec S = MakeSpec(true, true);
		Rig R;
		const V3 Cog = YakCog(S);
		R.Init(S, YakMassKg(CargoT), CargoT > 0.0 ? (Cog * YakKerbT + YakCargoAt() * CargoT) / (YakKerbT + CargoT) : Cog, G, 0, 0, 0);
		R.In.bParkingBrake = true; R.Run(2.0); R.In.bParkingBrake = false;
		R.In.Throttle = 1.0;
		double SpeedAt20 = 0.0;
		for (int I = 0; I < 120 * 60; ++I) { R.Step(); if (I == 120 * 20) SpeedAt20 = R.SpeedMs(); }
		std::printf("    11 %% grade, %.0f t cargo: gear %d, speed %.1f m/s after 20 s, %.1f m/s after 60 s\n", CargoT, R.Veh->Output().Gear, SpeedAt20, R.SpeedMs());
		// the KrAZ-250 on 11 %: empty (13.3 kN) third holds it near its redline speed of 8.5 m/s (fourth gives 14 kN at the torque peak: no margin); with 8 t (19.2 t, 22.8 kN) third gives 21 kN at
		// the torque peak: second at its redline speed of 4.4 m/s is the most the truck can do. The fault this test was written for: first gear at the redline (2.4 m/s)
		HTS_CHECK(R.Veh->Output().Gear >= (CargoT > 0.0 ? 2 : 3));
		HTS_CHECK(R.SpeedMs() > (CargoT > 0.0 ? 3.8 : 7.0));
	}
}

HTS_TEST(Feel_Steer_Limit_Follows_The_Speed)
{
	// the lock a driver gets: full at walking pace, falling with the square of the speed, a few percent at 80 km/h; never zero (the truck can always be steered), never above full
	constexpr double Wb = 4.6, Max = 0.6283;      // wheelbase 4.6 m, 36 degrees
	HTS_CHECK_NEAR(SteerLimitFor(0.0, Wb, Max), 1.0, 1e-9);
	HTS_CHECK_NEAR(SteerLimitFor(2.0, Wb, Max), 1.0, 1e-9);
	HTS_CHECK(SteerLimitFor(10.0, Wb, Max) < SteerLimitFor(6.0, Wb, Max));
	HTS_CHECK(SteerLimitFor(22.0, Wb, Max) < SteerLimitFor(16.0, Wb, Max));
	HTS_CHECK_NEAR(SteerLimitFor(22.2, Wb, Max), 0.058, 0.01);       // 80 km/h: 2.1 degrees of the road wheels
	HTS_CHECK_NEAR(SteerLimitFor(-22.2, Wb, Max), SteerLimitFor(22.2, Wb, Max), 1e-12);      // reversing is the same
	HTS_CHECK(SteerLimitFor(1000.0, Wb, Max) >= 0.04);
	// the lateral acceleration of the bend the limit allows stays at 0.4 g from 7 m/s up, the same for any wheelbase
	for (const double V : { 8.0, 12.0, 16.0, 22.0 })
		for (const double L : { 3.0, 4.6, 6.5 })
		{
			const double Delta = SteerLimitFor(V, L, Max) * Max;
			HTS_CHECK_NEAR(V * V * std::tan(Delta) / L, 3.9, 0.05 * 3.9 + (SteerLimitFor(V, L, Max) <= 0.04 ? 3.0 : 0.0));
		}
	// bad numbers do not produce one
	HTS_CHECK(std::isfinite(SteerLimitFor(0.0, 0.0, 0.0)));
	HTS_CHECK(SteerLimitFor(10.0, 4.6, 0.0) <= 1.0);
}

HTS_TEST(ResetAgain_TheSecondBackspaceOnTheSameSpotGoesToTheRoad)
{
	// a truck standing over a kilometre stone was stood upright on the same stone for ever (28 Dec 2026)
	ResetAgain R;
	HTS_CHECK(!R.Press(53.53, -1788.05));          // the first press stands it upright where it is
	HTS_CHECK(R.Press(54.21, -1788.48));           // 0.8 m further on it is held again: to the road
	HTS_CHECK(R.Press(54.21, -1788.48));           // still there: again
	HTS_CHECK(!R.Press(80.0, -1788.48));           // it got away: a new spot, upright on it
	HTS_CHECK(!R.Press(80.0 + 3.1, -1788.48));     // 3 m is the limit
	HTS_CHECK(R.Press(80.0 + 3.1, -1788.48 + 2.9));
	// the origin is a spot like any other, and a broken position never counts as "the same spot"
	ResetAgain O;
	HTS_CHECK(!O.Press(0.0, 0.0));
	HTS_CHECK(O.Press(0.0, 0.0));
	const double Nan = std::nan("");
	HTS_CHECK(!O.Press(Nan, 0.0));
	HTS_CHECK(!O.Press(Nan, 0.0));
	HTS_CHECK(!O.Press(1.0, 1.0));
}
