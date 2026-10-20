#include "HtsCellImport.h"
#include "HtsGenerate.h"
#include "HtsGeoRef.h"
#include "HtsMeshCells.h"
#include "HtsWorldGenCore.h"
#include "HtsWorldGenEditor.h"
#include "Misc/Paths.h"

void FHtsWorldGenEditorModule::BuildRoads(const TArray<FString>& Args)
{
	const double T0 = FPlatformTime::Seconds();
	FHtsGenerateOptions Opt = FHtsGenerator::DefaultOptions();
	FString Params;
	for (const FString& A : Args) Params += A + TEXT(" ");
	FHtsGenerator::ParseOptions(Params, Opt);
	FHtsGenerateResult R;
	FString Error;
	if (!FHtsGenerator::Run(Opt, R, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("build roads: %s"), *Error); return; }
	FHtsCellImporter::Import(*R.Cells, FHtsImportSettings());
	UE_LOG(LogHtsWorldGen, Log, TEXT("build roads: done in %.1f s (carved ground: %s)"), FPlatformTime::Seconds() - T0, *Opt.OutR16);
}

void FHtsWorldGenEditorModule::ImportCells(const TArray<FString>& Args)
{
	const double T0 = FPlatformTime::Seconds();
	const FString Dir = FPaths::ConvertRelativePathToFull(Args.Num() > 0 ? Args[0] : FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/cells"));
	const FHtsGeoRef Geo;
	FHtsMeshCells Cells(Geo);
	FString Error;
	if (!Cells.ReadHrc(Dir, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("import cells: %s"), *Error); return; }
	const int32 N = FHtsCellImporter::Import(Cells, FHtsImportSettings());
	UE_LOG(LogHtsWorldGen, Log, TEXT("import cells: %d meshes from %s in %.1f s"), N, *Dir, FPlatformTime::Seconds() - T0);
}
