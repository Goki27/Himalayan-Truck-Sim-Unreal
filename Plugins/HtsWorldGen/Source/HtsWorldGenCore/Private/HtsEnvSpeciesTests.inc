// Tests of the Himalayan species rules of the forest: deodar and Himalayan hemlock replace part of the pines and spruces by altitude and aspect
// (included into the anonymous namespace of HtsEnvSelfTest.cpp; uses FRun, MakeTerrain, PlainLayers and the helpers there).

struct FTree7 { FString Mesh; double X, Y, Z, Yaw, S; };

TArray<FTree7> Flat7(const FHtsEnvInstances& In)
{
	TArray<FTree7> Out;
	for (const TPair<FIntPoint, FHtsInstanceFile>& B : In.Blocks)
		for (int32 M = 0; M < B.Value.MeshCount(); ++M)
			for (int32 I = 0; I + 7 <= B.Value.Data[M].Num(); I += 7)
			{
				const double* P = &B.Value.Data[M][I];
				Out.Add({ B.Value.Names[M], P[0], P[1], P[2], P[3], P[4] });
			}
	return Out;
}

/** A tilted plane: game height Z0 at y = 0, rising by Slope per metre towards +y (south), i.e. Slope > 0 faces north. */
FHtsEnvTerrain SpeciesHill(double Z0, double Slope)
{
	return MakeTerrain(PlainVerts, PlainQuad, [=](double, double Y) { return Z0 + Slope * Y; }, [=](double, double Y) { return Z0 + Slope * Y; });
}

bool SpeciesForest(const FHtsEnvTerrain& Hill, bool bSpecies, TArray<FTree7>& Out, int32 BandRows = 300)
{
	FHtsEnvLayers L = PlainLayers();
	FHtsEnvImage Biome;
	FString Rep, Err;
	if (!FHtsEnvGen::Biome(Hill, L, Biome, Rep, Err)) return false;
	FHtsForestOptions Fo;
	Fo.bHimalayanSpecies = bSpecies;
	Fo.BandRows = BandRows;
	FHtsEnvInstances F;
	if (!FHtsEnvGen::Forest(Hill, L, Biome, Fo, F, Err)) return false;
	Out = Flat7(F);
	return true;
}

int32 CountPrefix(const TArray<FTree7>& A, const TCHAR* Prefix)
{
	int32 N = 0;
	for (const FTree7& I : A) N += I.Mesh.StartsWith(Prefix) ? 1 : 0;
	return N;
}

int32 CountConifers(const TArray<FTree7>& A) { return CountPrefix(A, TEXT("CO_")); }

void TestHimalayanSpecies(FRun& T)
{
	// ---- unit: the share curves
	T.Near(FHtsEnvGen::DeodarShare(900.0, 0.0), 0.0, 1e-12, TEXT("H01 no deodar at 900 m"));
	T.Near(FHtsEnvGen::DeodarShare(1100.0, 1.0), 0.0, 1e-12, TEXT("H01 the deodar belt starts at 1,100 m"));
	T.Expect(FHtsEnvGen::DeodarShare(1300.0, 0.0) > 0.0 && FHtsEnvGen::DeodarShare(1300.0, 0.0) < FHtsEnvGen::DeodarShare(1500.0, 0.0), TEXT("H01 the deodar share rises between 1,100 and 1,500 m"));
	T.Expect(FHtsEnvGen::DeodarShare(1900.0, 0.0) > 0.2 && FHtsEnvGen::DeodarShare(1900.0, 1.0) <= 0.40 + 1e-12, TEXT("H01 deodar is about a third of the conifers at 1,900 m and never more than 40 %"));
	T.Expect(FHtsEnvGen::DeodarShare(1900.0, 1.0) > FHtsEnvGen::DeodarShare(1900.0, -1.0), TEXT("H01 deodar prefers the shaded (north) side"));
	T.Expect(FHtsEnvGen::DeodarShare(1900.0, -1.0) > 0.1, TEXT("H01 deodar still grows on a south facing slope"));
	T.Near(FHtsEnvGen::DeodarShare(2700.0, 0.0), 0.0, 1e-12, TEXT("H01 no deodar from 2,700 m"));
	T.Near(FHtsEnvGen::HemlockShare(1900.0, 1.0), 0.0, 1e-12, TEXT("H02 no hemlock at 1,900 m"));
	T.Near(FHtsEnvGen::HemlockShare(2700.0, -1.0), 0.0, 1e-12, TEXT("H02 no hemlock on a south facing slope"));
	T.Expect(FHtsEnvGen::HemlockShare(2700.0, 1.0) > 0.25 && FHtsEnvGen::HemlockShare(2700.0, 1.0) <= 0.35 + 1e-12, TEXT("H02 hemlock is up to a third of the conifers on a cold north slope at 2,700 m"));
	T.Expect(FHtsEnvGen::HemlockShare(2700.0, 0.0) < 0.1 * FHtsEnvGen::HemlockShare(2700.0, 1.0) + 0.02, TEXT("H02 hemlock hardly grows on level ground"));
	T.Near(FHtsEnvGen::HemlockShare(3600.0, 1.0), 0.0, 1e-12, TEXT("H02 no hemlock above 3,500 m"));
	bool bBound = true, bMono = true;
	double Prev = 0.0;
	for (double A = 0.0; A <= 5000.0; A += 25.0)
		for (double N = -1.0; N <= 1.0; N += 0.25)
		{
			const double D = FHtsEnvGen::DeodarShare(A, N), H = FHtsEnvGen::HemlockShare(A, N);
			bBound &= D >= 0.0 && D <= 0.40 + 1e-12 && H >= 0.0 && H <= 0.35 + 1e-12 && D + H <= 0.75 + 1e-12;
		}
	for (double A = 1000.0; A <= 1500.0; A += 10.0) { const double D = FHtsEnvGen::DeodarShare(A, 0.0); bMono &= D >= Prev - 1e-12; Prev = D; }
	T.Expect(bBound, TEXT("H03 the shares stay in [0, 0.40] and [0, 0.35] at every altitude and aspect"));
	T.Expect(bMono, TEXT("H03 the deodar share rises without a step across its lower edge"));
	const double Bad[] = { std::nan(""), -1e300, 1e300, -50.0 };
	bool bFinite = true;
	for (double V : Bad)
	{
		const double D = FHtsEnvGen::DeodarShare(V, 0.0), H = FHtsEnvGen::HemlockShare(V, 0.0), Dn = FHtsEnvGen::DeodarShare(1900.0, V), Hn = FHtsEnvGen::HemlockShare(2700.0, V);
		bFinite &= FMath::IsFinite(D) && FMath::IsFinite(H) && FMath::IsFinite(Dn) && FMath::IsFinite(Hn) && D >= 0.0 && H >= 0.0 && Dn >= 0.0 && Hn >= 0.0 && Dn <= 0.40 + 1e-12 && Hn <= 0.35 + 1e-12;
	}
	T.Expect(bFinite, TEXT("H04 break: NaN, huge and negative altitude or aspect give a finite share in range"));
	T.Near(FHtsEnvGen::DeodarShare(std::nan(""), 0.0), 0.0, 1e-12, TEXT("H04 a NaN altitude grows no deodar"));

	// ---- integration: the whole forest on tilted planes at altitude
	TArray<FTree7> Off, A, B, C, D, E;
	const FHtsEnvTerrain Level19 = SpeciesHill(190.0, 0.0), North27 = SpeciesHill(270.0, 0.10), South27 = SpeciesHill(270.0, -0.10), Low10 = SpeciesHill(100.0, 0.0), High33 = SpeciesHill(330.0, 0.05);
	T.Expect(SpeciesForest(Level19, true, A) && SpeciesForest(North27, true, B) && SpeciesForest(South27, true, C) && SpeciesForest(Low10, true, D) && SpeciesForest(High33, true, E), TEXT("H05 forests at 1,000 to 3,300 m"));
	const int32 ConA = CountConifers(A) + CountPrefix(A, TEXT("CO_Deodar")) * 0;       // (CO_Deodar and CO_Hemlock start with CO_ too, so they are inside the count)
	T.Expect(ConA > 100, TEXT("H05 the 1,900 m plain grows conifers"), FString::Printf(TEXT("%d"), ConA));
	const int32 DeoA = CountPrefix(A, TEXT("CO_Deodar_")), HemA = CountPrefix(A, TEXT("CO_Hemlock_"));
	T.Expect(DeoA > ConA / 10 && DeoA < ConA / 2 && HemA == 0, TEXT("H05 at 1,900 m: 10 to 50 % of the conifers are deodar, none is hemlock"), FString::Printf(TEXT("%d of %d, hemlock %d"), DeoA, ConA, HemA));
	const int32 ConB = CountConifers(B), HemB = CountPrefix(B, TEXT("CO_Hemlock_")), DeoB = CountPrefix(B, TEXT("CO_Deodar_"));
	T.Expect(ConB > 100 && HemB > ConB / 10 && HemB > DeoB * 3, TEXT("H06 on a north slope at 2,700 m hemlock is over a tenth of the conifers and the deodar is nearly gone"), FString::Printf(TEXT("hemlock %d deodar %d of %d"), HemB, DeoB, ConB));
	T.Expect(CountPrefix(C, TEXT("CO_Hemlock_")) == 0 && CountConifers(C) > 100, TEXT("H06 a south facing slope at 2,700 m grows no hemlock"), FString::Printf(TEXT("%d"), CountPrefix(C, TEXT("CO_Hemlock_"))));
	T.Expect(CountPrefix(D, TEXT("CO_Deodar_")) == 0 && CountPrefix(D, TEXT("CO_Hemlock_")) == 0, TEXT("H07 at 1,000 m neither species grows"));
	T.Expect(CountPrefix(E, TEXT("CO_Deodar_")) == 0, TEXT("H07 no deodar at 3,300 m"), FString::Printf(TEXT("%d"), CountPrefix(E, TEXT("CO_Deodar_"))));

	// ---- the output of everything else stays the same: switch the species off and compare tree by tree
	for (const FHtsEnvTerrain* Hill : { &Level19, &North27, &Low10 })
	{
		TArray<FTree7> On, Base;
		SpeciesForest(*Hill, true, On);
		SpeciesForest(*Hill, false, Base);
		T.Expect(CountPrefix(Base, TEXT("CO_Deodar_")) + CountPrefix(Base, TEXT("CO_Hemlock_")) == 0, TEXT("H08 with the species off no new mesh is named"));
		T.Expect(On.Num() == Base.Num() && On.Num() > 100, TEXT("H08 the species change no tree count (the density budget stays)"), FString::Printf(TEXT("%d vs %d"), On.Num(), Base.Num()));
		TMap<FString, const FTree7*> ByPlace;
		for (const FTree7& I : Base) ByPlace.Add(FString::Printf(TEXT("%.2f %.2f"), I.X, I.Y), &I);
		int32 Same = 0, Swapped = 0, Wrong = 0;
		for (const FTree7& I : On)
		{
			const FTree7** O = ByPlace.Find(FString::Printf(TEXT("%.2f %.2f"), I.X, I.Y));
			if (!O) { ++Wrong; continue; }
			const bool bNew = I.Mesh.StartsWith(TEXT("CO_Deodar_")) || I.Mesh.StartsWith(TEXT("CO_Hemlock_"));
			if (!bNew) { (I.Mesh == (*O)->Mesh && I.Z == (*O)->Z && I.Yaw == (*O)->Yaw && I.S == (*O)->S) ? ++Same : ++Wrong; }
			else { ((*O)->Mesh.StartsWith(TEXT("CO_Pine_")) || (*O)->Mesh.StartsWith(TEXT("CO_Spruce_"))) && I.Z == (*O)->Z && I.Yaw == (*O)->Yaw ? ++Swapped : ++Wrong; }
		}
		T.Expect(Wrong == 0, TEXT("H09 every tree is where it was: others identical (mesh, height, yaw, scale), new species only replace a pine or a spruce at the same place"), FString::Printf(TEXT("%d different, %d same, %d swapped"), Wrong, Same, Swapped));
	}

	// ---- road clearance, crowns apart, tables and scales
	{
		bool bRoad = true, bApart = true;
		for (const FTree7& I : A) if ((I.Mesh.StartsWith(TEXT("CO_Deodar_")) || I.Mesh.StartsWith(TEXT("CO_Hemlock_"))) && FMath::Abs(I.Y) < 8.0) bRoad = false;
		for (const FTree7& I : B) if ((I.Mesh.StartsWith(TEXT("CO_Deodar_")) || I.Mesh.StartsWith(TEXT("CO_Hemlock_"))) && FMath::Abs(I.Y) < 8.0) bRoad = false;
		T.Expect(bRoad, TEXT("H10 R8: no deodar and no hemlock within 8 m of the road axis (3 m half width + the biome's clearance)"));
		for (int32 I = 0; I < B.Num() && bApart; ++I)
			for (int32 J = I + 1; J < B.Num(); ++J)
				if (Dist2D(B[I].X, B[I].Y, B[J].X, B[J].Y) < 5.2 - 0.02) { bApart = false; break; }
		T.Expect(bApart, TEXT("H10 two conifer crowns still do not touch after the species swap"));
		TSet<FString> Deo, Hem;
		bool bScale = true, bNames = true;
		TArray<FTree7> All = A;
		All.Append(B);
		All.Append(E);
		for (const FTree7& I : All)
		{
			if (I.Mesh.StartsWith(TEXT("CO_Deodar_"))) { Deo.Add(I.Mesh); bScale &= I.S >= 0.9 - 1e-9 && I.S <= 1.15 + 1e-9; }
			if (I.Mesh.StartsWith(TEXT("CO_Hemlock_"))) { Hem.Add(I.Mesh); bScale &= I.S >= 0.9 - 1e-9 && I.S <= 1.20 + 1e-9; }
		}
		for (const FString& N : Deo) bNames &= N == TEXT("CO_Deodar_01") || N == TEXT("CO_Deodar_02") || N == TEXT("CO_Deodar_03") || N == TEXT("CO_Deodar_04");
		for (const FString& N : Hem) bNames &= N == TEXT("CO_Hemlock_01") || N == TEXT("CO_Hemlock_02") || N == TEXT("CO_Hemlock_03");
		T.Expect(bScale && bNames, TEXT("H11 deodar CO_Deodar_01..04 scaled 0.9-1.15, hemlock CO_Hemlock_01..03 scaled 0.9-1.20"));
		T.Expect(Deo.Num() == 4 && Hem.Num() == 3, TEXT("H11 every variant of both species is used"), FString::Printf(TEXT("%d deodar, %d hemlock variants"), Deo.Num(), Hem.Num()));
	}

	// ---- determinism, bands, the default
	{
		TArray<FTree7> A2, A3;
		SpeciesForest(Level19, true, A2);
		SpeciesForest(Level19, true, A3, 25);
		bool bSame = A.Num() == A2.Num();
		for (int32 I = 0; bSame && I < A.Num(); ++I) bSame &= A[I].Mesh == A2[I].Mesh && A[I].X == A2[I].X && A[I].Y == A2[I].Y;
		T.Expect(bSame, TEXT("H12 the species are deterministic"));
		const int32 Dn = CountPrefix(A3, TEXT("CO_Deodar_"));
		T.Expect(FMath::Abs(Dn - DeoA) <= DeoA / 5 + 3, TEXT("H12 bands of 25 rows give the same deodar count within a fifth (seams)"), FString::Printf(TEXT("%d vs %d"), Dn, DeoA));
		FHtsForestOptions Def;
		T.Expect(Def.bHimalayanSpecies, TEXT("H12 the species are on by default"));
	}
}
