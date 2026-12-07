#include "HtsJunction.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>

namespace Hts
{
	std::string Fmt(const char* Format, ...);

	const char* ToString(JunctionVerdict::Reason R)
	{
		static const char* const Names[] = { "none", "signal", "stop sign", "occupied", "priority", "exit blocked", "committed" };
		const size_t I = static_cast<size_t>(R);
		return I < sizeof(Names) / sizeof(Names[0]) ? Names[I] : "?";
	}

	void JunctionControl::Init(const Network& InNet, const JunctionParams& InParams)
	{
		Net = &InNet;
		Params = InParams;
		const RoadGraph& G = InNet.Graph();
		SignalOf.assign(static_cast<size_t>(InNet.ConnectorCount()), -1);
		PhaseOf.assign(static_cast<size_t>(InNet.ConnectorCount()), -1);
		for (size_t S = 0; S < G.Signals.size(); ++S)
			for (size_t P = 0; P < G.Signals[S].Phases.size(); ++P)
				for (int GraphK : G.Signals[S].Phases[P].Connectors)
				{
					const int K = InNet.NetConnectorOfGraph(GraphK); // the phases name connectors of the graph; one inside a merged road has none here
					if (K >= 0 && K < static_cast<int>(SignalOf.size()))
					{
						SignalOf[static_cast<size_t>(K)] = static_cast<int>(S);
						PhaseOf[static_cast<size_t>(K)] = static_cast<int>(P);
					}
				}
		Verdicts.clear();
		Waits.clear();
		StepCount = 0;
		StopCount = 0;
		LongestWaitSeen = 0.0;
	}

	bool JunctionControl::IsSignalised(int Connector) const
	{
		return Connector >= 0 && Connector < static_cast<int>(SignalOf.size()) && SignalOf[static_cast<size_t>(Connector)] >= 0;
	}

	SignalColor JunctionControl::ColorOf(int Connector, double Time) const
	{
		if (!IsSignalised(Connector)) return SignalColor::Green;
		const GraphSignal& S = Net->Graph().Signals[static_cast<size_t>(SignalOf[static_cast<size_t>(Connector)])];
		const GraphPhase& P = S.Phases[static_cast<size_t>(PhaseOf[static_cast<size_t>(Connector)])];
		if (!(S.Cycle > 0.0) || !IsFinite(Time)) return SignalColor::Red;
		const double T = std::fmod(Time, S.Cycle);
		double Rel = T - P.Start;
		if (Rel < 0.0) Rel += S.Cycle;
		if (Rel < P.Green) return SignalColor::Green;
		if (Rel < P.Green + P.Amber) return SignalColor::Amber;
		return SignalColor::Red;
	}

	const JunctionVerdict& JunctionControl::VerdictFor(int VehicleId) const
	{
		const auto It = Verdicts.find(VehicleId);
		return It != Verdicts.end() ? It->second : NoVerdict;
	}

	double JunctionControl::ToEndOf(const JunctionVehicle& V) const
	{
		const Road& R = Net->RoadOf(V.RoadId);
		return V.Dir > 0 ? R.Length() - V.S : V.S;
	}

	/** Time to cover Dist from speed V with acceleration A up to VMax; a vehicle that is already at VMax or faster keeps its speed (it is not assumed to brake). */
	double JunctionControl::TravelTime(double Dist, double V, double A, double VMax)
	{
		if (!(Dist > 0.0)) return 0.0;
		V = Max(V, 0.0);
		VMax = Max(VMax, 0.5);
		if (V >= VMax) return Dist / V;
		A = Max(A, 0.3);
		const double Da = (VMax * VMax - V * V) / (2.0 * A); // distance needed to reach VMax
		if (Dist <= Da) return (-V + std::sqrt(V * V + 2.0 * A * Dist)) / A;
		return (VMax - V) / A + (Dist - Da) / VMax;
	}

	/** The speed a vehicle may carry through a connector: what the connector allows, or less when the driver wants less. */
	double JunctionControl::ThroughSpeed(const JunctionVehicle& V, const NetConnector& C)
	{
		double Limit = C.VmaxMs;
		if (IsFinite(V.VWanted)) Limit = Min(Limit, V.VWanted);
		return Max(Limit, 3.0);
	}

	bool JunctionControl::IsCommitted(const JunctionVehicle& V) const
	{
		// committed = it can no longer stop before the line itself (the setback is where to wait when that can still be reached, see EffectiveSetback)
		const double StopMark = ToEndOf(V) - V.HalfLen - Params.StopMargin;
		return V.V > 1.5 && StopMark < V.V * V.V / (2.0 * Max(V.MaxBrake, 1.0)) + 0.5;
	}

	double JunctionControl::EffectiveSetback(const JunctionVehicle& V, const NetConnector& C) const
	{
		const double Mark = ToEndOf(V) - V.HalfLen - Params.StopMargin - C.Setback;
		return V.V <= 1.5 || Mark >= V.V * V.V / (2.0 * Max(V.MaxBrake, 1.0)) + 0.5 ? C.Setback : 0.0; // too late for the setback mark: it stops at the line
	}

	bool JunctionControl::IsClaimed(const JunctionVehicle& V) const
	{
		const auto It = Waits.find(V.Id);
		return It != Waits.end() && It->second.ClaimUntil > Now;
	}

	bool JunctionControl::IsBlocked(int VehicleIndex, int ExceptId) const
	{
		for (int Guard = 0; Guard < 64; ++Guard)
		{
			const int L = LeaderOf[static_cast<size_t>(VehicleIndex)];
			if (L < 0) return false;
			const int LeaderId = (*Vs)[static_cast<size_t>(L)].Id;
			if ((*Vs)[static_cast<size_t>(L)].Who() == ExceptId) return true;
			if ((*Vs)[static_cast<size_t>(L)].bHeld && !IsCommitted((*Vs)[static_cast<size_t>(L)])) return true;
			// the leader's verdict of this step when it has one, else what it was held by at the last step
			const auto It = Verdicts.find(LeaderId);
			if (It != Verdicts.end())
			{
				if (It->second.bStop) return true;
			}
			else
			{
				const auto Wt = Waits.find(LeaderId);
				if (Wt != Waits.end() && Wt->second.BlockedSince >= 0.0 && !Wt->second.bGranted) return true;
			}
			VehicleIndex = L;
		}
		return false;
	}

	bool JunctionControl::IsAheadOnTheExitRoad(const JunctionVehicle& X, const NetConnector& FC) const
	{
		if (X.bGhost || X.RoadId != FC.ToRoad || Net->IsConnectorRoad(X.RoadId)) return false;
		const int ExitDir = FC.ToEnd == 0 ? 1 : -1;
		if (X.Dir != ExitDir) return false;
		const double Len = Net->RoadOf(X.RoadId).Length();
		const double FromMouth = ExitDir > 0 ? X.S : Len - X.S;
		if (FromMouth < 0.0) return false;
		return ToEndOf(X) - X.HalfLen > Params.BehindSkipDistance;
	}

	/** Every vehicle is reckoned the same way, its own included, as accelerating from its speed towards the speed it may carry: a vehicle that goes
	 *  first because it can be through before the other arrives has the speed profile the other expects of it. */
	double JunctionControl::ArrivalEta(const JunctionVehicle& V, const NetConnector& C, double Arc) const
	{
		const double FrontToEnd = Max(0.0, ToEndOf(V) - V.HalfLen);
		return TravelTime(FrontToEnd + Arc, V.V, V.Accel, ThroughSpeed(V, C)) + (V.V < 0.5 ? Params.StartUpDelay : 0.0);
	}

	double JunctionControl::LatestEta(const JunctionVehicle& V, double Dist) const
	{
		return Max(Dist, 0.0) / Max(V.V, 1.5) + (V.V < 0.5 ? Params.StartUpDelay : 0.0);
	}

	double JunctionControl::InsideEta(const JunctionVehicle& V, const NetConnector& C, double Arc) const
	{
		return TravelTime(Max(0.0, Arc - (V.S + V.HalfLen)), V.V, V.Accel, ThroughSpeed(V, C)) + (V.V < 0.5 ? Params.StartUpDelay : 0.0);
	}

	NetZone JunctionControl::ZoneFor(const JunctionVehicle& A, int ConnectorA, const JunctionVehicle& B, int ConnectorB) const
	{
		return Net->ZoneBetween(ConnectorA, ConnectorB, A.HalfWidth + B.HalfWidth + Params.PassMargin, A.HalfLen, B.HalfLen, Params.MaxSwing);
	}

	double JunctionControl::LineTime(const JunctionVehicle& V, const NetConnector& C) const
	{
		if (V.bGhost && V.StoodFor > 0.0) return Now - V.StoodFor;
		const auto It = Waits.find(V.Id);
		if (It != Waits.end() && It->second.bStopped) return It->second.StoppedAt; // it has been standing at its mark since then
		const double Mark = Max(0.0, ToEndOf(V) - V.HalfLen - Params.StopMargin - EffectiveSetback(V, C));
		return Now + TravelTime(Mark, V.V, V.Accel, ThroughSpeed(V, C));
	}

	/** Does Z, heading for connector ZC, go before X heading for XC? A total order for any two vehicles. */
	bool JunctionControl::Beats(const JunctionVehicle& Z, const NetConnector& ZC, const JunctionVehicle& X, const NetConnector& XC) const
	{
		if (ZC.Rank != XC.Rank) return ZC.Rank < XC.Rank;
		// equal rank: first come, first served by the time each is at its stop mark (a vehicle that stands there has been there longer than any that
		// is still on its way); the lower id when they are there together (a total order: no cycle of equals)
		const double Tz = LineTime(Z, ZC), Tx = LineTime(X, XC);
		const auto Iz = Waits.find(Z.Id), Ix = Waits.find(X.Id);
		const bool bBothStopped = Iz != Waits.end() && Ix != Waits.end() && Iz->second.bStopped && Ix->second.bStopped;
		if (bBothStopped)
		{
			if (std::fabs(Tz - Tx) > 0.05) return Tz < Tx;
			return Z.Id < X.Id;
		}
		if (std::fabs(Tz - Tx) > Params.ArrivalTie) return Tz < Tx;
		// a tie: the vehicle coming from my right goes first. It comes from my right when its heading is a turn to the left of mine (the cross
		// product of the two headings), which gives him the opposite answer about me; head-on or parallel is no side at all.
		const double Turn = XC.ArrivalDir.Cross(ZC.ArrivalDir);
		if (std::fabs(Turn) > 0.2) return Turn < 0.0;
		return Z.Id < X.Id;
	}

	void JunctionControl::Step(double Time, const std::vector<JunctionVehicle>& Vehicles)
	{
		Now = Time;
		Vs = &Vehicles;
		DebugText.clear();
		Verdicts.clear();
		Inside.clear();
		ApproachingTo.clear();
		RoadVehicles.clear();
		LeaderOf.assign(Vehicles.size(), -1);
		struct Appr
		{
			int Index;
			double ToEnd;
		};
		std::vector<Appr> Approaching;
		const int NR = Net->RoadCount();
		const int NK = Net->ConnectorCount();
		for (size_t I = 0; I < Vehicles.size(); ++I)
		{
			const JunctionVehicle& V = Vehicles[I];
			if (V.RoadId < 0 || V.RoadId >= NR || !IsFinite(V.S) || !IsFinite(V.V)) continue;
			if (Net->IsConnectorRoad(V.RoadId))
			{
				Inside[Net->ConnectorOfRoad(V.RoadId)].push_back(static_cast<int>(I));
				const auto In = Waits.find(V.Id);
				if (In != Waits.end()) In->second.BlockedSince = In->second.ClaimUntil = -1.0; // it has got in: the patience starts again at the next junction
				const auto Cl = Claim.find(Net->Connector(Net->ConnectorOfRoad(V.RoadId)).Junction);
				if (Cl != Claim.end() && Cl->second.second == V.Id) Claim.erase(Cl); // and the turn is free for the next one
				continue;
			}
			if (!V.bGhost) RoadVehicles[V.RoadId].push_back(static_cast<int>(I));
			if (V.Connector < 0 || V.Connector >= NK) continue;
			const NetConnector& C = Net->Connector(V.Connector);
			if (C.FromRoad != V.RoadId || Network::ExitEnd(V.Dir) != C.FromEnd) continue; // the route does not leave this road here
			const double ToEnd = ToEndOf(V);
			if (ToEnd > Params.LookAhead) continue;
			if (!V.bGhost || V.V >= Params.GhostSeenSpeed) ApproachingTo[V.Connector].push_back(static_cast<int>(I));
			Approaching.push_back({ static_cast<int>(I), ToEnd });
		}
		std::sort(Approaching.begin(), Approaching.end(), [](const Appr& A, const Appr& B) { return A.ToEnd < B.ToEnd; });
		// the vehicle ahead of each one on its approach (the nearest to the line first, so it is always the one just before in this order)
		{
			std::unordered_map<int64_t, int> LastOn;
			for (const Appr& A : Approaching)
			{
				const JunctionVehicle& X = Vehicles[static_cast<size_t>(A.Index)];
				if (X.bGhost) continue;
				const int64_t Key = static_cast<int64_t>(X.RoadId) * 2 + (X.Dir > 0 ? 1 : 0);
				const auto It = LastOn.find(Key);
				if (It != LastOn.end()) LeaderOf[static_cast<size_t>(A.Index)] = It->second;
				LastOn[Key] = A.Index;
			}
		}
		// at each junction the head vehicle that has been held longest (a tie goes to the lower id): after the full patience it is let through whatever
		// the priorities say, which breaks a cycle of equals (each of three vehicles has another on its right) that the time gap alone cannot
		Senior.clear();
		for (const Appr& A : Approaching)
		{
			if (LeaderOf[static_cast<size_t>(A.Index)] >= 0) continue; // a vehicle in a queue cannot move before the one ahead of it
			const JunctionVehicle& X = Vehicles[static_cast<size_t>(A.Index)];
			if (X.bGhost || X.bHeld) continue; // a held vehicle cannot use the turn
			const auto It = Waits.find(X.Id);
			if (It == Waits.end() || It->second.BlockedSince < 0.0 || It->second.bGranted) continue; // told to go: the turn is not what it lacks
			const auto Held = Claim.find(Net->Connector(X.Connector).Junction);
			if (Held != Claim.end() && Held->second.first > Now && Held->second.second != X.Id) continue; // somebody else has been let through and is on the way
			const double Waited = Max(Now - It->second.BlockedSince, X.HoldsUpFor);
			if (Waited <= 0.0) continue;
			std::pair<double, int>& S = Senior[Net->Connector(X.Connector).Junction];
			if (S.second == 0 || Waited > S.first || (Waited == S.first && X.Id < S.second))
			{
				S.first = Waited;
				S.second = X.Id;
			}
		}
		for (const Appr& A : Approaching)
		{
			const JunctionVehicle& X = Vehicles[static_cast<size_t>(A.Index)];
			Verdicts[X.Id] = Decide(X);
		}
		if (++StepCount % 200 == 0)
			for (auto It = Waits.begin(); It != Waits.end();)
			{
				if (It->second.LastSeen < Now - 5.0) It = Waits.erase(It);
				else ++It;
			}
	}

	JunctionVerdict JunctionControl::Decide(const JunctionVehicle& X)
	{
		JunctionVerdict Out;
		const NetConnector& C = Net->Connector(X.Connector);
		const double ToEnd = ToEndOf(X);
		const double FrontToEnd = ToEnd - X.HalfLen;
		const double StopMark = FrontToEnd - Params.StopMargin - EffectiveSetback(X, C); // from the vehicle's front to where it must stand
		Wait& W = Waits[X.Id];
		W.LastSeen = Now;
		W.ExitBlockedBy = -1;
		if (W.Since < 0.0 && FrontToEnd < 30.0) W.Since = Now;
		if (StopMark < 3.0 && X.V < 0.4 && !W.bStopped)
		{
			W.bStopped = true;
			W.StoppedAt = Now;
		}
		// a vehicle that can no longer stop goes on; the others make room for it whatever their own priority
		if (IsCommitted(X))
		{
			Out.Why = JunctionVerdict::Reason::Committed;
			W.bGranted = true;
			W.BlockedSince = -1.0;
			return Out;
		}

		using Reason = JunctionVerdict::Reason;
		Reason Why = Reason::None;
		const RoadGraph& G = Net->Graph();
		const GraphJunction& Jn = G.Junctions[static_cast<size_t>(C.Junction)];
		const int Arm = G.FindArm(C.Junction, C.GraphFromRoad, C.GraphFromEnd);
		const ControlKind Control = Arm >= 0 ? Jn.Arms[static_cast<size_t>(Arm)].Control : Jn.Control;

		// signal
		if (IsSignalised(X.Connector))
		{
			const SignalColor Col = ColorOf(X.Connector, Now);
			if (Col == SignalColor::Red) Why = Reason::Signal;
			else if (Col == SignalColor::Amber && StopMark > X.V * X.V / (2.0 * Max(X.ComfortBrake, 1.0)) + 1.0) Why = Reason::Signal;
		}
		// stop sign: a full stop first
		if (Why == Reason::None && Control == ControlKind::Stop && !W.bStopped) Why = Reason::StopSign;

		const double Waited = W.BlockedSince >= 0.0 ? Max(Now - W.BlockedSince, X.HoldsUpFor) : 0.0;
		const double Relax = Waited <= Params.PatienceStart ? 1.0 : Max(0.25, 1.0 - (Waited - Params.PatienceStart) / (Params.PatienceFull - Params.PatienceStart));
		const double Hyst = W.bGranted ? 0.6 : 1.0; // a vehicle that was given the go keeps it against a marginal change
		bool bForced = W.ClaimUntil > Now; // let through a moment ago and not there yet
		if (!bForced && Waited >= Params.PatienceFull)
		{
			const auto Sn = Senior.find(C.Junction);
			bForced = Sn != Senior.end() && Sn->second.second == X.Id;
		}
		// Where I must stand if I have to stand: before the start of the zone of every vehicle that has the better right (a long one turning in sweeps
		// over the road in front of the line), whatever it is that makes me wait. And whether I may go: a time gap to each of them.
		double ZoneMark = Unlimited;
		for (int Fi : C.Near)
		{
			const NetConnector& FC = Net->Connector(Fi);
			if (IsAheadOnTheExitRoad(X, FC))
			{
				// that movement feeds the road I am on: those who use it come out behind me, and I do not wait for the vehicles behind me
				if (X.Id == DebugId) DebugText += Fmt("conn %d feeds the road I am on, ahead of whoever comes out of it: ignored\n", Fi);
				continue;
			}
			// vehicles inside the junction on that connector: they have the better right, they are in it
			const auto In = Inside.find(Fi);
			if (In != Inside.end())
				for (int Yi : In->second)
				{
					const JunctionVehicle& Y = (*Vs)[static_cast<size_t>(Yi)];
					if (Y.Who() == X.Who()) continue;
					const NetZone Zone = ZoneFor(X, X.Connector, Y, Fi);
					if (!Zone.bAny) continue;
					if (Y.S - Y.HalfLen >= Zone.BExit + Params.ClearMargin) continue; // it has cleared the zone
					ZoneMark = Min(ZoneMark, Zone.AEnter);
					if (Why != Reason::None) continue;
					if (Y.S + Y.HalfLen >= Zone.BEnter - Params.ApproachMargin)
					{
						Why = Reason::Occupied; // it is in the zone, whoever has the priority
						if (X.Id == DebugId) DebugText += Fmt("inside #%d (conn %d, s %.1f v %.1f, who %d): in the zone %.1f..%.1f of mine -> OCCUPIED\n", Y.Id, Fi, Y.S, Y.V, Y.Who(), Zone.BEnter, Zone.BExit);
						continue;
					}
					// still on its way to the zone: it will not stop, so the time gap decides
					const double YEnter = InsideEta(Y, FC, Zone.BEnter), YLeave = LatestEta(Y, Zone.BExit + 2.0 * Y.HalfLen + Params.ClearMargin - (Y.S + Y.HalfLen));
					const double XEnter = ArrivalEta(X, C, Zone.AEnter), XLeave = ArrivalEta(X, C, Zone.AExit + 2.0 * X.HalfLen + Params.ClearMargin);
					const double Gap = (FC.Rank != C.Rank ? Params.MinTimeGap : Params.EqualTimeGap) * Relax * Hyst;
					if (!(XLeave + Gap <= YEnter || XEnter >= YLeave + Gap)) Why = Reason::Occupied;
					if (X.Id == DebugId)
						DebugText += Fmt("inside #%d (conn %d, s %.1f v %.1f): zone mine %.1f..%.1f his %.1f..%.1f, he enters %.2f leaves %.2f, I enter %.2f leave %.2f, gap %.2f -> %s\n", Y.Id, Fi, Y.S, Y.V, Zone.AEnter,
							Zone.AExit, Zone.BEnter, Zone.BExit, YEnter, YLeave, XEnter, XLeave, Gap, Why == Reason::None ? "ok" : "BLOCKED");
				}
			// vehicles heading for it that go before me need a time gap
			const auto Ap = ApproachingTo.find(Fi);
			if (X.Id == DebugId) DebugText += Fmt("near conn %d: %d approaching, %d inside\n", Fi, Ap == ApproachingTo.end() ? 0 : static_cast<int>(Ap->second.size()), In == Inside.end() ? 0 : static_cast<int>(In->second.size()));
			if (Ap == ApproachingTo.end()) continue;
			for (int Zi : Ap->second)
			{
				const JunctionVehicle& Z = (*Vs)[static_cast<size_t>(Zi)];
				if (Z.Who() == X.Who()) continue;
				if (Z.bHeld && !IsCommitted(Z)) continue; // the world holds it at its line: it is not coming
				if (IsSignalised(Fi) && ColorOf(Fi, Now) == SignalColor::Red && !IsCommitted(Z)) continue; // it waits at a red light: the phases keep us apart
				if (IsBlocked(Zi, X.Who()))
				{
					if (X.Id == DebugId) DebugText += Fmt("approaching #%d (conn %d): queued, ignored\n", Z.Id, Fi);
					continue; // queued behind a vehicle that has to wait (or behind me): it cannot get here first
				}
				const auto Zw = Waits.find(Z.Id);
				if (Zw != Waits.end() && Zw->second.ExitBlockedBy == X.Who())
				{
					// it cannot leave its junction while I stand in the road it must take: it will not get here first, and I must not wait for it to go (a short link
					// whose stop mark lies outside it: the one on the link stood at its mouth for the one it blocked, and that one waited for the link to clear)
					if (X.Id == DebugId) DebugText += Fmt("approaching #%d (conn %d): held up by me, ignored\n", Z.Id, Fi);
					continue;
				}
				const NetZone Zone = ZoneFor(X, X.Connector, Z, Fi);
				if (!Zone.bAny)
				{
					if (X.Id == DebugId) DebugText += Fmt("approaching #%d (conn %d): no zone\n", Z.Id, Fi);
					continue;
				}
				// a vehicle that cannot stop, or has been let through by the patience rule, goes first whatever the priorities say: I make room for it
				if (!IsCommitted(Z) && !IsClaimed(Z) && !Beats(Z, FC, X, C))
				{
					if (X.Id == DebugId) DebugText += Fmt("approaching #%d (conn %d): I go before him\n", Z.Id, Fi);
					continue;
				}
				ZoneMark = Min(ZoneMark, Zone.AEnter);
				if (Why != Reason::None) continue;
				const double XEnter = ArrivalEta(X, C, Zone.AEnter), ZEnter = ArrivalEta(Z, FC, Zone.BEnter);
				// The vehicle that the patience lets through goes past the vehicles that wait (that is what breaks a cycle of equals), but not past one
				// that is already rolling towards the junction or cannot stop: that one is a danger, not a rule
				if (bForced && Z.V < 1.0 && !IsCommitted(Z)) continue;
				// Two ways to be safe: I am out of my zone before he gets to his, or I get to mine after he has left his.
				const double XLeave = ArrivalEta(X, C, Zone.AExit + 2.0 * X.HalfLen + Params.ClearMargin);
				const double ZLeave = LatestEta(Z, Max(0.0, ToEndOf(Z) - Z.HalfLen) + Zone.BExit + 2.0 * Z.HalfLen + Params.ClearMargin);
				const double Gap = (FC.Rank != C.Rank ? Params.MinTimeGap : Params.EqualTimeGap) * Relax * Hyst;
				if (!(XLeave + Gap <= ZEnter || XEnter >= ZLeave + Gap)) Why = Reason::Priority;
				if (X.Id == DebugId)
					DebugText += Fmt("approaching #%d (conn %d, rank %d vs %d, v %.1f): zone mine %.1f..%.1f his %.1f..%.1f, he enters %.2f leaves %.2f, I enter %.2f leave %.2f, gap %.2f -> %s\n", Z.Id, Fi, FC.Rank, C.Rank, Z.V,
						Zone.AEnter, Zone.AExit, Zone.BEnter, Zone.BExit, ZEnter, ZLeave, XEnter, XLeave, Gap, Why == Reason::None ? "ok" : "BLOCKED");
			}
		}

		// keep clear: the road beyond must take the whole vehicle. After the full patience that is no longer asked, unless the road is blocked at its very mouth: there is no room at
		// all, and going on would only stand inside the junction (and be made the senior vehicle that everybody else has to make room for).
		if (Why == Reason::None)
		{
			const int ExitDir = C.ToEnd == 0 ? 1 : -1;
			const Road& TR = Net->RoadOf(C.ToRoad);
			const auto On = RoadVehicles.find(C.ToRoad);
			const bool bPatient = Waited >= Params.PatienceFull || bForced; // a vehicle the patience has let through keeps it (else one step of 'go' resets the wait and it stands another 45 s)
			if (X.Id == DebugId) DebugText += Fmt("keep clear: waited %.1f s, patient %d, forced %d\n", Waited, bPatient ? 1 : 0, bForced ? 1 : 0);
			if (On != RoadVehicles.end())
			{
				for (int Yi : On->second)
				{
					const JunctionVehicle& Y = (*Vs)[static_cast<size_t>(Yi)];
					if (Y.Who() == X.Who() || Y.Dir != ExitDir || Y.V >= Params.ExitSlowSpeed) continue;
					const double FromMouth = ExitDir > 0 ? Y.S : TR.Length() - Y.S;
					if (FromMouth < 0.0) continue; // not on the road yet: a vehicle that is still inside the junction before it (seen here as coming)
					const double Room = FromMouth - Y.HalfLen;
					if ((Room < X.HalfLen * 2.0 + 2.0 && !bPatient) || Room < Params.HardBlock)
					{
						Why = Reason::ExitBlocked;
						W.ExitBlockedBy = Y.Who();
						if (X.Id == DebugId) DebugText += Fmt("exit road %d blocked by #%d (s %.1f from the mouth %.1f, v %.1f)\n", C.ToRoad, Y.Id, Y.S, FromMouth, Y.V);
						break;
					}
				}
			}
		}

		// let through by patience: the right of way is its own from now until it is in, also while it still waits for one that is rolling in (the others must
		// see the claim to stop for it, else a steady stream holds a side road for ever). Not when its way out is blocked: they would wait for a vehicle
		// that cannot go
		if (bForced && W.ClaimUntil <= Now && (Why == Reason::None || Why == Reason::Priority || Why == Reason::Occupied))
		{
			W.ClaimUntil = Now + Params.ClaimTime;
			Claim[C.Junction] = std::make_pair(W.ClaimUntil, X.Id);
		}

		if (Why != Reason::None)
		{
			Out.bStop = true;
			// the line, or before the zone that holds me back when that starts earlier (a long vehicle turning in sweeps over the road before the line)
			const double ZoneStop = ZoneMark < Unlimited ? FrontToEnd + Min(ZoneMark, 0.0) - Params.StopMargin : Unlimited;
			Out.StopIn = Max(Min(StopMark, ZoneStop), 0.0);
			Out.Why = Why;
			if (W.BlockedSince < 0.0) W.BlockedSince = Now;
			W.bGranted = false;
			++StopCount;
		}
		else
		{
			if (W.BlockedSince >= 0.0) LongestWaitSeen = Max(LongestWaitSeen, Now - W.BlockedSince);
			W.bGranted = true;
			// near its line the patience runs on until it is in the junction: a 'go' of a tick, or a creep of a metre, gets nobody in. Further out and rolling
			// it has not been waiting at the junction, so it starts again
			if (X.V >= 1.0 && FrontToEnd > 15.0) W.BlockedSince = -1.0;
		}
		return Out;
	}
}
