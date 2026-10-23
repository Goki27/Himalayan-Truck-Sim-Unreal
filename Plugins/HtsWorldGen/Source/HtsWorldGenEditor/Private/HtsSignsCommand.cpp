#include "HtsSignsCommand.h"
#include "HtsSigns.h"
#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenCore.h"
#include "HtsWorldGenSettings.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

/**
 * -Task=Signs -Network=<net_prepared.json> -Ground=<carved.r16> -OutDir=<folder> [-Region=<id>] [-Lat0= -Lon0=] [-Root=<project root with Data/>] [-Osm=<folder>] [-Kit=<folder>] [-Regions=<regions.json>]
 *             [-Overrides=<json>] [-Rivers=<json>] [-Lakes=<json>] [-HindiCache=<json>] [-NoHindi] [-NoRouteMarkers] [-MinMainExits=1] [-MouthClear=12.5] [-MaxTurn=150] (0 and 180: like the Python) [-Graph=<road_graph.json>: the audit also checks the lines against the lane graph] [-KmScale=1] [-CellM=1000] [-BBox=x0,y0,x1,y1] [-Parts]
 * -Task=Signs -Compare=<signs_manifest.json> -With=<signs_manifest.json> [-Tol=0.05]       the same signs? (exit 0: yes)
 * -Task=Signs -Audit=<signs_manifest.json> -Network=<net_prepared.json> -Ground=<carved.r16> [-OutDir=<folder for signs_audit.json>] [the inputs of a run]      acceptance tests SG01-SG10 of a manifest on that network
 *                   (exit 5: a critical test failed). A run runs them on its own result (signs_audit.json); -Gate makes a critical failure exit 5.
 *
 * The direction boards, town entry boards and route shields of a region, planned on the final road network (C++ port of Tools/roads/gen_sign_manifest.py, which stays the reference: on the same
 * inputs the two write the same instances). -Task=Generate -Signs [-SignsOut=<folder>] runs it right after the whole-map run, on the network and ground that run wrote (needs -DumpNetwork and -OutR16).
 * Everything not named is looked for under -Root (default: the project folder): Data/Regions/regions.json, Data/Regions/<region>/signs_overrides.json + hindi_cache.json, Data/Raw/osm/<region>,
 * Data/Furniture/SignKit, Data/Generated[/<region>] (rivers, lakes), Tools/blender/hindi_outlines.ps1 (shapes the Hindi words that the cache does not hold yet; Windows only).
 */
namespace
{
	std::string Utf8(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
	FString Tc(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }

	/** One log line per line of the message (the stage logs tables as one text). */
	void LogSigns(const std::string& Message)
	{
		TArray<FString> Lines;
		Tc(Message).ParseIntoArrayLines(Lines);
		for (const FString& L : Lines) { UE_LOG(LogHtsWorldGen, Log, TEXT("signs: %s"), *L.Left(1500)); }
	}

	int32 SignsMain(const FString& Params)
	{
		FString A, B;
		if (FParse::Value(*Params, TEXT("Compare="), A) && FParse::Value(*Params, TEXT("With="), B))
		{
			double Tol = 0.05;
			FParse::Value(*Params, TEXT("Tol="), Tol);
			const int Diffs = HtsSigns::Compare(Utf8(FPaths::ConvertRelativePathToFull(A)), Utf8(FPaths::ConvertRelativePathToFull(B)), Tol, [](const std::string& L) { UE_LOG(LogHtsWorldGen, Log, TEXT("signs compare: %s"), *Tc(L)); });
			return Diffs == 0 ? 0 : (Diffs < 0 ? 3 : 5);
		}
		FString NetFile, GroundFile, OutDir, AuditFile;
		FParse::Value(*Params, TEXT("Network="), NetFile);
		FParse::Value(*Params, TEXT("Ground="), GroundFile);
		FParse::Value(*Params, TEXT("OutDir="), OutDir);
		if (FParse::Value(*Params, TEXT("Audit="), AuditFile) && !AuditFile.IsEmpty())
			return HtsAuditSignsStage(Params, FPaths::ConvertRelativePathToFull(AuditFile), FPaths::ConvertRelativePathToFull(NetFile), FPaths::ConvertRelativePathToFull(GroundFile), OutDir.IsEmpty() ? OutDir : FPaths::ConvertRelativePathToFull(OutDir));
		if (NetFile.IsEmpty() || GroundFile.IsEmpty() || OutDir.IsEmpty())
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=Signs -Network=<net_prepared.json> -Ground=<carved.r16> -OutDir=<folder> [-Region=<id>] [-Lat0= -Lon0=] [-Root=<project root>] [-Osm=..] [-Kit=..] [-NoHindi] [-NoRouteMarkers]  |  -Task=Signs -Compare=<a.json> -With=<b.json> [-Tol=0.05]"));
			return 2;
		}
		return HtsRunSignsStage(Params, FPaths::ConvertRelativePathToFull(NetFile), FPaths::ConvertRelativePathToFull(GroundFile), FPaths::ConvertRelativePathToFull(OutDir));
	}

	FHtsCommandRegistrar GSigns(TEXT("Signs"), &SignsMain);
}

namespace
{
	/** The options of a run from the command line; every folder not named is looked for under -Root. */
	HtsSigns::Options OptionsOf(const FString& Params, const FString& NetFile, const FString& GroundFile, const FString& OutDir)
	{
		const UHtsWorldGenSettings* Settings = GetDefault<UHtsWorldGenSettings>();
		FString Root = FPaths::ProjectDir(), Region = Settings ? Settings->Region : FString();
		FParse::Value(*Params, TEXT("Root="), Root);
		FParse::Value(*Params, TEXT("Region="), Region);
		if (Region.IsEmpty()) Region = TEXT("uttarakhand");
		Root = FPaths::ConvertRelativePathToFull(Root);
		auto Path = [&](const TCHAR* Key, const FString& Default) { FString V; return (FParse::Value(*Params, Key, V) && !V.IsEmpty()) ? FPaths::ConvertRelativePathToFull(V) : Default; };
		const FString Regions = Root / TEXT("Data/Regions");
		HtsSigns::Options O;
		O.Region = Utf8(Region);
		O.RegionsJson = Utf8(Path(TEXT("Regions="), Regions / TEXT("regions.json")));
		O.NetFile = Utf8(NetFile);
		O.GroundFile = Utf8(GroundFile);
		O.OutDir = Utf8(OutDir);
		O.OsmDir = Utf8(Path(TEXT("Osm="), Root / TEXT("Data/Raw/osm") / Region));
		O.KitDir = Utf8(Path(TEXT("Kit="), Root / TEXT("Data/Furniture/SignKit")));
		O.GeneratedDir = Utf8(Path(TEXT("Generated="), Root / TEXT("Data/Generated")));
		O.OverridesFile = Utf8(Path(TEXT("Overrides="), Regions / Region / TEXT("signs_overrides.json")));
		O.RiversFile = Utf8(Path(TEXT("Rivers="), FString()));
		O.LakesFile = Utf8(Path(TEXT("Lakes="), FString()));
		O.HindiCacheFile = Utf8(Path(TEXT("HindiCache="), Regions / Region / TEXT("hindi_cache.json")));
		O.ShapeScript = Utf8(Path(TEXT("ShapeScript="), Root / TEXT("Tools/blender/hindi_outlines.ps1")));
		if (FParse::Value(*Params, TEXT("Lat0="), O.Lat0) | FParse::Value(*Params, TEXT("Lon0="), O.Lon0)) O.HaveCenter = true;     // a build copy whose settings do not hold the region
		O.Hindi = !FParse::Param(*Params, TEXT("NoHindi"));
		O.NoRouteMarkers = FParse::Param(*Params, TEXT("NoRouteMarkers"));
		O.WithParts = FParse::Param(*Params, TEXT("Parts"));
		FParse::Value(*Params, TEXT("MinMainExits="), O.MinMainExits);
		FParse::Value(*Params, TEXT("MouthClear="), O.MouthClear);
		FParse::Value(*Params, TEXT("MaxTurn="), O.MaxTurnDeg);
		O.GraphFile = Utf8(Path(TEXT("Graph="), FString()));
		FParse::Value(*Params, TEXT("KmScale="), O.KmScale);
		FParse::Value(*Params, TEXT("CellM="), O.CellM);
		FString BBox;
		if (FParse::Value(*Params, TEXT("BBox="), BBox))
		{
			TArray<FString> P;
			BBox.ParseIntoArray(P, TEXT(","));
			if (P.Num() == 4) { O.HaveBBox = true; for (int32 I = 0; I < 4; ++I) O.BBox[I] = FCString::Atod(*P[I]); }
		}
		return O;
	}
}

int32 HtsRunSignsStage(const FString& Params, const FString& NetFile, const FString& GroundFile, const FString& OutDir)
{
	const HtsSigns::Options O = OptionsOf(Params, NetFile, GroundFile, OutDir);
	HtsSigns::Result R;
	const bool bOk = HtsSigns::Run(O, R, &LogSigns);
	if (!bOk) { UE_LOG(LogHtsWorldGen, Error, TEXT("signs: %s"), *Tc(R.Error)); return 3; }
	UE_LOG(LogHtsWorldGen, Log, TEXT("signs: %d direction boards, %d town boards, %d route shields, %lld instances, %d not placed, written to %s in %.1f s; acceptance tests of the signs: %d failed, %d of them critical"), R.Dir, R.Town, R.Route, R.Instances, R.Unplaced, *OutDir, R.Seconds, R.AuditFailed, R.AuditCritical);
	if (!R.MissingMeshes.empty()) UE_LOG(LogHtsWorldGen, Warning, TEXT("signs: %d kit meshes used by the signs have no FBX in the kit folder (first: %s): the level import skips them"), static_cast<int32>(R.MissingMeshes.size()), *Tc(R.MissingMeshes[0]));
	return ((R.AuditCritical > 0 || !R.MissingMeshes.empty()) && FParse::Param(*Params, TEXT("Gate"))) ? 5 : 0;
}

int32 HtsAuditSignsStage(const FString& Params, const FString& ManifestFile, const FString& NetFile, const FString& GroundFile, const FString& OutDir)
{
	if (NetFile.IsEmpty() || GroundFile.IsEmpty()) { UE_LOG(LogHtsWorldGen, Error, TEXT("signs audit: needs -Network= and -Ground=")); return 2; }
	const HtsSigns::Options O = OptionsOf(Params, NetFile, GroundFile, OutDir);
	HtsSigns::AuditReport Rep;
	if (!HtsSigns::Audit(O, Utf8(ManifestFile), Rep, &LogSigns)) return 3;
	UE_LOG(LogHtsWorldGen, Log, TEXT("---- acceptance tests of the signs (%d boards)"), Rep.Signs);
	TArray<FString> Lines;
	Tc(HtsSigns::AuditTable(Rep)).ParseIntoArrayLines(Lines);
	for (const FString& L : Lines) { UE_LOG(LogHtsWorldGen, Log, TEXT("%s"), *L); }
	if (!OutDir.IsEmpty()) { IFileManager::Get().MakeDirectory(*OutDir, true); FFileHelper::SaveStringToFile(Tc(HtsSigns::AuditJson(Rep)), *(OutDir / TEXT("signs_audit.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM); }
	return Rep.CriticalFailed() == 0 ? 0 : 5;
}

namespace
{
	/** The options of the gantry stage from the command line (the shared ones like the sign stage, then the gantry's own). */
	HtsSigns::GantryOptions GantryOptionsOf(const FString& Params, const FString& NetFile, const FString& GroundFile, const FString& OutDir, const FString& ManifestFile)
	{
		HtsSigns::GantryOptions Go;
		Go.Base = OptionsOf(Params, NetFile, GroundFile, OutDir);
		FString Root = FPaths::ProjectDir(), Region = Tc(Go.Base.Region);
		FParse::Value(*Params, TEXT("Root="), Root);
		Root = FPaths::ConvertRelativePathToFull(Root);
		auto Path = [&](const TCHAR* Key, const FString& Default) { FString V; return (FParse::Value(*Params, Key, V) && !V.IsEmpty()) ? FPaths::ConvertRelativePathToFull(V) : Default; };
		Go.ManifestFile = Utf8(Path(TEXT("Manifest="), ManifestFile));
		Go.GantryKitDir = Utf8(Path(TEXT("GantryKit="), Root / TEXT("Data/Furniture/GantryKit")));
		Go.VillagesFile = Utf8(Path(TEXT("Villages="), Root / TEXT("Data/Regions") / Region / TEXT("villages_instances.json")));
		Go.NoBuildings = FParse::Param(*Params, TEXT("NoBuildings"));
		FParse::Value(*Params, TEXT("Max="), Go.Max);
		FParse::Value(*Params, TEXT("PerCity="), Go.PerCity);
		FParse::Value(*Params, TEXT("PerJunction="), Go.PerJunction);
		FParse::Value(*Params, TEXT("Radius="), Go.Radius);
		FParse::Value(*Params, TEXT("RadiusOther="), Go.RadiusOther);
		FParse::Value(*Params, TEXT("Spacing="), Go.Spacing);
		FParse::Value(*Params, TEXT("BetweenR="), Go.BetweenR);
		FParse::Value(*Params, TEXT("K="), Go.K);
		return Go;
	}
}

int32 HtsRunGantriesStage(const FString& Params, const FString& NetFile, const FString& GroundFile, const FString& OutDir, const FString& ManifestFile)
{
	const HtsSigns::GantryOptions Go = GantryOptionsOf(Params, NetFile, GroundFile, OutDir, ManifestFile);
	HtsSigns::GantryResult R;
	if (!HtsSigns::RunGantries(Go, R, &LogSigns)) { UE_LOG(LogHtsWorldGen, Error, TEXT("gantries: %s"), *Tc(R.Error)); return 3; }
	UE_LOG(LogHtsWorldGen, Log, TEXT("gantries: %d gantries, %lld instances (%d approaches near a city, %d with a spot), written to %s in %.1f s; acceptance tests of the gantries: %d failed, %d of them critical"), R.Gantries, R.Instances, R.Candidates, R.WithSpot, *OutDir, R.Seconds, R.AuditFailed, R.AuditCritical);
	if (!R.MissingMeshes.empty()) UE_LOG(LogHtsWorldGen, Warning, TEXT("gantries: %d meshes used by the gantries have no FBX in the kits (first: %s): the level import skips them"), static_cast<int32>(R.MissingMeshes.size()), *Tc(R.MissingMeshes[0]));
	return ((R.AuditCritical > 0 || !R.MissingMeshes.empty()) && FParse::Param(*Params, TEXT("Gate"))) ? 5 : 0;
}

namespace
{
	/**
	 * -Task=Gantries -Network=<net_prepared.json> -Ground=<carved.r16> -OutDir=<folder> [-Manifest=<signs_manifest.json>] [-Villages=<villages_instances.json>] [-GantryKit=<folder>] [-Max=30 -PerCity=3 -PerJunction=1 -Radius=2000
	 *             -RadiusOther=1200 -Spacing=400 -BetweenR=8 -K=1.5 -NoBuildings] [-Graph=..] [-MaxTurn=150] [-Root=..] [-Region=..] [-Lat0= -Lon0=] [-Gate]
	 * -Task=Gantries -Audit=<gantry_manifest.json> -Network=.. -Ground=.. [-Manifest=<signs_manifest.json>] [-OutDir=<folder for gantry_audit.json>]       the acceptance tests GT01-GT08 of existing gantries on that network
	 *
	 * The overhead gantries (C++ port of Tools/roads/gen_gantries.py + gantry_core.py): they repeat the direction boards of the NH / SH approaches of the junctions near the big cities. The manifest of the roadside signs of the SAME
	 * network is read (-Manifest, default <OutDir>/signs_manifest.json): its boards are obstacles and the lines a gantry repeats are compared with them. -Task=Generate -Signs -Gantries runs both after the whole-map run.
	 */
	int32 GantriesMain(const FString& Params)
	{
		FString NetFile, GroundFile, OutDir, Manifest, AuditFile;
		FParse::Value(*Params, TEXT("Network="), NetFile);
		FParse::Value(*Params, TEXT("Ground="), GroundFile);
		FParse::Value(*Params, TEXT("OutDir="), OutDir);
		FParse::Value(*Params, TEXT("Manifest="), Manifest);
		if (NetFile.IsEmpty() || GroundFile.IsEmpty() || (OutDir.IsEmpty() && !FParse::Value(*Params, TEXT("Audit="), AuditFile)))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=Gantries -Network=<net_prepared.json> -Ground=<carved.r16> -OutDir=<folder> [-Manifest=<signs_manifest.json>] [-Villages=..] [-GantryKit=..] [-Max= -PerCity= -Spacing= -NoBuildings] [-Gate]  |  -Task=Gantries -Audit=<gantry_manifest.json> -Network=.. -Ground=.."));
			return 2;
		}
		NetFile = FPaths::ConvertRelativePathToFull(NetFile); GroundFile = FPaths::ConvertRelativePathToFull(GroundFile);
		if (FParse::Value(*Params, TEXT("Audit="), AuditFile) && !AuditFile.IsEmpty())
		{
			const FString Out = OutDir.IsEmpty() ? OutDir : FPaths::ConvertRelativePathToFull(OutDir);
			const HtsSigns::GantryOptions Go = GantryOptionsOf(Params, NetFile, GroundFile, Out, Manifest.IsEmpty() ? (Out / TEXT("signs_manifest.json")) : FPaths::ConvertRelativePathToFull(Manifest));
			HtsSigns::AuditReport Rep;
			if (!HtsSigns::AuditGantries(Go, Utf8(FPaths::ConvertRelativePathToFull(AuditFile)), Rep, &LogSigns)) return 3;
			UE_LOG(LogHtsWorldGen, Log, TEXT("---- acceptance tests of the gantries (%d gantries)"), Rep.Signs);
			LogSigns(HtsSigns::AuditTable(Rep));
			if (!Out.IsEmpty()) { IFileManager::Get().MakeDirectory(*Out, true); FFileHelper::SaveStringToFile(Tc(HtsSigns::AuditJson(Rep)), *(Out / TEXT("gantry_audit.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM); }
			return Rep.CriticalFailed() == 0 ? 0 : 5;
		}
		const FString Out = FPaths::ConvertRelativePathToFull(OutDir);
		return HtsRunGantriesStage(Params, NetFile, GroundFile, Out, Manifest.IsEmpty() ? (Out / TEXT("signs_manifest.json")) : FPaths::ConvertRelativePathToFull(Manifest));
	}

	FHtsCommandRegistrar GGantries(TEXT("Gantries"), &GantriesMain);
}
