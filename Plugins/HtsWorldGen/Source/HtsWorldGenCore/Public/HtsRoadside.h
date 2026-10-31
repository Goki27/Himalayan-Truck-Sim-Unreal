#pragma once

// The roadside stage: places the roadside kit (Data/Furniture/RoadsideKit, 121 pieces) along the roads of a lane graph v2 (graph_v2.json of -Task=CorridorBuild): barriers on the valley side,
// km and 200 m stones, warning signs and chevrons at hairpins and curves, delineators, cross-drains with their headwalls and the hill-side drain.
// Region-agnostic: every number comes from a STANDARDS PROFILE (Data/Furniture/RoadsideKit/standards/<id>.json: India IRC / MoRTH, Nepal DoR, ...), chosen per road by country; a rule whose values
// a profile does not source is skipped and reported, never filled with another country's code. Every placed piece carries its rule id and the clause it follows.
// Plain C++ (no engine types), so the same code builds in the plugin and in the standalone test program (Tests/RoadsideCore). Docs/ROADSIDE_PLACEMENT.md describes the rules and files.
// Frame: the grid of the graph (x east, y north, z up, metres). Yaw = direction of the piece's +X axis, degrees counter-clockwise from +x. "Left" = left of the direction of travel.

#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#ifndef HTSWORLDGENCORE_API
#define HTSWORLDGENCORE_API
#endif

namespace HtsRoadside
{
	struct Sample { double S = 0, X = 0, Y = 0, Z = 0, Hw = 0, Curv = 0, Ml = 0, Mr = 0; };      // graph v2 sample; Ml / Mr = mesh edge offsets (left / right in sample order)
	struct EdgeRun { double S0 = 0, S1 = 0; std::string Kind; double Slope = 0; };               // graph v2 edge kind run (open / wall / drop / structure / unknown)
	struct Hairpin { double S = 0, RadiusM = 0, TurnDeg = 0; };

	struct Road
	{
		int64_t Way = 0;
		std::string Highway, Ref;            // OSM highway class and ref ("NH109")
		bool Bridge = false, Tunnel = false, OnRoute = false;
		std::vector<Sample> Smp;
		std::vector<EdgeRun> EdgeL, EdgeR;
		std::vector<Hairpin> Hairpins;
		// the formation beyond the lane limit (road I1): the shoulder, then the band of the hill-side drain / valley-side parapet. Graph v2 shoulder_l / shoulder_r when given,
		// else the profile's class table (ResolveShoulders); < 0 = not resolved, read as 0 (the old layout: everything from the lane limit)
		double ShoulderL = -1.0, ShoulderR = -1.0, BandM = -1.0;
		double MaxSpeedKmh = 0.0;            // OSM maxspeed in km/h (mph converted); 0 = not tagged, or not a number ("signals", "none")
		int64_t SeedKey = -1;                // tile mode: a seed key every tile computes alike (the joined way's first point); -1: the road's index
		double LaneLimit(size_t I, bool bLeft) const;            // min(hw, ml or mr)
		double Shoulder(bool bLeft) const { const double V = bLeft ? ShoulderL : ShoulderR; return V > 0.0 ? V : 0.0; }
		double Band() const { return BandM > 0.0 ? BandM : 0.0; }
	};

	/** A surface nothing may stand on: a junction pad or a deck (polygon in the grid frame). */
	struct Zone { std::vector<double> Xy; std::string Kind; bool Inside(double X, double Y) const; };

	/** One piece of a chain: a road travelled from S0 to S1 (S1 < S0 = against the sample order). */
	struct ChainLeg { int Road = -1; double S0 = 0, S1 = 0; };

	/** A numbered route (a km-stone chain): legs in the order of travel from the starting station, and where its chainage comes from. */
	struct Chain
	{
		std::string Ref, Cls;                // "NH109", "NH" / "SH" / "MDR" / "ODR"
		std::vector<ChainLeg> Legs;
		double StartKm = 0.0;                // chainage at the start of the first leg
		bool Estimated = true;               // false only when StartKm is sourced (a milestone, the notified start point)
		std::string ChainageSource;          // where StartKm comes from (or why it is an estimate)
		std::vector<std::pair<std::string, double>> Places;   // place names with their chainage (km), for the stone faces
		std::string StoneRoute;              // the text on the stones' dome where the photos show another than the ref (NH 109: "87E", the old number); empty: the ref
	};

	/** A standards profile (all numbers + the clause they come from). Missing = not sourced = the rule is off for this profile. */
	struct Profile
	{
		std::string Id, Country, Drive;      // "IN-IRC", "IN", "left"
		std::map<std::string, double> Num;   // "barrier.drop_m" ...
		std::map<std::string, std::vector<double>> Arr;   // "parapet.block_m", tables as flat pairs "delineator.spacing_by_r" = r0, s0, r1, s1 ...
		std::map<std::string, std::string> Clause;        // rule id -> clause text
		std::map<std::string, std::string> Design;        // key -> why it is a design value (risk list)
		std::map<std::string, std::vector<std::string>> Classes;   // rule -> OSM highway classes it is used on (missing: all)
		bool Applies(const std::string& RuleId, const std::string& Highway) const;
		bool Has(const std::string& Key) const { return Num.count(Key) || Arr.count(Key); }
		double N(const std::string& Key) const;           // throws std::out_of_range when missing: callers check Rule() first
		const std::vector<double>& A(const std::string& Key) const;
		bool Rule(const std::string& RuleId, const std::vector<std::string>& Keys, std::string* Missing = nullptr) const;   // every key present
	};
	bool LoadProfile(const std::string& JsonText, Profile& Out, std::string& Error);

	struct KitPiece { double Bbox[6] = { 0, 0, 0, 0, 0, 0 }; bool Overhead = false; };   // x0 x1 y0 y1 z0 z1, piece frame (+X along the road, -Y toward the road, origin on the ground); Overhead: over the lanes by design (a gantry board): no ground footprint
	bool LoadKit(const std::string& JsonText, std::map<std::string, KitPiece>& Out, std::string& Error);

	struct Placement
	{
		std::string Mesh, Rule, Clause, Text;   // Text: the lettering of a stone
		double X = 0, Y = 0, Z = 0, Yaw = 0, Sx = 1, Sy = 1, Sz = 1;
		int Road = -1;
		double S = 0;
		char Side = 'L';                        // relative to the sample order of the road
		bool Estimated = false;
		double ShortM = 0.0;                    // how far the piece stands below its code height (the ground is lower than the buried part reaches)
		double Pitch = 0.0;                     // degrees, the +X end up (long pieces follow the grade)
	};

	struct Skip { std::string Rule, Why; int Road = -1; double S = 0; };

	struct Junction { int64_t Node = 0; double X = 0, Y = 0; std::vector<std::pair<int, double>> Arms; };

	/** G2: a real overhead gantry from a photo of it (Data/Furniture/RoadsideKit/gantries/<id>.json): where the photographer stood (EXIF), the OSM way, which way the photo looks along it
	 *  (forward = the way's node order), how far ahead the gantry stands, its board and post meshes (the board's text is in the mesh: the photo's). X, Y: the camera in the graph's grid. */
	struct GantrySpec
	{
		std::string Id, Source, BoardMesh, PostMesh;
		double Lat = 0, Lon = 0, X = 0, Y = 0, AheadM = 0;
		int64_t Way = 0;
		bool bForward = true;
	};
	/** A gantry file: id, source {photo, licence, ...}, camera {lat, lon, source}, osm_way, travel forward / backward, ahead_m {v, clause or design}, board {mesh}, post {mesh}. False (Error) on a
	 *  missing field or source. */
	bool LoadGantry(const std::string& JsonText, GantrySpec& Out, std::string& Error);   // shared OSM node: (road, s) of every arm

	/** A point of interest from OSM (Overpass JSON, (c) OpenStreetMap contributors, ODbL): bus_stop, village, hamlet, worship. Grid metres. */
	struct Poi { std::string Kind, Name; double X = 0, Y = 0; };

	struct Input
	{
		std::vector<Road> Roads;
		std::vector<Poi> Pois;
		std::vector<Placement> Fixed;                                // pieces another stage placed (G1: the sign stage's boards): every rule gives way to them; never in the output
		std::vector<Junction> Junctions;                             // graph v2's (arms index Roads)
		std::vector<Zone> Zones;
		std::vector<Chain> Chains;
		std::vector<GantrySpec> Gantries;                            // G2: real gantries (their camera X, Y in the grid)
		std::function<double(double, double)> Ground;               // carved ground z (NaN outside)
		std::function<std::string(double, double)> Country;         // ISO country at a point (empty function: Options.DefaultCountry)
		std::map<std::string, Profile> Profiles;                     // by country
		std::map<std::string, KitPiece> Kit;
		double SurfaceSeatM = -1.0;                                  // >= 0: the road surface is the carved ground under the centre line + this (road R5: the graph's z sits above the built surface); < 0: the graph's z
	};

	struct Options
	{
		std::string DefaultCountry = "IN";
		uint32_t Seed = 1;
		double VergeM = 2.2;                 // flat verge beyond the lane limit (the carve's; read from its report)
		std::set<std::string> SkipRules;     // rules left out (road R5: P1-P3, the parapets, W-beam and guard stones, are built by the road generator)
		std::string ParapetPaint;            // P2 blocks: empty = plain stone blocks of the profile's lengths; "BW" = white-black 3 m blocks (IRC:35-2015 cl.14.3.5 object marking; producer, visual review 31 Oct)
		std::string Density = "as_built";   // "as_built": the code's warrants thinned to the photo-observed rates (the profile's asbuilt.* values, strongest warrants first); "code": the code alone
	};

	struct Result
	{
		std::vector<Placement> P;
		std::vector<Skip> Skips;
		std::map<std::string, int> Count;    // per rule
		std::string Error;
	};

	/** Fills the unresolved shoulders and bands of every road from the profile of its country: shoulder.* by highway class (prefix match, as the road generator), formation.band_m. */
	HTSWORLDGENCORE_API void ResolveShoulders(Input& In, const Options& Opt);
	HTSWORLDGENCORE_API bool Place(const Input& In, const Options& Opt, Result& Out);

	struct TileSquare;
	/** One owner per parapet (head's order 31 Oct, visual review task #4): every P2 block of P measured against road's own parapets, W-beam and concrete (the PARAPET / STEEL /
	 *  CONCRETE sections of the road cells in RoadsDir: manifest.json + RoadCell_*.hrc, report.json's offset_m: grid (x, y) = (X + ox, -(Y + oy))); a block whose footprint, grown 1 m
	 *  across the road each side (the same edge), overlaps one of their triangles in plan by more than 1 cm is a fail (Fails, one line each). Rock faces do not count. False (Error) when the folder or a cell file cannot be read. */
	HTSWORLDGENCORE_API bool RoadFurnitureOverlaps(const std::string& RoadsDir, const std::vector<Placement>& P, const std::map<std::string, KitPiece>& Kit, std::vector<std::string>& Fails, std::string& Error);
	/** The independent audit: re-measures placements against the roads, zones and ground. Returns the failed checks (empty = pass). Only: tile mode, the pieces of that square are
	 *  checked, against all of P (a wire's far pole, a plate's post across the edge). */
	HTSWORLDGENCORE_API std::vector<std::string> Audit(const Input& In, const Options& Opt, const std::vector<Placement>& P, const TileSquare* Only = nullptr);

	// The rules one by one (Place calls them; the tests call them on synthetic roads).
	void Barriers(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out);
	void Gantries(const Input& In, const Options& Opt, Result& Out);   // G2, first of all: the other rules give way to its posts (never to its board: it is overhead)
	void BarrierPass(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out, bool bRails, bool bParapets);   // Place: the rails first, the parapets after the culverts and signs
	void KmStones(const Input& In, const Options& Opt, const Chain& C, const Profile& Pr, Result& Out);
	void WarningSigns(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out);
	void MandatorySigns(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out);   // M1 horn + no overtaking, M2 speed limits
	void Chevrons(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out);
	void BusStops(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out);   // B1
	void Shrines(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out);    // R1
	void Humps(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out);      // H1
	void PowerLines(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out); // E1
	void Delineators(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out);
	void Drainage(const Input& In, const Options& Opt, int RoadIdx, const Profile& Pr, Result& Out);

	/** Curves of a road from its curvature: runs where |curv| >= 1 / MaxR, with their smallest radius, turn and the side of the outer edge. */
	struct Curve { double S0 = 0, S1 = 0, MinR = 0, TurnDeg = 0; bool bLeftTurn = true; };
	std::vector<Curve> Curves(const Road& R, double MaxR, double MinTurnDeg);

	// ---------------- files (HtsRoadsideIo.cpp) ----------------

	struct Graph
	{
		std::string Name;                 // graph v2 "name" (the corridor: almora_ranikhet)
		std::vector<Road> Roads;
		std::vector<Junction> Junctions;
		std::vector<std::vector<std::pair<int64_t, double>>> Vertices;   // per road: OSM node id, s
		double Lat0 = 0, Lon0 = 0, K0 = 1;                               // the grid's projection centre
		void ToGrid(double Lat, double Lon, double& X, double& Y) const;
	};
	/** graph_v2.json of -Task=CorridorBuild (schema 2): roads with samples [s, x, y, z, hw, curv, ml, mr], edge kinds, hairpins, vertices; junctions. */
	bool LoadGraphV2(const std::string& JsonText, Graph& Out, std::string& Error);
	/** G1: graph v2 as the sign stage's network JSON (HtsSignsNet format, its game frame: x east, y south, metres at 1:1). Roads are split where a junction arm meets them mid-way;
	 *  a junction's radius comes from the junction surface (Zones) round it, else the widest arm + 3 m. */
	HTSWORLDGENCORE_API std::string SignsNetJson(const Graph& G, const std::vector<Zone>& Zones);
	/** G1: what the sign stage made on the corridor. */
	struct BoardsOut { int Dir = 0, Town = 0, Route = 0, Unplaced = 0, AuditFailed = 0, AuditCritical = 0; long long Instances = 0; std::string Manifest, Instancesfile, Error; };
	/** G1: the sign stage (HtsSigns::Run, Docs/ROAD_SIGNS.md) on the corridor at 1:1: writes net.json, regions.json and the stage's files into OutDir. Root = the project (Data/, Tools/),
	 *  OsmDir = places.json (+ admin*.json); GroundGrid = the carved ground in the graph's grid (x east, y north). */
	HTSWORLDGENCORE_API bool RunBoards(const Graph& G, const std::vector<Zone>& Zones, const std::function<double(double, double)>& GroundGrid, const std::string& Root, const std::string& OsmDir,
		const std::string& OutDir, BoardsOut& Out, std::vector<std::string>& Log, const std::string& CorridorOverrides = std::string());
	/** G1: the boards of a signs_manifest.json as fixed obstacles (In.Fixed, with a square footprint of the board's width in In.Kit), in the graph's grid. */
	HTSWORLDGENCORE_API bool AddBoards(Input& In, const std::string& ManifestJson, std::string& Error);
	/** G1: one instance file {mesh: [[x, y, z, yaw, sx, sy, sz]]} from two (the roadside's and the sign stage's: their meshes differ). */
	HTSWORLDGENCORE_API std::string MergeInstances(const std::string& A, const std::string& B);
	/** G1: <Root>/Data/Furniture/RoadsideKit/signs/<Name>_overrides.json when it exists (the corridor's real destinations), else empty. */
	HTSWORLDGENCORE_API std::string CorridorOverridesFile(const std::string& Root, const std::string& Name);
	/** The road class of the sign stage / HtsRoadClasses (0 NH, 1 SH, 2 MDR, 3 ODR, 4 village, 5 track; -1 none) from an OSM highway value. */
	HTSWORLDGENCORE_API int SignsClass(const std::string& Highway);
	/** Overpass JSON (pois.json / places.json of the OSM layers): highway=bus_stop, place=village / hamlet, amenity=place_of_worship nodes (or way centres), into G's grid; appends. */
	HTSWORLDGENCORE_API bool LoadPois(const std::string& JsonText, const Graph& G, std::vector<Poi>& Out, std::string& Error);
	/** A no-go disc over every junction surface: radius = the widest arm's half width + the kerb return of the best class (FHtsMesherOptions::FilletM) + 1 m. */
	std::vector<Zone> JunctionZones(const Graph& G);
	/** roads/surfaces.json of the corridor build (R2): every junction surface and deck outline as a no-go zone (kinds "junction", "deck"). False on a broken file or an outline under 3 points. */
	bool LoadSurfaces(const std::string& JsonText, std::vector<Zone>& Out, std::string& Error);
	/** The route legs of corridor.json ({road, from, to}: road index and OSM vertex indices) as chain legs (s ranges). */
	bool LoadRoute(const std::string& CorridorJson, const Graph& G, std::vector<ChainLeg>& Out, std::string& Error);

	/** The carved ground of a corridor level: terrain.json + terrain.r16 (uint16, row 0 = north edge). Bilinear; NaN outside. */
	struct Ground16
	{
		int N = 0; double Quad = 0, X0 = 0, Y0 = 0, ActorZ = 0, ZScale = 0;
		std::vector<uint16_t> V;
		bool Load(const std::string& TerrainJsonFile, std::string& Error);   // the .r16 beside it
		double At(double X, double Y) const;
	};

	/** Data/Furniture/RoadsideKit/chainage/<ref>.json: where the chainage of a numbered route comes from (an anchor with its source), and the places on its stones. */
	struct ChainageSpec
	{
		std::string Ref, Cls, Status, Source;
		int64_t AnchorWay = 0; double AnchorKm = 0, AccuracyKm = 0;
		struct PlaceIn { std::string Name, Hindi; double Lat = 0, Lon = 0, Km = 0; bool bKm = false; };   // a position (projected on the chain) or a sourced km (a place off the chain)
		std::vector<PlaceIn> Places;   // in the order of rising chainage
		std::string StoneRoute, StoneRouteSource;   // "stone_route": {text, source}: what the real stones of this road show on their dome (photo-sourced)
	};
	bool LoadChainage(const std::string& JsonText, ChainageSpec& Out, std::string& Error);
	/** The chain of a numbered route: the route legs when given (a corridor), else the roads carrying the ref joined at their junctions. Chainage from the anchor; place km from the
	 *  nearest point of the chain. False (and why) when the anchor or a place is not on the chain, or the places run against the legs. */
	bool BuildChain(const ChainageSpec& Spec, const Graph& G, const std::vector<ChainLeg>* RouteLegs, Chain& Out, std::string& Why);

	/** Output files: {mesh: [[x, y, z, yaw, sx, sy, sz]]} in GAME metres (the corridor level's frame: x, -y, z; yaw mirrored), the manifest (every piece with rule, clause, s, side,
	 *  estimated, short), the km-stone list of the Blender lettering (km_stones_SAMPLE.json format). */
	std::string InstancesJson(const std::vector<Placement>& P, const std::map<std::string, std::string>& MeshRename = {});
	std::string ManifestJson(const Result& R, const std::vector<std::string>& AuditFails, const std::string& Header);
	std::string KmStonesJson(const std::vector<Placement>& P, const std::vector<Chain>& Chains, std::map<std::string, std::string>& OutMeshOfStone);

	/** The whole stage on files (the editor's -Task=Roadside and the standalone runner): graph v2 (+ the corridor's route legs), carved ground, kit manifest, every profile in Standards,
	 *  every chainage file in Chainage; writes roadside_instances.json, roadside_manifest.json and km_stones.json into Out. False only when an input is missing or broken (Error);
	 *  the audit result is in Fails. */
	struct RunArgs { std::string Graph, Corridor, Terrain, Kit, Standards, Chainage, Out, Surfaces; std::vector<std::string> Pois; std::string SignsRoot, SignsOsm, SignsOverrides, Gantries; Options Opt; double SeatM = -1.0; bool bTile = false; double HaloM = 2000.0; };   // bTile: the graph's folder is a region tile t_<i>_<j> (see the tiles below); HaloM: design value, the ring of the neighbours' roads placed with the own   // Surfaces: roads/surfaces.json (else the junction discs of JunctionZones)   // SignsRoot / SignsOsm (G1): the project root (Data/, Tools/) and the OSM folder (places.json, admin*.json) of the sign stage; empty: no direction boards
	struct RunOut { Input In; Result R; std::vector<std::string> Fails, Log; std::string Error; BoardsOut Boards; };
	HTSWORLDGENCORE_API bool RunFiles(const RunArgs& A, RunOut& O);

	// ---------------- tiles (HtsRoadsideTiles.cpp): the region button's 32,512 m tiles (road's REGION_BUTTON_DESIGN.md), frozen as <region>/t_<i>_<j> ----------------
	// RunFiles with bTile places a tile with its 8 neighbours' roads (those that exist) joined to its own and keeps the pieces in its own square: a piece near a shared edge comes out
	// the same from both tiles, and the half-open squares give it one owner. Chains come from the OSM refs then (corridor route legs are one tile's own numbering).

	/** A tile's square in the grid (x east, y north): [X0, X0 + Size) x [Y0, Y0 + Size) from the south-west corner; half-open, so a point on a shared edge has one owner. */
	struct TileSquare
	{
		double X0 = 0, Y0 = 0, Size = 0;
		bool Owns(double X, double Y) const;
		double Dist(double X, double Y) const;     // from outside (0 inside)
		double Inside(double X, double Y) const;   // from the nearest edge (negative outside)
	};
	TileSquare SquareOf(const Ground16& T);
	/** One tile as the stage reads it. */
	struct TileIn { int I = 0, J = 0; Graph G; std::vector<Zone> Zones; TileSquare Sq; std::string Source; };   // Source: the graph file (the region index checks its cache against it)
	struct StitchOut { Graph G; std::vector<Zone> Zones; int Joins = 0, Kept = 0, Dropped = 0, OpenEnds = 0; std::vector<std::string> Log; };
	/** Joins the runs of every OSM way across the tiles (the end of a run near a tile edge to the start of the same way's run in another tile, the gap filled straight), keeps every
	 *  joined way with a run in the own tile or a point within HaloM of it, sorted by way (one order in every tile), with a seed key of its first point. Junction arms and zones
	 *  follow. False (Error) when the tiles are not in one grid: another projection, size or lattice, or two on one square. OpenEnds: way ends near an edge with no tile across. */
	HTSWORLDGENCORE_API bool StitchTiles(const std::vector<TileIn>& Tiles, size_t Own, double HaloM, StitchOut& Out, std::string& Error);
	/** Drops the pieces outside the square. */
	HTSWORLDGENCORE_API void KeepOwned(std::vector<Placement>& P, const TileSquare& Sq);
	/** The region index of a tile: its runs that end near its edge (a way that may go on in another tile) or carry a ref (the region's chains), samples thinned to one every 50 m
	 *  (the two at each end kept, so the joins and the joined s are the full graph's), the end vertices only. Cached by RunFiles as <out>/../runs/t_<i>_<j>.json. */
	HTSWORLDGENCORE_API TileIn LightTile(const TileIn& T);
	HTSWORLDGENCORE_API std::string LightJson(const TileIn& Light);
	HTSWORLDGENCORE_API bool LoadLight(const std::string& Json, TileIn& Out, std::string& Error);
	/** The chains of the region: every tile's light runs joined, BuildChain from the OSM refs, each leg moved onto the road of G with the same way and first point (else Road -2:
	 *  elsewhere in the region; KmStones counts its length and leaves its stones to that tile). A chain with no leg in G is left out (logged). */
	HTSWORLDGENCORE_API bool RegionChains(const std::vector<TileIn>& Light, size_t Own, const std::vector<ChainageSpec>& Specs, const Graph& G, std::vector<Chain>& Out, std::vector<std::string>& Log, std::string& Error);
	/** An instance file (game metres: x, -y) with only the rows the square owns. */
	HTSWORLDGENCORE_API bool OwnedInstances(const std::string& Json, const TileSquare& Sq, std::string& Out, std::string& Error);
	/** An instance file with only the rows whose point (grid x, y: the row's x, -y) Keep accepts. */
	HTSWORLDGENCORE_API bool FilterInstances(const std::string& Json, const std::function<bool(double, double)>& Keep, std::string& Out, std::string& Error);

	/** Table lookup with linear interpolation (pairs x0, y0, x1, y1 ...; clamped at the ends). */
	double Interp(const std::vector<double>& Pairs, double X);
}
