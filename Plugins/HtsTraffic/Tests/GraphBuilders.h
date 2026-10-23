#pragma once

// Builders of small road graphs for the tests: roads from straight and circular pieces, junctions with their connectors and
// conflicts, and the mini graph of the golden file (Tests/data/mini_graph.json). They play the part of the generator stage N14
// in the tests: whatever the real generator writes must be readable by the same loader.

#include "HtsGraph.h"

#include <algorithm>
#include <cmath>
#include <functional>

namespace HtsTestUtil
{
	using namespace Hts;

	/** Fills the cross-section arrays of a road with constant values; bays and verges can be changed station by station afterwards. */
	inline void SetCrossSection(GraphRoad& R, double HalfWidth, double VergeLeft = 1.0, double VergeRight = 1.0, Beyond BeyondLeft = Beyond::Open,
		Beyond BeyondRight = Beyond::Open, double DropLeft = 0.0, double DropRight = 0.0, double Sight = 300.0)
	{
		const size_t N = R.S.size();
		R.Hw.assign(N, HalfWidth);
		R.El.assign(N, HalfWidth);
		R.Er.assign(N, HalfWidth);
		R.Vl.assign(N, VergeLeft);
		R.Vr.assign(N, VergeRight);
		R.Bl.assign(N, static_cast<uint8_t>(BeyondLeft));
		R.Br.assign(N, static_cast<uint8_t>(BeyondRight));
		R.Dl.assign(N, BeyondLeft == Beyond::Drop ? DropLeft : 0.0);
		R.Dr.assign(N, BeyondRight == Beyond::Drop ? DropRight : 0.0);
		R.Sf.assign(N, Sight);
		R.Sb.assign(N, Sight);
		R.Width = 2.0 * HalfWidth;
	}

	inline void SetDefaults(GraphRoad& R, int Uid, const char* Key, int Cls, double SpeedKmh)
	{
		R.Uid = Uid;
		R.Key = Key;
		R.Cls = Cls;
		R.SpeedKmh = SpeedKmh;
		R.Structure = StructureKind::None;
		R.OneWay = 0;
		R.LanesFwd = 1;
		R.LanesBwd = 1;
		R.FromJ = -1;
		R.ToJ = -1;
		R.Comp = 0;
	}

	/** A straight road: Count stations from From in direction Hdg, Length metres, climbing with the given grade. */
	inline GraphRoad StraightRoad(Vec2 From, double HdgRad, double Length, double Step = 3.0, double Grade = 0.0, double Z0 = 0.0)
	{
		GraphRoad R;
		const int N = std::max(2, static_cast<int>(std::lround(Length / Step)) + 1);
		const Vec2 Dir = DirOfHeading(HdgRad);
		for (int I = 0; I < N; ++I)
		{
			const double S = Length * static_cast<double>(I) / static_cast<double>(N - 1);
			R.S.push_back(S);
			R.X.push_back(From.X + Dir.X * S);
			R.Y.push_back(From.Y + Dir.Y * S);
			R.Z.push_back(Z0 + Grade * S);
			R.Hdg.push_back(HdgRad);
			R.Curv.push_back(0.0);
			R.Grade.push_back(Grade);
		}
		SetCrossSection(R, 3.0);
		return R;
	}

	/**
	 * A circular road: centre, radius, start angle and sweep in radians. The angle is measured like a heading (0 east, growing
	 * towards south). A positive sweep turns right (curvature +1/R), a negative one turns left.
	 */
	inline GraphRoad ArcRoad(Vec2 Centre, double Radius, double StartAngle, double Sweep, double Step = 3.0, double Grade = 0.0, double Z0 = 0.0)
	{
		GraphRoad R;
		const double Length = std::fabs(Sweep) * Radius;
		const int N = std::max(2, static_cast<int>(std::lround(Length / Step)) + 1);
		const double SignS = Sweep >= 0.0 ? 1.0 : -1.0;
		for (int I = 0; I < N; ++I)
		{
			const double T = static_cast<double>(I) / static_cast<double>(N - 1);
			const double A = StartAngle + Sweep * T;
			const double S = Length * T;
			R.S.push_back(S);
			R.X.push_back(Centre.X + Radius * std::cos(A));
			R.Y.push_back(Centre.Y + Radius * std::sin(A));
			R.Z.push_back(Z0 + Grade * S);
			R.Hdg.push_back(A + SignS * Pi / 2.0);
			R.Curv.push_back(SignS / Radius);
			R.Grade.push_back(Grade);
		}
		SetCrossSection(R, 3.0);
		return R;
	}

	// ---- junctions ------------------------------------------------------------------------------------------------------------

	inline double WrapAngle(double A) { return AngleDelta(A, 0.0); }

	/** Lane-centre point of a road end (see the schema): arriving = traffic comes in from the road. */
	inline Vec2 EndLanePoint(const GraphRoad& R, int End, bool bArriving, int Lane)
	{
		const int Station = End == 0 ? 0 : R.N() - 1;
		const bool bForward = bArriving ? (End == 1) : (End == 0);
		return R.PointAt(Station, R.LaneCenterD(Station, bForward, Lane));
	}

	/** Heading of travel when arriving at (bArriving) or leaving from a road end. */
	inline double EndTravelHeading(const GraphRoad& R, int End, bool bArriving)
	{
		const int Station = End == 0 ? 0 : R.N() - 1;
		const bool bForward = bArriving ? (End == 1) : (End == 0);
		const double H = R.Hdg[static_cast<size_t>(Station)];
		return bForward ? H : WrapAngle(H + Pi);
	}

	inline Vec2 BezierPoint2(const GraphConnector& C, double T) { return C.BezierPoint(T).XY(); }

	/** Samples a connector's centre line: points every Step metres of parameter spacing with the arc length of each. */
	inline void SampleConnector(const GraphConnector& C, int Count, std::vector<Vec2>& Pts, std::vector<double>& S)
	{
		Pts.clear();
		S.clear();
		double Acc = 0.0;
		for (int I = 0; I <= Count; ++I)
		{
			const Vec2 P = BezierPoint2(C, static_cast<double>(I) / static_cast<double>(Count));
			if (I > 0) Acc += (P - Pts.back()).Length();
			Pts.push_back(P);
			S.push_back(Acc);
		}
	}

	inline bool SegmentIntersection(Vec2 A, Vec2 B, Vec2 C, Vec2 D, double& TA, double& TB)
	{
		const Vec2 R = B - A, Sv = D - C;
		const double Den = R.Cross(Sv);
		if (std::fabs(Den) < 1e-12) return false;
		const Vec2 Q = C - A;
		TA = Q.Cross(Sv) / Den;
		TB = Q.Cross(R) / Den;
		return TA >= 0.0 && TA <= 1.0 && TB >= 0.0 && TB <= 1.0;
	}

	/**
	 * Adds the junction to the graph with an arm for each listed road end and one connector from every arm to every other arm
	 * (lane 0 to lane 0, no U-turn), with kinds, lengths, ranks and conflicts. Arms of rank 0 have priority.
	 */
	struct ArmSpec
	{
		int Road;
		int End;
		int Rank;
		ControlKind Control;
	};

	inline int AddJunction(RoadGraph& G, Vec2 Centre, double Radius, JunctionKind Kind, ControlKind Control, const std::vector<ArmSpec>& Specs,
		const std::function<bool(size_t, size_t)>& Allow = std::function<bool(size_t, size_t)>())
	{
		const int JIndex = static_cast<int>(G.Junctions.size());
		GraphJunction J;
		J.X = Centre.X;
		J.Y = Centre.Y;
		J.R = Radius;
		J.Kind = Kind;
		J.Control = Control;
		for (int I = 0; I < 12; ++I)
		{
			const double A = -2.0 * Pi * static_cast<double>(I) / 12.0; // counter-clockwise on the map
			J.Outline.push_back(Vec2(Centre.X + Radius * std::cos(A), Centre.Y + Radius * std::sin(A)));
		}
		for (const ArmSpec& Spec : Specs)
		{
			GraphRoad& R = G.Roads[static_cast<size_t>(Spec.Road)];
			if (Spec.End == 0) R.FromJ = JIndex;
			else R.ToJ = JIndex;
			GraphArm A;
			A.Road = Spec.Road;
			A.End = Spec.End;
			A.Width = R.Width;
			A.Rank = Spec.Rank;
			A.Control = Spec.Control;
			A.Hdg = EndTravelHeading(R, Spec.End, true); // heading of travel into the junction
			J.Arms.push_back(A);
		}
		G.Junctions.push_back(J);

		const int FirstConnector = static_cast<int>(G.Connectors.size());
		for (size_t A = 0; A < Specs.size(); ++A)
		{
			for (size_t B = 0; B < Specs.size(); ++B)
			{
				if (A == B || (Allow && !Allow(A, B))) continue;
				const GraphRoad& RA = G.Roads[static_cast<size_t>(Specs[A].Road)];
				const GraphRoad& RB = G.Roads[static_cast<size_t>(Specs[B].Road)];
				// lanes: with one lane per direction both are lane 0
				GraphConnector C;
				C.J = JIndex;
				C.FromRoad = Specs[A].Road;
				C.FromEnd = Specs[A].End;
				C.FromLane = 0;
				C.ToRoad = Specs[B].Road;
				C.ToEnd = Specs[B].End;
				C.ToLane = 0;
				const double HIn = EndTravelHeading(RA, C.FromEnd, true);
				const double HOut = EndTravelHeading(RB, C.ToEnd, false);
				const double Turn = AngleDelta(HOut, HIn); // positive turns right
				if (std::fabs(Turn) > 2.8) C.Kind = ConnectorKind::UTurn;
				else if (Turn > 0.5) C.Kind = ConnectorKind::Right;
				else if (Turn < -0.5) C.Kind = ConnectorKind::Left;
				else C.Kind = ConnectorKind::Straight;
				const Vec2 P0 = EndLanePoint(RA, C.FromEnd, true, 0);
				const Vec2 P3 = EndLanePoint(RB, C.ToEnd, false, 0);
				const double H = std::max(2.0, 0.38 * (P3 - P0).Length());
				const Vec2 P1 = P0 + DirOfHeading(HIn) * H;
				const Vec2 P2 = P3 - DirOfHeading(HOut) * H;
				const double Z0 = RA.Z[static_cast<size_t>(C.FromEnd == 0 ? 0 : RA.N() - 1)];
				const double Z3 = RB.Z[static_cast<size_t>(C.ToEnd == 0 ? 0 : RB.N() - 1)];
				const double Bez[12] = { P0.X, P0.Y, Z0, P1.X, P1.Y, Lerp(Z0, Z3, 0.33), P2.X, P2.Y, Lerp(Z0, Z3, 0.66), P3.X, P3.Y, Z3 };
				for (int I = 0; I < 12; ++I) C.Bez[I] = Bez[I];
				std::vector<Vec2> Pts;
				std::vector<double> S;
				SampleConnector(C, 64, Pts, S);
				C.Len = S.back();
				C.VmaxKmh = C.Kind == ConnectorKind::Straight ? std::min(RA.SpeedKmh, RB.SpeedKmh) : 20.0;
				C.Rank = Specs[A].Rank + (C.Kind == ConnectorKind::Right ? 1 : 0);
				G.Connectors.push_back(C);
			}
		}
		// conflicts between the connectors of this junction
		const int LastConnector = static_cast<int>(G.Connectors.size());
		for (int I = FirstConnector; I < LastConnector; ++I)
		{
			for (int K = I + 1; K < LastConnector; ++K)
			{
				GraphConnector& CI = G.Connectors[static_cast<size_t>(I)];
				GraphConnector& CK = G.Connectors[static_cast<size_t>(K)];
				GraphConflict X, Y;
				X.Other = K;
				Y.Other = I;
				if (CI.FromRoad == CK.FromRoad && CI.FromEnd == CK.FromEnd && CI.FromLane == CK.FromLane)
				{
					X.Kind = Y.Kind = ConflictKind::Diverge;
					X.S = Y.S = 0.0;
					X.So = Y.So = 0.0;
				}
				else if (CI.ToRoad == CK.ToRoad && CI.ToEnd == CK.ToEnd && CI.ToLane == CK.ToLane)
				{
					X.Kind = Y.Kind = ConflictKind::Merge;
					X.S = CI.Len;
					X.So = CK.Len;
					Y.S = CK.Len;
					Y.So = CI.Len;
				}
				else
				{
					std::vector<Vec2> PA, PB;
					std::vector<double> SA, SB;
					SampleConnector(CI, 64, PA, SA);
					SampleConnector(CK, 64, PB, SB);
					bool bFound = false;
					for (size_t A = 0; A + 1 < PA.size() && !bFound; ++A)
						for (size_t B = 0; B + 1 < PB.size() && !bFound; ++B)
						{
							double TA = 0.0, TB = 0.0;
							if (SegmentIntersection(PA[A], PA[A + 1], PB[B], PB[B + 1], TA, TB))
							{
								X.Kind = Y.Kind = ConflictKind::Cross;
								X.S = SA[A] + TA * (SA[A + 1] - SA[A]);
								X.So = SB[B] + TB * (SB[B + 1] - SB[B]);
								Y.S = X.So;
								Y.So = X.S;
								bFound = true;
							}
						}
					if (!bFound) continue;
				}
				CI.Conflicts.push_back(X);
				CK.Conflicts.push_back(Y);
			}
		}
		return JIndex;
	}

	/** The connectors of a junction in the order AddJunction made them. */
	inline std::vector<int> ConnectorsOfJunction(const RoadGraph& G, int J)
	{
		std::vector<int> Out;
		for (size_t K = 0; K < G.Connectors.size(); ++K)
			if (G.Connectors[K].J == J) Out.push_back(static_cast<int>(K));
		return Out;
	}

	inline void AddComponentOfAllRoads(RoadGraph& G, bool bSpawn)
	{
		GraphComponent C;
		for (size_t I = 0; I < G.Roads.size(); ++I)
		{
			C.Roads.push_back(static_cast<int>(I));
			C.Length += G.Roads[I].Length();
			G.Roads[I].Comp = 0;
		}
		C.bSpawn = bSpawn;
		G.Components.clear();
		G.Components.push_back(C);
	}

	/**
	 * A junction with arms: each arm is a road that starts at the pad edge and runs outwards (ArmLength, free far end). Arm i points at the
	 * heading Angles[i] (0 east, growing towards south). Traffic arrives on an arm travelling against the road (Dir -1) and leaves along it
	 * (Dir +1). Connectors and conflicts come from AddJunction.
	 */
	inline RoadGraph MakeStar(const std::vector<double>& Angles, const std::vector<int>& Ranks, ControlKind JunctionControl, const std::vector<ControlKind>& ArmControls,
		double ArmLength = 150.0, double Radius = 8.0, double HalfWidth = 3.0, double SpeedKmh = 50.0)
	{
		RoadGraph G;
		G.Version = 1;
		G.Region = "star";
		G.Run = "t";
		G.DriveSide = "left";
		for (size_t I = 0; I < Angles.size(); ++I)
		{
			GraphRoad R = StraightRoad(Vec2(Radius * std::cos(Angles[I]), Radius * std::sin(Angles[I])), Angles[I], ArmLength, 3.0);
			SetDefaults(R, 100 + static_cast<int>(I), ("ARM" + std::to_string(I)).c_str(), 2, SpeedKmh);
			SetCrossSection(R, HalfWidth, 1.0, 1.0);
			G.Roads.push_back(R);
		}
		AddComponentOfAllRoads(G, true);
		std::vector<ArmSpec> Specs;
		for (size_t I = 0; I < Angles.size(); ++I) Specs.push_back({ static_cast<int>(I), 0, Ranks[I], ArmControls[I] });
		const JunctionKind Kind = Angles.size() == 3 ? JunctionKind::T : Angles.size() == 4 ? JunctionKind::X : JunctionKind::N;
		AddJunction(G, Vec2(0.0, 0.0), Radius, Kind, JunctionControl, Specs);
		return G;
	}

	/** Two T junctions with a short link between them (a staggered crossing): west arm - T1 - link - T2 - east arm, a south arm on T1 and a north arm on T2; the main road has the priority.
	 *  The link has its own half width (below 3 m it is a single-lane road). */
	inline RoadGraph MakeStaggeredPair(double Link, double LinkHalfWidth = 3.0)
	{
		RoadGraph G;
		G.Version = 1;
		G.Region = "staggered";
		G.Run = "t";
		G.DriveSide = "left";
		const double Pad = 8.0;
		const double X2 = Pad + Link + Pad; // centre of the second junction
		GraphRoad West = StraightRoad(Vec2(-Pad, 0.0), Pi, 120.0, 3.0);
		GraphRoad South = StraightRoad(Vec2(0.0, Pad), Pi / 2.0, 120.0, 3.0);
		GraphRoad Mid = StraightRoad(Vec2(Pad, 0.0), 0.0, Link, 3.0);
		GraphRoad East = StraightRoad(Vec2(X2 + Pad, 0.0), 0.0, 120.0, 3.0);
		GraphRoad North = StraightRoad(Vec2(X2, -Pad), -Pi / 2.0, 120.0, 3.0);
		SetDefaults(West, 1, "West", 2, 50.0);
		SetDefaults(South, 2, "South", 2, 50.0);
		SetDefaults(Mid, 3, "Link", 2, 50.0);
		SetDefaults(East, 4, "East", 2, 50.0);
		SetDefaults(North, 5, "North", 2, 50.0);
		for (GraphRoad* R : { &West, &South, &East, &North }) SetCrossSection(*R, 3.0, 1.0, 1.0);
		SetCrossSection(Mid, LinkHalfWidth, 1.0, 1.0);
		G.Roads = { West, South, Mid, East, North };
		AddComponentOfAllRoads(G, true);
		AddJunction(G, Vec2(0.0, 0.0), Pad, JunctionKind::T, ControlKind::Priority, { { 0, 0, 0, ControlKind::Priority }, { 2, 0, 0, ControlKind::Priority }, { 1, 0, 1, ControlKind::GiveWay } });
		AddJunction(G, Vec2(X2, 0.0), Pad, JunctionKind::T, ControlKind::Priority, { { 2, 1, 0, ControlKind::Priority }, { 3, 0, 0, ControlKind::Priority }, { 4, 0, 1, ControlKind::GiveWay } });
		return G;
	}

	/** A junction with a west arm (road 0), an east arm (road 1) and a short loop road (road 2) that leaves the pad by one port and comes back by the other
	 *  (the loop is about 5 m long, shorter than a vehicle's stop mark: whoever waits at its far end stands at its mouth). */
	inline RoadGraph MakeTWithAStubLoop(double PortHalfGap = 1.6, double Straight = 0.0, bool bLoopHasAnExit = true)
	{
		RoadGraph G;
		G.Version = 1;
		G.Region = "loop";
		G.Run = "t";
		G.DriveSide = "left";
		const double Radius = 10.0;
		const double PortY = std::sqrt(Radius * Radius - PortHalfGap * PortHalfGap);
		GraphRoad West = StraightRoad(Vec2(-Radius, 0.0), Pi, 120.0, 3.0);
		GraphRoad East = StraightRoad(Vec2(Radius, 0.0), 0.0, 120.0, 3.0);
		// the loop: out of the first port (straight for Straight metres), a half circle, back to the second port (straight for Straight metres)
		GraphRoad Loop;
		{
			const auto Push = [&Loop](Vec2 P, double Hdg, double Curv, double S)
			{
				Loop.S.push_back(S);
				Loop.X.push_back(P.X);
				Loop.Y.push_back(P.Y);
				Loop.Z.push_back(0.0);
				Loop.Hdg.push_back(Hdg);
				Loop.Curv.push_back(Curv);
				Loop.Grade.push_back(0.0);
			};
			const Vec2 Centre(0.0, PortY + Straight);
			const double ArcLen = Pi * PortHalfGap;
			Push(Vec2(-PortHalfGap, PortY), Pi / 2.0, 0.0, 0.0);
			if (Straight > 0.0)
			{
				const int N1 = std::max(1, static_cast<int>(std::lround(Straight / 3.0)));
				for (int I = 1; I <= N1; ++I)
				{
					const double S = Straight * static_cast<double>(I) / static_cast<double>(N1);
					Push(Vec2(-PortHalfGap, PortY + S), Pi / 2.0, 0.0, S);
				}
			}
			const int NA = std::max(2, static_cast<int>(std::lround(ArcLen / 3.0)));
			for (int I = 1; I <= NA; ++I)
			{
				const double T = static_cast<double>(I) / static_cast<double>(NA);
				const double A = Pi - Pi * T;
				Push(Vec2(Centre.X + PortHalfGap * std::cos(A), Centre.Y + PortHalfGap * std::sin(A)), A - Pi / 2.0, -1.0 / PortHalfGap, Straight + ArcLen * T);
			}
			if (Straight > 0.0)
			{
				const int N1 = std::max(1, static_cast<int>(std::lround(Straight / 3.0)));
				for (int I = 1; I <= N1; ++I)
				{
					const double S = Straight * static_cast<double>(I) / static_cast<double>(N1);
					Push(Vec2(PortHalfGap, Centre.Y - S), -Pi / 2.0, 0.0, Straight + ArcLen + S);
				}
			}
			SetCrossSection(Loop, 3.0);
		}
		SetDefaults(West, 1, "West", 2, 50.0);
		SetDefaults(East, 2, "East", 2, 50.0);
		SetDefaults(Loop, 3, "Loop", 2, 50.0);
		SetCrossSection(West, 3.0, 1.0, 1.0);
		SetCrossSection(East, 3.0, 1.0, 1.0);
		SetCrossSection(Loop, 1.8, 1.0, 1.0);
		G.Roads = { West, East, Loop };
		AddComponentOfAllRoads(G, true);
		AddJunction(G, Vec2(0.0, 0.0), Radius, JunctionKind::N, ControlKind::Priority,
			{ { 0, 0, 0, ControlKind::Priority }, { 1, 0, 0, ControlKind::Priority }, { 2, 0, 1, ControlKind::GiveWay }, { 2, 1, 1, ControlKind::GiveWay } },
			[bLoopHasAnExit](size_t From, size_t To) { return bLoopHasAnExit || From < 2 || To >= 2; }); // without an exit the loop's only way on is round onto itself
		// as in the real exports the connector from the loop's far end round onto its start is a "straight on" of 6 km/h (the generator does not call it a U-turn)
		for (GraphConnector& C : G.Connectors)
			if (C.FromRoad == 2 && C.ToRoad == 2 && C.FromEnd != C.ToEnd)
			{
				C.Kind = ConnectorKind::Straight;
				C.VmaxKmh = 6.0;
			}
		return G;
	}

	// ---- standard junctions of the world tests -------------------------------------------------------------------------------------

	/** A T junction: arm 0 west, arm 1 east (the main road, rank 0), arm 2 south (the minor road, rank 1, give way). */
	inline RoadGraph MakeTJunction(ControlKind MinorControl = ControlKind::GiveWay, int MinorRank = 1, double ArmLength = 150.0, double SpeedKmh = 50.0)
	{
		return MakeStar({ Pi, 0.0, Pi / 2.0 }, { 0, 0, MinorRank }, ControlKind::Priority, { ControlKind::Priority, ControlKind::Priority, MinorControl }, ArmLength, 8.0, 3.0, SpeedKmh);
	}

	/** A Y junction: the main road runs straight (west and east, rank 0) and the minor road joins it from the south-west at a shallow angle (34 degrees from the west arm, rank 1, give way). */
	inline RoadGraph MakeYJunction(double Radius = 16.0, double ArmLength = 150.0, double SpeedKmh = 50.0)
	{
		return MakeStar({ Pi, 0.0, Pi - 0.6 }, { 0, 0, 1 }, ControlKind::Priority, { ControlKind::Priority, ControlKind::Priority, ControlKind::GiveWay }, ArmLength, Radius, 3.0, SpeedKmh);
	}

	/** A junction of five arms at uneven angles, two of rank 0 (the main road) and three of rank 1; the pad is wide enough for the arms not to crowd each other. */
	inline RoadGraph MakeFiveArm(double Radius = 12.0, double ArmLength = 150.0, double SpeedKmh = 50.0)
	{
		return MakeStar({ 0.0, 1.2, 2.5, 3.8, 5.0 }, { 0, 0, 1, 1, 1 }, ControlKind::Priority, std::vector<ControlKind>(5, ControlKind::Priority), ArmLength, Radius, 3.0, SpeedKmh);
	}

	/** An X junction: arms east (0), south (1), west (2), north (3), all of one rank. */
	inline RoadGraph MakeCrossRoads(int Rank = 0, ControlKind Control = ControlKind::None, double ArmLength = 150.0, double SpeedKmh = 50.0)
	{
		return MakeStar({ 0.0, Pi / 2.0, Pi, 3.0 * Pi / 2.0 }, { Rank, Rank, Rank, Rank }, Control, { Control, Control, Control, Control }, ArmLength, 8.0, 3.0, SpeedKmh);
	}

	/** An X junction with traffic lights: the north-south road is green first, then the east-west one, each with amber and a short all-red between. */
	inline RoadGraph MakeSignalCross(double GreenSeconds = 20.0, double AmberSeconds = 3.0, double AllRedSeconds = 2.0, double ArmLength = 150.0, double SpeedKmh = 50.0)
	{
		RoadGraph G = MakeCrossRoads(0, ControlKind::Signal, ArmLength, SpeedKmh);
		G.Junctions[0].Signal = 0;
		GraphSignal Sg;
		Sg.Junction = 0;
		const double Half = GreenSeconds + AmberSeconds + AllRedSeconds;
		Sg.Cycle = 2.0 * Half;
		GraphPhase NorthSouth, EastWest;
		NorthSouth.Start = 0.0;
		NorthSouth.Green = GreenSeconds;
		NorthSouth.Amber = AmberSeconds;
		EastWest.Start = Half;
		EastWest.Green = GreenSeconds;
		EastWest.Amber = AmberSeconds;
		for (int K : ConnectorsOfJunction(G, 0))
		{
			// the arms are east (0), south (1), west (2), north (3): roads 1 and 3 are the north-south road
			const int From = G.Connectors[static_cast<size_t>(K)].FromRoad;
			(From == 1 || From == 3 ? NorthSouth : EastWest).Connectors.push_back(K);
		}
		Sg.Phases = { NorthSouth, EastWest };
		G.Signals.push_back(Sg);
		return G;
	}

	/**
	 * A roundabout: a one-way ring that circulates clockwise on the map (traffic keeps to the left), with an arm at each of the given angles. At each
	 * arm there is a small junction: the ring has priority, the arm gives way, a vehicle that leaves the ring turns left out of it.
	 */
	inline RoadGraph MakeRoundabout(const std::vector<double>& ArmAngles, double RingRadius = 24.0, double PadRadius = 9.0, double ArmLength = 150.0, double HalfWidth = 3.0, double SpeedKmh = 40.0)
	{
		RoadGraph G;
		G.Version = 1;
		G.Region = "roundabout";
		G.Run = "t";
		G.DriveSide = "left";
		const int N = static_cast<int>(ArmAngles.size());
		const double Gap = PadRadius / RingRadius; // angle between a node and the end of the ring road that meets it
		// ring roads 0..N-1: road K runs clockwise from just after arm K to just before arm K+1
		for (int K = 0; K < N; ++K)
		{
			const double A0 = ArmAngles[static_cast<size_t>(K)] + Gap;
			double A1 = ArmAngles[static_cast<size_t>((K + 1) % N)] - Gap;
			while (A1 < A0) A1 += 2.0 * Pi;
			GraphRoad R = ArcRoad(Vec2(0.0, 0.0), RingRadius, A0, A1 - A0, 2.0);
			SetDefaults(R, 200 + K, ("RING" + std::to_string(K)).c_str(), 2, SpeedKmh);
			SetCrossSection(R, HalfWidth, 1.0, 1.0);
			R.OneWay = 1;
			R.LanesFwd = 1;
			R.LanesBwd = 0;
			R.bRoundabout = true;
			G.Roads.push_back(R);
		}
		// arm roads N..2N-1: each starts at the pad edge (radially outwards from the node) and runs away from the ring
		for (int K = 0; K < N; ++K)
		{
			const double A = ArmAngles[static_cast<size_t>(K)];
			const double Start = RingRadius + PadRadius;
			GraphRoad R = StraightRoad(Vec2(Start * std::cos(A), Start * std::sin(A)), A, ArmLength, 3.0);
			SetDefaults(R, 300 + K, ("ARM" + std::to_string(K)).c_str(), 2, SpeedKmh);
			SetCrossSection(R, HalfWidth, 1.0, 1.0);
			G.Roads.push_back(R);
		}
		AddComponentOfAllRoads(G, true);
		for (int K = 0; K < N; ++K)
		{
			const int RingIn = (K + N - 1) % N, RingOut = K, Arm = N + K;
			const double A = ArmAngles[static_cast<size_t>(K)];
			// the ring comes in at the end of ring road K-1 and goes on at the start of ring road K; the arm road begins at its pad edge
			const int J = AddJunction(G, Vec2(RingRadius * std::cos(A), RingRadius * std::sin(A)), PadRadius, JunctionKind::Roundabout, ControlKind::Priority,
				{ { RingIn, 1, 0, ControlKind::Priority }, { RingOut, 0, 0, ControlKind::Priority }, { Arm, 0, 1, ControlKind::GiveWay } },
				[](size_t From, size_t To) { return (From == 2 && To == 1) || (From == 0 && (To == 1 || To == 2)); }); // in from the arm, round the ring, out to the arm
			// the ring has the right of way over the entries all the way round, the exit to an arm included (that is a turn, which AddJunction ranks one lower)
			for (int Kc : ConnectorsOfJunction(G, J))
				if (G.Connectors[static_cast<size_t>(Kc)].FromRoad == RingIn) G.Connectors[static_cast<size_t>(Kc)].Rank = 0;
		}
		return G;
	}

	/**
	 * A town of Nx by Ny junctions, a block apart, each a four-way (or three-way at the edge) crossing with a main road east-west (rank 0) and a
	 * minor road north-south (rank 1) or, on every other junction, all roads of equal rank. Roads run on past the outer junctions to the edge of the map.
	 */
	inline RoadGraph MakeTownGrid(int Nx = 3, int Ny = 3, double Block = 110.0, double PadRadius = 10.0, double StubLength = 120.0, double HalfWidth = 3.0, double SpeedKmh = 40.0)
	{
		RoadGraph G;
		G.Version = 1;
		G.Region = "town";
		G.Run = "t";
		G.DriveSide = "left";
		struct ArmEnd
		{
			int Road = -1, Side = 0; // the road and which end of it meets the node
		};
		// node (i, j) is at (i * Block, j * Block); its arms by direction: 0 east, 1 south, 2 west, 3 north (headings 0, pi/2, pi, 3pi/2)
		std::vector<std::vector<ArmEnd>> Arms(static_cast<size_t>(Nx * Ny), std::vector<ArmEnd>(4));
		const auto Node = [&](int I, int J) { return static_cast<size_t>(J * Nx + I); };
		const auto AddRoad = [&](Vec2 From, double Heading, double Length, const char* Name)
		{
			GraphRoad R = StraightRoad(From, Heading, Length, 3.0);
			SetDefaults(R, 1000 + static_cast<int>(G.Roads.size()), Name, 2, SpeedKmh);
			SetCrossSection(R, HalfWidth, 1.0, 1.0);
			G.Roads.push_back(R);
			return static_cast<int>(G.Roads.size()) - 1;
		};
		for (int J = 0; J < Ny; ++J)
			for (int I = 0; I < Nx; ++I)
			{
				const Vec2 C(I * Block, J * Block);
				// the road to the east: to the next node, or a stub to the edge of the map
				if (I + 1 < Nx)
				{
					const int Rd = AddRoad(Vec2(C.X + PadRadius, C.Y), 0.0, Block - 2.0 * PadRadius, "EW");
					Arms[Node(I, J)][0] = { Rd, 0 };
					Arms[Node(I + 1, J)][2] = { Rd, 1 };
				}
				else
				{
					Arms[Node(I, J)][0] = { AddRoad(Vec2(C.X + PadRadius, C.Y), 0.0, StubLength, "EAST"), 0 };
				}
				if (I == 0) Arms[Node(I, J)][2] = { AddRoad(Vec2(C.X - PadRadius, C.Y), Pi, StubLength, "WEST"), 0 };
				// the road to the south
				if (J + 1 < Ny)
				{
					const int Rd = AddRoad(Vec2(C.X, C.Y + PadRadius), Pi / 2.0, Block - 2.0 * PadRadius, "NS");
					Arms[Node(I, J)][1] = { Rd, 0 };
					Arms[Node(I, J + 1)][3] = { Rd, 1 };
				}
				else
				{
					Arms[Node(I, J)][1] = { AddRoad(Vec2(C.X, C.Y + PadRadius), Pi / 2.0, StubLength, "SOUTH"), 0 };
				}
				if (J == 0) Arms[Node(I, J)][3] = { AddRoad(Vec2(C.X, C.Y - PadRadius), 3.0 * Pi / 2.0, StubLength, "NORTH"), 0 };
			}
		AddComponentOfAllRoads(G, true);
		for (int J = 0; J < Ny; ++J)
			for (int I = 0; I < Nx; ++I)
			{
				const bool bEqual = (I + J) % 2 == 1;
				std::vector<ArmSpec> Specs;
				for (int D = 0; D < 4; ++D)
				{
					const ArmEnd& E = Arms[Node(I, J)][static_cast<size_t>(D)];
					const bool bMain = D == 0 || D == 2;
					Specs.push_back({ E.Road, E.Side, bEqual ? 0 : (bMain ? 0 : 1), bEqual ? ControlKind::None : (bMain ? ControlKind::Priority : ControlKind::GiveWay) });
				}
				AddJunction(G, Vec2(I * Block, J * Block), PadRadius, JunctionKind::X, bEqual ? ControlKind::None : ControlKind::Priority, Specs);
			}
		return G;
	}

	/**
	 * A through route of Count 3-way junctions in a row, each with a short dead-end spur to the south: Count + 1 through segments laid end to end along +x,
	 * each interior junction giving the spur rank 1 (give way) against the through route's rank 0. The route's own two far ends are plain dead ends, so the
	 * whole graph has Count + 2 dead ends in all (reproduces a long route kept with every spur and no road removed).
	 */
	inline RoadGraph MakeRouteWithManySpurs(int Count, double SegLength = 60.0, double SpurLength = 40.0, double Pad = 8.0)
	{
		RoadGraph G;
		G.Version = 1;
		G.Region = "spurs";
		G.Run = "t";
		G.DriveSide = "left";
		std::vector<GraphRoad> Roads;
		for (int I = 0; I <= Count; ++I)
		{
			GraphRoad R = StraightRoad(Vec2(I * SegLength, 0.0), 0.0, SegLength, 3.0);
			SetDefaults(R, 10 + I, ("Seg" + std::to_string(I)).c_str(), 2, 50.0);
			SetCrossSection(R, 3.0, 1.0, 1.0);
			Roads.push_back(R);
		}
		const int SpurBase = Count + 1; // index of the first spur in G.Roads, once the through segments are in
		for (int I = 0; I < Count; ++I)
		{
			GraphRoad R = StraightRoad(Vec2((I + 1) * SegLength, Pad), Pi / 2.0, SpurLength, 3.0);
			SetDefaults(R, 1000 + I, ("Spur" + std::to_string(I)).c_str(), 2, 15.0); // a short approach to a junction is sign-posted slow in life as in the data
			SetCrossSection(R, 2.4, 1.0, 1.0);
			Roads.push_back(R);
		}
		G.Roads = Roads;
		AddComponentOfAllRoads(G, true);
		for (int I = 0; I < Count; ++I)
			AddJunction(G, Vec2((I + 1) * SegLength, 0.0), Pad, JunctionKind::T, ControlKind::Priority,
				{ { I, 1, 0, ControlKind::Priority }, { I + 1, 0, 0, ControlKind::Priority }, { SpurBase + I, 0, 1, ControlKind::GiveWay } });
		return G;
	}

	/**
	 * Appends Count short road segments to G that join nothing (no junction references them, so both ends of each are plain dead ends) and registers them as
	 * their own spawn component: an island that the rest of the network cannot be reached from, and that cannot reach the rest of the network. Placed well away
	 * from the existing roads in plan, which is cosmetic only (the network layer never does a spatial search across components).
	 */
	inline void AddDisconnectedIsland(RoadGraph& G, int Count = 1, double Length = 40.0)
	{
		const int Base = static_cast<int>(G.Roads.size());
		GraphComponent C;
		for (int I = 0; I < Count; ++I)
		{
			GraphRoad R = StraightRoad(Vec2(1.0e5, I * 100.0), 0.0, Length, 3.0);
			SetDefaults(R, 9000 + I, ("Island" + std::to_string(I)).c_str(), 4, 30.0);
			SetCrossSection(R, 2.6, 1.0, 1.0);
			G.Roads.push_back(R);
			C.Roads.push_back(Base + I);
			C.Length += R.Length();
		}
		C.bSpawn = true;
		G.Components.push_back(C);
	}

	/**
	 * The mini graph of the golden file: a T junction (signalised, three arms), a west and an east arm on a straight main road
	 * (one with a bus bay, one with a lay-by) and a village road to the south with a rock cut on one side and a drop on the other.
	 */
	inline RoadGraph MakeMiniGraph()
	{
		RoadGraph G;
		G.Version = 1;
		G.Region = "mini";
		G.Run = "golden";
		G.DriveSide = "left";

		GraphRoad West = StraightRoad(Vec2(0.0, 0.0), 0.0, 60.0);
		SetDefaults(West, 1000, "MDR@0", 2, 40.0);
		West.Name = "West Road";
		SetCrossSection(West, 3.0, 1.0, 1.0);
		for (int I = 13; I <= 16; ++I) West.El[static_cast<size_t>(I)] = West.Hw[static_cast<size_t>(I)] + 2.5; // bus bay on the left, s 39 to 48

		GraphRoad East = StraightRoad(Vec2(76.0, 0.0), 0.0, 60.0);
		SetDefaults(East, 1001, "MDR@76", 2, 40.0);
		East.Name = "East Road";
		SetCrossSection(East, 3.0, 1.0, 1.0);
		for (int I = 7; I <= 11; ++I) East.Er[static_cast<size_t>(I)] = East.Hw[static_cast<size_t>(I)] + 2.5; // lay-by on the right, s 21 to 33

		GraphRoad South = StraightRoad(Vec2(68.0, 8.0), Pi / 2.0, 60.0);
		SetDefaults(South, 1002, "VIL@0", 4, 25.0);
		South.Name = "Village Road";
		SetCrossSection(South, 2.5, 0.3, 0.5, Beyond::Rock, Beyond::Drop, 0.0, 12.0);
		for (int I = 10; I < South.N(); ++I)
		{
			South.Sf[static_cast<size_t>(I)] = 40.0; // blind bends in the second half
			South.Sb[static_cast<size_t>(I)] = 40.0;
		}

		G.Roads = { West, East, South };
		AddComponentOfAllRoads(G, false);
		// the arms: the main road has priority
		const int J = AddJunction(G, Vec2(68.0, 0.0), 8.0, JunctionKind::T, ControlKind::Signal,
			{ { 0, 1, 0, ControlKind::Signal }, { 1, 0, 0, ControlKind::Signal }, { 2, 0, 1, ControlKind::Signal } });
		G.Junctions[static_cast<size_t>(J)].Signal = 0;

		// two phases: the main road, then the village road
		GraphSignal Sg;
		Sg.Junction = J;
		Sg.Cycle = 60.0;
		GraphPhase Main, Side;
		Main.Start = 0.0;
		Main.Green = 25.0;
		Main.Amber = 3.0;
		Side.Start = 30.0;
		Side.Green = 25.0;
		Side.Amber = 3.0;
		for (int K : ConnectorsOfJunction(G, J))
		{
			const GraphConnector& C = G.Connectors[static_cast<size_t>(K)];
			(C.FromRoad == 2 ? Side : Main).Connectors.push_back(K);
		}
		Sg.Phases = { Main, Side };
		G.Signals.push_back(Sg);

		GraphPlace Bay;
		Bay.Kind = PlaceKind::BusStop;
		Bay.Road = 0;
		Bay.S = 39.0;
		Bay.Len = 9.0;
		Bay.Side = PlaceSide::Left;
		Bay.Width = 2.5;
		const Vec2 BayPos = West.PointAt(14, West.Hw[14] + 1.25);
		Bay.X = BayPos.X;
		Bay.Y = BayPos.Y;
		Bay.Z = 0.0;
		GraphPlace Lay;
		Lay.Kind = PlaceKind::Passing;
		Lay.Road = 1;
		Lay.S = 21.0;
		Lay.Len = 12.0;
		Lay.Side = PlaceSide::Right;
		Lay.Width = 2.5;
		const Vec2 LayPos = East.PointAt(9, -(East.Hw[9] + 1.25));
		Lay.X = LayPos.X;
		Lay.Y = LayPos.Y;
		Lay.Z = 0.0;
		G.Places = { Bay, Lay };
		return G;
	}
}
