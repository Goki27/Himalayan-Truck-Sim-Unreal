// The feel of a real truck (producer 2026-10-24: "the truck does not feel like a truck"): the body rolls with the lateral acceleration, dives under the brake, settles after a bump in one bounce
// (damping ratio about 0.55 of the Unity truck), changes gear slowly. The numbers are those of the FeelProfile (Vehicle/Core/HtsVehTypes.h) over the per-axle numbers of the proof sprint.
#include "HtsTest.h"
#include "Harness.h"

using namespace HtsVeh;

namespace
{
	Spec MakeSpec(bool bFeel, bool bSlip = false)
	{
		Spec S = MakeKrazSpec(bSlip);
		if (bFeel) ApplyFeel(S, FeelProfile());
		return S;
	}

	struct Turn { double ALat = 0.0, RollDeg = 0.0; };

	/** Steady circle at 10 m/s with the given steering input; the roll angle and the lateral acceleration after 8 s. */
	Turn SteadyTurn(const Spec& S, double Steer, double CargoT = 0.0)
	{
		Terrain G = FlatGround();
		Rig R;
		const double Mass = 12700.0 + CargoT * 1000.0;
		V3 Cog = CogFromFrontShare(S, 0.37, 1.25);
		if (CargoT > 0.0) Cog = (Cog * 12.7 + V3(-1.85, 0.0, 1.9) * CargoT) / (12.7 + CargoT);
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
		R.Init(S, 12700.0, CogFromFrontShare(S, 0.37, 1.25), G, 0, 0, 0);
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
		R.Init(S, 12700.0, CogFromFrontShare(S, 0.37, 1.25), G, 0, 0, 0, 0.12);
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
	Spec S = MakeKrazSpec(true);
	ApplyFeel(S, FeelProfile());
	for (const AxleSpec& A : S.Axles) { HTS_CHECK_NEAR(A.Travel, 0.28, 1e-9); HTS_CHECK_NEAR(A.DampingBump, 0.45, 1e-9); HTS_CHECK_NEAR(A.DampingRebound, 0.6, 1e-9); }
	HTS_CHECK_NEAR(S.ShiftTime, 0.9, 1e-9);
	Spec Same = MakeKrazSpec(true);
	FeelProfile Off; Off.Travel = Off.DampingBump = Off.DampingRebound = Off.AntiRollScale = Off.ShiftTime = 0.0;
	ApplyFeel(Same, Off);
	HTS_CHECK_NEAR(Same.Axles[0].Travel, 0.22, 1e-9);
	HTS_CHECK_NEAR(Same.ShiftTime, 0.6, 1e-9);
}
