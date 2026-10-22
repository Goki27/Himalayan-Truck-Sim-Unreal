#include "HtsGuard.h"
#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenSettings.h"
#include "HtsWorldGenCore.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

/**
 * -Task=Guard -Network=<net_prepared.json> -OutDir=<folder> [-Villages=<villages_instances.json>] [-Kits=<building_kits.json>] [-Signs=<signs_instances.json>] [-Gantry=<gantry_instances.json>] [-Forest=<folder>] [-Rocks=<folder>] [-Report=<json>]
 *
 * Reads the FINAL road network of a run and the final houses and writes copies of the tree and rock files (OutDir/forest, OutDir/rocks) without the trees and rocks that stand on a road, on a junction
 * surface, in a house or on a board; the houses that stand on a board or a gantry leg go too (OutDir/villages_instances.json). Then it measures the written files again with the same code (the audit has to
 * read zero). The report lists what was removed and why.
 */
namespace
{
	int32 GuardMain(const FString& Params)
	{
		const UHtsWorldGenSettings* Settings = GetDefault<UHtsWorldGenSettings>();
		const FString Regions = Settings ? Settings->RegionsFolder() : FString();
		const FString Gen = Settings ? Settings->GeneratedFolder() : FString();
		FString NetFile, VillagesFile = Regions / TEXT("villages_instances.json"), KitsFile = Regions / TEXT("building_kits.json"), SignsFile = Regions / TEXT("signs_instances.json"), GantryFile = Regions / TEXT("gantry_instances.json"), ForestDir = Gen / TEXT("forest"), RocksDir = Gen / TEXT("rocks"), OutDir, ReportFile;
		FParse::Value(*Params, TEXT("Network="), NetFile);
		FParse::Value(*Params, TEXT("Villages="), VillagesFile);
		FParse::Value(*Params, TEXT("Kits="), KitsFile);
		FParse::Value(*Params, TEXT("Signs="), SignsFile);
		FParse::Value(*Params, TEXT("Gantry="), GantryFile);
		FParse::Value(*Params, TEXT("Forest="), ForestDir);
		FParse::Value(*Params, TEXT("Rocks="), RocksDir);
		FParse::Value(*Params, TEXT("OutDir="), OutDir);
		FParse::Value(*Params, TEXT("Report="), ReportFile);
		if (NetFile.IsEmpty() || OutDir.IsEmpty())
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=Guard -Network=<net_prepared.json> -OutDir=<folder> [-Villages=..] [-Kits=..] [-Forest=<folder>] [-Rocks=<folder>] [-Report=<json>]"));
			return 2;
		}
		FString Error;
		FHtsRoadNetwork Net;
		if (!Net.LoadJson(NetFile, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("guard: %s"), *Error); return 3; }
		const FHtsGuardOptions Options;
		FHtsGuardStats Removed, After;
		TArray<FHtsGuardRect> Houses, Fixed;
		FHtsInstanceFile SignData;
		bool bSigns = false;
		if (FPaths::FileExists(SignsFile)) { bSigns = SignData.Load(SignsFile, Error); if (bSigns) FHtsGuard::SignRects(SignData, Options, Fixed); else UE_LOG(LogHtsWorldGen, Warning, TEXT("guard: %s"), *Error); }
		if (FPaths::FileExists(GantryFile)) { FHtsInstanceFile Gantry; if (Gantry.Load(GantryFile, Error)) FHtsGuard::GantryRects(Gantry, Options, Fixed); else UE_LOG(LogHtsWorldGen, Warning, TEXT("guard: %s"), *Error); }
		if (FPaths::FileExists(VillagesFile))
		{
			FHtsInstanceFile Villages;
			if (!Villages.Load(VillagesFile, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("guard: %s"), *Error); return 3; }
			FHtsBuildingInputs Inputs;
			Inputs.Kits = FHtsBuildingInputs::DefaultKits();
			if (FPaths::FileExists(KitsFile) && !Inputs.LoadKits(KitsFile, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("guard: %s"), *Error); return 3; }
			FHtsGuard::FilterHouses(Villages, Inputs.Kits, Fixed, Options, Removed);
			if (!Villages.Save(OutDir / TEXT("villages_instances.json"), Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("guard: %s"), *Error); return 4; }
			FHtsGuard::HouseRects(Villages, Inputs.Kits, Houses);
		}
		const int32 NHouses = Houses.Num();
		Houses.Append(Fixed);                                                  // boards and gantry legs are obstacles for trees and rocks too
		UE_LOG(LogHtsWorldGen, Log, TEXT("guard: %d roads, %d junctions, %d houses kept (%lld of %lld removed for a board or gantry leg), %d boards / gantry legs"), Net.Roads.Num(), Net.Junctions.Num(), NHouses, Removed.HousesRemoved, Removed.Houses, Fixed.Num());
		FHtsGuard Guard;
		Guard.Build(Net, Houses, Options);
		if (bSigns)
		{
			Guard.FilterSigns(SignData, Removed);
			UE_LOG(LogHtsWorldGen, Log, TEXT("guard: %lld boards, %lld stand on a road or a junction surface and are removed"), Removed.Boards, Removed.BoardsRemoved);
			if (!SignData.Save(OutDir / TEXT("signs_instances.json"), Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("guard: %s"), *Error); return 4; }
		}

		TArray<FVector2d> StillThere;
		double Seconds = FPlatformTime::Seconds();
		auto Pass = [&](const FString& InDir, const FString& OutSub, bool bTrees) -> bool
		{
			TArray<FString> Files;
			IFileManager::Get().FindFiles(Files, *(InDir / TEXT("*.json")), true, false);
			Files.Sort();
			for (const FString& Name : Files)
			{
				FHtsInstanceFile F;
				if (!F.Load(InDir / Name, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("guard: %s"), *Error); return false; }
				Guard.FilterFile(F, bTrees, Removed);
				Guard.AuditFile(F, bTrees, After, &StillThere);
				if (!F.Save(OutDir / OutSub / Name, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("guard: %s"), *Error); return false; }
			}
			UE_LOG(LogHtsWorldGen, Log, TEXT("guard: %d files of %s done"), Files.Num(), *InDir);
			return true;
		};
		if (!Pass(ForestDir, TEXT("forest"), true)) return 4;
		if (!Pass(RocksDir, TEXT("rocks"), false)) return 4;
		Seconds = FPlatformTime::Seconds() - Seconds;
		const int64 Left = After.TreesOnRoad + After.TreesOnPad + After.TreesInHouse + After.RocksOnRoad + After.RocksOnPad + After.RocksInHouse;
		UE_LOG(LogHtsWorldGen, Log, TEXT("guard: done in %.1f s: %s; audit of the written files: %lld still in the way"), Seconds, *Removed.ToString(), Left);
		if (!ReportFile.IsEmpty())
		{
			FString J = FString::Printf(TEXT("{\"houses\":%lld,\"houses_removed\":%lld,\"boards\":%lld,\"boards_removed\":%lld,\"trees\":%lld,\"trees_removed\":%lld,\"trees_on_road\":%lld,\"trees_on_junction\":%lld,\"trees_in_house\":%lld,\"rocks\":%lld,\"rocks_removed\":%lld,\"rocks_on_road\":%lld,\"rocks_on_junction\":%lld,\"rocks_in_house\":%lld,\"audit_left\":%lld,\"seconds\":%.1f}"),
				Removed.Houses, Removed.HousesRemoved, Removed.Boards, Removed.BoardsRemoved, Removed.Trees, Removed.TreesOnRoad + Removed.TreesOnPad + Removed.TreesInHouse, Removed.TreesOnRoad, Removed.TreesOnPad, Removed.TreesInHouse,
				Removed.Rocks, Removed.RocksOnRoad + Removed.RocksOnPad + Removed.RocksInHouse, Removed.RocksOnRoad, Removed.RocksOnPad, Removed.RocksInHouse, Left, Seconds);
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(ReportFile), true);
			FFileHelper::SaveStringToFile(J, *ReportFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}
		return Left == 0 ? 0 : 5;
	}

	FHtsCommandRegistrar GGuard(TEXT("Guard"), &GuardMain);
}
