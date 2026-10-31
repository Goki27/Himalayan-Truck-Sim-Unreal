#include "HtsTest.h"

#include "HtsManoeuvre.h"
#include "HtsRandom.h"
#include "RealRoads.h"

using namespace Hts;
using namespace HtsTestUtil;
using HtsTest::Show;

namespace
{
	RealRoad StraightRoad(double Len, double Width)
	{
		RealRoad R;
		R.Pieces = { Piece{ Len, 0.0, true } };
		R.Width = [Width](double) { return Width; };
		return R;
	}

	/** Straight, a 180-degree hairpin of radius Radius turning right, straight back. */
	RealRoad HairpinRoad(double Radius, double Width, double Leg = 60.0)
	{
		RealRoad R;
		R.Pieces = { Piece{ Leg, 0.0, true }, Piece{ Pi * Radius, Radius, true }, Piece{ Leg, 0.0, true } };
		R.Width = [Width](double) { return Width; };
		return R;
	}

	struct Built
	{
		Road TheRoad;
		Corridor C;
		explicit Built(const RealRoad& Spec) : TheRoad(Spec.Samples())
		{
			C.R = &TheRoad;
			C.Structure = Spec.StructureMask(TheRoad.Count());
		}
		Built(const Built&) = delete;
	};
}

HTS_TEST(Manoeuvre_BodyBoxSitsOnTheAxles)
{
	const VehicleEnvelope E = ClassEnvelope(VehicleClass::RigidTruck);
	Pose P;
	P.P = Vec2(10.0, 5.0);
	P.Heading = 0.0;
	const Obb B = BodyBox(E, P, false);
	// rear bumper RearOverhang behind the rear axle, front bumper Wheelbase + FrontOverhang ahead
	HTS_CHECK_NEAR(B.C.X - B.HalfL, 10.0 - E.RearOverhang, 1e-9);
	HTS_CHECK_NEAR(B.C.X + B.HalfL, 10.0 + E.Wheelbase + E.FrontOverhang, 1e-9);
	HTS_CHECK_NEAR(B.HalfW, E.Width * 0.5, 1e-9);
	HTS_CHECK_NEAR(BodyBox(E, P, true).HalfW, E.MirrorWidth * 0.5, 1e-9);
	HTS_CHECK_NEAR(FrontAxle(E, P).X, 10.0 + E.Wheelbase, 1e-9);
	std::vector<Vec2> O;
	Outline(B, 0.5, O);
	HTS_CHECK(O.size() >= 4u);
	for (const Vec2& Q : O) HTS_CHECK(std::fabs((Q - B.C).Dot(B.Ax)) <= B.HalfL + 1e-9);
}

HTS_TEST(Manoeuvre_BoxOverlapAndDistance)
{
	Obb A, B;
	A.C = Vec2(0.0, 0.0);
	A.HalfL = 2.0;
	A.HalfW = 1.0;
	B = A;
	B.C = Vec2(5.0, 0.0);
	HTS_CHECK(!Overlap(A, B));
	HTS_CHECK_NEAR(Distance(A, B), 1.0, 1e-9);
	B.C = Vec2(3.5, 0.0);
	HTS_CHECK(Overlap(A, B));
	HTS_CHECK_NEAR(Distance(A, B), 0.0, 1e-9);
	// side by side, 0.4 m apart
	B.C = Vec2(0.0, 2.4);
	HTS_CHECK_NEAR(Distance(A, B), 0.4, 1e-9);
	// rotated 45 degrees, corner towards A
	B.C = Vec2(4.0, 0.0);
	B.Ax = Vec2(1.0, 1.0).Normalized();
	B.HalfL = 1.0;
	B.HalfW = 1.0;
	HTS_CHECK_NEAR(Distance(A, B), 2.0 - std::sqrt(2.0), 1e-6);
}

HTS_TEST(Manoeuvre_CorridorCountsBaysButNeverVerges)
{
	RealRoad Spec = StraightRoad(120.0, 3.5);
	Spec.Bays = { Bay{ 40.0, 70.0, -1, 3.75, 0.0 } }; // no taper: the edges are exact
	RoadSamples Smp = Spec.Samples();
	Smp.VergeLeft.assign(Smp.Points.size(), 2.0);
	Smp.VergeRight.assign(Smp.Points.size(), 2.0);
	Road R(Smp);
	Corridor C;
	C.R = &R;
	HTS_CHECK_NEAR(C.Width(20.0), 3.5, 1e-9);
	HTS_CHECK_NEAR(C.LeftLimit(55.0), 1.75 + 3.75, 1e-9);
	HTS_CHECK_NEAR(C.RightLimit(55.0), 1.75, 1e-9);
	double S = 0.0;
	HTS_CHECK(C.Inside(R.Pos(20.0, -1.6).XY(), 20.0, S) > 0.0);
	HTS_CHECK(C.Inside(R.Pos(20.0, -1.9).XY(), 20.0, S) < 0.0); // on the verge: outside
	HTS_CHECK(C.Inside(R.Pos(55.0, -5.0).XY(), 55.0, S) > 0.0);  // in the bay
}

HTS_TEST(Manoeuvre_ProjectionStaysOnTheRightLegOfAHairpin)
{
	Built B(HairpinRoad(10.0, 6.5));
	const double L = B.TheRoad.Length();
	for (double S = 5.0; S < L - 5.0; S += 3.0)
	{
		const Vec2 P = B.TheRoad.Pos(S, 1.0).XY();
		double Os = 0.0, Od = 0.0;
		HTS_REQUIRE(B.C.Project(P, S + 2.0, 15.0, Os, Od));
		HTS_CHECK_NEAR(Os, S, 0.15);
		HTS_CHECK_NEAR(Od, 1.0, 0.15);
	}
}

HTS_TEST(Manoeuvre_FrontAxleFollowsTheLineSoTheBandMatchesSweptOnArc)
{
	for (VehicleClass Cls : { VehicleClass::Car, VehicleClass::Bus, VehicleClass::RigidTruck })
	{
		const VehicleEnvelope E = ClassEnvelope(Cls);
		const double Radius = 15.0;
		RealRoad Spec;
		Spec.Pieces = { Piece{ 60.0, 0.0, true }, Piece{ 1.5 * Pi * Radius, Radius, true }, Piece{ 30.0, 0.0, true } };
		Spec.Width = [](double) { return 12.0; };
		Built B(Spec);
		KinematicBody K;
		K.Env = &E;
		K.Rear = PoseOnRoad(B.C, E, 15.0, 0.0, 1);
		K.V = 3.0;
		// circle centre: the arc starts at s 60 heading east turning right (y south), so the centre is (60, Radius)
		const Vec2 Centre(60.0, Radius);
		double Lo = Unlimited, Hi = 0.0, MaxErr = 0.0;
		double SHint = 15.0;
		std::vector<Vec2> O;
		for (int I = 0; I < 4000; ++I)
		{
			const double Steer = SteerForward(B.C, K, 1, 0.0, SHint);
			K.Step(0.02, 3.0, Steer, 0.0, 0.8);
			SHint = BodyS(B.C, E, K.Rear, SHint);
			double Fs = 0.0, Fd = 0.0;
			B.C.Project(K.FrontAxlePos(), SHint + E.Wheelbase, 20.0, Fs, Fd);
			// steady part of the arc: well past the entry transient, before the exit
			if (Fs > 60.0 + 0.6 * Pi * Radius && Fs < 60.0 + 1.3 * Pi * Radius)
			{
				MaxErr = Max(MaxErr, std::fabs(Fd));
				O.clear();
				Outline(K.Box(false), 0.05, O);
				for (const Vec2& Q : O)
				{
					const double Rad = (Q - Centre).Length();
					Lo = Min(Lo, Rad);
					Hi = Max(Hi, Rad);
				}
			}
		}
		const SweptBand Band = SweptOnArc(E, Radius);
		HTS_CHECK_MSG(MaxErr < 0.15, std::string(ToString(Cls)) + " tracking error " + Show(MaxErr));
		HTS_CHECK_MSG(std::fabs((Radius - Lo) - Band.Inner) < 0.2, std::string(ToString(Cls)) + " inner " + Show(Radius - Lo) + " vs " + Show(Band.Inner));
		HTS_CHECK_MSG(std::fabs((Hi - Radius) - Band.Outer) < 0.2, std::string(ToString(Cls)) + " outer " + Show(Hi - Radius) + " vs " + Show(Band.Outer));
	}
}

HTS_TEST(Manoeuvre_BodyPhysicsRespectsPowerAndBrakes)
{
	VehicleEnvelope E = ClassEnvelope(VehicleClass::RigidTruck);
	E.Load = 1.0;
	KinematicBody K;
	K.Env = &E;
	for (int I = 0; I < 6000; ++I) K.Step(0.02, 30.0, 0.0, 0.10, 0.8);
	HTS_CHECK(K.V <= ClimbSpeed(E, 0.10, 0.8) + 1e-6);
	HTS_CHECK(K.V > 0.9 * ClimbSpeed(E, 0.10, 0.8));
	// braking from 15 m/s on a 7 % descent decelerates no faster than the physics allow
	K.V = 15.0;
	const double V0 = K.V;
	K.Step(0.1, 0.0, 0.0, -0.07, 0.8);
	HTS_CHECK((V0 - K.V) / 0.1 <= BrakingDecel(E, -0.07, 0.8) + 1e-6);
	// steering is rate-limited and capped at the lock
	K.V = 2.0;
	K.Steer = 0.0;
	K.Step(0.1, 2.0, 1.5, 0.0, 0.8);
	HTS_CHECK_NEAR(K.Steer, DegToRad(E.SteerRateDegS) * 0.1, 1e-9);
	for (int I = 0; I < 200; ++I) K.Step(0.1, 2.0, 1.5, 0.0, 0.8);
	HTS_CHECK_NEAR(K.Steer, K.MaxSteer(), 1e-9);
}

HTS_TEST(Manoeuvre_ReverseOnAStraightIsFeasibleAndMeasured)
{
	Built B(StraightRoad(200.0, 3.5));
	ReverseRequest Q;
	Q.Env = ClassEnvelope(VehicleClass::RigidTruck);
	Q.Dir = 1;
	Q.Start = PoseOnRoad(B.C, Q.Env, 120.0, 0.0, 1);
	Q.TargetS = 80.0;
	Q.TargetD = 0.0;
	const ReverseResult R = PlanReverse(B.C, Q);
	HTS_CHECK_MSG(R.bFeasible, R.Reason);
	HTS_CHECK_NEAR(R.Distance, 40.0, 0.5);
	HTS_CHECK_NEAR(BodyS(B.C, Q.Env, R.End, 80.0), 80.0, 0.5);
	// a 3.5 m lane, a 2.81 m truck in the middle: 0.345 m each side minus the 0.15 m margin
	HTS_CHECK_NEAR(R.MinEdgeMargin, 0.195, 0.05);
	HTS_CHECK(R.Path.size() > 10u);
}

HTS_TEST(Manoeuvre_ReverseStopsForWhatIsBehind)
{
	Built B(StraightRoad(200.0, 3.5));
	ReverseRequest Q;
	Q.Env = ClassEnvelope(VehicleClass::Car);
	Q.Dir = 1;
	Q.Start = PoseOnRoad(B.C, Q.Env, 120.0, 0.0, 1);
	Q.TargetS = 60.0;
	Obb Parked = BodyBox(ClassEnvelope(VehicleClass::Car), PoseOnRoad(B.C, ClassEnvelope(VehicleClass::Car), 90.0, 0.0, 1), true);
	Parked.Owner = 7;
	Q.Obstacles.push_back(Parked);
	const ReverseResult R = PlanReverse(B.C, Q);
	HTS_CHECK(!R.bFeasible);
	HTS_CHECK_MSG(R.Reason.find("obstruction") != std::string::npos, R.Reason);
	HTS_CHECK(R.FailS > 90.0 && R.FailS < 100.0);
}

HTS_TEST(Manoeuvre_ReverseLimitIsAPolicyNotAFudge)
{
	Built B(StraightRoad(400.0, 3.5));
	ReverseRequest Q;
	Q.Env = ClassEnvelope(VehicleClass::Car);
	Q.Dir = 1;
	Q.Start = PoseOnRoad(B.C, Q.Env, 300.0, 0.0, 1);
	Q.TargetS = 100.0;
	Q.MaxDistance = 100.0;
	const ReverseResult R = PlanReverse(B.C, Q);
	HTS_CHECK(!R.bFeasible);
	HTS_CHECK_MSG(R.Reason.find("limit") != std::string::npos, R.Reason);
}

HTS_TEST(Manoeuvre_RigidTruckCannotReverseThroughATightHairpinACarCan)
{
	// a village-road hairpin: centreline radius 10 m, 6.5 m apex width (IRC:73 village road minimum), constant width
	Built B(HairpinRoad(10.0, 6.5));
	const double ArcEnd = 60.0 + Pi * 10.0;
	ReverseRequest Truck;
	Truck.Env = ClassEnvelope(VehicleClass::RigidTruck);
	Truck.Dir = 1;
	Truck.Start = PoseOnRoad(B.C, Truck.Env, ArcEnd + 20.0, -1.4, 1);
	Truck.TargetS = 40.0;
	Truck.TargetD = -1.4;
	const ReverseResult Rt = PlanReverse(B.C, Truck);
	HTS_CHECK_MSG(!Rt.bFeasible, "truck reversed through: " + Rt.Reason);
	HTS_CHECK(Rt.FailS > 55.0 && Rt.FailS < ArcEnd + 25.0);
	ReverseRequest Car = Truck;
	Car.Env = ClassEnvelope(VehicleClass::Car);
	Car.Start = PoseOnRoad(B.C, Car.Env, ArcEnd + 20.0, -1.6, 1);
	Car.TargetD = -1.6;
	const ReverseResult Rc = PlanReverse(B.C, Car);
	HTS_CHECK_MSG(Rc.bFeasible, Rc.Reason);
	HTS_CHECK(Rc.MinEdgeMargin >= 0.0);
}

HTS_TEST(Manoeuvre_AnOverhangingStartIsNoPlanUnlessTheBreakerAllowsIt)
{
	// a rigid truck 6 m into a 14 m bend of a 5.5 m road, off the middle just far enough that its straight box overhangs the edge (an 11 m bus on a 14 m
	// bend, the corridor case). The default refuses (a plan from off the road is no plan); the deadlock breaker lets it back out onto the straight, never
	// worse than it stood for its first body length
	Built B(HairpinRoad(14.0, 5.5));
	ReverseRequest Q;
	Q.Env = ClassEnvelope(VehicleClass::RigidTruck);
	Q.Dir = 1;
	Q.TargetS = 30.0;
	Q.TargetD = 0.0;
	Q.EdgeMargin = 0.0;
	// every offset (both sides, every 5 cm) where the box overhangs: all refused by default; the breaker backs out from some of them (from others the front
	// swings out more than the 5 cm allowance while it backs out: those stay refused, as the rule says)
	int Overhanging = 0, BackedOut = 0;
	std::string Why;
	for (double D = -1.5; D <= 1.5 + 1e-9; D += 0.05)
	{
		Q.Start = PoseOnRoad(B.C, Q.Env, 66.0, D, 1);
		Q.bStartOverhang = false;
		const ReverseResult Off = PlanReverse(B.C, Q);
		if (Off.Reason != "start off the road") continue;
		++Overhanging;
		Q.bStartOverhang = true;
		const ReverseResult On = PlanReverse(B.C, Q);
		if (On.bFeasible && On.MinEdgeMargin < 0.0) ++BackedOut;
		else Why = On.Reason;
	}
	std::printf("    %d overhanging offsets, the breaker backs out from %d (last refusal: %s)\n", Overhanging, BackedOut, Why.c_str());
	HTS_CHECK(Overhanging > 0);
	HTS_CHECK(BackedOut > 0);
	// standing over the edge on a straight, it cannot steer back inside without its front swinging further out: still no plan
	Built S(StraightRoad(200.0, 3.5));
	Q.Start = PoseOnRoad(S.C, Q.Env, 120.0, -0.6, 1);
	Q.TargetS = 80.0;
	const ReverseResult Straight = PlanReverse(S.C, Q);
	HTS_CHECK(!Straight.bFeasible);
	HTS_CHECK_MSG(Straight.Reason.find("edge") != std::string::npos, Straight.Reason);
}

HTS_TEST(Manoeuvre_ABreakerReverseMayBackAwayFromAVehicleItAlreadyTouchesTheGapOf)
{
	// a car with another car's mirror box 0.1 m ahead of it (inside the 0.5 m gap): backing away widens the gap. Refused by default, allowed by the breaker;
	// a vehicle behind it within the gap still stops it either way
	Built B(StraightRoad(200.0, 3.5));
	const VehicleEnvelope Car = ClassEnvelope(VehicleClass::Car);
	ReverseRequest Q;
	Q.Env = Car;
	Q.Dir = 1;
	Q.Start = PoseOnRoad(B.C, Car, 100.0, 0.0, 1);
	Q.TargetS = 70.0;
	Obb Ahead = BodyBox(Car, PoseOnRoad(B.C, Car, 100.0 + Car.Length() + 0.1, 0.0, 1), true);
	Ahead.Owner = 3;
	Q.Obstacles.push_back(Ahead);
	const ReverseResult Off = PlanReverse(B.C, Q);
	HTS_CHECK(!Off.bFeasible);
	HTS_CHECK_MSG(Off.Reason.find("obstruction") != std::string::npos, Off.Reason);
	Q.bStartOverhang = true;
	const ReverseResult On = PlanReverse(B.C, Q);
	HTS_CHECK_MSG(On.bFeasible, On.Reason);
	Obb Behind = BodyBox(Car, PoseOnRoad(B.C, Car, 80.0, 0.0, 1), true);
	Behind.Owner = 4;
	Q.Obstacles.push_back(Behind);
	const ReverseResult Blocked = PlanReverse(B.C, Q);
	HTS_CHECK(!Blocked.bFeasible);
	HTS_CHECK_MSG(Blocked.Reason.find("vehicle 4") != std::string::npos, Blocked.Reason);
}

HTS_TEST(Manoeuvre_ReverseIntoANarrowingFails)
{
	RealRoad Spec = StraightRoad(200.0, 3.5);
	Spec.Width = [](double S) { return S < 60.0 ? 2.7 : 3.5; }; // an old culvert behind
	Built B(Spec);
	ReverseRequest Q;
	Q.Env = ClassEnvelope(VehicleClass::RigidTruck);
	Q.Dir = 1;
	Q.Start = PoseOnRoad(B.C, Q.Env, 120.0, 0.0, 1);
	Q.TargetS = 40.0;
	const ReverseResult R = PlanReverse(B.C, Q);
	HTS_CHECK(!R.bFeasible);
	HTS_CHECK_MSG(R.Reason.find("edge") != std::string::npos, R.Reason);
	HTS_CHECK_NEAR(R.FailS, 60.0, 3.0);
}

HTS_TEST(Manoeuvre_HostileReverseRequestsFailCleanly)
{
	Built B(StraightRoad(200.0, 3.5));
	Rng Rand(HtsTest::G.Seed + 300);
	for (int I = 0; I < 300 * HtsTest::G.Scale; ++I)
	{
		ReverseRequest Q;
		Q.Env = ClassEnvelope(static_cast<VehicleClass>(Rand.RangeInt(0, 8)));
		Q.Dir = Rand.Chance(0.5) ? 1 : -1;
		Q.Start = PoseOnRoad(B.C, Q.Env, Rand.Range(-50.0, 250.0), Rand.Range(-4.0, 4.0), Q.Dir);
		Q.TargetS = Rand.Range(-50.0, 250.0);
		Q.TargetD = Rand.Range(-3.0, 3.0);
		if (Rand.Chance(0.2)) Q.TargetS = std::nan("");
		if (Rand.Chance(0.2)) Q.Start.P.X = std::nan("");
		if (Rand.Chance(0.1)) Q.Env.Wheelbase = -1.0;
		if (Rand.Chance(0.1)) Q.Speed = 0.0;
		if (Rand.Chance(0.1)) Q.Dt = std::nan("");
		const ReverseResult R = PlanReverse(B.C, Q);
		if (R.bFeasible)
		{
			HTS_CHECK(R.MinEdgeMargin >= 0.0);
			HTS_CHECK(IsFinite(R.Distance) && R.Distance <= Q.MaxDistance + 0.5);
		}
		else HTS_CHECK(!R.Reason.empty());
	}
	Corridor Empty;
	ReverseRequest Q;
	HTS_CHECK(!PlanReverse(Empty, Q).bFeasible);
}

HTS_TEST(Manoeuvre_SightIsBlockedByTerrainNotJustTheRoad)
{
	// a right-hand bend of radius 30 m round a rock spur: the spur (a vertical cylinder of radius 24 m at the bend's centre) hides the far leg
	RealRoad Spec;
	Spec.Pieces = { Piece{ 80.0, 0.0, true }, Piece{ Pi * 30.0 * 0.5, 30.0, true }, Piece{ 80.0, 0.0, true } };
	Spec.Width = [](double) { return 3.5; };
	Built B(Spec);
	const Vec2 Spur(80.0, 30.0);
	B.C.LineOfSight = [Spur](const Vec3& A, const Vec3& Q)
	{
		// segment vs cylinder of radius 24 m: blocked if the closest point of the segment is inside it
		const Vec2 Ab = Q.XY() - A.XY();
		const double T = Clamp01((Spur - A.XY()).Dot(Ab) / Max(Ab.LengthSq(), 1e-9));
		return (A.XY() + Ab * T - Spur).Length() > 24.0;
	};
	const double Blind = B.C.Sight(60.0, 1);
	HTS_CHECK_MSG(Blind < 60.0, Show(Blind));
	HTS_CHECK(Blind > 10.0);
	HTS_CHECK(!B.C.CanSee(60.0, -0.9, 1.2, 80.0 + Pi * 15.0 + 30.0, 0.9, 1.0));
	// open country: nothing blocks the view across the bend
	Corridor Open = B.C;
	Open.LineOfSight = [](const Vec3&, const Vec3&) { return true; };
	HTS_CHECK(Open.Sight(60.0, 1) > 140.0); // to the end of the road (207 m)
	HTS_CHECK(Open.CanSee(60.0, -0.9, 1.2, 80.0 + Pi * 15.0 + 30.0, 0.9, 1.0));
}
