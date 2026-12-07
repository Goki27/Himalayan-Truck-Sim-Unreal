#include "World/HtsBreakableProp.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/Paths.h"
#include "World/Core/HtsDebris.h"
#include "World/Core/HtsDestruct.h"

DEFINE_LOG_CATEGORY_STATIC(LogHtsBreak, Log, All);

namespace
{
	// shortcut: one global debris budget for the running game, 64 pieces, 30 s, 150 m (design values, Docs/PERFORMANCE.md must measure them); upgrade when per-region budgets are needed
	HtsDebris::Budget GDebris(64, 30.0, 150.0);
	TMap<int32, TWeakObjectPtr<UPrimitiveComponent>> GPieces;
	int32 GNextPieceId = 1;

	const TArray<HtsDestruct::PropDef>& Props()
	{
		static TArray<HtsDestruct::PropDef> Loaded; static bool bTried = false;
		if (!bTried)
		{
			bTried = true;
			FString Text; std::vector<HtsDestruct::PropDef> Out; std::vector<std::string> Problems;
			if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectDir() / TEXT("Data/Destruct/props.json")))) { UE_LOG(LogHtsBreak, Warning, TEXT("props.json not found: props will not break")); }
			else if (!HtsDestruct::LoadProps(TCHAR_TO_UTF8(*Text), Out, Problems)) { for (const std::string& P : Problems) UE_LOG(LogHtsBreak, Warning, TEXT("%hs"), P.c_str()); }
			else for (const HtsDestruct::PropDef& P : Out) Loaded.Add(P);
		}
		return Loaded;
	}

	void Retire(int32 Id)
	{
		if (TWeakObjectPtr<UPrimitiveComponent>* C = GPieces.Find(Id)) { if (C->IsValid()) (*C)->DestroyComponent(); GPieces.Remove(Id); }
	}
}

AHtsBreakableProp::AHtsBreakableProp()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	Intact = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Intact"));
	SetRootComponent(Intact);
}

// Meshes and piece offsets come from the id when they are not set by hand: /Game/HimalayanTruckSim/Props/Destruct/<id>/<id>_intact and <id>_pNN (Tools/blender/fracture), offsets in Data/Destruct/pieces/<id>.json
void AHtsBreakableProp::LoadAssetsById()
{
	if (IntactMesh && PieceMeshes.Num() > 0 && PieceOffsets.Num() == PieceMeshes.Num()) return;
	const FString Id = PropId.ToString();
	const FString Dir = FString::Printf(TEXT("/Game/HimalayanTruckSim/Props/Destruct/%s/"), *Id);
	if (!IntactMesh) IntactMesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s%s_intact.%s_intact"), *Dir, *Id, *Id));
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectDir() / TEXT("Data/Destruct/pieces") / (Id + TEXT(".json"))))) return;
	TSharedPtr<FJsonObject> Root; auto Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) return;
	const TArray<TSharedPtr<FJsonValue>>* Names = nullptr; const TArray<TSharedPtr<FJsonValue>>* Offs = nullptr;
	if (!Root->TryGetArrayField(TEXT("pieces"), Names) || !Root->TryGetArrayField(TEXT("offsets_cm"), Offs) || Names->Num() != Offs->Num()) return;
	PieceMeshes.Reset(); PieceOffsets.Reset();
	for (int32 I = 0; I < Names->Num(); ++I)
	{
		const FString N = (*Names)[I]->AsString();
		UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s%s.%s"), *Dir, *N, *N));
		const TArray<TSharedPtr<FJsonValue>>& O = (*Offs)[I]->AsArray();
		if (!M || O.Num() != 3) continue;
		PieceMeshes.Add(M); PieceOffsets.Add(FVector(O[0]->AsNumber(), O[1]->AsNumber(), O[2]->AsNumber()));
	}
}

void AHtsBreakableProp::BeginPlay()
{
	Super::BeginPlay();
	LoadAssetsById();
	if (IntactMesh) Intact->SetStaticMesh(IntactMesh);
	const HtsDestruct::PropDef* Def = nullptr;
	for (const HtsDestruct::PropDef& P : Props()) if (P.Id == TCHAR_TO_UTF8(*PropId.ToString())) { Def = &P; break; }
	if (!Def) { UE_LOG(LogHtsBreak, Warning, TEXT("%s: unknown prop id '%s'"), *GetName(), *PropId.ToString()); return; }
	bFixedProp = Def->bFixed;
	if (bFixedProp) { Intact->SetCollisionProfileName(TEXT("BlockAll")); return; }
	// a loose prop does not block the vehicle: the vehicle passes through it and the hit is judged from the overlap
	Intact->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	Intact->SetGenerateOverlapEvents(true);
	Intact->OnComponentBeginOverlap.AddDynamic(this, &AHtsBreakableProp::OnOverlap);
}

void AHtsBreakableProp::OnOverlap(UPrimitiveComponent*, AActor* Other, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	// the body of the vehicle is the root of its actor (a welded child shape reports no mass or velocity of its own)
	UPrimitiveComponent* OtherComp = Other ? Cast<UPrimitiveComponent>(Other->GetRootComponent()) : nullptr;
	if (bBroken || !OtherComp || !OtherComp->IsSimulatingPhysics()) return;
	const FVector V = OtherComp->GetPhysicsLinearVelocity() * 0.01;     // m/s
	const FVector To = GetActorLocation() - OtherComp->GetComponentLocation();
	const FVector Dir = To.GetSafeNormal();
	const double Closing = FVector::DotProduct(V, Dir);
	if (Closing <= 0.0) return;                                          // moving away: no hit
	ApplyHit(OtherComp->GetMass(), Closing, Dir, OtherComp);
}

bool AHtsBreakableProp::ApplyHit(double ImpactorMassKg, double ClosingSpeedMs, const FVector& Dir, UPrimitiveComponent* Impactor)
{
	if (bBroken || bFixedProp) return false;
	const HtsDestruct::PropDef* Def = nullptr;
	for (const HtsDestruct::PropDef& P : Props()) if (P.Id == TCHAR_TO_UTF8(*PropId.ToString())) { Def = &P; break; }
	if (!Def) return false;
	HtsDestruct::Hit H; H.ImpactorMassKg = ImpactorMassKg; H.ClosingSpeedMs = ClosingSpeedMs;
	const HtsDestruct::Result R = HtsDestruct::Resolve(*Def, H);
	if (R.Out == HtsDestruct::Outcome::None) return false;
	UE_LOG(LogHtsBreak, Log, TEXT("%s (%s): hit %.0f kg at %.1f m/s -> energy %.0f J, ratio %.2f, outcome %d, pieces %d"), *GetName(), *PropId.ToString(), ImpactorMassKg, ClosingSpeedMs, R.EnergyJ, R.Ratio, static_cast<int>(R.Out), R.PiecesReleased);
	if (R.Out == HtsDestruct::Outcome::Topple)
	{
		Intact->SetCollisionProfileName(TEXT("PhysicsActor"));
		Intact->SetMassOverrideInKg(NAME_None, static_cast<float>(Def->MassKg), true);
		Intact->SetSimulatePhysics(true);
		Intact->SetPhysicsLinearVelocity(Dir * R.PieceSpeedMs * 100.0 * 0.3 + FVector(0, 0, 100));
		bBroken = true;
	}
	else
	{
		const int32 N = FMath::Min(PieceMeshes.Num(), PieceOffsets.Num());
		if (N == 0) UE_LOG(LogHtsBreak, Warning, TEXT("%s: no piece meshes set, the prop only disappears (import the Blender pieces)"), *GetName());
		const int32 Release = R.Out == HtsDestruct::Outcome::Break ? N : FMath::Min(N, R.PiecesReleased);
		const double Now = GetWorld()->GetTimeSeconds();
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		const double DistM = PC && PC->GetPawn() ? FVector::Dist(PC->GetPawn()->GetActorLocation(), GetActorLocation()) * 0.01 : 0.0;
		FRandomStream Rng(GetUniqueID());
		for (int32 I = 0; I < N; ++I)
		{
			if (!PieceMeshes[I]) continue;
			UStaticMeshComponent* P = NewObject<UStaticMeshComponent>(this);
			P->SetStaticMesh(PieceMeshes[I]);
			P->SetupAttachment(nullptr);
			P->RegisterComponent();
			P->SetWorldLocationAndRotation(GetActorTransform().TransformPosition(PieceOffsets[I]), GetActorQuat());
			// every piece is a body with its share of the mass: the ones that were not thrown off have lost their support too and fall, and a truck pushes through them
			P->SetCollisionProfileName(TEXT("PhysicsActor"));
			P->SetSimulatePhysics(true);
			P->SetMassOverrideInKg(NAME_None, static_cast<float>(HtsDestruct::PieceMassKg(*Def, N)), true);
			const int32 Id = GNextPieceId++;
			GPieces.Add(Id, P);
			for (int Gone : GDebris.Add(Id, Now, DistM)) Retire(Gone);
			if (I >= Release) continue;
			const FVector Cone = (Dir + FVector(Rng.FRandRange(-0.4f, 0.4f), Rng.FRandRange(-0.4f, 0.4f), Rng.FRandRange(0.1f, 0.5f))).GetSafeNormal();
			P->SetPhysicsLinearVelocity(Cone * R.PieceSpeedMs * 100.0 * Rng.FRandRange(0.5f, 1.0f));
			P->SetPhysicsAngularVelocityInDegrees(FVector(Rng.FRandRange(-360.f, 360.f), Rng.FRandRange(-360.f, 360.f), Rng.FRandRange(-360.f, 360.f)));
		}
		Intact->SetVisibility(false); Intact->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		bBroken = true;
		SetActorTickEnabled(true);
	}
	// the vehicle loses the speed the hit takes from it
	if (Impactor && Impactor->IsSimulatingPhysics()) Impactor->AddImpulse(-Dir * R.ImpactorSlowedMs * 100.0, NAME_None, true);
	return true;
}

void AHtsBreakableProp::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	for (int Gone : GDebris.Expire(GetWorld()->GetTimeSeconds())) Retire(Gone);
	if (GDebris.Alive() == 0) SetActorTickEnabled(false);
}

// dev: `hts.Break.Spawn <prop_id> [metres_ahead=20] [metres_right=0]` puts a prop on the ground in front of the player's pawn (for capture runs and drop tests)
static FAutoConsoleCommandWithWorldAndArgs GBreakSpawn(TEXT("hts.Break.Spawn"), TEXT("hts.Break.Spawn <prop_id> [ahead_m] [right_m]"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
{
	if (!World || Args.Num() < 1) return;
	const APlayerController* PC = World->GetFirstPlayerController();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn) return;
	const double Ahead = Args.Num() > 1 ? FCString::Atod(*Args[1]) : 20.0, Right = Args.Num() > 2 ? FCString::Atod(*Args[2]) : 0.0;
	FVector P = Pawn->GetActorLocation() + Pawn->GetActorForwardVector() * Ahead * 100.0 + Pawn->GetActorRightVector() * Right * 100.0;
	FHitResult H;
	if (World->LineTraceSingleByChannel(H, P + FVector(0, 0, 3000), P - FVector(0, 0, 6000), ECC_Visibility)) P = H.ImpactPoint;
	FActorSpawnParameters SP; SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AHtsBreakableProp* A = World->SpawnActorDeferred<AHtsBreakableProp>(AHtsBreakableProp::StaticClass(), FTransform(FRotator(0, Pawn->GetActorRotation().Yaw, 0), P));
	if (!A) return;
	A->PropId = FName(*Args[0]);
	A->FinishSpawning(FTransform(FRotator(0, Pawn->GetActorRotation().Yaw, 0), P));
	UE_LOG(LogHtsBreak, Log, TEXT("hts.Break.Spawn %s at %s"), *Args[0], *P.ToString());
}));

// dev: `hts.Break.Hit <speed_ms> [mass_kg=9500]` hits every unbroken prop in the world as a vehicle of that mass would, coming from the player's side (controlled picture / drop tests)
static FAutoConsoleCommandWithWorldAndArgs GBreakHit(TEXT("hts.Break.Hit"), TEXT("hts.Break.Hit <speed_ms> [mass_kg]"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
{
	if (!World || Args.Num() < 1) return;
	const double Speed = FCString::Atod(*Args[0]), Mass = Args.Num() > 1 ? FCString::Atod(*Args[1]) : 9500.0;
	const APlayerController* PC = World->GetFirstPlayerController();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	for (TActorIterator<AHtsBreakableProp> It(World); It; ++It)
	{
		const FVector Dir = Pawn ? (It->GetActorLocation() - Pawn->GetActorLocation()).GetSafeNormal2D() : FVector::ForwardVector;
		It->ApplyHit(Mass, Speed, Dir, nullptr);
	}
}));
