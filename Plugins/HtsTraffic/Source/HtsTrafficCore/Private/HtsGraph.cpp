#include "HtsGraph.h"

#include <cstdio>

namespace Hts
{
	// ---- faults ---------------------------------------------------------------------------------------------------------------

	void FaultList::Add(FaultSeverity Severity, const char* Code, const std::string& Path, const std::string& Message)
	{
		int* Counter = &InfoCount;
		if (Severity == FaultSeverity::Warning) Counter = &WarningCount;
		else if (Severity == FaultSeverity::Error) Counter = &ErrorCount;
		const int Stored = (*Counter)++;
		if (Stored >= MaxPerSeverity) return;
		Fault F;
		F.Severity = Severity;
		F.Code = Code;
		F.Path = Path;
		F.Message = Message;
		Items.push_back(std::move(F));
	}

	bool FaultList::Has(const char* Code) const
	{
		for (const Fault& F : Items)
			if (F.Code == Code) return true;
		return false;
	}

	bool FaultList::HasAtPath(const char* Code, const std::string& PathPrefix) const
	{
		for (const Fault& F : Items)
			if (F.Code == Code && F.Path.compare(0, PathPrefix.size(), PathPrefix) == 0) return true;
		return false;
	}

	void FaultList::Clear()
	{
		Items.clear();
		InfoCount = WarningCount = ErrorCount = 0;
	}

	std::string FaultList::ToText(int MaxLines) const
	{
		std::string Out;
		int Lines = 0;
		const FaultSeverity Order[3] = { FaultSeverity::Error, FaultSeverity::Warning, FaultSeverity::Info };
		const char* Names[3] = { "ERROR  ", "warning", "info   " };
		for (int Pass = 0; Pass < 3; ++Pass)
		{
			for (const Fault& F : Items)
			{
				if (F.Severity != Order[Pass]) continue;
				if (Lines >= MaxLines) break;
				Out += Names[Pass];
				Out += " [" + F.Code + "] ";
				if (!F.Path.empty()) Out += F.Path + ": ";
				Out += F.Message + "\n";
				++Lines;
			}
		}
		Out += std::to_string(ErrorCount) + " errors, " + std::to_string(WarningCount) + " warnings, " + std::to_string(InfoCount) + " infos";
		const int Stored = static_cast<int>(Items.size());
		if (Stored < ErrorCount + WarningCount + InfoCount || Lines < Stored) Out += " (the list is shortened)";
		Out += "\n";
		return Out;
	}

	// ---- enums ----------------------------------------------------------------------------------------------------------------

	namespace
	{
		template <class E, size_t N>
		bool ParseEnum(std::string_view Text, const char* const (&Names)[N], E& Out)
		{
			for (size_t I = 0; I < N; ++I)
				if (Text == Names[I])
				{
					Out = static_cast<E>(I);
					return true;
				}
			return false;
		}

		template <class E, size_t N>
		const char* EnumName(E K, const char* const (&Names)[N])
		{
			const size_t I = static_cast<size_t>(K);
			return I < N ? Names[I] : "?";
		}

		const char* const StructureNames[] = { "none", "bridge", "tunnel", "viaduct", "river", "ford" };
		const char* const JunctionNames[] = { "T", "X", "Y", "N", "roundabout", "merge", "joint", "deadend" };
		const char* const ControlNames[] = { "priority", "giveway", "stop", "signal", "none" };
		const char* const ConnectorNames[] = { "straight", "left", "right", "uturn", "merge", "diverge" };
		const char* const ConflictNames[] = { "cross", "merge", "diverge" };
		const char* const PlaceNames[] = { "passing", "busstop", "busbay", "toll", "gate", "fuel", "turnarea", "speedbump", "crossing", "checkpoint", "parking" };
		const char* const SideNames[] = { "L", "R", "B" };
	}

	bool ParseStructure(std::string_view Text, StructureKind& Out) { return ParseEnum(Text, StructureNames, Out); }
	bool ParseJunctionKind(std::string_view Text, JunctionKind& Out) { return ParseEnum(Text, JunctionNames, Out); }
	bool ParseControl(std::string_view Text, ControlKind& Out) { return ParseEnum(Text, ControlNames, Out); }
	bool ParseConnectorKind(std::string_view Text, ConnectorKind& Out) { return ParseEnum(Text, ConnectorNames, Out); }
	bool ParseConflictKind(std::string_view Text, ConflictKind& Out) { return ParseEnum(Text, ConflictNames, Out); }
	bool ParsePlaceKind(std::string_view Text, PlaceKind& Out) { return ParseEnum(Text, PlaceNames, Out); }
	bool ParsePlaceSide(std::string_view Text, PlaceSide& Out) { return ParseEnum(Text, SideNames, Out); }
	const char* ToString(StructureKind K) { return EnumName(K, StructureNames); }
	const char* ToString(JunctionKind K) { return EnumName(K, JunctionNames); }
	const char* ToString(ControlKind K) { return EnumName(K, ControlNames); }
	const char* ToString(ConnectorKind K) { return EnumName(K, ConnectorNames); }
	const char* ToString(ConflictKind K) { return EnumName(K, ConflictNames); }
	const char* ToString(PlaceKind K) { return EnumName(K, PlaceNames); }
	const char* ToString(PlaceSide K) { return EnumName(K, SideNames); }

	// ---- model helpers ----------------------------------------------------------------------------------------------------------

	double GraphRoad::LaneWidthAt(int Station) const
	{
		if (Station < 0 || Station >= static_cast<int>(Hw.size()) || LaneCount() <= 0) return 0.0;
		return 2.0 * Hw[static_cast<size_t>(Station)] / static_cast<double>(LaneCount());
	}

	double GraphRoad::LaneCenterD(int Station, bool bForward, int Lane) const
	{
		if (Station < 0 || Station >= static_cast<int>(Hw.size())) return 0.0;
		const double Lw = LaneWidthAt(Station);
		const double H = Hw[static_cast<size_t>(Station)];
		return bForward ? H - (static_cast<double>(Lane) + 0.5) * Lw : -H + (static_cast<double>(Lane) + 0.5) * Lw;
	}

	Vec2 GraphRoad::PointAt(int Station, double D) const
	{
		if (Station < 0 || Station >= N()) return Vec2();
		const size_t I = static_cast<size_t>(Station);
		const Vec2 Dir = DirOfHeading(Hdg[I]);
		return Vec2(X[I], Y[I]) + Dir.Left() * D;
	}

	Vec3 GraphConnector::BezierPoint(double T) const
	{
		const double U = 1.0 - T;
		const double B0 = U * U * U, B1 = 3.0 * U * U * T, B2 = 3.0 * U * T * T, B3 = T * T * T;
		return Vec3(B0 * Bez[0] + B1 * Bez[3] + B2 * Bez[6] + B3 * Bez[9],
			B0 * Bez[1] + B1 * Bez[4] + B2 * Bez[7] + B3 * Bez[10],
			B0 * Bez[2] + B1 * Bez[5] + B2 * Bez[8] + B3 * Bez[11]);
	}

	void RoadGraph::Clear()
	{
		Version = 0;
		Region.clear();
		Run.clear();
		DriveSide.clear();
		Hash.clear();
		Roads.clear();
		Junctions.clear();
		Connectors.clear();
		Places.clear();
		Signals.clear();
		Components.clear();
	}

	int RoadGraph::FindArm(int Junction, int Road, int End) const
	{
		if (Junction < 0 || Junction >= static_cast<int>(Junctions.size())) return -1;
		const std::vector<GraphArm>& Arms = Junctions[static_cast<size_t>(Junction)].Arms;
		for (size_t I = 0; I < Arms.size(); ++I)
			if (Arms[I].Road == Road && Arms[I].End == End) return static_cast<int>(I);
		return -1;
	}
}
