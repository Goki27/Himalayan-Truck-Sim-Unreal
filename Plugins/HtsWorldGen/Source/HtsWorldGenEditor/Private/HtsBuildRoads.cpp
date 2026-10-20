#include "HtsCellImport.h"
#include "HtsGeoRef.h"
#include "HtsHeightField.h"
#include "HtsMeshCells.h"
#include "HtsRoadAudit.h"
#include "HtsRoadMesher.h"
#include "HtsRoadNetwork.h"
#include "HtsWorldGenCore.h"
#include "HtsWorldGenEditor.h"
#include "Misc/Paths.h"

void FHtsWorldGenEditorModule::BuildRoads(const TArray<FString>& Args)
{
	const double T0 = FPlatformTime::Seconds();
	const FString Gen = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Generated"));
	const FString NetFile = Args.Num() > 0 ? Args[0] : Gen / TEXT("kumaon_roads.json");
	const FString CarvedFile = Args.Num() > 1 ? Args[1] : Gen / TEXT("kumaon_carved.r16");
	const FHtsGeoRef Geo;
	FHtsRoadNetwork Net;
	FString Error;
	if (!Net.LoadJson(NetFile, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("build roads: %s"), *Error); return; }
	FHtsHeightField Ground;
	if (!FHtsHeightField::LoadR16(CarvedFile, Geo, Ground, Error)) UE_LOG(LogHtsWorldGen, Warning, TEXT("build roads: no ground for the aprons (%s)"), *Error);
	FHtsMeshCells Cells(Geo);
	FHtsMesherStats Stats;
	FHtsRoadMesher::Build(Net, Geo, &Ground, FHtsMesherOptions(), Cells, Stats);
	FHtsHealStats Heal;
	FHtsRoadAudit::Heal(Cells, FHtsHealOptions(), Heal);
	UE_LOG(LogHtsWorldGen, Log, TEXT("build roads: heal: %s"), *Heal.ToString());
	FHtsCellImporter::Import(Cells, FHtsImportSettings());
	UE_LOG(LogHtsWorldGen, Log, TEXT("build roads: done in %.1f s"), FPlatformTime::Seconds() - T0);
}
