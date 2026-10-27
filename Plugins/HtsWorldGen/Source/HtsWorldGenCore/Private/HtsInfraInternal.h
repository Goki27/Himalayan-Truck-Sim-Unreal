#pragma once

// Internals of the infrastructure stage (HtsInfra*.cpp), shared with Tests/InfraCore. Plain C++ (no engine types).
// Frames: KIT frame = the Blender frame of the kit scripts (travel +x, LEFT of the driver +y, z up, Blender yaw counter-clockwise seen from above). WORLD = game metres, x east, y south, z up, Unreal yaw in degrees.
// A kit piece imported through the FBX has Unreal y = -Blender y, so a kit instance (x, y, z, yaw, sx, sy) of a plaza at P with heading psi (= atan2(dy, dx) of the travel direction in game axes) lands at
//   world = P + R(psi) * (x, -y), yaw_world = psi - yaw, scale (sx, sy, 1)       (Mirror: y -> -y, yaw -> -yaw, sy -> -sy first)

#include "HtsInfra.h"
#include "HtsSignsInput.h"
#include "HtsSignsJson.h"
#include "HtsSignsNet.h"

#include <array>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace HtsInfra
{
	using HtsSigns::JValue;

	struct Inst { std::string Piece; double X = 0, Y = 0, Z = 0, Yaw = 0, Sx = 1, Sy = 1, Sz = 1; };

	struct PieceInfo
	{
		std::array<double, 6> Bbox{};         // x0 x1 y0 y1 z0 z1 in the kit frame
		std::array<double, 3> Size{};
		int Tris = 0, Cols = 0;
		std::string Group, Glass;              // Glass: the companion mesh with the glass faces of the piece (Nanite draws no translucency): placed with the same transform
	};

	/** A kit: the layout numbers and the pieces of <kit>_manifest.json (written by the Blender script: the single source of the dimensions). */
	struct Kit
	{
		std::string Name;
		std::map<std::string, double> L;
		std::map<std::string, std::vector<double>> LV;
		std::map<std::string, PieceInfo> Pieces;
		bool Load(const std::string& Dir, const std::string& ManifestFile, const std::vector<std::string>& RequiredNumbers, std::string& Error);
		double N(const char* Key) const { const auto It = L.find(Key); return It == L.end() ? 0.0 : It->second; }
		const std::vector<double>& V(const char* Key) const { static const std::vector<double> None; const auto It = LV.find(Key); return It == LV.end() ? None : It->second; }
		const PieceInfo* Find(const std::string& Piece) const { const auto It = Pieces.find(Piece); return It == Pieces.end() ? nullptr : &It->second; }
	};

	struct Foot { double X0 = 0, X1 = 0, Y0 = 0, Y1 = 0; };

	/** The kit-frame recipe of a plaza of N booth lanes (Tools/blender/make_toll_kit.py assemble()): road_half = half width of the road (for the funnel), Doubles = islands with a double booth. */
	std::vector<Inst> AssembleToll(const Kit& K, int N, double RoadHalf, const std::set<int>& Doubles, bool Extras, double FunnelM = -1.0);
	/** The kit-frame recipe of a station (make_station_kit.py assemble()): kind halt / medium / terminus, Bays 0 = the default; Foot gets the footprint. */
	std::vector<Inst> AssembleStation(const Kit& K, const std::string& Kind, int Bays, Foot* F);
	/** Lane count of a plaza for a road of this width: round(width / MinLaneM) clamped to [2, MaxLanes]. */
	int LanesForWidth(double Width, double MinLaneM, int MaxLanes);
	/** Lane type of lane k of n (ETC at both outer lanes, Cash in the middle lane when n >= 3, All otherwise). */
	std::string LaneType(int K, int N);

	struct Frame { double X = 0, Y = 0, Z = 0, PsiDeg = 0; bool Mirror = false; };
	struct Row { double X, Y, Z, Yaw, Sx, Sy, Sz; };
	Row ToWorld(const Inst& I, const Frame& F);
	/** World position of a kit-frame point. */
	void KitToWorld(const Frame& F, double Xk, double Yk, double& Xw, double& Yw);

	// ---- the plaza and the station as planned
	struct LanePath { int Id = 0; int Dir = 1; std::string Type; std::vector<std::array<double, 3>> Pts; double StopX = 0; double SpeedKmh = 20.0; };

	struct TollPlaza
	{
		std::string Id;
		std::vector<long long> NodeIds;
		std::string Name;
		double X = 0, Y = 0, Z = 0, PsiDeg = 0;     // reference point (centre of the booths), heading of the +x direction
		long long RoadUid = -1; std::string Ref; int Cls = 0;
		double RoadWidth = 0;
		int Lanes = 0;
		std::set<int> Doubles;
		double NodeDist = 0;                         // distance of the plaza from the OSM node
		double Earthwork = 0, GradePct = 0, BendDeg = 0;
		double Width = 0;                            // total width of the plaza (lanes + islands)
		double FunnelM = 0;                          // length of the paved funnel on each side of the aprons
		std::vector<Inst> Recipe;                    // kit frame
		std::vector<LanePath> LanePaths;
	};

	struct Station
	{
		std::string Id, Name, NameHi, Kind;
		long long NodeId = 0;
		double X = 0, Y = 0, Z = 0, PsiDeg = 0;
		bool Mirror = false;
		int Bays = 0;
		double NodeDist = 0, Earthwork = 0, MaxStep = 0;
		bool RailDirection = false;                  // the direction came from a rail line (else: along the nearest road)
		Foot Fp, Solid;                              // the footprint of the recipe, and its solid part (platforms, buildings: no road, house or step in it)
		std::vector<Inst> Recipe;
	};

	struct Unplaced { std::string Kind, Id, Name; double X = 0, Y = 0; std::string Reason; };

	/** House centres in a hash of 64 m cells. */
	struct HouseGrid
	{
		std::vector<std::array<double, 2>> P;
		std::map<long long, std::vector<int>> Cells;
		void Build();
		/** True when a house centre lies within M metres of the oriented rectangle (centre, heading, kit-frame bounds) of the frame. */
		bool NearRect(double Cx, double Cy, double PsiDeg, double X0, double X1, double Y0, double Y1, double M) const;
	};

	/** Everything a run knows (the stage and the audit share it). */
	struct World
	{
		HtsSigns::Net Net;
		HtsSigns::Ground Ground;
		HtsSigns::Water Water;
		HouseGrid Houses;
		HtsSigns::Region Region;
		bool HaveRivers = false;
	};

	bool LoadWorld(const Options& O, World& W, std::string& Error, const LogFn& Log);

	// ---- toll nodes
	struct TollNode { long long Id = 0; double X = 0, Y = 0; std::string Name; };
	struct TollSite { std::string Id; std::vector<long long> Ids; double X = 0, Y = 0; std::string Name; };
	/** The toll nodes of an OSM controls.json inside the landscape (game coordinates); Outside / Invalid count the others. */
	bool ReadTollNodes(const std::string& ControlsFile, const HtsSigns::Region& Rg, std::vector<TollNode>& Out, int& Outside, int& Invalid, std::string& Error);
	/** Single-link clusters of nodes closer than ClusterM (sorted by node id: the same input gives the same sites). */
	std::vector<TollSite> ClusterTolls(std::vector<TollNode> Nodes, double ClusterM);
	/** Plans one plaza for a site; false with a reason (the counts of why candidates failed) when there is no place. */
	bool PlanToll(const World& W, const Kit& K, const Options& O, const TollSite& S, TollPlaza& Out, std::string& Reason);

	// ---- stations
	struct StationNode { long long Id = 0; double X = 0, Y = 0; std::string Name, NameHi, Tag; };
	struct RailLine { std::vector<std::array<double, 2>> P; };
	struct StationRules { std::map<std::string, std::string> Kind; std::set<std::string> Skip; };
	bool ReadStations(const std::string& PoisFile, const HtsSigns::Region& Rg, std::vector<StationNode>& Out, int& Outside, std::string& Error);
	bool ReadRails(const std::string& RailFile, const HtsSigns::Region& Rg, std::vector<RailLine>& Out, std::string& Error);
	std::string StationKind(const StationNode& S, const StationRules& R);
	bool PlanStation(const World& W, const Kit& K, const Options& O, const std::vector<RailLine>& Rails, const StationNode& S, const std::string& Kind, Station& Out, std::string& Reason);

	// ---- geometry helpers used by the placers and the audit
	/** Smallest distance from (X, Y) to the edge of any road except ExcludeRoad (index into Net.Roads, -1: none) incl. shoulder, junction pads as discs. 1e9 when nothing is near. */
	double OtherRoadClearance(const HtsSigns::Net& N, double X, double Y, int ExcludeRoad);
	/** Same for a set of points: the smallest value. */
	double OtherRoadClearance(const HtsSigns::Net& N, const std::vector<std::array<double, 2>>& Pts, int ExcludeRoad);
	/** A polyline of 2 m samples with arc length, for the corridor of a plaza: the road and the roads that continue it. */
	struct Poly
	{
		std::vector<double> U, X, Y, Z;
		std::vector<char> Struct;
		std::vector<int> Road;                       // index into Net.Roads of every sample (-1: unknown)
		double Len() const { return U.empty() ? 0.0 : U.back(); }
		void At(double S, double& Px, double& Py, double& Pz, double& Tx, double& Ty) const;
		/** Arc length of the sample nearest to (X, Y) and its distance. */
		bool Nearest(double X, double Y, double& Arc, double& Dist) const;
	};
	struct RoadChain { Poly P; std::set<int> Roads, Junc; double U0 = 0; };
	/** The road plus the roads that continue it straight on (the walk of the sign stage), MaxLen m each way from the arc Arc of RoadIdx; U0 = the arc of that point on the chain. The roads and the 2-arm junctions of the chain are the "own road" of the clearance tests. */
	bool BuildRoadChain(const HtsSigns::Net& N, int RoadIdx, double Arc, double MaxLen, RoadChain& Out);
	double OtherRoadClearance(const HtsSigns::Net& N, double X, double Y, const RoadChain& Own);
	double OtherRoadClearance(const HtsSigns::Net& N, const std::vector<std::array<double, 2>>& Pts, const RoadChain& Own);
	/** Nearest point of a road polyline: arc length (m), distance, and the polyline point index. */
	bool NearestOnRoad(const HtsSigns::Road& R, double X, double Y, double& Arc, double& Dist);
	/** Position, unit tangent and z of a road at the arc length S (clamped). */
	void RoadAt(const HtsSigns::Road& R, double S, double& X, double& Y, double& Z, double& Tx, double& Ty);
	/** Points of a rectangle in the frame (centre, heading, half sizes) on a grid of Step m (corners, edges and interior). */
	std::vector<std::array<double, 2>> RectGrid(double Cx, double Cy, double PsiDeg, double X0, double X1, double Y0, double Y1, double Step);
}
