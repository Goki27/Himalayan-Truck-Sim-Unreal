#include "World/HtsFarTerrainSubsystem.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "World/Core/HtsFarTerrain.h"

DEFINE_LOG_CATEGORY_STATIC(LogHtsFarTerrain, Log, All);

namespace
{
	TAutoConsoleVariable<int32> CVarFarTerrain(TEXT("hts.FarTerrain"), 1, TEXT("1 = the coarse real-height terrain out to the horizon (Data/Map/<Map>/far_terrain.bin), 0 = off (the sky atmosphere's planet shows beyond the level's ground)"), ECVF_Default);
	constexpr double FarHoleHalfM = 16200.0;       // the corridor landscape is +-16.25 km (Data/Map/AlmoraRanikhet/terrain.json): the far mesh is sunk under it (no hole)
	constexpr double FarSinkM = 120.0;             // the mesh is only a backup under the real ground (the landscape streams in cells): 120 m under it, more than a 250 m grid can be off in the gorges
	constexpr double FarSinkFadeM = 6000.0;       // it comes back up to the real height this far outside the landscape square
}

bool UHtsFarTerrainSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* W = Cast<UWorld>(Outer);
	return W && (W->WorldType == EWorldType::Game || W->WorldType == EWorldType::PIE) && Super::ShouldCreateSubsystem(Outer);
}

void UHtsFarTerrainSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (CVarFarTerrain.GetValueOnGameThread() == 0) return;
	const FString MapName = UWorld::RemovePIEPrefix(FPackageName::GetShortName(InWorld.GetOutermost()->GetName()));
	const FString File = FPaths::ProjectDir() / TEXT("Data/Map") / MapName / TEXT("far_terrain.bin");
	TArray<uint8> Raw;
	if (!FFileHelper::LoadFileToArray(Raw, *File)) return;                      // a map without a baked far terrain: nothing to add
	HtsFar::Grid G;
	if (!HtsFar::Parse(std::vector<uint8_t>(Raw.GetData(), Raw.GetData() + Raw.Num()), G)) { UE_LOG(LogHtsFarTerrain, Warning, TEXT("far terrain: %s is damaged, not used"), *File); return; }
	const double T0 = FPlatformTime::Seconds();
	HtsFar::Options O;
	O.bHole = true; O.bCutHole = false; O.HoleMinX = -FarHoleHalfM; O.HoleMaxX = FarHoleHalfM; O.HoleMinY = -FarHoleHalfM; O.HoleMaxY = FarHoleHalfM; O.SinkM = FarSinkM; O.SinkFadeM = FarSinkFadeM;
	const HtsFar::Mesh M = HtsFar::BuildMesh(G, O);
	if (M.Idx.empty()) return;
	const int32 V = static_cast<int32>(M.Pos.size() / 3);
	TArray<FVector> Pos; Pos.SetNumUninitialized(V);
	TArray<FVector> Nrm; Nrm.SetNumUninitialized(V);
	TArray<FColor> Col; Col.SetNumUninitialized(V);
	for (int32 I = 0; I < V; ++I)
	{
		Pos[I] = FVector(M.Pos[3 * I] * 100.0, M.Pos[3 * I + 1] * 100.0, M.Pos[3 * I + 2] * 100.0);      // level metres (x east, y south, z up) -> Unreal cm
		Nrm[I] = FVector(M.Nrm[3 * I], M.Nrm[3 * I + 1], M.Nrm[3 * I + 2]);
		Col[I] = FColor(M.Col[4 * I], M.Col[4 * I + 1], M.Col[4 * I + 2], M.Col[4 * I + 3]);
	}
	TArray<int32> Tri; Tri.SetNumUninitialized(static_cast<int32>(M.Idx.size()));
	for (int32 I = 0; I < Tri.Num(); ++I) Tri[I] = static_cast<int32>(M.Idx[I]);
	FActorSpawnParameters P;
	P.ObjectFlags |= RF_Transient;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Host = InWorld.SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, P);
	if (!Host) return;
	Mesh = NewObject<UProceduralMeshComponent>(Host, TEXT("HtsFarTerrain"));
	Host->SetRootComponent(Mesh);
	Mesh->bUseAsyncCooking = false;
	Mesh->CreateMeshSection(0, Pos, Tri, Nrm, TArray<FVector2D>(), Col, TArray<FProcMeshTangent>(), false);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCastShadow(false);
	Mesh->bAffectDistanceFieldLighting = false;
	Mesh->bAffectDynamicIndirectLighting = false;
	Mesh->SetMobility(EComponentMobility::Static);
	if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/HimalayanTruckSim/Materials/Far/M_HTS_FarTerrain.M_HTS_FarTerrain"))) Mesh->SetMaterial(0, Mat);
	else UE_LOG(LogHtsFarTerrain, Warning, TEXT("far terrain: M_HTS_FarTerrain is missing (-Task=FarTerrainMaterial makes it): the default material shows"));
	Mesh->RegisterComponent();
	bBuilt = true;
	UE_LOG(LogHtsFarTerrain, Log, TEXT("far terrain: %s, %d vertices, %d triangles, %.2f s"), *MapName, V, Tri.Num() / 3, FPlatformTime::Seconds() - T0);
}

void UHtsFarTerrainSubsystem::Deinitialize()
{
	if (Host) Host->Destroy();
	Host = nullptr;
	Mesh = nullptr;
	bBuilt = false;
	Super::Deinitialize();
}
