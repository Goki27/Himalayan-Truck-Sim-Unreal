#include "HtsTest.h"

#include "HtsMeetingDirector.h"
#include "HtsNegotiation.h"
#include "RealRoads.h"

using namespace Hts;
using namespace HtsTestUtil;
using HtsTest::Show;

namespace
{
	struct NegRig
	{
		Road TheRoad;
		Corridor C;
		explicit NegRig(const RealRoad& Spec) : TheRoad(Spec.Samples())
		{
			C.R = &TheRoad;
			C.Structure = Spec.StructureMask(TheRoad.Count());
		}
		NegRig(const NegRig&) = delete;
	};

	RealRoad Straight(double Len, double Width)
	{
		RealRoad R;
		R.Pieces = { Piece{ Len, 0.0, true } };
		R.Width = [Width](double) { return Width; };
		return R;
	}

	NegAgent MakeAgent(const Corridor& C, int Id, const VehicleEnvelope& E, double S, int Dir, double V, double D = NoValue)
	{
		NegAgent A;
		A.Id = Id;
		A.Env = &E;
		A.Dir = Dir;
		A.S = S;
		A.D = IsNaN(D) ? 0.0 : D;
		A.V = V;
		A.Rear = PoseOnRoad(C, E, S, A.D, Dir);
		return A;
	}
}

HTS_TEST(Negotiation_ClearanceGrowsWithSpeedNeverWithWaiting)
{
	HTS_CHECK_NEAR(PassingClearance(0.0), 0.3, 1e-12);
	HTS_CHECK_NEAR(PassingClearance(2.0), 0.3, 1e-12);
	HTS_CHECK_NEAR(PassingClearance(40.0 / 3.6), 1.0, 1e-12);
	HTS_CHECK_NEAR(PassingClearance(30.0), 1.0, 1e-12);
	for (double C = 0.3; C <= 1.0; C += 0.05) HTS_CHECK_NEAR(PassingClearance(PassingSpeedFor(C)), C, 1e-9);
	HTS_CHECK(PassingSpeedFor(0.29) == 0.0);
	HTS_CHECK(PassingSpeedFor(std::nan("")) == 0.0);
	HTS_CHECK_NEAR(PassingClearance(std::nan("")), 0.3, 1e-12);
}

HTS_TEST(Negotiation_NeedCountsMirrorsOnlyWhereTheyMeet)
{
	NegRig R(Straight(200.0, 3.75));
	Negotiator N;
	const VehicleEnvelope Car = ClassEnvelope(VehicleClass::Car), Truck = ClassEnvelope(VehicleClass::RigidTruck);
	// car + car: both mirrors at the same height
	HTS_CHECK_NEAR(N.NeedAt(R.C, Car, Car, 50.0), 2.0 * Car.MirrorWidth + 0.3 + 0.4, 1e-9);
	// car + truck: the car's mirror meets the truck's body, the truck's mirror passes over the car's roof
	HTS_CHECK_NEAR(N.NeedAt(R.C, Car, Truck, 50.0), Car.MirrorWidth + Truck.Width + 0.3 + 0.4, 1e-9);
	// truck + truck: mirrors at the same height
	HTS_CHECK_NEAR(N.NeedAt(R.C, Truck, Truck, 50.0), 2.0 * Truck.MirrorWidth + 0.7, 1e-9);
	HTS_CHECK(N.StretchMargin(R.C, Car, Car, 10.0, 190.0) < 0.0); // 3.75 m single lane: two cars do not pass
	NegRig W(Straight(200.0, 5.5));
	HTS_CHECK(N.StretchMargin(W.C, Car, Truck, 10.0, 190.0) >= 0.0); // 5.5 m intermediate lane: a car and a truck pass at walking pace
	HTS_CHECK(N.StretchMargin(W.C, Truck, Truck, 10.0, 190.0) < 0.0);
}

HTS_TEST(Negotiation_NeedOnABendUsesTheSweptPath)
{
	RealRoad Spec;
	Spec.Pieces = { Piece{ 50.0, 0.0, true }, Piece{ Pi * 14.0, 14.0, true }, Piece{ 50.0, 0.0, true } };
	Spec.Width = [](double) { return 9.0; };
	NegRig R(Spec);
	Negotiator N;
	const VehicleEnvelope Car = ClassEnvelope(VehicleClass::Car), Truck = ClassEnvelope(VehicleClass::RigidTruck);
	const double Straight = N.NeedAt(R.C, Car, Truck, 20.0), Bend = N.NeedAt(R.C, Car, Truck, 50.0 + Pi * 7.0);
	HTS_CHECK_MSG(Bend > Straight + 1.0, Show(Straight) + " / " + Show(Bend));
	// a bend tighter than the truck's lock: no pass at all
	RealRoad Tight;
	Tight.Pieces = { Piece{ 50.0, 0.0, true }, Piece{ Pi * 7.0, 7.0, true }, Piece{ 50.0, 0.0, true } };
	Tight.Width = [](double) { return 9.0; };
	NegRig T(Tight);
	HTS_CHECK(N.NeedAt(T.C, Car, Truck, 50.0 + Pi * 3.5) == Unlimited);
}

HTS_TEST(Negotiation_SpotsAreRealBaysNeverInventedAndNeverOnABridge)
{
	RealRoad Spec = Straight(300.0, 3.75);
	Spec.Bays = { Bay{ 100.0, 130.0, -1, 3.75 } };
	Spec.S0Structure = 200.0;
	Spec.S1Structure = 230.0;
	Spec.Width = [](double S) { return S >= 200.0 && S <= 230.0 ? 9.0 : 3.75; }; // even a wide bridge deck: no stopping on it
	NegRig R(Spec);
	Negotiator N;
	const VehicleEnvelope Car = ClassEnvelope(VehicleClass::Car), Bus = ClassEnvelope(VehicleClass::Bus), Truck = ClassEnvelope(VehicleClass::RigidTruck);
	HTS_CHECK(N.SpotFits(R.C, Truck, 115.0, 1, Bus));
	HTS_CHECK(!N.SpotFits(R.C, Truck, 60.0, 1, Bus));  // no bay: the 3.75 m lane
	HTS_CHECK(!N.SpotFits(R.C, Truck, 101.0, 1, Bus)); // its tail would stick out of the bay
	HTS_CHECK(!N.SpotFits(R.C, Car, 215.0, 1, Car));   // on the bridge
	HTS_CHECK(!N.SpotFits(R.C, Car, -5.0, 1, Car));
	HTS_CHECK(!N.SpotFits(R.C, Car, std::nan(""), 1, Car));
	// the tuck line goes into the bay for a vehicle facing +1 (the bay is on the road's left)
	HTS_CHECK_NEAR(N.TuckLine(R.C, Car, 115.0, 1), -(1.875 + 3.75 - Car.Width * 0.5 - 0.5), 1e-9); // the refuge margin
	HTS_CHECK_NEAR(N.TuckLine(R.C, Car, 60.0, 1), -(1.875 - Car.Width * 0.5 - 0.2), 1e-9); // no bay: the moving edge margin
	// facing -1 its left is the road's right, where there is no bay
	HTS_CHECK_NEAR(N.TuckLine(R.C, Car, 115.0, -1), 1.875 - Car.Width * 0.5 - 0.2, 1e-9);
}

HTS_TEST(Negotiation_DriveLineKeepsLeftAndStaysOnTheRoad)
{
	Negotiator N;
	const VehicleEnvelope Car = ClassEnvelope(VehicleClass::Car), Truck = ClassEnvelope(VehicleClass::RigidTruck);
	NegRig Two(Straight(200.0, 7.0));
	HTS_CHECK_NEAR(N.DriveLine(Two.C, Car, 50.0, 1), -(3.5 - Car.Width * 0.5 - 0.5), 1e-9);
	HTS_CHECK_NEAR(N.DriveLine(Two.C, Car, 50.0, -1), 3.5 - Car.Width * 0.5 - 0.5, 1e-9);
	NegRig One(Straight(200.0, 3.75));
	const double D = N.DriveLine(One.C, Truck, 50.0, 1);
	HTS_CHECK(std::fabs(D) + Truck.Width * 0.5 <= 1.875 - 0.15 + 1e-9);
	// a block on the left: the car moves out round it
	NegRig Blk(Straight(200.0, 5.5));
	Blk.C.Blocks.push_back(Corridor::Block{ 100.0, 110.0, -1, 2.2 });
	const double Db = N.DriveLine(Blk.C, Car, 95.0, 1);
	HTS_CHECK(Db - Car.Width * 0.5 >= -(2.75 - 2.2) + 0.15 - 1e-9);
}

HTS_TEST(Negotiation_FirstDecisionOnASingleLaneWithABay)
{
	RealRoad Spec = Straight(300.0, 3.75);
	Spec.Bays = { Bay{ 100.0, 130.0, -1, 3.75 } };
	NegRig R(Spec);
	const VehicleEnvelope Car = ClassEnvelope(VehicleClass::Car);
	Negotiator N;
	std::vector<NegAgent> Ag = { MakeAgent(R.C, 1, Car, 60.0, 1, 8.0), MakeAgent(R.C, 2, Car, 200.0, -1, 8.0) };
	N.Step(R.C, Ag, 0.0);
	HTS_REQUIRE(N.CommandFor(1).Meeting != 0);
	HTS_CHECK(N.CommandFor(1).State == NegState::PullIn);
	HTS_CHECK(N.CommandFor(2).State == NegState::Hold);
	HTS_CHECK(N.CommandFor(1).TargetS >= 85.0 && N.CommandFor(1).TargetS <= 145.0); // the bay with its tapers
	// the passer holds short of the bay zone
	HTS_CHECK(N.CommandFor(2).StopAtS >= N.CommandFor(1).TargetS + Car.Length() * 0.5);
	HTS_CHECK(N.Events().size() >= 2u);
}

HTS_TEST(Negotiation_HostileAgentsAreSkipped)
{
	NegRig R(Straight(300.0, 3.75));
	const VehicleEnvelope Car = ClassEnvelope(VehicleClass::Car);
	VehicleEnvelope Broken = Car;
	Broken.Wheelbase = std::nan("");
	Negotiator N;
	std::vector<NegAgent> Ag = { MakeAgent(R.C, 1, Car, 60.0, 1, 8.0), MakeAgent(R.C, 1, Car, 80.0, 1, 8.0), MakeAgent(R.C, 3, Broken, 90.0, 1, 8.0) };
	Ag.push_back(MakeAgent(R.C, 4, Car, 150.0, -1, 8.0));
	Ag.back().S = std::nan("");
	NegAgent NoEnv;
	NoEnv.Id = 5;
	Ag.push_back(NoEnv);
	NegAgent BadDir = MakeAgent(R.C, 6, Car, 150.0, -1, 8.0);
	BadDir.Dir = 0;
	Ag.push_back(BadDir);
	N.Step(R.C, Ag, 0.0);
	HTS_CHECK_EQ(N.Skipped(), 5);
	Corridor Empty;
	N.Step(Empty, Ag, 1.0); // no road: nothing happens, nothing crashes
}

HTS_TEST(Negotiation_APlayerParkedWithRoomBesideHimIsTheRefuge)
{
	// Phase 3 (30 Oct 2026, Player_TheHairpinRuleStillLetsTrafficPassWhereThereIsRoom): the AI never commands the player, but a player who stands where the
	// other side fits past him has made the room already. Before this, a car met a truck parked in its lane on a 10 m hairpin of a 7 m road (where the
	// two do not pass moving: the truck's swept band) and pulled into a refuge to wait there for a truck that was not coming
	RealRoad Spec;
	Spec.Pieces = { Piece{ 100.0, 0.0, true }, Piece{ Pi * 10.0, 10.0, true }, Piece{ 100.0, 0.0, true } };
	Spec.Width = [](double) { return 7.0; };
	NegRig R(Spec);
	const VehicleEnvelope Car = ClassEnvelope(VehicleClass::Car), Truck = ClassEnvelope(VehicleClass::RigidTruck);
	const double Mid = 100.0 + Pi * 5.0;
	const auto Run = [&](double PlayerV, double PlayerD)
	{
		Negotiator N;
		std::vector<NegAgent> Ag = { MakeAgent(R.C, 1, Truck, Mid, 1, PlayerV, PlayerD), MakeAgent(R.C, 2, Car, Mid + 30.0, -1, 4.0) };
		Ag[0].bPlayer = true;
		N.Step(R.C, Ag, 0.0);
		N.Step(R.C, Ag, 0.1); // the decision, then the passer is let through (the standing player is already where he stays)
		return N.CommandFor(2).State;
	};
	// parked in his own lane: the car passes him
	HTS_CHECK_MSG(Run(0.0, -1.75) == NegState::Pass, ToString(Run(0.0, -1.75)));
	// still driving through the hairpin: he is not a refuge, the car makes room
	HTS_CHECK_MSG(Run(5.0, -1.75) != NegState::Pass && Run(5.0, -1.75) != NegState::Drive, ToString(Run(5.0, -1.75)));
	// parked across the middle of the road: no room beside him, the car does not try
	HTS_CHECK_MSG(Run(0.0, 0.0) != NegState::Pass && Run(0.0, 0.0) != NegState::Drive, ToString(Run(0.0, 0.0)));
}

HTS_TEST(Negotiation_AStandingTruckOverTheEdgeLeavesBodyRoomToCarsNotToAnSUV)
{
	// the producer's spot, 1 Nov 2026: the player's 9.8 x 2.6 m truck stands with 0.965 m of its body past the hill-side edge of a 3.75 m carriageway
	// (d +1.54, facing -1, the drop on its own left). A passing car's body fits between the truck's body and the far edge with 0.3 m to the truck; its
	// mirrors may hang over the edge (the catalogue's widest mirror overhang is 0.2 m a side). An SUV's body does not fit: it must wait.
	NegRig R(Straight(250.0, 3.75));
	const VehicleEnvelope Truck = EnvelopeFromSize(9.8, 2.6, true, false);
	const VehicleEnvelope Car = ClassEnvelope(VehicleClass::Car);
	const VehicleEnvelope Rickshaw = ClassEnvelope(VehicleClass::ThreeWheeler);
	const VehicleEnvelope Suv = ClassEnvelope(VehicleClass::Suv);
	const NegAgent Y = MakeAgent(R.C, 1, Truck, 120.0, -1, 0.0, 1.54);
	Negotiator N;
	HTS_CHECK_NEAR(N.RoomLeft(R.C, Y, Car), 0.025, 1e-9);
	HTS_CHECK_NEAR(N.RoomLeft(R.C, Y, Rickshaw), 0.315, 1e-9);
	HTS_CHECK_MSG(N.RoomLeft(R.C, Y, Suv) < 0.0, Show(N.RoomLeft(R.C, Y, Suv)));
	// a truck that is still moving is not a place to squeeze past: the mirror-to-mirror rule is unchanged
	const NegAgent Moving = MakeAgent(R.C, 2, Truck, 120.0, -1, 3.0, 1.54);
	HTS_CHECK_MSG(N.RoomLeft(R.C, Moving, Car) < 0.0, Show(N.RoomLeft(R.C, Moving, Car)));
}

HTS_TEST(Negotiation_AStandingSqueezeStillKeepsTheMirrorsApart)
{
	NegRig R(Straight(250.0, 3.75));
	VehicleEnvelope Wide = ClassEnvelope(VehicleClass::Car);
	Wide.MirrorWidth = 2.60; // the body would fit, the mirrors would not
	const NegAgent Y = MakeAgent(R.C, 1, EnvelopeFromSize(9.8, 2.6, true, false), 120.0, -1, 0.0, 1.54);
	Negotiator N;
	HTS_CHECK_MSG(N.RoomLeft(R.C, Y, Wide) < 0.0, Show(N.RoomLeft(R.C, Y, Wide)));
}
