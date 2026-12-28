#include "World/HtsFixtureSubsystem.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "UObject/UObjectIterator.h"
#include "Components/SpotLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/GameInstance.h"
#include "Jobs/HtsEconomySubsystem.h"
#include "LandscapeProxy.h"
#include "ProceduralMeshComponent.h"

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
#include "World/HtsWorldStateSubsystem.h"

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
	ClearForecourts(L);
	WritePrices();
	SwitchLamps();
}

void UHtsFixtureSubsystem::SwitchLamps()
{
	const UHtsWorldStateSubsystem* State = UHtsWorldStateSubsystem::Get(this);
	if (!State) return;
	int32 Switched = 0;
	bool bNow = false;
	for (const TWeakObjectPtr<USpotLightComponent>& L : Lamps)
		if (USpotLightComponent* C = L.Get())
		{
			const bool bOn = State->SampleAt(C->GetComponentLocation()).bNeedHeadlights != 0;
			if (C->IsVisible() != bOn) { C->SetVisibility(bOn); ++Switched; bNow = bOn; }
		}
	if (Switched > 0) UE_LOG(LogHtsFixtures, Log, TEXT("%d station lamps switched %s"), Switched, bNow ? TEXT("on") : TEXT("off"));
}

// the same price the pump screen charges, so it follows the career as it loads and the days as they pass
void UHtsFixtureSubsystem::WritePrices()
{
	const UGameInstance* Gi = GetWorld()->GetGameInstance();
	const UHtsEconomySubsystem* Eco = Gi ? Gi->GetSubsystem<UHtsEconomySubsystem>() : nullptr;
	if (!Eco) return;
	for (const FPriceSlot& Slot : Prices)
	{
		UTextRenderComponent* T = Slot.Text.Get();
		const double Diesel = T ? Eco->DieselPriceNear(Slot.At.X, Slot.At.Y) : 0.0;   // the pump place is on the road 22 m from the station's origin
		if (Diesel <= 0.0) continue;
		const FString Now = FString::Printf(TEXT("%.2f"), Diesel * Slot.Factor);
		if (T->Text.ToString() != Now) T->SetText(FText::FromString(Now));
	}
}

void UHtsFixtureSubsystem::ClearForecourts(const FVector& PlayerM)
{
	TArray<const HtsFixtures::Site*> Near;
	for (const HtsFixtures::Site& S : Forecourts) if (FVector::DistSquared2D(PlayerM, FVector(S.X, S.Y, 0.0)) < 600.0 * 600.0) Near.Add(&S);
	if (Near.IsEmpty()) return;
	// shortcut: walks every instanced component twice a second while a station is within 600 m, move the furniture rule into the level bake when it is next rebuilt
	for (TObjectIterator<UInstancedStaticMeshComponent> It; It; ++It)
	{
		UInstancedStaticMeshComponent* C = *It;
		if (C->GetWorld() != GetWorld() || !C->IsRegistered() || !C->GetStaticMesh() || (C->GetOwner() && C->GetOwner()->IsA<ALandscapeProxy>())) continue;
		const FVector Size = C->GetStaticMesh()->GetBounds().BoxExtent * 2.0;
		if (FMath::Max(Size.X, Size.Y) > 700.0) continue;                      // furniture only, never a stretch of road
		for (const HtsFixtures::Site* S : Near)
		{
			const HtsFixtures::Area A = HtsFixtures::Cleared(*S, 0.0);
			const FBox Box(FVector(A.X0, A.Y0, S->Z - 6.0) * 100.0, FVector(A.X1, A.Y1, S->Z + 6.0) * 100.0);
			TArray<int32> Out;
			for (int32 I : C->GetInstancesOverlappingBox(Box))
			{
				FTransform At;
				if (C->GetInstanceTransform(I, At, true) && HtsFixtures::OnForecourt(*S, At.GetLocation().X / 100.0, At.GetLocation().Y / 100.0)) Out.Add(I);
			}
			if (Out.Num())
			{
				C->RemoveInstances(Out);
				UE_LOG(LogHtsFixtures, Log, TEXT("%s: %d x %s taken off the forecourt"), UTF8_TO_TCHAR(S->Id.c_str()), Out.Num(), *C->GetStaticMesh()->GetName());
			}
		}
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
		const FTransform At(FRotator(P.Pitch, P.Yaw, 0.0), FVector(P.X, P.Y, P.Z) * 100.0, FVector(P.Sx, P.Sy, P.Sz));
		C->SetWorldTransform(At);
		if (P.Mesh == "SM_HTS_Toll_RateBoard") RateBoards.Add(FTransform(At.GetRotation(), At.GetLocation()));
		C->RegisterComponent();
		++N;
	}
	UE_LOG(LogHtsFixtures, Log, TEXT("toll plaza: %d pieces (%d meshes missing)"), N, Missing);
}

// The price column of the kit's rate board is left blank for the game: local x -5 cm is its face (it looks to -x), the column is centred 101.5 cm to the right, six rows 24.5 cm apart (make_toll_kit rate_board()).
void UHtsFixtureSubsystem::WriteRates(const FVector& Near, const TArray<FString>& Rows)
{
	for (int32 I = RateBoards.Num() - 1; I >= 0; --I)
	{
		const FTransform Board = RateBoards[I];
		if (FVector::Dist2D(Board.GetLocation(), Near) > 15000.0) continue;
		AActor* A = GetWorld()->SpawnActor<AActor>();
		if (!A) return;
		USceneComponent* Root = NewObject<USceneComponent>(A, TEXT("Root"));
		A->SetRootComponent(Root);
		Root->RegisterComponent();
		for (int32 R = 0; R < Rows.Num(); ++R)
		{
			UTextRenderComponent* T = NewObject<UTextRenderComponent>(A);
			T->SetupAttachment(Root);
			T->SetText(FText::FromString(Rows[R]));
			T->SetWorldSize(18.f);
			T->SetHorizontalAlignment(EHTA_Center);
			T->SetVerticalAlignment(EVRTA_TextCenter);
			T->SetTextRenderColor(FColor(255, 214, 120));
			T->SetWorldTransform(FTransform(Board.GetRotation() * FQuat(FRotator(0.0, 180.0, 0.0)), Board.TransformPosition(FVector(-7.0, 101.5, 315.0 - 24.5 * (R + 1) + 12.0))));
			T->RegisterComponent();
		}
		RateBoards.RemoveAtSwap(I);
	}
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
			if (P->IsFixed())
			{
				// a house stands on the ground under its middle: 5 cm deeper no edge shows air (its place is chosen with 5 cm of slope at most), and no grass or bush grows through its floor
				P->AddActorWorldOffset(FVector(0.0, 0.0, -5.0));
				const FBox Body = P->GetComponentsBoundingBox(true);
				if (Body.IsValid) ALandscapeProxy::AddExclusionBox(P, FBox(Body.Min - FVector(20.0, 20.0, 4000.0), Body.Max + FVector(20.0, 20.0, 2000.0)));
				UE_LOG(LogHtsFixtures, Log, TEXT("%s stands %.1f cm in the ground, ground %.3f m, foot %.3f m"), UTF8_TO_TCHAR(S.Id.c_str()), S.Z * 100.0 - Body.Min.Z, S.Z, Body.Min.Z / 100.0);
			}
			return true;
		}
		const auto It = Kit.find(S.Variant);
		if (It == Kit.end()) { UE_LOG(LogHtsFixtures, Warning, TEXT("%s: unknown kit variant %s"), UTF8_TO_TCHAR(S.Id.c_str()), UTF8_TO_TCHAR(S.Variant.c_str())); return false; }
		AActor* A = InWorld.SpawnActor<AActor>(AActor::StaticClass(), FTransform(Rot, FVector(S.X, S.Y, S.Z) * 100.0));
		if (!A) return false;
#if WITH_EDITOR
		A->SetActorLabel(UTF8_TO_TCHAR(S.Id.c_str()));   // labels exist only in the editor
#endif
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
			if (P.Mesh != "FS_PriceBoard") continue;
			// the board's two price slots are blank for the game (make_fuel_station_kit piece_price_board: 0.5 m to the viewer's right = -x here, 4.95 m petrol and 4.15 m diesel, faces 0.18 m off the middle)
			const FTransform Board(FRotator(0.0, P.Yaw, 0.0), FVector(P.X, P.Y, P.Z) * 100.0);
			// petrol is not sold to a truck: 6 % over diesel (design value)
			for (const TPair<double, double>& Slot : { TPair<double, double>(1.06, 495.0), TPair<double, double>(1.0, 415.0) })
			{
				UTextRenderComponent* T = NewObject<UTextRenderComponent>(A);
				T->SetupAttachment(Root);
				T->SetText(FText::GetEmpty());
				T->SetWorldSize(22.f);
				T->SetHorizontalAlignment(EHTA_Center);
				T->SetVerticalAlignment(EVRTA_TextCenter);
				T->SetTextRenderColor(FColor(255, 214, 120));
				T->SetWorldTransform(FTransform(Board.GetRotation() * FQuat(FRotator(0.0, -90.0, 0.0)), Board.TransformPosition(FVector(-50.0, -20.0, Slot.Value))));
				T->RegisterComponent();
				Prices.Add({ T, FVector2D(S.X, S.Y), Slot.Key });
			}
		}
		for (const HtsFixtures::Placed& P : HtsFixtures::Platform(S))
		{
			UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/HimalayanTruckSim/Roads/Accessories/%s.%s"), UTF8_TO_TCHAR(P.Mesh.c_str()), UTF8_TO_TCHAR(P.Mesh.c_str())));
			if (!M) break;
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(A);
			C->SetStaticMesh(M);
			C->SetMobility(EComponentMobility::Static);
			C->SetupAttachment(Root);
			C->SetWorldTransform(FTransform(FRotator(0.0, P.Yaw, 0.0), FVector(P.X, P.Y, P.Z) * 100.0, FVector(P.Sx, P.Sy, P.Sz)));
			C->RegisterComponent();
			++N;
		}
		for (const HtsFixtures::Light& Lt : HtsFixtures::NightLights(S, It->second))
		{
			USpotLightComponent* C = NewObject<USpotLightComponent>(A);
			C->SetMobility(EComponentMobility::Movable);
			C->SetupAttachment(Root);
			C->SetIntensityUnits(ELightUnits::Lumens);
			C->SetIntensity(static_cast<float>(Lt.Lumens));
			C->SetUseTemperature(true);
			C->SetTemperature(5000.f);              // neutral white LED (design value)
			C->SetInnerConeAngle(45.f);
			C->SetOuterConeAngle(75.f);
			C->SetAttenuationRadius(2500.f);
			C->SetSourceRadius(15.f);
			C->SetVisibility(false);
			C->SetWorldLocationAndRotation(FVector(Lt.X, Lt.Y, Lt.Z) * 100.0, FRotator(-90.0, 0.0, 0.0));
			C->RegisterComponent();
			Lamps.Add(C);
		}
		// the pad is solid: the kit's slab has no collision of its own, and the ground under it can be 2 m down
		if (S.PadX > 0.0 && S.PadX <= 100.0 && S.PadY > 0.0 && S.PadY <= 100.0)
		{
			UBoxComponent* Box = NewObject<UBoxComponent>(A, TEXT("PadSolid"));
			Box->SetBoxExtent(FVector(S.PadX * 50.0, S.PadY * 50.0, 10.0));
			Box->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			Box->SetMobility(EComponentMobility::Static);
			Box->SetupAttachment(Root);
			Box->SetWorldTransform(FTransform(Rot, FVector(S.X, S.Y, S.Z - 0.1) * 100.0));
			Box->RegisterComponent();
		}
		const HtsFixtures::Ramp Ramp = HtsFixtures::Driveway(S);
		if (!Ramp.Index.empty())
		{
			TArray<FVector> Pos; TArray<FVector2D> Uv; TArray<int32> Index;
			for (size_t I = 0; I < Ramp.Uv.size() / 2; ++I)
			{
				Pos.Add(FVector(Ramp.Pos[I * 3], Ramp.Pos[I * 3 + 1], Ramp.Pos[I * 3 + 2]) * 100.0 - A->GetActorLocation());
				Uv.Add(FVector2D(Ramp.Uv[I * 2], Ramp.Uv[I * 2 + 1]));
			}
			for (int V : Ramp.Index) Index.Add(V);
			TArray<FVector> Normals; Normals.Init(FVector::ZeroVector, Pos.Num());
			for (int32 I = 0; I + 2 < Index.Num(); I += 3)
			{
				const FVector Face = FVector::CrossProduct(Pos[Index[I + 2]] - Pos[Index[I]], Pos[Index[I + 1]] - Pos[Index[I]]);
				for (int32 K = 0; K < 3; ++K) Normals[Index[I + K]] += Face;
			}
			for (FVector& Nm : Normals) Nm = Nm.GetSafeNormal();
			UProceduralMeshComponent* Drive = NewObject<UProceduralMeshComponent>(A, TEXT("Driveway"));
			Drive->SetupAttachment(Root);
			Drive->SetUsingAbsoluteRotation(true);   // the vertices are already in world directions
			Drive->SetWorldTransform(FTransform(A->GetActorLocation()));
			Drive->RegisterComponent();
			Drive->CreateMeshSection(0, Pos, Index, Normals, Uv, TArray<FColor>(), TArray<FProcMeshTangent>(), true);
			Drive->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			if (UMaterialInterface* Concrete = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/HimalayanTruckSim/FuelStation/FuelKit_Concrete.FuelKit_Concrete"))) Drive->SetMaterial(0, Concrete);
		}
		// no grass or shrubs through the concrete
		const HtsFixtures::Area Bare = HtsFixtures::Cleared(S, 1.0);
		ALandscapeProxy::AddExclusionBox(A, FBox(FVector(Bare.X0, Bare.Y0, S.Z - 40.0) * 100.0, FVector(Bare.X1, Bare.Y1, S.Z + 20.0) * 100.0));
		Forecourts.Add(S);
		++Stations;
		UE_LOG(LogHtsFixtures, Log, TEXT("fuel station %s (%s) at %.0f, %.0f: %d pieces"), UTF8_TO_TCHAR(S.Id.c_str()), UTF8_TO_TCHAR(S.Variant.c_str()), S.X, S.Y, N);
	}
	return true;
}
