#include "HtsInfra.h"
#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenCore.h"
#include "HtsWorldGenSettings.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

/**
 * -Task=Infra -Network=<net_prepared.json> -Ground=<carved.r16> -OutDir=<folder> [-Region=<id>] [-Lat0= -Lon0=] [-Root=<project root with Data/>] [-Controls=<controls.json>] [-Pois=<pois.json>] [-Rail=<rail.json>]
 *             [-Villages=<villages_instances.json>] [-TollKit=<folder>] [-StationKit=<folder>] [-SignKit=<folder>] [-Overrides=<json>] [-NoToll] [-NoStation] [-NoAudit] [-Gate]
 *             [-MaxBend= -MaxDev= -MaxGrade= -Planar= -OtherRoad= -House= -Earthwork= -Search= -Snap= -StationSnap= -StationEarthwork= -StationStep=]
 * -Task=Infra -Audit=<infra_manifest.json> -Network=.. -Ground=.. [the inputs of a run]      the acceptance tests IN01-IN15 of an existing manifest (exit 5: a critical test failed)
 *
 * TOLL PLAZAS where the OSM data has a toll booth / gate on a road, and RAILWAY STATIONS (halt / medium / terminus) at the OSM station nodes, built from the two Blender kits (Data/Furniture/TollKit and StationKit).
 * Writes infra_manifest.json (plazas with lane paths for the traffic AI, stations, what could not be placed and why), infra_instances.json ({mesh: rows of x y z yaw sx sy sz}, the format of the sign instances),
 * infra_pads.json (flat discs: copy it next to landmark_placements.json in Data/Generated/<region>/ and the carve, forest, rock and house stages keep the places clear), infra_report.json and infra_audit.json.
 * Everything not named is looked for under -Root (default: the project folder): Data/Regions/regions.json, Data/Raw/osm/<region>/{controls,pois,rail}.json, Data/Regions/<region>/{villages_instances,infra_overrides}.json,
 * Data/Furniture/{TollKit,StationKit,SignKit}, Data/Generated (rivers, lakes). Docs/TOLL_AND_STATION.md describes the rules and the files.
 */
namespace
{
	std::string Utf8(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
	FString Tc(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }

	/** One log line per line of the message (the stage logs tables as one text). */
	void LogInfra(const std::string& Message)
	{
		TArray<FString> Lines;
		Tc(Message).ParseIntoArrayLines(Lines);
		for (const FString& L : Lines) { UE_LOG(LogHtsWorldGen, Log, TEXT("infra: %s"), *L.Left(1500)); }
	}

	HtsInfra::Options OptionsOf(const FString& Params, const FString& NetFile, const FString& GroundFile, const FString& OutDir)
	{
		const UHtsWorldGenSettings* Settings = GetDefault<UHtsWorldGenSettings>();
		FString Root = FPaths::ProjectDir(), Region = Settings ? Settings->Region : FString();
		FParse::Value(*Params, TEXT("Root="), Root);
		FParse::Value(*Params, TEXT("Region="), Region);
		if (Region.IsEmpty()) Region = TEXT("uttarakhand");
		Root = FPaths::ConvertRelativePathToFull(Root);
		auto Path = [&](const TCHAR* Key, const FString& Default) { FString V; return (FParse::Value(*Params, Key, V) && !V.IsEmpty()) ? FPaths::ConvertRelativePathToFull(V) : Default; };
		const FString Osm = Root / TEXT("Data/Raw/osm") / Region, Regions = Root / TEXT("Data/Regions");
		HtsInfra::Options O;
		O.Region = Utf8(Region);
		O.RegionsJson = Utf8(Path(TEXT("Regions="), Regions / TEXT("regions.json")));
		O.NetFile = Utf8(NetFile); O.GroundFile = Utf8(GroundFile); O.OutDir = Utf8(OutDir);
		if (FParse::Value(*Params, TEXT("Lat0="), O.Lat0) | FParse::Value(*Params, TEXT("Lon0="), O.Lon0)) O.HaveCenter = true;
		const FString Controls = Path(TEXT("Controls="), Osm / TEXT("controls.json")), Pois = Path(TEXT("Pois="), Osm / TEXT("pois.json")), Rail = Path(TEXT("Rail="), Osm / TEXT("rail.json"));
		O.ControlsFile = FPaths::FileExists(Controls) ? Utf8(Controls) : std::string();
		O.PoisFile = FPaths::FileExists(Pois) ? Utf8(Pois) : std::string();
		O.RailFile = FPaths::FileExists(Rail) ? Utf8(Rail) : std::string();
		O.VillagesFile = Utf8(Path(TEXT("Villages="), Regions / Region / TEXT("villages_instances.json")));
		O.OverridesFile = Utf8(Path(TEXT("Overrides="), Regions / Region / TEXT("infra_overrides.json")));
		O.TollKitDir = Utf8(Path(TEXT("TollKit="), Root / TEXT("Data/Furniture/TollKit")));
		O.StationKitDir = Utf8(Path(TEXT("StationKit="), Root / TEXT("Data/Furniture/StationKit")));
		O.SignKitDir = Utf8(Path(TEXT("SignKit="), Root / TEXT("Data/Furniture/SignKit")));
		O.GeneratedDir = Utf8(Path(TEXT("Generated="), Root / TEXT("Data/Generated")));
		O.DoToll = !FParse::Param(*Params, TEXT("NoToll"));
		O.DoStation = !FParse::Param(*Params, TEXT("NoStation"));
		O.NoAudit = FParse::Param(*Params, TEXT("NoAudit"));
		FParse::Value(*Params, TEXT("MaxBend="), O.MaxBendDeg); FParse::Value(*Params, TEXT("MaxDev="), O.MaxDevM); FParse::Value(*Params, TEXT("MaxGrade="), O.MaxGrade);
		FParse::Value(*Params, TEXT("Planar="), O.PlanarM); FParse::Value(*Params, TEXT("OtherRoad="), O.OtherRoadM); FParse::Value(*Params, TEXT("House="), O.HouseClearM);
		FParse::Value(*Params, TEXT("Earthwork="), O.MaxEarthworkM); FParse::Value(*Params, TEXT("Search="), O.SearchM); FParse::Value(*Params, TEXT("Snap="), O.SnapM);
		FParse::Value(*Params, TEXT("StationSnap="), O.StationSnapM); FParse::Value(*Params, TEXT("StationEarthwork="), O.StationEarthworkM); FParse::Value(*Params, TEXT("StationStep="), O.StationMaxStepM);
		return O;
	}

	int32 InfraMain(const FString& Params)
	{
		FString NetFile, GroundFile, OutDir, AuditFile;
		FParse::Value(*Params, TEXT("Network="), NetFile);
		FParse::Value(*Params, TEXT("Ground="), GroundFile);
		FParse::Value(*Params, TEXT("OutDir="), OutDir);
		const bool bAudit = FParse::Value(*Params, TEXT("Audit="), AuditFile) && !AuditFile.IsEmpty();
		if (NetFile.IsEmpty() || GroundFile.IsEmpty() || (OutDir.IsEmpty() && !bAudit))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=Infra -Network=<net_prepared.json> -Ground=<carved.r16> -OutDir=<folder> [-Region=<id>] [-Root=<project root>] [-Controls= -Pois= -Rail= -Villages=] [-NoToll] [-NoStation] [-Gate]  |  -Task=Infra -Audit=<infra_manifest.json> -Network=.. -Ground=.."));
			return 2;
		}
		const HtsInfra::Options O = OptionsOf(Params, FPaths::ConvertRelativePathToFull(NetFile), FPaths::ConvertRelativePathToFull(GroundFile), OutDir.IsEmpty() ? OutDir : FPaths::ConvertRelativePathToFull(OutDir));
		if (bAudit)
		{
			HtsSigns::AuditReport Rep;
			if (!HtsInfra::Audit(O, Utf8(FPaths::ConvertRelativePathToFull(AuditFile)), Rep, &LogInfra)) return 3;
			UE_LOG(LogHtsWorldGen, Log, TEXT("---- acceptance tests of the infrastructure (%d plazas and stations)"), Rep.Signs);
			LogInfra(HtsSigns::AuditTable(Rep));
			if (!OutDir.IsEmpty()) { const FString Out = FPaths::ConvertRelativePathToFull(OutDir); IFileManager::Get().MakeDirectory(*Out, true); FFileHelper::SaveStringToFile(Tc(HtsSigns::AuditJson(Rep)), *(Out / TEXT("infra_audit.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM); }
			return Rep.CriticalFailed() == 0 ? 0 : 5;
		}
		HtsInfra::Result R;
		if (!HtsInfra::Run(O, R, &LogInfra)) { UE_LOG(LogHtsWorldGen, Error, TEXT("infra: %s"), *Tc(R.Error)); return 3; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("infra: %d toll sites (%d placed, %d not), %d stations (%d placed, %d not), %lld instances, written to %s in %.1f s; acceptance tests: %d failed, %d of them critical"),
			R.TollSites, R.TollPlaced, R.TollUnplaced, R.StationNodes, R.StationsPlaced, R.StationsUnplaced, R.Instances, *Tc(O.OutDir), R.Seconds, R.AuditFailed, R.AuditCritical);
		if (!R.MissingMeshes.empty()) UE_LOG(LogHtsWorldGen, Warning, TEXT("infra: %d meshes used by the instances have no FBX in the kits (first: %s): the level import skips them"), static_cast<int32>(R.MissingMeshes.size()), *Tc(R.MissingMeshes.front()));
		return ((R.AuditCritical > 0 || !R.MissingMeshes.empty()) && FParse::Param(*Params, TEXT("Gate"))) ? 5 : 0;
	}

	FHtsCommandRegistrar GInfra(TEXT("Infra"), &InfraMain);
}
