#include "HtsWorldGenCommandlet.h"

#include "HtsGeoRef.h"
#include "HtsHeightField.h"
#include "HtsMeshCells.h"
#include "HtsRoadMesher.h"
#include "HtsRoadNetwork.h"
#include "HtsWorldGenCore.h"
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
		FHtsMeshCells Cells(Geo);
		FHtsMesherStats Stats;
		FHtsRoadMesher::Build(Net, Geo, &Ground, Opt, Cells, Stats);
		const double T0 = FPlatformTime::Seconds();
		if (!Cells.WriteHrc(OutDir, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("%s"), *Error); return 4; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("%d cells, %d triangles written to %s in %.1f s"), Cells.CellCount(), Cells.TriangleCount(), *OutDir, FPlatformTime::Seconds() - T0);
		return 0;
	}

	FHtsCommandRegistrar GBuildMeshes(TEXT("BuildMeshes"), &BuildMeshesMain);
}
