#include "HtsMeetingDirector.h"

#include <cstdarg>
#include <cstdio>
#include <set>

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
		const int I = static_cast<int>(Role);
		return I >= 0 && I < 11 ? Names[I] : "?";
	}

	bool MeetingDirector::Meeting::Has(int Id2) const
	{
		for (int X : ColA)
			if (X == Id2) return true;
		for (int X : ColB)
			if (X == Id2) return true;
		return false;
	}

	VehicleEnvelope EnvelopeFromSize(double Length, double Width, bool bHeavy, bool bTwoWheeler)
	{
		VehicleEnvelope E = ClassEnvelope(bTwoWheeler ? VehicleClass::Motorbike : bHeavy ? (Length > 9.0 ? VehicleClass::RigidTruck : VehicleClass::Bus) : VehicleClass::Car);
		if (!(Length > 0.5) || !(Width > 0.2) || !std::isfinite(Length) || !std::isfinite(Width)) return E;
		// the class proportions (overhangs, wheelbase) stretched to this length; the width as given, the mirrors as far out as the class has them
		const double K = Length / E.Length();
		E.Wheelbase *= K;
		E.FrontOverhang *= K;
		E.RearOverhang *= K;
		E.MirrorWidth = Width + (E.MirrorWidth - E.Width);
		E.Track *= Width / E.Width;
		E.Width = Width;
		E.Name += " (from size)";
		E.Source = "class preset scaled to the vehicle's length and width";
		return E;
	}

	const Plan& MeetingDirector::PlanFor(int Id) const
	{
		static const Plan None;
		const auto It = PlanMap.find(Id);
		return It == PlanMap.end() ? None : It->second;
	}

	Plan MeetingDirector::ToPlan(const Corridor& C, const Negotiator& N, const NegAgent& A) const
	{
		const NegCommand& Cmd = N.CommandFor(A.Id);
		Plan Pl;
		if (Cmd.State == NegState::Drive) return Pl;
		const VehicleEnvelope& E = *A.Env;
		const double Hl = E.Length() * 0.5;
		Pl.Meeting = Cmd.Meeting;
		Pl.bHonk = Cmd.bHonk;
		Pl.SpeedCap = Cmd.SpeedCap;
		Pl.Clearance = PassingClearance(std::fabs(A.V));
		if (Params.bExplain) Pl.Why = Cmd.Why;
		// a line into a refuge only once the whole body (and a little ahead) is beside it, as the planner and the reverse plan assumed
		auto Clamped = [&](double D, double Back, double Ahead) { return C.ClampLine(A.S - A.Dir * Back, A.S + A.Dir * Ahead, D, E.Width * 0.5, ControlEdgeMargin); };
		switch (Cmd.State)
		{
		case NegState::Approach:
		case NegState::Hold:
			Pl.Role = BrainRole::Hold;
			Pl.StopAtS = Cmd.StopAtS;
			break;
		case NegState::Pass:
			Pl.Role = BrainRole::Pass;
			Pl.DTarget = std::isfinite(Cmd.TargetD) ? Cmd.TargetD : N.PassLine(C, E, A.S, A.Dir, Cmd.bUseRefuges); // a line of its own: the breaker's creep past
			break;
		case NegState::PullIn:
			Pl.Role = BrainRole::PullAhead;
			Pl.TargetS = Cmd.TargetS;
			Pl.DTarget = Clamped(Cmd.TargetD, Hl, Hl + Clamp((Cmd.TargetS - A.S) * A.Dir, 0.0, 10.0)); // looks ahead only as far as it still goes
			break;
		case NegState::Reverse:
			Pl.Role = BrainRole::Reverse;
			Pl.TargetS = Cmd.TargetS;
			Pl.DTarget = Clamped(Cmd.TargetD, Hl + Clamp((A.S - Cmd.TargetS) * A.Dir, 0.0, 10.0), Hl);
			break;
		case NegState::Refuge:
			Pl.Role = BrainRole::Wait;
			Pl.DTarget = Cmd.TargetD;
			Pl.SpeedCap = 0.0;
			break;
		case NegState::Recover:
		case NegState::Blocked:
			// stand where it is (Wait: speed 0). Not Hold with the front as the stop line: that line moves with the vehicle and lets it creep on.
			Pl.Role = BrainRole::Wait;
			Pl.DTarget = A.D;
			Pl.SpeedCap = 0.0;
			Pl.bBlocked = Cmd.State == NegState::Blocked;
			break;
		default:
			break;
		}
		return Pl;
	}

	void MeetingDirector::Step(const std::vector<Participant>& All, const PlacesFn& PlacesOf, double Time)
	{
		PlanMap.clear();
		MeetingList.clear();
		HintNow = PlayerHint();
		Skipped = 0;
		std::map<int, std::vector<NegAgent>> PerRoad;
		std::set<int> Seen;
		for (const Participant& P : All)
		{
			if (P.Road < 0) continue; // not on a road (inside a junction): nothing to meet there, and not a bad number
			// a size no vehicle has (negative, or wider than a road) is bad data like a NaN; zero falls back to the class preset
			const bool bSize = std::isfinite(P.HalfLen) && std::isfinite(P.HalfWidth) && P.HalfLen >= 0.0 && P.HalfWidth >= 0.0 && P.HalfLen <= 15.0 && P.HalfWidth <= 3.0;
			const bool bOk = std::isfinite(P.S) && std::isfinite(P.D) && std::isfinite(P.V) && (P.Dir == 1 || P.Dir == -1) && bSize && Seen.count(P.Id) == 0;
			if (!bOk)
			{
				++Skipped;
				continue;
			}
			Seen.insert(P.Id);
			const VehicleEnvelope* E = P.Env;
			if (E == nullptr || !E->IsValid())
			{
				auto It = MadeEnvs.find(P.Id);
				const double L = 2.0 * P.HalfLen, W = 2.0 * P.HalfWidth;
				if (It == MadeEnvs.end() || std::fabs(It->second.Length() - L) > 0.01 || std::fabs(It->second.Width - W) > 0.01)
					It = MadeEnvs.insert_or_assign(P.Id, EnvelopeFromSize(L, W, P.bHeavy, P.bTwoWheeler)).first;
				E = &It->second;
			}
			NegAgent A;
			A.Id = P.Id;
			A.Env = E;
			A.S = P.S;
			A.D = P.D;
			A.Dir = P.Dir;
			A.V = P.V; // along its own direction, which is its heading
			A.bPlayer = P.bIsPlayer;
			PerRoad[P.Road].push_back(A);
		}
		// forget the made envelopes of vehicles that are gone
		for (auto It = MadeEnvs.begin(); It != MadeEnvs.end();)
			It = Seen.count(It->first) == 0 ? MadeEnvs.erase(It) : std::next(It);

		for (auto& [RoadId, Agents] : PerRoad)
		{
			const PassingPlaces* PP = PlacesOf ? PlacesOf(RoadId) : nullptr;
			if (PP == nullptr)
			{
				Negotiators.erase(RoadId); // the road is gone (streamed out): its meetings with it; a road that comes back starts afresh
				continue;
			}
			Corridor C;
			C.R = &PP->GetRoad();
			C.Mu = Params.Mu;
			for (NegAgent& A : Agents) A.Rear = PoseOnRoad(C, *A.Env, A.S, A.D, A.Dir);
			Negotiator& N = Negotiators[RoadId];
			N.Params = Params.Negotiation;
			N.IdSource = &NextMeetingId;
			N.Step(C, Agents, Time);
			for (const NegAgent& A : Agents)
			{
				if (A.bPlayer) continue; // the player is never commanded
				Plan Pl = ToPlan(C, N, A);
				if (Pl.Role == BrainRole::Pass && std::isfinite(Pl.SpeedCap))
				{
					// the passing speed is for beside the other column: before it the passer brakes down to it at a comfortable rate (AASHTO Green Book 2018
					// 3.2.2: 3.4 m/s2, comfortable for most drivers), not crawl the whole approach. Against a moving column the gap closes from both ends: half of it.
					double Gap = Unlimited;
					for (const MeetingRecord& R : N.AllRecords()) // the live meetings too
					{
						if (R.Id != Pl.Meeting) continue;
						const bool bInA = std::find(R.ColA.begin(), R.ColA.end(), A.Id) != R.ColA.end();
						for (int Oid : bInA ? R.ColB : R.ColA)
							for (const NegAgent& O : Agents)
								if (O.Id == Oid)
								{
									const double G = (O.S - A.S) * A.Dir - A.HalfLen() - O.HalfLen();
									Gap = Min(Gap, std::fabs(O.V) > 0.3 ? 0.5 * G : G);
								}
					}
					if (Gap < Unlimited) Pl.SpeedCap = std::sqrt(Pl.SpeedCap * Pl.SpeedCap + 2.0 * 3.4 * Max(0.0, Gap - 2.0));
				}
				if (Pl.Role != BrainRole::None) PlanMap[A.Id] = Pl;
			}
			for (const MeetingRecord& R : N.Records())
			{
				if (R.Outcome == "passed") ++ResolvedCount;
				if (R.bBlocked || R.Outcome.rfind("blocked", 0) == 0) ++BlockedCount;
			}
			N.ClearFinished();
			for (const MeetingRecord& R : N.AllRecords())
			{
				Meeting M;
				M.Id = R.Id;
				M.Road = RoadId;
				M.LeadA = R.LeadA;
				M.LeadB = R.LeadB;
				M.ColA = R.ColA;
				M.ColB = R.ColB;
				M.Yielding = R.YieldSide;
				M.bBackward = R.bReverse;
				M.bFits = R.bFits;
				M.bBlocked = R.bBlocked;
				M.Replans = R.Replans;
				M.Started = R.Started;
				M.Margin = IsNaN(R.FitMargin) ? 0.0 : R.FitMargin;
				double SA = 0.0, SB = 0.0, Ha = 0.0, Hb = 0.0;
				for (const NegAgent& A : Agents)
				{
					if (A.Id == R.LeadA) { SA = A.S; Ha = A.HalfLen(); }
					if (A.Id == R.LeadB) { SB = A.S; Hb = A.HalfLen(); }
				}
				M.Gap = (SB - Hb) - (SA + Ha);
				M.Width = Unlimited;
				for (double X = Min(SA, SB); X <= Max(SA, SB) + 1e-9; X += 2.0) M.Width = Min(M.Width, C.LaneLimit(X, -1) + C.LaneLimit(X, 1));
				if (M.Width == Unlimited) M.Width = 0.0;
				M.Need = M.Width - M.Margin;
				if (R.YieldSide >= 0 && !IsNaN(R.RefugeS)) M.Targets[R.YieldSide == 0 ? R.LeadA : R.LeadB] = R.RefugeS;
				if (Params.bExplain) M.Why = R.Rule + (R.Outcome.empty() ? std::string() : " | " + R.Outcome);
				MeetingList.push_back(M);
				if (R.HintPlayer != 0 && IsNaN(R.Ended) && !HintNow.bActive)
					for (const NegAgent& A : Agents)
						if (A.Id == R.HintPlayer)
						{
							HintNow.bActive = true;
							HintNow.Meeting = R.Id;
							HintNow.Road = RoadId;
							HintNow.TargetS = R.HintS;
							HintNow.bReverse = R.bHintReverse;
							HintNow.Distance = std::fabs(R.HintS - A.S);
							HintNow.Why = R.HintPlayer == R.LeadA ? R.OptionA : R.OptionB;
						}
				// a meeting nobody can end, with the player in it: he is told, never left standing in silence (6 Dec 2026 playtest)
				if (!HintNow.bActive && IsNaN(R.Ended) && (R.bBlocked || R.Outcome.rfind("blocked", 0) == 0))
					for (const NegAgent& A : Agents)
					{
						if (!A.bPlayer) continue;
						const bool bIn = std::find(R.ColA.begin(), R.ColA.end(), A.Id) != R.ColA.end() || std::find(R.ColB.begin(), R.ColB.end(), A.Id) != R.ColB.end();
						if (!bIn) continue;
						HintNow.bActive = true;
						HintNow.bBlocked = true;
						HintNow.bReverse = true;
						HintNow.Meeting = R.Id;
						HintNow.Road = RoadId;
						HintNow.Why = R.Outcome;
					}
				// the player in a meeting the other side is solving: the negotiation would hold him (he is never commanded, so the HUD tells him to wait)
				if (!HintNow.bActive && IsNaN(R.Ended) && !R.bBlocked && R.YieldSide >= 0)
					for (const NegAgent& A : Agents)
					{
						if (!A.bPlayer || N.CommandFor(A.Id).State != NegState::Hold) continue;
						const bool bInA = std::find(R.ColA.begin(), R.ColA.end(), A.Id) != R.ColA.end();
						if (!bInA && std::find(R.ColB.begin(), R.ColB.end(), A.Id) == R.ColB.end()) continue;
						HintNow.bActive = true;
						HintNow.bWait = true;
						HintNow.Meeting = R.Id;
						HintNow.Road = RoadId;
						HintNow.Why = N.CommandFor(A.Id).Why;
						for (const NegAgent& O : Agents)
							if (O.Id == (bInA ? R.LeadB : R.LeadA) && O.Env != nullptr)
							{
								HintNow.bOtherHeavy = O.Env->IsHeavy();
								HintNow.bOtherBus = O.Env->Class == VehicleClass::Bus;
								HintNow.bOtherTwoWheeler = O.Env->bTwoWheeler;
							}
					}
			}
			for (NegEvent& Ev : N.TakeEvents()) Recent.push_back(std::move(Ev));
		}
		// a road nobody is on any more forgets its negotiation
		for (auto It = Negotiators.begin(); It != Negotiators.end();)
			It = PerRoad.count(It->first) == 0 ? Negotiators.erase(It) : std::next(It);
		if (Recent.size() > 256) Recent.erase(Recent.begin(), Recent.begin() + static_cast<std::ptrdiff_t>(Recent.size() - 256));
	}

	std::string MeetingDirector::Stats() const
	{
		std::string Out = Fmt("meetings %d (resolved %d, blocked %d)", static_cast<int>(MeetingList.size()), ResolvedCount, BlockedCount);
		for (const Meeting& M : MeetingList)
			Out += Fmt(" | #%d A%d/B%d gap %.0f w %.1f/%.1f %s", M.Id, static_cast<int>(M.ColA.size()), static_cast<int>(M.ColB.size()), M.Gap, M.Width, M.Need, M.Why.c_str());
		return Out;
	}
}
