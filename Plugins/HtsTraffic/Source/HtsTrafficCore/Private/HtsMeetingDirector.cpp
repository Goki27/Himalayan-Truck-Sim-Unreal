#include "HtsMeetingDirector.h"

#include <cstdarg>
#include <cstdio>

namespace Hts
{
	std::string Fmt(const char* Format, ...)
	{
		va_list Args;
		va_start(Args, Format);
		va_list Copy;
		va_copy(Copy, Args);
		const int N = std::vsnprintf(nullptr, 0, Format, Copy);
		va_end(Copy);
		std::string Out;
		if (N > 0)
		{
			Out.resize(static_cast<size_t>(N));
			std::vsnprintf(&Out[0], static_cast<size_t>(N) + 1, Format, Args);
		}
		va_end(Args);
		return Out;
	}

	const char* ToString(BrainRole Role)
	{
		static const char* const Names[] = { "None", "Pass", "Squeeze", "Crawl", "PullAhead", "Reverse", "Wait", "Hold", "PlayerReverse", "Respawn", "PhaseThrough" };
		const size_t I = static_cast<size_t>(Role);
		return I < sizeof(Names) / sizeof(Names[0]) ? Names[I] : "?";
	}

	bool MeetingDirector::Meeting::Has(int Id2) const
	{
		for (int X : ColA)
			if (X == Id2) return true;
		for (int X : ColB)
			if (X == Id2) return true;
		return false;
	}

	namespace
	{
	const Plan NoPlan;

	/** True when the player is in either column: a stand-off with him is never ended by the AI going through him. */
	bool bAnyPlayerInMeeting(const std::vector<Participant>& A, const std::vector<Participant>& B)
	{
		for (const Participant& P : A)
			if (P.bIsPlayer) return true;
		for (const Participant& P : B)
			if (P.bIsPlayer) return true;
		return false;
	}

		/** A participant whose numbers make sense: finite, within the size of the world, a real direction. Anything else is skipped (and counted). */
		bool Sane(const Participant& P)
		{
			return IsFinite(P.S) && IsFinite(P.D) && IsFinite(P.V) && IsFinite(P.HalfLen) && IsFinite(P.HalfWidth) && (P.Dir == 1 || P.Dir == -1) && P.HalfLen >= 0.0 && P.HalfWidth >= 0.0 &&
				std::fabs(P.S) < 1.0e7 && std::fabs(P.D) < 1.0e4 && std::fabs(P.V) < 1.0e4 && P.HalfLen <= 1.0e3 && P.HalfWidth <= 1.0e2;
		}

		constexpr double NegInf = -std::numeric_limits<double>::infinity();
	}

	const Plan& MeetingDirector::PlanFor(int Id) const
	{
		const auto It = PlanMap.find(Id);
		return It != PlanMap.end() ? It->second : NoPlan;
	}

	void MeetingDirector::CopyTargets(const std::unordered_map<int, double>& From, std::unordered_map<int, double>& To)
	{
		To.clear();
		for (const auto& KV : From) To[KV.first] = KV.second;
	}

	// ---- one tick ------------------------------------------------------------------------------------------------------------------

	void MeetingDirector::Step(const std::vector<Participant>& All, const PlacesFn& PlacesOf, double Time)
	{
		PlanMap.clear();
		ById.clear();
		Taken.clear();
		bHasPlayerAll = false;
		Skipped = 0;
		ByRoad.clear(); // only the roads that have a vehicle now (a map that keeps every road ever seen costs more with every road the traffic visits)
		for (const Participant& P : All)
		{
			if (P.Road < 0) continue;
			if (!Sane(P) || ById.count(P.Id) != 0)
			{
				++Skipped;
				continue;
			}
			if (P.bIsPlayer)
			{
				PlayerAll = P;
				bHasPlayerAll = true;
				if (P.bFlashing) PlayerFlashAt = Time;
			}
			ById[P.Id] = P;
			ByRoad[P.Road].push_back(P);
		}
		for (auto& KV : ByRoad)
			std::stable_sort(KV.second.begin(), KV.second.end(), [](const Participant& X, const Participant& Y) { return X.S < Y.S; });

		// 1. meetings already running: refresh the columns, finish the ones where everybody is past, plan the rest
		for (int K = static_cast<int>(MeetingList.size()) - 1; K >= 0; --K)
		{
			Meeting& M = MeetingList[static_cast<size_t>(K)];
			if (!ElectLeads(M))
			{
				MeetingList.erase(MeetingList.begin() + K);
				continue;
			}
			const auto ItA = ById.find(M.LeadA);
			const auto ItB = ById.find(M.LeadB);
			const PassingPlaces* PP = PlacesOf ? PlacesOf(M.Road) : nullptr;
			if (PP == nullptr)
			{
				MeetingList.erase(MeetingList.begin() + K);
				continue;
			}
			const Participant A = ItA->second, B = ItB->second;
			BuildColumns(ByRoad[M.Road], A, B, M);
			if (Done())
			{
				MeetingList.erase(MeetingList.begin() + K);
				++ResolvedCount;
				continue;
			}
			for (const Participant& P : ColA) Taken.insert(P.Id);
			for (const Participant& P : ColB) Taken.insert(P.Id);
			Run(M, *PP, Time);
		}

		// 2. new meetings: a +1 vehicle and the nearest -1 vehicle above it, nobody else between
		for (auto& KV : ByRoad)
		{
			const std::vector<Participant>& List = KV.second;
			const PassingPlaces* PP = PlacesOf ? PlacesOf(KV.first) : nullptr;
			if (PP == nullptr) continue;
			for (size_t J = 0; J < List.size(); ++J)
			{
				const Participant B = List[J];
				if (B.Dir >= 0 || Taken.count(B.Id) != 0) continue;
				int I = -1;
				for (int Q = static_cast<int>(J) - 1; Q >= 0; --Q)
				{
					const Participant& X = List[static_cast<size_t>(Q)];
					if (Taken.count(X.Id) != 0) continue;
					if (X.Dir > 0) I = Q;
					break; // an untaken -1 vehicle nearer: B is not its column's lead
				}
				if (I < 0) continue;
				const Participant A = List[static_cast<size_t>(I)];
				const double Gap = B.S - A.S - A.HalfLen - B.HalfLen;
				if (Gap > Params.Horizon) continue;
				Meeting New;
				New.Id = NextId++;
				New.Road = KV.first;
				New.LeadA = A.Id;
				New.LeadB = B.Id;
				New.Started = Time;
				New.LastProgress = Time;
				MeetingList.push_back(std::move(New));
				Meeting& M = MeetingList.back();
				BuildColumns(List, A, B, M);
				for (const Participant& P : ColA) Taken.insert(P.Id);
				for (const Participant& P : ColB) Taken.insert(P.Id);
				Run(M, *PP, Time);
			}
		}
	}

	// ---- columns -------------------------------------------------------------------------------------------------------------------

	/** The leads are the front members of the two columns. When one of them has gone (left the road, was taken out of the world) the next
	 *  member of its column takes over, so the vehicles that are still on the road keep their plans: dropping the meeting left a bus that had
	 *  not yet passed the parked cars without a plan, and it drove into them. False when a whole side has gone: nobody is left to meet. */
	bool MeetingDirector::ElectLeads(Meeting& M) const
	{
		const auto OnRoad = [&](int Id) -> const Participant*
		{
			const auto It = ById.find(Id);
			return It != ById.end() && It->second.Road == M.Road ? &It->second : nullptr;
		};
		const Participant* LeadA = OnRoad(M.LeadA);
		if (LeadA == nullptr)
			for (int Id : M.ColA)
			{
				const Participant* P = OnRoad(Id);
				if (P != nullptr && P->Dir > 0 && (LeadA == nullptr || P->S > LeadA->S)) LeadA = P;
			}
		const Participant* LeadB = OnRoad(M.LeadB);
		if (LeadB == nullptr)
			for (int Id : M.ColB)
			{
				const Participant* P = OnRoad(Id);
				if (P != nullptr && P->Dir < 0 && (LeadB == nullptr || P->S < LeadB->S)) LeadB = P;
			}
		if (LeadA == nullptr || LeadB == nullptr) return false;
		M.LeadA = LeadA->Id;
		M.LeadB = LeadB->Id;
		return true;
	}

	void MeetingDirector::BuildColumns(const std::vector<Participant>& List, const Participant& A, const Participant& B, Meeting& M)
	{
		ColA.clear();
		ColB.clear();
		BehindA = NoValue;
		BehindB = NoValue;
		int Ia = -1, Ib = -1;
		for (size_t K = 0; K < List.size(); ++K)
		{
			if (Ia < 0 && List[K].Id == A.Id) Ia = static_cast<int>(K);
			if (Ib < 0 && List[K].Id == B.Id) Ib = static_cast<int>(K);
		}
		if (Ia < 0 || Ib < 0)
		{
			// cannot happen with the lists Step builds; keep the leads alone rather than crash
			ColA.push_back(A);
			ColB.push_back(B);
			M.ColA.assign(1, A.Id);
			M.ColB.assign(1, B.Id);
			return;
		}
		// A vehicle that is already in this meeting stays in its column whatever the gap (its spot may be far behind the lead's);
		// only newcomers must be within ColumnGap of the member in front. A stopped or crawling vehicle further back is still part
		// of the line (it is queued behind it): when the line has to reverse, the WHOLE line reverses.
		ColA.push_back(A);
		for (int K = Ia - 1; K >= 0; --K)
		{
			const Participant& X = List[static_cast<size_t>(K)];
			if (X.Dir < 0) continue; // already past, driving away
			const bool bMember = M.Has(X.Id);
			if (Taken.count(X.Id) != 0 && !bMember)
			{
				BehindA = X.S + X.HalfLen; // belongs to another meeting
				break;
			}
			const Participant& Prev = ColA.back();
			const double GapAllowed = std::fabs(X.V) < 2.0 && std::fabs(Prev.V) < 2.0 ? Params.QueuedGap : Params.ColumnGap; // both standing: queued
			if (!bMember && Prev.S - Prev.HalfLen - (X.S + X.HalfLen) > GapAllowed)
			{
				BehindA = X.S + X.HalfLen;
				break;
			}
			ColA.push_back(X);
		}
		ColB.push_back(B);
		for (int K = Ib + 1; K < static_cast<int>(List.size()); ++K)
		{
			const Participant& X = List[static_cast<size_t>(K)];
			if (X.Dir > 0) continue;
			const bool bMember = M.Has(X.Id);
			if (Taken.count(X.Id) != 0 && !bMember)
			{
				BehindB = X.S - X.HalfLen;
				break;
			}
			const Participant& Prev = ColB.back();
			const double GapAllowed = std::fabs(X.V) < 2.0 && std::fabs(Prev.V) < 2.0 ? Params.QueuedGap : Params.ColumnGap;
			if (!bMember && X.S - X.HalfLen - (Prev.S + Prev.HalfLen) > GapAllowed)
			{
				BehindB = X.S - X.HalfLen;
				break;
			}
			ColB.push_back(X);
		}
		M.ColA.clear();
		M.ColB.clear();
		for (const Participant& P : ColA) M.ColA.push_back(P.Id);
		for (const Participant& P : ColB) M.ColB.push_back(P.Id);
	}

	/** Every vehicle of B is past every vehicle of A (B drives towards lower s). */
	bool MeetingDirector::Done() const
	{
		for (const Participant& A : ColA)
			for (const Participant& B : ColB)
				if (B.S + B.HalfLen > A.S - A.HalfLen - 1.0) return false;
		return true;
	}

	// ---- one meeting, one tick ----------------------------------------------------------------------------------------------------------

	void MeetingDirector::Run(Meeting& M, const PassingPlaces& PP, double Time)
	{
		const Participant A = ColA[0];
		const Participant B = ColB[0];
		M.Gap = B.S - A.S - A.HalfLen - B.HalfLen;

		// settled: every yielder stands at its spot - the meeting is decided, only the passing side still has to move (no swap, no
		// re-check: parked vehicles must never be told to move again by a looser fit)
		bSettled = M.Yielding >= 0 && !M.Targets.empty() && AllParked(M, PP);

		// escalation: stage from the time without progress; monotonic within a meeting
		const double Idle = Time - M.LastProgress;
		int St = 0;
		for (double T : Params.StageAfter)
			if (Idle >= T) ++St;
		if (A.bWaitingForOther && B.bWaitingForOther && Idle > 2.0) St = std::max(St, 3); // watchdog: each waits for the other
		if (St > M.Stage)
		{
			if (St >= 3 && M.Stage < 3 && !M.bFits && M.Swaps == 0 && !bSettled) M.bSwapWanted = true;
			M.Stage = St;
		}

		double WA = 0.0, WB = 0.0, HlA = 0.0, HlB = 0.0;
		bool bBike = false, bAnyPlayer = false;
		for (const Participant& P : ColA)
		{
			WA = Max(WA, P.Width());
			HlA = Max(HlA, P.HalfLen);
			bBike |= P.bTwoWheeler;
			bAnyPlayer |= P.bIsPlayer;
		}
		for (const Participant& P : ColB)
		{
			WB = Max(WB, P.Width());
			HlB = Max(HlB, P.HalfLen);
			bBike |= P.bTwoWheeler;
			bAnyPlayer |= P.bIsPlayer;
		}
		const double BaseClear = bAnyPlayer ? Max(Params.Clearance, Params.PlayerClearance) : Params.Clearance;
		const double Clear = (M.Stage >= 4 ? 0.1 : M.Stage >= 2 ? BaseClear * 0.5 : BaseClear) * (bBike ? 0.5 : 1.0);
		const double Margin = M.Stage >= 4 || bBike ? 0.05 : Params.EdgeMargin;
		M.Need = WA + WB + Clear + 2.0 * Margin;
		// The stretch where any pair of them would pass: where they will actually be side by side, not the whole stretch between
		// the two column rears. A pair (a, b) meets at a's position + fA x their distance, fA = A's share of the closing speed;
		// over every pair that is [rearA + fA (frontB - rearA), frontA + fA (rearB - frontA)]. fA is a guess from the speeds now,
		// so it is taken as a band (+-0.25), plus the lead-in. Bodies are rigid: the longer of the two counts.
		const double RearA = ColA.back().S - ColA.back().HalfLen, RearB = ColB.back().S + ColB.back().HalfLen;
		const double FrontA = A.S + A.HalfLen, FrontB = B.S - B.HalfLen;
		const double VA = Max(0.0, A.V), VB = Max(0.0, B.V);
		const double FA = VA + VB > 0.5 ? VA / (VA + VB) : 0.5;
		const double FLo = Clamp01(FA - 0.25), FHi = Clamp01(FA + 0.25);
		double Lo = Max(RearA, RearA + FLo * (FrontB - RearA) - 6.0), Hi = Min(RearB, FrontA + FHi * (RearB - FrontA) + 6.0);
		if (Hi < Lo)
		{
			Lo = RearA;
			Hi = RearB;
		}
		M.Width = PP.MinWidth(Lo, Hi, Max(HlA, HlB));

		// The player does not take the director's lines: whatever he actually leaves beside him is what the AI gets. If the AI cannot
		// get past where he really is, this is not a squeeze - the AI makes room (or asks him to).
		PlayerEdgeForA = NoValue;
		PlayerEdgeForB = NoValue;
		bool bPlayerFits = true;
		Participant Player;
		bool bPlayerInA = false, bHasPlayer = false;
		for (const Participant& P : ColA)
			if (P.bIsPlayer)
			{
				Player = P;
				bPlayerInA = true;
				bHasPlayer = true;
			}
		for (const Participant& P : ColB)
			if (P.bIsPlayer)
			{
				Player = P;
				bPlayerInA = false;
				bHasPlayer = true;
			}
		if (bHasPlayer)
		{
			const std::vector<Participant>& Ai = bPlayerInA ? ColB : ColA;
			const int DirAI = Ai[0].Dir;
			const double SignAI = -static_cast<double>(DirAI);
			const double WAI = bPlayerInA ? WB : WA, HlAI = bPlayerInA ? HlB : HlA, Body = Max(HlAI, Player.HalfLen);
			const double EdgeP = SignAI * Player.D + Player.HalfWidth; // his edge on the AI's side, metres from the centre line towards the AI
			if (bPlayerInA) PlayerEdgeForB = EdgeP;
			else PlayerEdgeForA = EdgeP;
			double Room = Unlimited;
			for (double X = Player.S - Player.HalfLen - HlAI; X <= Player.S + Player.HalfLen + HlAI + 0.01; X += PP.Spacing()) Room = Min(Room, PP.LimitBody(X, DirAI, Body) - EdgeP);
			bPlayerFits = Room >= WAI + Clear + 2.0 * Margin;
			// Still driving and well away: like any driver he will keep to his side, so the road decides, not the line he happens to be
			// on now - the agent's own rule still stops short of his actual band if he never moves over.
			if (!bPlayerFits && std::fabs(Player.V) > 1.0 && M.Gap > 30.0) bPlayerFits = true;
			if (!bPlayerFits) M.Width = Min(M.Width, Room + EdgeP + Player.HalfWidth); // what the pair really has, for the log
		}

		double Metric;
		const bool bFitsNow = M.Width >= M.Need || (M.bFits && M.Width >= M.Need - 0.25);
		if (!bSettled && bFitsNow && bPlayerFits) Metric = FitsPlans(M, PP, WA, WB, HlA, HlB, Clear, Margin);
		else Metric = YieldPlans(M, PP, WA, WB, HlA, HlB, Clear, Margin, A, B, Time);

		if (M.Stage >= 5 && !M.bRespawned) RespawnPlans(M, A, B, PP);
		else if (Idle >= Params.PhaseAfter && !M.bPhased && !M.bRespawned) PhasePlans(M, A, B, PP);

		// progress: the metric shrinks while things happen; a jump up means the plan changed (no credit)
		if (Metric < M.Metric - 0.3)
		{
			M.LastProgress = Time;
			M.Metric = Metric;
		}
		else if (Metric > M.Metric + 2.0)
		{
			M.Metric = Metric;
		}
	}

	bool MeetingDirector::AllParked(const Meeting& M, const PassingPlaces& PP) const
	{
		const std::vector<int>& Ids = M.Yielding == 0 ? M.ColA : M.ColB;
		for (int Id : Ids)
		{
			const auto ItT = M.Targets.find(Id);
			const auto ItP = ById.find(Id);
			if (ItT == M.Targets.end() || ItP == ById.end()) return false;
			if (!IsParked(ItP->second, ItT->second, PP, Params.EdgeMargin)) return false;
		}
		return true;
	}

	/** At the spot, standing, AND pulled in. The player has no parked line of his own. */
	bool MeetingDirector::IsParked(const Participant& P, double T, const PassingPlaces& PP, double Margin) const
	{
		if (std::fabs(P.S - T) >= 0.6 || std::fabs(P.V) >= 0.3) return false;
		if (P.bIsPlayer) return true;
		const double Line = ParkedLine(PP, P, T, Margin);
		return (P.D - Line) * P.Dir >= -0.3; // dir +1 parks on negative d: "at or beyond the line" = d <= line + 0.3
	}

	double MeetingDirector::FitsPlans(Meeting& M, const PassingPlaces& PP, double WA, double WB, double HlA, double HlB, double Clear, double Margin)
	{
		M.bFits = true;
		M.Yielding = -1;
		M.Targets.clear();
		const bool bTight = M.Width < M.Need + 1.6;
		const BrainRole Role = M.Stage >= 4 ? BrainRole::Crawl : bTight ? BrainRole::Squeeze : BrainRole::Pass;
		const double Speed = Role == BrainRole::Crawl ? Params.CrawlSpeed : Role == BrainRole::Squeeze ? Params.SqueezeSpeed : Unlimited;
		if (Params.bExplain) M.Why = Fmt("fits: %.1f m for %.1f m%s", M.Width, M.Need, bTight ? " (tight)" : "");
		double Progress = 0.0; // everybody's way along his own direction: shrinks while anyone still moves (followers too)

		auto Fit = [&](const Participant& P, double OtherW, double OtherHl, bool bLead)
		{
			double Line = SqueezeLine(PP, P, OtherW, OtherHl, Clear, Margin);
			const double SignMe = -static_cast<double>(P.Dir);
			double Cap = Speed;
			const double Lim = Max(0.0, PP.LimitBody(P.S, P.Dir, P.HalfLen) - P.HalfWidth - Margin);
			if (!P.bIsPlayer)
			{
				// beside the player: at least clear of his actual band, as far as the ground under my body allows
				const double PEdge = P.Dir == ColA[0].Dir ? PlayerEdgeForA : PlayerEdgeForB;
				if (!IsNaN(PEdge)) Line = SignMe * Min(Max(Line * SignMe, PEdge + Clear + P.HalfWidth), Lim);
				// never move TOWARDS a vehicle I am already alongside (the other column, or the player wherever he is): keep clear of
				// where it actually is; if that is not possible, stay on my line and stand still
				const std::vector<Participant>& Others = P.Dir == ColA[0].Dir ? ColB : ColA;
				for (int Q = -1; Q < static_cast<int>(Others.size()); ++Q)
				{
					Participant Y;
					if (Q < 0)
					{
						if (!bHasPlayerAll || PlayerAll.Road != P.Road || PlayerAll.Dir == P.Dir) continue;
						Y = PlayerAll;
					}
					else
					{
						Y = Others[static_cast<size_t>(Q)];
						if (Y.bIsPlayer) continue;
					}
					if (std::fabs(Y.S - P.S) > Y.HalfLen + P.HalfLen + 3.0) continue;
					const double Req = SignMe * Y.D + Y.HalfWidth + Clear + P.HalfWidth;
					if (Req <= Lim)
					{
						Line = SignMe * Max(Line * SignMe, Req);
					}
					else
					{
						Line = SignMe * Max(Max(Line * SignMe, P.D * SignMe), Lim);
						Cap = 0.0;
					}
				}
			}
			Plan Pl;
			Pl.Role = P.bIsPlayer ? BrainRole::Pass : Role;
			Pl.TargetS = NoValue;
			Pl.StopAtS = NoValue;
			Pl.DTarget = Line;
			Pl.SpeedCap = Cap;
			Pl.Clearance = Clear;
				Pl.Stage = M.Stage;
			Pl.Meeting = M.Id;
			Pl.bHonk = M.Stage >= 1 && bLead && !P.bIsPlayer;
			Pl.Why = M.Why;
			PlanMap[P.Id] = std::move(Pl);
		};

		for (size_t K = 0; K < ColA.size(); ++K)
		{
			Fit(ColA[K], WB, HlB, K == 0);
			Progress -= ColA[K].U();
		}
		for (size_t K = 0; K < ColB.size(); ++K)
		{
			Fit(ColB[K], WA, HlA, K == 0);
			Progress -= ColB[K].U();
		}
		return Progress;
	}

	/**
	 * Where to hold sideways: my own lane edge; where the lane alone does not give the two of us room, I go as far onto my lay-by /
	 * verge as needed and possible - the whole deficit if my side has it (no sharing: the other side does the same, so we never both
	 * count on the other's ground). Taken at the worst point of the stretch where the other vehicle can be alongside me (half a
	 * length each way), so both of us read the same answer even when one is in a lay-by and the other just past it; what the ground
	 * under my whole body allows now clamps it.
	 */
	double MeetingDirector::SqueezeLine(const PassingPlaces& PP, const Participant& P, double OtherW, double OtherHl, double Clear, double Margin) const
	{
		// both sides reckon with the same body length (the longer of the two), the same way the fit check does: then "my share" +
		// "his share" always covers the deficit wherever the fit check said we fit
		const double Body = Max(P.HalfLen, OtherHl), Span = P.HalfLen + OtherHl;
		double Onto = 0.0;
		for (double X = P.S - Span; X <= P.S + Span + 0.01; X += PP.Spacing())
		{
			const double Lane = PP.LaneLimitBody(X, Body), Lim = PP.LimitBody(X, P.Dir, Body);
			const double Deficit = P.Width() + OtherW + Clear + 2.0 * Margin - 2.0 * Lane;
			if (Deficit <= 0.0) continue;
			Onto = Max(Onto, Min(Lim - Lane, Deficit + 0.05));
		}
		return PP.EdgeD(P.S, P.Dir, P.HalfWidth, Onto, Margin, Body);
	}

	double MeetingDirector::YieldPlans(Meeting& M, const PassingPlaces& PP, double WA, double WB, double HlA, double HlB, double Clear, double Margin, const Participant& A,
		const Participant& B, double Time)
	{
		M.bFits = false;
		const double MaxRev = M.Stage >= 3 ? Params.MaxReverse * 5.0 : M.Stage >= 2 ? Params.MaxReverse * 2.0 : Params.MaxReverse; // a real stand-off: someone backs up however far
		std::string PrioWhy;
		int PrioReason = 0;
		const int Prio = Priority(A, B, PP.GetRoad(), Params.bExplain ? &PrioWhy : nullptr, &PrioReason);
		const double Extra = Clear + 2.0 * Margin;
		double Dummy = 0.0;
		std::string DummyWhy;

		// The player has pulled over and stopped where the other line gets past him: he is the one making room, whatever was decided
		// before. When the AI line has already parked, he may just be waiting for us to go: it takes over after 2 s of both standing.
		for (int Y = 0; Y < 2 && M.Yielding >= 0 && (!bSettled || Time - M.LastProgress > 2.0); ++Y)
		{
			const std::vector<Participant>& Col = Y == 0 ? ColA : ColB;
			if (Y == M.Yielding || !Col[0].bIsPlayer || std::fabs(Col[0].V) > 0.5) continue;
			const Participant& Other = Y == 0 ? B : A;
			const double WOther = Y == 0 ? WB : WA, HlOther = Y == 0 ? HlB : HlA;
			if (Assign(Col, false, Other, PP, MaxRev, Y == 0 ? BehindA : BehindB, WOther, HlOther, Extra, NoTargets, M.Stage, Dummy, TmpTargets, DummyWhy))
			{
				M.Yielding = Y;
				M.bBackward = false;
				CopyTargets(TmpTargets, M.Targets);
				if (Params.bExplain) M.Why = Fmt("the player has pulled over: %s passes him", Y == 0 ? "B" : "A");
			}
		}
		// keep the running decision while it is still possible (the vehicles are on their way to their spots)
		if (M.Yielding >= 0 && !M.bSwapWanted)
		{
			const std::vector<Participant>& Col = M.Yielding == 0 ? ColA : ColB;
			const Participant& Other = M.Yielding == 0 ? B : A;
			const double WOther = M.Yielding == 0 ? WB : WA, HlOther = M.Yielding == 0 ? HlB : HlA;
			if (Assign(Col, M.bBackward, Other, PP, MaxRev, M.Yielding == 0 ? BehindA : BehindB, WOther, HlOther, Extra, M.Targets, M.Stage, Dummy, TmpTargets, DummyWhy))
				CopyTargets(TmpTargets, M.Targets);
			else
				M.Yielding = -1;
		}
		if (M.Yielding < 0 || M.bSwapWanted)
		{
			// a stand-off is looked at twice a second, not every physics step (the search over 2 km of spots is the one expensive thing
			// here; nothing changes within half a second that a driver would react to anyway)
			if (M.Yielding < 0 && !M.bSwapWanted && Time < M.NextPlan) return HoldPlans(M, PP, A, B, Clear, Margin);
			M.NextPlan = Time + 0.5;
			double BestCost = Unlimited;
			int BestY = -1;
			bool bBestBack = false;
			std::string Reasons;
			for (int Y = 0; Y < 2; ++Y)
				for (int Bk = 0; Bk < 2; ++Bk)
				{
					const bool bBack = Bk == 1;
					const std::vector<Participant>& Col = Y == 0 ? ColA : ColB;
					const Participant& Other = Y == 0 ? B : A;
					const double WOther = Y == 0 ? WB : WA, HlOther = Y == 0 ? HlB : HlA;
					const std::unordered_map<int, double>& Existing = Y == M.Yielding ? M.Targets : NoTargets;
					double Cost = 0.0;
					std::string Why;
					if (!Assign(Col, bBack, Other, PP, MaxRev, Y == 0 ? BehindA : BehindB, WOther, HlOther, Extra, Existing, M.Stage, Cost, TmpTargets, Why))
					{
						if (Params.bExplain) Reasons += Fmt("%s%s: %s; ", Y == 0 ? "A" : "B", bBack ? "-back" : "-ahead", Why.c_str());
						continue;
					}
					// the side with right of way moves only when it is much cheaper; a pusher's side almost never (he does not stop for a bay either), and
					// the side a courteous driver waves through as rarely (he volunteers whenever he can; only when he cannot does the big one stop)
					if (Y == Prio) Cost = Cost * Params.PriorityCost * (PrioReason != 0 ? 4.0 : 1.0) + Params.TieBand;
					if (Col[0].bHeavy && PP.GetRoad().Grade(Col[0].S, Col[0].Dir) > 0.02) Cost *= 1.5; // a loaded truck hates stopping on a climb
					if (Col[0].bIsPlayer) Cost *= Params.PlayerCost;
					if (M.bSwapWanted && Y == M.Yielding) Cost += 1000.0; // we are swapping away from this side
					if (Cost < BestCost)
					{
						BestCost = Cost;
						BestY = Y;
						bBestBack = bBack;
						CopyTargets(TmpTargets, BestTargets);
					}
				}
			// the column with right of way does not give in to the PLAYER at once: it holds and honks first (stage 2 = 8 s) -- unless he flashed his
			// headlights ("I am coming through"): a claim nobody but a pusher argues with, the lead lets him through at once
			const bool bPlayerFlashed = Time - PlayerFlashAt < 3.0;
			if (BestY == Prio && BestY >= 0 && (BestY == 0 ? B : A).bIsPlayer && M.Stage < 2)
			{
				if (bPlayerFlashed && !(BestY == 0 ? A : B).bPushy)
				{
					if (Params.bExplain) PrioWhy = Fmt("%s lets the player through: he flashed", BestY == 0 ? "A" : "B");
				}
				else
				{
					BestY = -1;
					if (Params.bExplain) Reasons += "priority side waits for the player; ";
				}
			}
			if (BestY >= 0)
			{
				if (M.bSwapWanted && M.Yielding >= 0 && BestY != M.Yielding)
				{
					++M.Swaps;
					++SwapCount;
				}
				M.Yielding = BestY;
				M.bBackward = bBestBack;
				CopyTargets(BestTargets, M.Targets);
				if (Params.bExplain) M.Why = Fmt("%s %s (cost %.0f, %s)", BestY == 0 ? "A" : "B", bBestBack ? "reverses" : "pulls ahead", BestCost, PrioWhy.c_str());
			}
			else
			{
				M.Yielding = -1;
				M.Targets.clear();
				if (Params.bExplain) M.Why = "no room: " + Reasons;
			}
			M.bSwapWanted = false;
		}

		if (M.Yielding < 0) return HoldPlans(M, PP, A, B, Clear, Margin);

		const std::vector<Participant>& Yl = M.Yielding == 0 ? ColA : ColB;
		const std::vector<Participant>& Ps = M.Yielding == 0 ? ColB : ColA;
		const int DirY = Yl[0].Dir, DirP = Ps[0].Dir;
		const double BehindY = M.Yielding == 0 ? BehindA : BehindB;
		double Metric = 0.0;
		Unparked.clear();
		for (size_t K = 0; K < Yl.size(); ++K)
		{
			const Participant& P = Yl[K];
			const auto ItT = M.Targets.find(P.Id);
			const double T = ItT != M.Targets.end() ? ItT->second : P.S;
			const bool bParked = IsParked(P, T, PP, Margin);
			if (!bParked) Unparked.emplace_back(P, T);
			const BrainRole Role = P.bIsPlayer ? (bParked || !M.bBackward ? BrainRole::Pass : BrainRole::PlayerReverse)
				: bParked ? BrainRole::Wait : M.bBackward ? BrainRole::Reverse : BrainRole::PullAhead;
			double Cap = Unlimited;
			if (Role == BrainRole::Reverse)
			{
				// last vehicle first: I may only back up while there is room behind me (less than the spot spacing, so the last metre to
				// my own spot is always allowed once the one behind stands at his)
				const double RearU = P.U() - P.HalfLen;
				const double BehindFrontU = K + 1 < Yl.size() ? Yl[K + 1].U() + Yl[K + 1].HalfLen : IsNaN(BehindY) ? NegInf : BehindY * DirY;
				if (RearU - BehindFrontU < Params.ReverseRoom) Cap = 0.0;
				// ...and never while a vehicle of the passing line is already beside me (the player squeezed past before I reached my
				// spot): backing up then only drags me along him, and the meeting never ends because we both move the same way.
				for (const Participant& Q : Ps)
					if (std::fabs(Q.S - P.S) < Q.HalfLen + P.HalfLen + 3.0)
					{
						Cap = 0.0;
						break;
					}
			}
			Plan Pl;
			Pl.Role = Role;
			Pl.TargetS = T;
			Pl.StopAtS = T;
			Pl.DTarget = ParkedLine(PP, P, T, Margin);
			Pl.SpeedCap = Cap;
			Pl.Clearance = Clear;
				Pl.Stage = M.Stage;
			Pl.Meeting = M.Id;
			Pl.bHonk = M.Stage >= 3 && K == 0 && !P.bIsPlayer && !bSettled;
			Pl.Why = M.Why;
			PlanMap[P.Id] = std::move(Pl);
			if (!bParked) Metric += std::fabs(P.S - T);
		}
		// The passing column: everybody holds short of any vehicle still manoeuvring that he has not passed yet (the lead, and after a
		// swap a follower with a yielder between him and his lead); the hold line is 8 m before wherever that vehicle still is or will
		// be - its spot when it pulls ahead (so it can get there), its current front when it reverses (the passer creeps after it).
		// Then everybody lines up in the free band beside each parked vehicle and passes it at walking pace.
		for (size_t K = 0; K < Ps.size(); ++K)
		{
			const Participant& P = Ps[K];
			double Stop = NoValue, Cap = Unlimited, Hold = Unlimited;
			for (const auto& UP : Unparked)
			{
				const Participant& Y = UP.first;
				const double T = UP.second;
				const double NearU = Min(Y.S * DirP, T * DirP) - Y.HalfLen, FarU = Max(Y.S * DirP, T * DirP) + Y.HalfLen; // in MY frame (DirP may be -1)
				if (FarU > P.U() - P.HalfLen) Hold = Min(Hold, NearU - Params.HoldGap - P.HalfLen); // not past it yet
			}
			if (Hold < Unlimited)
			{
				Stop = Max(Hold, P.U()) * DirP; // creep behind them, never past the hold line (if already past it: stop here)
			}
			else
			{
				double Nearest = Unlimited;
				for (const Participant& Y : Yl) Nearest = Min(Nearest, std::fabs(Y.S - P.S) - Y.HalfLen - P.HalfLen);
				if (Nearest < 25.0) Cap = Params.PassSpeedNearParked;
			}
			Plan Pl;
			Pl.Role = BrainRole::Pass;
			Pl.TargetS = NoValue;
			Pl.StopAtS = Stop;
			Pl.DTarget = PassLine(PP, P, Yl, M, Clear, Margin);
			Pl.SpeedCap = Cap;
			Pl.Clearance = Clear;
				Pl.Stage = M.Stage;
			Pl.Meeting = M.Id;
			Pl.bHonk = (M.Stage >= 1 || P.bPushy) && K == 0 && !P.bIsPlayer && !bSettled; // a pusher leans on the horn from the start
			Pl.Why = M.Why;
			PlanMap[P.Id] = std::move(Pl);
			if (K == 0) Metric -= P.U(); // progress = yielders nearing their spots, or the passing lead moving on
		}
		return Metric;
	}

	/** A parked yielder: as far out as the ground allows along its whole length at the spot - lay-by and usable verge (never the cliff side: the limit is the road there). */
	double MeetingDirector::ParkedLine(const PassingPlaces& PP, const Participant& P, double Spot, double Margin) const
	{
		return PP.EdgeD(Spot, P.Dir, P.HalfWidth, 99.0, Margin, P.HalfLen);
	}

	/**
	 * The passer's line: its own lane edge, but beside a yielder (from 30 m before its spot or its current place until past it) the
	 * free band on the passer's left of that vehicle - using whichever of its parked line and its current line reaches further into
	 * my side - clamped to what the road allows where the passer is right now.
	 */
	double MeetingDirector::PassLine(const PassingPlaces& PP, const Participant& P, const std::vector<Participant>& Y, const Meeting& M, double Clear, double Margin) const
	{
		const double SignP = -static_cast<double>(P.Dir); // my left, as a sign on d
		double D = PP.EdgeD(P.S, P.Dir, P.HalfWidth, 0.0, Margin, P.HalfLen);
		for (const Participant& Yy : Y)
		{
			const auto ItT = M.Targets.find(Yy.Id);
			const double Spot = ItT != M.Targets.end() ? ItT->second : Yy.S;
			const double Along = (Spot - P.S) * P.Dir, AlongNow = (Yy.S - P.S) * P.Dir, Back = -(Yy.HalfLen + P.HalfLen + 2.0);
			if ((Along < Back || Along > 30.0) && (AlongNow < Back || AlongNow > 30.0)) continue;
			const double DY = ParkedLine(PP, Yy, Spot, Margin);
			const double Inner = Max(DY * SignP, Yy.D * SignP) + Yy.HalfWidth; // that vehicle's edge on my side, now or when parked
			D = SignP * Max(D * SignP, Inner + Clear + P.HalfWidth);
		}
		const double Lim = Max(0.0, PP.LimitBody(P.S, P.Dir, P.HalfLen) - P.HalfWidth - Margin); // what the ground under my whole body allows now
		return SignP * Min(D * SignP, Lim);
	}

	/** Nobody can make room (yet): both leads stop short of each other; the AI honks; the player is asked to back up. */
	double MeetingDirector::HoldPlans(Meeting& M, const PassingPlaces& PP, const Participant& A, const Participant& B, double Clear, double Margin)
	{
		auto Hold = [&](const std::vector<Participant>& Col, const Participant& Other, bool bIsA)
		{
			for (size_t K = 0; K < Col.size(); ++K)
			{
				const Participant& P = Col[K];
				const double Stop = bIsA ? Min(P.S, Other.S - Other.HalfLen - Params.HoldGap - P.HalfLen) : Max(P.S, Other.S + Other.HalfLen + Params.HoldGap + P.HalfLen);
				Plan Pl;
				Pl.Role = K == 0 ? BrainRole::Hold : BrainRole::Wait;
				Pl.TargetS = NoValue;
				Pl.StopAtS = K == 0 ? Stop : NoValue;
				Pl.DTarget = ParkedLine(PP, P, P.S, Margin);
				Pl.SpeedCap = K == 0 ? Unlimited : 0.0;
				Pl.Clearance = Clear;
				Pl.Stage = M.Stage;
				Pl.Meeting = M.Id;
				Pl.bHonk = (M.Stage >= 1 || P.bPushy) && K == 0 && !P.bIsPlayer;
				Pl.Why = M.Why;
				double Spot = NoValue;
				if (P.bIsPlayer && K == 0 && M.Stage >= 1 && FindBehind(PP, P, NoValue, Other.HalfLen, 2.0 * Other.HalfWidth + P.Width() + Params.Clearance + 2.0 * Margin, Params.MaxReverse, Spot))
				{
					Pl.Role = BrainRole::PlayerReverse;
					Pl.TargetS = Spot;
				}
				PlanMap[P.Id] = std::move(Pl);
			}
		};
		Hold(ColA, B, true);
		Hold(ColB, A, false);
		return M.Gap;
	}

	void MeetingDirector::RespawnPlans(Meeting& M, const Participant& A, const Participant& B, const PassingPlaces& PP)
	{
		auto CanGo = [](const std::vector<Participant>& Col)
		{
			for (const Participant& P : Col)
				if (P.bIsPlayer || P.bVisible) return false;
			return true;
		};
		const bool bA = CanGo(ColA), bB = CanGo(ColB);
		const std::vector<Participant>* Go = nullptr;
		if (bA && bB) Go = M.Yielding == 1 ? &ColB : M.Yielding == 0 ? &ColA : Priority(A, B, PP.GetRoad()) == 0 ? &ColB : &ColA;
		else if (bA) Go = &ColA;
		else if (bB) Go = &ColB;
		if (Go == nullptr)
		{
			if (Params.bExplain && M.Why.rfind("watchdog", 0) != 0) M.Why = "watchdog: stuck, both sides visible - " + M.Why;
			return;
		}
		for (const Participant& P : *Go)
		{
			Plan& Pl = PlanMap[P.Id];
			Pl.Role = BrainRole::Respawn;
			if (Params.bExplain) Pl.Why = "watchdog: respawn out of sight";
		}
		M.bRespawned = true;
		++RespawnCount;
	}

	/**
	 * Nothing has worked for a long time and each column has somebody in view (so nobody can be taken out unseen): the column that has to give way goes on through the
	 * other one. The player is never one of them (the AI never drives through the player, and the player is never made to drive through the AI).
	 */
	void MeetingDirector::PhasePlans(Meeting& M, const Participant& A, const Participant& B, const PassingPlaces& PP)
	{
		auto InView = [](const std::vector<Participant>& Col)
		{
			for (const Participant& P : Col)
				if (P.bIsPlayer || P.bVisible) return true;
			return false;
		};
		if (!InView(ColA) || !InView(ColB)) return; // a column can go unseen: the respawn rule (stage 5) does that
		if (bAnyPlayerInMeeting(ColA, ColB)) return;
		const std::vector<Participant>* Give = M.Yielding == 1 ? &ColB : M.Yielding == 0 ? &ColA : Priority(A, B, PP.GetRoad()) == 0 ? &ColB : &ColA;
		for (const Participant& P : *Give)
		{
			Plan& Pl = PlanMap[P.Id];
			Pl.Role = BrainRole::PhaseThrough;
			if (Params.bExplain) Pl.Why = "watchdog: stand-off in view, goes through";
		}
		M.bPhased = true;
		++PhaseCount;
	}

	// ---- spots ---------------------------------------------------------------------------------------------------------------------

	/**
	 * Spots for a whole column (lead first), ahead or behind, so that the other column (widest WOther, longest HlOther) gets past every
	 * member. Ahead: each goes as far as the first fitting stretch allows, bounded by the oncoming lead and the member in front.
	 * Behind: each backs up to the nearest fitting spot behind, bounded by the member in front and by whatever stands behind the
	 * column. Existing targets are kept while they still work.
	 */
	bool MeetingDirector::Assign(const std::vector<Participant>& Col, bool bBackward, const Participant& Other, const PassingPlaces& PP, double MaxRev, double BehindS, double WOther,
		double HlOther, double Extra, const std::unordered_map<int, double>& Existing, int Stage, double& OutCost, std::unordered_map<int, double>& Result, std::string& OutWhy) const
	{
		OutCost = 0.0;
		Result.clear();
		OutWhy.clear();
		const int Dir = Col[0].Dir;
		double PrevU = NoValue, PrevHl = 0.0;
		const double BoundBase = IsNaN(BehindS) ? NegInf : BehindS * Dir + 3.0; // nothing may stand closer than 3 m to the body behind
		// the player inside the line never moves for us: nobody ahead of him may be sent back past his front, and the ones behind him
		// chain from where he stands (a chain reversing into him was crash #1 of the first live soak)
		int PlayerIdx = -1;
		for (int K = 1; K < static_cast<int>(Col.size()); ++K)
			if (Col[static_cast<size_t>(K)].bIsPlayer)
			{
				PlayerIdx = K;
				break;
			}
		for (int K = 0; K < static_cast<int>(Col.size()); ++K)
		{
			const Participant& P = Col[static_cast<size_t>(K)];
			const double Hl = P.HalfLen, Need = P.Width() + WOther + Extra;
			double Spot = NoValue;
			// still rolling: he stands no sooner than his comfortable stopping distance ahead
			const double Roll = P.V > 0.5 ? P.V * P.V / (2.0 * Params.PlanBrake) : 0.0;
			if (K == 0 && P.bIsPlayer && !bBackward && std::fabs(P.V) < 0.5 && PP.SpotFits(P.S, Dir, Hl, HlOther, Need, 6.0, PlayerTuck(P)))
			{
				Result[P.Id] = P.S; // he has pulled over and stands: that is his spot, no cost
				PrevU = P.U();
				PrevHl = Hl;
				continue;
			}
			if (K == 0 && P.bIsPlayer && (!bBackward || Stage < 1))
			{
				if (Params.bExplain) OutWhy = "the player leads";
				return false;
			}
			if (K > 0 && P.bIsPlayer)
			{
				// he stays put: the option only works if the other column gets past him where and how he stands
				if (!PP.SpotFits(P.S, Dir, Hl, HlOther, Need, 6.0, PlayerTuck(P)))
				{
					if (Params.bExplain) OutWhy = "no room past the player where he stands";
					return false;
				}
				Result[P.Id] = P.S;
				PrevU = P.U();
				PrevHl = Hl;
				continue;
			}
			double BoundU = BoundBase;
			if (bBackward && PlayerIdx > 0 && K < PlayerIdx) BoundU = Max(BoundU, Col[static_cast<size_t>(PlayerIdx)].U() + Col[static_cast<size_t>(PlayerIdx)].HalfLen + 3.0);
			const double Tuck = P.bIsPlayer ? PlayerTuck(P) : NoValue; // a player asked to back up keeps his line
			auto Fits = [&](double U) { return PP.SpotFits(U * Dir, Dir, Hl, HlOther, Need, 6.0, Tuck); };
			if (!bBackward)
			{
				double UMax = K == 0 ? Other.S * Dir - Other.HalfLen - 2.0 - Hl : PrevU - PrevHl - Hl - Params.SpotSpacing;
				UMax = Min(UMax, P.U() + Params.MaxAhead);
				const double UStart = P.U();
				if (UMax < UStart) UMax = UStart;
				const auto ItT = Existing.find(P.Id);
				if (ItT != Existing.end() && ItT->second * Dir >= UStart - 0.6 && ItT->second * Dir <= UMax + 0.01 && Fits(ItT->second * Dir)) Spot = ItT->second * Dir;
				auto LastOfFirstRun = [&](double From)
				{
					double Found = NoValue;
					bool bInRun = false;
					for (double U = From; U <= UMax + 0.01; U += PP.Spacing())
					{
						if (Fits(U))
						{
							Found = U;
							bInRun = true;
						}
						else if (bInRun)
						{
							break;
						}
					}
					return Found;
				};
				if (IsNaN(Spot)) Spot = LastOfFirstRun(Min(UStart + Roll, UMax));
				if (IsNaN(Spot) && Roll > 0.0)
				{
					Spot = LastOfFirstRun(UStart); // only with a hard stop
					if (!IsNaN(Spot)) OutCost += Roll * Params.ReverseCost;
				}
				if (IsNaN(Spot))
				{
					if (Params.bExplain) OutWhy = Fmt("no spot ahead for #%d (needs %.1f m)", P.Id, Need);
					return false;
				}
				OutCost += Spot - P.U();
			}
			else
			{
				const double UHi = K == 0 ? P.U() : Min(P.U(), PrevU - PrevHl - Hl - Params.SpotSpacing);
				const double ULo = Max(P.U() - MaxRev, BoundU + Hl);
				const auto ItT = Existing.find(P.Id);
				if (ItT != Existing.end() && ItT->second * Dir <= UHi + 0.01 && ItT->second * Dir >= ULo - 0.01 && Fits(ItT->second * Dir)) Spot = ItT->second * Dir;
				if (IsNaN(Spot))
					for (double U = UHi; U >= ULo - 0.01; U -= PP.Spacing())
						if (Fits(U))
						{
							Spot = U;
							break;
						}
				if (IsNaN(Spot))
				{
					if (Params.bExplain)
					{
						if (BoundU > NegInf && P.U() - MaxRev < BoundU + Hl) OutWhy = Fmt("#%d blocked behind%s", P.Id, PlayerIdx > 0 && K < PlayerIdx ? " (the player)" : "");
						else OutWhy = Fmt("no spot behind for #%d within %.0f m", P.Id, MaxRev);
					}
					return false;
				}
				OutCost += (P.U() - Spot) * Params.ReverseCost + Roll * (1.0 + Params.ReverseCost); // roll on, stop, come back
			}
			Result[P.Id] = Spot * Dir;
			PrevU = Spot;
			PrevHl = Hl;
		}
		return true;
	}

	bool MeetingDirector::FindBehind(const PassingPlaces& PP, const Participant& P, double BehindS, double HlOther, double Need, double MaxRev, double& OutSpot) const
	{
		OutSpot = NoValue;
		const double BoundU = IsNaN(BehindS) ? NegInf : BehindS * P.Dir + 3.0;
		const double Tuck = P.bIsPlayer ? PlayerTuck(P) : NoValue;
		for (double U = P.U(); U >= Max(P.U() - MaxRev, BoundU + P.HalfLen); U -= PP.Spacing())
			if (PP.SpotFits(U * P.Dir, P.Dir, P.HalfLen, HlOther, Need, 6.0, Tuck))
			{
				OutSpot = U * P.Dir;
				return true;
			}
		return false;
	}

	/** 0 = column A has right of way, 1 = B: a driver who does not give way takes it (what happens on the road: the other one makes room), else
	 *  the climbing side, else the bigger vehicle, else the one driving with the road. */
	int MeetingDirector::Priority(const Participant& A, const Participant& B, const Road& TheRoad, std::string* OutWhy, int* OutReason) const
	{
		if (OutReason != nullptr) *OutReason = 0;
		if (A.bPushy != B.bPushy)
		{
			if (OutWhy != nullptr) *OutWhy = Fmt("%s pushes through: a driver who does not give way", A.bPushy ? "A" : "B");
			if (OutReason != nullptr) *OutReason = 1;
			return A.bPushy ? 0 : 1;
		}
		int Law = 0;
		const double G = (TheRoad.Grade(A.S, A.Dir) - TheRoad.Grade(B.S, B.Dir)) * 0.5; // + = A climbs
		const double Fa = A.HalfLen * A.HalfWidth, Fb = B.HalfLen * B.HalfWidth;
		if (Params.bUphillRightOfWay && std::fabs(G) > 0.015) Law = G > 0.0 ? 0 : 1;
		else if (std::fabs(Fa - Fb) > 0.25) Law = Fa > Fb ? 0 : 1;
		// practice on top of the law: a courteous driver of a small vehicle waves a bus, truck or the player's truck through whichever way it goes
		const Participant& Lead = Law == 0 ? A : B;
		const Participant& Other = Law == 0 ? B : A;
		if (Lead.bDefersToBig && !Lead.bHeavy && (Other.bHeavy || Other.bIsPlayer))
		{
			if (OutWhy != nullptr) *OutWhy = Fmt("%s waves the bigger vehicle through", Law == 0 ? "A" : "B");
			if (OutReason != nullptr) *OutReason = 2;
			return 1 - Law;
		}
		if (OutWhy != nullptr) *OutWhy = Fmt("%s has right of way", Law == 0 ? "A" : "B");
		return Law;
	}

	std::string MeetingDirector::Stats() const
	{
		std::string Out = Fmt("meetings %d (resolved %d, swaps %d, respawns %d)", static_cast<int>(MeetingList.size()), ResolvedCount, SwapCount, RespawnCount);
		for (const Meeting& M : MeetingList)
			Out += Fmt(" | #%d A%d/B%d gap %.0f w %.1f/%.1f st%d %s", M.Id, static_cast<int>(M.ColA.size()), static_cast<int>(M.ColB.size()), M.Gap, M.Width, M.Need, M.Stage, M.Why.c_str());
		return Out;
	}
}
