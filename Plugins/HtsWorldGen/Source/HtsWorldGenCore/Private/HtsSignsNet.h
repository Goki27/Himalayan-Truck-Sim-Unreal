#pragma once

// The road network, the carved ground, rivers / lakes, road chains and the verge search of the sign stage: the C++ port of Tools/roads/signlib.py (the Python stays the reference).
// Coordinates: game metres, x east, y south, z up (= Unreal axes / 100); one game metre = 19 real metres. Plain C++ (no engine types): the same files build in the plugin and in Tests/SignsCore.

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace HtsSigns
{
	// ---- placement rules (signlib.py header)
	constexpr double POST_SINK = 1.6;
	constexpr double POST_INSET = 0.55;
	constexpr double CLEAR_EDGE = 3.0;
	constexpr double CLEAR_MARGIN = 0.03;
	constexpr double DIR_RANGE_LO = 80.0, DIR_RANGE_HI = 150.0, DIR_PREF = 100.0, DIR_RANGE2_LO = 55.0, DIR_RANGE2_HI = 230.0;
	constexpr double ROUTE_RANGE_LO = 45.0, ROUTE_RANGE_HI = 100.0, ROUTE_PREF = 60.0, ROUTE_RANGE2_LO = 35.0, ROUTE_RANGE2_HI = 160.0;
	constexpr double MIN_SIGN_SPACING = 28.0;
	constexpr double WATER_CLEAR = 1.5;
	constexpr double MIN_LINE_KM = 1.5;
	constexpr double DIR_SPACING = 140.0;
	constexpr int DIR_CELL_MAX = 4;
	constexpr double DETOUR_CAP = 2.6;
	constexpr double FOOT_DIFF_MAX = 1.3;
	constexpr double VERGE_ABOVE = 1.0;
	constexpr double VERGE_BELOW = 1.6;
	constexpr double FOOT_CLEAR = 1.3;
	constexpr double MAX_TOE_DEG = 14.0;
	constexpr int LS_N = 8129;
	constexpr double LS_CORNER = -8128.0;
	constexpr double LS_QUAD = 2.0;

	/** Paved shoulder per road class (Tools/roads/roadspec.py): 0 NH, 1 SH, 2 MDR, 3 ODR, 4 VIL, 5 TRK. */
	double Shoulder(int Cls);

	/** Python's float floor division x // y (what the index cells of the reference use). */
	double FloorDiv(double X, double Y);

	/** np.interp: piecewise linear interpolation of F over the ascending D (clamped at both ends). */
	double Interp(double X, const std::vector<double>& D, const std::vector<double>& F);

	struct Pt3 { double X = 0, Y = 0, Z = 0; };

	struct Road
	{
		int64_t Uid = -1;
		int Cls = 0;
		double Width = 0.0;
		bool Struct = false;                  // bridge or tunnel
		std::string Ref;                      // "NH 109K", empty = none
		std::string Name;
		std::vector<Pt3> P;
		std::vector<double> Cum;              // distance along the road at every point
		std::vector<std::array<double, 6>> Apex;   // widened hairpin apexes: centre x, y, z, outer radius, direction x, y (the plugin's FHtsApex, D-HP1)
		double Len = 0.0;
	};

	/** Metres the surface of road R grows beyond the half width Half at (X, Y, Z): a widened hairpin apex. The same rule as FHtsApex::ExtraAt (HtsRoadNetwork.cpp), kept in plain C++ for the standalone build; without the fade at the road ends (FHtsRoad::ApexEndFade), so a sign keeps clear of a little more. */
	double ApexExtra(const Road& R, double X, double Y, double Z, double Half);

	struct Arm { int64_t Uid = -1; int Idx = -1; int Side = 0; };       // Idx: index of the road in Net::Roads

	struct Junction
	{
		double X = 0, Y = 0, Z = 0, R = 0, CoreR = 0;
		std::vector<Arm> Arms;
	};

	struct Edge { int To; double L; };

	class Net
	{
	public:
		std::vector<Road> Roads;
		std::unordered_map<int64_t, int> Index;               // uid -> index in Roads
		std::vector<Junction> J;
		std::vector<std::array<int, 2>> NodeOf;               // per road and side: junction index, or a free-end node number >= J.size()
		int NN = 0;                                           // nodes: junctions first, then the free road ends
		std::vector<std::pair<int, int>> Free;                // (road, side) of every free end, in node order
		std::vector<std::vector<Edge>> Adj;
		int NVirt = 0;                                        // free ends bridged for routing
		int Clamped = 0;                                      // widths and pad radii that were out of range when the file was read (set to the nearest allowed value)
		static constexpr double MAX_ROAD_WIDTH = 100.0, MAX_PAD_RADIUS = 300.0, MAX_COORD = 1.0e5;

		// segments of all roads, then one disc per junction (A = B = centre)
		std::vector<double> Ax, Ay, Bx, By, Hh;
		std::vector<int> Su;                                  // road index, or -1 - junction index for a disc
		std::vector<int> FirstSeg;                            // per road: index of its first segment, -1 when it has none
		std::unordered_map<int64_t, std::vector<int>> Cells;  // 64 m cells -> segment indices (ascending)
		static constexpr double Cell = 64.0;

		/** Reads net_prepared.json (roads + junctions). Refs come from the file ("ref": "NH109K"); the rest from the caller (OSM matcher) and InheritRefs(). */
		bool Load(const std::string& File, std::string& Error);
		/** The same from the text of the file (Text is consumed; File only names it in errors). */
		bool LoadText(std::string& Text, const std::string& File, std::string& Error);

		void ArmDir(int RoadIdx, int Side, double& Dx, double& Dy, double Dist = 30.0) const;
		int InheritRefs(int& MissBefore);
		void BuildIndex();
		void BridgeGaps(double MaxGap, int MaxCls);

		/** Shortest distances from the seed nodes over roads and virtual bridges; nodes beyond Limit stay at infinity (Limit < 0: none). */
		std::vector<double> Dijkstra(const std::vector<std::pair<int, double>>& Seeds, double Limit = -1.0) const;

		/** True when some point is closer than Threshold to the EDGE of a road (centre-line distance minus half width incl. shoulder; junction pads are discs). */
		bool ClearanceBelow(const std::vector<std::array<double, 2>>& Pts, double Threshold) const;

		static int64_t CellKey(int Gx, int Gy) { return (static_cast<int64_t>(Gx) << 32) ^ static_cast<int64_t>(static_cast<uint32_t>(Gy)); }
		const std::vector<int>* CellAt(int Gx, int Gy) const;
		int RoadOfUid(int64_t Uid) const { const auto It = Index.find(Uid); return It == Index.end() ? -1 : It->second; }
	};

	/** The carved ground: 8129 x 8129 uint16, 2 m apart, vertex (0, 0) at x = y = -8128; z = 400 + (v - 32768) * 160 / 12800. */
	class Ground
	{
	public:
		bool Load(const std::string& File, std::string& Error);
		double At(double X, double Y) const;
		/** A ground given as a function (the self-test bench, no 130 MB file): At() asks it. */
		void SetFunction(std::function<double(double, double)> F) { Func = std::move(F); }
	private:
		std::vector<uint16_t> Z;
		std::function<double(double, double)> Func;
	};

	/** Rivers (polylines with a width) and lakes (polygons) of the region: nothing stands in the water. */
	class Water
	{
	public:
		bool Load(const std::string& RiversFile, const std::string& LakesFile, std::string& Error);   // an empty name means none
		/** True when some point is closer than Threshold to a river EDGE (centre-line distance minus half the width); negative distance = in the river. */
		bool RiverClearanceBelow(const std::vector<std::array<double, 2>>& Pts, double Threshold) const;
		/** The smallest such distance itself (1e9: no river near). */
		double RiverClearance(const std::vector<std::array<double, 2>>& Pts) const;
		bool InLake(const std::vector<std::array<double, 2>>& Pts) const;
		size_t RiverSegments() const { return Ax.size(); }
		size_t LakeCount() const { return Lakes.size(); }
	private:
		struct Lake { double X0, X1, Y0, Y1; std::vector<std::array<double, 2>> Poly; };
		std::vector<double> Ax, Ay, Bx, By, Hh;
		std::unordered_map<int64_t, std::vector<int>> Cells;
		static constexpr double Cell = 128.0;
		std::vector<Lake> Lakes;
	};

	// ---------------------------------------------------------------- chains
	struct Piece
	{
		int Road = -1;
		int64_t Uid = -1;                     // uid of that road
		std::vector<Pt3> P;                   // oriented along the walk
		bool Struct = false;
		int Cls = 0;
		double Half = 0.0;
	};

	/** Walks away along road RoadIdx, leaving its end `Side` (or from mid-road when StartArc >= 0), through the road ends that continue straight on, for MaxLen m. */
	std::vector<Piece> Walk(const Net& N, int RoadIdx, int Side, double MaxLen, double StartArc = -1.0);

	struct Chain
	{
		std::vector<Pt3> P;
		std::vector<double> U;                // distance along the chain
		std::vector<char> Struct;
		std::vector<double> Half;
		std::vector<std::array<double, 2>> T; // unit tangent
		std::vector<int64_t> Uid;             // road uid of every sample (-1: the junction centre put in front)
		std::vector<int> Cls;                 // road class of every sample
	};

	/** The pieces as one resampled (2 m) polyline in travel order; ExtraFirst: a point put in front (the junction centre). */
	Chain MakeChain(const std::vector<Piece>& Pieces, const Pt3* ExtraFirst);
	Chain ReverseChain(const Chain& C);

	/** One sign spot found by the verge search. */
	struct Spot
	{
		double X = 0, Y = 0, Z = 0;
		double Fx = 0, Fy = 0;                // direction the face points to
		double YawDeg = 0, L = 0, AngDeg = 0, Zr = 0;
		double S = 0;                         // distance from the reference station
		int I = 0;                            // chain sample
	};

	/** Failure counts in the order the reasons first appeared (the reference prints them in that order and takes the first of the largest as the reason of a failed search). */
	struct FailCounter
	{
		std::vector<std::pair<std::string, long long>> Items;
		void Add(const std::string& Reason, long long N = 1) { for (auto& It : Items) if (It.first == Reason) { It.second += N; return; } Items.emplace_back(Reason, N); }
		long long Get(const std::string& Reason) const { for (const auto& It : Items) if (It.first == Reason) return It.second; return 0; }
	};

	class Placer
	{
	public:
		Placer(const Net& N, const Ground& G, const Water& W) : Nt(N), Gr(G), Wa(W) {}
		FailCounter Fail;
		std::vector<std::array<double, 2>> Placed;
		bool TooClose(double X, double Y, double D = MIN_SIGN_SPACING) const;
		void Add(double X, double Y);
		bool EvalSpot(const Chain& Ch, int I, double W, double L, int Posts, Spot& Out);
		/** No sign within D metres of the end of a bridge or tunnel (any road of the network, not only the one the chain walks along). 0: off, the rule of the Python reference. */
		void SetMouthClear(double D);
		/** Direction -1: a station before URef (approach), +1: after it. */
		bool Search(const Chain& Ch, double URef, int Direction, double RangeLo, double RangeHi, double Range2Lo, double Range2Hi, double Pref, double W, int Posts, const std::function<bool(const Spot&)>* Accept, Spot& Out);
	private:
		const Net& Nt;
		const Ground& Gr;
		const Water& Wa;
		std::unordered_map<int64_t, std::vector<std::array<double, 2>>> CellP;
		double MouthD = 0.0;
		std::unordered_map<int64_t, std::vector<std::array<double, 2>>> MouthCells;
		bool NearMouth(double X, double Y) const;
	};

	/** The reason that stopped most candidate spots of the search that just failed: the first largest increase of Fail since Before. */
	std::string TopReason(const FailCounter& Now, const FailCounter& Before);

	/** Arrow code of a signed turn angle in degrees (+ right in game axes): U, UL, UR, L, R. */
	const char* ArrowOf(double ThetaDeg);
}
