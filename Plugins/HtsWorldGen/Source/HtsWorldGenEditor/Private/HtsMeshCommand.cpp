#include "HtsWorldGenCommandlet.h"

#include "HtsGeoRef.h"
#include "HtsHeightField.h"
#include "HtsMeshCells.h"
#include "HtsRoadAudit.h"
#include "HtsRoadMesher.h"
#include "HtsRoadNetwork.h"
#include "HtsWorldGenCore.h"
#include "HtsWorldGenSettings.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{
	/** -Task=BuildMeshes -Network=<json> -Carved=<carved.r16> -OutDir=<folder for the .hrc cells> [-NoCondition] [-NoPads] */
	int32 BuildMeshesMain(const FString& Params)
	{
		const FString Gen = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Generated"));
		FString NetFile = Gen / TEXT("kumaon_roads.json"), CarvedFile = Gen / TEXT("kumaon_carved.r16"), OutDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Saved/HtsWorldGen/cells"));
		FParse::Value(*Params, TEXT("Network="), NetFile);
		FParse::Value(*Params, TEXT("Carved="), CarvedFile);
		FParse::Value(*Params, TEXT("OutDir="), OutDir);
		const FHtsGeoRef Geo;
		FHtsRoadNetwork Net;
		FString Error;
		if (!Net.LoadJson(NetFile, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("%s"), *Error); return 3; }
		FHtsHeightField Ground;
		if (!FHtsHeightField::LoadR16(CarvedFile, Geo, Ground, Error)) { UE_LOG(LogHtsWorldGen, Warning, TEXT("no ground for the aprons (%s)"), *Error); }
		FHtsMesherOptions Opt;
		Opt.bCondition = !FParse::Param(*Params, TEXT("NoCondition"));
		Opt.bPads = !FParse::Param(*Params, TEXT("NoPads"));
		Opt.Duplicates.bEnabled = !FParse::Param(*Params, TEXT("NoDuplicates"));
		Opt.Snap.bEnabled = !FParse::Param(*Params, TEXT("NoSnap"));
		Opt.Stubs.bEnabled = !FParse::Param(*Params, TEXT("NoStubs"));
		Opt.Merge.bFillets = !FParse::Param(*Params, TEXT("NoFillets"));
		Opt.Topology.bEnabled = !FParse::Param(*Params, TEXT("NoTopology"));
		Opt.Collapse.bEnabled = !FParse::Param(*Params, TEXT("NoCollapse"));
		Opt.Merge.bEnabled = !FParse::Param(*Params, TEXT("NoMerge"));
		Opt.Link.bEnabled = !FParse::Param(*Params, TEXT("NoLink"));
		if (const UHtsWorldGenSettings* Settings = GetDefault<UHtsWorldGenSettings>()) Settings->ApplyTo(Opt.Widen);
		Opt.Widen.bEnabled = !FParse::Param(*Params, TEXT("NoWiden"));
		FParse::Value(*Params, TEXT("WidthScale="), Opt.Widen.Scale);
		Opt.Stack.bEnabled = !FParse::Param(*Params, TEXT("NoStack"));
		Opt.bDeadEnds = !FParse::Param(*Params, TEXT("NoDeadEnds"));
		FHtsMeshCells Cells(Geo);
		FHtsMesherStats Stats;
		FHtsRoadNetwork Prepared;
		FHtsRoadMesher::Build(Net, Geo, &Ground, Opt, Cells, Stats, &Prepared);
		FString DumpFile;
		if (FParse::Value(*Params, TEXT("DumpNetwork="), DumpFile))
		{
			FString Err;
			Prepared.SaveJson(DumpFile, Err);
			UE_LOG(LogHtsWorldGen, Log, TEXT("prepared network written to %s %s"), *DumpFile, *Err);
		}
		const bool bAudit = FParse::Param(*Params, TEXT("Audit"));
		FString AuditOut = OutDir / TEXT("audit.json");
		FParse::Value(*Params, TEXT("AuditOut="), AuditOut);
		auto RunAudit = [&](const TCHAR* Label, const FString& File)
		{
			FHtsAuditOptions AuditOpt;
			FHtsAuditReport Report;
			FHtsRoadAudit::Run(Cells, &Prepared, AuditOpt, Report);
			TArray<FString> Lines;
			Report.Summary().ParseIntoArrayLines(Lines);
			UE_LOG(LogHtsWorldGen, Log, TEXT("---- %s"), Label);
			for (const FString& L : Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("%s"), *L);
			Report.WriteJson(File);
		};
		if (bAudit) RunAudit(TEXT("audit before healing"), AuditOut);
		if (FParse::Param(*Params, TEXT("Heal")))
		{
			FHtsHealOptions HealOpt;
			FHtsHealStats HealStats;
			FHtsRoadAudit::Heal(Cells, HealOpt, HealStats);
			UE_LOG(LogHtsWorldGen, Log, TEXT("heal: %s"), *HealStats.ToString());
			if (bAudit) RunAudit(TEXT("audit after healing"), AuditOut.Replace(TEXT(".json"), TEXT("_healed.json")));
		}
		const double T0 = FPlatformTime::Seconds();
		if (!Cells.WriteHrc(OutDir, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("%s"), *Error); return 4; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("%d cells, %d triangles written to %s in %.1f s"), Cells.CellCount(), Cells.TriangleCount(), *OutDir, FPlatformTime::Seconds() - T0);
		return 0;
	}

	FHtsCommandRegistrar GBuildMeshes(TEXT("BuildMeshes"), &BuildMeshesMain);
}
