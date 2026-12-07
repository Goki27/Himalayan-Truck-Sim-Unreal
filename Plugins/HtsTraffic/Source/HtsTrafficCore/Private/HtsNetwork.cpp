#include "HtsNetwork.h"

namespace Hts
{
	namespace
	{
		/** A connector's centre line as samples at uniform spacing; returns its length. */
		double SampleConnector(const GraphConnector& C, const NetworkOptions& Options, RoadSamples& Out)
		{
			constexpr int Dense = 96;
			std::vector<Vec3> P(Dense + 1);
			std::vector<double> Cum(Dense + 1, 0.0);
			for (int I = 0; I <= Dense; ++I)
			{
				P[static_cast<size_t>(I)] = C.BezierPoint(static_cast<double>(I) / Dense);
				if (I > 0) Cum[static_cast<size_t>(I)] = Cum[static_cast<size_t>(I - 1)] + (P[static_cast<size_t>(I)] - P[static_cast<size_t>(I - 1)]).Length();
			}
			const double Len = Cum.back();
			const double Spacing = Options.ConnectorSpacing > 0.05 ? Options.ConnectorSpacing : 1.0;
			int Count = static_cast<int>(std::ceil(Len / Spacing - 1e-9)) + 1;
			if (Count < 2) Count = 2;
			const double Step = Len / static_cast<double>(Count - 1);
			Out.Spacing = Step > 1e-6 ? Step : Spacing;
			size_t Seg = 0;
			for (int K = 0; K < Count; ++K)
			{
				const double Target = K == Count - 1 ? Len : Step * static_cast<double>(K);
				while (Seg + 1 < Cum.size() - 1 && Cum[Seg + 1] < Target) ++Seg;
				const double A = Cum[Seg], B = Cum[Seg + 1];
				const double T = B > A ? Clamp01((Target - A) / (B - A)) : 0.0;
				const Vec3 Q = P[Seg] + (P[Seg + 1] - P[Seg]) * T;
				Out.Points.push_back(Q);
				Out.LaneHalfWidth.push_back(Options.ConnectorHalfWidth);
				Out.Flags.push_back(RoadFlag::Junction);
				Out.SightFwd.push_back(150.0);
				Out.SightBack.push_back(150.0);
			}
			return Len;
		}
	}

	namespace
	{
		/** A piece of a merged road: a graph road and whether it runs the way the merged road does. */
		struct Piece
		{
			int Road = -1;
			bool bForward = true;
		};

		Vec2 EndPoint2(const GraphRoad& R, int End)
		{
			const int I = End == 0 ? 0 : R.N() - 1;
			return Vec2(R.X[static_cast<size_t>(I)], R.Y[static_cast<size_t>(I)]);
		}

		/** The direction leaving the road at an end, as a heading. */
		double OutwardHeading(const GraphRoad& R, int End)
		{
			const int I = End == 0 ? 0 : R.N() - 1;
			const double H = R.Hdg[static_cast<size_t>(I)];
			return End == 1 ? H : H + Pi;
		}

		/** What a vehicle going along the road at that end (leaving it, or entering it) finds: lanes with it, lanes against it, one-way. */
		struct Lanes
		{
			int With = 0, Against = 0, OneWay = 0;
			bool operator==(const Lanes& O) const { return With == O.With && Against == O.Against && OneWay == O.OneWay; }
		};
		Lanes LanesLeaving(const GraphRoad& R, int End) { return End == 1 ? Lanes{ R.LanesFwd, R.LanesBwd, R.OneWay } : Lanes{ R.LanesBwd, R.LanesFwd, -R.OneWay }; }
		Lanes LanesEntering(const GraphRoad& R, int End) { return End == 0 ? Lanes{ R.LanesFwd, R.LanesBwd, R.OneWay } : Lanes{ R.LanesBwd, R.LanesFwd, -R.OneWay }; }

		/** One road from several, laid end to end in the order and directions given: the station arrays joined, left and right swapped on a piece that is turned round. */
		GraphRoad MergePieces(const RoadGraph& G, const std::vector<Piece>& Pieces, std::vector<double>& OutOffsets, std::vector<std::pair<double, double>>& OutSpeeds)
		{
			GraphRoad M;
			const GraphRoad& First = G.Roads[static_cast<size_t>(Pieces[0].Road)];
			M = First;
			M.S.clear(); M.X.clear(); M.Y.clear(); M.Z.clear(); M.Hdg.clear(); M.Curv.clear(); M.Grade.clear(); M.Hw.clear(); M.El.clear(); M.Er.clear();
			M.Vl.clear(); M.Vr.clear(); M.Dl.clear(); M.Dr.clear(); M.Sf.clear(); M.Sb.clear(); M.Bl.clear(); M.Br.clear();
			if (!Pieces[0].bForward)
			{
				std::swap(M.LanesFwd, M.LanesBwd);
				M.OneWay = -M.OneWay;
			}
			OutOffsets.clear();
			OutSpeeds.clear();
			std::vector<size_t> FirstStation, LastStation; // indices in the merged arrays
			double Offset = 0.0;
			for (size_t P = 0; P < Pieces.size(); ++P)
			{
				const GraphRoad& R = G.Roads[static_cast<size_t>(Pieces[P].Road)];
				const int N = R.N();
				const double Len = R.Length();
				if (P > 0)
				{
					const Vec2 Prev(M.X.back(), M.Y.back());
					const Vec2 Next = EndPoint2(R, Pieces[P].bForward ? 0 : 1);
					Offset = M.S.back() + (Next - Prev).Length();
				}
				OutOffsets.push_back(Offset);
				OutSpeeds.push_back(std::make_pair(Offset, R.SpeedKmh));
				FirstStation.push_back(M.S.size());
				for (int K = 0; K < N; ++K)
				{
					const int I = Pieces[P].bForward ? K : N - 1 - K;
					const size_t Iu = static_cast<size_t>(I);
					if (P > 0 && K == 0 && std::fabs(Offset - (M.S.back())) < 0.05) continue; // the same point as the end of the piece before
					const double S = Offset + (Pieces[P].bForward ? R.S[Iu] - R.S[0] : Len - R.S[Iu] + R.S[0]);
					M.S.push_back(S);
					M.X.push_back(R.X[Iu]);
					M.Y.push_back(R.Y[Iu]);
					M.Z.push_back(R.Z[Iu]);
					if (Pieces[P].bForward)
					{
						M.Hdg.push_back(R.Hdg[Iu]);
						M.Curv.push_back(R.Curv[Iu]);
						M.Grade.push_back(R.Grade[Iu]);
						M.Hw.push_back(R.Hw[Iu]);
						M.El.push_back(R.El[Iu]);
						M.Er.push_back(R.Er[Iu]);
						M.Vl.push_back(R.Vl[Iu]);
						M.Vr.push_back(R.Vr[Iu]);
						M.Dl.push_back(R.Dl[Iu]);
						M.Dr.push_back(R.Dr[Iu]);
						M.Sf.push_back(R.Sf[Iu]);
						M.Sb.push_back(R.Sb[Iu]);
						M.Bl.push_back(R.Bl[Iu]);
						M.Br.push_back(R.Br[Iu]);
					}
					else
					{
						M.Hdg.push_back(R.Hdg[Iu] + Pi);
						M.Curv.push_back(-R.Curv[Iu]);
						M.Grade.push_back(-R.Grade[Iu]);
						M.Hw.push_back(R.Hw[Iu]);
						M.El.push_back(R.Er[Iu]);
						M.Er.push_back(R.El[Iu]);
						M.Vl.push_back(R.Vr[Iu]);
						M.Vr.push_back(R.Vl[Iu]);
						M.Dl.push_back(R.Dr[Iu]);
						M.Dr.push_back(R.Dl[Iu]);
						M.Sf.push_back(R.Sb[Iu]);
						M.Sb.push_back(R.Sf[Iu]);
						M.Bl.push_back(R.Br[Iu]);
						M.Br.push_back(R.Bl[Iu]);
					}
				}
				LastStation.push_back(M.S.size() - 1);
			}
			// A driver sees on across a joint: the sight of the stations near the end of a piece was cut at the end of that piece (it falls to zero there);
			// where it was, it goes on into the next piece (and, looking the other way, into the one before).
			for (size_t P = Pieces.size() - 1; P-- > 0;)
			{
				const size_t Next = FirstStation[P + 1];
				for (size_t I = FirstStation[P]; I <= LastStation[P]; ++I)
				{
					const double ToEnd = M.S[LastStation[P]] - M.S[I];
					if (M.Sf[I] >= ToEnd - 0.75) M.Sf[I] = Min(Road::MaxSight, ToEnd + (M.S[Next] - M.S[LastStation[P]]) + M.Sf[Next]);
				}
			}
			for (size_t P = 1; P < Pieces.size(); ++P)
			{
				const size_t Prev = LastStation[P - 1];
				for (size_t I = LastStation[P] + 1; I-- > FirstStation[P];)
				{
					const double FromStart = M.S[I] - M.S[FirstStation[P]];
					if (M.Sb[I] >= FromStart - 0.75) M.Sb[I] = Min(Road::MaxSight, FromStart + (M.S[FirstStation[P]] - M.S[Prev]) + M.Sb[Prev]);
				}
			}
			M.FromJ = -1;
			M.ToJ = -1;
			return M;
		}
	}

	double Network::SpeedLimitMs(int RoadId, double S) const
	{
		if (RoadId < 0 || RoadId >= NumRoads) return 0.0;
		const std::vector<std::pair<double, double>>& Br = SpeedBreaks[static_cast<size_t>(RoadId)];
		double Kmh = RoadInfo[static_cast<size_t>(RoadId)]->SpeedKmh;
		for (const auto& B : Br)
			if (S >= B.first) Kmh = B.second;
		return Kmh > 0.0 ? Kmh / 3.6 : 0.0;
	}

	int Network::AddLaneZone(Vec2 At, LaneZone Zone)
	{
		int Best = -1;
		double BestD = 6.0 * 6.0, BestS = 0.0;
		for (int R = 0; R < NumRoads; ++R)
		{
			const Road& Rd = *Roads[static_cast<size_t>(R)];
			for (int I = 0; I < Rd.Count(); ++I)
			{
				const Vec3& P = Rd.PointAtIndex(I);
				const double D = (P.X - At.X) * (P.X - At.X) + (P.Y - At.Y) * (P.Y - At.Y);
				if (D < BestD) { BestD = D; Best = R; BestS = Rd.Spacing() * I; }      // a NaN point or At never passes
			}
		}
		if (Best < 0) return -1;
		Zone.S = BestS;
		Roads[static_cast<size_t>(Best)]->Zones.push_back(Zone);
		return Best;
	}

	bool Network::Build(const RoadGraph& InGraph, const NetworkOptions& Options, FaultList& Faults)
	{
		GraphPtr = &InGraph;
		PlacesConfig = Options.Places;
		const int GraphRoads = static_cast<int>(InGraph.Roads.size());
		Roads.clear();
		Places.clear();
		Connectors.clear();
		MergedRoads.clear();
		RoadInfo.clear();
		SpeedBreaks.clear();

		// ---- roads that meet at a joint become one road
		std::vector<int> LinkTo(static_cast<size_t>(GraphRoads) * 2u, -1); // graph road end -> the end of another road it is joined to (road * 2 + end)
		std::vector<char> MergedJunction(InGraph.Junctions.size(), 0);
		if (Options.bMergeJoints)
		{
			for (size_t J = 0; J < InGraph.Junctions.size(); ++J)
			{
				const GraphJunction& Jn = InGraph.Junctions[J];
				if (Jn.Arms.size() != 2) continue;
				const GraphArm& A = Jn.Arms[0];
				const GraphArm& B = Jn.Arms[1];
				if (A.Road == B.Road || A.Road < 0 || B.Road < 0 || A.Road >= GraphRoads || B.Road >= GraphRoads) continue;
				const GraphRoad& RA = InGraph.Roads[static_cast<size_t>(A.Road)];
				const GraphRoad& RB = InGraph.Roads[static_cast<size_t>(B.Road)];
				if (RA.N() < 2 || RB.N() < 2) continue;
				if (LinkTo[static_cast<size_t>(A.Road) * 2u + static_cast<size_t>(A.End)] >= 0 || LinkTo[static_cast<size_t>(B.Road) * 2u + static_cast<size_t>(B.End)] >= 0) continue;
				if ((EndPoint2(RA, A.End) - EndPoint2(RB, B.End)).Length() > Options.JointMaxGap) continue;
				if (std::fabs(AngleDelta(OutwardHeading(RA, A.End), OutwardHeading(RB, B.End) + Pi)) > Options.JointMaxTurn) continue;
				if (!(LanesLeaving(RA, A.End) == LanesEntering(RB, B.End))) continue;
				if (RA.bRoundabout != RB.bRoundabout) continue;
				LinkTo[static_cast<size_t>(A.Road) * 2u + static_cast<size_t>(A.End)] = B.Road * 2 + B.End;
				LinkTo[static_cast<size_t>(B.Road) * 2u + static_cast<size_t>(B.End)] = A.Road * 2 + A.End;
				MergedJunction[J] = 1;
			}
		}
		ChainIndex.assign(static_cast<size_t>(GraphRoads), -1);
		ChainOffset.assign(static_cast<size_t>(GraphRoads), 0.0);
		ChainFwd.assign(static_cast<size_t>(GraphRoads), 1);
		std::vector<std::vector<Piece>> Chains;
		const auto Walk = [&](int StartRoad, bool bStartForward)
		{
			std::vector<Piece> Chain;
			int Road = StartRoad;
			bool bFwd = bStartForward;
			while (Road >= 0 && ChainIndex[static_cast<size_t>(Road)] < 0)
			{
				ChainIndex[static_cast<size_t>(Road)] = static_cast<int>(Chains.size());
				Chain.push_back({ Road, bFwd });
				const int LeaveEnd = bFwd ? 1 : 0; // the end the chain leaves this piece by
				const int Link = LinkTo[static_cast<size_t>(Road) * 2u + static_cast<size_t>(LeaveEnd)];
				if (Link < 0) break;
				Road = Link / 2;
				bFwd = Link % 2 == 0; // entered by its start: it runs the way the chain does
			}
			Chains.push_back(std::move(Chain));
		};
		for (int R = 0; R < GraphRoads; ++R)
		{
			if (ChainIndex[static_cast<size_t>(R)] >= 0) continue;
			const bool bStartFree = LinkTo[static_cast<size_t>(R) * 2u] < 0, bEndFree = LinkTo[static_cast<size_t>(R) * 2u + 1u] < 0;
			if (bStartFree) Walk(R, true);
			else if (bEndFree) Walk(R, false);
		}
		for (int R = 0; R < GraphRoads; ++R) // rings of joints: cut anywhere
			if (ChainIndex[static_cast<size_t>(R)] < 0) Walk(R, true);
		NumRoads = static_cast<int>(Chains.size());
		FromTable.assign(static_cast<size_t>(NumRoads) * 2u, std::vector<int>());
		Roads.reserve(static_cast<size_t>(NumRoads) + InGraph.Connectors.size());
		MergedRoads.reserve(Chains.size());
		RoadInfo.assign(static_cast<size_t>(NumRoads), nullptr);
		SpeedBreaks.assign(static_cast<size_t>(NumRoads), std::vector<std::pair<double, double>>());

		RoadFromGraphOptions RO;
		RO.Spacing = Options.RoadSpacing;
		for (size_t C = 0; C < Chains.size(); ++C)
		{
			const std::vector<Piece>& Chain = Chains[C];
			if (Chain.size() == 1 && Chain[0].bForward)
			{
				const size_t I = static_cast<size_t>(Chain[0].Road);
				RoadInfo[C] = &InGraph.Roads[I];
				ChainOffset[I] = 0.0;
				ChainFwd[I] = 1;
			}
			else
			{
				std::vector<double> Offsets;
				std::vector<std::pair<double, double>> Speeds;
				MergedRoads.push_back(MergePieces(InGraph, Chain, Offsets, Speeds));
				RoadInfo[C] = &MergedRoads.back();
				SpeedBreaks[C] = Speeds;
				for (size_t P = 0; P < Chain.size(); ++P)
				{
					ChainOffset[static_cast<size_t>(Chain[P].Road)] = Offsets[P];
					ChainFwd[static_cast<size_t>(Chain[P].Road)] = Chain[P].bForward ? 1 : 0;
				}
			}
			RO.LateralOffset = Options.ClassLateralOffset[ClampInt(RoadInfo[C]->Cls, 0, 5)];
			Road R(MakeRoadSamples(*RoadInfo[C], RO));
			if (R.bRepaired()) Faults.Warning("road_repaired", "roads[" + std::to_string(Chain[0].Road) + "]", "the road model had to repair its samples");
			R.LanesFwd = RoadInfo[C]->LanesFwd > 1 ? RoadInfo[C]->LanesFwd : 1;
			R.LanesBwd = RoadInfo[C]->LanesBwd > 1 ? RoadInfo[C]->LanesBwd : 1;
			Roads.push_back(std::make_unique<Road>(std::move(R)));
		}

		NetOfGraphConnector.assign(InGraph.Connectors.size(), -1);
		Connectors.reserve(InGraph.Connectors.size());
		for (size_t K = 0; K < InGraph.Connectors.size(); ++K)
		{
			const GraphConnector& C = InGraph.Connectors[K];
			if (C.J >= 0 && C.J < static_cast<int>(MergedJunction.size()) && MergedJunction[static_cast<size_t>(C.J)] != 0) continue; // inside a merged road
			if (C.FromRoad < 0 || C.FromRoad >= GraphRoads || C.ToRoad < 0 || C.ToRoad >= GraphRoads) continue;
			const int NetIndex = static_cast<int>(Connectors.size());
			NetOfGraphConnector[K] = NetIndex;
			NetConnector N;
			N.Graph = static_cast<int>(K);
			N.Junction = C.J;
			N.GraphFromRoad = C.FromRoad;
			N.GraphFromEnd = C.FromEnd;
			// ends of the merged road: an end of a piece that is not turned round is the same end of the road, one that is turned round is the other
			N.FromRoad = ChainIndex[static_cast<size_t>(C.FromRoad)];
			N.FromEnd = ChainFwd[static_cast<size_t>(C.FromRoad)] != 0 ? C.FromEnd : 1 - C.FromEnd;
			N.FromLane = C.FromLane;
			N.ToRoad = ChainIndex[static_cast<size_t>(C.ToRoad)];
			N.ToEnd = ChainFwd[static_cast<size_t>(C.ToRoad)] != 0 ? C.ToEnd : 1 - C.ToEnd;
			N.ToLane = C.ToLane;
			N.Kind = C.Kind;
			N.Rank = C.Rank;
			N.VmaxMs = Max(1.0, C.VmaxKmh / 3.6);
			RoadSamples S;
			N.Length = SampleConnector(C, Options, S);
			if (N.Length < 0.5) Faults.Warning("connector_short", "connectors[" + std::to_string(K) + "]", "the connector is shorter than half a metre");
			const double Declared = C.Len;
			if (Declared > 0.0 && std::fabs(N.Length - Declared) > 0.15 * Declared + 0.5)
				Faults.Warning("connector_length", "connectors[" + std::to_string(K) + "]", "the Bezier is " + std::to_string(N.Length) + " m long, the file says " + std::to_string(Declared));
			Vec2 D0(C.Bez[3] - C.Bez[0], C.Bez[4] - C.Bez[1]);
			if (D0.LengthSq() < 1e-8) D0 = Vec2(C.Bez[9] - C.Bez[0], C.Bez[10] - C.Bez[1]);
			N.ArrivalDir = D0.Normalized();
			Vec2 D1(C.Bez[9] - C.Bez[6], C.Bez[10] - C.Bez[7]);
			if (D1.LengthSq() < 1e-8) D1 = Vec2(C.Bez[9] - C.Bez[0], C.Bez[10] - C.Bez[1]);
			N.ExitDir = D1.Normalized();
			N.StartPoint = Vec2(C.Bez[0], C.Bez[1]);
			N.EndPoint = Vec2(C.Bez[9], C.Bez[10]);
			for (const GraphConflict& X : C.Conflicts)
			{
				NetFoe F;
				F.Other = X.Other; // graph numbering until every connector has its network number (below)
				F.MyS = X.S;
				F.OtherS = X.So;
				F.Kind = X.Kind;
				N.Foes.push_back(F);
			}
			N.PathRoadId = NumRoads + NetIndex;
			Roads.push_back(std::make_unique<Road>(std::move(S)));
			FromTable[static_cast<size_t>(N.FromRoad) * 2u + static_cast<size_t>(N.FromEnd)].push_back(NetIndex);
			Connectors.push_back(std::move(N));
		}
		for (NetConnector& N : Connectors)
		{
			std::vector<NetFoe> Kept;
			for (NetFoe& F : N.Foes)
			{
				const int Mapped = F.Other >= 0 && F.Other < static_cast<int>(NetOfGraphConnector.size()) ? NetOfGraphConnector[static_cast<size_t>(F.Other)] : -1;
				if (Mapped < 0) continue;
				F.Other = Mapped;
				Kept.push_back(F);
			}
			N.Foes = std::move(Kept);
		}
		Places.resize(Roads.size());
		ZoneCache.clear();
		Extension = Options.Extension;

		// the tightest bend of every connector, and which connectors of a junction pass near each other
		for (NetConnector& N : Connectors)
		{
			const Road& P = *Roads[static_cast<size_t>(N.PathRoadId)];
			for (int I = 0; I < P.Count(); ++I) N.MaxCurvature = Max(N.MaxCurvature, P.AbsCurvature(static_cast<double>(I) * P.Spacing()));
			// the turn between its two roads over its length, driven as the bend of that radius (D82): the graph holds hundreds of joint paths under a metre that it
			// calls straight between roads meeting at 30-117 degrees, with the roads' own speed as their limit; a bus pivoted 117 degrees in 0.3 s at 41 km/h
			const Road& From = *Roads[static_cast<size_t>(N.FromRoad)];
			const Road& To = *Roads[static_cast<size_t>(N.ToRoad)];
			const Vec2 Hin = From.Tangent(N.FromEnd == 0 ? 0.0 : From.Length()) * (N.FromEnd == 0 ? -1.0 : 1.0);
			const Vec2 Hout = To.Tangent(N.ToEnd == 0 ? 0.0 : To.Length()) * (N.ToEnd == 0 ? 1.0 : -1.0);
			const double Turn = std::acos(Clamp(Hin.Dot(Hout), -1.0, 1.0));
			const double Carried = N.MaxCurvature * N.Length; // the most bend the path's own shape can hold: a real turning path keeps the graph's limit
			if (Turn > 0.1 && Carried < 0.5 * Turn)
			{
				const double Radius = Max(2.0, Max(N.Length, 0.5) / Turn);
				N.VmaxMs = Max(1.0, Min(N.VmaxMs, std::sqrt(2.2 * Radius))); // 2.2 m/s2 sideways, the brain's own comfortable cornering
			}
		}
		std::unordered_map<int, std::vector<int>> ByJunction;
		for (size_t K = 0; K < Connectors.size(); ++K) ByJunction[Connectors[K].Junction].push_back(static_cast<int>(K));
		const double Near2 = Options.NearDistance * Options.NearDistance;
		for (const auto& KV : ByJunction)
		{
			const std::vector<int>& List = KV.second;
			for (size_t A = 0; A < List.size(); ++A)
				for (size_t B = A + 1; B < List.size(); ++B)
				{
					NetConnector& CA = Connectors[static_cast<size_t>(List[A])];
					NetConnector& CB = Connectors[static_cast<size_t>(List[B])];
					if (CA.FromRoad == CB.FromRoad && CA.FromEnd == CB.FromEnd) continue; // the same arm: followers and diverging movements
					const Road& RA = *Roads[static_cast<size_t>(CA.PathRoadId)];
					const Road& RB = *Roads[static_cast<size_t>(CB.PathRoadId)];
					bool bNear = false;
					for (int I = 0; I < RA.Count() && !bNear; ++I)
					{
						const Vec2 Pa = RA.PointAtIndex(I).XY();
						for (int J = 0; J < RB.Count(); ++J)
							if ((Pa - RB.PointAtIndex(J).XY()).LengthSq() < Near2)
							{
								bNear = true;
								break;
							}
					}
					if (!bNear) continue;
					CA.Near.push_back(List[B]);
					CB.Near.push_back(List[A]);
				}
		}
		// which signal phase each connector belongs to (signal * 256 + phase, -1 = none), for the stop marks at signals
		std::vector<int> PhaseKey(Connectors.size(), -1);
		for (size_t S = 0; S < InGraph.Signals.size(); ++S)
			for (size_t P = 0; P < InGraph.Signals[S].Phases.size(); ++P)
				for (int GraphK : InGraph.Signals[S].Phases[P].Connectors)
				{
					const int K = GraphK >= 0 && GraphK < static_cast<int>(NetOfGraphConnector.size()) ? NetOfGraphConnector[static_cast<size_t>(GraphK)] : -1;
					if (K >= 0) PhaseKey[static_cast<size_t>(K)] = static_cast<int>(S) * 256 + static_cast<int>(P);
				}
		// how far back a vehicle that waits must stand: out of the swing of the (design) vehicles of every movement that comes near it. Phase 3 (30 Oct 2026):
		// not only those with the priority -- a long vehicle turning out of a side road with a lower rank sweeps over a vehicle standing at a mark set for the
		// priority movements only, and the junction admits it while that vehicle stands queued (the many-spurs soak: buses touching at junction mouths)
		for (size_t K = 0; K < Connectors.size(); ++K)
		{
			double Back = 0.0;
			for (int F : Connectors[K].Near)
			{
			// the vehicles that have the better right: those of a higher rank and, at a signal, those of the other phases (they drive through while this one stands at the red)
				// (the same signal phase drives together and never sweeps over its own waiting line)
				if (PhaseKey[static_cast<size_t>(K)] >= 0 && PhaseKey[static_cast<size_t>(K)] == PhaseKey[static_cast<size_t>(F)]) continue;
				// (on a roundabout a vehicle enters the ring along a tangent and the ring is not swept the way a crossing is: the long vehicle is not allowed for there, a queue held back
				// from the entry by it locks the ring up)
				const bool bRing = Connectors[K].Junction >= 0 && Connectors[K].Junction < static_cast<int>(InGraph.Junctions.size()) && InGraph.Junctions[static_cast<size_t>(Connectors[K].Junction)].Kind == JunctionKind::Roundabout;
				const NetZone Z = ZoneBetween(static_cast<int>(K), F, 2.0 * Options.DesignHalfWidth + Options.PassMargin, Options.DesignHalfLen, bRing ? Options.DesignHalfLen : Options.SwingHalfLen, Options.MaxSwing);
				if (Z.bAny && Z.AEnter < 0.0) Back = Max(Back, -Z.AEnter);
			}
			Connectors[K].Setback = Min(Back, Options.MaxSetback);
		}
		return true;
	}

	namespace
	{
		/** A connector's path prolonged straight before its start and beyond its end, along the directions the roads have there: the points, and the arc length of each. */
		void ExtendedPath(const Road& R, const Vec2& T0, const Vec2& T1, double Extension, std::vector<Vec2>& Pts, std::vector<double>& Arc)
		{
			Pts.clear();
			Arc.clear();
			const double Step = R.Spacing();
			const int Pad = std::max(1, static_cast<int>(std::ceil(Extension / Step)));
			const Vec2 P0 = R.PointAtIndex(0).XY(), P1 = R.PointAtIndex(R.Count() - 1).XY();
			for (int I = Pad; I >= 1; --I)
			{
				Pts.push_back(P0 - T0 * (static_cast<double>(I) * Step));
				Arc.push_back(-static_cast<double>(I) * Step);
			}
			for (int I = 0; I < R.Count(); ++I)
			{
				Pts.push_back(R.PointAtIndex(I).XY());
				Arc.push_back(static_cast<double>(I) * Step);
			}
			for (int I = 1; I <= Pad; ++I)
			{
				Pts.push_back(P1 + T1 * (static_cast<double>(I) * Step));
				Arc.push_back(R.Length() + static_cast<double>(I) * Step);
			}
		}

		/** How far the ends of a vehicle of the given half length stand out of the path at each point: half its length squared times the tightest bend within its length. */
		void SwingAlong(const Road& R, const std::vector<double>& Arc, double HalfLen, double MaxSwing, std::vector<double>& Out)
		{
			Out.assign(Arc.size(), 0.0);
			const double Step = R.Spacing();
			for (size_t I = 0; I < Arc.size(); ++I)
			{
				if (Arc[I] + HalfLen < 0.0 || Arc[I] - HalfLen > R.Length()) continue;
				const int Lo = ClampInt(static_cast<int>(std::ceil((Arc[I] - HalfLen) / Step)), 0, R.Count() - 1);
				const int Hi = ClampInt(static_cast<int>(std::floor((Arc[I] + HalfLen) / Step)), 0, R.Count() - 1);
				double K = 0.0;
				for (int J = Lo; J <= Hi; ++J) K = Max(K, R.AbsCurvature(static_cast<double>(J) * Step));
				Out[I] = Min(MaxSwing, 0.5 * HalfLen * HalfLen * K);
			}
		}
	}

	NetZone Network::ZoneBetween(int A, int B, double NeedBase, double HalfLenA, double HalfLenB, double MaxSwing) const
	{
		NetZone Z;
		const int N = ConnectorCount();
		if (A < 0 || B < 0 || A >= N || B >= N || !(NeedBase > 0.0) || !IsFinite(NeedBase) || !IsFinite(HalfLenA) || !IsFinite(HalfLenB)) return Z;
		const bool bCache = A < (1 << 21) && B < (1 << 21);
		uint64_t Key = 0;
		if (bCache)
		{
			const uint64_t NeedQ = static_cast<uint64_t>(ClampInt(RoundToInt(NeedBase * 20.0), 1, 1023));
			const uint64_t La = static_cast<uint64_t>(ClampInt(RoundToInt(HalfLenA * 6.0), 0, 63)), Lb = static_cast<uint64_t>(ClampInt(RoundToInt(HalfLenB * 6.0), 0, 63));
			Key = (static_cast<uint64_t>(A) << 43) | (static_cast<uint64_t>(B) << 22) | (NeedQ << 12) | (La << 6) | Lb;
			const auto It = ZoneCache.find(Key);
			if (It != ZoneCache.end()) return It->second;
		}
		const Road& RA = *Roads[static_cast<size_t>(Connectors[static_cast<size_t>(A)].PathRoadId)];
		const Road& RB = *Roads[static_cast<size_t>(Connectors[static_cast<size_t>(B)].PathRoadId)];
		std::vector<Vec2> Pa, Pb;
		std::vector<double> Aa, Ab, Sa, Sb;
		ExtendedPath(RA, Connectors[static_cast<size_t>(A)].ArrivalDir, Connectors[static_cast<size_t>(A)].ExitDir, Extension, Pa, Aa);
		ExtendedPath(RB, Connectors[static_cast<size_t>(B)].ArrivalDir, Connectors[static_cast<size_t>(B)].ExitDir, Extension, Pb, Ab);
		SwingAlong(RA, Aa, HalfLenA, MaxSwing, Sa);
		SwingAlong(RB, Ab, HalfLenB, MaxSwing, Sb);
		int AMin = static_cast<int>(Pa.size()), AMax = -1, BMin = static_cast<int>(Pb.size()), BMax = -1;
		for (size_t I = 0; I < Pa.size(); ++I)
			for (size_t J = 0; J < Pb.size(); ++J)
			{
				const double Need = NeedBase + Sa[I] + Sb[J];
				if ((Pa[I] - Pb[J]).LengthSq() < Need * Need)
				{
					AMin = std::min(AMin, static_cast<int>(I));
					AMax = std::max(AMax, static_cast<int>(I));
					BMin = std::min(BMin, static_cast<int>(J));
					BMax = std::max(BMax, static_cast<int>(J));
				}
			}
		if (AMax >= 0)
		{
			Z.bAny = true;
			// the stretch is known to the nearest sample: widen it by half a step each way
			Z.AEnter = Aa[static_cast<size_t>(AMin)] - 0.5 * RA.Spacing();
			Z.AExit = Aa[static_cast<size_t>(AMax)] + 0.5 * RA.Spacing();
			Z.BEnter = Ab[static_cast<size_t>(BMin)] - 0.5 * RB.Spacing();
			Z.BExit = Ab[static_cast<size_t>(BMax)] + 0.5 * RB.Spacing();
			// two movements that end in the same lane merge into one file: beyond the end of the connectors it is following, not a conflict
			const NetConnector& CA = Connectors[static_cast<size_t>(A)];
			const NetConnector& CB = Connectors[static_cast<size_t>(B)];
			if (CA.ToRoad == CB.ToRoad && CA.ToEnd == CB.ToEnd && CA.ToLane == CB.ToLane)
			{
				Z.AExit = Min(Z.AExit, RA.Length());
				Z.BExit = Min(Z.BExit, RB.Length());
			}
		}
		if (bCache)
		{
			if (ZoneCache.size() > 200000) ZoneCache.clear();
			ZoneCache[Key] = Z;
		}
		return Z;
	}

	const PassingPlaces* Network::PlacesOf(int RoadId) const
	{
		if (RoadId < 0 || RoadId >= NumRoads) return nullptr;
		std::unique_ptr<PassingPlaces>& P = Places[static_cast<size_t>(RoadId)];
		if (!P) P = std::make_unique<PassingPlaces>(*Roads[static_cast<size_t>(RoadId)], PlacesConfig);
		return P.get();
	}

	const std::vector<int>& Network::ConnectorsFrom(int RoadId, int End) const
	{
		if (RoadId < 0 || RoadId >= NumRoads || (End != 0 && End != 1)) return NoConnectors;
		return FromTable[static_cast<size_t>(RoadId) * 2u + static_cast<size_t>(End)];
	}

	double Network::LaneCoreD(int RoadId, int Dir, int Lane, double S) const
	{
		if (RoadId < 0 || RoadId >= NumRoads) return 0.0;
		const GraphRoad& G = *RoadInfo[static_cast<size_t>(RoadId)];
		const double Hw = Roads[static_cast<size_t>(RoadId)]->HalfWidth(S);
		const int Lanes = Max(1.0, static_cast<double>(G.LanesFwd + G.LanesBwd)) > 0.0 ? (G.LanesFwd + G.LanesBwd > 0 ? G.LanesFwd + G.LanesBwd : 1) : 1;
		const double Lw = 2.0 * Hw / static_cast<double>(Lanes);
		return -static_cast<double>(Dir) * (Hw - (static_cast<double>(Lane) + 0.5) * Lw);
	}

	bool Network::AllowsDir(int RoadId, int Dir) const
	{
		if (RoadId < 0) return false;
		if (RoadId >= NumRoads) return Dir > 0;
		const GraphRoad& G = *RoadInfo[static_cast<size_t>(RoadId)];
		return Dir > 0 ? (G.OneWay >= 0 && G.LanesFwd > 0) : (G.OneWay <= 0 && G.LanesBwd > 0);
	}
}
