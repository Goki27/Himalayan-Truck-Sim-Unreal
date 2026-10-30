#include "HtsCorridorOsm.h"
#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenCore.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{
	/** -Task=CorridorExtract -Pbf=<a.osm.pbf;b.osm.pbf> -Box=<south,west,north,east> -Out=<snapshot.json> : the OSM source snapshot of a box (every tag, versions, timestamps, tagged nodes). */
	int32 CorridorExtractMain(const FString& Params)
	{
		FString Pbf, Box, Out;
		if (!FParse::Value(*Params, TEXT("Pbf="), Pbf, false) || !FParse::Value(*Params, TEXT("Box="), Box, false) || !FParse::Value(*Params, TEXT("Out="), Out))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=CorridorExtract -Pbf=<a;b> -Box=<s,w,n,e> -Out=<file>"));
			return 1;
		}
		TArray<FString> Files, B;
		Pbf.ParseIntoArray(Files, TEXT(";"));
		Box.ParseIntoArray(B, TEXT(","));
		if (B.Num() != 4) { UE_LOG(LogHtsWorldGen, Error, TEXT("-Box needs 4 numbers")); return 1; }
		const double T0 = FPlatformTime::Seconds();
		FHtsCorridorOsm O; FString Err;
		if (!FHtsCorridorOsm::Extract(Files, FCString::Atod(*B[0]), FCString::Atod(*B[1]), FCString::Atod(*B[2]), FCString::Atod(*B[3]), O, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("corridor extract: %s"), *Err); return 3; }
		if (!O.SaveJson(Out, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("%s"), *Err); return 4; }
		int32 Tagged = 0; for (const FHtsOsmNodeRec& N : O.Nodes) Tagged += N.Tags.Num() > 0;
		for (const FHtsOsmFileMeta& F : O.Files) UE_LOG(LogHtsWorldGen, Log, TEXT("corridor extract: %s %lld bytes, modified %s, replication %s, %s"), *F.Path, F.Size, *F.Modified, F.ReplicationTimestamp ? *FDateTime::FromUnixTimestamp(F.ReplicationTimestamp).ToIso8601() : TEXT("-"), *F.WritingProgram);
		UE_LOG(LogHtsWorldGen, Log, TEXT("corridor extract: %d ways, %d nodes (%d tagged), %lld duplicate ways, %lld duplicate nodes, %.1f s -> %s"), O.Ways.Num(), O.Nodes.Num(), Tagged, O.DuplicateWays, O.DuplicateNodes, FPlatformTime::Seconds() - T0, *Out);
		return 0;
	}

	FHtsCommandRegistrar GCorridorExtract(TEXT("CorridorExtract"), &CorridorExtractMain);
}
