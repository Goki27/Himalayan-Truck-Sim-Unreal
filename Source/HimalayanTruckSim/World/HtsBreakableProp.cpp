#include "World/HtsBreakableProp.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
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

void AHtsBreakableProp::BeginPlay()
{
	Super::BeginPlay();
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

void AHtsBreakableProp::OnOverlap(UPrimitiveComponent*, AActor* Other, UPrimitiveComponent* OtherComp, int32, bool, const FHitResult&)
{
	if (bBroken || !Other || !OtherComp || !OtherComp->IsSimulatingPhysics()) return;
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
			const bool bLoose = I < Release;
			if (!bLoose) { P->SetCollisionProfileName(TEXT("BlockAll")); continue; }   // a piece that held stays where it was (static)
			P->SetCollisionProfileName(TEXT("PhysicsActor"));
			P->SetSimulatePhysics(true);
			const FVector Cone = (Dir + FVector(Rng.FRandRange(-0.4f, 0.4f), Rng.FRandRange(-0.4f, 0.4f), Rng.FRandRange(0.1f, 0.5f))).GetSafeNormal();
			P->SetPhysicsLinearVelocity(Cone * R.PieceSpeedMs * 100.0 * Rng.FRandRange(0.5f, 1.0f));
			P->SetPhysicsAngularVelocityInDegrees(FVector(Rng.FRandRange(-360.f, 360.f), Rng.FRandRange(-360.f, 360.f), Rng.FRandRange(-360.f, 360.f)));
			const int32 Id = GNextPieceId++;
			GPieces.Add(Id, P);
			for (int Gone : GDebris.Add(Id, Now, DistM)) Retire(Gone);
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
