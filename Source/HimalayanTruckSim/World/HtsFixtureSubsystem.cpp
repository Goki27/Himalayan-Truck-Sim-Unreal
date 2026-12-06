#include "World/HtsFixtureSubsystem.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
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
	const FString File = FPaths::ProjectDir() / TEXT("Data/Map") / Map / TEXT("fixtures.json");
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *File)) return;   // most maps have none
	std::vector<HtsFixtures::Site> Sites; std::string Why;
	if (!HtsFixtures::LoadSites(ToStd(Text), Sites, Why)) { UE_LOG(LogHtsFixtures, Warning, TEXT("%s: %s"), *File, UTF8_TO_TCHAR(Why.c_str())); return; }
	HtsFixtures::Kit Kit;
	FString KitText;
	if (!FFileHelper::LoadFileToString(KitText, *(FPaths::ProjectDir() / TEXT("Data/Fuel/fuel_kit.json"))) || !HtsFixtures::LoadKit(ToStd(KitText), Kit, Why))
		UE_LOG(LogHtsFixtures, Warning, TEXT("fuel kit not usable (%s): no fuel stations"), UTF8_TO_TCHAR(Why.c_str()));
	for (const HtsFixtures::Site& S : Sites)
	{
		const FRotator Rot(0.0, S.Yaw, 0.0);
		if (S.Kind == "prop")
		{
			AHtsBreakableProp* P = InWorld.SpawnActorDeferred<AHtsBreakableProp>(AHtsBreakableProp::StaticClass(), FTransform(Rot, FVector(S.X, S.Y, S.Z) * 100.0));
			if (!P) continue;
			P->PropId = FName(UTF8_TO_TCHAR(S.Variant.c_str()));
			P->FinishSpawning(FTransform(Rot, FVector(S.X, S.Y, S.Z) * 100.0));
			++Props;
			continue;
		}
		const auto It = Kit.find(S.Variant);
		if (It == Kit.end()) { UE_LOG(LogHtsFixtures, Warning, TEXT("%s: unknown kit variant %s"), UTF8_TO_TCHAR(S.Id.c_str()), UTF8_TO_TCHAR(S.Variant.c_str())); continue; }
		AActor* A = InWorld.SpawnActor<AActor>(AActor::StaticClass(), FTransform(Rot, FVector(S.X, S.Y, S.Z) * 100.0));
		if (!A) continue;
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
	UE_LOG(LogHtsFixtures, Log, TEXT("fixtures of %s: %d stations, %d props"), *Map, Stations, Props);
}
