#include "HtsCellImport.h"
#include "HtsGenerate.h"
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
