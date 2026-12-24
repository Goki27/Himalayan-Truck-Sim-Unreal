#include "HtsCorridorTrees.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

bool HtsCorridorTrees::RoadDistanceM(const HtsCorridorRoads::FGroundUse& G, double GameX, double GameY, double& OutM)
{
	if (G.Size < 2 || !(G.TexelM > 0.0) || G.Rgba.Num() != int64(G.Size) * G.Size * 4) return false;
	// grid y = -game y; texel centres at x0 + (c + 0.5) texel, row 0 = the north edge y0
	const double U = (GameX - G.X0) / G.TexelM - 0.5, V = (G.Y0 + GameY) / G.TexelM - 0.5;
	if (!(U >= -0.5 && V >= -0.5 && U <= G.Size - 0.5 && V <= G.Size - 0.5)) return false;
	const int32 C = FMath::Clamp(int32(FMath::FloorToDouble(U)), 0, G.Size - 2), R = FMath::Clamp(int32(FMath::FloorToDouble(V)), 0, G.Size - 2);
	const double Fu = FMath::Clamp(U - C, 0.0, 1.0), Fv = FMath::Clamp(V - R, 0.0, 1.0);
	auto At = [&G](int32 Cc, int32 Rr) { return double(G.Rgba[(int64(Rr) * G.Size + Cc) * 4]); };
	const double Byte = FMath::Lerp(FMath::Lerp(At(C, R), At(C + 1, R), Fu), FMath::Lerp(At(C, R + 1), At(C + 1, R + 1), Fu), Fv);
	OutM = Byte / 255.0 * 32.0 - 4.0;
	return true;
}

bool HtsCorridorTrees::KeepOutFromSites(const FString& Json, TArray<FVector>& Out, FString& OutError)
{
	Out.Reset();
	TSharedPtr<FJsonObject> Doc;
	const TArray<TSharedPtr<FJsonValue>>* Sites = nullptr;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Doc) || !Doc.IsValid() || !Doc->TryGetArrayField(TEXT("sites"), Sites))
	{
		OutError = TEXT("trees: the fixtures file has no sites");
		return false;
	}
	for (const TSharedPtr<FJsonValue>& Value : *Sites)
	{
		const TSharedPtr<FJsonObject>* Site = nullptr;
		FString Kind;
		double X = 0.0, Y = 0.0, Radius = 6.0;           // roadside props are a few metres across (design value)
		bool bOk = Value.IsValid() && Value->TryGetObject(Site) && (*Site)->TryGetStringField(TEXT("kind"), Kind) && (*Site)->TryGetNumberField(TEXT("x"), X) && (*Site)->TryGetNumberField(TEXT("y"), Y);
		if (bOk && Kind == TEXT("fuel"))
		{
			const TArray<TSharedPtr<FJsonValue>>* Pad = nullptr;
			double W = 0.0, D = 0.0;
			bOk = (*Site)->TryGetArrayField(TEXT("pad_m"), Pad) && Pad->Num() == 2 && (*Pad)[0]->TryGetNumber(W) && (*Pad)[1]->TryGetNumber(D);
			Radius = 0.5 * FMath::Sqrt(W * W + D * D) + 4.0;     // the pad and the room a crown needs (design value)
		}
		if (!bOk)
		{
			Out.Reset();
			OutError = TEXT("trees: a fixtures site has no kind and position (a fuel site also needs pad_m)");
			return false;
		}
		Out.Emplace(X, Y, Radius);
	}
	return true;
}

bool HtsCorridorTrees::Place(const HtsCorridor::FTerrain& Terrain, const TArray<uint16>& Heights, const TArray<uint8>& Cover, int32 CoverSize, const HtsCorridorRoads::FGroundUse& Ground,
	const FBox2d& Box, const TArray<FVector>& KeepOut, FHtsEnvInstances& Out, FString& OutError)
{
	Out = FHtsEnvInstances();
	const double Side = (Terrain.Verts - 1) * Terrain.QuadM;
	if (Terrain.Verts < 2 || !(Terrain.QuadM > 0.0) || Heights.Num() != int64(Terrain.Verts) * Terrain.Verts) { OutError = TEXT("trees: the heights are not the square's"); return false; }
	if (CoverSize < 8 || CoverSize > 8192 || Cover.Num() != int64(CoverSize) * CoverSize) { OutError = TEXT("trees: the tree cover is not a square of the given size"); return false; }
	if (Ground.Size < 2 || Ground.Rgba.Num() != int64(Ground.Size) * Ground.Size * 4 || !FMath::IsNearlyEqual(Ground.X0, Terrain.X0, 1e-3) || !FMath::IsNearlyEqual(Ground.Y0, Terrain.Y0, 1e-3)
		|| !FMath::IsNearlyEqual(Ground.TexelM * Ground.Size, Side, 1e-3)) { OutError = TEXT("trees: no ground-use layer of this square (the road distance keeps the trees off the roads)"); return false; }
	const double Half = Side * 0.5, OffX = Terrain.X0 + Half, OffY = -Terrain.Y0 + Half;      // the placer works round the square's centre
	if (!(Box.Max.X > Box.Min.X && Box.Max.Y > Box.Min.Y) || Box.Max.X <= OffX - Half || Box.Min.X >= OffX + Half || Box.Max.Y <= OffY - Half || Box.Min.Y >= OffY + Half)
	{
		OutError = TEXT("trees: the box is empty or outside the square");
		return false;
	}

	FHtsEnvTerrain T;
	T.Geo.HScale = 1.0; T.Geo.VScale = 1.0;
	T.Geo.LandscapeVerts = Terrain.Verts; T.Geo.LandscapeQuadM = Terrain.QuadM; T.Geo.LandscapeActorZM = Terrain.ActorZM; T.Geo.LandscapeZScale = Terrain.ZScale;
	T.Carved = Heights;

	FHtsEnvImage Biome;
	Biome.Init(CoverSize, CoverSize, 4);
	const double Texel = Side / CoverSize;
	auto Index = [CoverSize, Half, Texel](double Centred) { return FMath::Clamp(int32(FMath::FloorToDouble((Centred + Half) / Texel)), 0, CoverSize - 1); };
	for (int32 J = Index(Box.Min.Y - OffY); J <= Index(Box.Max.Y - OffY); ++J)
		for (int32 I = Index(Box.Min.X - OffX); I <= Index(Box.Max.X - OffX); ++I)
		{
			const double X = -Half + (I + 0.5) * Texel + OffX, Y = -Half + (J + 0.5) * Texel + OffY;      // game position of the texel's centre
			double Road = 0.0;
			const int32 Gc = FMath::Clamp(int32((X - Ground.X0) / Ground.TexelM), 0, Ground.Size - 1), Gr = FMath::Clamp(int32((Ground.Y0 + Y) / Ground.TexelM), 0, Ground.Size - 1);
			const bool bBuilt = Ground.Rgba[(int64(Gr) * Ground.Size + Gc) * 4 + 2] > 127;
			if (bBuilt || !RoadDistanceM(Ground, X, Y, Road) || Road < ClearM) continue;
			const uint8 Trees = Cover[int64(J) * CoverSize + I];
			const int32 Vc = FMath::Clamp(FMath::RoundToInt((X - OffX + Half) / Terrain.QuadM), 0, Terrain.Verts - 1), Vr = FMath::Clamp(FMath::RoundToInt((Y - OffY + Half) / Terrain.QuadM), 0, Terrain.Verts - 1);
			// species: chir pine 900-1,500 m, banj oak 1,000-2,500 m (review cited in Docs/PLAN_SHEET.md A3). The placer takes the stronger of the two layers with a random weight, so
			// a broadleaf layer of 0.75 of the cover gives about 1 broadleaf in 5 (pine country), 1.25 gives mostly oak from 2,000 m (design values)
			const double Broad = 0.75 + 0.5 * FMath::SmoothStep(1500.0, 2000.0, T.Z(Heights[int64(Vr) * Terrain.Verts + Vc]));
			Biome.Set(I, J, 0, Trees);
			Biome.Set(I, J, 1, uint8(FMath::Min(255, FMath::RoundToInt(Trees * Broad))));
			Biome.Set(I, J, 3, 255);
		}

	FHtsEnvLayers Layers;
	Layers.Res = CoverSize;
	FHtsEnvInstances All;
	if (!FHtsEnvGen::Forest(T, Layers, Biome, FHtsForestOptions(), All, OutError)) return false;

	constexpr double KeepCellM = 32.0;
	TMap<FIntPoint, TArray<FVector>> Keep;           // a river square has about a hundred thousand circles: by cell, not one by one
	for (const FVector& K : KeepOut)
		for (int32 J = FMath::FloorToInt32((K.Y - K.Z) / KeepCellM); J <= FMath::FloorToInt32((K.Y + K.Z) / KeepCellM); ++J)
			for (int32 I = FMath::FloorToInt32((K.X - K.Z) / KeepCellM); I <= FMath::FloorToInt32((K.X + K.Z) / KeepCellM); ++I)
				Keep.FindOrAdd(FIntPoint(I, J)).Add(K);
	// the exact rule again at every trunk (the mask above is per texel), and positions in game metres
	for (const TPair<FIntPoint, FHtsInstanceFile>& B : All.Blocks)
		for (int32 M = 0; M < B.Value.Names.Num(); ++M)
			for (int32 K = 0; K + 6 < B.Value.Data[M].Num(); K += 7)
			{
				const double* A = &B.Value.Data[M][K];
				const double X = A[0] + OffX, Y = A[1] + OffY;
				double Road = 0.0;
				if (!Box.IsInside(FVector2d(X, Y)) || !RoadDistanceM(Ground, X, Y, Road) || Road < ClearM) continue;
				const TArray<FVector>* Near = Keep.Find(FIntPoint(FMath::FloorToInt32(X / KeepCellM), FMath::FloorToInt32(Y / KeepCellM)));
				if (Near && Near->ContainsByPredicate([X, Y](const FVector& K) { return FMath::Square(X - K.X) + FMath::Square(Y - K.Y) < K.Z * K.Z; })) continue;
				FHtsInstanceFile& F = Out.Blocks.FindOrAdd(B.Key);
				int32 Om = F.Names.Find(B.Value.Names[M]);
				if (Om == INDEX_NONE) { Om = F.Names.Add(B.Value.Names[M]); F.Stride.Add(7); F.Data.AddDefaulted(); }
				F.Data[Om].Append({ X, Y, A[2], A[3], A[4], A[5], A[6] });
				Out.PerMesh.FindOrAdd(B.Value.Names[M]) += 1;
				++Out.Total;
			}
	return true;
}

bool HtsCorridorTrees::KeepOutFromWater(const FString& RiversJson, const FString& LakesJson, TArray<FVector>& Out, FString& OutError)
{
	constexpr double StepM = 8.0, BankM = 6.0;       // circle spacing; room for a crown beside the water (design values)
	TArray<FVector> Add;
	auto Refuse = [&OutError](const TCHAR* Why) { OutError = FString::Printf(TEXT("trees: %s"), Why); return false; };
	auto Points = [](const TSharedPtr<FJsonValue>& V, TArray<FVector2d>& P)
	{
		const TSharedPtr<FJsonObject>* O = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Pts = nullptr;
		if (!V.IsValid() || !V->TryGetObject(O) || !(*O)->TryGetArrayField(TEXT("pts"), Pts)) return false;
		for (const TSharedPtr<FJsonValue>& Pt : *Pts)
		{
			const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
			double X = 0.0, Y = 0.0;
			if (!Pt->TryGetArray(A) || A->Num() < 2 || !(*A)[0]->TryGetNumber(X) || !(*A)[1]->TryGetNumber(Y)) return false;
			P.Emplace(X, Y);
		}
		return true;
	};
	auto Line = [&Add](const FVector2d& A, const FVector2d& B, double R)
	{
		const int32 N = FMath::Max(1, FMath::CeilToInt32((B - A).Size() / StepM));
		for (int32 k = 0; k <= N; ++k) { const FVector2d Q = FMath::Lerp(A, B, double(k) / N); Add.Emplace(Q.X, Q.Y, R); }
	};
	TSharedPtr<FJsonObject> Doc;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(RiversJson), Doc) || !Doc.IsValid() || !Doc->TryGetArrayField(TEXT("rivers"), List)) return Refuse(TEXT("the rivers file does not read"));
	for (const TSharedPtr<FJsonValue>& V : *List)
	{
		TArray<FVector2d> P; double W = 0.0;
		if (!Points(V, P) || !V->AsObject()->TryGetNumberField(TEXT("width"), W)) return Refuse(TEXT("a river has no width and points"));
		for (int32 i = 1; i < P.Num(); ++i) Line(P[i - 1], P[i], W * 0.5 + BankM);
	}
	Doc.Reset();
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(LakesJson), Doc) || !Doc.IsValid() || !Doc->TryGetArrayField(TEXT("lakes"), List)) return Refuse(TEXT("the lakes file does not read"));
	for (const TSharedPtr<FJsonValue>& V : *List)
	{
		TArray<FVector2d> P;
		if (!Points(V, P) || P.Num() < 3) return Refuse(TEXT("a lake has no ring"));
		FBox2d B(ForceInit);
		for (int32 i = 0; i < P.Num(); ++i) { B += P[i]; Line(P[i], P[(i + 1) % P.Num()], BankM); }
		for (double Y = B.Min.Y + StepM * 0.5; Y < B.Max.Y; Y += StepM)
			for (double X = B.Min.X + StepM * 0.5; X < B.Max.X; X += StepM)
			{
				bool bIn = false;
				for (int32 i = 0, j = P.Num() - 1; i < P.Num(); j = i++)
					if ((P[i].Y > Y) != (P[j].Y > Y) && X < (P[j].X - P[i].X) * (Y - P[i].Y) / (P[j].Y - P[i].Y) + P[i].X) bIn = !bIn;
				if (bIn) Add.Emplace(X, Y, BankM);
			}
	}
	Out.Append(Add);
	return true;
}
