#include "HtsTest.h"

#include "MeetingSim.h"

// The cases of the first brain's self-test (cycle 3 of the traffic rebuild plan), ported one for one: each is an edge case on a tiny
// synthetic road with the widths, lay-bys and verges it needs. Geometry: the standard road is 800 m long, 3.2 m lane (3.84 m with the
// usable shoulders); two cars (1.8 m) need 4.4 m with clearance and edge margins, so they do NOT fit without a lay-by or a verge.
// A climbs (+1), B comes down.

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

	std::string F1(double V) { return Fmt("%.1f", V); }
	std::string F0(double V) { return Fmt("%.0f", V); }
	std::string F2(double V) { return Fmt("%.2f", V); }

	/** A road with a lay-by list and verges as a function of s: the building block of several cases. */
	std::unique_ptr<Sim> RoadWithVerge(double Hw, const std::vector<BayRange>& BayList, const std::function<VergeAt(double)>& Verge)
	{
		return std::make_unique<Sim>(MakeRoad(800.0, Hw, 0.06, BayList.empty() ? std::function<double(double)>() : Bays(BayList), Verge));
	}

	std::unique_ptr<Sim> TruckBus()
	{
		auto W = std::make_unique<Sim>(MakeRoad(800.0, 1.8, 0.05, Bays({ { 130.0, 170.0, 3.0 }, { 260.0, 300.0, 3.0 } })));
		W->Ps.push_back(Truck(1, 100.0, +1));
		W->Ps.push_back(Bus(2, 200.0, -1));
		return W;
	}

	/** Three cars nose to tail (2.5 m gaps) coming down, a climber below, a short bay and a long one behind them. */
	std::unique_ptr<Sim> Column3()
	{
		auto W = Narrow({ { 300.0, 318.0, 3.0 }, { 380.0, 420.0, 3.0 } });
		W->Ps.push_back(Car(1, 100.0, +1));
		W->Ps.push_back(Car(2, 200.0, -1));
		W->Ps.push_back(Car(3, 206.7, -1));
		W->Ps.push_back(Car(4, 213.4, -1));
		return W;
	}

	std::unique_ptr<Sim> TwoCars(std::unique_ptr<Sim> W)
	{
		W->Ps.push_back(Car(1, 100.0, +1));
		W->Ps.push_back(Car(2, 200.0, -1));
		return W;
	}

	CaseResult C01()
	{
		auto W = TwoCars(Narrow({ { 150.0, 180.0, 3.0 } }));
		W->Step(0.1);
		const Plan Pb = W->PlanOf(2), Pa = W->PlanOf(1);
		bool bOk = Pb.Role == BrainRole::PullAhead && In(Pb.TargetS, 150.0, 180.0) && Pa.Role == BrainRole::Pass && !IsNaN(Pa.StopAtS);
		const std::string D = Fmt("B %s -> %.0f, A %s hold %.0f", ToString(Pb.Role), Pb.TargetS, ToString(Pa.Role), Pa.StopAtS);
		W->Run(90.0);
		bOk = bOk && W->Resolved(1, 2) && W->Collisions == 0;
		return { bOk, D + Fmt("; resolved %d in <=90 s, collisions %d", W->Resolved(1, 2) ? 1 : 0, W->Collisions) };
	}

	CaseResult C02()
	{
		auto W = TwoCars(Narrow({ { 300.0, 330.0, 3.0 } }));
		W->Step(0.1);
		const Plan Pb = W->PlanOf(2);
		bool bOk = Pb.Role == BrainRole::Reverse && In(Pb.TargetS, 300.0, 330.0);
		const std::string D = Fmt("B %s -> %.0f", ToString(Pb.Role), Pb.TargetS);
		W->Run(130.0);
		bOk = bOk && W->Resolved(1, 2) && W->Collisions == 0;
		return { bOk, D + Fmt("; resolved %d, collisions %d, %s", W->Resolved(1, 2) ? 1 : 0, W->Collisions, W->Dir.Stats().c_str()) };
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

	CaseResult C04()
	{
		auto W = Column3();
		W->Step(0.1);
		const Plan P2 = W->PlanOf(2), P3 = W->PlanOf(3), P4 = W->PlanOf(4);
		bool bOk = P2.Role == BrainRole::Reverse && P3.Role == BrainRole::Reverse && P4.Role == BrainRole::Reverse && In(P2.TargetS, 300.0, 318.0) && In(P3.TargetS, 380.0, 420.0) &&
			In(P4.TargetS, 380.0, 420.0);
		const std::string D = Fmt("targets %.0f %.0f %.0f", P2.TargetS, P3.TargetS, P4.TargetS);
		W->Run(240.0);
		bOk = bOk && W->Resolved(1, 2) && W->Collisions == 0;
		return { bOk, D + Fmt("; resolved %d, collisions %d", W->Resolved(1, 2) ? 1 : 0, W->Collisions) };
	}

	CaseResult C05()
	{
		auto W = TwoCars(RoadWithVerge(1.6, {}, [](double) { VergeAt V; V.L = 1.5; return V; }));
		W->Step(0.1);
		const Plan Pa = W->PlanOf(1), Pb = W->PlanOf(2);
		bool bOk = Pa.Role == BrainRole::Squeeze && Pb.Role == BrainRole::Squeeze && Pa.DTarget < -RoadEdge - 0.01 && std::fabs(Pb.DTarget) <= RoadEdge + 0.01;
		W->Run(60.0);
		bOk = bOk && W->Resolved(1, 2) && W->Collisions == 0;
		return { bOk, Fmt("A %s d %.2f (road edge %.2f), B d %.2f; resolved %d, collisions %d", ToString(Pa.Role), Pa.DTarget, -RoadEdge, Pb.DTarget, W->Resolved(1, 2) ? 1 : 0, W->Collisions) };
	}

	CaseResult C06()
	{
		auto W = TwoCars(RoadWithVerge(1.6, {}, [](double) { VergeAt V; V.L = 1.5; V.DL = true; return V; }));
		W->Step(0.1);
		const Plan Pa = W->PlanOf(1), Pb = W->PlanOf(2);
		const bool bOk = Pa.Role == BrainRole::Hold && Pb.Role == BrainRole::Hold && std::fabs(Pa.DTarget) <= RoadEdge + 0.01 && W->Dir.Meetings().size() == 1;
		const std::string D = W->Dir.Meetings().size() == 1 ? Fmt("width %.2f need %.2f", W->Dir.Meetings()[0].Width, W->Dir.Meetings()[0].Need) : std::string("no meeting");
		return { bOk, Fmt("A %s d %.2f, B %s; ", ToString(Pa.Role), Pa.DTarget, ToString(Pb.Role)) + D };
	}

	CaseResult C07()
	{
		auto W = TruckBus();
		W->Step(0.1);
		if (W->Dir.Meetings().size() != 1) return { false, "no meeting" };
		const MeetingDirector::Meeting M = W->Dir.Meetings()[0];
		const Plan Pb = W->PlanOf(2);
		bool bOk = M.Yielding == 1 && (Pb.Role == BrainRole::PullAhead || Pb.Role == BrainRole::Reverse) && W->PlanOf(1).Role == BrainRole::Pass;
		const std::string Why = M.Why;
		W->Run(150.0);
		bOk = bOk && W->Resolved(1, 2) && W->Collisions == 0;
		return { bOk, Fmt("%s; B %s -> %.0f; resolved %d, collisions %d", Why.c_str(), ToString(Pb.Role), Pb.TargetS, W->Resolved(1, 2) ? 1 : 0, W->Collisions) };
	}

	CaseResult C08()
	{
		auto W = Narrow({ { 260.0, 300.0, 3.0 } });
		Participant Pl = Car(1, 100.0, +1);
		Pl.bIsPlayer = true;
		W->Ps.push_back(Pl);
		W->Ps.push_back(Car(2, 200.0, -1));
		W->Step(0.1);
		const Plan Pb = W->PlanOf(2), Pa = W->PlanOf(1);
		bool bOk = Pb.Role == BrainRole::Reverse && In(Pb.TargetS, 260.0, 300.0) && Pa.Role == BrainRole::Pass;
		W->Run(130.0);
		bOk = bOk && W->Resolved(1, 2) && W->Collisions == 0;
		return { bOk, Fmt("B %s -> %.0f, player %s; resolved %d, collisions %d", ToString(Pb.Role), Pb.TargetS, ToString(Pa.Role), W->Resolved(1, 2) ? 1 : 0, W->Collisions) };
	}

	CaseResult C09()
	{
		auto W = Narrow({ { 130.0, 160.0, 3.0 }, { 260.0, 300.0, 3.0 } });
		W->bPlayerDrives = false;
		W->Ps.push_back(Car(1, 100.0, +1));
		Participant Pl = Car(2, 200.0, -1);
		Pl.bIsPlayer = true;
		W->Ps.push_back(Pl);
		W->Step(0.1);
		const Plan T0 = W->PlanOf(1);
		W->Run(5.0);
		const Plan T5 = W->PlanOf(1), Hint = W->PlanOf(2);
		W->Run(4.0);
		const Plan T9 = W->PlanOf(1);
		W->Run(40.0);
		const Plan T49 = W->PlanOf(1);
		const Participant A = W->P(1);
		const bool bOk = T0.Role == BrainRole::Hold && !T0.bHonk && T5.Role == BrainRole::Hold && T5.bHonk && Hint.Role == BrainRole::PlayerReverse && In(Hint.TargetS, 260.0, 300.0) &&
			T9.Role == BrainRole::PullAhead && T49.Role == BrainRole::Wait && In(A.S, 130.0, 160.0) && W->Collisions == 0;
		return { bOk, Fmt("t0 %s honk %d; t5 %s honk %d, player hint %s -> %.0f; t9 %s; t49 %s at %.0f", ToString(T0.Role), T0.bHonk, ToString(T5.Role), T5.bHonk, ToString(Hint.Role),
			Hint.TargetS, ToString(T9.Role), ToString(T49.Role), A.S) };
	}

	CaseResult C10()
	{
		auto W = Narrow();
		Participant A = Car(1, 100.0, +1);
		A.bWaitingForOther = true;
		Participant B = Car(2, 200.0, -1);
		B.bWaitingForOther = true;
		W->Ps.push_back(A);
		W->Ps.push_back(B);
		W->Run(3.0);
		const int St3 = !W->Dir.Meetings().empty() ? W->Dir.Meetings()[0].Stage : -1;
		W->Run(40.0);
		const BrainRole RoleAt43 = W->PlanOf(1).Role;
		W->Run(60.0);
		const bool bOk = St3 >= 3 && RoleAt43 == BrainRole::Crawl && W->Resolved(1, 2) && W->Collisions == 0;
		return { bOk, Fmt("stage at 3 s = %d; role at 43 s = %s; resolved %d, collisions %d", St3, ToString(RoleAt43), W->Resolved(1, 2) ? 1 : 0, W->Collisions) };
	}

	CaseResult C11()
	{
		auto W = std::make_unique<Sim>(MakeRoad(800.0, 1.4, 0.06));
		Participant A = Car(1, 100.0, +1);
		A.bVisible = false;
		W->Ps.push_back(A);
		W->Ps.push_back(Car(2, 200.0, -1));
		W->Run(89.0);
		const bool bBefore = W->Has(1);
		W->Run(6.0);
		const bool bOk = bBefore && !W->Has(1) && W->Dir.Respawns() == 1 && W->Dir.Meetings().empty();
		return { bOk, Fmt("A present at 89 s %d, at 95 s %d; respawns %d", bBefore, W->Has(1), W->Dir.Respawns()) };
	}

	CaseResult C32()
	{
		// nothing fits on this road and both cars are in view: nobody is taken out; after a minute one of them goes on through the other
		auto W = std::make_unique<Sim>(MakeRoad(800.0, 1.4, 0.06));
		W->Ps.push_back(Car(1, 100.0, +1));
		W->Ps.push_back(Car(2, 200.0, -1));
		W->Run(55.0);
		const bool bEarly = W->Dir.PhaseThroughs() != 0 || W->PlanOf(1).Role == BrainRole::PhaseThrough || W->PlanOf(2).Role == BrainRole::PhaseThrough;
		bool bSaw = false;
		int Who = 0;
		for (int I = 0; I < 100 && !bSaw; ++I)
		{
			W->Step(0.1);
			if (W->PlanOf(1).Role == BrainRole::PhaseThrough) { bSaw = true; Who = 1; }
			if (W->PlanOf(2).Role == BrainRole::PhaseThrough) { bSaw = true; Who = 2; }
		}
		const bool bOk = !bEarly && bSaw && W->Dir.PhaseThroughs() == 1 && W->Dir.Respawns() == 0;
		return { bOk, Fmt("phase-through before 55 s: %d; seen later: %d (car %d); count %d, respawns %d", bEarly ? 1 : 0, bSaw ? 1 : 0, Who, W->Dir.PhaseThroughs(), W->Dir.Respawns()) };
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
		auto W = Narrow();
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

	CaseResult C14()
	{
		auto W = Narrow({ { 250.0, 280.0, 3.0 }, { 550.0, 580.0, 3.0 } });
		W->Ps.push_back(Car(1, 100.0, +1));
		W->Ps.push_back(Car(2, 200.0, -1));
		W->Ps.push_back(Car(3, 400.0, +1));
		W->Ps.push_back(Car(4, 500.0, -1));
		W->Step(0.1);
		const int N = static_cast<int>(W->Dir.Meetings().size());
		W->Run(130.0);
		const bool bOk = N == 2 && W->Dir.Resolved() >= 2 && W->Dir.Meetings().empty() && W->Collisions == 0 && W->Passed(1, 2) && W->Passed(3, 4);
		return { bOk, Fmt("meetings at start %d, resolved %d, collisions %d", N, W->Dir.Resolved(), W->Collisions) };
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

	CaseResult C17()
	{
		auto W = TwoCars(std::make_unique<Sim>(MakeRoad(800.0, 3.5, 0.06)));
		W->Step(0.1);
		const Plan Pa = W->PlanOf(1), Pb = W->PlanOf(2);
		bool bOk = Pa.Role == BrainRole::Pass && Pb.Role == BrainRole::Pass && Pa.SpeedCap == Unlimited && IsNaN(Pa.StopAtS);
		W->Run(60.0);
		bOk = bOk && W->Resolved(1, 2) && W->Collisions == 0;
		return { bOk, Fmt("A %s cap %s, B %s; resolved %d, collisions %d", ToString(Pa.Role), Pa.SpeedCap == Unlimited ? "none" : F1(Pa.SpeedCap).c_str(), ToString(Pb.Role), W->Resolved(1, 2) ? 1 : 0,
			W->Collisions) };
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
		return { bOk, Fmt("yielding %d->%d, backward %d->%d, target %.1f->%.1f", Y, M2.Yielding, bBack, M2.bBackward, T, W->PlanOf(2).TargetS) };
	}

	CaseResult C19()
	{
		auto W = Narrow({ { 300.0, 306.0, 3.0 }, { 380.0, 420.0, 3.0 } });
		W->Ps.push_back(Car(1, 100.0, +1));
		W->Ps.push_back(Truck(2, 200.0, -1));
		W->Step(0.1);
		const Plan Pb = W->PlanOf(2);
		const bool bOk = Pb.Role == BrainRole::Reverse && In(Pb.TargetS, 380.0, 420.0);
		return { bOk, Fmt("truck %s -> %.0f", ToString(Pb.Role), Pb.TargetS) };
	}

	CaseResult C20()
	{
		auto W = TwoCars(Narrow({ { 150.0, 180.0, 3.0 } }));
		W->Run(10.0);
		const int St = !W->Dir.Meetings().empty() ? W->Dir.Meetings()[0].Stage : 0;
		return { St == 0, Fmt("stage after 10 s of progress = %d", St) };
	}

	CaseResult C21()
	{
		auto W = Narrow();
		W->Ps.push_back(Bike(1, 100.0, +1));
		W->Ps.push_back(Truck(2, 200.0, -1));
		W->Step(0.1);
		const Plan Pa = W->PlanOf(1);
		bool bOk = Pa.Role == BrainRole::Squeeze;
		W->Run(60.0);
		bOk = bOk && W->Resolved(1, 2) && W->Collisions == 0;
		return { bOk, Fmt("bike %s d %.2f, truck d %.2f; resolved %d, collisions %d", ToString(Pa.Role), Pa.DTarget, W->PlanOf(2).DTarget, W->Resolved(1, 2) ? 1 : 0, W->Collisions) };
	}

	CaseResult C22()
	{
		auto W = Column3();
		W->Run(120.0);
		const bool bHas = W->FirstReverse.count(2) && W->FirstReverse.count(3) && W->FirstReverse.count(4);
		const bool bOk = bHas && W->FirstReverse[4] <= W->FirstReverse[3] && W->FirstReverse[3] <= W->FirstReverse[2];
		return { bOk, bHas ? Fmt("first reverse: last %.1f s, middle %.1f s, lead %.1f s", W->FirstReverse[4], W->FirstReverse[3], W->FirstReverse[2]) : std::string("not all reversed") };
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

	CaseResult C25()
	{
		auto W = TwoCars(RoadWithVerge(1.6, { { 40.0, 70.0, 3.0 } }, [](double) { VergeAt V; V.L = 2.0; V.DL = true; return V; }));
		W->Step(0.1);
		const Plan Pa = W->PlanOf(1);
		const double RoadEdgeInBay = RoadEdge + 3.0;
		bool bOk = Pa.Role == BrainRole::Reverse && std::fabs(Pa.DTarget) <= RoadEdgeInBay + 0.01;
		W->Run(80.0);
		const Participant A = W->P(1);
		bOk = bOk && std::fabs(A.D) <= RoadEdgeInBay + 0.01;
		return { bOk, Fmt("A %s d %.2f (road edge in the bay %.2f), parked d %.2f", ToString(Pa.Role), Pa.DTarget, RoadEdgeInBay, A.D) };
	}

	CaseResult C26()
	{
		auto W = TwoCars(Narrow({ { 300.0, 330.0, 3.0 } }));
		W->Ps.push_back(Car(3, 280.0, -1));
		W->Step(0.1);
		const BrainRole First = W->PlanOf(2).Role;
		W->Run(150.0);
		const bool bOk = First != BrainRole::Reverse && W->Resolved(1, 2) && W->Collisions == 0;
		return { bOk, Fmt("B at start %s; resolved %d, collisions %d, %s", ToString(First), W->Resolved(1, 2) ? 1 : 0, W->Collisions, W->Dir.Stats().c_str()) };
	}

	CaseResult C27()
	{
		auto W = TwoCars(Narrow({ { 130.0, 160.0, 3.0 }, { 220.0, 250.0, 3.0 } }));
		W->Frozen.insert(2);
		W->Step(0.1);
		const BrainRole First = W->PlanOf(2).Role, FirstA = W->PlanOf(1).Role;
		W->Run(25.0);
		const Plan Pa = W->PlanOf(1); // A first creeps up to its hold line (progress), then 15 s of nothing -> swap
		const bool bOk = (First == BrainRole::Reverse || First == BrainRole::PullAhead) && FirstA == BrainRole::Pass && (Pa.Role == BrainRole::PullAhead || Pa.Role == BrainRole::Wait) &&
			In(Pa.TargetS, 130.0, 160.0) && W->Dir.Swaps() == 1;
		return { bOk, Fmt("B at start %s (A %s); A at 25 s %s -> %.0f; swaps %d", ToString(First), ToString(FirstA), ToString(Pa.Role), Pa.TargetS, W->Dir.Swaps()) };
	}

	CaseResult C29()
	{
		// The player drives on at 3 m/s on the outer edge instead of waiting; the downhill bus is backing up to the lay-by behind it
		// (260-300). Every step the bus is beside him it must stand (never v < 0); afterwards the meeting ends.
		auto W = Narrow({ { 260.0, 300.0, 3.0 } });
		W->bPlayerDrives = false;
		Participant Pl = Truck(1, 150.0, +1);
		Pl.bIsPlayer = true;
		Pl.D = -1.6;
		W->Ps.push_back(Pl);
		W->Ps.push_back(Bus(2, 200.0, -1));
		double WorstBesideV = 0.0;
		int BesideSteps = 0;
		bool bReversedBefore = false;
		std::string FirstBad;
		for (int I = 0; I < 1200; ++I)
		{
			// judged on the positions the director plans with (before this step's moves): beside him then = must not back up now
			const Participant MeBefore = W->P(1), BusBefore = W->P(2);
			const bool bBesideBefore = std::fabs(MeBefore.S - BusBefore.S) < MeBefore.HalfLen + BusBefore.HalfLen + 3.0;
			W->Step(0.1);
			const Participant Bus2 = W->P(2);
			if (Bus2.V < -0.1 && !bBesideBefore) bReversedBefore = true;
			const int K = W->IndexOf(1);
			Participant Me = W->Ps[static_cast<size_t>(K)];
			Me.S += 3.0 * 0.1; // he does not wait
			Me.D = -1.6;
			Me.V = 3.0;
			W->Ps[static_cast<size_t>(K)] = Me;
			if (bBesideBefore)
			{
				++BesideSteps;
				if (Bus2.V < -0.1 && FirstBad.empty())
				{
					const Plan Pb = W->PlanOf(2);
					FirstBad = Fmt(" | first reverse beside: player s %.1f, bus s %.1f v %.1f, plan %s cap %.1f target %.0f why %s", Me.S, Bus2.S, Bus2.V, ToString(Pb.Role), Pb.SpeedCap, Pb.TargetS, Pb.Why.c_str());
				}
				WorstBesideV = Min(WorstBesideV, Bus2.V);
			}
			if (Me.S - Me.HalfLen > Bus2.S + Bus2.HalfLen + 20.0) break;
		}
		W->Run(20.0);
		const bool bOk = bReversedBefore && BesideSteps > 0 && WorstBesideV >= 0.0 && W->Dir.Meetings().empty();
		return { bOk, Fmt("bus reversed before he arrived %d; steps beside %d, slowest bus speed while beside %.1f m/s (must be >= 0); meetings after %d", bReversedBefore, BesideSteps, WorstBesideV,
			static_cast<int>(W->Dir.Meetings().size())) + FirstBad };
	}

	CaseResult C30()
	{
		// The producer's test 2026-10-18: a Hill bus kept backing up to a lay-by although he had pulled fully onto the wide verge on his
		// side and stopped. He stands in his lane at 115 (verge 2.5 m on his side at 100-135 only, too short for the bus to pull into),
		// so the bus reverses to the lay-by at 260-300; 2 s later he pulls onto the verge, still standing.
		auto W = RoadWithVerge(1.6, { { 260.0, 300.0, 3.0 } }, [](double S) { VergeAt V; V.L = (S >= 100.0 && S <= 135.0) ? 2.5 : 0.0; return V; });
		W->bPlayerDrives = false;
		Participant Pl = Truck(1, 115.0, +1);
		Pl.bIsPlayer = true;
		Pl.V = 0.0;
		W->Ps.push_back(Pl);
		W->Ps.push_back(Bus(2, 200.0, -1));
		W->Step(0.1);
		const Plan First = W->PlanOf(2);
		W->Run(2.0);
		const int K = W->IndexOf(1);
		Participant Me = W->Ps[static_cast<size_t>(K)];
		Me.D = -(W->Main().Places.Limit(Me.S, +1) - Me.HalfWidth - 0.1);
		W->Ps[static_cast<size_t>(K)] = Me;
		const double BusAt = W->P(2).S;
		double MostBack = BusAt;
		BrainRole After = BrainRole::None;
		std::string Why;
		for (int I = 0; I < 900 && !W->Passed(1, 2); ++I)
		{
			W->Step(0.1);
			if (I == 20)
			{
				After = W->PlanOf(2).Role;
				Why = W->PlanOf(2).Why;
			}
			MostBack = Max(MostBack, W->P(2).S);
		}
		const double ReversedAfter = MostBack - BusAt;
		const bool bOk = First.Role == BrainRole::Reverse && W->Passed(1, 2) && W->Collisions == 0 && ReversedAfter < 4.0 && (After == BrainRole::Pass || After == BrainRole::Squeeze);
		return { bOk, Fmt("bus first %s; 2 s after he pulled onto the verge: %s (%s); reversed %.1f m after that (must be < 4); passed %d at %.0f s, collisions %d", ToString(First.Role), ToString(After),
			Why.c_str(), ReversedAfter, W->Passed(1, 2) ? 1 : 0, W->Time, W->Collisions) };
	}

	CaseResult C31()
	{
		// A 5.4 m road where they meet; 20 m of 2.4 m road far behind the oncoming line (280-300). The old fit test took the narrowest
		// point between the two column rears and sent somebody to a lay-by for a meeting in the wide part.
		auto W = std::make_unique<Sim>(MakeRoadFn(800.0, [](double S) { return S >= 280.0 && S <= 300.0 ? 1.2 : 2.4; }, 0.04));
		W->Ps.push_back(Car(1, 100.0, +1));
		W->Ps.push_back(Truck(2, 230.0, -1));
		W->Ps.push_back(Car(3, 260.0, -1));
		W->Ps.push_back(Car(4, 290.0, -1));
		W->Step(0.1);
		const std::string Roles = Fmt("%s/%s/%s/%s", ToString(W->PlanOf(1).Role), ToString(W->PlanOf(2).Role), ToString(W->PlanOf(3).Role), ToString(W->PlanOf(4).Role));
		bool bNobodyYields = true;
		for (int I = 0; I < 600 && !W->Passed(1, 4); ++I)
		{
			W->Step(0.1);
			for (int Id : { 1, 2, 3, 4 })
			{
				const BrainRole R = W->PlanOf(Id).Role;
				if (R == BrainRole::Reverse || R == BrainRole::PullAhead || R == BrainRole::Wait) bNobodyYields = false;
			}
		}
		const bool bOk = bNobodyYields && W->Passed(1, 4) && W->Collisions == 0;
		return { bOk, Fmt("roles at start %s; nobody pulled in or reversed %d; all past at %.0f s %d, collisions %d", Roles.c_str(), bNobodyYields, W->Time, W->Passed(1, 4) ? 1 : 0, W->Collisions) };
	}
}

#define HTS_CASE(Name, Fn) \
	HTS_TEST(Name) \
	{ \
		const CaseResult R = Fn(); \
		HTS_CHECK_MSG(R.bOk, R.Detail); \
	}

HTS_CASE(Meeting_C01_LayByBetweenThem_DownhillCarPullsInClimberPasses, C01)
HTS_CASE(Meeting_C02_LayByOnlyBehindDownhillCar_ItReverses, C02)
HTS_CASE(Meeting_C03_OnlyClimberHasASpot_HeGivesWay, C03)
HTS_CASE(Meeting_C04_ColumnOfThree_OneIntoShortBayTwoIntoLongOne, C04)
HTS_CASE(Meeting_C05_SqueezeOntoVerge_SideWithGroundGoesOntoDirt, C05)
HTS_CASE(Meeting_C06_OnlyVergeIsCliffSide_NeverUsedNobodySqueezes, C06)
HTS_CASE(Meeting_C07_TruckVsBus_DownhillSideYields, C07)
HTS_CASE(Meeting_C08_PlayerClimbingLeads_AiDownhillReverses, C08)
HTS_CASE(Meeting_C09_PlayerDownhillNotMoving_AiHoldsHonksAsksThenGivesWay, C09)
HTS_CASE(Meeting_C10_Watchdog_BothWaiting_Stage3AtOnce_CrawlGetsThemThrough, C10)
HTS_CASE(Meeting_C11_NothingWorksFor90s_UnseenColumnRespawns, C11)
HTS_CASE(Meeting_C12_OncomingBeyondHorizon_NoMeeting, C12)
HTS_CASE(Meeting_C13_AlreadyPast_NoMeeting, C13)
HTS_CASE(Meeting_C14_TwoMeetingsAtOnce_BothResolve, C14)
HTS_CASE(Meeting_C15_DifferentRoads_NeverMeet, C15)
HTS_CASE(Meeting_C16_FollowerSixtyMetresBack_NotInColumn, C16)
HTS_CASE(Meeting_C17_TwoLaneRoad_BothPassNoSqueezeNoCap, C17)
HTS_CASE(Meeting_C18_DecisionDoesNotFlipWhileTheyManoeuvre, C18)
HTS_CASE(Meeting_C19_BayShorterThanTruck_Rejected, C19)
HTS_CASE(Meeting_C20_NoEscalationWhileThereIsProgress, C20)
HTS_CASE(Meeting_C21_BikeMeetsTruckOnSingleLane_Squeeze, C21)
HTS_CASE(Meeting_C22_LineReversesLastVehicleFirst, C22)
HTS_CASE(Meeting_C23_PasserHolds8mShortWhileYielderManoeuvres, C23)
HTS_CASE(Meeting_C24_MeetingLastsUntilWholePassingColumnIsPast, C24)
HTS_CASE(Meeting_C25_YielderParksOnRoadNeverOnCliffVerge, C25)
HTS_CASE(Meeting_C26_ThirdVehicleBehindBlocksReversing, C26)
HTS_CASE(Meeting_C27_YielderCannotMove_After15sOtherSideGivesWay, C27)
HTS_CASE(Meeting_C29_PlayerSqueezesPastReversingYielder_NeverBacksUpBesideHim, C29)
HTS_CASE(Meeting_C30_PlayerPullsOverAndStops_ReversingBusStopsAndPasses, C30)
HTS_CASE(Meeting_C31_RoomWhereTheyMeet_NarrowStretchFurtherBack_NobodyYields, C31)
HTS_CASE(Meeting_C32_StandOffInView_After60s_OneColumnGoesThrough, C32)
HTS_CASE(Meeting_C33_StandOffWithThePlayer_NobodyGoesThrough, C33)
