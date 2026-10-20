#include "HtsWorldGenEditor.h"

#include "Components/LineBatchComponent.h"
#include "Editor.h"
#include "Engine/World.h"
#include "HtsHeightmap.h"
#include "HtsRawNetwork.h"
#include "HtsOsm.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	UWorld* EditorWorld()
	{
		return GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	}
}

void FHtsWorldGenEditorModule::ClearOverlay()
{
	if (UWorld* World = EditorWorld())
	{
		if (ULineBatchComponent* LB = World->GetLineBatcher(UWorld::ELineBatcherType::WorldPersistent))
		{
			LB->Flush();
		}
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("road network overlay cleared"));
}

void FHtsWorldGenEditorModule::RunPhase1(const TArray<FString>& Args)
{
	const double T0 = FPlatformTime::Seconds();
	const FString ProjectDir = FPaths::ProjectDir();
	const FString OsmFile = Args.Num() > 0 ? Args[0] : FPaths::ConvertRelativePathToFull(ProjectDir / TEXT("Data/Raw/osm/roads.json"));
	const FString R16File = Args.Num() > 1 ? Args[1] : FPaths::ConvertRelativePathToFull(ProjectDir / TEXT("Data/Generated/kumaon_base.r16"));
	const FHtsGeoRef Geo;

	FHtsOsmData Osm;
	FString Error;
	if (!FHtsOsmReader::ReadOverpassJson(OsmFile, Osm, Error))
	{
		UE_LOG(LogHtsWorldGen, Error, TEXT("phase 1: %s"), *Error);
		return;
	}
	FHtsRawNetwork Net;
	Net.BuildRaw(Osm, Geo, FHtsRawNetworkOptions());
	const FString Stats = Net.Stats.ToJson(Geo);
	const FString StatsFile = FPaths::ConvertRelativePathToFull(ProjectDir / TEXT("Saved/HtsWorldGen/p1_stats.json"));
	FFileHelper::SaveStringToFile(Stats, *StatsFile);
	UE_LOG(LogHtsWorldGen, Log, TEXT("phase 1 statistics written to %s\n%s"), *StatsFile, *Stats);

	FHtsHeightmap Terrain;
	if (!Terrain.Load(R16File, Geo, Error))
	{
		UE_LOG(LogHtsWorldGen, Warning, TEXT("phase 1: no terrain (%s); the overlay is drawn at z = 0"), *Error);
	}
	else
	{
		const FVector2d Probes[3] = { FVector2d(1075.0, 1510.0), FVector2d(0.0, 0.0), FVector2d(-1700.0, 1100.0) };
		for (const FVector2d& P : Probes)
		{
			UE_LOG(LogHtsWorldGen, Log, TEXT("base terrain at game (%.0f, %.0f): z = %.3f m"), P.X, P.Y, Terrain.SampleZ(P.X, P.Y));
		}
	}

	UWorld* World = EditorWorld();
	if (!World)
	{
		UE_LOG(LogHtsWorldGen, Warning, TEXT("phase 1: no editor world, nothing drawn"));
		return;
	}
	ULineBatchComponent* LB = World->GetLineBatcher(UWorld::ELineBatcherType::WorldPersistent);
	if (!LB) return;
	LB->Flush();
	const double MinStepM = 3.0;                       // game metres between drawn points
	const double LiftM = 1.2;                          // the lines float this far above the ground
	TArray<FBatchedLine> Lines;
	for (const FHtsRawRoad& R : Net.Roads)
	{
		const FLinearColor Color = FHtsRoadClasses::Get(R.Cls).DebugColor;
		FVector Prev = FVector::ZeroVector;
		FVector2d PrevG(0, 0);
		bool bHavePrev = false;
		for (int32 i = 0; i < R.LatLon.Num(); ++i)
		{
			const FVector2d G = Geo.LatLonToGame(R.LatLon[i].X, R.LatLon[i].Y);
			const bool bLast = i == R.LatLon.Num() - 1;
			if (bHavePrev && !bLast && FVector2d::Distance(G, PrevG) < MinStepM) continue;
			const double Z = (Terrain.IsValid() ? Terrain.SampleZ(G.X, G.Y) : 0.0) + LiftM;
			const FVector P(G.X * 100.0, G.Y * 100.0, Z * 100.0);
			if (bHavePrev) Lines.Emplace(Prev, P, Color, -1.0f, 40.0f, SDPG_World);
			Prev = P; PrevG = G; bHavePrev = true;
		}
	}
	LB->DrawLines(MakeArrayView(Lines));
	UE_LOG(LogHtsWorldGen, Log, TEXT("phase 1: %d lines drawn for %d roads (%.1f s in all)"), Lines.Num(), Net.Roads.Num(), FPlatformTime::Seconds() - T0);
}
