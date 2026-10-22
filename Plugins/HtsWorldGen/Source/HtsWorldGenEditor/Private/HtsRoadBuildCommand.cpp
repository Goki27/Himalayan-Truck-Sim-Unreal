#include "HtsRoadBuild.h"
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
	 * -Task=BuildRoadNetwork -Roads=<roads.json> -Terrain=<kumaon_base_z.npy> -Out=<folder> -Regions=<regions.json> -Region=<id> [-NoTags] [-NoRoundaboutOneWay] [-Classes=0,1,2,3,4,5] [-MaxWays=N]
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
	 * -Task=CompareRoadNetwork -Reference=<kumaon_roads_raw.json of the Python builder> -Candidate=<kumaon_roads_raw.json of BuildRoadNetwork> [-Tolerance=0.02]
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
		if (!HtsRoadBuild::CompareNetworks(Ref, Cand, R, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("compare road network: %s"), *Error); return 3; }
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
}
