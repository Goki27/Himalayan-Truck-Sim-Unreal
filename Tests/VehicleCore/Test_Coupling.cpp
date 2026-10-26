// The coupling of the semi-trailer in the game's order (Vehicle/Core/HtsVehCoupling.h): both vehicles work out their force, the joint solves on the velocities the bodies WILL have, and the impulse goes to the
// two Chaos bodies as a force over the step (FHtsVehicleSim::Couple_PT). Here: the helpers, the solver against hostile input, and the whole lorry run in the game's order against the harness's own order
// (Artic::bGameOrder). Plain C++, no Unreal.
#include "HtsTest.h"
#include "Artic.h"
#include "Vehicle/Core/HtsVehCoupling.h"

using namespace HtsVeh;

#define HTS_BAND(Label, Value, Lo, Hi) \
	do { const double V_ = (Value); std::printf("    %-78s %9.3f   band %.3f .. %.3f%s\n", Label, V_, static_cast<double>(Lo), static_cast<double>(Hi), (V_ >= (Lo) && V_ <= (Hi)) ? "" : "   <== OUT"); \
		HTS_CHECK_MSG(V_ >= (Lo) && V_ <= (Hi), std::string(Label) + " = " + HtsTest::Show(V_) + ", band " + HtsTest::Show(static_cast<double>(Lo)) + " .. " + HtsTest::Show(static_cast<double>(Hi))); } while (false)

namespace
{
	JointBody Body(double Mass, const V3& Com, const V3& V = V3(), const V3& W = V3())
	{
		JointBody B;
		B.Com = Com; B.V = V; B.W = W; B.Mass = Mass;
		B.InvInertia = V3(1.0 / (Mass * 2.0), 1.0 / (Mass * 10.0), 1.0 / (Mass * 10.0));
		return B;
	}

	double Hold(const Artic& A, double Ms) { return Clamp(0.3 + 0.6 * (Ms - A.Tractor.SpeedMs()), 0.0, 1.0); }
}

HTS_TEST(Coupling_Kingpin_Load_By_The_Lever_Rule)
{
	// the 13.6 m box trailer laden to 24 t: the cog 5.7 m behind the kingpin, the axle group 10.4 m behind it: the kingpin carries (cog - axles) / (kingpin - axles) of the weight, 45 %, 14 t (the legal fifth wheel
	// load is 12-15 t; derived)
	const double Mass = 31400.0, CogX = -5.725, AxlesX = -10.41;
	const double N = KingpinLoadN(Mass, CogX, AxlesX);
	HTS_BAND("laden kingpin load by the lever rule (t)", N / Gravity / 1000.0, 13.5, 14.8);
	HTS_CHECK_MSG(std::fabs(N - Mass * Gravity * (CogX - AxlesX) / (0.0 - AxlesX)) < 1e-6, "the formula");
	// the same number as the core's own static loads of the trailer: its axles carry the rest
	Terrain G = FlatGround();
	Artic A;
	A.Init(G, 0.0, 0.0, 0.0, 24.0);
	A.Trailer.Step();
	double Axle = 0.0;
	for (int32_t Wi = 0; Wi < A.Trailer.Veh->NumWheels(); ++Wi) Axle += A.Trailer.Veh->StaticLoadOfWheel(Wi);
	const double Kp = KingpinLoadN(A.TrailerMassKg, A.Trailer.CogLocal.X, -0.5 * (9.8113 + 11.0142));
	std::printf("    the core's trailer axles carry %.1f t, the kingpin %.1f t, together %.1f t of %.1f t\n", Axle / Gravity / 1000.0, Kp / Gravity / 1000.0, (Axle + Kp) / Gravity / 1000.0, A.TrailerMassKg / 1000.0);
	HTS_BAND("axles + kingpin / the weight of the trailer", (Axle + Kp) / (A.TrailerMassKg * Gravity), 0.995, 1.005);
	// the empty trailer and the edges
	HTS_BAND("empty trailer (7.4 t, cog 6.2 m behind the kingpin): kingpin load (t)", KingpinLoadN(7400.0, -6.246, AxlesX) / Gravity / 1000.0, 2.5, 4.0);
	HTS_CHECK_MSG(KingpinLoadN(Mass, -12.0, AxlesX) == 0.0, "a cog behind the axles: no load on the kingpin, never negative");
	HTS_CHECK_MSG(std::fabs(KingpinLoadN(Mass, 1.0, AxlesX) - Mass * Gravity) < 1e-6, "a cog ahead of the kingpin: the whole weight, never more");
	HTS_CHECK_MSG(KingpinLoadN(Mass, CogX, 0.0) == 0.0, "axles at the kingpin: no division by zero, no load");
	HTS_CHECK_MSG(KingpinLoadN(0.0, CogX, AxlesX) == 0.0 && KingpinLoadN(-5.0, CogX, AxlesX) == 0.0, "no mass, no load");
	HTS_CHECK_MSG(KingpinLoadN(std::nan(""), CogX, AxlesX) == 0.0 && KingpinLoadN(Mass, std::nan(""), AxlesX) == 0.0 && KingpinLoadN(Mass, CogX, std::numeric_limits<double>::infinity()) == 0.0, "not a number: no load");
}

HTS_TEST(Coupling_Brake_Line_Gives_The_Trailer_The_Brake_Demand_And_Nothing_Else)
{
	DriverInput T;
	T.Throttle = 0.8; T.Brake = 0.6; T.Steer = 0.4; T.bParkingBrake = false; T.ForceGear = 5; T.ShiftRequest = 1; T.bDiffLock = true; T.Wind = V3(3.0, -2.0, 0.0); T.AltitudeM = 4200.0; T.bIgnition = false;
	const DriverInput L = BrakeLine(T, 0.6);
	HTS_CHECK(L.Brake == 0.6 && !L.bParkingBrake);
	HTS_CHECK(L.Throttle == 0.0 && L.Steer == 0.0 && L.ShiftRequest == 0 && L.ForceGear == INT32_MIN && !L.bDiffLock);
	HTS_CHECK_MSG(L.Wind.X == 3.0 && L.Wind.Y == -2.0, "the same air over both");
	// the line carries the tractor's brake demand, not the brake key (in the automatic's reverse the key drives the truck back, the demand is 0)
	HTS_CHECK_MSG(BrakeLine(T, 0.0).Brake == 0.0, "the brake key down, no demand (reversing): the trailer rolls");
	DriverInput P;
	P.bParkingBrake = true;
	HTS_CHECK_MSG(BrakeLine(P, 0.0).bParkingBrake, "the spring brakes of the trailer go with the parking brake of the tractor");
	// a demand that is not a number or beyond 0..1 does not reach the trailer's brakes
	HTS_CHECK_MSG(BrakeLine(T, std::nan("")).Brake == 0.0, "NaN demand: released");
	HTS_CHECK_MSG(BrakeLine(T, 7.0).Brake == 1.0, "a demand beyond 1: full, no more");
	HTS_CHECK_MSG(BrakeLine(T, -3.0).Brake == 0.0, "a negative demand: released");
}

HTS_TEST(Coupling_Prediction_Is_What_One_Harness_Step_Does)
{
	// the joint is solved on the velocities the bodies will have: the prediction from the vehicle's own force and torque and gravity must be what the integration gives (the gyroscopic term is the only thing it leaves out)
	Terrain G = FlatGround();
	Artic A;
	A.Init(G, 0.0, 0.0, 0.0, 24.0);
	for (int I = 0; I < 120 * 8; ++I) { A.Tractor.In.Throttle = Hold(A, 6.0); A.Tractor.In.Steer = I > 240 ? 0.3 : 0.0; A.Step(); }
	double MaxDv = 0.0, MaxDw = 0.0;
	for (int I = 0; I < 120; ++I)
	{
		A.Tractor.In.Throttle = Hold(A, 6.0);
		A.Tractor.ComputeForces();
		JointBody B;
		B.Com = A.Tractor.B.Com; B.V = A.Tractor.B.V; B.W = A.Tractor.B.W; B.Mass = A.Tractor.MassKg; B.R = A.Tractor.B.R;
		B.InvInertia = V3(1.0 / A.Tractor.Inertia.X, 1.0 / A.Tractor.Inertia.Y, 1.0 / A.Tractor.Inertia.Z);
		PredictVelocities(B, A.Tractor.Force, A.Tractor.Torque, A.Tractor.Dt);
		A.Tractor.IntegrateVelocities();
		MaxDv = std::max(MaxDv, (B.V - A.Tractor.B.V).Size());
		MaxDw = std::max(MaxDw, (B.W - A.Tractor.B.W).Size());
		A.Tractor.StepPositions();
		A.Trailer.Step();
	}
	std::printf("    the prediction against the integrated step over 1 s of a turn: velocity %.2e m/s, angular velocity %.2e rad/s\n", MaxDv, MaxDw);
	HTS_BAND("largest velocity difference (m/s)", MaxDv, 0.0, 1e-9);
	HTS_BAND("largest angular velocity difference (rad/s): the gyroscopic term", MaxDw, 0.0, 2e-3);
}

HTS_TEST(Coupling_Solver_Hostile_Input)
{
	const JointBody A = Body(9000.0, V3(0, 0, 1.0)), B = Body(16000.0, V3(-6, 0, 1.2));
	const V3 PA(-3.1, 0, 1.4), PB(-3.1, 0, 1.4);
	// two points that already meet and do not move against each other: nothing to do
	HTS_CHECK_MSG(SolveBallJoint(A, PA, B, PB, 1.0 / 120.0).Size() < 1e-9, "no gap, no relative velocity: no impulse");
	// a relative velocity of 1 m/s along y: the impulse stops it (the two bodies are free to turn about their centres, so the mass the hitch point sees is well below the 5.8 t of the reduced mass: 2.9 t)
	JointBody Bm = B;
	Bm.V = V3(0, 1.0, 0);
	const V3 J = SolveBallJoint(A, PA, Bm, PB, 1.0 / 120.0);
	HTS_BAND("impulse that stops 1 m/s of sideways slip at the hitch (N s)", -J.Y, 2000.0, 5800.0);
	HTS_CHECK(std::fabs(J.X) < 1e-6 && std::fabs(J.Z) < 1e-6);
	// not a number anywhere: nothing
	JointBody Bad = A;
	Bad.V = V3(std::nan(""), 0, 0);
	HTS_CHECK(SolveBallJoint(Bad, PA, B, PB, 1.0 / 120.0).Size() == 0.0);
	Bad = B; Bad.Com = V3(0, std::numeric_limits<double>::infinity(), 0);
	HTS_CHECK(SolveBallJoint(A, PA, Bad, PB, 1.0 / 120.0).Size() == 0.0);
	HTS_CHECK(SolveBallJoint(A, V3(std::nan(""), 0, 0), B, PB, 1.0 / 120.0).Size() == 0.0);
	// no mass, no time, a negative or an infinite step
	Bad = A; Bad.Mass = 0.0;
	HTS_CHECK(SolveBallJoint(Bad, PA, B, PB, 1.0 / 120.0).Size() == 0.0);
	Bad.Mass = -10.0;
	HTS_CHECK(SolveBallJoint(Bad, PA, B, PB, 1.0 / 120.0).Size() == 0.0);
	HTS_CHECK(SolveBallJoint(A, PA, Bm, PB, 0.0).Size() == 0.0 && SolveBallJoint(A, PA, Bm, PB, -1.0).Size() == 0.0 && SolveBallJoint(A, PA, Bm, PB, std::numeric_limits<double>::infinity()).Size() == 0.0);
	// a gap of 5 m (a teleport, a trailer put down away from the plate): the correction speed is capped, so the impulse stays modest
	const V3 Far(2.0, 3.0, 1.4);
	const V3 Jg = SolveBallJoint(A, PA, B, Far, 1.0 / 120.0);
	std::printf("    a hitch torn 4 m apart: impulse %.0f N s, speed change of the trailer %.2f m/s\n", Jg.Size(), Jg.Size() / B.Mass);
	HTS_CHECK_MSG(std::isfinite(Jg.Size()) && Jg.Size() / B.Mass < 4.0, "a torn hitch pulls the trailer back at a few m/s at most, it does not throw it");
	// a crash: 50 m/s of relative speed at the hitch: finite, and it takes the speed out
	Bm.V = V3(-50.0, 0, 0);
	const V3 Jc = SolveBallJoint(A, PA, Bm, PB, 1.0 / 120.0);
	HTS_CHECK(std::isfinite(Jc.Size()) && Jc.Size() > 1e5);
	// a body with infinite inertia (a Chaos body without inertia gives InvI 0): still finite
	JointBody Rigid = B;
	Rigid.InvInertia = V3(0, 0, 0);
	Rigid.V = V3(0, 1.0, 0);
	HTS_CHECK(std::isfinite(SolveBallJoint(A, PA, Rigid, PB, 1.0 / 120.0).Size()));
}

namespace
{
	struct Turn { double AxleRadius = 0.0, TandemRadius = 0.0, ArticDeg = 0.0, MaxGap = 0.0; };

	V3 VelAt(const Rig& R, const V3& P) { return R.B.V + Cross(R.B.W, P - R.B.Com); }

	Turn SteadyTurn(bool bGameOrder, double Rtand)
	{
		Terrain G = FlatGround();
		Artic A;
		A.bGameOrder = bGameOrder;
		A.Init(G, 0.0, 0.0, 0.0, 24.0);
		const double Steer = std::atan(A.Tractor.S.SteerWheelbase / Rtand) / Deg2Rad(A.Tractor.S.Axles[0].MaxSteerDeg);
		A.Tractor.B.V = V3(2.0, 0.0, 0.0); A.Tractor.Veh->OnTeleport(2.0);
		A.Trailer.B.V = V3(2.0, 0.0, 0.0); A.Trailer.Veh->OnTeleport(2.0);
		Turn T;
		for (int I = 0; I < 120 * 70; ++I)
		{
			A.Tractor.In.Throttle = Hold(A, 2.0);
			A.Tractor.In.Steer = I > 120 * 3 ? Steer : 0.0;
			A.Step();
			T.MaxGap = std::max(T.MaxGap, A.JointGap());
		}
		const double W = std::fabs(A.Tractor.B.W.Z);
		T.TandemRadius = VelAt(A.Tractor, A.TractorTandemWorld()).Size() / W;
		T.AxleRadius = VelAt(A.Trailer, A.TrailerAxlesWorld()).Size() / W;
		T.ArticDeg = A.ArticulationDeg();
		return T;
	}
}

HTS_TEST(Coupling_Game_Order_Off_Tracks_Like_The_Test_Bed_And_Like_The_Kinematics)
{
	// the lorry in the game's order (both vehicles compute, the joint solves on the predicted velocities, then both integrate with the joint's force) against the harness's own order, in a steady turn:
	// the trailer axles run on sqrt(R_tandem^2 - L^2), L = 10.41 m (derived), the same in both orders
	for (const double Rtand : { 14.0, 20.0, 30.0 })
	{
		const Turn Bed = SteadyTurn(false, Rtand), Game = SteadyTurn(true, Rtand);
		const double Pred = std::sqrt(std::max(0.0, Game.TandemRadius * Game.TandemRadius - 10.41 * 10.41));
		std::printf("    tandem radius %.1f m: trailer axles at %.2f m (test bed %.2f m), kinematics %.2f m, articulation %.1f deg (%.1f deg), hitch gap up to %.1f mm\n", Game.TandemRadius, Game.AxleRadius, Bed.AxleRadius, Pred, Game.ArticDeg, Bed.ArticDeg, Game.MaxGap * 1000.0);
		HTS_BAND("game order: trailer axle radius / kinematic prediction", Game.AxleRadius / Pred, 0.92, 1.08);
		HTS_BAND("game order / test bed: trailer axle radius", Game.AxleRadius / Bed.AxleRadius, 0.99, 1.01);
		HTS_BAND("game order minus test bed: articulation (deg)", std::fabs(Game.ArticDeg - Bed.ArticDeg), 0.0, 0.5);
		HTS_BAND("game order: hitch gap (mm)", Game.MaxGap * 1000.0, 0.0, 30.0);
	}
}

namespace
{
	struct Stop { double Metres = 0.0, MaxArtDeg = 0.0, MaxGap = 0.0; bool bFinite = true; };

	Stop BrakeLaden(bool bGameOrder, double Kmh)
	{
		Terrain G = SlopedGround(0.0, 0.02);
		Artic A;
		A.bGameOrder = bGameOrder;
		A.Init(G, 0.0, 0.0, 0.0, 24.0, true, true);
		A.Tractor.B.V = V3(Kmh / 3.6, 0, 0); A.Tractor.Veh->OnTeleport(Kmh / 3.6);
		A.Trailer.B.V = V3(Kmh / 3.6, 0, 0); A.Trailer.Veh->OnTeleport(Kmh / 3.6);
		A.Tractor.In.ForceGear = 11;
		for (int I = 0; I < 120 * 6; ++I) { A.Tractor.In.Throttle = Hold(A, Kmh / 3.6); A.Step(); }
		A.Tractor.In.Throttle = 0.0; A.Tractor.In.Brake = 1.0; A.Tractor.In.ForceGear = INT32_MIN;
		const V3 P0 = A.Tractor.B.Origin;
		Stop S;
		for (int I = 0; I < 120 * 14; ++I)
		{
			A.Tractor.In.Steer = I < 36 ? 0.03 : 0.0;
			A.Step();
			S.MaxArtDeg = std::max(S.MaxArtDeg, std::fabs(A.ArticulationDeg()));
			S.MaxGap = std::max(S.MaxGap, A.JointGap());
			if (!std::isfinite(A.Tractor.B.V.Size()) || !std::isfinite(A.Trailer.B.V.Size())) { S.bFinite = false; break; }
		}
		S.Metres = (A.Tractor.B.Origin - P0).Size();
		return S;
	}
}

HTS_TEST(Coupling_Game_Order_Brakes_Like_The_Test_Bed_Brake_Line_In_The_Loop)
{
	// the laden lorry from 60 km/h with full brakes and ABS on both vehicles, the trailer on the brake line of the tractor: the same stop and the same trailer swing in both orders
	const Stop Bed = BrakeLaden(false, 60.0), Game = BrakeLaden(true, 60.0);
	std::printf("    full brake from 60 km/h: stops in %.1f m (test bed %.1f m), articulation up to %.1f deg (%.1f deg), hitch gap up to %.1f mm\n", Game.Metres, Bed.Metres, Game.MaxArtDeg, Bed.MaxArtDeg, Game.MaxGap * 1000.0);
	HTS_CHECK(Game.bFinite);
	HTS_BAND("game order / test bed: stopping distance", Game.Metres / Bed.Metres, 0.97, 1.03);
	HTS_BAND("game order minus test bed: the largest trailer swing (deg)", std::fabs(Game.MaxArtDeg - Bed.MaxArtDeg), 0.0, 2.0);
	HTS_BAND("game order: hitch gap (mm)", Game.MaxGap * 1000.0, 0.0, 50.0);
}

HTS_TEST(Coupling_Break_It_Torn_Hitch_Reverse_And_Dead_Trailer)
{
	// 1. the trailer put down 3 m to the side of the plate: the joint pulls it in without throwing anything; 2. the lorry in reverse with the wheel swung (it jackknifes: the hitch still holds); 3. the tractor
	// is stopped dead against a wall (speed to zero in one step) with the trailer at 60 km/h: finite, the gap stays small; 4. the trailer put down 0.5-5 m away from the plate in every direction
	Terrain G = FlatGround();
	{
		Artic A;
		A.bGameOrder = true;
		A.Init(G, 0.0, 0.0, 0.0, 12.0);
		A.Trailer.B.Origin = A.Trailer.B.Origin + V3(0.0, 3.0, 0.0); A.Trailer.UpdateCom();
		double MaxV = 0.0;
		for (int I = 0; I < 120 * 6; ++I) { A.Step(); MaxV = std::max(MaxV, std::max(A.Tractor.B.V.Size(), A.Trailer.B.V.Size())); }
		std::printf("    trailer put down 3 m aside: after 6 s the gap is %.1f mm, the fastest body moved at %.1f m/s\n", A.JointGap() * 1000.0, MaxV);
		HTS_CHECK_MSG(A.JointGap() < 0.05, "the hitch closes");
		HTS_CHECK_MSG(MaxV < 6.0 && std::isfinite(MaxV), "nothing is thrown");
	}
	{
		Artic A;
		A.bGameOrder = true;
		A.Init(G, 0.0, 0.0, 0.0, 24.0);
		A.Tractor.In.bAutomatic = false;
		double MaxGap = 0.0, MaxArt = 0.0;
		for (int I = 0; I < 120 * 25; ++I)
		{
			A.Tractor.In.ForceGear = -1; A.Tractor.In.Throttle = 0.5; A.Tractor.In.Steer = 0.4 * std::sin(I / 120.0 * 0.4);
			A.Step();
			MaxGap = std::max(MaxGap, A.JointGap()); MaxArt = std::max(MaxArt, std::fabs(A.ArticulationDeg()));
		}
		std::printf("    reversing with the wheel swung: hitch gap up to %.1f mm, articulation up to %.0f deg, finite %d\n", MaxGap * 1000.0, MaxArt, std::isfinite(A.Trailer.B.V.Size()));
		HTS_CHECK_MSG(std::isfinite(A.Trailer.B.V.Size()) && std::isfinite(A.Tractor.B.V.Size()) && MaxGap < 0.08, "reversing: the hitch holds");
	}
	{
		// the trailer put down away from the plate by 0.5 .. 5 m in every direction, empty and laden, the lorry parked: the pull-in speed is capped, the lorry settles, nothing is launched
		double WorstUp = 0.0, WorstUpDrop = 0.0, WorstSpeed = 0.0, WorstGap = 0.0;       // WorstUpDrop: the trailer set down from above, 0.5-2 m: it lands and bounces on its springs, which is the vehicle's, not the joint's
		int Cases = 0;
		for (const double CargoT : { 0.0, 24.0 })
			for (const double Gap : { 0.5, 1.0, 2.0, 3.0, 5.0 })
				for (const V3& Dir : { V3(0, 1, 0), V3(0, -1, 0), V3(1, 0, 0), V3(-1, 0, 0), V3(0, 0, 1) })
				{
					if (Dir.Z > 0.5 && Gap > 2.0) continue;          // a trailer hanging 3 m in the air is not a case
					Artic A;
					A.bGameOrder = true;
					A.Init(G, 0.0, 0.0, 0.0, CargoT);
					A.Tractor.In.bParkingBrake = true;
					A.Trailer.B.Origin = A.Trailer.B.Origin + Dir * Gap; A.Trailer.UpdateCom(); A.Trailer.Veh->OnTeleport(0.0);
					for (int I = 0; I < 120 * 12; ++I)
					{
						A.Step();
						const double Up = std::max(A.Tractor.B.V.Z, A.Trailer.B.V.Z);
						(Dir.Z > 0.5 ? WorstUpDrop : WorstUp) = std::max(Dir.Z > 0.5 ? WorstUpDrop : WorstUp, Up);
						WorstSpeed = std::max(WorstSpeed, std::max(A.Tractor.B.V.Size(), A.Trailer.B.V.Size()));
						if (!std::isfinite(A.Trailer.B.V.Size() + A.Tractor.B.V.Size())) { HTS_FAIL("NaN after a trailer put down away from the plate"); return; }
					}
					WorstGap = std::max(WorstGap, A.JointGap());
					++Cases;
				}
		std::printf("    %d cases of a trailer put down 0.5-5 m away from the plate: after 12 s the largest gap %.1f mm, the fastest body %.1f m/s, the highest upward speed %.2f m/s (%.2f m/s when set down from above)\n", Cases, WorstGap * 1000.0, WorstSpeed, WorstUp, WorstUpDrop);
		HTS_CHECK_MSG(WorstGap < 0.05, "every case closes");
		HTS_CHECK_MSG(WorstSpeed < 7.0, "none of them throws the lorry");
		HTS_CHECK_MSG(WorstUp < 1.5, "pulled in sideways or along, nothing leaves the ground");
		HTS_CHECK_MSG(WorstUpDrop < 3.0, "set down from above, the landing bounce stays small");
	}
	{
		Artic A;
		A.bGameOrder = true;
		A.Init(G, 0.0, 0.0, 0.0, 24.0);
		A.Tractor.B.V = V3(60.0 / 3.6, 0, 0); A.Tractor.Veh->OnTeleport(60.0 / 3.6);
		A.Trailer.B.V = V3(60.0 / 3.6, 0, 0); A.Trailer.Veh->OnTeleport(60.0 / 3.6);
		for (int I = 0; I < 120; ++I) { A.Tractor.In.Throttle = Hold(A, 60.0 / 3.6); A.Step(); }
		A.Tractor.B.V = V3(0, 0, 0);                         // the wall
		double MaxGap = 0.0, MaxSpeed = 0.0;
		for (int I = 0; I < 120 * 3; ++I)
		{
			A.Step();
			MaxGap = std::max(MaxGap, A.JointGap()); MaxSpeed = std::max(MaxSpeed, std::max(A.Tractor.B.V.Size(), A.Trailer.B.V.Size()));
		}
		std::printf("    the tractor stopped dead at 60 km/h with the trailer running on: hitch gap up to %.0f mm, the fastest body %.1f m/s, finite %d\n", MaxGap * 1000.0, MaxSpeed, std::isfinite(MaxSpeed));
		HTS_CHECK_MSG(std::isfinite(MaxSpeed) && MaxSpeed < 40.0 && MaxGap < 0.5, "a stopped tractor does not make the pair explode");
	}
}
