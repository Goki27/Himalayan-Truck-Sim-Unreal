#include "HtsBuildingGenerate.h"

#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenCore.h"
#include "HtsWorldGenSettings.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

FHtsBuildingGenerateOptions FHtsBuildingGenerator::DefaultOptions()
{
	FHtsBuildingGenerateOptions O;
	const UHtsWorldGenSettings* Settings = GetDefault<UHtsWorldGenSettings>();
	const FString Gen = Settings ? Settings->GeneratedFolder() : FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Generated"));
	const FString Reg = Settings ? Settings->RegionsFolder() : FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Regions/kumaon"));
	O.NetworkFile = Gen / TEXT("kumaon_roads_prepared.json");
	O.GroundFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/kumaon_carved_cpp.r16"));
	O.BaseFile = Gen / TEXT("kumaon_base.r16");
	O.InputsDir = Gen;
	O.PlacesFile = Reg / TEXT("building_places.json");
	O.KitsFile = Reg / TEXT("building_kits.json");
	O.PoisFile = Reg / TEXT("building_pois.json");
	O.OutFile = Reg / TEXT("villages_instances.json");
	O.OutGroundFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/kumaon_carved_buildings.r16"));
	O.ReportFile = Reg / TEXT("buildings_report.json");
	O.QualityFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/buildings_quality.json"));
	if (Settings)
	{
		Settings->ApplyTo(O.Place);
		auto Take = [](const FFilePath& P, FString& Dst) { if (!P.FilePath.IsEmpty()) Dst = FPaths::ConvertRelativePathToFull(P.FilePath); };
		Take(Settings->BuildingPlaces, O.PlacesFile);
		Take(Settings->BuildingKits, O.KitsFile);
		Take(Settings->BuildingPois, O.PoisFile);
		Take(Settings->BuildingNetwork, O.NetworkFile);
		Take(Settings->BuildingGround, O.GroundFile);
		Take(Settings->BuildingsOutput, O.OutFile);
		if (!Settings->InputsDirectory.Path.IsEmpty()) O.InputsDir = FPaths::ConvertRelativePathToFull(Settings->InputsDirectory.Path);
		if (!Settings->BaseHeightmap.FilePath.IsEmpty()) O.BaseFile = FPaths::ConvertRelativePathToFull(Settings->BaseHeightmap.FilePath);
		double Lat = 0.0, Lon = 0.0;
		if (Settings->RegionCentre(Lat, Lon)) { O.Geo.Lat0 = Lat; O.Geo.Lon0 = Lon; O.Geo.Update(); }
	}
	return O;
}

void FHtsBuildingGenerator::ParseOptions(const FString& Params, FHtsBuildingGenerateOptions& O)
{
	auto Path = [&Params](const TCHAR* Key, FString& Dst) { FString V; if (FParse::Value(*Params, Key, V) && !V.IsEmpty()) Dst = FPaths::ConvertRelativePathToFull(V); };
	Path(TEXT("Network="), O.NetworkFile);
	Path(TEXT("Ground="), O.GroundFile);
	Path(TEXT("Base="), O.BaseFile);
	Path(TEXT("Inputs="), O.InputsDir);
	Path(TEXT("Places="), O.PlacesFile);
	Path(TEXT("Kits="), O.KitsFile);
	Path(TEXT("Pois="), O.PoisFile);
	Path(TEXT("Out="), O.OutFile);
	Path(TEXT("OutGround="), O.OutGroundFile);
	Path(TEXT("WallsOut="), O.WallsOut);
	Path(TEXT("Report="), O.ReportFile);
	Path(TEXT("QualityOut="), O.QualityFile);
	O.Place.ParseParams(Params);
}

bool FHtsBuildingGenerator::Run(const FHtsBuildingGenerateOptions& Opt, FHtsBuildingGenerateResult& Out, FString& OutError)
{
	const double T0 = FPlatformTime::Seconds();
	auto Stage = [&](const TCHAR* Name, double Fraction) -> bool
	{
		if (Opt.OnProgress) Opt.OnProgress(Name, Fraction);
		if (Opt.Cancel && Opt.Cancel->load()) { OutError = TEXT("cancelled"); return false; }
		return true;
	};
	Out = FHtsBuildingGenerateResult();
	if (!Stage(TEXT("Reading the data"), 0.0)) return false;

	FHtsRoadNetwork NetOwn;
	const FHtsRoadNetwork* Net = Opt.NetworkIn;
	if (!Net)
	{
		if (!NetOwn.LoadJson(Opt.NetworkFile, OutError)) return false;
		Net = &NetOwn;
	}
	FHtsCarveInputs WaterOwn;
	const FHtsCarveInputs* Water = Opt.WaterIn;
	if (!Water)
	{
		if (!WaterOwn.LoadDirectory(Opt.InputsDir, OutError)) return false;
		Water = &WaterOwn;
	}
	FHtsHeightField GroundOwn, NaturalOwn;
	const FHtsHeightField* Ground = Opt.GroundIn;
	if (!Ground)
	{
		if (!FHtsHeightField::LoadR16(Opt.GroundFile, Opt.Geo, GroundOwn, OutError)) return false;
		Ground = &GroundOwn;
	}
	const FHtsHeightField* Natural = Opt.NaturalIn;
	if (!Natural && !Opt.BaseFile.IsEmpty() && IFileManager::Get().FileExists(*Opt.BaseFile))
	{
		FString Ignore;
		if (FHtsHeightField::LoadR16(Opt.BaseFile, Opt.Geo, NaturalOwn, Ignore)) Natural = &NaturalOwn;
		else UE_LOG(LogHtsWorldGen, Warning, TEXT("buildings: natural ground not read (%s): the cut and fill face rule is off"), *Ignore);
	}
	if (!Natural) UE_LOG(LogHtsWorldGen, Warning, TEXT("buildings: no natural ground: buildings may stand on cut and fill faces of the road carve"));

	FHtsBuildingInputs In;
	In.Geo = Opt.Geo;
	In.Net = Net; In.Water = Water; In.Ground = Ground; In.Natural = Natural;
	if (Opt.KitsIn) In.Kits = *Opt.KitsIn;
	else if (IFileManager::Get().FileExists(*Opt.KitsFile)) { if (!In.LoadKits(Opt.KitsFile, OutError)) return false; }
	else
	{
		In.Kits = FHtsBuildingInputs::DefaultKits();
		UE_LOG(LogHtsWorldGen, Log, TEXT("buildings: no kit file %s: the six buildings of the Indian pack"), *Opt.KitsFile);
	}
	if (Opt.PlacesIn) In.Places = *Opt.PlacesIn;
	else if (!In.LoadPlaces(Opt.PlacesFile, OutError)) return false;
	if (Opt.PoisIn) In.Pois = *Opt.PoisIn;
	else if (!Opt.PoisFile.IsEmpty() && IFileManager::Get().FileExists(*Opt.PoisFile) && !In.LoadPois(Opt.PoisFile, OutError)) return false;
	UE_LOG(LogHtsWorldGen, Log, TEXT("buildings: %d roads, %d places, %d kits, %d marketplaces"), Net->Roads.Num(), In.Places.Num(), In.Kits.Num(), In.Pois.Num());

	if (!Stage(TEXT("Placing the buildings"), 0.15)) return false;
	const bool bPlaced = FHtsBuildingPlacer::Place(In, Opt.Place, Out.Result, OutError, [&](double F) -> bool
	{
		if (Opt.OnProgress) Opt.OnProgress(TEXT("Placing the buildings"), 0.15 + 0.6 * F);
		return !(Opt.Cancel && Opt.Cancel->load());
	});
	if (!bPlaced) return false;

	if (!Stage(TEXT("Checking the buildings"), 0.8)) return false;
	FHtsBuildingAudit::Run(In, Opt.Place, Out.Result);
	TArray<FString> Lines;
	Out.Result.Acceptance.Table().ParseIntoArrayLines(Lines);
	UE_LOG(LogHtsWorldGen, Log, TEXT("---- buildings acceptance tests"));
	for (const FString& L : Lines) { UE_LOG(LogHtsWorldGen, Log, TEXT("%s"), *L); }
	Out.Result.Quality.SortWorstFirst();
	Out.Result.Quality.Geo = Opt.Geo;
	Out.Result.Quality.Header = Out.Result.Stats.ToString();
	Out.Kits = In.Kits;

	if (!Stage(TEXT("Writing the result"), 0.92)) return false;
	if (!Opt.OutFile.IsEmpty() && !Out.Result.WriteInstancesJson(In.Kits, Opt.OutFile, OutError)) return false;
	if (!Opt.OutGroundFile.IsEmpty() && Out.Result.FinalGround.IsValid())
	{
		TArray<uint16> U16;
		FHtsCarver::ToU16(Out.Result.FinalGround->Raw(), Opt.Geo, U16);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Opt.OutGroundFile), true);
		if (!FHtsCarver::SaveR16(Opt.OutGroundFile, U16, OutError)) return false;
		UE_LOG(LogHtsWorldGen, Log, TEXT("buildings: ground with the shelves written to %s"), *Opt.OutGroundFile);
	}
	if (!Opt.WallsOut.IsEmpty() && Out.Result.Walls.IsValid())
	{
		FString WallError;
		if (Out.Result.Walls->WriteHrc(Opt.WallsOut, WallError)) { UE_LOG(LogHtsWorldGen, Log, TEXT("buildings: retaining walls written to %s (%d triangles)"), *Opt.WallsOut, Out.Result.Walls->TriangleCount()); }
		else { UE_LOG(LogHtsWorldGen, Warning, TEXT("buildings: walls not written: %s"), *WallError); }
	}
	if (!Opt.ReportFile.IsEmpty()) Out.Result.WriteReportJson(In.Kits, Opt.ReportFile);
	if (!Opt.QualityFile.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Opt.QualityFile), true);
		Out.Result.Quality.WriteJson(Opt.QualityFile);
		Out.Result.Quality.WriteMarkdown(FPaths::ChangeExtension(Opt.QualityFile, TEXT("md")));
		Out.Result.Acceptance.WriteJson(FPaths::ChangeExtension(Opt.QualityFile, TEXT("tests.json")));
	}
	Stage(TEXT("Done"), 1.0);
	Out.Seconds = FPlatformTime::Seconds() - T0;
	UE_LOG(LogHtsWorldGen, Log, TEXT("buildings: done in %.1f s: %s"), Out.Seconds, *Out.Result.Stats.ToString());
	return true;
}

namespace
{
	/** -Task=Buildings [-Network=..] [-Ground=..] [-Base=..] [-Inputs=<folder>] [-Places=..] [-Kits=..] [-Pois=..] [-Out=<villages_instances.json>] [-Report=..] [-QualityOut=..] [-BuildSeed=7 -BuildDensity=1 ...] */
	int32 BuildingsMain(const FString& Params)
	{
		FHtsBuildingGenerateOptions Opt = FHtsBuildingGenerator::DefaultOptions();
		FHtsBuildingGenerator::ParseOptions(Params, Opt);
		FHtsBuildingGenerateResult R;
		FString Error;
		if (!FHtsBuildingGenerator::Run(Opt, R, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("buildings: %s"), *Error); return 3; }
		if (FParse::Param(*Params, TEXT("Gate")) && R.Result.Acceptance.CriticalFailed() > 0) { UE_LOG(LogHtsWorldGen, Error, TEXT("buildings: %d critical tests failed (gate)"), R.Result.Acceptance.CriticalFailed()); return 5; }
		return 0;
	}

	FHtsCommandRegistrar GBuildings(TEXT("Buildings"), &BuildingsMain);
}
