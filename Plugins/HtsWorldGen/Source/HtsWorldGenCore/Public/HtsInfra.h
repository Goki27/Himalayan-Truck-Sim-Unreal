#pragma once

// The infrastructure stage: TOLL PLAZAS where the map data has a toll booth / gate on a road, and RAILWAY STATIONS (halt / medium / terminus) at the railway station nodes, built from the two Blender kits
// (Data/Furniture/TollKit, Data/Furniture/StationKit; Tools/blender/make_toll_kit.py + make_station_kit.py, Docs/TOLL_AND_STATION.md). Plain C++ (no engine types), like the sign stage: the same files build in the plugin
// and in the standalone test program (Tests/InfraCore). The placement recipes of the kits are the C++ twin of the Python assemble() functions of the kit scripts (golden test).

#include "HtsSigns.h"

#include <functional>
#include <string>
#include <vector>

#ifndef HTSWORLDGENCORE_API
#define HTSWORLDGENCORE_API
#endif

namespace HtsInfra
{
	typedef HtsSigns::LogFn LogFn;

	struct HTSWORLDGENCORE_API Options
	{
		std::string Region = "uttarakhand";
		std::string RegionsJson;          // Data/Regions/regions.json: the centre of the region
		bool HaveCenter = false;          // true: Lat0 / Lon0 instead of the centre from regions.json
		double Lat0 = 0.0, Lon0 = 0.0;
		std::string NetFile;              // prepared road network (net_prepared.json)
		std::string GroundFile;           // carved ground (carved.r16); or GroundFn
		std::function<double(double, double)> GroundFn;
		std::string OutDir;               // infra_manifest.json, infra_instances.json, infra_pads.json, infra_clear.json, infra_report.json, infra_audit.json
		std::string ControlsFile;         // OSM controls (ExtractOsm controls.json): the toll nodes. Empty: no tolls.
		std::string PoisFile;             // OSM pois.json: railway = station / halt nodes. Empty: no stations.
		std::string RailFile;             // rail.json: the railway lines (-Task=ExtractOsmLayers -Rail). Empty: stations point along their road.
		std::string TollKitDir, StationKitDir, SignKitDir;     // Data/Furniture/TollKit, StationKit, SignKit (glyphs for the name boards)
		std::string VillagesFile;         // villages_instances.json: house centres (nothing is put within HouseClearM of one)
		std::string RiversFile, LakesFile, GeneratedDir;
		std::string OverridesFile;        // Data/Regions/<region>/infra_overrides.json: {"stations": {"Kathgodam": {"kind": "terminus"}}, "skip_tolls": [ids]}
		bool DoToll = true, DoStation = true, NoAudit = false;
		// rules (defaults: the producer's numbers, Docs/TOLL_AND_STATION.md)
		double SnapM = 40.0;              // a toll node counts for the road that passes within this of it (game m)
		double ClusterM = 40.0;           // toll nodes closer than this are one plaza (the two directions, the lanes of a big plaza)
		double SearchM = 700.0;           // the plaza may slide this far along the road from the node
		double StepM = 5.0;
		double MaxBendDeg = 6.0;          // heading change over the plaza and its funnel
		double MaxDevM = 1.0;             // the road stays this close to the straight line through the plaza
		double MaxGrade = 0.025;          // road gradient over the plaza (rise / run)
		double PlanarM = 0.35;            // the road surface stays this close to a plane over the plaza
		double LipM = 0.12;               // under the aprons the road stays this close to the LEVEL plaza: the slab is flat, a road climbing 2.2 per cent left a 0.39 m kerb at the entrance that the truck could not climb
		double OtherRoadM = 6.0;          // no other road edge within this of the plaza (carriageway + funnel + margin)
		double WaterM = 4.0;
		double HouseClearM = 8.0;
		double MaxEarthworkM = 3.5;       // mean |ground - plaza level| over the footprint
		double StationEarthworkM = 3.0;
		double StationMaxStepM = 6.0;     // largest |ground - level| in the footprint of a station
		double StationSnapM = 160.0;      // a station node counts for the rail line within this
		double MinLaneM = 3.5;            // lane count: round(road width / this), 2 .. MaxLanes
		int MaxLanes = 8;
		bool HaveBBox = false;
		double BBox[4] = { 0, 0, 0, 0 };  // x0, y0, x1, y1: only plan inside (development)
	};

	struct HTSWORLDGENCORE_API Result
	{
		int TollNodes = 0, TollSites = 0, TollPlaced = 0, TollUnplaced = 0;
		int StationNodes = 0, StationsPlaced = 0, StationsUnplaced = 0;
		long long Instances = 0;
		std::vector<std::string> MissingMeshes;
		int AuditFailed = 0, AuditCritical = 0;
		double Seconds = 0.0;
		std::string Error;
	};

	/** Plans the plazas and stations and writes the files into OutDir. False and Result.Error when a required input is missing or broken. */
	HTSWORLDGENCORE_API bool Run(const Options& Opt, Result& Res, const LogFn& Log);

	/** The acceptance tests IN01-IN12 of a finished run, measured on the network, ground, water and houses of Opt, NOT on what the planner believed. */
	HTSWORLDGENCORE_API bool Audit(const Options& Opt, const std::string& ManifestFile, HtsSigns::AuditReport& Out, const LogFn& Log);
}
