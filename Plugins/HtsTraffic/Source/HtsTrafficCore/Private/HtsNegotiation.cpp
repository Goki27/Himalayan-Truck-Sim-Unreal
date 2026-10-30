#include "HtsNegotiation.h"

#include <algorithm>
#include <cstdio>
#include <set>

namespace Hts
{
	namespace
	{
		std::string NegFmt(const char* F, double A = 0.0, double B = 0.0, double C = 0.0)
		{
			char Buf[256];
			std::snprintf(Buf, sizeof(Buf), F, A, B, C);
			return Buf;
		}
		/** Eye height of a driver: about 0.3 m under the roof, at most a truck cab's 2.5 m. */
		double NegEye(const VehicleEnvelope& E) { return Clamp(E.Height - 0.3, 1.0, 2.5); }
		bool NegAgentOk(const NegAgent& A)
		{
			return A.Env != nullptr && A.Env->IsValid() && std::isfinite(A.S) && std::isfinite(A.D) && std::isfinite(A.V) && (A.Dir == 1 || A.Dir == -1) &&
				std::isfinite(A.Rear.P.X) && std::isfinite(A.Rear.P.Y) && std::isfinite(A.Rear.Heading);
		}
		constexpr double NegSpotStep = 1.0;
	}

	const char* ToString(NegState S)
	{
		static const char* const Names[] = { "Drive", "Approach", "Hold", "PullIn", "Reverse", "Refuge", "Pass", "Recover", "Blocked" };
		const int I = static_cast<int>(S);
		return I >= 0 && I < 9 ? Names[I] : "?";
	}

	double PassingClearance(double V)
	{
		const double Vp = std::isfinite(V) ? std::fabs(V) : 0.0;
		return 0.3 + 0.7 * Clamp01((Vp - 2.0) / (40.0 / 3.6 - 2.0));
	}

	double PassingSpeedFor(double Clearance)
	{
		if (!(Clearance >= 0.3)) return 0.0;
		if (Clearance >= 1.0) return 40.0 / 3.6;
		return 2.0 + (Clearance - 0.3) / 0.7 * (40.0 / 3.6 - 2.0);
	}

	// ---- geometry ---------------------------------------------------------------------------------------------------------------------

	double Negotiator::NeedAt(const Corridor& C, const VehicleEnvelope& A, const VehicleEnvelope& B, double S) const
	{
		// the tightest bend within a vehicle length: a long vehicle still off-tracks for a wheelbase or two after the arc ends
		double R = Unlimited;
		const double Span = Max(A.Length(), B.Length());
		for (double X = S - Span; X <= S + Span + 1e-9; X += 1.0) R = Min(R, C.Radius(X));
		// both on their own half of the bend: the inner one runs on a quarter of the width inside the centre line (the tighter, wider-sweeping case for both)
		const double Reff = R >= Unlimited ? Unlimited : Max(0.1, R - C.Width(S) * 0.25);
		const double Oa = OffTracking(A, Reff), Ob = OffTracking(B, Reff);
		if (Oa >= Unlimited || Ob >= Unlimited) return Unlimited;
		const int I = C.R->Index(S);
		const double Ml = (C.R->DropLeftAtIndex(I) ? Params.DropMargin : Params.EdgeMargin) + Params.TrackAllowance;
		const double Mr = (C.R->DropRightAtIndex(I) ? Params.DropMargin : Params.EdgeMargin) + Params.TrackAllowance;
		return 2.0 * PassingHalfWidth(A, B) + Oa + 2.0 * PassingHalfWidth(B, A) + Ob + PassingClearance(0.0) + Ml + Mr;
	}

	double Negotiator::StretchMargin(const Corridor& C, const VehicleEnvelope& A, const VehicleEnvelope& B, double S0, double S1, bool bBays) const
	{
		if (!C.Valid() || !std::isfinite(S0) || !std::isfinite(S1)) return -Unlimited;
		const double Lo = Clamp(Min(S0, S1), 0.0, C.R->Length()), Hi = Clamp(Max(S0, S1), 0.0, C.R->Length());
		double Worst = Unlimited;
		for (double X = Lo; X <= Hi + 1e-9; X += NegSpotStep)
		{
			if (C.IsStructure(X)) return -1.0; // a one-vehicle structure: nobody meets on it
			// moving vehicles keep to the carriageway; bays count only for one that stands in them
			const double W = bBays ? C.Width(X) : C.LaneLimit(X, -1) + C.LaneLimit(X, 1);
			Worst = Min(Worst, W - NeedAt(C, A, B, X));
		}
		return Worst;
	}

	bool Negotiator::SpotFits(const Corridor& C, const VehicleEnvelope& Stopped, double S, int Dir, const VehicleEnvelope& Passer, double* OutMargin) const
	{
		if (!C.Valid() || !std::isfinite(S)) return false;
		const double Hl = Stopped.Length() * 0.5;
		if (S - Hl < 0.5 || S + Hl > C.R->Length() - 0.5) return false;
		for (double X = S - Hl; X <= S + Hl + 1e-9; X += NegSpotStep)
			if (C.IsNoStop(X)) return false;
		// alongside: the stopped body's length plus a metre each side for the passer's swing in and out
		double M = Unlimited;
		const int Own = Dir > 0 ? -1 : 1;
		for (double X = S - Hl - 1.0; X <= S + Hl + 1.0 + 1e-9; X += NegSpotStep)
		{
			if (C.IsStructure(X)) return false;
			double Far = Unlimited;
			for (double Y = X - Passer.Length(); Y <= X + Passer.Length() + 1e-9; Y += 1.0) Far = Min(Far, C.LaneLimit(Y, -Own));
			const double W = (Own < 0 ? C.LeftLimit(X) : C.RightLimit(X)) + Far;
			const int I = C.R->Index(X);
			const bool bDrop = Own < 0 ? C.R->DropLeftAtIndex(I) : C.R->DropRightAtIndex(I);
			const bool bBay = (Own < 0 ? C.R->BayLeftAtIndex(I) : C.R->BayRightAtIndex(I)) > 0.05;
			const double Extra = bBay ? Max(Params.RefugeEdgeMargin, bDrop ? Params.DropMargin : 0.0) - (bDrop ? Params.DropMargin : Params.EdgeMargin) - Params.TrackAllowance : 0.0;
			M = Min(M, W - NeedAt(C, Stopped, Passer, X) - Max(0.0, Extra));
		}
		if (OutMargin != nullptr) *OutMargin = M;
		return M >= 0.0;
	}

	std::vector<MeetingRecord> Negotiator::AllRecords() const
	{
		std::vector<MeetingRecord> Out = RecordList;
		for (const Live& M : LiveList) Out.push_back(M.Rec);
		return Out;
	}

	double Negotiator::RoomLeft(const Corridor& C, const NegAgent& Y, const VehicleEnvelope& Passer) const
	{
		if (Y.Env == nullptr || !C.Valid()) return -Unlimited;
		// the yielder's outline edge towards the passer (the passer drives on the yielder's right: +d for a yielder facing +1)
		Obb B = BodyBox(*Y.Env, Y.Rear, false);
		B.HalfW = PassingHalfWidth(*Y.Env, Passer);
		std::vector<Vec2> Pts;
		Outline(B, 0.5, Pts);
		double Worst = Unlimited;
		for (const Vec2& P : Pts)
		{
			double S = Y.S, D = 0.0;
			if (!C.Project(P, Y.S, 20.0, S, D)) return -Unlimited;
			const double Edge = D * Y.Dir; // towards the passer
			double Far = Unlimited; // the passer keeps to the carriageway, and to the narrowest of it within its own length
			for (double X = S - Passer.Length(); X <= S + Passer.Length() + 1e-9; X += 1.0) Far = Min(Far, Y.Dir > 0 ? C.LaneLimit(X, 1) : C.LaneLimit(X, -1));
			const int I = C.R->Index(S);
			const bool bDrop = Y.Dir > 0 ? C.R->DropRightAtIndex(I) : C.R->DropLeftAtIndex(I);
			double Rmin = Unlimited;
			for (double X = S - Passer.Length(); X <= S + Passer.Length() + 1e-9; X += 1.0) Rmin = Min(Rmin, C.Radius(X));
			const double Need = 2.0 * PassingHalfWidth(Passer, *Y.Env) + OffTracking(Passer, Max(0.1, Rmin)) + PassingClearance(0.0) + (bDrop ? Params.DropMargin : Params.EdgeMargin) + Params.TrackAllowance;
			Worst = Min(Worst, Far - Edge - Need);
		}
		return Worst;
	}

	double Negotiator::LineFor(const Corridor& C, const VehicleEnvelope& E, double S, int Dir, double Back, double Ahead, bool bBays, double KeepOff) const
	{
		// over the stretch the vehicle occupies (and looks ahead to): the room on my own (left) side and on the other side, each less the swept band's
		// extent on that side (a bend's inside takes the off-tracking), less the margin of that edge (a drop keeps more)
		const int Own = Dir > 0 ? -1 : 1;
		double AvailOwn = Unlimited, AvailOther = Unlimited;
		bool bDropOwn = false, bDropOther = false, bBayOwn = false;
		for (double X = -Back; X <= Ahead + 1e-9; X += 1.0)
		{
			const double Xs = S + X * Dir;
			double ExtOwn = 0.0, ExtOther = 0.0;
			SweptExtents(C, E, Xs, Dir, ExtOwn, ExtOther);
			const double LimOwn = bBays ? (Own < 0 ? C.LeftLimit(Xs) : C.RightLimit(Xs)) : C.LaneLimit(Xs, Own);
			const double LimOther = bBays ? (Own < 0 ? C.RightLimit(Xs) : C.LeftLimit(Xs)) : C.LaneLimit(Xs, -Own);
			AvailOwn = Min(AvailOwn, LimOwn - ExtOwn - (C.Blocked(Xs, Own) ? Params.BlockMargin : 0.0));
			AvailOther = Min(AvailOther, LimOther - ExtOther - (C.Blocked(Xs, -Own) ? Params.BlockMargin : 0.0));
			const int I = C.R->Index(Xs);
			bDropOwn |= Own < 0 ? C.R->DropLeftAtIndex(I) : C.R->DropRightAtIndex(I);
			bBayOwn |= (Own < 0 ? C.R->BayLeftAtIndex(I) : C.R->BayRightAtIndex(I)) > 0.05;
			bDropOther |= Own < 0 ? C.R->DropRightAtIndex(I) : C.R->DropLeftAtIndex(I);
		}
		const double Mo = (KeepOff < 0.0 && bBayOwn) ? Max(Params.RefugeEdgeMargin, bDropOwn ? Params.DropMargin : 0.0) : (bDropOwn ? Params.DropMargin : Params.EdgeMargin) + Params.TrackAllowance;
		const double Mt = (bDropOther ? Params.DropMargin : Params.EdgeMargin) + Params.TrackAllowance;
		const double Hi = AvailOwn - Mo, Lo = -(AvailOther - Mt);
		// a stretch too narrow for both margins keeps the middle of what there is
		const double Off = Lo > Hi ? 0.5 * (Lo + Hi) : Clamp(AvailOwn - Max(KeepOff, 0.0), Lo, Hi);
		return -Dir * Off;
	}

	double Negotiator::TuckLine(const Corridor& C, const VehicleEnvelope& E, double S, int Dir) const
	{
		const double Hl = E.Length() * 0.5;
		// KeepOff < 0 asks for exactly that margin on the own side (the refuge margin, a drop's margin if larger)
		return LineFor(C, E, S, Dir, Hl, Hl, true, -Max(Params.RefugeEdgeMargin, Params.DropMargin));
	}

	double Negotiator::PassLine(const Corridor& C, const VehicleEnvelope& E, double S, int Dir, bool bBays) const
	{
		return LineFor(C, E, S, Dir, E.Length() * 0.5, E.Length() * 0.5 + 30.0, bBays, 0.0);
	}

	double Negotiator::DriveLine(const Corridor& C, const VehicleEnvelope& E, double S, int Dir) const
	{
		// keep left, 0.5 m inside the own edge, looking a little ahead: a block, a narrowing or a bend is steered for before it is reached
		return LineFor(C, E, S, Dir, E.Length() * 0.5, E.Length() * 0.5 + 30.0, false, 0.5);
	}

	// ---- step -------------------------------------------------------------------------------------------------------------------------

	const NegAgent* Negotiator::Find(int Id) const
	{
		const auto It = Index.find(Id);
		return It == Index.end() ? nullptr : &AgentList[It->second];
	}

	const NegCommand& Negotiator::CommandFor(int Id) const
	{
		static const NegCommand None;
		const auto It = Commands.find(Id);
		return It == Commands.end() ? None : It->second;
	}

	void Negotiator::Set(int Id, NegState To, const NegCommand& Cmd, double Time)
	{
		NegCommand Next = Cmd;
		Next.State = To;
		const auto It = Commands.find(Id);
		const NegState From = It == Commands.end() ? NegState::Drive : It->second.State;
		if (From != To || It == Commands.end())
		{
			if (From != To) EventList.push_back(NegEvent{ Time, Id, From, To, Next.Why });
		}
		Commands[Id] = Next;
	}

	std::vector<int> Negotiator::Column(const NegAgent& Lead) const
	{
		std::vector<int> Out{ Lead.Id };
		const NegAgent* Last = &Lead;
		for (;;)
		{
			const NegAgent* Best = nullptr;
			double BestGap = Params.ColumnGap;
			for (const NegAgent& A : AgentList)
			{
				if (A.Dir != Lead.Dir || std::find(Out.begin(), Out.end(), A.Id) != Out.end()) continue;
				const double Gap = (Last->Back() - A.Front()) * Lead.Dir; // bumper gap behind the last member
				if (Gap >= -0.5 && Gap < BestGap)
				{
					BestGap = Gap;
					Best = &A;
				}
			}
			if (Best == nullptr) break;
			bool bBusy = false;
			for (const Live& M : LiveList)
				bBusy |= std::find(M.Rec.ColA.begin(), M.Rec.ColA.end(), Best->Id) != M.Rec.ColA.end() || std::find(M.Rec.ColB.begin(), M.Rec.ColB.end(), Best->Id) != M.Rec.ColB.end();
			if (bBusy) break;
			Out.push_back(Best->Id);
			Last = Best;
		}
		return Out;
	}

	void Negotiator::Step(const Corridor& C, const std::vector<NegAgent>& Agents, double Time)
	{
		AgentList.clear();
		Index.clear();
		SkippedCount = 0;
		if (!C.Valid()) return;
		for (const NegAgent& A : Agents)
		{
			if (!NegAgentOk(A) || Index.count(A.Id) != 0)
			{
				++SkippedCount;
				continue;
			}
			Index[A.Id] = AgentList.size();
			AgentList.push_back(A);
		}
		for (Live& M : LiveList) Run(C, M, Time);
		for (Live& M : LiveList)
			if (M.bDone) RecordList.push_back(M.Rec);
		LiveList.erase(std::remove_if(LiveList.begin(), LiveList.end(), [](const Live& M) { return M.bDone; }), LiveList.end());
		StartMeetings(C, Time);
		// everybody outside a meeting drives
		std::set<int> InMeeting;
		for (const Live& M : LiveList)
		{
			InMeeting.insert(M.Rec.ColA.begin(), M.Rec.ColA.end());
			InMeeting.insert(M.Rec.ColB.begin(), M.Rec.ColB.end());
		}
		for (const NegAgent& A : AgentList)
			if (InMeeting.count(A.Id) == 0)
			{
				NegCommand Cmd;
				Cmd.Why = "free";
				Set(A.Id, NegState::Drive, Cmd, Time);
			}
	}

	void Negotiator::StartMeetings(const Corridor& C, double Time)
	{
		std::set<int> Busy;
		for (const Live& M : LiveList)
		{
			Busy.insert(M.Rec.ColA.begin(), M.Rec.ColA.end());
			Busy.insert(M.Rec.ColB.begin(), M.Rec.ColB.end());
		}
		// facing pairs, nearest first, deterministic (sorted by id order of the agent list, which is the caller's order)
		struct Pair
		{
			double Gap;
			int A, B;
		};
		std::vector<Pair> Pairs;
		for (const NegAgent& A : AgentList)
		{
			if (A.Dir != 1 || Busy.count(A.Id) != 0) continue;
			const NegAgent* Near = nullptr;
			for (const NegAgent& B : AgentList)
			{
				if (B.Dir != -1 || Busy.count(B.Id) != 0 || B.S <= A.S) continue;
				if (Near == nullptr || B.S < Near->S) Near = &B;
			}
			if (Near == nullptr) continue;
			// A must be the front of its own line towards B (no +1 vehicle between them)
			bool bLead = true;
			for (const NegAgent& X : AgentList)
				if (X.Dir == 1 && X.Id != A.Id && X.S > A.S && X.S < Near->S) bLead = false;
			if (!bLead) continue;
			const double Gap = Near->Front() - A.Front();
			// far enough ahead for both to stop with room to choose a refuge: on snow or a descent that is more than the usual horizon (3.9)
			const double Sa = StoppingDistance(*A.Env, std::fabs(A.V), C.R->Grade(A.S, 1), C.Mu, Params.AlertReaction);
			const double Sb = StoppingDistance(*Near->Env, std::fabs(Near->V), C.R->Grade(Near->S, -1), C.Mu, Params.AlertReaction);
			const double Hz = Clamp(2.0 * (Sa + Sb) + 60.0, Params.Horizon, 400.0); // game policy: twice both stopping distances, so a refuge can still be reached
			if (Gap > Hz) continue;
			// in sight of each other over the terrain (or close enough to hear and see round the bend: 10 m)
			const bool bSee = Gap < 10.0 || (C.CanSee(A.S, A.D, NegEye(*A.Env), Near->S, Near->D, Near->Env->Height) && C.CanSee(Near->S, Near->D, NegEye(*Near->Env), A.S, A.D, A.Env->Height));
			if (!bSee) continue;
			Pairs.push_back(Pair{ Gap, A.Id, Near->Id });
		}
		std::stable_sort(Pairs.begin(), Pairs.end(), [](const Pair& X, const Pair& Y) { return X.Gap < Y.Gap; });
		for (const Pair& P : Pairs)
		{
			if (Busy.count(P.A) != 0 || Busy.count(P.B) != 0) continue;
			Live M;
			M.Rec.Id = NextMeeting++;
			M.Rec.LeadA = P.A;
			M.Rec.LeadB = P.B;
			M.Rec.ColA = Column(*Find(P.A));
			M.Rec.ColB = Column(*Find(P.B));
			M.Rec.Started = Time;
			M.LastProgress = Time;
			for (int Id : M.Rec.ColA) Busy.insert(Id);
			for (int Id : M.Rec.ColB) Busy.insert(Id);
			LiveList.push_back(M);
			Plan(C, LiveList.back(), Time, false);
		}
	}

	bool Negotiator::SideOption(const Corridor& C, const std::vector<int>& Col, const std::vector<int>& Other, bool bRecover, Live& M, std::map<int, double>& Spots,
		std::map<int, double>& Lines, bool& bReverse, double& Cost, std::string& Why, ReverseResult& Rev) const
	{
		(void)M;
		Spots.clear();
		Lines.clear();
		bReverse = false;
		Cost = Unlimited;
		const NegAgent* Lead = Find(Col[0]);
		const NegAgent* OLead = Find(Other[0]);
		if (Lead == nullptr || OLead == nullptr)
		{
			Why = "missing";
			return false;
		}
		for (int Id : Col)
			if (Find(Id) != nullptr && Find(Id)->bPlayer)
			{
				Why = "the player's side: the AI does not command the player";
				return false;
			}
		const int Dir = Lead->Dir;
		const double Mu = C.Mu;
		auto FitsAll = [&](const NegAgent& Me, double S, double* Margin)
		{
			double Worst = Unlimited;
			for (int Id : Other)
			{
				const NegAgent* P = Find(Id);
				if (P == nullptr) continue;
				double Mg = 0.0;
				if (!SpotFits(C, *Me.Env, S, Me.Dir, *P->Env, &Mg)) return false;
				Worst = Min(Worst, Mg);
			}
			if (Margin != nullptr) *Margin = Worst;
			return true;
		};
		// the passer's lead must be able to stop short of the zone of the yielder's lead: its stop line, in its own direction
		auto PasserCanHold = [&](double SpotS, double YHl)
		{
			const double StopS = SpotS - OLead->Dir * (YHl + Params.HoldGap);
			const double Dist = (StopS - OLead->Front()) * OLead->Dir;
			const double Need = StoppingDistance(*OLead->Env, std::fabs(OLead->V), C.R->Grade(OLead->S, OLead->Dir), Mu, Params.AlertReaction);
			return Dist >= Need;
		};

		// 1. forward: each member to the nearest spot ahead it can still stop in, lead first, members behind it in order
		{
			bool bOk = true;
			double PrevU = Unlimited, PrevHl = 0.0, MaxDist = 0.0;
			std::string Fail;
			const double OFrontU = OLead->Front() * Dir;
			for (size_t K = 0; K < Col.size() && bOk; ++K)
			{
				const NegAgent* A = Find(Col[K]);
				if (A == nullptr)
				{
					bOk = false;
					break;
				}
				const double Hl = A->HalfLen();
				const double Reach = StoppingDistance(*A->Env, std::fabs(A->V), C.R->Grade(A->S, Dir), Mu, Params.AlertReaction);
				const double U0 = A->S * Dir + (std::fabs(A->V) < 0.3 ? 0.0 : Reach);
				double UMax = OFrontU - Hl - Params.HoldGap;
				if (K > 0) UMax = Min(UMax, PrevU - PrevHl - Hl - Params.SpotGap);
				bool bFound = false;
				for (double U = U0; U <= UMax + 1e-9; U += NegSpotStep)
				{
					const double S = U * Dir;
					// moving into it, the body needs a lead-in of 1.5 wheelbases inside the refuge to tuck in before it stops
					const bool bLeadIn = std::fabs(A->V) < 0.3 || FitsAll(*A, S - Dir * 1.5 * A->Env->Wheelbase, nullptr);
					bool bExit = true;
					for (double X = 0.0; X <= Hl + 2.0 * A->Env->Wheelbase + 3.0 && bExit; X += 1.0) bExit = !C.Blocked(S + Dir * X, Dir > 0 ? -1 : 1);
					if (bLeadIn && bExit && FitsAll(*A, S, nullptr) && (K > 0 || PasserCanHold(S, Hl)))
					{
						// within this run of fitting spots: the one with the most room for the passer (the full-width part, not a taper), the deeper on a tie
						double Best = U, BestM = -Unlimited, PlateauFrom = U;
						for (double Ud = U; Ud <= UMax + 1e-9; Ud += NegSpotStep)
						{
							double Mg = 0.0;
							bool bOut = true;
							for (double X = 0.0; X <= Hl + 2.0 * A->Env->Wheelbase + 3.0 && bOut; X += 1.0) bOut = !C.Blocked(Ud * Dir + Dir * X, Dir > 0 ? -1 : 1);
							if (!bOut || !FitsAll(*A, Ud * Dir, &Mg) || (K == 0 && !PasserCanHold(Ud * Dir, Hl))) break;
							if (Mg > BestM + 0.01)
							{
								BestM = Mg;
								PlateauFrom = Ud;
								Best = Ud;
							}
							else if (Mg >= BestM - 0.01) Best = Ud;
						}
						// the middle of the stretch with the most room: lead-in behind it, room to pull out ahead of it
						U = std::round(0.5 * (PlateauFrom + Best));
						Spots[A->Id] = U * Dir;
						Lines[A->Id] = TuckLine(C, *A->Env, U * Dir, Dir);
						PrevU = U;
						PrevHl = Hl;
						MaxDist = Max(MaxDist, U - A->S * Dir);
						bFound = true;
						break;
					}
				}
				if (!bFound)
				{
					bOk = false;
					Fail = NegFmt("no refuge ahead for member %.0f within %.0f m", static_cast<double>(K), Max(0.0, UMax - U0));
				}
			}
			if (bOk)
			{
				// time to get there at a moderate 5 m/s plus stopping and tucking in (rough, used only to compare)
				Cost = MaxDist / 5.0 + 3.0;
				Why = NegFmt("pull in ahead (%.0f m)", MaxDist);
				return true;
			}
			Why = Fail;
			Spots.clear();
			Lines.clear();
		}

		// 2. reverse: one vehicle only (a column backing up together is not attempted: known limitation)
		if (Col.size() > 1)
		{
			Why += NegFmt("; a column of %.0f would have to reverse (not attempted)", static_cast<double>(Col.size()));
			return false;
		}
		const VehicleEnvelope& E = *Lead->Env;
		const double MaxRev = bRecover ? Params.MaxReverseRecover : (E.IsHeavy() ? Params.MaxReverseHeavy : Params.MaxReverseCar);
		const double Speed = E.IsHeavy() ? Params.ReverseSpeedHeavy : Params.ReverseSpeedCar;
		int Tried = 0;
		bool bInRun = false;
		std::string LastWhy = "no refuge behind";
		for (double Back = 0.0; Back <= MaxRev + 1e-9 && Tried < 3; Back += NegSpotStep)
		{
			const double S = Lead->S - Dir * Back;
			const bool bFits = FitsAll(*Lead, S, nullptr);
			if (!bFits)
			{
				bInRun = false;
				continue;
			}
			if (bInRun) continue; // one plan per run of fitting spots: its nearest end
			bInRun = true;
			bool bRoomNow = Back < 0.5;
			for (int Id : Other)
				if (bRoomNow && Find(Id) != nullptr && RoomLeft(C, *Lead, *Find(Id)->Env) < 0.0) bRoomNow = false;
			if (bRoomNow)
			{
				// it already stands in a refuge, tucked in far enough: it only has to stay
				Spots[Lead->Id] = S;
				Lines[Lead->Id] = TuckLine(C, E, S, Dir);
				Cost = 3.0;
				Why = "stands in a refuge";
				return true;
			}
			// within this run: the spot with the most room for the passer, and at least 1.5 wheelbases in from the run's near end so it can tuck in on the way
			double TargetS = S, BestM = -Unlimited;
			for (double In = 0.0; Back + In <= MaxRev + 1e-9; In += NegSpotStep)
			{
				double Mg = 0.0;
				const double X = S - Dir * In;
				if (!FitsAll(*Lead, X, &Mg)) break;
				const bool bDeepEnough = In >= 1.5 * E.Wheelbase;
				if (Mg > BestM + 0.01 || (Mg >= BestM - 0.01 && bDeepEnough && (TargetS - S) * -Dir < 1.5 * E.Wheelbase))
				{
					BestM = Max(BestM, Mg);
					TargetS = X;
				}
			}
			ReverseRequest Q;
			Q.Env = E;
			Q.Start = Lead->Rear;
			Q.Dir = Dir;
			Q.TargetS = TargetS;
			Q.TargetD = TuckLine(C, E, TargetS, Dir);
			Q.MaxDistance = MaxRev + E.Length();
			Q.Speed = Speed;
			Q.EdgeMargin = Params.EdgeMargin;
			Q.DropMargin = Params.DropMargin;
			for (const NegAgent& X : AgentList)
			{
				if (X.Id == Lead->Id) continue;
				Obb B = BodyBox(*X.Env, X.Rear, true);
				B.Owner = X.Id;
				Q.Obstacles.push_back(B);
			}
			++Tried;
			ReverseResult R = PlanReverse(C, Q);
			for (int Deeper = 0; R.bFeasible && Deeper < 4; ++Deeper)
			{
				NegAgent End = *Lead;
				End.Rear = R.End;
				End.S = BodyS(C, E, R.End, Q.TargetS);
				bool bRoom = true;
				for (int Id : Other)
					if (Find(Id) != nullptr && RoomLeft(C, End, *Find(Id)->Env) < 0.0) bRoom = false;
				if (bRoom) break;
				// it would end not tucked in: a few metres further in, if that still fits
				const double Next = Q.TargetS - Dir * 3.0;
				if (!FitsAll(*Lead, Next, nullptr) || std::fabs(Next - Lead->S) > MaxRev)
				{
					R.bFeasible = false;
					R.Reason = "the reverse ends without leaving room for the other vehicle";
					break;
				}
				Q.TargetS = Next;
				Q.TargetD = TuckLine(C, E, Next, Dir);
				TargetS = Next;
				R = PlanReverse(C, Q);
			}
			if (R.bFeasible)
			{
				Spots[Lead->Id] = TargetS;
				Lines[Lead->Id] = R.Line;
				bReverse = true;
				Rev = R;
				Cost = R.Distance / Speed + 5.0;
				Why = NegFmt("reverse %.0f m (min edge margin %.2f m)", R.Distance, R.MinEdgeMargin);
				return true;
			}
			LastWhy = "reverse infeasible: " + R.Reason;
			Rev = R;
		}
		Why += "; " + LastWhy + NegFmt(" (limit %.0f m)", MaxRev);
		return false;
	}

	void Negotiator::Plan(const Corridor& C, Live& M, double Time, bool bRecover)
	{
		MeetingRecord& R = M.Rec;
		const NegAgent* A = Find(R.LeadA);
		const NegAgent* B = Find(R.LeadB);
		if (A == nullptr || B == nullptr) return;
		// 1. both fit side by side over the whole stretch where they can be alongside (every pair of the two columns)
		const NegAgent* LastA = Find(R.ColA.back());
		const NegAgent* LastB = Find(R.ColB.back());
		const double S0 = (LastA != nullptr ? LastA : A)->Back(), S1 = (LastB != nullptr ? LastB : B)->Back();
		double Margin = Unlimited;
		for (int Ia : R.ColA)
			for (int Ib : R.ColB)
			{
				const NegAgent* X = Find(Ia);
				const NegAgent* Y = Find(Ib);
				if (X != nullptr && Y != nullptr) Margin = Min(Margin, StretchMargin(C, *X->Env, *Y->Env, S0, S1, false));
			}
		R.FitMargin = Margin;
		M.Yielders.clear();
		M.Passers.clear();
		M.Spot.clear();
		M.Line.clear();
		M.bReversing.clear();
		if (Margin >= 0.0)
		{
			R.bFits = true;
			R.YieldSide = -1;
			R.Rule = "both fit: actual width covers both swept envelopes and the clearance";
			M.Passers = R.ColA;
			M.Passers.insert(M.Passers.end(), R.ColB.begin(), R.ColB.end());
			NegCommand Cmd;
			Cmd.Meeting = R.Id;
			Cmd.SpeedCap = PassingSpeedFor(Margin + PassingClearance(0.0));
			Cmd.Why = NegFmt("fits with %.2f m to spare: keep left, pass at %.1f m/s", Margin, Cmd.SpeedCap);
			for (int Id : M.Passers) Set(Id, NegState::Pass, Cmd, Time);
			return;
		}
		R.bFits = false;
		// 2. options of each side
		std::map<int, double> SpotsA, LinesA, SpotsB, LinesB;
		bool bRevA = false, bRevB = false;
		double CostA = Unlimited, CostB = Unlimited;
		std::string WhyA, WhyB;
		ReverseResult RevA, RevB;
		const bool bOkA = SideOption(C, R.ColA, R.ColB, bRecover, M, SpotsA, LinesA, bRevA, CostA, WhyA, RevA);
		const bool bOkB = SideOption(C, R.ColB, R.ColA, bRecover, M, SpotsB, LinesB, bRevB, CostB, WhyB, RevB);
		R.OptionA = (bOkA ? "can: " : "cannot: ") + WhyA;
		R.OptionB = (bOkB ? "can: " : "cannot: ") + WhyB;
		int Side = -1;
		if (!bOkA && !bOkB)
		{
			R.bBlocked = true;
			R.Rule = bRecover ? "no feasible manoeuvre even with the recovery reversing limit" : "no feasible manoeuvre";
			R.Outcome = "blocked: A " + R.OptionA + " | B " + R.OptionB;
			M.BlockedAt = Time;
			NegCommand Cmd;
			Cmd.Meeting = R.Id;
			Cmd.SpeedCap = 0.0;
			Cmd.Why = R.Outcome;
			for (int Id : R.ColA) Set(Id, NegState::Blocked, Cmd, Time);
			for (int Id : R.ColB) Set(Id, NegState::Blocked, Cmd, Time);
			return;
		}
		R.bBlocked = false;
		const int Previous = R.YieldSide;
		// 3. the right-of-way model (Docs/TRAFFIC_RIGHT_OF_WAY.md), first rule that decides wins
		const double Mid = 0.5 * (A->S + B->S);
		// a re-plan keeps the side that was already making room while it still can (no oscillation, 3.10)
		if (bRecover && Previous == 0 && bOkA) { Side = 0; R.Rule = "latched: A keeps making room (re-plan)"; }
		if (bRecover && Previous == 1 && bOkB) { Side = 1; R.Rule = "latched: B keeps making room (re-plan)"; }
		if (Side < 0 && bOkA != bOkB)
		{
			Side = bOkA ? 0 : 1;
			R.Rule = std::string("feasibility: only ") + (bOkA ? "A" : "B") + " can make room";
		}
		if (Side < 0)
		{
			// R2: the side whose own lane is obstructed between it and the other gives way (game policy, common practice)
			auto LaneBlocked = [&](const NegAgent& X, const NegAgent& Y)
			{
				const int Own = X.Dir > 0 ? -1 : 1;
				for (double S = Min(X.S, Y.S); S <= Max(X.S, Y.S); S += 1.0)
					if (C.Blocked(S, Own)) return true;
				return false;
			};
			const bool bBa = LaneBlocked(*A, *B), bBb = LaneBlocked(*B, *A);
			if (bBa != bBb)
			{
				Side = bBa ? 0 : 1;
				R.Rule = std::string("obstruction: ") + (bBa ? "A" : "B") + "'s own lane is blocked, it gives way (game policy)";
			}
		}
		if (Side < 0)
		{
			// R3: a lead already on a one-vehicle structure or a no-stopping stretch goes on (Reg 22: no stopping there; it entered first)
			const bool bInA = C.IsNoStop(A->S), bInB = C.IsNoStop(B->S);
			if (bInA != bInB)
			{
				Side = bInA ? 1 : 0;
				R.Rule = std::string("entered first: ") + (bInA ? "A" : "B") + " is on a stretch where stopping is not allowed (Reg 22), the other gives way";
			}
		}
		if (Side < 0 && bRevA != bRevB)
		{
			Side = bRevA ? 1 : 0;
			R.Rule = std::string("refuge ahead: ") + (bRevA ? "B" : "A") + " makes room without reversing (Reg 18: reversing only as far as needed)";
		}
		if (Side < 0 && Max(CostA, CostB) > Params.TimeRatio * Min(CostA, CostB))
		{
			Side = CostA < CostB ? 0 : 1;
			R.Rule = NegFmt("time: A needs %.0f s, B %.0f s; the quicker makes room (game policy, ratio over %.1f)", CostA, CostB, Params.TimeRatio);
		}
		if (Side < 0)
		{
			const double Gr = C.R->Grade(Mid, 1); // + = A climbs
			if (std::fabs(Gr) >= Params.FlatGrade)
			{
				Side = Gr > 0.0 ? 1 : 0;
				R.Rule = NegFmt("Reg 21(1): the downhill vehicle gives way (grade %.1f %%)", std::fabs(Gr) * 100.0) + (Gr > 0.0 ? ", B descends" : ", A descends");
			}
		}
		if (Side < 0)
		{
			if (std::fabs(CostA - CostB) > 0.1 * Max(CostA, CostB))
			{
				Side = CostA < CostB ? 0 : 1;
				R.Rule = NegFmt("level road: the quicker manoeuvre (A %.0f s, B %.0f s)", CostA, CostB);
			}
			else
			{
				Side = A->Env->MassKg() <= B->Env->MassKg() ? 0 : 1;
				R.Rule = "level road, equal effort: the lighter vehicle gives way (game policy)";
			}
		}
		R.YieldSide = Side;
		M.Yielders = Side == 0 ? R.ColA : R.ColB;
		M.Passers = Side == 0 ? R.ColB : R.ColA;
		M.Spot = Side == 0 ? SpotsA : SpotsB;
		M.Line = Side == 0 ? LinesA : LinesB;
		R.bReverse = Side == 0 ? bRevA : bRevB;
		R.Rev = Side == 0 ? RevA : RevB;
		R.RefugeS = M.Spot.count(M.Yielders[0]) != 0 ? M.Spot[M.Yielders[0]] : NoValue;
		for (int Id : M.Yielders)
		{
			const NegAgent* Y = Find(Id);
			if (Y == nullptr || M.Spot.count(Id) == 0) continue;
			NegCommand Cmd;
			Cmd.Meeting = R.Id;
			Cmd.TargetS = M.Spot[Id];
			Cmd.TargetD = M.Line[Id];
			Cmd.Why = R.Rule;
			const bool bRev = R.bReverse && Id == M.Yielders[0];
			M.bReversing[Id] = bRev;
			Cmd.SpeedCap = bRev ? (Y->Env->IsHeavy() ? Params.ReverseSpeedHeavy : Params.ReverseSpeedCar) : Unlimited;
			Set(Id, bRev ? NegState::Reverse : NegState::PullIn, Cmd, Time);
		}
		// the passers hold short of the yielder lead's zone (and short of where it stands now), never on a no-stopping stretch
		const NegAgent* YLead = Find(M.Yielders[0]);
		const NegAgent* PLead = Find(M.Passers[0]);
		if (YLead != nullptr && PLead != nullptr)
		{
			const int Pd = PLead->Dir;
			const double Hl = YLead->HalfLen();
			double StopU = Min((R.RefugeS - Pd * (Hl + Params.HoldGap)) * Pd, (YLead->S - Pd * (Hl + Params.HoldGap)) * Pd);
			for (int K = 0; K < 200; ++K)
			{
				bool bClear = true;
				for (double X = StopU - PLead->Env->Length(); X <= StopU + 1e-9; X += 1.0) bClear &= !C.IsNoStop(X * Pd);
				if (bClear) break;
				StopU -= 1.0;
			}
			NegCommand Cmd;
			Cmd.Meeting = R.Id;
			Cmd.StopAtS = StopU * Pd;
			Cmd.Why = std::string("hold: ") + (Side == 0 ? "A" : "B") + " makes room (" + R.Rule + ")";
			for (int Id : M.Passers)
			{
				Cmd.bHonk = false;
				Set(Id, NegState::Hold, Cmd, Time);
			}
		}
	}

	void Negotiator::Run(const Corridor& C, Live& M, double Time)
	{
		MeetingRecord& R = M.Rec;
		for (int Id : R.ColA)
			if (Find(Id) == nullptr) M.bDone = true;
		for (int Id : R.ColB)
			if (Find(Id) == nullptr) M.bDone = true;
		if (M.bDone)
		{
			R.Ended = Time;
			R.Outcome = "ended: a member left the road";
			return;
		}
		// clearance between the two columns while alongside (boxes over the mirrors where mirrors meet the other's body)
		for (int Ia : R.ColA)
			for (int Ib : R.ColB)
			{
				const NegAgent* X = Find(Ia);
				const NegAgent* Y = Find(Ib);
				const bool bAlongside = std::fabs(X->S - Y->S) < X->HalfLen() + Y->HalfLen() + 1.0;
				if (!bAlongside) continue;
				Obb Bx = BodyBox(*X->Env, X->Rear, false), By = BodyBox(*Y->Env, Y->Rear, false);
				Bx.HalfW = PassingHalfWidth(*X->Env, *Y->Env);
				By.HalfW = PassingHalfWidth(*Y->Env, *X->Env);
				R.MinClearance = Min(R.MinClearance, Distance(Bx, By));
			}

		// blocked: re-check now and then (the world may have changed: someone behind left)
		if (R.bBlocked)
		{
			if (Time - M.BlockedAt >= Params.BlockedRecheck)
			{
				++R.Replans;
				Plan(C, M, Time, true);
				M.BlockedAt = Time;
				M.LastProgress = Time;
			}
			return;
		}

		// yielders reaching their refuge
		bool bAllParked = true;
		for (int Id : M.Yielders)
		{
			const NegAgent* Y = Find(Id);
			const NegCommand& Cur = CommandFor(Id);
			if (Cur.State == NegState::Refuge) continue;
			bool bThere = M.Spot.count(Id) != 0 && std::fabs(Y->S - M.Spot[Id]) < 1.0 && std::fabs(Y->V) < 0.2;
			// parked means: the passers actually get by where it stands (verify, do not assume the tuck)
			for (int P : M.Passers)
				if (bThere && Find(P) != nullptr && RoomLeft(C, *Y, *Find(P)->Env) < 0.0) bThere = false;
			if (bThere)
			{
				NegCommand Cmd = Cur;
				Cmd.SpeedCap = 0.0;
				Cmd.Why = "in the refuge, waiting";
				Set(Id, NegState::Refuge, Cmd, Time);
			}
			else bAllParked = false;
		}
		// the passers go once every yielder stands in its refuge (or straight away when both fit)
		double ClearU = -Unlimited; // the passers are through once their rear is past the far end of the other column
		const std::vector<int>& Others = R.YieldSide == 0 ? R.ColA : R.ColB;
		bool bAllThrough = true;
		for (int Id : M.Passers)
		{
			const NegAgent* P = Find(Id);
			const NegCommand& Cur = CommandFor(Id);
			const std::vector<int>& Opp = R.bFits ? (std::find(R.ColA.begin(), R.ColA.end(), Id) != R.ColA.end() ? R.ColB : R.ColA) : Others;
			ClearU = -Unlimited;
			for (int O : Opp)
			{
				const NegAgent* X = Find(O);
				ClearU = Max(ClearU, (X->S + P->Dir * X->HalfLen()) * P->Dir);
			}
			const bool bThrough = P->Back() * P->Dir > ClearU + 1.0;
			if (bThrough)
			{
				if (Cur.State != NegState::Drive)
				{
					NegCommand Cmd;
					Cmd.Why = "passed";
					Set(Id, NegState::Drive, Cmd, Time);
				}
				continue;
			}
			bAllThrough = false;
			if (!R.bFits && Cur.State == NegState::Hold && bAllParked)
			{
				// the narrowest point it passes the parked yielders at decides the speed: clearance by speed, never less than 0.3 m
				double Mg = Unlimited;
				for (int Y : M.Yielders)
				{
					const NegAgent* Ya = Find(Y);
					double Sm = 0.0;
					SpotFits(C, *Ya->Env, Ya->S, Ya->Dir, *P->Env, &Sm);
					Mg = Min(Mg, Sm);
				}
				NegCommand Cmd;
				Cmd.Meeting = R.Id;
				Cmd.SpeedCap = Max(PassingSpeedFor(Max(0.0, Mg) + PassingClearance(0.0)), 1.0);
				Cmd.Why = NegFmt("the way is clear: pass at %.1f m/s (spare width %.2f m)", Cmd.SpeedCap, Mg);
				Set(Id, NegState::Pass, Cmd, Time);
			}
		}
		if (bAllThrough)
		{
			for (int Id : M.Yielders)
			{
				NegCommand Cmd;
				Cmd.Why = "the other side has passed: resume";
				Set(Id, NegState::Drive, Cmd, Time);
			}
			R.Ended = Time;
			R.Outcome = "passed";
			M.bDone = true;
			return;
		}

		// execution that cannot complete is re-planned at once (3.10: detect infeasible manoeuvres), not after the watchdog: a yielder standing still past its
		// spot (it could not stop in time: snow, a descent) or standing at it without leaving the passer room (it could not tuck in)
		if (Time - M.LastReplan > 3.0)
			for (int Id : M.Yielders)
			{
				const NegAgent* Y = Find(Id);
				const NegCommand& Cur = CommandFor(Id);
				if (M.Spot.count(Id) == 0 || std::fabs(Y->V) >= 0.2 || (Cur.State != NegState::PullIn && Cur.State != NegState::Reverse)) continue;
				const double Past = (Y->S - M.Spot[Id]) * Y->Dir * (Cur.State == NegState::Reverse ? -1.0 : 1.0);
				bool bStuck = Past > 1.0;
				if (!bStuck && std::fabs(Y->S - M.Spot[Id]) < 1.0)
					for (int P : M.Passers)
						if (Find(P) != nullptr && RoomLeft(C, *Y, *Find(P)->Env) < 0.0) bStuck = true;
				if (!bStuck) continue;
				M.LastReplan = Time;
				++R.Replans;
				Plan(C, M, Time, true);
				return;
			}

		// progress: yielders closing on their spots, passers moving through
		double Metric = 0.0;
		for (int Id : M.Yielders)
		{
			const NegAgent* Y = Find(Id);
			if (M.Spot.count(Id) != 0) Metric += std::fabs(Y->S - M.Spot[Id]);
		}
		for (int Id : M.Passers)
		{
			const NegAgent* P = Find(Id);
			Metric += Max(0.0, 1000.0 - P->S * P->Dir);
		}
		if (Metric < M.Metric - 0.3)
		{
			M.Metric = Metric;
			M.LastProgress = Time;
		}
		else if (Metric > M.Metric + 5.0) M.Metric = Metric;
		// waiting in a refuge for a passer that is coming is progress enough only while it moves; a stand-still is caught here
		if (Time - M.LastProgress > Params.ProgressTimeout)
		{
			++R.Replans;
			M.LastProgress = Time;
			M.Metric = Unlimited;
			if (R.Replans > Params.MaxReplans)
			{
				R.bBlocked = true;
				M.BlockedAt = Time;
				R.Outcome = NegFmt("blocked: no progress after %.0f re-plans", static_cast<double>(R.Replans - 1));
				NegCommand Cmd;
				Cmd.Meeting = R.Id;
				Cmd.SpeedCap = 0.0;
				Cmd.Why = R.Outcome;
				for (int Id : R.ColA) Set(Id, NegState::Blocked, Cmd, Time);
				for (int Id : R.ColB) Set(Id, NegState::Blocked, Cmd, Time);
				return;
			}
			NegCommand Cmd;
			Cmd.Meeting = R.Id;
			Cmd.SpeedCap = 0.0;
			Cmd.Why = "no progress: re-plan";
			for (int Id : R.ColA) Set(Id, NegState::Recover, Cmd, Time);
			for (int Id : R.ColB) Set(Id, NegState::Recover, Cmd, Time);
			Plan(C, M, Time, true);
		}
	}
}
