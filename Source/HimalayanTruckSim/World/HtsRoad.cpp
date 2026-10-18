#include "World/HtsRoad.h"

#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"

AHtsRoad::AHtsRoad()
{
	PrimaryActorTick.bCanEverTick = false;
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	Mesh->bUseAsyncCooking = true;
	Mesh->bUseComplexAsSimpleCollision = true;
	Mesh->SetCollisionProfileName(TEXT("BlockAll"));
	Mesh->SetMobility(EComponentMobility::Static);
}

void AHtsRoad::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Rebuild();
}

void AHtsRoad::BeginPlay()
{
	Super::BeginPlay();
	// procedural sections are not saved with the level: a cooked game builds them here
	if (Mesh->GetNumSections() == 0) Rebuild();
}

void AHtsRoad::Rebuild()
{
	Mesh->ClearAllMeshSections();
	const int32 N = Points.Num();
	if (N < 2) return;

	const float Half = WidthM * 50.f;                 // cm
	const float Outer = Half + ShoulderM * 100.f;
	// cross-section offsets (cm right of the centre line) and heights over the centre line
	const float Offs[4] = { -Outer, -Half, Half, Outer };
	const float Lift[4] = { -4.f, 2.f, 2.f, -4.f };

	TArray<FVector> V[2]; TArray<int32> T[2]; TArray<FVector> Nrm[2]; TArray<FVector2D> UV[2]; TArray<FProcMeshTangent> Tan[2];
	float Dist = 0.f;
	TArray<FVector> Right; Right.SetNum(N);
	for (int32 i = 0; i < N; ++i)
	{
		const FVector A = Points[FMath::Max(0, i - 1)], B = Points[FMath::Min(N - 1, i + 1)];
		FVector Fwd = (B - A); Fwd.Z = 0.f; Fwd = Fwd.GetSafeNormal();
		if (Fwd.IsNearlyZero()) Fwd = FVector::ForwardVector;
		Right[i] = FVector::CrossProduct(FVector::UpVector, Fwd);     // UE: Z x X = Y (right)
	}
	for (int32 i = 0; i < N; ++i)
	{
		if (i > 0) Dist += FVector::Dist2D(Points[i], Points[i - 1]);
		const FVector Fwd = FVector::CrossProduct(Right[i], FVector::UpVector);
		for (int32 k = 0; k < 4; ++k)
		{
			const FVector P = Points[i] + Right[i] * Offs[k] + FVector(0, 0, Lift[k]);
			// section 0: carriageway (k = 1, 2); section 1: shoulders (left k 0-1, right k 2-3)
			if (k == 1 || k == 2)
			{
				V[0].Add(P); Nrm[0].Add(FVector::UpVector); UV[0].Add(FVector2D(k == 1 ? 0.f : 1.f, Dist / (WidthM * 100.f)));
				Tan[0].Add(FProcMeshTangent(Fwd, false));
			}
		}
		const FVector L0 = Points[i] + Right[i] * Offs[0] + FVector(0, 0, Lift[0]);
		const FVector L1 = Points[i] + Right[i] * Offs[1] + FVector(0, 0, Lift[1]);
		const FVector R0 = Points[i] + Right[i] * Offs[2] + FVector(0, 0, Lift[2]);
		const FVector R1 = Points[i] + Right[i] * Offs[3] + FVector(0, 0, Lift[3]);
		for (const FVector& P : { L0, L1, R0, R1 })
		{
			V[1].Add(P); Nrm[1].Add(FVector::UpVector); Tan[1].Add(FProcMeshTangent(Fwd, false));
		}
		const float VCoord = Dist / 200.f;
		UV[1].Append({ FVector2D(0, VCoord), FVector2D(1, VCoord), FVector2D(0, VCoord), FVector2D(1, VCoord) });
	}
	// triangles with their geometric normal (Cross(B - A, C - A)) pointing up: the face the renderer shows
	auto AddQuad = [](TArray<int32>& Tri, const TArray<FVector>& Vx, int32 A0, int32 B0, int32 A1, int32 B1)
	{
		// A = left edge, B = right edge, 0 = this sample, 1 = next sample
		const FVector Nz = FVector::CrossProduct(Vx[B0] - Vx[A0], Vx[A1] - Vx[A0]);
		if (Nz.Z >= 0.f) { Tri.Append({ A0, B0, A1, B0, B1, A1 }); }
		else { Tri.Append({ A0, A1, B0, B0, A1, B1 }); }
	};
	for (int32 i = 0; i + 1 < N; ++i)
	{
		AddQuad(T[0], V[0], i * 2, i * 2 + 1, (i + 1) * 2, (i + 1) * 2 + 1);
		AddQuad(T[1], V[1], i * 4 + 0, i * 4 + 1, (i + 1) * 4 + 0, (i + 1) * 4 + 1);
		AddQuad(T[1], V[1], i * 4 + 2, i * 4 + 3, (i + 1) * 4 + 2, (i + 1) * 4 + 3);
	}
	// smooth normals from the triangles
	for (int32 s = 0; s < 2; ++s)
	{
		TArray<FVector> Acc; Acc.Init(FVector::ZeroVector, V[s].Num());
		for (int32 t = 0; t + 2 < T[s].Num(); t += 3)
		{
			const FVector Fn = FVector::CrossProduct(V[s][T[s][t + 1]] - V[s][T[s][t]], V[s][T[s][t + 2]] - V[s][T[s][t]]);
			const FVector Up = Fn.Z < 0.f ? -Fn : Fn;
			Acc[T[s][t]] += Up; Acc[T[s][t + 1]] += Up; Acc[T[s][t + 2]] += Up;
		}
		for (int32 v = 0; v < Acc.Num(); ++v) Nrm[s][v] = Acc[v].GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	}
	const TArray<FLinearColor> NoColors;
	Mesh->CreateMeshSection_LinearColor(0, V[0], T[0], Nrm[0], UV[0], NoColors, Tan[0], /*bCreateCollision*/ true);
	Mesh->CreateMeshSection_LinearColor(1, V[1], T[1], Nrm[1], UV[1], NoColors, Tan[1], true);
	if (RoadMaterial) Mesh->SetMaterial(0, RoadMaterial);
	if (ShoulderMaterial) Mesh->SetMaterial(1, ShoulderMaterial);
}
