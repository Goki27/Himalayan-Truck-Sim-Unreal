// A hit must not launch the truck (producer, 2026-10-24: "when I get hit it flies"). The wheels are rays, not shapes: a curb, parapet or rock under a ray used to push the truck up through
// the bump stop (60 times the static load of the wheel). The impact guard rejects ledges higher than the travel, caps the spring and pushes back any launch speed.
// The body shapes (cab, body, the low bumper and side skirts of the Unreal glue) stop the truck at an obstacle higher than 0.4 m: here they are an inelastic wall at the bumper.
#include "HtsTest.h"
#include "Harness.h"

using namespace HtsVeh;

namespace
{
	struct Hit
	{
		double PeakUp = 0.0;        // m/s, highest upward speed of the centre of mass after the impact
		double PeakRollDeg = 0.0;
		double PeakPitchDeg = 0.0;
		double MinSpeedAfter = 0.0; // m/s, speed of the truck at the end (the wall must stop it, the curb must not)
		double WheelsUpMin = 99.0;  // fewest grounded wheels seen
	};

	/** The truck at Kmh into a block (height H, length Len, wide enough for the whole truck) at X0; BumperZ is the height of the contact point on the front of the truck. */
	Hit Run(double Kmh, double H, double Len, bool bGuard, double X0 = 60.0)
	{
		Terrain G;
		G.Height = [=](double X, double Y) { return (X >= X0 && X <= X0 + Len && std::fabs(Y) < 8.0) ? H : 0.0; };
		Spec S = MakeKrazSpec(false);
		S.bImpactGuard = bGuard;
		Rig R;
		R.Init(S, 12700.0, CogFromFrontShare(S, 0.37, 1.25), G, 0.0, 0.0, 0.0);
		R.B.V = V3(Kmh / 3.6, 0, 0);
		R.In.bParkingBrake = false;
		R.In.Throttle = 0.35;
		constexpr double FrontX = 4.45;      // front of the cab box, vehicle space
		const bool bBlocks = H > 0.40;       // the lowest edge of the bumper and skirt shapes
		const V3 PLocal(FrontX, 0.0, 0.7);
		Hit Out;
		double TAfter = -1.0;
		for (int Step = 0; Step < 120 * 12; ++Step)
		{
			R.Step();
			if (bBlocks)
			{
				const V3 P = R.B.Origin + R.B.R.Rotate(PLocal);
				if (P.X > X0)
				{
					if (TAfter < 0.0) TAfter = 0.0;
					const V3 Rr = P - R.B.Com;
					const V3 N(-1.0, 0.0, 0.0);
					const V3 VP = R.B.V + Cross(R.B.W, Rr);
					const double Vn = Dot(VP, N);
					if (Vn < 0.0)
					{
						// inelastic impulse along N at P: J = -Vn / (1/m + N . ((I^-1 (r x N)) x r))
						const V3 RxNL = R.B.R.Unrotate(Cross(Rr, N));
						const V3 IinvL(RxNL.X / R.Inertia.X, RxNL.Y / R.Inertia.Y, RxNL.Z / R.Inertia.Z);
						const V3 IinvW = R.B.R.Rotate(IinvL);
						const double Meff = 1.0 / (1.0 / R.MassKg + Dot(N, Cross(IinvW, Rr)));
						const double J = -Vn * Meff;
						R.B.V += N * (J / R.MassKg);
						R.B.W += IinvW * J;
					}
					// push out of the wall
					const double Pen = P.X - X0;
					R.B.Com.X -= Pen; R.B.Origin.X -= Pen;
				}
			}
			const bool bPast = bBlocks ? TAfter >= 0.0 : (R.B.Origin.X + 0.0 > X0 - 1.0);
			if (bPast)
			{
				if (TAfter < 0.0) TAfter = 0.0;
				TAfter += R.Dt;
				Out.PeakUp = std::max(Out.PeakUp, R.B.V.Z);
				Out.PeakRollDeg = std::max(Out.PeakRollDeg, std::fabs(R.RollDeg()));
				Out.PeakPitchDeg = std::max(Out.PeakPitchDeg, std::fabs(R.PitchDeg()));
				Out.WheelsUpMin = std::min(Out.WheelsUpMin, static_cast<double>(R.Veh->Output().GroundedWheels));
				if (TAfter > 4.0) break;
			}
		}
		Out.MinSpeedAfter = R.SpeedMs();
		return Out;
	}

	/** The truck passes a long parapet / wall (height H, 0.4 m thick) at Y0 at an angle of YawDeg, 60 km/h: the side wheels reach its top unless the guard rejects it and the skirt shapes stop the body at its face.
	 *  bSkirt: the low side / bumper shapes of the Unreal glue (z 0.4 .. 0.95, an inelastic wall at the parapet face for the eight points of the truck's skirt line). */
	Hit RunParapet(double Kmh, double H, double YawDeg, bool bGuard, bool bSkirt)
	{
		constexpr double Y0 = 4.0;
		Terrain G;
		G.Height = [=](double, double Y) { return (Y >= Y0 && Y <= Y0 + 0.4) ? H : 0.0; };
		Spec S = MakeKrazSpec(false);
		S.bImpactGuard = bGuard;
		Rig R;
		const double Yaw = Deg2Rad(YawDeg);
		R.Init(S, 12700.0, CogFromFrontShare(S, 0.37, 1.25), G, 0.0, 0.0, Yaw);
		R.B.V = V3(std::cos(Yaw), std::sin(Yaw), 0.0) * (Kmh / 3.6);
		R.In.bParkingBrake = false;
		R.In.Throttle = 0.35;
		const std::vector<V3> Skirt = { V3(4.45, 1.40, 0.7), V3(4.45, -1.40, 0.7), V3(1.6, 1.45, 0.7), V3(-1.6, 1.45, 0.7), V3(-3.4, 1.45, 0.7), V3(-3.4, -1.45, 0.7), V3(1.6, -1.45, 0.7), V3(-1.6, -1.45, 0.7) };
		Hit Out;
		double TAfter = -1.0;
		for (int Step = 0; Step < 120 * 8; ++Step)
		{
			R.Step();
			bool bTouch = false;
			if (bSkirt && H > 0.40)
			{
				for (const V3& PL : Skirt)
				{
					const V3 P = R.B.Origin + R.B.R.Rotate(PL);
					if (P.Y <= Y0) continue;
					bTouch = true;
					const V3 Rr = P - R.B.Com;
					const V3 N(0.0, -1.0, 0.0);
					const V3 VP = R.B.V + Cross(R.B.W, Rr);
					const double Vn = Dot(VP, N);
					if (Vn < 0.0)
					{
						const V3 RxNL = R.B.R.Unrotate(Cross(Rr, N));
						const V3 IinvW = R.B.R.Rotate(V3(RxNL.X / R.Inertia.X, RxNL.Y / R.Inertia.Y, RxNL.Z / R.Inertia.Z));
						const double Meff = 1.0 / (1.0 / R.MassKg + Dot(N, Cross(IinvW, Rr)));
						const double J = -Vn * Meff;
						R.B.V += N * (J / R.MassKg);
						R.B.W += IinvW * J;
					}
					const double Pen = P.Y - Y0;
					R.B.Com.Y -= Pen; R.B.Origin.Y -= Pen;
				}
			}
			if (TAfter < 0.0 && (bTouch || R.B.Origin.Y > Y0 - 3.0)) TAfter = 0.0;
			if (TAfter >= 0.0)
			{
				TAfter += R.Dt;
				Out.PeakUp = std::max(Out.PeakUp, R.B.V.Z);
				Out.PeakRollDeg = std::max(Out.PeakRollDeg, std::fabs(R.RollDeg()));
				Out.PeakPitchDeg = std::max(Out.PeakPitchDeg, std::fabs(R.PitchDeg()));
				Out.WheelsUpMin = std::min(Out.WheelsUpMin, static_cast<double>(R.Veh->Output().GroundedWheels));
				if (TAfter > 3.0) break;
			}
		}
		Out.MinSpeedAfter = R.SpeedMs();
		return Out;
	}

	void CaseParapet(const char* Name, double H, double YawDeg)
	{
		const Hit Old = RunParapet(60.0, H, YawDeg, false, false);     // the game as it was
		const Hit Ghost = RunParapet(60.0, H, YawDeg, true, false);    // the guard alone: the ledge is not ground
		const Hit New = RunParapet(60.0, H, YawDeg, true, true);       // guard + skirt shapes
		std::printf("    %-22s %2.0f deg: before up %.2f m/s roll %.0f pitch %.0f | guard only up %.2f | guard + skirt up %.2f m/s roll %.0f pitch %.0f, wheels down >= %.0f\n", Name, YawDeg, Old.PeakUp, Old.PeakRollDeg, Old.PeakPitchDeg, Ghost.PeakUp, New.PeakUp, New.PeakRollDeg, New.PeakPitchDeg, New.WheelsUpMin);
		HTS_CHECK_MSG(New.PeakUp < 1.5, std::string(Name) + ": the truck must not leave the ground faster than 1.5 m/s after the hit");
		HTS_CHECK_MSG(Ghost.PeakUp < 1.5, std::string(Name) + ": the guard alone keeps a ledge from launching the wheels");
		HTS_CHECK_MSG(New.PeakRollDeg < 20.0 && New.PeakPitchDeg < 20.0, std::string(Name) + ": no flip, roll and pitch stay under 20 degrees");
	}

	void Case(const char* Name, double Kmh, double H, double Len, double MaxUp = 1.5)
	{
		const Hit Old = Run(Kmh, H, Len, false);
		const Hit New = Run(Kmh, H, Len, true);
		std::printf("    %-22s %2.0f km/h: unguarded up %.2f m/s roll %.0f pitch %.0f | guard up %.2f m/s roll %.0f pitch %.0f, speed after %.1f m/s, wheels down >= %.0f\n", Name, Kmh, Old.PeakUp, Old.PeakRollDeg, Old.PeakPitchDeg, New.PeakUp, New.PeakRollDeg, New.PeakPitchDeg, New.MinSpeedAfter, New.WheelsUpMin);
		HTS_CHECK_MSG(New.PeakUp < MaxUp, std::string(Name) + ": the truck must not leave the ground faster than " + HtsTest::Show(MaxUp) + " m/s after the hit");
		HTS_CHECK_MSG(New.PeakRollDeg < 20.0 && New.PeakPitchDeg < 20.0, std::string(Name) + ": no flip, roll and pitch stay under 20 degrees");
	}
}

HTS_TEST(Impact_Parapet_0_8m_15deg) { CaseParapet("parapet 0.8 m", 0.8, 15.0); }
HTS_TEST(Impact_Parapet_0_8m_5deg)  { CaseParapet("parapet 0.8 m", 0.8, 5.0); }
HTS_TEST(Impact_Wall_3m_20deg)      { CaseParapet("wall 3 m", 3.0, 20.0); }
HTS_TEST(Impact_Barrier_0_5m_15deg) { CaseParapet("barrier 0.5 m", 0.5, 15.0); }
HTS_TEST(Impact_Barrier_0_3m)  { Case("curb / barrier 0.3 m", 60.0, 0.3, 0.4); }
HTS_TEST(Impact_Barrier_0_5m)  { Case("barrier 0.5 m", 60.0, 0.5, 0.4); }
HTS_TEST(Impact_Parapet_0_8m)  { Case("parapet 0.8 m", 60.0, 0.8, 0.4); }
HTS_TEST(Impact_Rock_1_0m)     { Case("rock 1.0 m", 60.0, 1.0, 1.5); }
HTS_TEST(Impact_ParkedCar)     { Case("parked car 1.4 m", 60.0, 1.4, 4.2); }
HTS_TEST(Impact_Wall_3m)       { Case("wall 3 m", 60.0, 3.0, 0.4); }
HTS_TEST(Impact_Wall_30kmh)    { Case("wall 3 m", 30.0, 3.0, 0.4); }
// 100 km/h into a wall is a crash: the truck must not flip and must stay under the launch cap of the guard (2 m/s) plus the bounce of its springs; 1.5 m/s was the limit of the 60 km/h cases
HTS_TEST(Impact_Wall_100kmh)   { Case("wall 3 m", 100.0, 3.0, 0.4, 2.5); }
HTS_TEST(Impact_Rock_80kmh)    { Case("rock 1.0 m", 80.0, 1.0, 1.5); }
HTS_TEST(Impact_Barrier_0_5m_100kmh) { Case("barrier 0.5 m", 100.0, 0.5, 0.4, 2.5); }

HTS_TEST(Impact_Guard_Does_Not_Touch_Normal_Driving)
{
	// the guard must leave a normal drive alone: same speed after 10 s on flat ground and on a 12 % grade with and without it
	for (const double Slope : { 0.0, 0.12 })
	{
		double Speed[2];
		for (int G2 = 0; G2 < 2; ++G2)
		{
			Terrain G = SlopedGround(Slope);
			Spec S = MakeKrazSpec(false);
			S.bImpactGuard = G2 == 1;
			Rig R;
			R.Init(S, 12700.0, CogFromFrontShare(S, 0.37, 1.25), G, 0, 0, 0);
			R.In.Throttle = 1.0;
			R.Run(10.0);
			Speed[G2] = R.SpeedMs();
		}
		HTS_CHECK_NEAR(Speed[0], Speed[1], 0.15);
	}
}

namespace
{
	/** A hard landing from DropM on flat ground with the low body shapes emulated as a floor 0.40 m over the wheel bottoms; returns the grounded wheels and the body height after 8 s. */
	void Landing(double DropM, bool bSlowMargin, int& Grounded, double& OriginZ)
	{
		Terrain G = FlatGround();
		Spec S = MakeKrazSpec(true);
		ApplyFeel(S, FeelProfile());
		if (!bSlowMargin) S.BumpMarginSlow = S.BumpMargin;
		Rig R;
		R.Init(S, 12700.0, CogFromFrontShare(S, 0.37, 1.25), G, 0, 0, 0, DropM);
		R.In.bParkingBrake = true;
		for (int I = 0; I < 120 * 8; ++I)
		{
			R.Step();
			if (R.B.Origin.Z < -0.40)                                   // the skirts rest on the road, the wheels are sunk into it
			{
				const double D = -0.40 - R.B.Origin.Z;
				R.B.Origin.Z += D; R.B.Com.Z += D;
				if (R.B.V.Z < 0.0) R.B.V.Z = 0.0;
			}
		}
		Grounded = R.Veh->Output().GroundedWheels;
		OriginZ = R.B.Origin.Z;
	}
}

HTS_TEST(Impact_Hard_Landing_Does_Not_Strand_The_Truck)
{
	// editor test 2026-10-24: the truck set down 0.95 m over the road bottomed out on its low body shapes, the ledge rule rejected the road under the wheels and the truck stood there for good (0 of 6 wheels grounded, 2200 rpm, no motion)
	for (const double Drop : { 0.95, 0.4 })
	{
		int Old, New; double OldZ, NewZ;
		Landing(Drop, false, Old, OldZ);
		Landing(Drop, true, New, NewZ);
		std::printf("    drop %.2f m: ledge rule without the creep margin: %d wheels, body %.2f m; with it: %d wheels, body %.2f m\n", Drop, Old, OldZ, New, NewZ);
		HTS_CHECK(New >= 5);
		HTS_CHECK(NewZ > -0.06);
	}
}

HTS_TEST(Impact_Start_Speed_Keeps_The_Speed)
{
	// the test hook "start_speed" (a hit at 60 km/h in the level): the truck is thrown onto the road at speed and its wheels must turn with the road, not start from rest and brake it
	for (const bool bWithSpeed : { false, true })
	{
		Terrain G = FlatGround();
		Spec S = MakeKrazSpec(true);
		Rig R;
		R.Init(S, 12700.0, CogFromFrontShare(S, 0.37, 1.25), G, 0, 0, 0);
		R.In.bParkingBrake = false;
		R.In.Throttle = 0.3;
		R.Run(1.5);
		R.B.V = V3(16.7, 0.0, 0.0);
		R.Veh->OnTeleport(bWithSpeed ? 16.7 : 0.0);
		R.Run(1.0);
		const double Speed = R.SpeedMs();
		std::printf("    start speed %s: %.1f m/s one second after the throw (16.7 m/s)\n", bWithSpeed ? "given to the wheels" : "not given", Speed);
		if (bWithSpeed) HTS_CHECK(Speed > 16.0);                               // thrown at speed, the automated box takes the gear that suits it: the speed is kept
		else HTS_CHECK(Speed < 15.0);                                  // the control: without the wheel speed the throw is braked at once (this is what the test hook has to avoid)
	}
}
