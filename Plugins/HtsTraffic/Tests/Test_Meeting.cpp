#include "HtsTest.h"

#include "MeetingSim.h"

// The cases of the first brain's self-test (cycle 3 of the traffic rebuild plan), ported one for one: each is an edge case on a tiny
// synthetic road with the widths, lay-bys and verges it needs. Geometry: the standard road is 800 m long, 3.2 m lane (3.84 m with the
// usable shoulders); two cars (1.8 m) need 4.4 m with clearance and edge margins, so they do NOT fit without a lay-by or a verge.
// A climbs (+1), B comes down.
//
// Phase 3 (30 Oct 2026): 22 of the 32 cases are retired with this harness's limits (a toy kinematic: sideways at a fixed 1.2 m/s at any speed, no
// lane keeping without a plan, box overlap) or with the behaviour they asked for (verge squeeze, stage escalation, respawn, phase-through: audit
// T-01..T-03). Each one's intent and the test that now covers it: Docs/TRAFFIC_PHASE3_TEST_CHANGES.md. The
// ten kept here still hold under the negotiator's contract.

using namespace Hts;
using namespace HtsTestUtil;

namespace
{
	struct CaseResult
	{
		bool bOk;
		std::string Detail;
	};

	bool In(double X, double Lo, double Hi) { return X >= Lo && X <= Hi; }

	std::unique_ptr<Sim> TruckBus()
	{
		// 60 m passing places (31 Oct 2026: with the 8 m swing-in lead-in a 40 m place without tapers is too short for a bus to pass a truck waiting opposite it)
		auto W = std::make_unique<Sim>(MakeRoad(800.0, 1.8, 0.05, Bays({ { 130.0, 190.0, 3.0 }, { 260.0, 320.0, 3.0 } })));
		W->Ps.push_back(Truck(1, 100.0, +1));
		W->Ps.push_back(Bus(2, 200.0, -1));
		return W;
	}

	std::unique_ptr<Sim> TwoCars(std::unique_ptr<Sim> W)
	{
		W->Ps.push_back(Car(1, 100.0, +1));
		W->Ps.push_back(Car(2, 200.0, -1));
		return W;
	}

	CaseResult C03()
	{
		auto W = TwoCars(Narrow({ { 40.0, 70.0, 3.0 } }));
		W->Step(0.1);
		const Plan Pa = W->PlanOf(1);
		bool bOk = Pa.Role == BrainRole::Reverse && In(Pa.TargetS, 40.0, 70.0);
		W->Run(130.0);
		bOk = bOk && W->Resolved(1, 2) && W->Collisions == 0;
		return { bOk, Fmt("A %s -> %.0f; resolved %d, collisions %d", ToString(Pa.Role), Pa.TargetS, W->Resolved(1, 2) ? 1 : 0, W->Collisions) };
	}

	CaseResult C33()
	{
		// the same stand-off, one of the two is the player: the AI never drives through the player, the player is never made to drive through the AI
		auto W = std::make_unique<Sim>(MakeRoad(800.0, 1.4, 0.06));
		Participant Player = Car(1, 100.0, +1);
		Player.bIsPlayer = true;
		W->Ps.push_back(Player);
		W->Ps.push_back(Car(2, 200.0, -1));
		bool bAny = false;
		for (int I = 0; I < 1500; ++I)
		{
			W->Step(0.1);
			bAny |= W->PlanOf(1).Role == BrainRole::PhaseThrough || W->PlanOf(2).Role == BrainRole::PhaseThrough;
		}
		return { !bAny && W->Dir.PhaseThroughs() == 0, Fmt("phase-through with the player in it: %d, count %d", bAny ? 1 : 0, W->Dir.PhaseThroughs()) };
	}

	CaseResult C12()
	{
		// Phase 3: with no refuge anywhere near where they would meet, the section reservation starts the meeting early (Hill_NobodyEntersASingleLaneBridge...):
		// a lay-by at the meeting point keeps this the case it is about, a far oncoming car on a road where they can still sort it out later
		auto W = Narrow({ { 190.0, 220.0, 3.0 } });
		W->Ps.push_back(Car(1, 100.0, +1));
		W->Ps.push_back(Car(2, 300.0, -1));
		W->Step(0.1);
		const bool bOk = W->Dir.Meetings().empty() && W->PlanOf(1).Role == BrainRole::None && W->PlanOf(2).Role == BrainRole::None;
		return { bOk, Fmt("meetings %d", static_cast<int>(W->Dir.Meetings().size())) };
	}

	CaseResult C13()
	{
		auto W = Narrow();
		W->Ps.push_back(Car(1, 200.0, +1));
		W->Ps.push_back(Car(2, 100.0, -1));
		W->Step(0.1);
		return { W->Dir.Meetings().empty(), Fmt("meetings %d", static_cast<int>(W->Dir.Meetings().size())) };
	}

	CaseResult C15()
	{
		auto W = Narrow();
		const int R2 = W->AddRoad(MakeRoad(800.0, 1.6, 0.06));
		W->Ps.push_back(Car(1, 100.0, +1, 0));
		W->Ps.push_back(Car(2, 200.0, -1, R2));
		W->Step(0.1);
		return { W->Dir.Meetings().empty(), Fmt("meetings %d", static_cast<int>(W->Dir.Meetings().size())) };
	}

	CaseResult C16()
	{
		auto W = Narrow({ { 260.0, 300.0, 3.0 } });
		W->Ps.push_back(Car(1, 100.0, +1));
		W->Ps.push_back(Car(3, 30.0, +1));
		W->Ps.push_back(Car(2, 200.0, -1));
		W->Step(0.1);
		if (W->Dir.Meetings().size() != 1) return { false, "no meeting" };
		const MeetingDirector::Meeting& M = W->Dir.Meetings()[0];
		const bool bOk = M.ColA.size() == 1 && W->PlanOf(3).Role == BrainRole::None;
		return { bOk, Fmt("column A %d, far follower %s", static_cast<int>(M.ColA.size()), ToString(W->PlanOf(3).Role)) };
	}

	CaseResult C18()
	{
		auto W = TruckBus();
		W->Run(3.0);
		if (W->Dir.Meetings().size() != 1) return { false, "no meeting" };
		const MeetingDirector::Meeting M = W->Dir.Meetings()[0];
		const int Y = M.Yielding;
		const bool bBack = M.bBackward;
		const double T = W->PlanOf(2).TargetS;
		W->Run(3.0);
		if (W->Dir.Meetings().size() != 1) return { false, "meeting gone" };
		const MeetingDirector::Meeting& M2 = W->Dir.Meetings()[0];
		const bool bOk = M2.Id == M.Id && M2.Yielding == Y && M2.bBackward == bBack && std::fabs(W->PlanOf(2).TargetS - T) < 0.01;
		return { bOk, Fmt("yielding %d->%d, backward %d->%d, target %.1f->%.1f | ", Y, M2.Yielding, bBack, M2.bBackward, T, W->PlanOf(2).TargetS) + W->Dir.Stats() };
	}

	CaseResult C20()
	{
		auto W = TwoCars(Narrow({ { 150.0, 180.0, 3.0 } }));
		W->Run(10.0);
		const int St = !W->Dir.Meetings().empty() ? W->Dir.Meetings()[0].Stage : 0;
		return { St == 0, Fmt("stage after 10 s of progress = %d", St) };
	}

	CaseResult C23()
	{
		auto W = TwoCars(Narrow({ { 300.0, 330.0, 3.0 } }));
		double MinGap = Unlimited;
		int Steps = 0;
		for (int I = 0; I < 1300; ++I)
		{
			W->Step(0.1);
			if (W->PlanOf(2).Role == BrainRole::Reverse)
			{
				const Participant A = W->P(1), B = W->P(2);
				MinGap = Min(MinGap, B.S - B.HalfLen - (A.S + A.HalfLen));
				++Steps;
			}
		}
		const bool bOk = Steps > 0 && MinGap >= 7.5 && W->Collisions == 0;
		return { bOk, Fmt("min gap while reversing %.1f m over %d steps, collisions %d", MinGap, Steps, W->Collisions) };
	}

	CaseResult C24()
	{
		auto W = Narrow({ { 260.0, 300.0, 3.0 } });
		W->Ps.push_back(Car(1, 100.0, +1));
		W->Ps.push_back(Car(3, 90.0, +1));
		W->Ps.push_back(Car(2, 200.0, -1));
		bool bSeen = false, bOk = true;
		std::string D = "moment never reached";
		for (int I = 0; I < 1500 && !bSeen; ++I)
		{
			W->Step(0.1);
			const Participant A1 = W->P(1), A2 = W->P(3), B = W->P(2);
			const bool bA1Past = A1.S - A1.HalfLen > B.S + B.HalfLen + 1.0, bA2Past = A2.S - A2.HalfLen > B.S + B.HalfLen + 1.0;
			if (bA1Past && !bA2Past)
			{
				bSeen = true;
				bOk = W->Dir.Meetings().size() == 1 && W->PlanOf(2).Role == BrainRole::Wait;
				D = Fmt("lead past, follower not: meetings %d, yielder %s", static_cast<int>(W->Dir.Meetings().size()), ToString(W->PlanOf(2).Role));
			}
		}
		W->Run(30.0);
		bOk = bOk && bSeen && W->Dir.Meetings().empty() && W->Collisions == 0;
		return { bOk, D + Fmt("; after: meetings %d, collisions %d", static_cast<int>(W->Dir.Meetings().size()), W->Collisions) };
	}

}

#define HTS_CASE(Name, Fn) \
	HTS_TEST(Name) \
	{ \
		const CaseResult R = Fn(); \
		HTS_CHECK_MSG(R.bOk, R.Detail); \
	}

HTS_CASE(Meeting_C03_OnlyClimberHasASpot_HeGivesWay, C03)
HTS_CASE(Meeting_C12_OncomingBeyondHorizon_NoMeeting, C12)
HTS_CASE(Meeting_C13_AlreadyPast_NoMeeting, C13)
HTS_CASE(Meeting_C15_DifferentRoads_NeverMeet, C15)
HTS_CASE(Meeting_C16_FollowerSixtyMetresBack_NotInColumn, C16)
HTS_CASE(Meeting_C18_DecisionDoesNotFlipWhileTheyManoeuvre, C18)
HTS_CASE(Meeting_C20_NoEscalationWhileThereIsProgress, C20)
HTS_CASE(Meeting_C23_PasserHolds8mShortWhileYielderManoeuvres, C23)
HTS_CASE(Meeting_C24_MeetingLastsUntilWholePassingColumnIsPast, C24)
HTS_CASE(Meeting_C33_StandOffWithThePlayer_NobodyGoesThrough, C33)
