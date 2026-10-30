#include "HtsTest.h"

#include "MeetingFuzz.h"

#include <chrono>

// The director is fed by the engine every tick; whatever arrives, it must neither crash nor hang nor hand out plans that make no sense.

using namespace Hts;
using namespace HtsTestUtil;
using HtsTest::Show;

namespace
{
	/** A plan is sane when its numbers mean something: roles known, caps not negative, targets on the road where a role needs them. */
	bool PlanIsSane(const Plan& P, double RoadLength, std::string& Why)
	{
		if (static_cast<int>(P.Role) < 0 || static_cast<int>(P.Role) > static_cast<int>(BrainRole::Respawn)) { Why = "unknown role"; return false; }
		if (IsNaN(P.SpeedCap) || P.SpeedCap < 0.0) { Why = "speed cap"; return false; }
		if (P.Stage < 0 || P.Stage > 5) { Why = "stage"; return false; }
		if (P.Role != BrainRole::None && P.Meeting <= 0) { Why = "a plan of a meeting without a meeting id"; return false; }
		if (!IsNaN(P.DTarget) && (!IsFinite(P.DTarget) || std::fabs(P.DTarget) > 60.0)) { Why = "sideways line out of range"; return false; }
		if (!IsNaN(P.StopAtS) && !IsFinite(P.StopAtS)) { Why = "stop line"; return false; }
		if (P.Role == BrainRole::PullAhead || P.Role == BrainRole::Reverse)
			if (!IsFinite(P.TargetS) || P.TargetS < -1.0 || P.TargetS > RoadLength + 1.0) { Why = "target off the road"; return false; }
		if (P.Role == BrainRole::PlayerReverse && !IsNaN(P.TargetS) && (!IsFinite(P.TargetS) || P.TargetS < -1.0 || P.TargetS > RoadLength + 1.0)) { Why = "player target off the road"; return false; }
		if (P.Role == BrainRole::Hold && IsNaN(P.StopAtS) && P.SpeedCap > 0.0 && P.Why.find("wait") == std::string::npos)
		{
			// a Hold plan stops at a line (followers of a held lead are Wait plans instead)
			Why = "hold without a stop line";
			return false;
		}
		return true;
	}

	MeetingDirector::PlacesFn PlacesOf(Sim& W)
	{
		return [&W](int RoadId) { return W.PlacesOf(RoadId); };
	}
}

HTS_TEST(MeetingRobust_EmptyAndSingleParticipants)
{
	auto W = Narrow({ { 150.0, 180.0, 3.0 } });
	MeetingDirector D;
	D.Step({}, PlacesOf(*W), 0.0);
	HTS_CHECK(D.Meetings().empty() && D.Plans().empty());
	D.Step({ Car(1, 100.0, +1) }, PlacesOf(*W), 0.1);
	HTS_CHECK(D.Meetings().empty());
	HTS_CHECK(D.PlanFor(1).Role == BrainRole::None);
	HTS_CHECK(D.PlanFor(12345).Role == BrainRole::None); // unknown id
	// no places function at all
	D.Step({ Car(1, 100.0, +1), Car(2, 200.0, -1) }, MeetingDirector::PlacesFn(), 0.2);
	HTS_CHECK(D.Meetings().empty());
	// a places function that knows no road
	D.Step({ Car(1, 100.0, +1), Car(2, 200.0, -1) }, [](int) { return static_cast<const PassingPlaces*>(nullptr); }, 0.3);
	HTS_CHECK(D.Meetings().empty());
	// two vehicles of the same direction never meet
	D.Step({ Car(1, 100.0, +1), Car(2, 110.0, +1) }, PlacesOf(*W), 0.4);
	HTS_CHECK(D.Meetings().empty());
	D.Step({ Car(1, 100.0, -1), Car(2, 110.0, -1) }, PlacesOf(*W), 0.5);
	HTS_CHECK(D.Meetings().empty());
	// vehicles on no road are ignored
	Participant Off = Car(3, 105.0, -1);
	Off.Road = -1;
	D.Step({ Car(1, 100.0, +1), Off }, PlacesOf(*W), 0.6);
	HTS_CHECK(D.Meetings().empty());
	HTS_CHECK_EQ(D.SkippedLastStep(), 0); // road -1 is "not on a road", not a bad number
}

HTS_TEST(MeetingRobust_InsaneParticipantsAreSkippedAndCounted)
{
	auto W = Narrow({ { 150.0, 180.0, 3.0 } });
	MeetingDirector D;
	std::vector<Participant> L = { Car(1, 100.0, +1), Car(2, 200.0, -1) };
	Participant NanS = Car(3, 150.0, -1), InfV = Car(4, 150.0, -1), NoDir = Car(5, 150.0, -1), BadDir = Car(6, 150.0, -1), NegLen = Car(7, 150.0, -1), Huge = Car(8, 1.0e9, -1), Dup = Car(1, 120.0, -1);
	NanS.S = NoValue;
	InfV.V = std::numeric_limits<double>::infinity();
	NoDir.Dir = 0;
	BadDir.Dir = 2;
	NegLen.HalfLen = -1.0;
	Huge.HalfWidth = 1.0e6;
	L.push_back(NanS);
	L.push_back(InfV);
	L.push_back(NoDir);
	L.push_back(BadDir);
	L.push_back(NegLen);
	L.push_back(Huge);
	L.push_back(Dup); // the same id as the first vehicle
	D.Step(L, PlacesOf(*W), 0.0);
	HTS_CHECK_EQ(D.SkippedLastStep(), 7);
	HTS_CHECK_EQ(D.Meetings().size(), size_t(1)); // the valid pair still meets
	HTS_CHECK(D.PlanFor(1).Role != BrainRole::None && D.PlanFor(2).Role != BrainRole::None);
	for (int Id : { 3, 4, 5, 6, 7, 8 }) HTS_CHECK_MSG(D.PlanFor(Id).Role == BrainRole::None, "id " + std::to_string(Id));
	// all of them insane: nothing happens
	D.Step({ NanS, InfV, NoDir, BadDir, NegLen, Huge }, PlacesOf(*W), 0.1);
	HTS_CHECK(D.Meetings().empty());
	HTS_CHECK_EQ(D.SkippedLastStep(), 6);
}

HTS_TEST(MeetingRobust_PlacesVanishAndReturn)
{
	auto W = Narrow({ { 150.0, 180.0, 3.0 } });
	MeetingDirector D;
	const std::vector<Participant> L = { Car(1, 100.0, +1), Car(2, 200.0, -1) };
	D.Step(L, PlacesOf(*W), 0.0);
	HTS_REQUIRE(D.Meetings().size() == 1);
	const int FirstId = D.Meetings()[0].Id;
	D.Step(L, [](int) { return static_cast<const PassingPlaces*>(nullptr); }, 0.1); // the road streamed out
	HTS_CHECK(D.Meetings().empty());
	HTS_CHECK(D.Plans().empty());
	D.Step(L, PlacesOf(*W), 0.2);
	HTS_REQUIRE(D.Meetings().size() == 1);
	HTS_CHECK(D.Meetings()[0].Id != FirstId); // a new meeting, not the old one
	HTS_CHECK_EQ(D.Resolved(), 0);
}

HTS_TEST(MeetingRobust_ParticipantVanishingEndsTheMeeting)
{
	auto W = Narrow({ { 150.0, 180.0, 3.0 } });
	MeetingDirector D;
	std::vector<Participant> L = { Car(1, 100.0, +1), Car(2, 200.0, -1), Car(3, 90.0, +1) };
	D.Step(L, PlacesOf(*W), 0.0);
	HTS_REQUIRE(D.Meetings().size() == 1);
	HTS_CHECK_EQ(D.Meetings()[0].ColA.size(), size_t(2));
	// a follower disappears (despawned): the meeting goes on without it
	L.pop_back();
	D.Step(L, PlacesOf(*W), 0.1);
	HTS_REQUIRE(D.Meetings().size() == 1);
	HTS_CHECK_EQ(D.Meetings()[0].ColA.size(), size_t(1));
	// a lead disappears: the meeting is dropped without counting as resolved
	L.erase(L.begin() + 1); // vehicle 2
	D.Step(L, PlacesOf(*W), 0.2);
	HTS_CHECK(D.Meetings().empty());
	HTS_CHECK_EQ(D.Resolved(), 0);
	// a vehicle that moves to another road leaves its meeting too
	std::vector<Participant> M2 = { Car(1, 100.0, +1), Car(2, 200.0, -1) };
	W->AddRoad(MakeRoad(800.0, 1.6, 0.06));
	D.Step(M2, PlacesOf(*W), 0.3);
	HTS_REQUIRE(D.Meetings().size() == 1);
	M2[1].Road = 1;
	D.Step(M2, PlacesOf(*W), 0.4);
	HTS_CHECK(D.Meetings().empty());
}

HTS_TEST(MeetingRobust_ALeadThatLeavesIsReplacedByTheNextOfItsColumn)
{
	// found by the whole-brain fuzz: the lead of the downhill line left the road while the rest of its line had not yet passed the parked cars;
	// the meeting was dropped and the next bus drove into them. The meeting must go on with the vehicles that are still there.
	auto W = Narrow({ { 150.0, 180.0, 3.0 } });
	MeetingDirector D;
	std::vector<Participant> L = { Car(1, 100.0, +1), Car(2, 80.0, +1), Car(3, 200.0, -1), Car(4, 215.0, -1), Car(5, 232.0, -1) };
	D.Step(L, PlacesOf(*W), 0.0);
	HTS_REQUIRE(D.Meetings().size() == 1);
	HTS_CHECK_EQ(D.Meetings()[0].LeadB, 3);
	HTS_CHECK_EQ(D.Meetings()[0].ColB.size(), size_t(3));
	const int MeetingId = D.Meetings()[0].Id;
	L.erase(L.begin() + 2); // vehicle 3 is gone
	D.Step(L, PlacesOf(*W), 0.1);
	HTS_REQUIRE(D.Meetings().size() == 1);
	HTS_CHECK_EQ(D.Meetings()[0].Id, MeetingId); // the same meeting, not a new one
	HTS_CHECK_EQ(D.Meetings()[0].LeadB, 4);
	HTS_CHECK_EQ(D.Meetings()[0].ColB.size(), size_t(2));
	for (int Id : { 1, 2, 4, 5 }) HTS_CHECK_MSG(D.PlanFor(Id).Role != BrainRole::None, "vehicle " + std::to_string(Id) + " has no plan");
	// the lead of the uphill line goes too: the second car takes over
	L.erase(L.begin()); // vehicle 1
	D.Step(L, PlacesOf(*W), 0.2);
	HTS_REQUIRE(D.Meetings().size() == 1);
	HTS_CHECK_EQ(D.Meetings()[0].LeadA, 2);
	// with nobody left on one side there is nobody to meet
	D.Step({ Car(2, 80.0, +1) }, PlacesOf(*W), 0.3);
	HTS_CHECK(D.Meetings().empty());
	HTS_CHECK_EQ(D.Resolved(), 0);
}

HTS_TEST(MeetingRobust_VehiclesBeyondTheEndsOfTheRoad)
{
	auto W = Narrow({ { 150.0, 180.0, 3.0 } });
	MeetingDirector D;
	for (double S : { -500.0, -1.0, 0.0, 799.0, 800.0, 801.0, 5000.0 })
	{
		std::vector<Participant> L = { Car(1, S, +1), Car(2, S + 60.0, -1) };
		D.Step(L, PlacesOf(*W), 0.0);
		for (const auto& KV : D.Plans())
		{
			std::string Why;
			HTS_CHECK_MSG(PlanIsSane(KV.second, 800.0, Why), "s " + Show(S) + ": " + Why);
		}
		D.Step({}, PlacesOf(*W), 0.1);
	}
}

HTS_TEST(MeetingRobust_ZeroSizedAndNegativeLaneVehicles)
{
	auto W = Narrow({ { 150.0, 180.0, 3.0 } });
	MeetingDirector D;
	Participant A = Car(1, 100.0, +1), B = Car(2, 130.0, -1);
	A.HalfLen = A.HalfWidth = 0.0;
	B.HalfLen = B.HalfWidth = 0.0;
	D.Step({ A, B }, PlacesOf(*W), 0.0);
	for (const auto& KV : D.Plans())
	{
		std::string Why;
		HTS_CHECK_MSG(PlanIsSane(KV.second, 800.0, Why), Why);
	}
	// both on the same spot
	A.S = B.S = 400.0;
	D.Step({ A, B }, PlacesOf(*W), 0.1);
	for (const auto& KV : D.Plans())
	{
		std::string Why;
		HTS_CHECK_MSG(PlanIsSane(KV.second, 800.0, Why), Why);
	}
}

HTS_TEST(MeetingRobust_AbsurdParametersNeverHangOrCrash)
{
	struct Variant
	{
		const char* Name;
		void (*Apply)(MeetingParams&);
	};
	const Variant Variants[] = {
		// Phase 3 port: the same absurd settings, on the negotiation's parameters (the old director's were retired with its escalation ladder)
		{ "horizon zero", [](MeetingParams& P) { P.Negotiation.Horizon = 0.0; P.Negotiation.ReserveHorizon = 0.0; } },
		{ "horizon huge", [](MeetingParams& P) { P.Negotiation.Horizon = 1.0e9; P.Negotiation.ReserveHorizon = 1.0e9; } },
		{ "column gaps negative", [](MeetingParams& P) { P.Negotiation.ColumnGap = -5.0; P.Negotiation.SpotGap = -5.0; } },
		{ "timeouts all zero", [](MeetingParams& P) { P.Negotiation.ProgressTimeout = 0.0; P.Negotiation.BlockedRecheck = 0.0; P.Negotiation.MaxReplans = 0; } },
		{ "reaction zero", [](MeetingParams& P) { P.Negotiation.AlertReaction = 0.0; } },
		{ "time ratio negative", [](MeetingParams& P) { P.Negotiation.TimeRatio = -1.0; } },
		{ "hold gap zero", [](MeetingParams& P) { P.Negotiation.HoldGap = 0.0; } },
		{ "margins huge", [](MeetingParams& P) { P.Negotiation.EdgeMargin = 50.0; P.Negotiation.RefugeEdgeMargin = 50.0; } },
		{ "max reverse zero", [](MeetingParams& P) { P.Negotiation.MaxReverseCar = 0.0; P.Negotiation.MaxReverseHeavy = 0.0; P.Negotiation.MaxReverseRecover = 0.0; } },
		{ "max reverse huge", [](MeetingParams& P) { P.Negotiation.MaxReverseCar = 1.0e7; P.Negotiation.MaxReverseHeavy = 1.0e7; P.Negotiation.MaxReverseRecover = 1.0e7; } },
		{ "grip and grade zero", [](MeetingParams& P) { P.Mu = 0.0; P.Negotiation.FlatGrade = 0.0; } },
		{ "explain off", [](MeetingParams& P) { P.bExplain = false; } },
	};
	for (const Variant& V : Variants)
	{
		for (int Seed = 1; Seed <= 4; ++Seed)
		{
			FuzzScenario Sc = MakeFuzzRun(Seed, 500);
			if (!Sc.World) continue;
			V.Apply(Sc.World->Dir.Params);
			const auto T0 = std::chrono::steady_clock::now();
			Sc.World->Run(120.0);
			const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
#ifdef __SANITIZE_ADDRESS__
			const double LimitMs = 200000.0; // the address sanitizer runs about ten times slower: the bound is for a hang, not for its speed
#else
			const double LimitMs = 20000.0;
#endif
			HTS_CHECK_MSG(Ms < LimitMs, std::string(V.Name) + " took " + Show(Ms) + " ms");
			for (const auto& KV : Sc.World->Dir.Plans())
			{
				std::string Why;
				// the numbers of a plan may be strange with strange parameters, but never NaN where a number is promised
				HTS_CHECK_MSG(!IsNaN(KV.second.SpeedCap) && KV.second.SpeedCap >= 0.0, std::string(V.Name) + ": speed cap");
			}
		}
	}
}

HTS_TEST(MeetingRobust_ExplainFlagChangesTextOnly)
{
	for (int Seed = 1; Seed <= 12; ++Seed)
	{
		FuzzScenario A = MakeFuzzRun(Seed, 600), B = MakeFuzzRun(Seed, 600);
		if (!A.World || !B.World) continue;
		B.World->Dir.Params.bExplain = false;
		for (int Step = 0; Step < 1500; ++Step)
		{
			A.World->Step(0.1);
			B.World->Step(0.1);
			for (const Participant& P : A.World->Ps)
			{
				const Plan Pa = A.World->PlanOf(P.Id), Pb = B.World->PlanOf(P.Id);
				if (Pa.Role != Pb.Role || Pa.Stage != Pb.Stage || Pa.bHonk != Pb.bHonk || !(Pa.TargetS == Pb.TargetS || (IsNaN(Pa.TargetS) && IsNaN(Pb.TargetS))) ||
					!(Pa.DTarget == Pb.DTarget || (IsNaN(Pa.DTarget) && IsNaN(Pb.DTarget))) || !(Pa.SpeedCap == Pb.SpeedCap))
				{
					HTS_FAIL("seed " + std::to_string(Seed) + " step " + std::to_string(Step) + ": the flag changed a decision");
					return;
				}
				HTS_REQUIRE(Pb.Why.empty());
			}
		}
	}
}

HTS_TEST(MeetingRobust_OrderOfTheListChangesNothing)
{
	// Two directors with the same history see the same world, one with the list in its natural order, the other shuffled each tick:
	// every plan must agree, tick after tick (the director sorts by position itself).
	for (int Seed = 1; Seed <= 8; ++Seed)
	{
		FuzzScenario Sc = MakeFuzzRun(Seed, 800);
		if (!Sc.World) continue;
		MeetingDirector D1, D2;
		Rng Shuffle(Seed * 31 + 5);
		for (int Tick = 0; Tick < 600; ++Tick)
		{
			Sc.World->Step(0.1);
			std::vector<Participant> Mixed = Sc.World->Ps;
			for (size_t I = Mixed.size(); I > 1; --I) std::swap(Mixed[I - 1], Mixed[static_cast<size_t>(Shuffle.RangeInt(0, static_cast<int>(I) - 1))]);
			D1.Step(Sc.World->Ps, [&](int R) { return Sc.World->PlacesOf(R); }, Sc.World->Time);
			D2.Step(Mixed, [&](int R) { return Sc.World->PlacesOf(R); }, Sc.World->Time);
			for (const Participant& P : Sc.World->Ps)
			{
				const Plan A = D1.PlanFor(P.Id), B = D2.PlanFor(P.Id);
				if (A.Role != B.Role || A.Stage != B.Stage || !(A.SpeedCap == B.SpeedCap) || !(A.DTarget == B.DTarget || (IsNaN(A.DTarget) && IsNaN(B.DTarget))) ||
					!(A.TargetS == B.TargetS || (IsNaN(A.TargetS) && IsNaN(B.TargetS))))
				{
					HTS_FAIL("seed " + std::to_string(Seed) + " tick " + std::to_string(Tick) + ": the order of the list changed the plan of #" + std::to_string(P.Id));
					return;
				}
			}
		}
	}
}

HTS_TEST(MeetingRobust_SameInputSameOutputTwice)
{
	// determinism: two identical runs of the same scenario give the same meeting history
	for (int Seed = 1; Seed <= 6; ++Seed)
	{
		FuzzScenario A = MakeFuzzRun(Seed, 810), B = MakeFuzzRun(Seed, 810);
		if (!A.World || !B.World) continue;
		for (int Tick = 0; Tick < 1500; ++Tick)
		{
			A.World->Step(0.1);
			B.World->Step(0.1);
		}
		HTS_CHECK_EQ(A.World->Dir.Resolved(), B.World->Dir.Resolved());
		HTS_CHECK_EQ(A.World->Dir.Swaps(), B.World->Dir.Swaps());
		HTS_CHECK_EQ(A.World->Ps.size(), B.World->Ps.size());
		for (size_t I = 0; I < A.World->Ps.size(); ++I) HTS_CHECK(A.World->Ps[I].S == B.World->Ps[I].S && A.World->Ps[I].D == B.World->Ps[I].D);
	}
}

HTS_TEST(MeetingRobust_PlansStaySaneInEveryTickOfRandomMeetings)
{
	const int Runs = 40 * HtsTest::G.Scale;
	int Checked = 0;
	for (int Run = 0; Run < Runs; ++Run)
	{
		FuzzScenario Sc = MakeFuzzRun(Run, 900);
		if (!Sc.World) continue;
		Sim& W = *Sc.World;
		const double Length = W.Main().TheRoad.Length();
		for (int Step = 0; Step < 2500; ++Step)
		{
			W.Step(0.1);
			for (const auto& KV : W.Dir.Plans())
			{
				std::string Why;
				++Checked;
				if (!PlanIsSane(KV.second, Length, Why))
				{
					HTS_FAIL(Sc.Description + "\n  step " + std::to_string(Step) + ", vehicle #" + std::to_string(KV.first) + ": " + Why);
					return;
				}
				// a plan always belongs to a meeting that is listed
				bool bListed = KV.second.Meeting == 0;
				for (const MeetingDirector::Meeting& M : W.Dir.Meetings())
					if (M.Id == KV.second.Meeting) bListed = true;
				if (!bListed && KV.second.Role != BrainRole::Respawn)
				{
					HTS_FAIL(Sc.Description + "\n  step " + std::to_string(Step) + ": a plan names a meeting that is not running");
					return;
				}
			}
			// every meeting member is a real participant of the road
			for (const MeetingDirector::Meeting& M : W.Dir.Meetings())
				for (int Id : M.ColA)
					if (!W.Has(Id) && W.Dir.PlanFor(Id).Role != BrainRole::Respawn) HTS_REQUIRE(false);
		}
	}
	HTS_CHECK(Checked > 1000);
}

HTS_TEST(MeetingRobust_ManyVehiclesOnOneRoadStayFast)
{
	// 300 vehicles on an 8 km road: columns, queues, many meetings at once
	auto W = std::make_unique<Sim>(MakeRoad(8000.0, 1.7, 0.03, Bays({ { 500.0, 540.0, 3.0 }, { 1500.0, 1540.0, 3.0 }, { 2500.0, 2540.0, 3.0 }, { 3500.0, 3540.0, 3.0 }, { 4500.0, 4540.0, 3.0 } })));
	Rng Rn(HtsTest::G.Seed + 40);
	for (int I = 0; I < 300; ++I)
	{
		const int Kind = Rn.RangeInt(0, 3);
		const int Dir = Rn.Chance(0.5) ? 1 : -1;
		const double S = 30.0 + 26.0 * I + Rn.Range(0.0, 10.0);
		W->Ps.push_back(Kind == 0 ? Car(I + 1, S, Dir) : Kind == 1 ? Truck(I + 1, S, Dir) : Kind == 2 ? Bus(I + 1, S, Dir) : Bike(I + 1, S, Dir));
	}
	W->bPlayerObeys = true;
	const auto T0 = std::chrono::steady_clock::now();
	const int Steps = 200;
	for (int I = 0; I < Steps; ++I)
	{
		W->Step(0.1);
		for (const auto& KV : W->Dir.Plans())
		{
			std::string Why;
			if (!PlanIsSane(KV.second, 8000.0, Why))
			{
				HTS_FAIL("step " + std::to_string(I) + ": " + Why);
				return;
			}
		}
	}
	const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
	if (HtsTest::G.bVerbose) std::printf("    300 vehicles, %d steps: %.1f ms per step (the mover included), %d meetings now\n", Steps, Ms / Steps, static_cast<int>(W->Dir.Meetings().size()));
	HTS_CHECK_MSG(Ms / Steps < 400.0, "a step took " + Show(Ms / Steps) + " ms on average");
	HTS_CHECK_MSG(W->Dir.Meetings().size() > 5, "expected many meetings");
}

HTS_TEST(MeetingRobust_ParticipantBasics)
{
	Participant P;
	P.S = 10.0;
	P.Dir = -1;
	P.HalfWidth = 0.9;
	HTS_CHECK_NEAR(P.Width(), 1.8, 1e-12);
	HTS_CHECK_NEAR(P.U(), -10.0, 1e-12);
	P.Dir = 1;
	HTS_CHECK_NEAR(P.U(), 10.0, 1e-12);
	HTS_CHECK_EQ(std::string(ToString(BrainRole::PlayerReverse)), std::string("PlayerReverse"));
	HTS_CHECK_EQ(std::string(ToString(static_cast<BrainRole>(200))), std::string("?"));
	const Plan None;
	HTS_CHECK(None.Role == BrainRole::None && IsNaN(None.TargetS) && IsNaN(None.DTarget) && IsNaN(None.StopAtS) && None.SpeedCap == Unlimited);
	HTS_CHECK_EQ(Fmt("%d-%s", 5, "x"), std::string("5-x"));
	HTS_CHECK_EQ(Fmt("").size(), size_t(0));
	HTS_CHECK_EQ(Fmt("%s", std::string(5000, 'a').c_str()).size(), size_t(5000));
}

HTS_TEST(MeetingDirector_ThePlayerHintSaysWhereToBackUp)
{
	// PlayerReverse (approved 30 Oct 2026), through the director the world runs (TrafficWorld::MeetingHint): a single lane, the AI car has no refuge in
	// reach, the player's truck has a passing place behind him. The hint: back up, to the bay, about 60 m; nothing for the car to do but wait
	auto W = std::make_unique<Sim>(MakeRoad(700.0, 1.875, 0.0, Bays({ { 120.0, 165.0, 3.75 } })));
	Participant Pl = Truck(1, 220.0, +1);
	Pl.bIsPlayer = true;
	Pl.V = 0.0;
	Pl.D = 0.0; // a 2.5 m truck on a 3.75 m single lane drives on its middle
	Participant Ai = Car(2, 330.0, -1);
	Ai.V = 0.0;
	W->Dir.Step({ Pl, Ai }, [&W](int RoadId) { return W->PlacesOf(RoadId); }, 0.0);
	const MeetingDirector::PlayerHint& H = W->Dir.Hint();
	HTS_CHECK_MSG(H.bActive, W->Dir.Stats());
	HTS_REQUIRE(H.bActive);
	HTS_CHECK(H.bReverse);
	HTS_CHECK_EQ(H.Road, 0);
	HTS_CHECK_MSG(H.TargetS > 120.0 && H.TargetS < 165.0, "the bay: s " + Show(H.TargetS));
	HTS_CHECK_MSG(H.Distance > 50.0 && H.Distance < 110.0, "about 60 m: " + Show(H.Distance));
	HTS_CHECK(W->Dir.PlanFor(2).Role != BrainRole::Reverse);
	// with a refuge for the car itself, nobody asks the player to move: he is only told to wait while the car makes room
	auto W2 = std::make_unique<Sim>(MakeRoad(700.0, 1.875, 0.0, Bays({ { 120.0, 165.0, 3.75 }, { 375.0, 435.0, 3.75 } })));
	W2->Dir.Step({ Pl, Ai }, [&W2](int RoadId) { return W2->PlacesOf(RoadId); }, 0.0);
	HTS_CHECK_MSG(W2->Dir.Hint().bActive && W2->Dir.Hint().bWait, W2->Dir.Stats());
}

HTS_TEST(MeetingDirector_ThePlayerIsToldToWaitWhileTheTruckMakesRoom)
{
	// the AI truck coming down has a passing place ahead of it and makes room; the player (never commanded) is told to wait for it: "WAIT: ONCOMING TRUCK"
	auto W = std::make_unique<Sim>(MakeRoad(700.0, 1.875, 0.0, Bays({ { 260.0, 305.0, 3.75 } })));
	Participant Pl = Car(1, 200.0, +1);
	Pl.bIsPlayer = true;
	Pl.D = 0.0;
	Participant Ai = Truck(2, 330.0, -1);
	Ai.bHeavy = true;
	Ai.HalfLen = 4.8; // a 9.6 m rigid truck (a heavy of 9 m or less is taken for a bus when only its size is known)
	Ai.D = 0.0;
	W->Dir.Step({ Pl, Ai }, [&W](int RoadId) { return W->PlacesOf(RoadId); }, 0.0);
	const MeetingDirector::PlayerHint& H = W->Dir.Hint();
	HTS_CHECK_MSG(H.bActive && H.bWait, W->Dir.Stats());
	HTS_CHECK(H.bOtherHeavy && !H.bOtherBus && !H.bOtherTwoWheeler);
	HTS_CHECK(W->Dir.PlanFor(2).Role == BrainRole::PullAhead || W->Dir.PlanFor(2).Role == BrainRole::Reverse);
}
