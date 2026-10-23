#pragma once

// The lane graph of a run (road_graph.json of the road graph stage) as far as the signs need it: which road is which, the junctions with their arms and the movements (connectors) between two arms with their kind.
// The file is read line by line (one road / junction / connector per line, 185 MB on the whole map), not as a document. Plain C++ (no engine types).

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace HtsSigns
{
	class RoadGraphIndex
	{
	public:
		enum Kind : uint32_t { Straight = 1, Left = 2, Right = 4, UTurn = 8, Diverge = 16, Merge = 32 };

		bool Load(const std::string& File, std::string& Error);

		/** Graph index of the road with this uid, -1 when the graph has no such road. */
		int RoadOfUid(int64_t Uid) const { const auto It = Roads.find(Uid); return It == Roads.end() ? -1 : It->second; }

		/** The junction within 3 m of (X, Y) that has the arm (Road, End); -1 when there is none. */
		int FindJunction(double X, double Y, int Road, int End) const;

		/** Bit mask of the kinds of the connectors that go from arm (FromRoad, FromEnd) to arm (ToRoad, ToEnd) of junction J (0: none). */
		uint32_t Movements(int J, int FromRoad, int FromEnd, int ToRoad, int ToEnd) const;

		size_t JunctionCount() const { return J.size(); }
		size_t ConnectorCount() const { return NConnectors; }

	private:
		struct Jn { double X = 0, Y = 0; std::vector<std::array<int, 2>> Arms; };
		std::unordered_map<int64_t, int> Roads;
		std::vector<Jn> J;
		std::unordered_map<int64_t, std::vector<int>> Cells;
		std::unordered_map<uint64_t, uint32_t> Moves;
		size_t NConnectors = 0;
	};
}
