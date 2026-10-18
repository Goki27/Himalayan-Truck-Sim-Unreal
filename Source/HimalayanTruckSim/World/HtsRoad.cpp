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
	if (bJunctionPad) { BuildPad(); return; }
	const int32 N = Points.Num();
	if (N < 2) return;

	const float Half = WidthM * 50.f;                 // cm
	const float Outer = Half + ShoulderM * 100.f;
	// cross-section lines, left to right: skirt foot, shoulder edge, carriageway edge, carriageway edge, shoulder edge,
	// skirt foot. The shoulders fall 20 cm to their outer edge; the skirts hang 50 cm below that, into the carved ground
	// (which sits 30 cm under the road), so distant terrain LODs never show a gap or swallow the edge.
	constexpr int32 NL = 6;
	const float Offs[NL] = { -Outer, -Outer, -Half, Half, Outer, Outer };
	const float Lift[NL] = { -70.f, -20.f, 2.f, 2.f, -20.f, -70.f };

	TArray<FVector> Right; Right.SetNum(N);
	TArray<FVector> Fwd; Fwd.SetNum(N);
	for (int32 i = 0; i < N; ++i)
	{
		const FVector A = Points[FMath::Max(0, i - 1)], B = Points[FMath::Min(N - 1, i + 1)];
		FVector F = (B - A); F.Z = 0.f; F = F.GetSafeNormal();
		if (F.IsNearlyZero()) F = FVector::ForwardVector;
		Fwd[i] = F;
		Right[i] = FVector::CrossProduct(FVector::UpVector, F);     // UE: Z x X = Y (right)
	}
	// offset lines; on the inside of a bend tighter than the offset a line would run backwards and fold the ribbon,
	// so such a point stays where the previous one was (a zero-length step instead of a fold)
	TArray<FVector> Line[NL];
	for (int32 k = 0; k < NL; ++k)
	{
		Line[k].SetNum(N);
		for (int32 i = 0; i < N; ++i)
		{
			FVector P = Points[i] + Right[i] * Offs[k] + FVector(0, 0, Lift[k]);
			if (i > 0)
			{
				const FVector Step = P - Line[k][i - 1];
				if (FVector::DotProduct(FVector(Step.X, Step.Y, 0.f), Fwd[i]) < 0.f) { P.X = Line[k][i - 1].X; P.Y = Line[k][i - 1].Y; }
			}
			Line[k][i] = P;
		}
	}

	TArray<FVector> V[2]; TArray<int32> T[2]; TArray<FVector> Nrm[2]; TArray<FVector2D> UV[2]; TArray<FProcMeshTangent> Tan[2];
	float Dist = 0.f;
	for (int32 i = 0; i < N; ++i)
	{
		if (i > 0) Dist += FVector::Dist2D(Points[i], Points[i - 1]);
		// section 0: carriageway (lines 2-3)
		V[0].Add(Line[2][i]); V[0].Add(Line[3][i]);
		UV[0].Add(FVector2D(0.f, Dist / (WidthM * 100.f))); UV[0].Add(FVector2D(1.f, Dist / (WidthM * 100.f)));
		// section 1: skirts + shoulders (lines 0-1, 1-2, 3-4, 4-5)
		for (int32 k : { 0, 1, 2, 3, 4, 5 }) V[1].Add(Line[k][i]);
		const float VCoord = Dist / 200.f;
		UV[1].Append({ FVector2D(0, VCoord), FVector2D(0.2f, VCoord), FVector2D(1, VCoord), FVector2D(1, VCoord), FVector2D(0.2f, VCoord), FVector2D(0, VCoord) });
		for (int32 s = 0; s < 2; ++s)
			for (int32 c = 0; c < (s == 0 ? 2 : 6); ++c) { Nrm[s].Add(FVector::UpVector); Tan[s].Add(FProcMeshTangent(Fwd[i], false)); }
	}
	// Unreal draws the side from which a triangle's corners run clockwise; with its left-handed axes that is the side
	// opposite to the math cross product Cross(B - A, C - A). So pick the order whose cross product points AWAY from
	// the side that should be seen (checked in the editor 2026-10-18: the first build used the other order and every
	// road was invisible from above while its collision worked).
	auto AddQuad = [](TArray<int32>& Tri, const TArray<FVector>& Vx, int32 A0, int32 B0, int32 A1, int32 B1, const FVector& Facing)
	{
		// A = one edge, B = the other edge, 0 = this sample, 1 = next sample
		const FVector Nc = FVector::CrossProduct(Vx[B0] - Vx[A0], Vx[A1] - Vx[A0]);
		if (FVector::DotProduct(Nc, Facing) <= 0.f) { Tri.Append({ A0, B0, A1, B0, B1, A1 }); }
		else { Tri.Append({ A0, A1, B0, B0, A1, B1 }); }
	};
	for (int32 i = 0; i + 1 < N; ++i)
	{
		AddQuad(T[0], V[0], i * 2, i * 2 + 1, (i + 1) * 2, (i + 1) * 2 + 1, FVector::UpVector);
		const int32 a = i * 6, b = (i + 1) * 6;
		AddQuad(T[1], V[1], a + 0, a + 1, b + 0, b + 1, -Right[i]);            // left skirt faces out
		AddQuad(T[1], V[1], a + 1, a + 2, b + 1, b + 2, FVector::UpVector);    // left shoulder
		AddQuad(T[1], V[1], a + 3, a + 4, b + 3, b + 4, FVector::UpVector);    // right shoulder
		AddQuad(T[1], V[1], a + 4, a + 5, b + 4, b + 5, Right[i]);             // right skirt faces out
	}
	// smooth normals from the triangles
	for (int32 s = 0; s < 2; ++s)
	{
		TArray<FVector> Acc; Acc.Init(FVector::ZeroVector, V[s].Num());
		for (int32 t = 0; t + 2 < T[s].Num(); t += 3)
		{
			const FVector Fn = FVector::CrossProduct(V[s][T[s][t + 1]] - V[s][T[s][t]], V[s][T[s][t + 2]] - V[s][T[s][t]]);
			// Fn follows the math cross product, i.e. opposite to the shown side: flip it
			const FVector Up = -Fn;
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

void AHtsRoad::BuildPad()
{
	// a paved disc (fan) 2 cm over the actor origin, a 1.5 m gravel shoulder ring falling 20 cm (like the roads), and a
	// skirt 50 cm further down into the carved ground. Section 0 = paving (road material), 1 = shoulder + skirt.
	constexpr int32 Seg = 40;
	const float R = PadRadiusM * 100.f, RS = R + ShoulderM * 100.f;
	auto Ring = [&](float Rad, float Z, TArray<FVector>& V, TArray<FVector2D>& UV)
	{
		for (int32 i = 0; i <= Seg; ++i)
		{
			const float A = UE_TWO_PI * i / Seg;
			V.Add(FVector(FMath::Cos(A) * Rad, FMath::Sin(A) * Rad, Z));
			UV.Add(FVector2D(V.Last().X / 400.f, V.Last().Y / 400.f));
		}
	};
	// the shown side is opposite to Cross(B - A, C - A) (see Rebuild)
	auto Tri = [](TArray<int32>& T, const TArray<FVector>& V, int32 A, int32 B, int32 C, const FVector& Facing)
	{
		if (FVector::DotProduct(FVector::CrossProduct(V[B] - V[A], V[C] - V[A]), Facing) <= 0.f) T.Append({ A, B, C }); else T.Append({ A, C, B });
	};
	TArray<FVector> V0; TArray<FVector2D> UV0; TArray<int32> T0;
	V0.Add(FVector(0, 0, 2.f)); UV0.Add(FVector2D(0, 0));
	Ring(R, 2.f, V0, UV0);
	for (int32 i = 1; i <= Seg; ++i) Tri(T0, V0, 0, i, i + 1, FVector::UpVector);

	TArray<FVector> V1; TArray<FVector2D> UV1; TArray<int32> T1;
	Ring(R, 2.f, V1, UV1); Ring(RS, -20.f, V1, UV1); Ring(RS, -70.f, V1, UV1);
	const int32 N = Seg + 1;
	for (int32 i = 0; i < Seg; ++i)
	{
		const FVector Out = FVector(V1[i].X, V1[i].Y, 0.f).GetSafeNormal();
		const FVector Up = FVector::UpVector;
		Tri(T1, V1, i, i + 1, N + i, Up); Tri(T1, V1, i + 1, N + i + 1, N + i, Up);                 // shoulder
		Tri(T1, V1, N + i, N + i + 1, 2 * N + i, Out); Tri(T1, V1, N + i + 1, 2 * N + i + 1, 2 * N + i, Out);   // skirt
	}
	auto Normals = [](const TArray<FVector>& V, const TArray<int32>& T)
	{
		TArray<FVector> Acc; Acc.Init(FVector::ZeroVector, V.Num());
		for (int32 t = 0; t + 2 < T.Num(); t += 3)
		{
			const FVector Fn = -FVector::CrossProduct(V[T[t + 1]] - V[T[t]], V[T[t + 2]] - V[T[t]]);
			Acc[T[t]] += Fn; Acc[T[t + 1]] += Fn; Acc[T[t + 2]] += Fn;
		}
		for (FVector& N : Acc) N = N.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		return Acc;
	};
	TArray<FProcMeshTangent> Tan0, Tan1; Tan0.Init(FProcMeshTangent(FVector::ForwardVector, false), V0.Num()); Tan1.Init(FProcMeshTangent(FVector::ForwardVector, false), V1.Num());
	Mesh->CreateMeshSection_LinearColor(0, V0, T0, Normals(V0, T0), UV0, TArray<FLinearColor>(), Tan0, true);
	Mesh->CreateMeshSection_LinearColor(1, V1, T1, Normals(V1, T1), UV1, TArray<FLinearColor>(), Tan1, true);
	if (RoadMaterial) Mesh->SetMaterial(0, RoadMaterial);
	if (ShoulderMaterial) Mesh->SetMaterial(1, ShoulderMaterial);
}
