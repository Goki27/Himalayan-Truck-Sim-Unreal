#include "HtsWorld.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>

namespace Hts
{
	/** A connector that takes a vehicle round a loop road (both ends at one junction) back onto the road it has just driven, by the other end of it. */
	static bool IsRingConnector(const NetConnector& C)
	{
		return C.ToRoad == C.FromRoad && C.ToEnd != C.FromEnd;
	}

	void TrafficWorld::AdvanceStall(double& StandFor, double& Anchor, double Travelled, double Speed, double Dt, double Progress)
	{
		if (std::fabs(Speed) < 0.3)
		{
			if (StandFor <= 0.0) Anchor = Travelled;
			StandFor += Dt;
		}
		else if (StandFor > 0.0 && Travelled - Anchor < Progress)
		{
			StandFor += Dt; // creeping a few centimetres at a time is still standing
		}
		else
		{
			StandFor = 0.0;
		}
	}

	// ---- setup ------------------------------------------------------------------------------------------------------------------------

	void TrafficWorld::Init(const Network& InNet, const WorldParams& InParams)
	{
		NetPtr = &InNet;
		Params = InParams;
		Control.Init(InNet, Params.Junction);
		Meetings = MeetingDirector();
		Vehicles.clear();
		IndexOfId.clear();
		Obstacles.clear();
		bHasPlayer = false;
		StatsData = WorldStats();
		Events.clear();
		Random.Seed(Params.Seed, 11);
		Time = 0.0;
		NextId = 1;
		Meetings.Params = InParams.Director;
		OnRoad.assign(static_cast<size_t>(InNet.RoadCount()), std::vector<int>());
		BodiesOf.assign(static_cast<size_t>(InNet.RoadCount()), std::vector<Body>());
		ActiveRoads.clear();
		ContactNow.clear();
		ContactBefore.clear();
		PairPeak.clear();
		EntryList.clear();
		RoadMaxGrade.assign(static_cast<size_t>(InNet.GraphRoadCount()), 0.0);
		for (int R = 0; R < InNet.GraphRoadCount(); ++R)
			for (const double G : InNet.GraphRoadOf(R).Grade) RoadMaxGrade[static_cast<size_t>(R)] = Max(RoadMaxGrade[static_cast<size_t>(R)], std::fabs(G));
		// a road end is a way into or out of the world only when nothing is joined to it: no connector starts there and none ends there (the start of a
		// one-way ring road has no connector leaving it, but the ring road before it feeds it)
		std::vector<char> Joined(static_cast<size_t>(InNet.GraphRoadCount()) * 2u, 0);
		for (int K = 0; K < InNet.ConnectorCount(); ++K)
		{
			const NetConnector& C = InNet.Connector(K);
			if (C.ToRoad >= 0 && C.ToRoad < InNet.GraphRoadCount() && (C.ToEnd == 0 || C.ToEnd == 1)) Joined[static_cast<size_t>(C.ToRoad) * 2u + static_cast<size_t>(C.ToEnd)] = 1;
		}
		for (int R = 0; R < InNet.GraphRoadCount(); ++R)
			for (int End = 0; End < 2; ++End)
				if (InNet.IsDeadEnd(R, End) && Joined[static_cast<size_t>(R) * 2u + static_cast<size_t>(End)] == 0)
				{
					Entry E;
					E.Road = R;
					E.End = End;
					E.Dir = End == 0 ? 1 : -1; // traffic comes in at the start travelling with the road and at the end travelling against it
					E.bCanEnter = InNet.AllowsDir(R, E.Dir);
					E.bCanLeave = InNet.AllowsDir(R, -E.Dir);
					EntryList.push_back(E);
				}
	}

	// ---- vehicles in and out ----------------------------------------------------------------------------------------------------------

	bool TrafficWorld::IsFree(int RoadId, int Dir, double S, double HalfLen, double Gap) const
	{
		(void)Dir;
		for (const auto& W : Vehicles)
		{
			const Driver& B = W->Brain;
			if (B.RoadId != RoadId) continue;
			if (std::fabs(B.S - S) - B.HalfLen() - HalfLen < Gap) return false;
		}
		for (const Body& O : Obstacles)
			if (O.Road == RoadId && std::fabs(O.S - S) - O.HalfLen - HalfLen < Gap) return false;
		return true;
	}

	int TrafficWorld::Spawn(int RoadId, int Dir, double S, int TypeIndex, int PersonalityIndex, double V0, int Lane, const std::vector<int>& Plan)
	{
		if (NetPtr == nullptr || RoadId < 0 || RoadId >= NetPtr->GraphRoadCount()) return -1;
		if (Dir != 1 && Dir != -1) return -1;
		if (TypeIndex < 0 || TypeIndex >= static_cast<int>(Types.size()) || PersonalityIndex < 0 || PersonalityIndex >= static_cast<int>(Personalities.size())) return -1;
		if (!RoadAllowsDir(RoadId, Dir) || !IsFinite(S) || !IsFinite(V0)) return -1;
		const double Len = RoadLength(RoadId);
		if (!(S > 0.0 && S < Len)) return -1;
		const VehicleType& T = Types[static_cast<size_t>(TypeIndex)];
		if (!IsFree(RoadId, Dir, S, T.Length * 0.5, 3.0)) return -1;
		// never into a stretch reserved against it: somebody already on the road coming the other way that it could pass nowhere (head decision 30 Oct 2026, game policy)
		if (Params.bReserveEntry && StretchReserved(RoadId, Dir, S, EnvelopeOf(T), -1)) return -1;
		if (T.bHeavy && HeavyClosed.count({ RoadId, Dir }) != 0) return -1; // a metered arm without the window: no heavy vehicle comes in
		// nor against somebody inside the junction on its way into this road, or waiting at / coming up to its far entry (first come, first served)
		if (Params.bReserveEntry)
			for (const auto& Wp : Vehicles)
			{
				if (Wp->bRemove) continue;
				const Driver& Bw = Wp->Brain;
				int Cnx = -1;
				if (NetPtr->IsConnectorRoad(Bw.RoadId)) Cnx = NetPtr->ConnectorOfRoad(Bw.RoadId); // already in the junction box: committed
				else if (Wp->Connector >= 0 && (Wp->bEntryHeld || Max(0.0, (Bw.Dir > 0 ? RoadLength(Bw.RoadId) - Bw.S : Bw.S) - Bw.HalfLen()) <= Params.EntryLookahead))
					Cnx = Wp->Connector;
				if (Cnx < 0) continue;
				const NetConnector& Cw = NetPtr->Connector(Cnx);
				if (Cw.ToRoad == RoadId && (Cw.ToEnd == 0 ? 1 : -1) == -Dir && PairBlocked(RoadId, -Dir, Cw.ToEnd == 0 ? 0.0 : Len, Bw.Envelope, EnvelopeOf(T), S)) return -1;
			}
		auto W = std::make_unique<WorldVehicle>();
		const int Id = NextId++;
		W->Brain.Id = Id;
		W->Brain.RoadId = RoadId;
		W->Lane = Lane;
		W->Plan = Plan;
		W->Brain.Init(T, Personalities[static_cast<size_t>(PersonalityIndex)], S, NetPtr->LaneCoreD(RoadId, Dir, Lane, S), Dir, Max(V0, 0.0), Params.Seed * 1000003ull + static_cast<uint64_t>(Id),
			Params.RuleBreakerScale);
		IndexOfId[Id] = Vehicles.size();
		Vehicles.push_back(std::move(W));
		++StatsData.Spawned;
		return Id;
	}

	int TrafficWorld::SpawnRandom(int RoadId, int Dir, double S, double V0)
	{
		if (NetPtr == nullptr || RoadId < 0 || RoadId >= NetPtr->GraphRoadCount()) return -1;
		const bool bSingle = NetPtr->RoadOf(RoadId).SingleLane(S);
		// the class and climb rule (TypeMaySpawnOn): a type the road refuses is drawn again, a few times (a road nobody may take gets nobody)
		const VehicleType* T = PickVehicle(Types, Random, Params.bNight, bSingle);
		for (int Try = 0; T != nullptr && !TypeMaySpawnOn(RoadId, *T); ++Try) T = Try < 8 ? PickVehicle(Types, Random, Params.bNight, bSingle) : nullptr;
		const Personality* P = PickPersonality(Personalities, Random, T);
		if (T == nullptr || P == nullptr) return -1;
		return Spawn(RoadId, Dir, S, static_cast<int>(T - Types.data()), static_cast<int>(P - Personalities.data()), V0);
	}

	bool TrafficWorld::TypeCanClimb(int RoadId, const VehicleType& T) const
	{
		if (RoadId < 0 || static_cast<size_t>(RoadId) >= RoadMaxGrade.size()) return true; // a connector road: the junction box, never steep enough to matter
		const double G = RoadMaxGrade[static_cast<size_t>(RoadId)];
		if (G <= 0.0) return true;
		const VehicleEnvelope E = EnvelopeOf(T);
		if (!E.IsValid()) return true; // no physical data: no grounds to keep it off
		constexpr double DryMu = 0.8; // dry asphalt, the grip HtsEnvelope::EdgeLimits assumes
		return ClimbSpeed(E, G, DryMu) > 0.0 && BrakingDecel(E, -G, DryMu) > 0.0;
	}

	bool TrafficWorld::CanClimb(int RoadId, int TypeIndex) const
	{
		if (TypeIndex < 0 || TypeIndex >= static_cast<int>(Types.size())) return false;
		return TypeCanClimb(RoadId, Types[static_cast<size_t>(TypeIndex)]);
	}

	bool TrafficWorld::TypeMaySpawnOn(int RoadId, const VehicleType& T) const
	{
		// design value (no source): service roads and tracks (class TRK) are lanes to a house, a temple, a field; a truck or bus is not put there
		if (T.bHeavy && NetPtr != nullptr && RoadId >= 0 && RoadId < NetPtr->GraphRoadCount() && NetPtr->GraphRoadOf(RoadId).Cls >= 5) return false;
		return TypeCanClimb(RoadId, T);
	}

	void TrafficWorld::Remove(int VehicleId)
	{
		const auto It = IndexOfId.find(VehicleId);
		if (It != IndexOfId.end()) Vehicles[It->second]->bRemove = true;
	}

	void TrafficWorld::SetVehicleConvoy(int VehicleId, bool bConvoy)
	{
		const auto It = IndexOfId.find(VehicleId);
		if (It != IndexOfId.end()) Vehicles[It->second]->bConvoy = bConvoy;
	}

	void TrafficWorld::SetRoadClosed(int RoadId, int Dir, bool bClosed)
	{
		auto& C = RoadClosure[RoadId];
		if (Dir >= 0) C.first = bClosed;
		if (Dir <= 0) C.second = bClosed;
		if (!C.first && !C.second) RoadClosure.erase(RoadId); // keep the map to the roads that are actually closed
	}

	bool TrafficWorld::IsRoadClosed(int RoadId) const
	{
		const auto It = RoadClosure.find(RoadId);
		return It != RoadClosure.end() && (It->second.first || It->second.second);
	}

	bool TrafficWorld::RoadAllowsDir(int RoadId, int Dir) const
	{
		if (NetPtr == nullptr || !NetPtr->AllowsDir(RoadId, Dir)) return false;
		const auto It = RoadClosure.find(RoadId);
		if (It == RoadClosure.end()) return true;
		return Dir > 0 ? !It->second.first : !It->second.second;
	}

	/** True when RoadId has at least one connector leaving it in Dir (so it is not a true dead end) and every one of them leads somewhere currently closed. */
	bool TrafficWorld::EveryExitClosed(int RoadId, int Dir) const
	{
		const Network& N = *NetPtr;
		const std::vector<int>& All = N.ConnectorsFrom(RoadId, Network::ExitEnd(Dir));
		if (All.empty()) return false; // a true dead end: not a closure, nothing to queue for
		for (int K : All)
		{
			const NetConnector& C = N.Connector(K);
			if (RoadAllowsDir(C.ToRoad, C.ToEnd == 0 ? 1 : -1)) return false; // at least one way out is open, whether or not routing would pick it
		}
		return true;
	}

	void TrafficWorld::AddObstacle(const Body& B)
	{
		Obstacles.push_back(B);
	}

	void TrafficWorld::ClearObstacles()
	{
		Obstacles.clear();
	}

	void TrafficWorld::SetPlayer(const Body& B)
	{
		Player = B;
		PlayerPartList.assign(1, B);
		bHasPlayer = true;
	}

	void TrafficWorld::SetPlayerParts(const std::vector<Body>& Parts)
	{
		if (Parts.empty()) { ClearPlayer(); return; }
		// the union: the front's road, direction and speed; along the road from the rearmost tail to the foremost nose, across it from the leftmost to the
		// rightmost side, over the parts on the front's road (a part already on the next road is its own body there)
		Body U = Parts[0];
		double S0 = Unlimited, S1 = -Unlimited, D0 = Unlimited, D1 = -Unlimited;
		for (const Body& P : Parts)
		{
			if (P.Road != U.Road) continue;
			S0 = Min(S0, P.S - P.HalfLen);
			S1 = Max(S1, P.S + P.HalfLen);
			D0 = Min(D0, P.D - P.HalfWidth);
			D1 = Max(D1, P.D + P.HalfWidth);
		}
		U.S = 0.5 * (S0 + S1);
		U.HalfLen = 0.5 * (S1 - S0);
		U.D = 0.5 * (D0 + D1);
		U.HalfWidth = 0.5 * (D1 - D0);
		Player = U;
		PlayerPartList = Parts;
		bHasPlayer = true;
	}

	void TrafficWorld::ClearPlayer()
	{
		bHasPlayer = false;
		PlayerPartList.clear();
	}

	void TrafficWorld::SetPlayerSignals(bool bHonking, bool bHeadlightFlash, bool bHazards)
	{
		bPlayerHonking = bHonking;
		bPlayerHeadlightFlash = bHeadlightFlash;
		bPlayerHazards = bHazards;
	}

	std::vector<TrafficWorld::StuckInfo> TrafficWorld::StuckVehicles(double MinStand) const
	{
		std::vector<StuckInfo> Out;
		for (const auto& W : Vehicles)
		{
			if (W->bRemove || W->StandFor < MinStand) continue;
			StuckInfo I;
			I.Id = W->Brain.Id;
			I.Road = W->Brain.RoadId;
			I.S = W->Brain.S;
			I.StandFor = W->StandFor;
			I.State = W->Brain.State;
			const JunctionVerdict& Vd = Control.VerdictFor(W->Brain.Id);
			I.Why = Vd.bStop ? Vd.Why : JunctionVerdict::Reason::None;
			I.bInView = IsVisibleToPlayer(*W);
			I.LeadAgent = W->LeadAgent;
			I.bPhantom = W->bPhantom;
			Out.push_back(I);
		}
		std::sort(Out.begin(), Out.end(), [](const StuckInfo& A, const StuckInfo& B) { return A.StandFor > B.StandFor; });
		return Out;
	}

	const WorldVehicle* TrafficWorld::Find(int VehicleId) const
	{
		const auto It = IndexOfId.find(VehicleId);
		return It != IndexOfId.end() ? Vehicles[It->second].get() : nullptr;
	}

	namespace
	{
		/** The two axles of a vehicle follow its lane, 0.6 of its length apart and centred on it; the body lies along the line between them. */
		void BodyPose(const Road& R, double S, double D, int Dir, double HalfLen, Vec2& Centre, Vec2& Forward)
		{
			const double H = 0.6 * HalfLen; // half the wheelbase (0.6 of the length is 1.2 half lengths)
			const Vec2 Front = R.PosExtended(S + Dir * H, D), Rear = R.PosExtended(S - Dir * H, D);
			Centre = (Front + Rear) * 0.5;
			const Vec2 Along = Front - Rear;
			Forward = Along.LengthSq() > 1e-9 ? Along.Normalized() : R.Tangent(S) * static_cast<double>(Dir);
		}
	}

	VehiclePose TrafficWorld::PoseOf(const WorldVehicle& W) const
	{
		VehiclePose P;
		const Driver& B = W.Brain;
		if (NetPtr == nullptr || B.RoadId < 0 || B.RoadId >= NetPtr->RoadCount()) return P;
		const Road& R = NetPtr->RoadOf(B.RoadId);
		Vec2 Centre, Forward;
		BodyPose(R, B.S, B.D, B.Dir, B.HalfLen(), Centre, Forward);
		P.Position = Vec3(Centre.X, Centre.Y, R.Pos(B.S, B.D).Z);
		P.Forward = Forward;
		P.Heading = HeadingOf(P.Forward);
		P.Speed = B.V;
		return P;
	}

	// ---- one step ---------------------------------------------------------------------------------------------------------------------

	void TrafficWorld::BuildSnapshot()
	{
		for (int R : ActiveRoads)
		{
			OnRoad[static_cast<size_t>(R)].clear();
			BodiesOf[static_cast<size_t>(R)].clear();
		}
		ActiveRoads.clear();
		const int NumRoads = NetPtr->RoadCount();
		const auto Touch = [&](int R)
		{
			if (OnRoad[static_cast<size_t>(R)].empty() && BodiesOf[static_cast<size_t>(R)].empty()) ActiveRoads.push_back(R);
		};
		Snaps.assign(Vehicles.size(), Snap());
		for (size_t I = 0; I < Vehicles.size(); ++I)
		{
			WorldVehicle& W = *Vehicles[I];
			const Driver& B = W.Brain;
			Snap& S = Snaps[I];
			S.Road = B.RoadId;
			S.S = B.S;
			S.D = B.D;
			S.V = B.V;
			S.Dir = B.Dir;
			S.HalfLen = B.HalfLen();
			S.HalfWidth = B.HalfWidth();
			S.Id = B.Id;
			S.bWreck = B.State == DriverState::Crashed;
			if (B.RoadId < 0 || B.RoadId >= NumRoads || !IsFinite(B.S) || !IsFinite(B.D) || !IsFinite(B.V))
			{
				W.bRemove = true;
				continue;
			}
			Touch(B.RoadId);
			if (W.bPhantom) continue; // a phantom is nobody's lead and nobody's obstacle
			OnRoad[static_cast<size_t>(B.RoadId)].push_back(static_cast<int>(I));
			Body Bd = B.ToBody();
			Bd.bConvoy = W.bConvoy;
			BodiesOf[static_cast<size_t>(B.RoadId)].push_back(Bd);
		}
		for (const Body& O : Obstacles)
			if (O.Road >= 0 && O.Road < NumRoads)
			{
				Touch(O.Road);
				BodiesOf[static_cast<size_t>(O.Road)].push_back(O);
			}
		if (bHasPlayer)
			for (const Body& P : PlayerPartList) // every part of the truck is a body on its road (D80)
				if (P.Road >= 0 && P.Road < NumRoads)
				{
					Touch(P.Road);
					BodiesOf[static_cast<size_t>(P.Road)].push_back(P);
				}
	}

	void TrafficWorld::ChooseRoute(WorldVehicle& W, const Snap& Me)
	{
		W.Connector = PickConnector(W, Me.Road, Me.Dir);
	}

	bool TrafficWorld::NextFits(const NetConnector& From, int NextK) const
	{
		if (NextK < 0 || NextK >= NetPtr->ConnectorCount()) return false;
		const NetConnector& Next = NetPtr->Connector(NextK);
		return Next.FromRoad == From.ToRoad && Next.FromEnd == Network::ExitEnd(From.ToEnd == 0 ? 1 : -1);
	}

	bool TrafficWorld::IsVisibleToPlayer(const WorldVehicle& W) const
	{
	if (Params.bAllVisible) return true;
		if (!bHasPlayer || NetPtr == nullptr || Player.Road < 0 || Player.Road >= NetPtr->RoadCount() || W.Brain.RoadId < 0 || W.Brain.RoadId >= NetPtr->RoadCount()) return false;
		const Vec2 P = NetPtr->RoadOf(Player.Road).Pos(Player.S, Player.D).XY();
		const Vec2 Q = NetPtr->RoadOf(W.Brain.RoadId).Pos(W.Brain.S, W.Brain.D).XY();
		return (P - Q).Length() < Params.VisibleRange;
	}

	int TrafficWorld::PickConnector(WorldVehicle& W, int RoadId, int Dir, size_t PlanSkip)
	{
		const Network& N = *NetPtr;
		const std::vector<int>& All = N.ConnectorsFrom(RoadId, Network::ExitEnd(Dir));
		if (All.empty()) return -1;
		std::vector<int> Cands;
		for (int K : All)
		{
			const NetConnector& C = N.Connector(K);
			if (C.FromLane != W.Lane) continue;
			if (!RoadAllowsDir(C.ToRoad, C.ToEnd == 0 ? 1 : -1)) continue;
			Cands.push_back(K);
		}
		if (Cands.empty()) // no connector from this lane: any lane will do rather than a vehicle that cannot go on
			for (int K : All)
				if (RoadAllowsDir(N.Connector(K).ToRoad, N.Connector(K).ToEnd == 0 ? 1 : -1)) Cands.push_back(K);
		// A loop road (both ends at one junction) with a connector that takes the vehicle round onto the road it has just driven is a ring: nobody drives a
		// ring a second time (two vehicles on a ring of a few metres wait for each other for ever); a vehicle that has no other way leaves the world there
		Cands.erase(std::remove_if(Cands.begin(), Cands.end(), [&](int K) { return Params.bAvoidRings && IsRingConnector(N.Connector(K)); }), Cands.end());
		if (Cands.empty()) return -1;
		// nobody turns into a road it cannot climb while another way out is open (the corridor's 79 % link)
		if (W.Brain.Type != nullptr)
		{
			std::vector<int> Climbable;
			for (int K : Cands)
				if (TypeCanClimb(N.Connector(K).ToRoad, *W.Brain.Type)) Climbable.push_back(K);
			if (!Climbable.empty() && Climbable.size() < Cands.size()) Cands.swap(Climbable);
		}
		if (W.Plan.size() > PlanSkip)
		{
			for (int K : Cands)
				if (K == W.Plan[PlanSkip]) return K;
			W.Plan.resize(PlanSkip); // the plan does not fit this junction: the world picks from here on
		}
		// a heavy vehicle with no plan of its own does not pick an arm a junction meter has closed to heavies while another way out is open (an arm closed
		// to it has, or will have, a truck coming the other way on a road one-way for the pair: picking it would face the two off across the junction)
		if (W.Brain.Type != nullptr && W.Brain.Type->bHeavy && !HeavyClosed.empty())
		{
			std::vector<int> Open;
			for (int K : Cands)
				if (HeavyClosed.count({ N.Connector(K).ToRoad, N.Connector(K).ToEnd == 0 ? 1 : -1 }) == 0) Open.push_back(K);
			if (!Open.empty()) Cands.swap(Open);
		}
		double Total = 0.0;
		std::vector<double> Weights;
		for (int K : Cands)
		{
			const ConnectorKind Kind = N.Connector(K).Kind;
			const double Wt = Kind == ConnectorKind::UTurn ? Params.UTurnWeight : (Kind == ConnectorKind::Left || Kind == ConnectorKind::Right) ? Params.TurnWeight : Params.StraightWeight;
			Weights.push_back(Max(Wt, 0.0));
			Total += Weights.back();
		}
		if (!(Total > 0.0)) return Cands[0];
		double Pick = Random.NextDouble() * Total;
		for (size_t I = 0; I < Cands.size(); ++I)
		{
			Pick -= Weights[I];
			if (Pick <= 0.0 || I + 1 == Cands.size()) return Cands[I];
		}
		return Cands[0];
	}

	/** The connector a vehicle most likely takes at the end of a road when nothing is known about its plan: the straightest one it may drive. */
	int TrafficWorld::LikelyConnector(int RoadId, int Dir) const
	{
		const Network& N = *NetPtr;
		int Best = -1;
		int BestRank = 99;
		for (int K : N.ConnectorsFrom(RoadId, Network::ExitEnd(Dir)))
		{
			const NetConnector& C = N.Connector(K);
			if (!RoadAllowsDir(C.ToRoad, C.ToEnd == 0 ? 1 : -1) || (Params.bAvoidRings && IsRingConnector(C))) continue;
			const int Rank = C.Kind == ConnectorKind::Straight ? 0 : (C.Kind == ConnectorKind::Left || C.Kind == ConnectorKind::Right) ? 1 : 2;
			if (Rank < BestRank)
			{
				Best = K;
				BestRank = Rank;
			}
		}
		return Best;
	}

	/**
	 * The vehicle ahead beyond the end of this vehicle's road: inside the junction, or on the road after it, and on from there, hop by hop along the route it
	 * will drive (its plan for the first junction and the next, the straightest way after that) until the range is used up. A short road between two junctions
	 * is no end to what a driver sees.
	 */
	bool TrafficWorld::FindLead(size_t Index, Body& OutLead, double& OutGap) const
	{
		const Network& N = *NetPtr;
		const Snap& Me = Snaps[Index];
		const WorldVehicle& W = *Vehicles[Index];
		const double Len = RoadLength(Me.Road);
		const double FrontToEnd = (Me.Dir > 0 ? Len - Me.S : Me.S) - Me.HalfLen;
		if (FrontToEnd > Params.LeadRange) return false;

		double Best = Unlimited;
		const Snap* BestSnap = nullptr;
		const Body* BestBody = nullptr;
		bool bBestPlayer = false;
		const Body* BestPlayerPart = nullptr;
		double BestPlayerV = 0.0;
		// the vehicles (and obstacles) on a road that I will drive onto: Offset = from my front to where that road begins for me
		const auto Scan = [&](int RoadId, int TravDir, double Offset, double RefD, double Reach)
		{
			const double RLen = RoadLength(RoadId);
			for (int J : OnRoad[static_cast<size_t>(RoadId)])
			{
				const Snap& O = Snaps[static_cast<size_t>(J)];
				if (O.Id == Me.Id || O.Dir != TravDir) continue;
				const double FromEntry = TravDir > 0 ? O.S : RLen - O.S; // its centre, from where the road begins for me
				const double Rear = FromEntry - O.HalfLen;
				if (Rear > Reach) continue;
				const double Gap = Offset + Rear;
				if (Gap < Best)
				{
					Best = Gap;
					BestSnap = &O;
					BestBody = nullptr;
					bBestPlayer = false;
				}
			}
			for (const Body& O : Obstacles)
			{
				if (O.Road != RoadId || std::fabs(O.D - RefD) >= O.HalfWidth + Me.HalfWidth + 0.5) continue;
				const double FromEntry = TravDir > 0 ? O.S : RLen - O.S;
				const double Rear = FromEntry - O.HalfLen;
				if (Rear < -O.HalfLen * 2.0 || Rear > Reach) continue;
				const double Gap = Offset + Rear;
				if (Gap < Best)
				{
					Best = Gap;
					BestSnap = nullptr;
					BestBody = &O;
					bBestPlayer = false;
				}
			}
			// the player's truck on that road, in my way: a lead like any other, at its speed when it goes my way, a standing one when it comes at me or
			// stands (the hairpin film of 2026-10-27, take 5: a 13 t bus entering a road from the junction drove into the player's truck standing 4 m
			// inside the mouth, its tail still in the junction; the lead search beyond a junction had never looked for the player, only the guard had)
			if (bHasPlayer)
				for (const Body& P : PlayerPartList) // every part of the truck (D80): the nearest tail in my way is the lead
				{
					if (P.Road != RoadId || std::fabs(P.D - RefD) >= P.HalfWidth + Me.HalfWidth + 0.5) continue;
					const double FromEntry = TravDir > 0 ? P.S : RLen - P.S;
					const double Rear = FromEntry - P.HalfLen;
					const double Gap = Offset + Rear;
					if (Rear >= -P.HalfLen * 2.0 && Rear <= Reach && Gap < Best)
					{
						Best = Gap;
						BestSnap = nullptr;
						BestBody = nullptr;
						bBestPlayer = true;
						BestPlayerPart = &P;
						BestPlayerV = Max(P.VAlong * TravDir, 0.0);
					}
				}
		};

		// where the walk starts: the connector path I am about to drive (on a road), or the road after the path I am on
		int PathK = -1;      // the connector whose path comes next, -1 when the next piece is a road
		int RoadNext = -1;   // the road that comes next (when PathK < 0)
		int RoadDir = 0, RoadLane = 0;
		int Planned = -1;    // the connector the vehicle has chosen for the junction after the next road
		double Offset = FrontToEnd;
		if (N.IsConnectorRoad(Me.Road))
		{
			const NetConnector& C = N.Connector(N.ConnectorOfRoad(Me.Road));
			RoadNext = C.ToRoad;
			RoadDir = C.ToEnd == 0 ? 1 : -1;
			RoadLane = C.ToLane;
			if (W.NextConnector >= 0 && NextFits(C, W.NextConnector)) Planned = W.NextConnector;
		}
		else if (W.Connector >= 0)
		{
			PathK = W.Connector;
			const NetConnector& C = N.Connector(PathK);
			if (W.NextConnector >= 0 && NextFits(C, W.NextConnector)) Planned = W.NextConnector;
			// a vehicle that has just entered another connector from my arm is still on my way until the paths part
			for (int K2 : N.ConnectorsFrom(C.FromRoad, C.FromEnd))
			{
				if (K2 == PathK) continue;
				for (int J : OnRoad[static_cast<size_t>(N.Connector(K2).PathRoadId)])
				{
					const Snap& O = Snaps[static_cast<size_t>(J)];
					if (O.Id == Me.Id || O.S - O.HalfLen > 8.0) continue;
					const double Gap = FrontToEnd + (O.S - O.HalfLen);
					if (Gap < Best)
					{
						Best = Gap;
						BestSnap = &O;
						BestBody = nullptr;
					}
				}
			}
		}
		else
		{
			return false;
		}
		for (int Hop = 0; Hop < 8 && Offset < Params.LeadRange; ++Hop)
		{
			if (PathK >= 0)
			{
				const NetConnector& C = N.Connector(PathK);
				Scan(C.PathRoadId, 1, Offset, 0.0, Max(Params.LeadRange - Offset, 0.0));
				Offset += C.Length;
				RoadNext = C.ToRoad;
				RoadDir = C.ToEnd == 0 ? 1 : -1;
				RoadLane = C.ToLane;
				PathK = -1;
				if (Offset >= Params.LeadRange) break;
			}
			if (RoadNext < 0) break;
			const double Start = RoadDir > 0 ? 0.0 : RoadLength(RoadNext);
			Scan(RoadNext, RoadDir, Offset, N.LaneCoreD(RoadNext, RoadDir, RoadLane, Start), Max(Params.LeadRange - Offset, 0.0));
			Offset += RoadLength(RoadNext);
			// the junction at the end of that road: the vehicle's own choice when it has made one, else the way a driver most likely goes
			const int Next = Planned >= 0 ? Planned : LikelyConnector(RoadNext, RoadDir);
			Planned = -1;
			if (Next < 0 || N.Connector(Next).FromRoad != RoadNext || N.Connector(Next).FromEnd != Network::ExitEnd(RoadDir)) break;
			PathK = Next;
		}
		if (BestSnap == nullptr && BestBody == nullptr && !bBestPlayer) return false;
		OutLead = Body();
		if (BestSnap != nullptr)
		{
			OutLead.VAlong = BestSnap->V;
			OutLead.HalfLen = BestSnap->HalfLen;
			OutLead.HalfWidth = BestSnap->HalfWidth;
			OutLead.AgentId = BestSnap->Id;
			OutLead.State = BestSnap->bWreck ? DriverState::Crashed : DriverState::Cruise;
		}
		else if (bBestPlayer)
		{
			OutLead.VAlong = BestPlayerV;
			OutLead.HalfLen = BestPlayerPart->HalfLen;
			OutLead.HalfWidth = BestPlayerPart->HalfWidth;
			OutLead.bIsPlayer = true;
			OutLead.State = DriverState::Cruise;
		}
		else
		{
			OutLead.VAlong = 0.0;
			OutLead.HalfLen = BestBody->HalfLen;
			OutLead.HalfWidth = BestBody->HalfWidth;
			OutLead.State = DriverState::Crashed;
		}
		OutLead.Dir = Me.Dir;
		OutLead.Road = -1;
		OutGap = Best;
		return true;
	}

	/** A vehicle that was held by a chain stop is moving again (or no longer held): the length of the hold goes in the histogram. */
	void TrafficWorld::NoteChainHold(WorldVehicle& W)
	{
		if (W.ChainHeldFor > 0.5)
		{
			const double H = W.ChainHeldFor;
			++StatsData.ChainHoldBins[H < 2.0 ? 0 : H < 5.0 ? 1 : H < 10.0 ? 2 : H < Params.ChainPatience - 0.5 ? 3 : 4];
		}
		W.ChainHeldFor = 0.0;
	}

	/** The driver's centre has passed the end of its road: it goes on along the connector path, or from the end of that onto the next road. */
	void TrafficWorld::Handover(WorldVehicle& W)
	{
		const Network& N = *NetPtr;
		Driver& B = W.Brain;
		for (int Guard = 0; Guard < 6; ++Guard)
		{
			if (B.RoadId < 0 || B.RoadId >= N.RoadCount())
			{
				W.bRemove = true;
				return;
			}
			const double Len = RoadLength(B.RoadId);
			const bool bPast = B.Dir > 0 ? B.S >= Len : B.S <= 0.0;
			if (!bPast) return;
			const double Over = B.Dir > 0 ? B.S - Len : -B.S; // metres past the end
			// where the vehicle IS (D81): the graph's paths do not always begin where a road's lane ends (a 0.3 m joint path 1.6 m past the end on the fin4
			// graph), so the new s and d come from projecting its position onto the next road or path, and it waits on the old one's straight extension
			// until it gets there; only a gap wider than 6 m is bridged the old way (s 0), so a broken path never holds a vehicle for ever
			const Vec2 Prev = N.RoadOf(B.RoadId).PosExtended(B.S, B.D);
			if (N.IsConnectorRoad(B.RoadId))
			{
				const NetConnector& C = N.Connector(N.ConnectorOfRoad(B.RoadId));
				const int ToDir = C.ToEnd == 0 ? 1 : -1;
				const double ToLen = RoadLength(C.ToRoad);
				const Road& RR = N.RoadOf(C.ToRoad);
				const Vec2 Entry = RR.Point(ToDir > 0 ? 0.0 : ToLen).XY(), In = RR.Tangent(ToDir > 0 ? 0.0 : ToLen) * static_cast<double>(ToDir);
				if ((Prev - Entry).Dot(In) < -0.05 && Over < 6.0) return; // not at the road yet: on along the path's extension
				double Sr = 0.0, Dr = 0.0;
				RR.Project(Prev, Sr, Dr);
				const double S2 = Over < 6.0 && IsFinite(Sr) ? Clamp(Sr, 0.0, ToLen) : Clamp(ToDir > 0 ? Over : ToLen - Over, 0.0, ToLen);
				const double Centre = N.LaneCoreD(C.ToRoad, ToDir, C.ToLane, S2);
				const double Dev = Over < 6.0 && IsFinite(Dr) ? Dr - Centre : ToDir * B.D;
				B.OnRoadChanged(C.ToRoad, S2, Centre + Clamp(Dev, -2.5, 2.5), ToDir); // the true offset (D81): a 1.2 m clamp leapt the rest sideways; the brain steers it in
				W.Connector = W.NextConnector >= 0 && NextFits(C, W.NextConnector) ? W.NextConnector : -1;
				W.NextConnector = -1;
				++W.Junctions;
				++StatsData.JunctionPasses;
			}
			else
			{
				int K = W.Connector;
				if (K >= 0)
				{
					const NetConnector& C = N.Connector(K);
					if (C.FromRoad != B.RoadId || C.FromEnd != Network::ExitEnd(B.Dir)) K = -1;
				}
				if (K < 0)
				{
					Snap Me;
					Me.Road = B.RoadId;
					Me.Dir = B.Dir;
					ChooseRoute(W, Me);
					K = W.Connector;
				}
				if (K < 0)
				{
					// a dead end
					if (Params.bDeadEndsAreExits)
					{
						W.bRemove = true;
						++StatsData.Exited;
					}
					else
					{
						B.S = B.Dir > 0 ? Len : 0.0;
						B.V = 0.0;
					}
					return;
				}
				const NetConnector& C = N.Connector(K);
				if (Control.ColorOf(K, Time) == SignalColor::Red && Control.ColorOf(K, Time - 1.0) == SignalColor::Red)
				{
					if (Control.VerdictFor(B.Id).Why == JunctionVerdict::Reason::Committed) ++StatsData.CommittedRedRuns;
					else ++StatsData.RedLightRuns;
				}
				const double SEnd = B.Dir > 0 ? Len : 0.0;
				const double Centre = N.LaneCoreD(B.RoadId, B.Dir, C.FromLane, SEnd);
				const Road& PR = N.RoadOf(C.PathRoadId);
				if ((Prev - PR.Point(0.0).XY()).Dot(PR.Tangent(0.0)) < -0.05 && Over < 6.0) return; // the path starts ahead of the vehicle (D81): on along the road's extension
				double Sp = 0.0, Dp = 0.0;
				PR.Project(Prev, Sp, Dp);
				const bool bProjected = Over < 6.0 && IsFinite(Sp) && IsFinite(Dp);
				const double Deviation = Clamp(bProjected ? Dp : B.Dir * (B.D - Centre), -2.5, 2.5);
				B.OnRoadChanged(C.PathRoadId, bProjected ? Clamp(Sp, 0.0, C.Length) : Clamp(Over, 0.0, C.Length), Deviation, 1);
				if (!W.Plan.empty() && W.Plan.front() == K) W.Plan.erase(W.Plan.begin());
				W.Connector = -1;
				if (!(W.NextConnector >= 0 && NextFits(C, W.NextConnector))) W.NextConnector = PickConnector(W, C.ToRoad, C.ToEnd == 0 ? 1 : -1); // the next junction may be close
			}
		}
	}

	/**
	 * The last line of defence against two bodies running into each other where the rules of the junction did not keep them apart (a long vehicle sweeping over one that waits
	 * at its line, two vehicles that merge side by side, two that cross and both thought they could pass). Every vehicle that moves near a junction is driven ahead for a few
	 * seconds along its own route (the road, the connector path, the road after it) at its present speed, and so is every other body near it; where the two bodies would first touch,
	 * the one that would have to travel further to get there gives way and stops short of the place (a tie goes to the lower id, a standing body never gives way). The vehicle that
	 * goes on is never held by the one that gives way, which cannot make two vehicles wait for each other.
	 */
	void TrafficWorld::ComputeGuard()
	{
		GuardStopIn.assign(Vehicles.size(), Unlimited);
		GuardByPlayer.assign(Vehicles.size(), 0);
		if (!Params.bCollisionGuard || Vehicles.empty()) return;
		const Network& N = *NetPtr;
		constexpr int Steps = 9;        // poses ahead: 0 (now) .. Steps
		constexpr double Tick = 0.3;    // seconds between them
		struct Item
		{
			Vec2 Centre;
			double HalfLen = 0.0, HalfWidth = 0.0, Radius = 0.0, V = 0.0;
			int Vehicle = -1, Id = -1;
			bool bTraj = false;               // the poses ahead have been worked out
			bool bMoving = false;
			Vec2 C[Steps + 1], F[Steps + 1];  // the centre and the facing after k ticks
			double Z[Steps + 1] = {};         // the height of the road under the centre then
		};
		std::vector<Item> Items;
		Items.reserve(Vehicles.size() + Obstacles.size());
		std::vector<int> ItemOf(Vehicles.size(), -1);
		const auto Add = [&](int RoadId, double S, double D, int Dir, double HalfLen, double HalfWidth, double V, int Vehicle, int Id, bool bHeld)
		{
			if (RoadId < 0 || RoadId >= N.RoadCount()) return;
			Item It;
			BodyPose(N.RoadOf(RoadId), S, D, Dir, HalfLen, It.C[0], It.F[0]);
			It.Z[0] = N.RoadOf(RoadId).Point(S).Z;
			It.Centre = It.C[0];
			It.HalfLen = HalfLen;
			It.HalfWidth = HalfWidth;
			It.Radius = std::sqrt(HalfLen * HalfLen + HalfWidth * HalfWidth);
			It.Vehicle = Vehicle;
			It.Id = Id;
			if (bHeld && V < Params.GuardCreepSpeed) V = Params.GuardCreepSpeed;
			It.V = V;
			It.bMoving = Vehicle >= 0 && V >= Params.GuardMinSpeed;
			if (Vehicle >= 0) ItemOf[static_cast<size_t>(Vehicle)] = static_cast<int>(Items.size());
			Items.push_back(It);
		};
		for (size_t I = 0; I < Vehicles.size(); ++I)
		{
			const WorldVehicle& W = *Vehicles[I];
			if (W.bRemove || W.bPhantom) continue;
			const Driver& B = W.Brain;
			Add(B.RoadId, B.S, B.D, B.Dir, B.HalfLen(), B.HalfWidth(), B.State == DriverState::Crashed ? 0.0 : B.V, static_cast<int>(I), B.Id, Params.GuardCreepSpeed > 0.0 && W.GuardHeldFor > 0.0);
		}
		for (const Body& O : Obstacles) Add(O.Road, O.S, O.D, O.Dir, O.HalfLen, O.HalfWidth, 0.0, -1, -1, false);
		// the player's truck too (a fixed body where it is now, like an obstacle: its driving comes from outside): without it nothing kept a car on a
		// junction path from driving into a truck standing with its nose in the junction (2026-10-26, the traffic bodies work)
		if (bHasPlayer) for (const Body& P : PlayerPartList) Add(P.Road, P.S, P.D, P.Dir, P.HalfLen, P.HalfWidth, 0.0, -1, PlayerJunctionId, false); // every part (D80)
		if (Items.size() < 2) return;

		// where a moving vehicle's centre is after each tick: along its route at its present speed (a standing body stays where it is)
		const auto MakeTraj = [&](Item& It)
		{
			if (It.bTraj) return;
			It.bTraj = true;
			for (int K = 1; K <= Steps; ++K)
			{
				It.C[K] = It.C[0];
				It.F[K] = It.F[0];
				It.Z[K] = It.Z[0];
				}
				if (!It.bMoving) return;
			const WorldVehicle& W = *Vehicles[static_cast<size_t>(It.Vehicle)];
			const Driver& B = W.Brain;
			int Road = B.RoadId, Dir = B.Dir, Hop = 0;
			double S = B.S, D = B.D;
			int Conn = N.IsConnectorRoad(Road) ? -1 : W.Connector;
			int Planned = W.NextConnector;
			const double StepLen = It.V * Tick;
			for (int K = 1; K <= Steps; ++K)
			{
				double Step = StepLen;
				bool bLost = false;
				while (Step > 1e-9)
				{
					const double Len = RoadLength(Road);
					const double ToEnd = Dir > 0 ? Len - S : S;
					if (Step <= ToEnd)
					{
						S += Dir * Step;
						break;
					}
					Step -= ToEnd;
					if (++Hop > 8)
					{
						bLost = true;
						break;
					}
					if (N.IsConnectorRoad(Road))
					{
						const NetConnector& C = N.Connector(N.ConnectorOfRoad(Road));
						Road = C.ToRoad;
						Dir = C.ToEnd == 0 ? 1 : -1;
						S = Dir > 0 ? 0.0 : RoadLength(Road);
						D = N.LaneCoreD(Road, Dir, C.ToLane, S);
						Conn = Planned >= 0 && NextFits(C, Planned) ? Planned : LikelyConnector(Road, Dir);
						Planned = -1;
					}
					else
					{
						if (Conn < 0) Conn = LikelyConnector(Road, Dir);
						if (Conn < 0 || N.Connector(Conn).FromRoad != Road || N.Connector(Conn).FromEnd != Network::ExitEnd(Dir))
						{
							bLost = true; // a dead end, or a route nobody knows: it stops being followed
							break;
						}
						Road = N.Connector(Conn).PathRoadId;
						Dir = 1;
						S = 0.0;
						D = 0.0;
					}
				}
				if (bLost)
				{
					for (int Q = K; Q <= Steps; ++Q)
					{
						It.C[Q] = It.C[K - 1];
						It.F[Q] = It.F[K - 1];
						It.Z[Q] = It.Z[K - 1];
					}
					return;
				}
				BodyPose(N.RoadOf(Road), S, D, Dir, It.HalfLen, It.C[K], It.F[K]);
				It.Z[K] = N.RoadOf(Road).Point(S).Z;
			}
		};

		constexpr double Cell = 20.0;
		std::unordered_map<int64_t, std::vector<int>> Grid;
		const auto CellOf = [&](double X) { return static_cast<int64_t>(std::floor(X / Cell)); };
		const auto Key = [](int64_t Cx, int64_t Cy) { return Cx * 1000003 + Cy; };
		for (size_t K = 0; K < Items.size(); ++K) Grid[Key(CellOf(Items[K].Centre.X), CellOf(Items[K].Centre.Y))].push_back(static_cast<int>(K));
		std::vector<int> Candidates;
		for (size_t I = 0; I < Vehicles.size(); ++I)
		{
			if (ItemOf[I] < 0) continue;
			const WorldVehicle& W = *Vehicles[I];
			const Driver& B = W.Brain;
			Item& Me = Items[static_cast<size_t>(ItemOf[I])];
			if (!Me.bMoving || B.State == DriverState::Crashed) continue;
			if (!N.IsConnectorRoad(B.RoadId))
			{
				const double Len = RoadLength(B.RoadId);
				const double ToEnd = B.Dir > 0 ? Len - B.S : B.S;
				if (ToEnd > Params.GuardNear && Len - ToEnd > 0.7 * Params.GuardNear) continue; // far from both ends: the road's own rules rule
			}
			const double Brake = 0.8 * Max(B.Type->MaxBrake, 2.0);
			const double TNeed = 0.8 + B.V / Brake; // seconds before a touch that the vehicle must start to act: the delay of the brakes, then the braking itself
			const double Around = Me.Radius + B.V * (TNeed + 0.3) + 16.0;
			Candidates.clear();
			const int64_t Cx0 = CellOf(Me.Centre.X - Around), Cx1 = CellOf(Me.Centre.X + Around), Cy0 = CellOf(Me.Centre.Y - Around), Cy1 = CellOf(Me.Centre.Y + Around);
			for (int64_t Cx = Cx0; Cx <= Cx1; ++Cx)
				for (int64_t Cy = Cy0; Cy <= Cy1; ++Cy)
				{
					const auto It = Grid.find(Key(Cx, Cy));
					if (It == Grid.end()) continue;
					for (int J : It->second)
						if (J != ItemOf[I] && (Items[static_cast<size_t>(J)].Centre - Me.Centre).Length() < Around + Items[static_cast<size_t>(J)].Radius) Candidates.push_back(J);
				}
			if (Candidates.empty()) continue;
			MakeTraj(Me);
			const int KMax = std::min(Steps, static_cast<int>(std::ceil((TNeed + 0.3) / Tick)));
			double BestStop = Unlimited;
			bool bStopForPlayer = false;
			for (int J : Candidates)
			{
				Item& O = Items[static_cast<size_t>(J)];
				MakeTraj(O);
				for (int K = 0; K <= KMax; ++K)
				{
					if ((Me.C[K] - O.C[K]).Length() > Me.Radius + O.Radius) continue;
					if (std::fabs(Me.Z[K] - O.Z[K]) > Params.ContactDz) continue; // roads stacked above each other
					Vec2 Ca[4], Cb[4];
					RectCorners(Me.C[K], Me.F[K], Me.HalfLen, Max(Me.HalfWidth - 0.08, 0.2), Ca);
					RectCorners(O.C[K], O.F[K], O.HalfLen, O.HalfWidth, Cb);
					if (RectOverlapDepth(Ca, Cb) <= Params.GuardDepth) continue;
					// they touch after K ticks: whoever would have to travel further to get there gives way (a tie: the higher id; a standing or fixed body never does)
					const double Mine = Me.V * K * Tick, His = O.bMoving ? O.V * K * Tick : 0.0;
					const bool bTie = std::fabs(Mine - His) <= 0.5;
					const bool bIGiveWay = Mine > His + 0.5 || (bTie && (!O.bMoving || Me.Id > O.Id));
					if (bIGiveWay)
					{
						const double Stop = K == 0 ? 0.0 : Max(Me.V * (K - 1) * Tick - 0.3, 0.0);
						if (Stop < BestStop)
						{
							BestStop = Stop;
							bStopForPlayer = O.Id == PlayerJunctionId;
						}
					}
					break; // the first touch with this body decides
				}
			}
			GuardStopIn[I] = BestStop;
			GuardByPlayer[I] = bStopForPlayer ? 1 : 0;
		}
	}

	void TrafficWorld::Step(double Dt)
	{
		if (NetPtr == nullptr || !IsFinite(Dt) || Dt <= 0.0) return;
		Events.clear(); // what the drivers do in THIS step; the engine layer reads them after it (they were only ever cleared in Init: a list that grew for a whole session)
		const Network& N = *NetPtr;
		// the phase clock of the D77 bench: a few hundred nanoseconds a step
		auto Tp = std::chrono::steady_clock::now();
		const auto Lap = [&](int K) { const auto Now = std::chrono::steady_clock::now(); StatsData.PhaseMs[K] += std::chrono::duration<double, std::milli>(Now - Tp).count(); Tp = Now; };
		BuildSnapshot();
		Lap(0);
		ComputeGuard();
		UpdateMeters();
		Lap(1);

		// the meeting director plans the narrow-road encounters of every graph road
		{
			std::vector<Participant> Parts;
			Parts.reserve(Vehicles.size() + 1);
			for (const auto& W : Vehicles)
				if (!W->bRemove && !W->bPhantom && W->Brain.State != DriverState::Crashed && !N.IsConnectorRoad(W->Brain.RoadId)) Parts.push_back(W->Brain.ToParticipant(IsVisibleToPlayer(*W)));
			if (bHasPlayer)
			{
				Participant P;
				P.Id = -1;
				P.Road = Player.Road;
				P.S = Player.S;
				P.D = Player.ShapeHalfWidth > 0.0 ? Player.ShapeD : Player.D;
				P.V = Player.VAlong * Player.Dir;
				P.Dir = Player.Dir;
				P.HalfLen = Player.ShapeHalfWidth > 0.0 ? Player.ShapeHalfLen : Player.HalfLen;
				P.HalfWidth = Player.ShapeHalfWidth > 0.0 ? Player.ShapeHalfWidth : Player.HalfWidth; // the negotiator takes the bend from the road itself
				P.bIsPlayer = true;
				P.bHeavy = true;
				P.bVisible = true;
				P.bFlashing = bPlayerHeadlightFlash; // an edge: the director remembers it for a few seconds
				Parts.push_back(P);
			}
			Meetings.Step(Parts, [&N](int RoadId) { return N.PlacesOf(RoadId); }, Time);
		}
		Lap(2);

		// junction metering: a heavy vehicle does not enter an arm closed to heavies at its far end, and one coming in on an arm without the window does not
		// enter at all: it waits at this junction's line
		const auto MeterStops = [this, &N](const WorldVehicle& W, int Road, int Dir)
		{
			if (!Params.bMeterJunctions || W.Connector < 0 || W.Brain.Type == nullptr || !W.Brain.Type->bHeavy) return false;
			const NetConnector& C = N.Connector(W.Connector);
			return HeavyClosed.count({ C.ToRoad, C.ToEnd == 0 ? 1 : -1 }) != 0 || MeterHolds(C.Junction, Road, Dir);
		};

		// how long somebody has stood waiting for a road to clear, by the road and the direction of those he waits for
		std::map<std::pair<int, int>, double> HoldsUp;
		for (const auto& Wp : Vehicles)
		{
			if (!Params.bReserveEntry || Wp->bRemove || !Wp->bEntryHeld || Wp->Connector < 0) continue;
			const NetConnector& C = N.Connector(Wp->Connector);
			double& H = HoldsUp[{ C.ToRoad, C.ToEnd == 0 ? -1 : 1 }];
			H = Max(H, Wp->StandFor);
		}

		// route choice on the way to a junction, then the junction control for everybody near one
		JunctionVehicles.clear();
		for (size_t I = 0; I < Vehicles.size(); ++I)
		{
			WorldVehicle& W = *Vehicles[I];
			if (W.bRemove) continue;
			const Snap& Me = Snaps[I];
			const bool bPath = N.IsConnectorRoad(Me.Road);
			if (!bPath)
			{
				if (W.Connector >= 0)
				{
					const NetConnector& C = N.Connector(W.Connector);
					if (C.FromRoad != Me.Road || C.FromEnd != Network::ExitEnd(Me.Dir)) W.Connector = -1;
				}
				if (W.Connector < 0)
				{
					const double ToEnd = Me.Dir > 0 ? RoadLength(Me.Road) - Me.S : Me.S;
					if (ToEnd - Me.HalfLen < Params.RouteLookAhead) ChooseRoute(W, Me);
				}
				if (W.Connector < 0) continue;
			}
			if (W.bJamPhantom) continue; // a vehicle that goes through a jam is nobody to the junction control: it waits for nobody and nobody waits for it
			const Driver& B = W.Brain;
			JunctionVehicle JV;
			JV.Id = Me.Id;
			JV.Owner = Me.Id;
			JV.RoadId = Me.Road;
			JV.Dir = Me.Dir;
			JV.S = Me.S;
			JV.V = Max(Me.V, 0.0);
			JV.HalfLen = Me.HalfLen;
			JV.HalfWidth = Me.HalfWidth;
			JV.Connector = bPath ? N.ConnectorOfRoad(Me.Road) : W.Connector;
			JV.MaxBrake = B.Type->MaxBrake;
			JV.ComfortBrake = B.Type->ComfortBrake;
			JV.Accel = B.Acceleration();
			JV.VWanted = B.CruiseSpeed();
			if (!bPath)
			{
				// held at its line by a world rule (the entry reservation as of the last step): nobody at the junction gives way to it
				JV.bHeld = (Params.bReserveEntry && W.bEntryHeld) || MeterStops(W, Me.Road, Me.Dir);
				const auto Hu = HoldsUp.find({ Me.Road, Me.Dir });
				if (Hu != HoldsUp.end()) JV.HoldsUpFor = Hu->second;
				const double Limit = N.SpeedLimitMs(Me.Road, Me.S);
				if (Limit > 0.0) JV.VWanted = Min(JV.VWanted, Limit);
			}
			JunctionVehicles.push_back(JV);
			// Already on its way to the junction after this one (the link between them may be a few metres): seen there as a vehicle behind the start of
			// the road beyond, under another id, so that the vehicles there make room for it and it makes room for them
			const int ThisConnector = bPath ? N.ConnectorOfRoad(Me.Road) : W.Connector;
			const NetConnector& From = N.Connector(ThisConnector);
			if (W.NextConnector < 0 && !bPath) W.NextConnector = PickConnector(W, From.ToRoad, From.ToEnd == 0 ? 1 : -1, !W.Plan.empty() && W.Plan.front() == ThisConnector ? 1 : 0);
			if (W.NextConnector >= 0 && NextFits(From, W.NextConnector))
			{
				const double ToEndCentre = Me.Dir > 0 ? RoadLength(Me.Road) - Me.S : Me.S;
				const double Remaining = bPath ? Max(From.Length - Me.S, 0.0) : Max(ToEndCentre, 0.0) + From.Length; // from its centre to the end of this junction
				const int ToDir = From.ToEnd == 0 ? 1 : -1;
				JunctionVehicle Virtual = JV;
				Virtual.Id = Me.Id + VirtualOffset;
				Virtual.Owner = Me.Id;
				Virtual.bHeld = false; // the hold is at this junction's line, not at the next one's
				Virtual.HoldsUpFor = 0.0;
				Virtual.RoadId = From.ToRoad;
				Virtual.Dir = ToDir;
				Virtual.S = ToDir > 0 ? -Remaining : RoadLength(From.ToRoad) + Remaining;
				Virtual.Connector = W.NextConnector;
				Virtual.bGhost = !bPath; // a vehicle that is still outside the first junction is asked about the next one but does not hold up anybody there
				Virtual.StoodFor = !bPath && std::fabs(Me.V) < 0.3 ? W.StandFor : 0.0;
				const double RoadLimit = N.SpeedLimitMs(From.ToRoad, ToDir > 0 ? 0.0 : RoadLength(From.ToRoad));
				if (RoadLimit > 0.0) Virtual.VWanted = Min(B.CruiseSpeed(), RoadLimit);
				JunctionVehicles.push_back(Virtual);
			}
		}
		// the player is a real road user at a junction too: seen in the zones and on the roads a movement feeds, so an AI vehicle gives way to a player who has
		// got there first or is already crossing, exactly as it would to another vehicle (the player gets no verdict back: his driving comes from outside)
		if (bHasPlayer && Player.Road >= 0 && Player.Road < N.RoadCount() && IsFinite(Player.S) && IsFinite(Player.VAlong))
		{
			const bool bPath = N.IsConnectorRoad(Player.Road);
			const int Conn = bPath ? N.ConnectorOfRoad(Player.Road) : LikelyConnector(Player.Road, Player.Dir);
			if (Conn >= 0)
			{
				JunctionVehicle JV;
				JV.Id = PlayerJunctionId;
				JV.RoadId = Player.Road;
				JV.Dir = Player.Dir;
				JV.S = Player.S;
				JV.V = Max(Player.VAlong * Player.Dir, 0.0); // VAlong is signed along the road's own direction; Dir turns it into a forward speed
				JV.HalfLen = Player.HalfLen;
				JV.HalfWidth = Player.HalfWidth;
				JV.Connector = Conn;
				JunctionVehicles.push_back(JV);
			}
		}
		Control.Step(Time, JunctionVehicles);
		Lap(3);

		// every driver thinks and moves; then the handover to the next road
		for (size_t I = 0; I < Vehicles.size(); ++I)
		{
			WorldVehicle& W = *Vehicles[I];
			if (W.bRemove) continue;
			Driver& B = W.Brain;
			const Snap& Me = Snaps[I];
			const bool bPath = N.IsConnectorRoad(Me.Road);
			const double ToEnd = Me.Dir > 0 ? RoadLength(Me.Road) - Me.S : Me.S;
			const double FrontToEnd = ToEnd - Me.HalfLen;

			DriverEnv Env;
			Env.TheRoad = &N.RoadOf(Me.Road);
			static const std::vector<Body> NoBodies;
			Env.Bodies = W.bPhantom ? &NoBodies : &BodiesOf[static_cast<size_t>(Me.Road)];
			Env.Director = &Meetings;
			Env.Time = Time;
			Env.bNight = Params.bNight;
			Env.bFog = Params.bFog;
			Env.FogVisibilityM = Params.FogVisibilityM;
			Env.Wetness = Params.Wetness;
			Env.Shoulder = Params.Shoulder;
			Env.bHasPlayer = bHasPlayer;
			Env.Player = Player;
			Env.bPlayerHonking = bPlayerHonking;
			Env.bPlayerHeadlightFlash = bPlayerHeadlightFlash;
			Env.bPlayerHazards = bPlayerHazards;
			Env.Settings = Settings;
			Env.Events = &Events;
			Env.bDebug = Params.bDebug && (Params.DebugVehicleId < 0 || Params.DebugVehicleId == Me.Id);
			Env.bEndsHandledOutside = true;
			Env.bMeetingsDirected = true;
			Env.OvertakeEndMargin = !bPath && W.Connector >= 0 ? Params.OvertakeEndMargin : 10.0;
			// the turn the vehicle will take (for its indicators): the chosen connector's kind, or the kind of the path it is on (a U-turn goes right in left-hand traffic)
			{
				const int K = bPath ? N.ConnectorOfRoad(Me.Road) : W.Connector;
				if (K >= 0)
				{
					const ConnectorKind Kind = N.Connector(K).Kind;
					Env.TurnAhead = Kind == ConnectorKind::Left ? -1 : (Kind == ConnectorKind::Right || Kind == ConnectorKind::UTurn) ? 1 : 0;
					Env.TurnIn = bPath ? 0.0 : Max(FrontToEnd, 0.0);
				}
			}

			// the speed of the road, and of the turn to come
			double Limit = Unlimited;
			if (bPath)
			{
				Limit = N.Connector(N.ConnectorOfRoad(Me.Road)).VmaxMs;
			}
			else
			{
				const double RoadLimit = N.SpeedLimitMs(Me.Road, Me.S);
				if (RoadLimit > 0.0) Limit = RoadLimit;
				if (W.Connector >= 0)
				{
					// comfortable braking from here to the speed the connector allows at its start
					const double Vc = N.Connector(W.Connector).VmaxMs;
					Limit = Min(Limit, std::sqrt(Vc * Vc + 2.0 * 2.0 * Max(FrontToEnd, 0.0)));
				}
			}
			Env.SpeedLimit = Limit;

			// a stop line, or the end of a dead end the vehicle may not drive out of
			double StopFinal = Unlimited;
			bool bChainBinding = false;
			int ChainWhy = 0;
			if (!bPath)
			{
				const JunctionVerdict& Vd = Control.VerdictFor(Me.Id);
				if (Vd.bStop) StopFinal = Vd.StopIn;
				else if (W.Connector < 0 && (!Params.bDeadEndsAreExits || EveryExitClosed(Me.Road, Me.Dir))) StopFinal = Max(FrontToEnd - 1.0, 0.0); // no route chosen: a real dead end (or a ring with nothing else) exits as usual, but a road that only looks like one because every way out is closed right now must still queue, not run past its own end
			}
			// The junction after the next road holds it back: it may wait on the road between when the whole vehicle fits there, else it waits before
			// this junction (standing inside one junction for the next is how a cluster of junctions locks up).
			if (Params.bChainStops && W.NextConnector >= 0 && W.StandFor < Params.ChainPatience)
			{
				const int ThisConnector = bPath ? N.ConnectorOfRoad(Me.Road) : W.Connector;
				if (ThisConnector >= 0 && NextFits(N.Connector(ThisConnector), W.NextConnector))
				{
					const NetConnector& From = N.Connector(ThisConnector);
					const JunctionVerdict& Vb = Control.VerdictFor(Me.Id + VirtualOffset);
					if (Vb.bStop && (Params.bChainHoldOnPriority || Vb.Why != JunctionVerdict::Reason::Priority))
					{
						const double ToEndOfJunction = bPath ? Max(From.Length - Me.S - Me.HalfLen, 0.0) : FrontToEnd + From.Length; // from its front to where this junction ends
						const double Room = Vb.StopIn - ToEndOfJunction;                                                    // road between that and the next stop mark
						const double Before = StopFinal;
						if (Room >= 2.0 * Me.HalfLen + 1.0) StopFinal = Min(StopFinal, Vb.StopIn);
						else if (!bPath) StopFinal = Min(StopFinal, Max(FrontToEnd - Params.Junction.StopMargin - From.Setback, 0.0));
						bChainBinding = StopFinal < Before;
						ChainWhy = static_cast<int>(Vb.Why);
					}
				}
			}
			// section reservation at the entry (game policy, see WorldParams::bReserveEntry)
			if (!bPath && Params.bReserveEntry && W.Connector >= 0)
			{
				const NetConnector& Cn = N.Connector(W.Connector);
				if (FrontToEnd > Params.EntryLookahead) W.bEntryHeld = false;
				else if (Time - W.EntryCheckAt >= Params.EntryRecheck || FrontToEnd < 15.0) // every tick in the last 15 m: a spawn at the far end must not slip in between two checks
				{
					W.EntryCheckAt = Time;
					W.bEntryHeld = EntryReserved(I, Cn.ToRoad, Cn.ToEnd == 0 ? 1 : -1);
				}
				if (W.bEntryHeld) StopFinal = Min(StopFinal, Max(FrontToEnd - Params.Junction.StopMargin - Cn.Setback, 0.0));
			}
			if (!bPath && MeterStops(W, Me.Road, Me.Dir))
				StopFinal = Min(StopFinal, Max(FrontToEnd - Params.Junction.StopMargin - N.Connector(W.Connector).Setback, 0.0));
			bool bGuardBinding = false;
			if (I < GuardStopIn.size() && GuardStopIn[I] < StopFinal && Time >= W.GuardExemptUntil)
			{
				StopFinal = GuardStopIn[I];
				bGuardBinding = true;
			}
			// A vehicle currently inside its own exemption window (just given up waiting on patience) still had a real predicted
			// conflict this tick -- it is not let go at a normal driving speed into whatever that was, only allowed to creep past
			// it, the same cautious speed a vehicle the guard is actively holding is assumed to creep at (D-connector, 2026-10-24:
			// without this, "give up and go" meant accelerating at a completely normal pace straight into a body that, this one
			// specific time, really was never going to move -- see DECISIONS.md).
			// The cap holds for the whole window, not only on the ticks the guard still predicts the conflict: at a creep the guard looks less than a metre
			// ahead, so it lost the body every other tick and the car sped up into it (1.5 m/s, Player_ACarTheGuardLetsGoCreepsPastAnObstacle, 2026-10-26).
			if (Time < W.GuardExemptUntil) Env.SpeedLimit = Min(Env.SpeedLimit, Params.GuardCreepSpeed);
			if (StopFinal < Unlimited) Env.ExternalStopIn = StopFinal;

			Body Lead;
			double LeadGap = 0.0;
			W.LeadAgent = -1;
			if (!W.bPhantom && FindLead(I, Lead, LeadGap))
			{
				Env.bHasVirtualLead = true;
				Env.VirtualLead = Lead;
				Env.VirtualLeadGap = LeadGap;
				W.LeadAgent = Lead.AgentId;
			}

			++StatsData.Ticks;
			if (Env.Time >= B.NextThinkAt()) ++StatsData.Thinks;
			if (!B.Tick(Env, Dt))
			{
				W.bRemove = true;
				++StatsData.RemovedByDirector;
				continue;
			}

			if (bGuardBinding)
			{
				++StatsData.GuardBrakings;
				if (std::fabs(B.V) < 0.3)
				{
					W.GuardHeldFor += Dt;
					StatsData.GuardHeldSeconds += Dt;
					StatsData.WorstGuardHold = Max(StatsData.WorstGuardHold, W.GuardHeldFor);
					if (Params.GuardPatience > 0.0 && W.GuardHeldFor >= Params.GuardPatience && !(I < GuardByPlayer.size() && GuardByPlayer[I])) // the player waits for nobody's rule: a car never gives up on the truck and drives into it
					{
						W.GuardExemptUntil = Time + Params.GuardGrace;
						W.GuardHeldFor = 0.0;
					}
				}
				else
				{
					W.GuardHeldFor = 0.0;
				}
			}
			else
			{
				W.GuardHeldFor = 0.0;
			}
			const double Moved = std::fabs(B.V) * Dt;
			if (W.bPhantom)
			{
				W.PhantomTravel += Moved;
				const bool bOverlapsNow = OverlapsOthers(I);
				if (bOverlapsNow) W.bPhantomEncountered = true;
				// "not overlapping anyone" also holds before a phantom has ever reached whoever it was meant to get past (on a short link,
				// PhaseDistance alone can be covered while still approaching): that is not a clear pass, so it only ends the phantom early
				// once it has actually overlapped somebody and come out the other side. The 3x hard cap still ends it regardless (a false
				// trigger, or truly nobody in the way, must not phase a vehicle for ever).
				if (W.PhantomTravel >= Params.PhaseDistance && ((W.bPhantomEncountered && !bOverlapsNow) || W.PhantomTravel >= 3.0 * Params.PhaseDistance))
				{
					W.bPhantom = false;
					W.bJamPhantom = false;
					W.bPhantomEncountered = false;
				}
			}
			W.Travelled += Moved;
			W.Age += Dt;
			StatsData.Distance += Moved;
			AdvanceStall(W.StandFor, W.StallAnchor, W.Travelled, B.V, Dt, Params.StallProgress);
			if (W.StandFor > 0.0)
			{
				const JunctionVerdict& Sv = Control.VerdictFor(B.Id);
				if (Sv.bStop && Sv.Why == JunctionVerdict::Reason::Signal) W.NonSignalStand = 0.0;
				else W.NonSignalStand += Dt;
			}
			else
			{
				W.NonSignalStand = 0.0;
			}
			if (W.StandFor > 0.0)
			{
				W.LongestStand = Max(W.LongestStand, W.StandFor);
				if (bChainBinding)
				{
					W.ChainHeldFor += Dt;
					StatsData.ChainHeldSeconds += Dt;
					StatsData.ChainHeldBy[ChainWhy & 7] += Dt;
					StatsData.WorstChainHold = Max(StatsData.WorstChainHold, W.ChainHeldFor);
				}
				else
				{
					NoteChainHold(W);
				}
				StatsData.WorstStand = Max(StatsData.WorstStand, W.StandFor);
				if (W.StandFor >= 60.0 && W.StandFor - Dt < 60.0) ++StatsData.LongStands;
				if (W.StandFor >= Params.JamRemoveAfter && !IsVisibleToPlayer(W) && !(Control.VerdictFor(B.Id).bStop && Control.VerdictFor(B.Id).Why == JunctionVerdict::Reason::Signal))
				{
					W.bRemove = true;
					++StatsData.JamRemovals;
					// the last resort of a meeting nobody could solve (head decision 30 Oct, game policy): only unseen, and logged with the reason
					if (StatsData.RemovalLog.size() < 30)
					{
						const Plan& Pl = Meetings.PlanFor(B.Id);
						StatsData.RemovalLog.push_back(Fmt("t %.1f vehicle %d unseen after %.0f s standing: %s", Time, B.Id, W.StandFor, Pl.bBlocked ? Pl.Why.c_str() : "a jam"));
					}
					continue;
				}
			}
			else
			{
				NoteChainHold(W);
			}
			Handover(W);
		}

		Lap(4);
		DetectContacts();
		Lap(5);
		RemoveMarked();
		Time += Dt;
	}

	bool TrafficWorld::OverlapsOthers(size_t Index) const
	{
		const Snap& Me = Snaps[Index];
		if (Me.Road < 0 || static_cast<size_t>(Me.Road) >= OnRoad.size()) return false;
		for (int J : OnRoad[static_cast<size_t>(Me.Road)])
		{
			if (static_cast<size_t>(J) == Index) continue;
			const Snap& O = Snaps[static_cast<size_t>(J)];
			if (std::fabs(O.S - Me.S) < O.HalfLen + Me.HalfLen + 0.3 && std::fabs(O.D - Me.D) < O.HalfWidth + Me.HalfWidth + 0.1) return true;
		}
		return false;
	}

	void TrafficWorld::ApplyMeter(JunctionMeter& M, bool bActiveOpen)
	{
		// the gate closes the arms to heavy vehicles only (spawns and entries at the far ends): a car and a truck pass where two trucks cannot
		for (size_t A = 0; A < M.Arms.size(); ++A)
		{
			const bool bOpen = static_cast<int>(A) == M.Active && bActiveOpen;
			if (bOpen) HeavyClosed.erase(M.Arms[A]);
			else HeavyClosed.insert(M.Arms[A]);
		}
	}

	void TrafficWorld::UpdateMeters()
	{
		if (!Params.bMeterJunctions || NetPtr == nullptr) return;
		const Network& N = *NetPtr;
		if (!bMetersBuilt)
		{
			bMetersBuilt = true;
			for (int K = 0; K < N.ConnectorCount(); ++K)
			{
				const NetConnector& Cn = N.Connector(K);
				if (Cn.FromRoad < 0 || Cn.FromRoad >= N.GraphRoadCount()) continue;
				JunctionMeter& M = Meters[Cn.Junction];
				const std::pair<int, int> Arm{ Cn.FromRoad, Cn.FromEnd == 1 ? 1 : -1 }; // the arm and the direction that comes in to the junction
				if (std::find(M.Arms.begin(), M.Arms.end(), Arm) == M.Arms.end()) M.Arms.push_back(Arm);
			}
			int Order = 0;
			for (auto& [J, M] : Meters)
			{
				M.Order = Order++;
				for (size_t A = 0; A < M.Arms.size(); ++A) ArmJunction[M.Arms[A]] = { J, static_cast<int>(A) };
			}
		}
		// a junction meters only if one of its arms is one-way for two of the widest heavy vehicles of the type table (nothing to do on a 7.0 m road):
		// checked the first time a heavy vehicle comes near it, not for the whole map in the first step
		const VehicleType* Widest = nullptr;
		for (const VehicleType& T : Types)
			if (T.bHeavy && (Widest == nullptr || T.Width > Widest->Width)) Widest = &T;
		const auto Check = [&](JunctionMeter& M)
		{
			if (M.bChecked) return;
			M.bChecked = true;
			if (Widest == nullptr) return;
			const VehicleEnvelope E = EnvelopeOf(*Widest);
			for (const auto& Arm : M.Arms)
			{
				const double L = RoadLength(Arm.first);
				if (PairBlocked(Arm.first, -Arm.second, Arm.second > 0 ? L : 0.0, E, E, Arm.second > 0 ? 0.0 : L))
				{
					if (!M.bCapable) M.WhyCapable = Fmt("road %d (%.0f m) is one-way for two %s", Arm.first, L, Widest->Name.c_str());
					M.bCapable = true;
				}
			}
		};
		// the heavy vehicles of this step by the junctions they concern, in one pass (it was every vehicle for every metered junction of the map: 20-26 ms a
		// step on the real map). Per arm, the first of these that holds counts, as before: on the arm, else in the junction committed to it, else coming up
		// to its far end (demand)
		struct Tally
		{
			std::vector<int> HeavyIn, Demand;
			std::vector<double> Nearest;
			bool bBoxBusy = false;
			int J = -1;
		};
		std::vector<Tally> Tallies;
		++MeterStep;
		const auto TallyOf = [&](int J) -> Tally*
		{
			const auto ItM = Meters.find(J);
			if (ItM == Meters.end()) return nullptr;
			JunctionMeter& M = ItM->second;
			Check(M);
			if (!M.bCapable) return nullptr;
			if (M.TallyStep != MeterStep)
			{
				M.TallyStep = MeterStep;
				M.TallyIndex = static_cast<int>(Tallies.size());
				Tally T;
				T.J = J;
				T.HeavyIn.assign(M.Arms.size(), 0);
				T.Demand.assign(M.Arms.size(), 0);
				T.Nearest.assign(M.Arms.size(), Unlimited);
				Tallies.push_back(std::move(T));
			}
			return &Tallies[static_cast<size_t>(M.TallyIndex)];
		};
		for (const auto& Wp : Vehicles)
		{
			const Driver& B = Wp->Brain;
			if (Wp->bRemove || B.Type == nullptr || !B.Type->bHeavy) continue;
			if (N.IsConnectorRoad(B.RoadId))
			{
				const int K = N.ConnectorOfRoad(B.RoadId);
				if (K < 0) continue;
				const NetConnector& Cn = N.Connector(K);
				if (Tally* T = TallyOf(Cn.Junction)) T->bBoxBusy = true;
				// inside the junction at the far end, committed to this arm: it is on the arm already as far as the window goes
				const auto ItA = ArmJunction.find({ Cn.ToRoad, Cn.ToEnd == 0 ? 1 : -1 });
				if (ItA == ArmJunction.end()) continue;
				if (Tally* T = TallyOf(ItA->second.first))
				{
					const size_t A = static_cast<size_t>(ItA->second.second);
					++T->HeavyIn[A];
					T->Nearest[A] = Min(T->Nearest[A], RoadLength(Cn.ToRoad));
				}
				continue;
			}
			const double ToEnd = B.Dir > 0 ? RoadLength(B.RoadId) - B.S : B.S;
			const std::pair<int, int> OnArm{ B.RoadId, B.Dir };
			const auto ItA = ArmJunction.find(OnArm);
			if (ItA != ArmJunction.end())
				if (Tally* T = TallyOf(ItA->second.first))
				{
					const size_t A = static_cast<size_t>(ItA->second.second);
					++T->HeavyIn[A];
					T->Nearest[A] = Min(T->Nearest[A], ToEnd);
				}
			if (Wp->Connector < 0) continue;
			// waiting at (or coming up to) the far end of the arm it goes into: demand for its window, behind everybody already on it
			const NetConnector& Cn = N.Connector(Wp->Connector);
			const std::pair<int, int> Into{ Cn.ToRoad, Cn.ToEnd == 0 ? 1 : -1 };
			if (Into == OnArm || Max(0.0, ToEnd - B.HalfLen()) > Params.EntryLookahead) continue;
			const auto ItD = ArmJunction.find(Into);
			if (ItD == ArmJunction.end()) continue;
			if (Tally* T = TallyOf(ItD->second.first))
			{
				const size_t A = static_cast<size_t>(ItD->second.second);
				++T->Demand[A];
				T->Nearest[A] = Min(T->Nearest[A], RoadLength(Into.first) + ToEnd);
			}
		}
		// which junction meters each arm (its far end is closed by that junction), and what the first heavy vehicle on a junction's active arm waits for
		const auto OwnerOf = [&](const std::pair<int, int>& Arm) -> const std::pair<int, int>*
		{
			const auto It = ArmJunction.find(Arm);
			if (It == ArmJunction.end()) return nullptr;
			const auto ItM = Meters.find(It->second.first);
			return ItM != Meters.end() && ItM->second.bCapable ? &It->second : nullptr;
		};
		struct FrontWait
		{
			int HeldBy = -1; // the junction whose closed arm the first heavy vehicle waits for, -1 if none
			int NeededArm = -1; // that arm, as an index in that junction's arms
			double Stand = 0.0;
			bool bEntryHeld = false; // held at the line by somebody on (or coming in on) the road it wants
		};
		const auto ActiveFront = [&](int J) -> FrontWait
		{
			FrontWait Out;
			const auto ItM = Meters.find(J);
			if (ItM == Meters.end() || !ItM->second.bOn || ItM->second.Active < 0) return Out;
			const std::pair<int, int>& Arm = ItM->second.Arms[static_cast<size_t>(ItM->second.Active)];
			double Best = Unlimited;
			const WorldVehicle* Front = nullptr;
			for (const auto& Wp : Vehicles)
			{
				const Driver& B = Wp->Brain;
				if (Wp->bRemove || B.Type == nullptr || !B.Type->bHeavy || B.RoadId != Arm.first || B.Dir != Arm.second) continue;
				const double ToEnd = B.Dir > 0 ? RoadLength(B.RoadId) - B.S : B.S;
				if (ToEnd < Best)
				{
					Best = ToEnd;
					Front = Wp.get();
				}
			}
			if (Front == nullptr || Front->Connector < 0) return Out;
			Out.bEntryHeld = Front->bEntryHeld;
			Out.Stand = Front->StandFor;
			const NetConnector& Cn = N.Connector(Front->Connector);
			const std::pair<int, int> Next{ Cn.ToRoad, Cn.ToEnd == 0 ? 1 : -1 };
			const std::pair<int, int>* Owner = HeavyClosed.count(Next) == 0 ? nullptr : OwnerOf(Next);
			if (Owner == nullptr) return Out;
			Out.HeldBy = Owner->first;
			Out.NeededArm = Owner->second;
			return Out;
		};
		// only the junctions a heavy vehicle concerns this step and those metering already have anything to decide; in the meters' own order
		std::vector<std::pair<int, int>> Todo; // order, junction
		Todo.reserve(Tallies.size() + MetersOn.size());
		for (const Tally& T : Tallies) Todo.push_back({ Meters.find(T.J)->second.Order, T.J });
		for (const int J : MetersOn)
		{
			const auto ItM = Meters.find(J);
			if (ItM != Meters.end() && ItM->second.TallyStep != MeterStep) Todo.push_back({ ItM->second.Order, J });
		}
		std::sort(Todo.begin(), Todo.end());
		for (const auto& [Order, J] : Todo)
		{
			(void)Order;
			JunctionMeter& M = Meters.find(J)->second;
			if (!M.bCapable || M.Arms.empty()) continue;
			const int Na = static_cast<int>(M.Arms.size());
			// heavy vehicles inbound on each arm, and how close the nearest is to the junction (arrival order); a heavy vehicle inside the junction: no window
			// changes until it is out (it may be heading into the arm that would open). A junction no heavy vehicle concerns this step has none of them
			if (M.TallyStep != MeterStep && !M.bOn) continue;
			Tally None;
			if (M.TallyStep != MeterStep)
			{
				None.HeavyIn.assign(M.Arms.size(), 0);
				None.Demand.assign(M.Arms.size(), 0);
				None.Nearest.assign(M.Arms.size(), Unlimited);
			}
			const Tally& Tl = M.TallyStep == MeterStep ? Tallies[static_cast<size_t>(M.TallyIndex)] : None;
			const std::vector<int>& HeavyIn = Tl.HeavyIn;
			const std::vector<int>& Demand = Tl.Demand;
			const std::vector<double>& Nearest = Tl.Nearest;
			const bool bBoxBusy = Tl.bBoxBusy;
			int Total = 0;
			for (int H : HeavyIn) Total += H;
			if (!M.bOn)
			{
				if (Total == 0) continue;
				M.bOn = true;
				MetersOn.insert(J);
				++StatsData.TokenEngagements;
				M.Active = static_cast<int>(std::min_element(Nearest.begin(), Nearest.end()) - Nearest.begin());
				StatsData.MeterLog.push_back(Fmt("t %.1f junction %d metering ON: %d heavy vehicle(s) coming in, first window to road %d; %s", Time, J, Total, M.Arms[static_cast<size_t>(M.Active)].first, M.WhyCapable.c_str()));
				if (StatsData.MeterLog.size() > 200) StatsData.MeterLog.erase(StatsData.MeterLog.begin());
				M.WindowStart = Time;
				M.EmptyWindows = 0;
				ApplyMeter(M, true);
				continue;
			}
			const bool bWindowOver = Time - M.WindowStart >= Params.MeterWindow;
			// two metered junctions on one link: each active arm's first truck can wait for the other junction's window on the link, a cycle. The window over,
			// the junction whose waiting truck has stood the shorter time (a tie: the higher id) gives its window to the arm the other one's truck needs
			int YieldTo = -1;
			if (HeavyIn[static_cast<size_t>(M.Active)] > 0 && bWindowOver)
			{
				const FrontWait Mine = ActiveFront(J);
				const FrontWait Theirs = Mine.HeldBy >= 0 && Mine.HeldBy != J ? ActiveFront(Mine.HeldBy) : FrontWait();
				if (Theirs.HeldBy == J && Theirs.NeededArm != M.Active && (Theirs.Stand > Mine.Stand || (Theirs.Stand == Mine.Stand && J > Mine.HeldBy)))
					YieldTo = Theirs.NeededArm;
				// its first truck cannot get into the road it wants because a truck waits there to come in (on an arm of this junction, held by this window): the
				// window goes to the waiting arm, which clears the road (the swap of two trucks across one junction on roads one-way for the pair)
				double Best = Unlimited;
				if (YieldTo < 0 && Mine.bEntryHeld)
					for (int A = 0; A < Na; ++A)
						if (A != M.Active && HeavyIn[static_cast<size_t>(A)] > 0 && Nearest[static_cast<size_t>(A)] < Best)
						{
							Best = Nearest[static_cast<size_t>(A)];
							YieldTo = A;
						}
			}
			// otherwise the active arm keeps its window until it has drained
			if (HeavyIn[static_cast<size_t>(M.Active)] > 0 && YieldTo < 0)
			{
				// its window is over: no more feed into it, it drains what is on it
				if (bWindowOver) ApplyMeter(M, false);
				continue;
			}
			if (bBoxBusy) continue;
			bool bOthersWaiting = false;
			for (int A = 0; A < Na; ++A) bOthersWaiting |= A != M.Active && HeavyIn[static_cast<size_t>(A)] + Demand[static_cast<size_t>(A)] > 0;
			// an empty active arm with a truck coming up to its far end keeps its window till the window is over
			if (!bWindowOver && (!bOthersWaiting || Demand[static_cast<size_t>(M.Active)] > 0)) continue;
			// next arm: the one whose heavy vehicle is nearest the junction, else the next in turn (its far end opens for a window)
			int Next = YieldTo;
			double Best = Unlimited;
			for (int A = 0; A < Na && YieldTo < 0; ++A)
				if (A != M.Active && HeavyIn[static_cast<size_t>(A)] + Demand[static_cast<size_t>(A)] > 0 && Nearest[static_cast<size_t>(A)] < Best)
				{
					Best = Nearest[static_cast<size_t>(A)];
					Next = A;
				}
			if (Next < 0)
			{
				// a full round of windows with no heavy vehicle: stop metering, everything opens
				if (++M.EmptyWindows >= Na)
				{
					M.bOn = false;
					MetersOn.erase(J);
					M.Active = -1;
					StatsData.MeterLog.push_back(Fmt("t %.1f junction %d metering OFF: a full round of windows with no heavy vehicle coming in", Time, J));
					if (StatsData.MeterLog.size() > 200) StatsData.MeterLog.erase(StatsData.MeterLog.begin());
					for (const auto& Arm : M.Arms) HeavyClosed.erase(Arm);
					continue;
				}
				Next = (M.Active + 1) % Na;
			}
			else M.EmptyWindows = 0;
			M.Active = Next;
			M.WindowStart = Time;
			ApplyMeter(M, true);
		}
	}

	bool TrafficWorld::MeterHolds(int Junction, int Road, int Dir) const
	{
		const auto It = Meters.find(Junction);
		if (It == Meters.end() || !It->second.bOn || It->second.Active < 0) return false;
		return It->second.Arms[static_cast<size_t>(It->second.Active)] != std::pair<int, int>(Road, Dir);
	}

	bool TrafficWorld::PairBits::operator==(const PairBits& O) const
	{
		return Road == O.Road && Dir == O.Dir && std::memcmp(Bits, O.Bits, sizeof(Bits)) == 0 && NameA == O.NameA && NameB == O.NameB;
	}

	size_t TrafficWorld::PairBitsHash::operator()(const PairBits& K) const
	{
		uint64_t H = 1469598103934665603ull ^ (static_cast<uint64_t>(static_cast<uint32_t>(K.Road)) << 2) ^ static_cast<uint64_t>(K.Dir + 1);
		for (const uint64_t B : K.Bits) H = (H ^ B) * 1099511628211ull;
		return static_cast<size_t>(H ^ std::hash<std::string>()(K.NameA) ^ (std::hash<std::string>()(K.NameB) << 1));
	}

	bool TrafficWorld::PairBlocked(int Road, int Dir, double FromS, const VehicleEnvelope& Mine, const VehicleEnvelope& Theirs, double TheirS) const
	{
		const Network& N = *NetPtr;
		if (Road < 0 || Road >= N.RoadCount() || N.IsConnectorRoad(Road)) return false;
		Corridor C;
		C.R = &N.RoadOf(Road);
		const NegParams& Np = Params.Director.Negotiation;
		// the road's narrowest carriageway and tightest bend, once per road (the geometry does not change): a road wide enough for the pair is never reserved
		auto ItG = RoadGeom.find(Road);
		if (ItG == RoadGeom.end())
		{
			std::pair<double, double> G2{ Unlimited, Unlimited };
			for (double S = 0.0; S <= C.R->Length() + 1e-9; S += 2.0)
			{
				G2.first = Min(G2.first, C.LaneLimit(S, -1) + C.LaneLimit(S, 1));
				G2.second = Min(G2.second, C.Radius(S));
			}
			ItG = RoadGeom.emplace(Road, G2).first;
		}
		// the cheap bound first: both swept bands at the tightest bend, the larger margin on both sides, against the narrowest width
		const double Rt = Max(ItG->second.second - ItG->second.first * 0.25, 0.1);
		const double Oa = OffTracking(Mine, Rt), Ob = OffTracking(Theirs, Rt);
		const double Bound = 2.0 * PassingHalfWidth(Mine, Theirs) + Oa + 2.0 * PassingHalfWidth(Theirs, Mine) + Ob + PassingClearance(0.0) +
			2.0 * (Max(Np.EdgeMargin, Np.DropMargin) + Np.TrackAllowance);
		if (Oa < Unlimited && Ob < Unlimited && ItG->second.first >= Bound) return false;
		// the profile of this road for this pair, once: the same width, swept-path and refuge rules as the meetings (this test runs for every vehicle near a
		// road end every step; the geometry under it does not change)
		const auto Shape = [](const VehicleEnvelope& E)
		{
			return Fmt("%s %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f", E.Name.c_str(), E.Width, E.MirrorWidth, E.Height, E.MirrorHeight, E.Wheelbase, E.FrontOverhang,
				E.RearOverhang, E.Track, E.MaxSteerDeg);
		};
		// the text key only when these exact shapes were never asked for on this road and direction (the same bits always make the same text)
		PairBits Bits;
		Bits.Road = Road;
		Bits.Dir = Dir;
		const auto PutShape = [&Bits](const VehicleEnvelope& E, int At)
		{
			const double V[9] = { E.Width, E.MirrorWidth, E.Height, E.MirrorHeight, E.Wheelbase, E.FrontOverhang, E.RearOverhang, E.Track, E.MaxSteerDeg };
			std::memcpy(&Bits.Bits[At], V, sizeof(V));
		};
		PutShape(Mine, 0);
		PutShape(Theirs, 9);
		Bits.NameA = Mine.Name;
		Bits.NameB = Theirs.Name;
		const PairProfile* Known = nullptr;
		const auto ItB = PairProfileByBits.find(Bits);
		if (ItB != PairProfileByBits.end()) Known = ItB->second;
		const std::string Key = Known != nullptr ? std::string() : Fmt("%d %d|", Road, Dir) + Shape(Mine) + "|" + Shape(Theirs);
		auto ItP = Known != nullptr ? PairProfiles.end() : PairProfiles.find(Key);
		if (Known == nullptr && ItP == PairProfiles.end())
		{
			Negotiator Geo;
			Geo.Params = Np;
			PairProfile P;
			const int Metres = static_cast<int>(std::floor(C.R->Length()));
			P.Margin.resize(static_cast<size_t>(Metres) + 1);
			for (int I = 0; I <= Metres; ++I) P.Margin[static_cast<size_t>(I)] = Geo.StretchMargin(C, Mine, Theirs, I, I, false);
			const int Spots = static_cast<int>(std::floor(C.R->Length() / 5.0));
			P.NextRefuge.assign(static_cast<size_t>(Spots) + 2, Spots + 1);
			for (int K = Spots; K >= 0; --K)
			{
				const double S = 5.0 * K;
				const bool bSpot = Geo.SpotFits(C, Mine, S, Dir, Theirs) || Geo.SpotFits(C, Theirs, S, -Dir, Mine);
				P.NextRefuge[static_cast<size_t>(K)] = bSpot ? K : P.NextRefuge[static_cast<size_t>(K) + 1];
			}
			ItP = PairProfiles.emplace(Key, std::move(P)).first;
		}
		if (Known == nullptr)
		{
			Known = &ItP->second; // a node of an unordered_map: it stays where it is when the map grows
			PairProfileByBits.emplace(std::move(Bits), Known);
		}
		const PairProfile& P = *Known;
		const double Lo = Clamp(Min(FromS, TheirS), 0.0, C.R->Length()), Hi = Clamp(Max(FromS, TheirS), 0.0, C.R->Length());
		// they fit past each other while moving: every metre between them (rounded outwards) has room for both
		double Worst = Unlimited;
		const int I1 = std::min(static_cast<int>(std::ceil(Hi)), static_cast<int>(P.Margin.size()) - 1);
		for (int I = static_cast<int>(std::floor(Lo)); I <= I1; ++I) Worst = Min(Worst, P.Margin[static_cast<size_t>(I)]);
		if (Worst >= 0.0) return false;
		// or a refuge between them
		const int K0 = static_cast<int>(std::ceil(Lo / 5.0)), K1 = static_cast<int>(std::floor(Hi / 5.0));
		if (K0 <= K1 && K0 < static_cast<int>(P.NextRefuge.size()) && P.NextRefuge[static_cast<size_t>(K0)] <= K1) return false;
		return true;
	}

	bool TrafficWorld::StretchReserved(int Road, int Dir, double FromS, const VehicleEnvelope& Mine, int SkipId) const
	{
		for (const auto& Wp : Vehicles)
		{
			const Driver& O = Wp->Brain;
			if (Wp->bRemove || O.Id == SkipId || O.RoadId != Road || O.Dir != -Dir) continue;
			if ((O.S - FromS) * Dir < -O.HalfLen()) continue; // already behind that point: not coming at it
			if (PairBlocked(Road, Dir, FromS, Mine, O.Envelope, O.S)) return true;
		}
		if (bHasPlayer && Player.Road == Road && Player.Dir == -Dir && (Player.S - FromS) * Dir >= -Player.HalfLen)
			if (PairBlocked(Road, Dir, FromS, Mine, EnvelopeFromSize(2.0 * (Player.ShapeHalfWidth > 0.0 ? Player.ShapeHalfLen : Player.HalfLen), 2.0 * (Player.ShapeHalfWidth > 0.0 ? Player.ShapeHalfWidth : Player.HalfWidth), true, false), Player.S)) return true;
		return false;
	}

	bool TrafficWorld::EntryReserved(size_t I, int NextRoad, int NextDir) const
	{
		const Network& N = *NetPtr;
		if (NextRoad < 0 || NextRoad >= N.RoadCount() || N.IsConnectorRoad(NextRoad)) return false;
		const double Len = N.RoadOf(NextRoad).Length();
		const double EntryS = NextDir > 0 ? 0.0 : Len;
		const Driver& Mine = Vehicles[I]->Brain;
		if (StretchReserved(NextRoad, NextDir, EntryS, Mine.Envelope, Mine.Id))
		{
			// the one reserving it may itself be waiting at its end to come into MY road (two at the two sides of one junction, each on the road the other
			// wants: neither would ever go). Then the one climbing goes first (Reg 21(1): the downhill driver stops and lets the uphill vehicle pass first);
			// on the level the lower id. Anybody else on the road still reserves it.
			const double Climb = N.RoadOf(NextRoad).Grade(EntryS, NextDir); // + = I climb into it
			bool bOtherReserves = bHasPlayer && Player.Road == NextRoad && Player.Dir == -NextDir && (Player.S - EntryS) * NextDir >= -Player.HalfLen &&
				PairBlocked(NextRoad, NextDir, EntryS, Mine.Envelope, EnvelopeFromSize(2.0 * (Player.ShapeHalfWidth > 0.0 ? Player.ShapeHalfLen : Player.HalfLen),
					2.0 * (Player.ShapeHalfWidth > 0.0 ? Player.ShapeHalfWidth : Player.HalfWidth), true, false), Player.S);
			for (const auto& Wp : Vehicles)
			{
				const Driver& O = Wp->Brain;
				if (bOtherReserves) break;
				if (Wp->bRemove || O.Id == Mine.Id || O.RoadId != NextRoad || O.Dir != -NextDir) continue;
				if ((O.S - EntryS) * NextDir < -O.HalfLen()) continue;
				if (!PairBlocked(NextRoad, NextDir, EntryS, Mine.Envelope, O.Envelope, O.S)) continue;
				const NetConnector* Oc = Wp->Connector >= 0 ? &N.Connector(Wp->Connector) : nullptr;
				const bool bWantsMine = Oc != nullptr && Oc->ToRoad == Mine.RoadId && (Oc->ToEnd == 0 ? 1 : -1) == -Mine.Dir;
				const double OToEnd = Max(0.0, (O.Dir > 0 ? RoadLength(O.RoadId) - O.S : O.S) - O.HalfLen());
				const bool bMutual = bWantsMine && Wp->bEntryHeld && OToEnd <= Params.EntryLookahead;
				const bool bIGo = std::fabs(Climb) >= Params.Director.Negotiation.FlatGrade ? Climb > 0.0 : Mine.Id < O.Id;
				if (!(bMutual && bIGo)) bOtherReserves = true;
			}
			if (bOtherReserves) return true;
		}
		// nobody on it yet, but somebody about to enter from the other end: the first to reach its entry goes, a tie (within half a second) to the lower id
		const Snap& Me = Snaps[I];
		const double MyTime = Max(0.0, (Me.Dir > 0 ? RoadLength(Me.Road) - Me.S : Me.S) - Me.HalfLen) / Max(std::fabs(Me.V), 1.0);
		for (size_t J = 0; J < Vehicles.size() && J < Snaps.size(); ++J)
		{
			const WorldVehicle& Wj = *Vehicles[J];
			if (J == I || Wj.bRemove || Wj.Connector < 0 || N.IsConnectorRoad(Snaps[J].Road)) continue;
			const NetConnector& Cj = N.Connector(Wj.Connector);
			if (Cj.ToRoad != NextRoad || (Cj.ToEnd == 0 ? 1 : -1) != -NextDir) continue;
			if (Wj.Brain.Type != nullptr && Wj.Brain.Type->bHeavy && HeavyClosed.count({ NextRoad, -NextDir }) != 0) continue; // held out by the metering: it is not coming
			const Snap& O = Snaps[J];
			const double ToEntry = Max(0.0, (O.Dir > 0 ? RoadLength(O.Road) - O.S : O.S) - O.HalfLen);
			if (ToEntry > Params.EntryLookahead) continue;
			const double TheirTime = ToEntry / Max(std::fabs(O.V), 1.0);
			const bool bTheyFirst = TheirTime < MyTime - 0.5 || (std::fabs(TheirTime - MyTime) <= 0.5 && O.Id < Me.Id);
			if (bTheyFirst && PairBlocked(NextRoad, NextDir, EntryS, Mine.Envelope, Wj.Brain.Envelope, NextDir > 0 ? Len : 0.0)) return true;
		}
		return false;
	}

	// ---- contact ----------------------------------------------------------------------------------------------------------------------

	void TrafficWorld::DetectContacts()
	{
		struct Item
		{
			Vec2 Corners[4];
			Vec2 Centre;
			double Radius = 0.0;
			double Z = 0.0;
			int Id = 0;
			int Vehicle = -1; // index in Vehicles, -1 for an obstacle or the player
		};
		const Network& N = *NetPtr;
		std::vector<Item> Items;
		Items.reserve(Vehicles.size() + Obstacles.size() + 1);
		const auto MakeItem = [&](int RoadId, double S, double D, int Dir, double HalfLen, double HalfWidth, int Id, int Vehicle)
		{
			if (RoadId < 0 || RoadId >= N.RoadCount()) return;
			const Road& R = N.RoadOf(RoadId);
			Item It;
			Vec2 Forward;
			BodyPose(R, S, D, Dir, HalfLen, It.Centre, Forward);
			It.Z = R.Point(S).Z;
			RectCorners(It.Centre, Forward, HalfLen, HalfWidth, It.Corners);
			It.Radius = std::sqrt(HalfLen * HalfLen + HalfWidth * HalfWidth);
			It.Id = Id;
			It.Vehicle = Vehicle;
			Items.push_back(It);
		};
		for (size_t I = 0; I < Vehicles.size(); ++I)
		{
			const WorldVehicle& W = *Vehicles[I];
			if (W.bRemove) continue;
			const Driver& B = W.Brain;
			if (W.bPhantom) continue;
			MakeItem(B.RoadId, B.S, B.D, B.Dir, B.HalfLen(), B.HalfWidth(), B.Id, static_cast<int>(I));
		}
		int ObstacleId = -2;
		for (const Body& O : Obstacles) MakeItem(O.Road, O.S, O.D, O.Dir, O.HalfLen, O.HalfWidth, ObstacleId--, -1);
		if (bHasPlayer) MakeItem(Player.Road, Player.S, Player.D, Player.Dir, Player.HalfLen, Player.HalfWidth, -1, -1);

		const double Cell = Max(Params.ContactCell, 4.0);
		std::unordered_map<int64_t, std::vector<int>> Grid;
		const auto Key = [](int64_t Cx, int64_t Cy) { return Cx * 1000003 + Cy; };
		for (size_t I = 0; I < Items.size(); ++I)
			Grid[Key(static_cast<int64_t>(std::floor(Items[I].Centre.X / Cell)), static_cast<int64_t>(std::floor(Items[I].Centre.Y / Cell)))].push_back(static_cast<int>(I));

		ContactNow.clear();
		bool bAny = false;
		for (size_t I = 0; I < Items.size(); ++I)
		{
			const Item& A = Items[I];
			if (A.Vehicle < 0) continue; // two obstacles never "collide"
			const int64_t Cx = static_cast<int64_t>(std::floor(A.Centre.X / Cell)), Cy = static_cast<int64_t>(std::floor(A.Centre.Y / Cell));
			for (int64_t Dx = -1; Dx <= 1; ++Dx)
				for (int64_t Dy = -1; Dy <= 1; ++Dy)
				{
					const auto It = Grid.find(Key(Cx + Dx, Cy + Dy));
					if (It == Grid.end()) continue;
					for (int J : It->second)
					{
						const Item& B = Items[static_cast<size_t>(J)];
						if (B.Vehicle >= 0 && B.Vehicle <= A.Vehicle) continue; // each vehicle pair once
						if ((A.Centre - B.Centre).Length() > A.Radius + B.Radius) continue;
						if (std::fabs(A.Z - B.Z) > Params.ContactDz) continue; // on roads stacked above each other
						const double Depth = RectOverlapDepth(A.Corners, B.Corners);
						StatsData.DeepestContact = Max(StatsData.DeepestContact, Depth);
						if (Depth <= Params.ContactTolerance) continue;
						bAny = true;
						const uint64_t PairId = PairKey(A.Id, B.Id);
						ContactNow.insert(PairId);
						{
							double& Peak = PairPeak[PairId];
							Peak = Max(Peak, Depth);
						}
						if (ContactBefore.count(PairId) != 0)
						{
							double& Seen = PairDepth[PairId];
							if (Depth > Seen + 0.4 && StatsData.ContactLog.size() < 30)
							{
								const auto Describe2 = [&](const Item& X)
								{
									if (X.Vehicle < 0) return Fmt("obstacle/player %d", X.Id);
									const Driver& D = Vehicles[static_cast<size_t>(X.Vehicle)]->Brain;
									return Fmt("#%d (%s, road %d, s %.1f, v %.1f, %s)", D.Id, D.Type != nullptr ? D.Type->Name.c_str() : "?", D.RoadId, D.S, D.V, ToString(D.State));
								};
								StatsData.ContactLog.push_back(Fmt("t %.1f, DEEPENED to %.2f: ", Time, Depth) + Describe2(A) + " with " + Describe2(B));
						Seen = Depth;
							}
							
						}
						if (ContactBefore.count(PairId) == 0)
						{
							PairDepth[PairId] = Depth;
							++StatsData.Contacts;
							{
								const auto Speed = [&](const Item& X) { return X.Vehicle < 0 ? 0.0 : std::fabs(Vehicles[static_cast<size_t>(X.Vehicle)]->Brain.V); };
								const auto IsLong = [&](const Item& X) { return X.Vehicle >= 0 && Vehicles[static_cast<size_t>(X.Vehicle)]->Brain.HalfLen() >= 3.5; };
								const auto OnPath = [&](const Item& X) { return X.Vehicle >= 0 && N.IsConnectorRoad(Vehicles[static_cast<size_t>(X.Vehicle)]->Brain.RoadId); };
								const double Fast = Max(Speed(A), Speed(B)), Slow = Min(Speed(A), Speed(B));
								++StatsData.ContactClass[Slow < 0.3 && Fast >= 0.3 ? 1 : Fast >= 1.0 ? 0 : 2];
								StatsData.ContactLong += IsLong(A) || IsLong(B) ? 1 : 0;
								StatsData.ContactInJunction += OnPath(A) || OnPath(B) ? 1 : 0;
								++StatsData.ContactPlace[(OnPath(A) ? 1 : 0) + (OnPath(B) ? 1 : 0)];
								// the one on the road at its line: only a vehicle has a line (Vehicle -1 is an obstacle or the player, never an index)
								const Item& RoadSide = OnPath(A) ? B : A;
								if (OnPath(A) != OnPath(B) && RoadSide.Vehicle >= 0)
								{
									const WorldVehicle& OnRoadV = *Vehicles[static_cast<size_t>(RoadSide.Vehicle)];
									const double Len = N.RoadOf(OnRoadV.Brain.RoadId).Length();
									const double ToEnd = OnRoadV.Brain.Dir > 0 ? Len - OnRoadV.Brain.S : OnRoadV.Brain.S;
									if (ToEnd < 12.0 || ToEnd > Len - 12.0) ++StatsData.ContactAtLine;
								}
							}
							{
								const auto Describe = [&](const Item& X)
								{
									if (X.Vehicle < 0) return Fmt("obstacle/player %d", X.Id);
									const Driver& D = Vehicles[static_cast<size_t>(X.Vehicle)]->Brain;
									const JunctionVerdict& Vd = Control.VerdictFor(D.Id);
									return Fmt("#%d (%s, road %d%s, s %.1f, d %.2f, dir %d, v %.1f, %s, junction %s%s, at %.1f/%.1f facing %.0f deg)", D.Id, D.Type != nullptr ? D.Type->Name.c_str() : "?", D.RoadId,
										N.IsConnectorRoad(D.RoadId) ? " (in a junction)" : "", D.S, D.D, D.Dir, D.V, ToString(D.State), Vd.bStop ? "STOP " : "go ", Vd.bStop || Vd.Why != JunctionVerdict::Reason::None ? ToString(Vd.Why) : "-",
										X.Centre.X, X.Centre.Y, RadToDeg(HeadingOf(X.Corners[1] - X.Corners[0] + X.Corners[2] - X.Corners[3])));
								};
								const std::string Line = Fmt("t %.1f, depth %.2f: ", Time, Depth) + Describe(A) + " with " + Describe(B);
								if (StatsData.FirstContact.empty()) StatsData.FirstContact = Line;
								if (StatsData.ContactLog.size() < 30) StatsData.ContactLog.push_back(Line);
							}
							if (Params.bWreckOnContact)
							{
								Vehicles[static_cast<size_t>(A.Vehicle)]->Brain.Crash();
								if (B.Vehicle >= 0) Vehicles[static_cast<size_t>(B.Vehicle)]->Brain.Crash();
							}
						}
					}
				}
		}
		if (bAny) ++StatsData.ContactSteps;
		std::swap(ContactNow, ContactBefore);
		for (auto It = PairPeak.begin(); It != PairPeak.end();)
		{
			if (ContactBefore.count(It->first) != 0)
			{
				++It;
				continue;
			}
			++StatsData.ContactPeakBins[It->second < 0.5 ? 0 : It->second < 1.0 ? 1 : It->second < 1.5 ? 2 : 3];
			It = PairPeak.erase(It);
		}
	}

	void TrafficWorld::FlushContactStats()
	{
		for (const auto& KV : PairPeak) ++StatsData.ContactPeakBins[KV.second < 0.5 ? 0 : KV.second < 1.0 ? 1 : KV.second < 1.5 ? 2 : 3];
		PairPeak.clear();
	}

	void TrafficWorld::RemoveMarked()
	{
		size_t Out = 0;
		for (size_t I = 0; I < Vehicles.size(); ++I)
			if (!Vehicles[I]->bRemove)
			{
				if (Out != I) Vehicles[Out] = std::move(Vehicles[I]);
				++Out;
			}
		if (Out == Vehicles.size()) return;
		Vehicles.resize(Out);
		IndexOfId.clear();
		for (size_t I = 0; I < Vehicles.size(); ++I) IndexOfId[Vehicles[I]->Brain.Id] = I;
	}
}
