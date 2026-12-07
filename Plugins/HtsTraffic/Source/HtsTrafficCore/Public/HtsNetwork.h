#pragma once

// Network: the runtime form of the road graph that the simulation drives on. Every graph road becomes a Road (road coordinates, sight,
// curvature, passing places on demand); every junction connector becomes a one-way mini Road of its own, so a vehicle inside a junction is
// driven by the same code as on a road. Road ids: 0 .. R-1 are the roads, R .. R+K-1 the connectors.
// Graph roads that meet at a joint (a junction of two arms where the road just goes on: where its class, width or structure changes) are one road
// here: a driver sees round the joint, and a meeting on a hill road is one meeting, not two on two pieces. The road ids of the network are then
// those of the merged roads (ChainOf maps a graph road to its road); with no joints in the graph they are the graph's own.

#include "HtsGraph.h"
#include "HtsPassingPlaces.h"
#include "HtsRoad.h"

#include <memory>
#include <unordered_map>

namespace Hts
{
	struct NetworkOptions
	{
		double RoadSpacing = 2.0;
		double ConnectorSpacing = 1.0;
		/** Half width given to the Road of a connector (it is one lane through the junction). */
		double ConnectorHalfWidth = 1.8;
		/** Two connectors of a junction whose paths come this close to each other (metres, centre line to centre line) are listed as near each other. */
		double NearDistance = 8.5;
		/** Zones are worked out on the paths prolonged this far before their start and beyond their end (a long vehicle stands and swings out there). */
		double Extension = 12.0;
		/** The design vehicle that decides how far back from a junction a vehicle that must give way has to stand: a pickup. Longer vehicles
		 *  that are there move the stop further back (the junction control works it out for the vehicles it sees). */
		double DesignHalfLen = 2.6, DesignHalfWidth = 1.0;
		/** The half length of the vehicle whose swing a waiting vehicle must stand clear of (the longest that turns there: a bus is 11 m); the waiting one itself is the design vehicle. */
		double SwingHalfLen = 4.0;
		double PassMargin = 0.3, MaxSwing = 2.5, MaxSetback = 8.0;
		/** Join roads that meet at a joint into one road. */
		bool bMergeJoints = true;
		/** Roads are joined when their ends are no further apart than this (metres) and the road turns less than JointMaxTurn (radians) there. */
		double JointMaxGap = 3.0, JointMaxTurn = 0.6;
		/** How each road's passing places read its cross-section (the shoulder, the verge beyond a drop, the verge at all). */
		PassingPlacesConfig Places;
		/** Metres each class's roads are moved sideways from the graph's centre line (d: positive to the right of +s), lanes with them, the strip's
		 *  outer edges staying put. 0 for every class. The game's stopgap for a level whose road cells were baked before the marking fix (D76:
		 *  the SH paint sits 0.55 m left of the graph's line): -0.55 on class 1 until the cells are re-baked. Junction paths are not moved. */
		double ClassLateralOffset[6] = {};
	};

	/**
	 * Where the paths of two connectors come close enough to touch two particular vehicles, as stretches of each path (metres from its start; a
	 * path is prolonged straight before its start and beyond its end, so a stretch can begin before 0 and end after the length). Close enough
	 * is half the two widths plus a margin plus the swing of the ends of each vehicle in a bend, which is felt along the length of the vehicle
	 * either side of the bend.
	 */
	struct NetZone
	{
		bool bAny = false;
		double AEnter = 0.0, AExit = 0.0; // along the first connector
		double BEnter = 0.0, BExit = 0.0; // along the second
	};

	/** Another connector whose path meets this one, with the arc length of the meeting point on each. */
	struct NetFoe
	{
		int Other = -1;
		double MyS = 0.0;
		double OtherS = 0.0;
		ConflictKind Kind = ConflictKind::Cross;
	};

	struct NetConnector
	{
		int Graph = -1; // index in RoadGraph::Connectors
		int Junction = -1;
		int GraphFromRoad = -1, GraphFromEnd = 0; // the arm in the graph's own numbering (the junction's arm list refers to graph roads)
		int FromRoad = -1, FromEnd = 0, FromLane = 0;
		int ToRoad = -1, ToEnd = 0, ToLane = 0;
		ConnectorKind Kind = ConnectorKind::Straight;
		double Length = 0.0;
		double VmaxMs = 10.0;
		int Rank = 0;
		std::vector<NetFoe> Foes;     // the conflicts the graph file lists (the junction control works from Near and the zones instead)
		std::vector<int> Near;        // connectors of this junction, from other arms, whose paths come near this one
		double MaxCurvature = 0.0;    // the tightest bend of the path, 1/m
		/** How far before the end of the road a vehicle that has to wait for this movement must stand, besides the usual margin: a vehicle waiting
		 *  closer would stand in the swing of a long vehicle that has the priority and turns into its road. */
		double Setback = 0.0;
		int PathRoadId = -1; // the Road id of its path
		Vec2 ArrivalDir;     // direction of travel when it starts (into the junction)
		Vec2 ExitDir;        // direction of travel when it ends (out of the junction)
		Vec2 StartPoint, EndPoint;
	};

	class Network
	{
	public:
		/** Builds the network from a graph that the loader accepted. False (with faults) when something cannot be built. */
		HTSTRAFFICCORE_API bool Build(const RoadGraph& InGraph, const NetworkOptions& Options, FaultList& Faults);

		const RoadGraph& Graph() const { return *GraphPtr; }
		/** Roads of the network that are not junction paths (after the joining of roads at joints). */
		int GraphRoadCount() const { return NumRoads; }
		int ConnectorCount() const { return static_cast<int>(Connectors.size()); }
		int RoadCount() const { return static_cast<int>(Roads.size()); }
		bool IsConnectorRoad(int RoadId) const { return RoadId >= NumRoads; }
		int ConnectorOfRoad(int RoadId) const { return RoadId - NumRoads; }
		const NetConnector& Connector(int K) const { return Connectors[static_cast<size_t>(K)]; }
		/** The graph data of a road of the network (for a road made of several graph roads, the data of the merged road). */
		const GraphRoad& GraphRoadOf(int RoadId) const { return *RoadInfo[static_cast<size_t>(RoadId)]; }
		/** The road of the network a graph road belongs to, where on it (metres) the graph road begins, and whether the graph road runs the way the road does. */
		int ChainOf(int GraphRoad) const { return ChainIndex[static_cast<size_t>(GraphRoad)]; }
		double ChainOffsetOf(int GraphRoad) const { return ChainOffset[static_cast<size_t>(GraphRoad)]; }
		bool ChainForward(int GraphRoad) const { return ChainFwd[static_cast<size_t>(GraphRoad)] != 0; }
		/** The connector of the network for a connector of the graph, -1 when the connector was dropped (it lay inside a merged road). */
		int NetConnectorOfGraph(int GraphConnector) const { return GraphConnector >= 0 && GraphConnector < static_cast<int>(NetOfGraphConnector.size()) ? NetOfGraphConnector[static_cast<size_t>(GraphConnector)] : -1; }
		/** The speed limit at s on a road, m/s; 0 when the graph gives none. */
		double SpeedLimitMs(int RoadId, double S) const;

		const Road& RoadOf(int RoadId) const { return *Roads[static_cast<size_t>(RoadId)]; }
		/** Hangs a lane zone (a toll plaza) on the road that passes within 6 m of At; its S is set from the road. Returns the road, or -1 when none is that near. */
		HTSTRAFFICCORE_API int AddLaneZone(Vec2 At, LaneZone Zone);
		/** Passing places of a graph road, built when first asked for (null for a connector road or a bad id). */
		const PassingPlaces* PlacesOf(int RoadId) const;

		/** Connectors that start at a road end (the vehicle leaves the road there); empty for a dead end. */
		const std::vector<int>& ConnectorsFrom(int RoadId, int End) const;
		/** The end of a road that a vehicle travelling in Dir leaves it by: 1 (the end) for +1, 0 (the start) for -1. */
		static int ExitEnd(int Dir) { return Dir > 0 ? 1 : 0; }

		/** Lateral offset d of a lane centre, in road coordinates (positive to the road's right), for a vehicle travelling Dir at s. */
		double LaneCoreD(int RoadId, int Dir, int Lane, double S) const;
		/** True when no connector starts at this end (the road ends there). */
		bool IsDeadEnd(int RoadId, int End) const { return ConnectorsFrom(RoadId, End).empty(); }
		/** The stretches of connectors A and B where vehicles of the given half lengths (their half widths and a margin come to NeedBase) touch; bAny is false when they never do. Cached. */
		NetZone ZoneBetween(int A, int B, double NeedBase, double HalfLenA, double HalfLenB, double MaxSwing) const;
		/** Roads that allow traffic in this direction. */
		bool AllowsDir(int RoadId, int Dir) const;

	private:
		const RoadGraph* GraphPtr = nullptr;
		int NumRoads = 0;
		std::vector<int> ChainIndex;                 // graph road -> road of the network
		std::vector<double> ChainOffset;             // graph road -> where it begins on that road
		std::vector<char> ChainFwd;                  // graph road -> runs the way the road does
		std::vector<int> NetOfGraphConnector;        // graph connector -> network connector or -1
		std::vector<GraphRoad> MergedRoads;          // storage for the roads made of several
		std::vector<const GraphRoad*> RoadInfo;      // road of the network -> its graph data
		std::vector<std::vector<std::pair<double, double>>> SpeedBreaks; // road -> (where a limit begins, km/h), empty for a plain graph road
		std::vector<std::unique_ptr<Road>> Roads;
		mutable std::vector<std::unique_ptr<PassingPlaces>> Places;
		PassingPlacesConfig PlacesConfig; // the options' reading of the cross-sections, kept for the places built on demand
		std::vector<NetConnector> Connectors;
		std::vector<int> FromIndex[1]; // unused placeholder to keep the layout simple
		std::vector<std::vector<int>> FromTable; // [road * 2 + end]
		std::vector<int> NoConnectors;
		mutable std::unordered_map<uint64_t, NetZone> ZoneCache;
		double Extension = 12.0;
	};
}
