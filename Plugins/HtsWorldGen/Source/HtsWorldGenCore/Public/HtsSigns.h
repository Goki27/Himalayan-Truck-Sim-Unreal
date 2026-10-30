#pragma once

// The sign stage: road signs of a region from its prepared road network, carved ground, places and the sign kit (direction boards, town entry boards, route shields).
// C++ port of Tools/roads/gen_sign_manifest.py + signlib.py + signlayout.py (the Python stays the reference: `-Task=Signs` and Tests/SignsCore compare against it).
// Plain C++ (no engine types), so the same code builds in the plugin and in the standalone test program. Docs/ROAD_SIGNS.md describes the rules and the file formats.

#include <functional>
#include <string>
#include <utility>
#include <vector>

#ifndef HTSWORLDGENCORE_API
#define HTSWORLDGENCORE_API
#endif

namespace HtsSigns
{
	struct HTSWORLDGENCORE_API Options
	{
		std::string Region = "uttarakhand";
		std::string RegionsJson;          // Data/Regions/regions.json: the centre of the region, h_scale, districts
		bool HaveCenter = false;          // true: Lat0 / Lon0 instead of the centre from regions.json (old data, other projections)
		double Lat0 = 0.0, Lon0 = 0.0;
		std::string NetFile;              // prepared network (net_prepared.json of a run)
		std::string GroundFile;           // carved ground (carved.r16 of the run)
		std::string OsmDir;               // Data/Raw/osm/<region>: places.json, roads.json (refs), admin.json
		std::string KitDir;               // Data/Furniture/SignKit
		std::string OutDir;               // signs_manifest.json, signs_instances.json, signs_cells.json, hindi_words.json, signs_report.json, signs_unplaced.json (+ hindi_cache.json)
		std::string OverridesFile;        // empty: <folder of regions.json>/<region>/signs_overrides.json when it exists
		std::string RiversFile, LakesFile;// empty: Data/Generated/<region>/*_rivers.json, *_lakes.json when they exist
		std::string GeneratedDir;         // Data/Generated (to find the rivers and lakes)
		std::string HindiCacheFile;       // empty: <OutDir>/hindi_cache.json
		std::string ShapeScript;          // Tools/blender/hindi_outlines.ps1: shapes the Hindi words that the cache does not hold yet (Windows PowerShell, offline)
		bool Hindi = true;
		double KmScale = 1.0;             // km on the boards = game metres x 19 / 1000 x KmScale
		double MapHalfM = 8128.0;         // half the map width (game m): places and signs beyond it are off the map (8128: the 1:19 region maps; a 1:1 corridor square is wider)
		double CellM = 1000.0;            // cell size of signs_cells.json
		int MinMainExits = 1;
		bool NoRouteMarkers = false;
		double MarkerNH = 1200.0, MarkerSH = 2000.0;      // spacing of the reassurance shields along NH / SH (game m)
		bool HaveBBox = false;
		double BBox[4] = { 0, 0, 0, 0 };  // x0, y0, x1, y1: only plan signs inside (development)
		bool WithParts = false;           // the kit parts of every sign in the manifest
		bool NoAudit = false;             // skip the acceptance tests SG01-SG10 (signs_audit.json)
		bool MatchRefs = true;            // give NH / SH pieces without a ref the ref of the nearest OSM way (the sign stage does, the gantry stage reads the refs of the network only)
		std::function<double(double, double)> GroundFn;   // the carved ground as a function (tests, in-memory runs): used instead of GroundFile when set
		std::string GraphFile;            // road_graph.json of the run: the audit then also checks every line against the lane graph (SG11)
		double MaxTurnDeg = 150.0;        // no line names an arm that leaves more than this far back along the approach (the Python reference does: 180 reproduces it)
		double MouthClear = 12.5;         // no sign closer than this to the end of any bridge or tunnel (the Python reference has no such rule: 0 reproduces it byte for byte)
	};

	struct HTSWORLDGENCORE_API Result
	{
		int Dir = 0, Town = 0, Route = 0;
		long long Instances = 0;
		int Unplaced = 0;
		std::vector<std::string> MissingMeshes;   // kit meshes the instances use that have no FBX in KitDir: the level import would skip them (a sign without its letters)
		int AuditFailed = 0, AuditCritical = 0;   // tests SG01-SG10 that failed / failed and are critical
		double Seconds = 0.0;
		std::string Error;
	};

	typedef std::function<void(const std::string&)> LogFn;

	/** Plans the signs and writes the files into OutDir. False and Result.Error when an input is missing. */
	HTSWORLDGENCORE_API bool Run(const Options& Opt, Result& Res, const LogFn& Log);

	/** One acceptance test of the signs (SG01-SG10); critical: a gated run stops. */
	struct HTSWORLDGENCORE_API AuditTest
	{
		std::string Id, Name, Unit, Examples;
		std::vector<std::string> Offenders;       // the first 200 offenders, one line each (signs_audit.json)
		double Value = 0.0, Limit = 0.0;
		bool Pass = true, Critical = false;
	};

	struct HTSWORLDGENCORE_API AuditReport
	{
		int Signs = 0;
		std::vector<AuditTest> Tests;
		std::vector<std::pair<std::string, double>> Metrics;   // boards near a bridge / tunnel mouth, smallest clearance ...
		int Failed() const;
		int CriticalFailed() const;
	};

	/** Measures every board of a signs_manifest.json against the network and ground of Opt (not against what the planner believed): in a lane, on a deck, floating, beside the wrong road, naming the wrong arm. */
	HTSWORLDGENCORE_API bool Audit(const Options& Opt, const std::string& ManifestFile, AuditReport& Out, const LogFn& Log);
	/** A network and ground in memory (the self-test bench): the text of net_prepared.json, the carved ground as a function, the destination places. */
	struct HTSWORLDGENCORE_API AuditInputs
	{
		struct PlaceIn { long long Id = 0; double X = 0, Y = 0; int Importance = 1; std::string Name; };
		std::string NetJson;
		std::function<double(double, double)> Ground;
		std::vector<PlaceIn> Places;
	};
	HTSWORLDGENCORE_API bool AuditText(const AuditInputs& In, const std::string& ManifestJson, AuditReport& Out, std::string& Error);
	HTSWORLDGENCORE_API std::string AuditJson(const AuditReport& R);
	HTSWORLDGENCORE_API std::string AuditTable(const AuditReport& R);

	/** The overhead gantries (the second stage after the signs): reads the signs_manifest.json of the SAME network and writes gantry_manifest.json, gantry_instances.json, gantry_hindi_words.json, gantry_kit_spec.json, gantry_report.json. */
	struct HTSWORLDGENCORE_API GantryOptions
	{
		Options Base;                      // region, centre, network, ground, OSM, kit, overrides, water, Hindi cache, rules of the planner ...; Base.OutDir = where the gantry files go
		std::string ManifestFile;          // signs_manifest.json (empty: <Base.OutDir>/signs_manifest.json)
		std::string GantryKitDir;          // Data/Furniture/GantryKit
		std::string VillagesFile;          // villages_instances.json: a leg keeps 7 m from the centre of a house (empty / missing: no houses)
		int Max = 30, PerCity = 3, PerJunction = 1;
		double Radius = 2000.0, RadiusOther = 1200.0;     // junction to city centre (core cities / the other importance-1 cities of Uttarakhand), game m
		double Spacing = 400.0;            // gantries at least this far apart
		double BetweenR = 8.0;             // a big junction (>= 3 arms, pad radius >= this) may not lie between the gantry and the junction it announces (0: off)
		double K = 1.5;                    // board = kit board x K
		bool NoBuildings = false;
	};

	struct HTSWORLDGENCORE_API GantryResult
	{
		int Gantries = 0, Candidates = 0, WithSpot = 0;
		long long Instances = 0;
		std::vector<std::string> MissingMeshes;
		int AuditFailed = 0, AuditCritical = 0;   // tests GT01-GT08 that failed / failed and are critical
		double Seconds = 0.0;
		std::string Error;
	};

	/** Measures every gantry of a gantry_manifest.json against the network, ground, water and signs of Opt (GT01-GT08, see Docs/ROAD_SIGNS_GANTRY.md). */
	HTSWORLDGENCORE_API bool AuditGantries(const GantryOptions& Opt, const std::string& GantryManifestFile, AuditReport& Out, const LogFn& Log);
	HTSWORLDGENCORE_API bool RunGantries(const GantryOptions& Opt, GantryResult& Res, const LogFn& Log);

	/** Compares two signs_manifest.json files: signs of the same type within Tolerance metres (and the same lines) are the same. Returns the number of differences (0: equal); Log gets the details. */
	HTSWORLDGENCORE_API int Compare(const std::string& FileA, const std::string& FileB, double Tolerance, const LogFn& Log);
}
