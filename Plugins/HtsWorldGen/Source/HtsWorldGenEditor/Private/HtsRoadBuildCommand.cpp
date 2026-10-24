#include "HtsRoadBuild.h"
#include "HtsRouteRoads.h"
#include "HtsFinalizeRepair.h"
#include "HtsFinalizePads.h"
#include "HtsDataStructures.h"
#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenCore.h"
#include "HtsWorldGenSettings.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{
	/** The geo reference of a region: the centre named in -Regions=<regions.json> -Region=<id>; -Lat0 / -Lon0 / -HScale override it. The district mask of the Kumaon map is not part of this builder, so that region is refused. */
	bool GeoFromParams(const FString& Params, FHtsGeoRef& Geo, FString& Error)
	{
		FString RegionsFile, RegionId;
		FParse::Value(*Params, TEXT("Regions="), RegionsFile);
		FParse::Value(*Params, TEXT("Region="), RegionId);
		if (!RegionsFile.IsEmpty() || !RegionId.IsEmpty())
		{
			if (RegionId == TEXT("kumaon")) { Error = TEXT("the region 'kumaon' needs the district mask of the Python builder, which this builder does not have; use a region map (the whole landscape square)"); return false; }
			if (!HtsRoadBuild::LoadRegionCentre(RegionsFile, RegionId, Geo.Lat0, Geo.Lon0, Error)) return false;
		}
		else if (const UHtsWorldGenSettings* Settings = GetDefault<UHtsWorldGenSettings>())
		{
			double Lat = 0.0, Lon = 0.0;
			if (Settings->RegionCentre(Lat, Lon)) { Geo.Lat0 = Lat; Geo.Lon0 = Lon; }
		}
		FParse::Value(*Params, TEXT("Lat0="), Geo.Lat0);
		FParse::Value(*Params, TEXT("Lon0="), Geo.Lon0);
		FParse::Value(*Params, TEXT("HScale="), Geo.HScale);
		Geo.Update();
		return true;
	}

	/**
	 * -Task=BuildRoadNetwork -Roads=<roads.json> -Terrain=<kumaon_base_z.npy> -Out=<folder> -Regions=<regions.json> -Region=<id> [-NoTags] [-Numbered] [-NoRoundaboutOneWay] [-Classes=0,1,2,3,4,5] [-MaxWays=N]
	 * The road network of the map from its roads (step 2 of the C++ data pipeline, the twin of Tools/roads/network.py): <Out>/kumaon_roads_raw.json, <Out>/kumaon_roads_dropped.json, <Out>/road_build_stats.txt.
	 * Nothing outside the folder is written. -NoTags builds the network the Python builder builds (no tags, roads of one kind joined whatever their speed or flow).
	 */
	int32 BuildRoadNetworkMain(const FString& Params)
	{
		FHtsRoadBuildOptions O;
		FString Out;
		FParse::Value(*Params, TEXT("Roads="), O.RoadsFile);
		FParse::Value(*Params, TEXT("Terrain="), O.TerrainFile);
		FParse::Value(*Params, TEXT("Out="), Out);
		if (O.RoadsFile.IsEmpty() || O.TerrainFile.IsEmpty() || Out.IsEmpty()) { UE_LOG(LogHtsWorldGen, Error, TEXT("build road network: -Roads=<roads.json>, -Terrain=<base .npy> and -Out=<folder> are needed")); return 2; }
		O.OutFolder = FPaths::ConvertRelativePathToFull(Out);
		O.bTags = !FParse::Param(*Params, TEXT("NoTags"));
		O.bRoundaboutOneWay = !FParse::Param(*Params, TEXT("NoRoundaboutOneWay"));
		O.bNumbered = FParse::Param(*Params, TEXT("Numbered"));                 // the numbered-road skeleton (kumaon_roads_numbered.json, Tools/roads/numbered_roads.py in C++): no tags, no overlap removal
		if (O.bNumbered) O.bTags = false;
		FParse::Value(*Params, TEXT("MaxWays="), O.MaxWays);
		FString Classes;
		if (FParse::Value(*Params, TEXT("Classes="), Classes, false))
		{
			O.Classes.Reset();
			TArray<FString> Parts;
			Classes.ParseIntoArray(Parts, TEXT(","));
			for (const FString& P : Parts) O.Classes.Add(FCString::Atoi(*P));
		}
		FHtsGeoRef Geo;
		FString Error;
		if (!GeoFromParams(Params, Geo, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("build road network: %s"), *Error); return 2; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("build road network: centre %.5f %.5f, 1 : %.1f, %s tags"), Geo.Lat0, Geo.Lon0, Geo.HScale, O.bTags ? TEXT("with") : TEXT("without"));
		FHtsRoadBuilder Builder;
		if (!Builder.Run(Geo, O, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("build road network: %s"), *Error); return 3; }
		TArray<FString> Lines;
		Builder.Stats.ToString().ParseIntoArrayLines(Lines);
		for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("build road network: %s"), *L);
		return 0;
	}

	FHtsCommandRegistrar GBuildRoadNetwork(TEXT("BuildRoadNetwork"), &BuildRoadNetworkMain);

	/**
	 * -Task=CompareRoadNetwork -Reference=<kumaon_roads_raw.json of the Python builder> -Candidate=<kumaon_roads_raw.json of BuildRoadNetwork> [-Tolerance=0.02] [-ExactKeys]
	 *                          [-CheckTags -Roads=<roads.json> -Regions=<regions.json> -Region=<id>]
	 * Road by road: the discrete fields equal, the points within the tolerance (game metres), the dropped lists equal. -CheckTags also checks the tags of the candidate against the ways of roads.json they name.
	 * Exit code 0 when they are the same, 5 when not.
	 */
	int32 CompareRoadNetworkMain(const FString& Params)
	{
		FString Ref, Cand, Roads;
		double Tolerance = 0.02;
		FParse::Value(*Params, TEXT("Reference="), Ref);
		FParse::Value(*Params, TEXT("Candidate="), Cand);
		FParse::Value(*Params, TEXT("Tolerance="), Tolerance);
		if (Ref.IsEmpty() || Cand.IsEmpty()) { UE_LOG(LogHtsWorldGen, Error, TEXT("compare road network: -Reference and -Candidate are needed")); return 2; }
		HtsRoadBuild::FCompareResult R;
		FString Error;
		if (!HtsRoadBuild::CompareNetworks(Ref, Cand, R, Error, FParse::Param(*Params, TEXT("ExactKeys")))) { UE_LOG(LogHtsWorldGen, Error, TEXT("compare road network: %s"), *Error); return 3; }
		if (FParse::Param(*Params, TEXT("CheckTags")))
		{
			FParse::Value(*Params, TEXT("Roads="), Roads);
			FHtsGeoRef Geo;
			if (Roads.IsEmpty() || !GeoFromParams(Params, Geo, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("compare road network: -CheckTags needs -Roads=<roads.json> and a region: %s"), *Error); return 2; }
			if (!HtsRoadBuild::CheckTags(Cand, Roads, Geo, R, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("compare road network: %s"), *Error); return 3; }
		}
		TArray<FString> Lines;
		R.ToString(Tolerance).ParseIntoArrayLines(Lines);
		for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("compare road network: %s"), *L);
		return R.IsSame(Tolerance) ? 0 : 5;
	}

	FHtsCommandRegistrar GCompareRoadNetwork(TEXT("CompareRoadNetwork"), &CompareRoadNetworkMain);

	/** -Task=RoadBuildSelfTest [-Work=<folder>] : the numeric helpers against numpy values and a small network against hand-checked numbers. Exit code 0 when all pass, 5 when not. */
	int32 RoadBuildSelfTestMain(const FString& Params)
	{
		FString Work;
		if (!FParse::Value(*Params, TEXT("Work="), Work) || Work.IsEmpty()) Work = FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/roadbuild_selftest");
		Work = FPaths::ConvertRelativePathToFull(Work);
		FString Report;
		const bool bOk = HtsRoadBuild::RunSelfTest(Work, Report);
		TArray<FString> Lines;
		Report.ParseIntoArrayLines(Lines);
		for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("road build self test: %s"), *L);
		UE_LOG(LogHtsWorldGen, Log, TEXT("road build self test: %s"), bOk ? TEXT("PASS") : TEXT("FAIL"));
		return bOk ? 0 : 5;
	}

	FHtsCommandRegistrar GRoadBuildSelfTest(TEXT("RoadBuildSelfTest"), &RoadBuildSelfTestMain);

	/**
	 * -Task=RouteRoads -Roads=<kumaon_roads_raw.json of BuildRoadNetwork> -Terrain=<kumaon_base_z.npy> -Out=<folder> [-Limit=N]
	 * The router (Tools/kumaon/route_roads.py in C++): roads that need more than 8 m of cut or fill, switchbacks, or a bend they are too wide for are laid again along the contours (A* over cell and heading inside a corridor),
	 * then a last pass puts back or drops what ended up on top of a road of higher priority. Writes <Out>/kumaon_roads_raw.json (same layout, plus "tight" / "routed" as the Python router writes them) and <Out>/route_stats.txt.
	 * Nothing outside the folder is written. -Limit=N routes only the first N roads that need it (a test).
	 */
	int32 RouteRoadsMain(const FString& Params)
	{
		FHtsRouteOptions O;
		FString Out;
		FParse::Value(*Params, TEXT("Roads="), O.RoadsFile);
		FParse::Value(*Params, TEXT("Terrain="), O.TerrainFile);
		FParse::Value(*Params, TEXT("Out="), Out);
		FParse::Value(*Params, TEXT("Limit="), O.Limit);
		if (O.RoadsFile.IsEmpty() || O.TerrainFile.IsEmpty() || Out.IsEmpty()) { UE_LOG(LogHtsWorldGen, Error, TEXT("route roads: -Roads=<raw network>, -Terrain=<base .npy> and -Out=<folder> are needed")); return 2; }
		O.OutFolder = FPaths::ConvertRelativePathToFull(Out);
		FHtsRouteRoads Router;
		FString Error;
		if (!Router.Run(O, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("route roads: %s"), *Error); return 3; }
		TArray<FString> Lines;
		Router.Stats.ToString().ParseIntoArrayLines(Lines);
		for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("route roads: %s"), *L);
		return 0;
	}

	FHtsCommandRegistrar GRouteRoads(TEXT("RouteRoads"), &RouteRoadsMain);

	/** -Task=RouteRoadsSelfTest : the router against paths and numbers of the Python router (a ridge, a closed corridor, a steep slope, the bend and cut rules). Exit code 0 when all pass, 5 when not. */
	int32 RouteRoadsSelfTestMain(const FString& Params)
	{
		FString Report;
		const bool bOk = HtsRoute::RunSelfTest(Report);
		TArray<FString> Lines;
		Report.ParseIntoArrayLines(Lines);
		for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("route roads self test: %s"), *L);
		UE_LOG(LogHtsWorldGen, Log, TEXT("route roads self test: %s"), bOk ? TEXT("PASS") : TEXT("FAIL"));
		return bOk ? 0 : 5;
	}

	FHtsCommandRegistrar GRouteRoadsSelfTest(TEXT("RouteRoadsSelfTest"), &RouteRoadsSelfTestMain);

	/**
	 * -Task=FinalizeRepair -Roads=<kumaon_roads_raw.json of RouteRoads> -Out=<folder> [-DumpSteps=<folder>] [-PythonTags]
	 * The first half of finalize_roads.py in C++ (thin_dense, bridge_gaps, repair_network, drop_micro_stubs, thin_side_roads): writes <Out>/kumaon_roads_raw.json (the state after the last step) and
	 * <Out>/finalize_repair_stats.txt; -DumpSteps also writes the state after every step (1_thin_dense.json ... 5_side_roads.json). Nothing outside the folders is written.
	 * -PythonTags: pieces and connectors copy the tags of their road as the Python functions do (for the comparison); without it an invented connector has no way id and no one-way direction.
	 */
	int32 FinalizeRepairMain(const FString& Params)
	{
		FHtsFinalizeOptions O;
		FString Out;
		FParse::Value(*Params, TEXT("Roads="), O.RoadsFile);
		FParse::Value(*Params, TEXT("Out="), Out);
		FParse::Value(*Params, TEXT("DumpSteps="), O.DumpFolder);
		O.bPythonTags = FParse::Param(*Params, TEXT("PythonTags"));
		if (O.RoadsFile.IsEmpty() || Out.IsEmpty()) { UE_LOG(LogHtsWorldGen, Error, TEXT("finalize repair: -Roads=<raw network> and -Out=<folder> are needed")); return 2; }
		O.OutFolder = FPaths::ConvertRelativePathToFull(Out);
		if (!O.DumpFolder.IsEmpty()) O.DumpFolder = FPaths::ConvertRelativePathToFull(O.DumpFolder);
		FHtsFinalizeRepair Fin;
		FString Error;
		if (!Fin.Run(O, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("finalize repair: %s"), *Error); return 3; }
		TArray<FString> Lines;
		Fin.Stats.ToString().ParseIntoArrayLines(Lines);
		for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("finalize repair: %s"), *L);
		return 0;
	}

	FHtsCommandRegistrar GFinalizeRepair(TEXT("FinalizeRepair"), &FinalizeRepairMain);

	/** -Task=FinalizeRepairSelfTest [-Work=<folder>] : a small network that hits every rule of the five steps, each step against the state the Python functions made. Exit code 0 when all pass, 5 when not. */
	int32 FinalizeRepairSelfTestMain(const FString& Params)
	{
		FString Work;
		if (!FParse::Value(*Params, TEXT("Work="), Work) || Work.IsEmpty()) Work = FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/finalize_selftest");
		Work = FPaths::ConvertRelativePathToFull(Work);
		FString Report;
		const bool bOk = HtsFinalize::RunSelfTest(Work, Report);
		TArray<FString> Lines;
		Report.ParseIntoArrayLines(Lines);
		for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("finalize repair self test: %s"), *L);
		UE_LOG(LogHtsWorldGen, Log, TEXT("finalize repair self test: %s"), bOk ? TEXT("PASS") : TEXT("FAIL"));
		return bOk ? 0 : 5;
	}

	FHtsCommandRegistrar GFinalizeRepairSelfTest(TEXT("FinalizeRepairSelfTest"), &FinalizeRepairSelfTestMain);

	/**
	 * -Task=FinalizePads -Roads=<roads after part 1> -Terrain=<kumaon_base_z.npy> -Dump=<state dump file> [-Dump3=<heights state>] [-Dump4=<prefix of the part 4 states>] [-Out=<folder for kumaon_roads_pre.json and kumaon_roads_lost.json>] [-PythonTags]
	 * Part 2 of finalize_roads.py in C++ (junction clusters, loose ends in pads, arms, trim at the pad edges, healing, smoothing of joints): the state it leaves is written as a text dump (floats as %.17g, arrays of
	 * floats as their CRC32) that is compared with the dump of the Python state. Nothing else is written.
	 */
	int32 FinalizePadsMain(const FString& Params)
	{
		FHtsFinalizePadsOptions O;
		FParse::Value(*Params, TEXT("Roads="), O.RoadsFile);
		FParse::Value(*Params, TEXT("Terrain="), O.TerrainFile);
		FParse::Value(*Params, TEXT("Dump="), O.DumpFile);
		FParse::Value(*Params, TEXT("Dump3="), O.Dump3File);
		FParse::Value(*Params, TEXT("Dump4="), O.Dump4Prefix);
		FParse::Value(*Params, TEXT("Out="), O.OutFolder);
		O.bPythonTags = FParse::Param(*Params, TEXT("PythonTags"));
		if (O.RoadsFile.IsEmpty() || O.TerrainFile.IsEmpty()) { UE_LOG(LogHtsWorldGen, Error, TEXT("finalize pads: -Roads=<roads after part 1> and -Terrain=<base .npy> are needed")); return 2; }
		if (!O.DumpFile.IsEmpty()) O.DumpFile = FPaths::ConvertRelativePathToFull(O.DumpFile);
		if (!O.Dump3File.IsEmpty()) O.Dump3File = FPaths::ConvertRelativePathToFull(O.Dump3File);
		if (!O.Dump4Prefix.IsEmpty()) O.Dump4Prefix = FPaths::ConvertRelativePathToFull(O.Dump4Prefix);
		if (!O.OutFolder.IsEmpty()) O.OutFolder = FPaths::ConvertRelativePathToFull(O.OutFolder);
		FHtsFinalizePads Pads;
		FString Error;
		if (!Pads.Run(O, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("finalize pads: %s"), *Error); return 3; }
		TArray<FString> Lines;
		Pads.Stats.ToString().ParseIntoArrayLines(Lines);
		for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("finalize pads: %s"), *L);
		return 0;
	}

	FHtsCommandRegistrar GFinalizePads(TEXT("FinalizePads"), &FinalizePadsMain);

	/** -Task=FinalizePadsSelfTest [-Work=<folder>] : a small network against the dump of the Python code of part 2. Exit code 0 when the same, 5 when not. */
	int32 FinalizePadsSelfTestMain(const FString& Params)
	{
		FString Work;
		if (!FParse::Value(*Params, TEXT("Work="), Work) || Work.IsEmpty()) Work = FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/finalize_pads_selftest");
		Work = FPaths::ConvertRelativePathToFull(Work);
		FString Report;
		const bool bOk = HtsFinalizePadsTest::RunSelfTest(Work, Report);
		TArray<FString> Lines;
		Report.ParseIntoArrayLines(Lines);
		for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("finalize pads self test: %s"), *L);
		UE_LOG(LogHtsWorldGen, Log, TEXT("finalize pads self test: %s"), bOk ? TEXT("PASS") : TEXT("FAIL"));
		return bOk ? 0 : 5;
	}

	FHtsCommandRegistrar GFinalizePadsSelfTest(TEXT("FinalizePadsSelfTest"), &FinalizePadsSelfTestMain);

	/**
	 * -Task=FinalizeLate -State=<roads with uid and junctions> [-Dump4=<prefix>] [-Out=<folder>] [-PythonTags]
	 * Part 4 of Tools/kumaon/finalize_roads.py alone on a saved state (the state after the height solve): clearance, overlap, late repair, dead branches, merges, islands, the two output files.
	 */
	int32 FinalizeLateMain(const FString& Params)
	{
		FHtsFinalizeLateOptions O;
		FParse::Value(*Params, TEXT("State="), O.StateFile);
		FParse::Value(*Params, TEXT("Dump4="), O.Dump4Prefix);
		FParse::Value(*Params, TEXT("Out="), O.OutFolder);
		O.bPythonTags = FParse::Param(*Params, TEXT("PythonTags"));
		if (O.StateFile.IsEmpty()) { UE_LOG(LogHtsWorldGen, Error, TEXT("finalize late: -State=<roads and junctions file> is needed")); return 2; }
		if (!O.Dump4Prefix.IsEmpty()) O.Dump4Prefix = FPaths::ConvertRelativePathToFull(O.Dump4Prefix);
		if (!O.OutFolder.IsEmpty()) O.OutFolder = FPaths::ConvertRelativePathToFull(O.OutFolder);
		FString Error;
		FHtsFinalizePadsStats Stats;
		if (!HtsFinalizeLate::Run(O, Error, &Stats)) { UE_LOG(LogHtsWorldGen, Error, TEXT("finalize late: %s"), *Error); return 3; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("finalize late: %lld roads, %lld pads (%.1f s)"), Stats.Part4Roads, Stats.Part4Junctions, Stats.SecondsPart4);
		return 0;
	}
	FHtsCommandRegistrar GFinalizeLate(TEXT("FinalizeLate"), &FinalizeLateMain);

	/** -Task=FinalizeLateSelfTest [-Work=<folder>] : a small state against the dumps and files of the Python code of part 4. Exit code 0 when the same, 5 when not. */
	int32 FinalizeLateSelfTestMain(const FString& Params)
	{
		FString Work;
		FParse::Value(*Params, TEXT("Work="), Work);
		if (Work.IsEmpty()) Work = FPaths::ProjectSavedDir() / TEXT("HtsFinalizeLateSelfTest");
		FString Report;
		const bool bOk = HtsFinalizeLate::RunSelfTest(Work, Report);
		UE_LOG(LogHtsWorldGen, Log, TEXT("finalize late self test: %s"), *Report);
		return bOk ? 0 : 5;
	}
	FHtsCommandRegistrar GFinalizeLateSelfTest(TEXT("FinalizeLateSelfTest"), &FinalizeLateSelfTestMain);

	/**
	 * -Task=DataStructures -Roads=<kumaon_roads_pre.json> -Terrain=<kumaon_base_z.npy> -Rivers=<kumaon_rivers.json> -Out=<folder> [-PythonTags]
	 * Tools/roads/structures.py: bridges (viaducts, river crossings, decks over other roads, map bridges) and tunnels; writes <Out>/kumaon_roads.json (a new folder, never Data/Generated).
	 */
	int32 DataStructuresMain(const FString& Params)
	{
		FHtsDataStructuresOptions O;
		FParse::Value(*Params, TEXT("Roads="), O.RoadsFile);
		FParse::Value(*Params, TEXT("Terrain="), O.TerrainFile);
		FParse::Value(*Params, TEXT("Rivers="), O.RiversFile);
		FParse::Value(*Params, TEXT("Out="), O.OutFolder);
		O.bPythonTags = FParse::Param(*Params, TEXT("PythonTags"));
		if (O.RoadsFile.IsEmpty() || O.TerrainFile.IsEmpty() || O.RiversFile.IsEmpty()) { UE_LOG(LogHtsWorldGen, Error, TEXT("data structures: -Roads=<kumaon_roads_pre.json>, -Terrain=<base .npy> and -Rivers=<kumaon_rivers.json> are needed")); return 2; }
		if (!O.OutFolder.IsEmpty()) O.OutFolder = FPaths::ConvertRelativePathToFull(O.OutFolder);
		FHtsDataStructures S;
		FString Error;
		if (!S.Run(O, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("data structures: %s"), *Error); return 3; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("data structures: %s"), *S.Stats.ToString());
		return 0;
	}
	FHtsCommandRegistrar GDataStructures(TEXT("DataStructures"), &DataStructuresMain);

	/** -Task=DataStructuresSelfTest [-Work=<folder>] : a small state against the kumaon_roads.json of the Python code of structures.py. Exit code 0 when the same, 5 when not. */
	int32 DataStructuresSelfTestMain(const FString& Params)
	{
		FString Work;
		FParse::Value(*Params, TEXT("Work="), Work);
		if (Work.IsEmpty()) Work = FPaths::ProjectSavedDir() / TEXT("HtsDataStructuresSelfTest");
		FString Report;
		const bool bOk = HtsDataStructuresTest::RunSelfTest(Work, Report);
		UE_LOG(LogHtsWorldGen, Log, TEXT("data structures self test: %s"), *Report);
		return bOk ? 0 : 5;
	}
	FHtsCommandRegistrar GDataStructuresSelfTest(TEXT("DataStructuresSelfTest"), &DataStructuresSelfTestMain);
}
