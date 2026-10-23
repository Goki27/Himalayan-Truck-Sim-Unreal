#pragma once

// The road graph as the traffic reads it: the typed form of road_graph.json (Docs/ROAD_GRAPH_SCHEMA.md). The loader never trusts
// the file: every array length, index and number is checked, and a file with errors is refused with a readable list of faults.
// Conventions of the file (kept here): x east, y south, z up; d is positive to the LEFT of the direction of increasing s.

#include "HtsCoreTypes.h"

#include <string>
#include <string_view>

namespace Hts
{
	// ---- faults ---------------------------------------------------------------------------------------------------------------

	enum class FaultSeverity : uint8_t
	{
		Info,    // worth knowing, the data is used as it is
		Warning, // suspicious, the data is used as it is
		Error,   // the data cannot be used: the loader refuses the file
	};

	struct Fault
	{
		FaultSeverity Severity = FaultSeverity::Error;
		std::string Code;    // short stable id, for example "bad_length"
		std::string Path;    // where, for example "roads[12].s"
		std::string Message; // what is wrong, in plain words
	};

	class FaultList
	{
	public:
		std::vector<Fault> Items;
		int MaxPerSeverity = 100; // the list keeps the first faults of each severity; the counters below stay exact
		int InfoCount = 0;
		int WarningCount = 0;
		int ErrorCount = 0;

		void Add(FaultSeverity Severity, const char* Code, const std::string& Path, const std::string& Message);
		void Error(const char* Code, const std::string& Path, const std::string& Message) { Add(FaultSeverity::Error, Code, Path, Message); }
		void Warning(const char* Code, const std::string& Path, const std::string& Message) { Add(FaultSeverity::Warning, Code, Path, Message); }
		void Info(const char* Code, const std::string& Path, const std::string& Message) { Add(FaultSeverity::Info, Code, Path, Message); }

		bool HasErrors() const { return ErrorCount > 0; }
		/** True when a stored fault has this code (the list may be capped, see MaxPerSeverity). */
		bool Has(const char* Code) const;
		bool HasAtPath(const char* Code, const std::string& PathPrefix) const;
		void Clear();
		/** Readable report: one line per fault, errors first, then a count line. */
		std::string ToText(int MaxLines = 40) const;
	};

	// ---- enums of the file ------------------------------------------------------------------------------------------------------

	enum class StructureKind : uint8_t { None, Bridge, Tunnel, Viaduct, River, Ford };
	enum class JunctionKind : uint8_t { T, X, Y, N, Roundabout, Merge, Joint, DeadEnd };
	enum class ControlKind : uint8_t { Priority, GiveWay, Stop, Signal, None };
	enum class ConnectorKind : uint8_t { Straight, Left, Right, UTurn, Merge, Diverge };
	enum class ConflictKind : uint8_t { Cross, Merge, Diverge };
	enum class PlaceKind : uint8_t { Passing, BusStop, BusBay, Toll, Gate, Fuel, TurnArea, SpeedBump, Crossing, Checkpoint, Parking };
	enum class PlaceSide : uint8_t { Left, Right, Both };
	/** What lies beyond the verge of a road (values of the bl / br arrays). */
	enum class Beyond : uint8_t { Open = 0, Wall = 1, Rock = 2, Drop = 3 };

	bool ParseStructure(std::string_view Text, StructureKind& Out);
	bool ParseJunctionKind(std::string_view Text, JunctionKind& Out);
	bool ParseControl(std::string_view Text, ControlKind& Out);
	bool ParseConnectorKind(std::string_view Text, ConnectorKind& Out);
	bool ParseConflictKind(std::string_view Text, ConflictKind& Out);
	bool ParsePlaceKind(std::string_view Text, PlaceKind& Out);
	bool ParsePlaceSide(std::string_view Text, PlaceSide& Out);
	const char* ToString(StructureKind K);
	const char* ToString(JunctionKind K);
	const char* ToString(ControlKind K);
	const char* ToString(ConnectorKind K);
	const char* ToString(ConflictKind K);
	const char* ToString(PlaceKind K);
	const char* ToString(PlaceSide K);

	// ---- the graph --------------------------------------------------------------------------------------------------------------

	struct GraphRoad
	{
		int Uid = 0;
		std::string Key, Ref, Name;
		int Cls = 0; // 0 NH, 1 SH, 2 MDR, 3 ODR, 4 VIL, 5 TRK
		double Width = 0.0;
		StructureKind Structure = StructureKind::None;
		bool bDual = false;
		bool bRoundabout = false;
		int OneWay = 0; // 0 two-way, 1 only increasing s, -1 only decreasing s
		int LanesFwd = 1;
		int LanesBwd = 1;
		double SpeedKmh = 0.0;
		int FromJ = -1;
		int ToJ = -1;
		int Comp = -1;

		// one entry per station
		std::vector<double> S, X, Y, Z, Hdg, Curv, Grade, Hw, El, Er, Vl, Vr, Dl, Dr, Sf, Sb;
		std::vector<uint8_t> Bl, Br; // Beyond values

		int N() const { return static_cast<int>(S.size()); }
		double Length() const { return S.empty() ? 0.0 : S.back(); }
		int LaneCount() const { return LanesFwd + LanesBwd; }
		/** Lane width at a station: the through carriageway shared by all lanes. */
		double LaneWidthAt(int Station) const;
		/** Lateral offset d (left positive) of the centre of a lane at a station. bForward: lanes of increasing s, lane 0 next to the left edge of that direction. */
		double LaneCenterD(int Station, bool bForward, int Lane) const;
		/** World position of a point at a station with lateral offset d (left positive). */
		Vec2 PointAt(int Station, double D) const;
	};

	struct GraphArm
	{
		int Road = -1;
		int End = 0; // 0 start of the road, 1 end of the road
		double Width = 0.0;
		int Rank = 0;
		ControlKind Control = ControlKind::Priority;
		double Hdg = 0.0; // heading of the direction INTO the junction
	};

	struct GraphJunction
	{
		double X = 0.0, Y = 0.0, Z = 0.0, R = 0.0;
		JunctionKind Kind = JunctionKind::T;
		ControlKind Control = ControlKind::Priority;
		int Signal = -1;
		std::vector<Vec2> Outline;
		std::vector<GraphArm> Arms;
	};

	struct GraphConflict
	{
		int Other = -1;
		double S = 0.0;  // arc length on this connector
		double So = 0.0; // arc length on the other
		ConflictKind Kind = ConflictKind::Cross;
	};

	struct GraphConnector
	{
		int J = -1;
		int FromRoad = -1, FromEnd = 0, FromLane = 0;
		int ToRoad = -1, ToEnd = 0, ToLane = 0;
		ConnectorKind Kind = ConnectorKind::Straight;
		double Bez[12] = {};
		double Len = 0.0;
		double VmaxKmh = 0.0;
		int Rank = 0;
		std::vector<GraphConflict> Conflicts;

		Vec3 BezierPoint(double T) const;
	};

	struct GraphPlace
	{
		PlaceKind Kind = PlaceKind::Passing;
		int Road = -1;
		double S = 0.0, Len = 0.0;
		PlaceSide Side = PlaceSide::Both;
		double Width = 0.0;
		double X = 0.0, Y = 0.0, Z = 0.0;
	};

	struct GraphPhase
	{
		double Start = 0.0, Green = 0.0, Amber = 0.0;
		std::vector<int> Connectors;
	};

	struct GraphSignal
	{
		int Junction = -1;
		double Cycle = 0.0;
		std::vector<GraphPhase> Phases;
	};

	struct GraphComponent
	{
		std::vector<int> Roads;
		double Length = 0.0;
		bool bSpawn = false;
	};

	struct RoadGraph
	{
		int Version = 0;
		std::string Region, Run, DriveSide, Hash;
		std::vector<GraphRoad> Roads;
		std::vector<GraphJunction> Junctions;
		std::vector<GraphConnector> Connectors;
		std::vector<GraphPlace> Places;
		std::vector<GraphSignal> Signals;
		std::vector<GraphComponent> Components;

		void Clear();
		bool bDriveOnLeft() const { return DriveSide != "right"; }
		/** Index of the arm of a junction that belongs to this road end, or -1. */
		int FindArm(int Junction, int Road, int End) const;
	};

	// ---- loading and writing ------------------------------------------------------------------------------------------------------

	struct LoadOptions
	{
		bool bVerifyHash = true;
		/** Check that connector ends lie on the lane centres of the roads they join (tolerance below); a mismatch is a warning. */
		bool bCheckConnectorEnds = true;
		double ConnectorEndTolerance = 1.5;
	};

	/**
	 * Reads road_graph.json text. Returns true when there is no error-level fault; the graph is then complete. With any error the
	 * graph is left empty. Never throws, never crashes on bad input; warnings and infos are kept in the fault list.
	 */
	HTSTRAFFICCORE_API bool LoadRoadGraph(std::string_view Text, RoadGraph& Out, FaultList& Faults, const LoadOptions& Options = LoadOptions());

	/** Writes the graph as road_graph.json text (stable key order and number format), including the hash. */
	HTSTRAFFICCORE_API std::string WriteRoadGraph(const RoadGraph& Graph, bool bPretty = false);

	/** FNV-1a 64 of the text with the 16 digits of the "hash" value replaced by zeros; false when the key is not found near the top. */
	bool ComputeGraphTextHash(std::string_view Text, uint64_t& OutHash, size_t* OutValueOffset = nullptr);
}
