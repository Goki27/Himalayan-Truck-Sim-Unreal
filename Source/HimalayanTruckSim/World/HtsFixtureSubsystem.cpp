#include "World/HtsFixtureSubsystem.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "World/Core/HtsFixtures.h"
#include "World/HtsBreakableProp.h"

DEFINE_LOG_CATEGORY_STATIC(LogHtsFixtures, Log, All);

namespace
{
	TAutoConsoleVariable<int32> CVarHtsFixtures(TEXT("hts.Fixtures"), 1, TEXT("0: do not spawn the map's fixtures (fuel stations, props) at world begin."));
	std::string ToStd(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
}

bool UHtsFixtureSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* W = Cast<UWorld>(Outer);
	return W && W->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

void UHtsFixtureSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (CVarHtsFixtures.GetValueOnGameThread() <= 0) return;
	const FString Map = FPaths::GetBaseFilename(InWorld.GetOutermost()->GetName());
	SpawnPlaza(InWorld, FPaths::ProjectDir() / TEXT("Data/Map") / Map / TEXT("toll_instances.json"));
	const FString File = FPaths::ProjectDir() / TEXT("Data/Map") / Map / TEXT("fixtures.json");
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *File)) return;   // most maps have none
	std::vector<HtsFixtures::Site> Sites; std::string Why;
	if (!HtsFixtures::LoadSites(ToStd(Text), Sites, Why)) { UE_LOG(LogHtsFixtures, Warning, TEXT("%s: %s"), *File, UTF8_TO_TCHAR(Why.c_str())); return; }
	FString KitText;
	if (!FFileHelper::LoadFileToString(KitText, *(FPaths::ProjectDir() / TEXT("Data/Fuel/fuel_kit.json"))) || !HtsFixtures::LoadKit(ToStd(KitText), Kit, Why))
		UE_LOG(LogHtsFixtures, Warning, TEXT("fuel kit not usable (%s): no fuel stations"), UTF8_TO_TCHAR(Why.c_str()));
	for (const HtsFixtures::Site& S : Sites) Pending.Add(S);
	UE_LOG(LogHtsFixtures, Log, TEXT("fixtures of %s: %d sites wait for the player"), *Map, Pending.Num());
}

void UHtsFixtureSubsystem::Tick(float DeltaTime)
{
	Clock += DeltaTime;
	if (Clock < 0.5f) return;
	Clock = 0.f;
	UWorld* W = GetWorld();
	const APawn* P = W ? UGameplayStatics::GetPlayerPawn(W, 0) : nullptr;
	if (!P) return;
	const FVector L = P->GetActorLocation() / 100.0;
	for (int32 I = Pending.Num() - 1; I >= 0; --I)
	{
		const HtsFixtures::Site& S = Pending[I];
		if (FVector::DistSquared2D(L, FVector(S.X, S.Y, 0.0)) > 600.0 * 600.0) continue;
		const FString G = UTF8_TO_TCHAR(S.Group.c_str());
		if (!G.IsEmpty() && Done.Contains(G)) { Pending.RemoveAtSwap(I); continue; }
		if (SpawnSite(S) && !G.IsEmpty()) Done.Add(G);
		Pending.RemoveAtSwap(I);
	}
}

// The toll plaza of the map (the infra stage's instance rows). It stands on the road itself, so it is there from the start. The boom arms are the toll subsystem's.
// One component per piece, not instanced: some pieces are mirrored (negative scale).
void UHtsFixtureSubsystem::SpawnPlaza(UWorld& InWorld, const FString& File)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *File)) return;
	std::vector<HtsFixtures::Placed> Rows; std::string Why;
	if (!HtsFixtures::LoadInstances(ToStd(Text), Rows, Why)) { UE_LOG(LogHtsFixtures, Warning, TEXT("%s: %s"), *File, UTF8_TO_TCHAR(Why.c_str())); return; }
	AActor* A = InWorld.SpawnActor<AActor>();
	if (!A) return;
	USceneComponent* Root = NewObject<USceneComponent>(A, TEXT("Root"));
	A->SetRootComponent(Root);
	Root->SetMobility(EComponentMobility::Static);
	Root->RegisterComponent();
	int32 N = 0, Missing = 0;
	for (const HtsFixtures::Placed& P : Rows)
	{
		const FString Path = FString::Printf(TEXT("/Game/HimalayanTruckSim/Roads/Toll/%s.%s"), UTF8_TO_TCHAR(P.Mesh.c_str()), UTF8_TO_TCHAR(P.Mesh.c_str()));
		UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *Path);
		if (!M) { ++Missing; continue; }
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(A);
		C->SetStaticMesh(M);
		C->SetMobility(EComponentMobility::Static);
		C->SetupAttachment(Root);
		C->SetWorldTransform(FTransform(FRotator(0.0, P.Yaw, 0.0), FVector(P.X, P.Y, P.Z) * 100.0, FVector(P.Sx, P.Sy, P.Sz)));
		C->RegisterComponent();
		++N;
	}
	UE_LOG(LogHtsFixtures, Log, TEXT("toll plaza: %d pieces (%d meshes missing)"), N, Missing);
}

bool UHtsFixtureSubsystem::SpawnSite(const HtsFixtures::Site& In)
{
	UWorld& InWorld = *GetWorld();
	HtsFixtures::Site S = In;
	{
		// the ground under the site (the landscape streams in around the player): props sit on it, and a prop whose ground is more than 1.5 m from the road's height (a cut bank, a drop) is not placed
		FHitResult Hit;
		const FVector Top(S.X * 100.0, S.Y * 100.0, (S.Z + 60.0) * 100.0), Bottom(S.X * 100.0, S.Y * 100.0, (S.Z - 60.0) * 100.0);
		const bool bHit = InWorld.LineTraceSingleByChannel(Hit, Top, Bottom, ECC_Visibility);
		const double Ground = bHit ? Hit.ImpactPoint.Z / 100.0 : S.Z;
		if (S.Kind == "prop")
		{
			if (!bHit || FMath::Abs(Ground - S.Z) > 1.5) { ++Rejected; UE_LOG(LogHtsFixtures, Log, TEXT("%s not placed: ground %.1f m, road %.1f m"), UTF8_TO_TCHAR(S.Id.c_str()), Ground, S.Z); return false; }
			S.Z = Ground;
		}
		else if (bHit) UE_LOG(LogHtsFixtures, Log, TEXT("%s: ground is %.1f m from the pad's height"), UTF8_TO_TCHAR(S.Id.c_str()), Ground - S.Z);
	}
	{
		const FRotator Rot(0.0, S.Yaw, 0.0);
		if (S.Kind == "prop")
		{
			AHtsBreakableProp* P = InWorld.SpawnActorDeferred<AHtsBreakableProp>(AHtsBreakableProp::StaticClass(), FTransform(Rot, FVector(S.X, S.Y, S.Z) * 100.0));
			if (!P) return false;
			P->PropId = FName(UTF8_TO_TCHAR(S.Variant.c_str()));
			P->FinishSpawning(FTransform(Rot, FVector(S.X, S.Y, S.Z) * 100.0));
			++Props;
			UE_LOG(LogHtsFixtures, Log, TEXT("prop %s placed at %.0f, %.0f"), UTF8_TO_TCHAR(S.Id.c_str()), S.X, S.Y);
			return true;
		}
		const auto It = Kit.find(S.Variant);
		if (It == Kit.end()) { UE_LOG(LogHtsFixtures, Warning, TEXT("%s: unknown kit variant %s"), UTF8_TO_TCHAR(S.Id.c_str()), UTF8_TO_TCHAR(S.Variant.c_str())); return false; }
		AActor* A = InWorld.SpawnActor<AActor>(AActor::StaticClass(), FTransform(Rot, FVector(S.X, S.Y, S.Z) * 100.0));
		if (!A) return false;
		A->SetActorLabel(UTF8_TO_TCHAR(S.Id.c_str()));
		USceneComponent* Root = NewObject<USceneComponent>(A, TEXT("Root"));
		A->SetRootComponent(Root);
		Root->RegisterComponent();
		int32 N = 0;
		for (const HtsFixtures::Placed& P : HtsFixtures::Layout(S, It->second))
		{
			const FString Path = FString::Printf(TEXT("/Game/HimalayanTruckSim/FuelStation/%s.%s"), UTF8_TO_TCHAR(P.Mesh.c_str()), UTF8_TO_TCHAR(P.Mesh.c_str()));
			UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *Path);
			if (!M) { UE_LOG(LogHtsFixtures, Warning, TEXT("%s: mesh %s missing"), UTF8_TO_TCHAR(S.Id.c_str()), *Path); continue; }
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(A, *FString::Printf(TEXT("P%d"), N++));
			C->SetStaticMesh(M);
			C->SetMobility(EComponentMobility::Static);
			C->SetupAttachment(Root);
			C->SetWorldTransform(FTransform(FRotator(0.0, P.Yaw, 0.0), FVector(P.X, P.Y, P.Z) * 100.0));
			C->RegisterComponent();
		}
		++Stations;
		UE_LOG(LogHtsFixtures, Log, TEXT("fuel station %s (%s) at %.0f, %.0f: %d pieces"), UTF8_TO_TCHAR(S.Id.c_str()), UTF8_TO_TCHAR(S.Variant.c_str()), S.X, S.Y, N);
	}
	return true;
}
