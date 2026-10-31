#include "HtsCorridorTiles.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RapidJsonIncludes.h"

// R2c (31 Oct 2026, the region button): the seam between two tiles of a region, see the header
using namespace HtsCorridor;

namespace
{
	void TilesVerdict(HtsCorridorTiles::FSeamReport& R)
	{
		R.bPass = R.Unmatched == 0 && R.WorstDzM <= HtsCorridorTiles::DzTolM && R.WorstPlanM <= HtsCorridorTiles::PlanTolM && R.WorstBendDeg <= HtsCorridorTiles::BendTolDeg
			&& R.WorstWidthM <= HtsCorridorTiles::WidthTolM && R.TerrainWorstM <= HtsCorridorTiles::TerrainTolM && !R.Names.ContainsByPredicate([](const FString& N) { return N.StartsWith(TEXT("the tiles")); });
	}
}

FString HtsCorridorTiles::FSeamReport::Text() const
{
	return FString::Printf(TEXT("%s: %d / %d edge ends on the line, %d pairs, %d unmatched; worst dz %.4f m, plan %.4f m, bend %.3f deg, width %.3f m; terrain %d shared vertices, worst %.4f m: %s"),
		*Edge, EndsA, EndsB, Pairs, Unmatched, WorstDzM, WorstPlanM, WorstBendDeg, WorstWidthM, TerrainVerts, TerrainWorstM, bPass ? TEXT("PASS") : TEXT("FAIL"));
}

FString HtsCorridorTiles::FSeamReport::Json() const
{
	FString N;
	for (int32 i = 0; i < Names.Num(); ++i) N += FString::Printf(TEXT("%s\"%s\""), i ? TEXT(",") : TEXT(""), *Names[i].Replace(TEXT("\""), TEXT("'")));
	return FString::Printf(TEXT("{\"edge\":\"%s\",\"ends_a\":%d,\"ends_b\":%d,\"pairs\":%d,\"unmatched\":%d,\"worst_dz_m\":%.4f,\"worst_plan_m\":%.4f,\"worst_bend_deg\":%.3f,\"worst_width_m\":%.3f,\"terrain_verts\":%d,\"terrain_worst_m\":%.4f,\"pass\":%s,\"names\":[%s]}"),
		*Edge, EndsA, EndsB, Pairs, Unmatched, WorstDzM, WorstPlanM, WorstBendDeg, WorstWidthM, TerrainVerts, TerrainWorstM, bPass ? TEXT("true") : TEXT("false"), *N);
}

bool HtsCorridorTiles::FindSeam(const FTerrain& A, const FTerrain& B, FSeamLine& Out, FString& OutError)
{
	Out = FSeamLine();
	if (A.Verts < 2 || B.Verts < 2 || !(A.QuadM > 0.0) || A.QuadM != B.QuadM) { OutError = FString::Printf(TEXT("the tiles differ in quad (%.3f vs %.3f m) or are empty"), A.QuadM, B.QuadM); return false; }
	const double Sa = (A.Verts - 1) * A.QuadM, Sb = (B.Verts - 1) * B.QuadM, Tol = 1e-6;
	const double Dx = B.X0 - A.X0, Dy = B.Y0 - A.Y0;
	// a square: x in [X0, X0 + S], y in [Y0 - S, Y0] (row 0 = the north edge)
	if (FMath::Abs(Dx - Sa) <= Tol && FMath::Abs(Dy) <= Tol) { Out.Axis = 0; Out.At = B.X0; Out.Lo = FMath::Max(A.Y0 - Sa, B.Y0 - Sb); Out.Hi = FMath::Min(A.Y0, B.Y0); Out.Text = FString::Printf(TEXT("x = %.3f (A west, B east)"), Out.At); }
	else if (FMath::Abs(Dx + Sb) <= Tol && FMath::Abs(Dy) <= Tol) { Out.Axis = 0; Out.At = A.X0; Out.Lo = FMath::Max(A.Y0 - Sa, B.Y0 - Sb); Out.Hi = FMath::Min(A.Y0, B.Y0); Out.Text = FString::Printf(TEXT("x = %.3f (A east, B west)"), Out.At); }
	else if (FMath::Abs(Dx) <= Tol && FMath::Abs(Dy - Sb) <= Tol) { Out.Axis = 1; Out.At = A.Y0; Out.Lo = FMath::Max(A.X0, B.X0); Out.Hi = FMath::Min(A.X0 + Sa, B.X0 + Sb); Out.Text = FString::Printf(TEXT("y = %.3f (A south, B north)"), Out.At); }
	else if (FMath::Abs(Dx) <= Tol && FMath::Abs(Dy + Sa) <= Tol) { Out.Axis = 1; Out.At = B.Y0; Out.Lo = FMath::Max(A.X0, B.X0); Out.Hi = FMath::Min(A.X0 + Sa, B.X0 + Sb); Out.Text = FString::Printf(TEXT("y = %.3f (A north, B south)"), Out.At); }
	else { OutError = FString::Printf(TEXT("the tiles do not abut: A at (%.1f, %.1f) %.0f m a side, B at (%.1f, %.1f) %.0f m"), A.X0, A.Y0, Sa, B.X0, B.Y0, Sb); return false; }
	return true;
}

void HtsCorridorTiles::CompareTerrainEdge(const FTerrain& A, const FTerrain& B, FSeamReport& R)
{
	FSeamLine S; FString Err;
	R.TerrainVerts = 0; R.TerrainWorstM = 0.0;
	if (!FindSeam(A, B, S, Err)) { R.Names.Add(Err); TilesVerdict(R); return; }
	R.Edge = S.Text;
	// one height lattice (R2c: the region's z scale): the difference in lattice steps is exact; different lattices are compared in metres and named (their steps are the quantisation)
	const bool bLattice = A.ZScale == B.ZScale;
	const double StepM = A.ZScale / 12800.0, Q = A.QuadM;
	auto Lattice = [&](const FTerrain& T, int32 c, int32 r) { return int64(FMath::RoundToDouble(T.ActorZM / StepM)) + int64(T.R16[int64(r) * T.Verts + c]) - 32768; };
	for (int32 k = 0; k < A.Verts; ++k)
	{
		int32 Ca, Ra, Cb, Rb;
		if (S.Axis == 0) { Ca = FMath::RoundToInt32((S.At - A.X0) / Q); Ra = k; Cb = FMath::RoundToInt32((S.At - B.X0) / Q); Rb = FMath::RoundToInt32((B.Y0 - (A.Y0 - k * Q)) / Q); }
		else { Ra = FMath::RoundToInt32((A.Y0 - S.At) / Q); Ca = k; Rb = FMath::RoundToInt32((B.Y0 - S.At) / Q); Cb = FMath::RoundToInt32((A.X0 + k * Q - B.X0) / Q); }
		if (Ca < 0 || Ca >= A.Verts || Ra < 0 || Ra >= A.Verts || Cb < 0 || Cb >= B.Verts || Rb < 0 || Rb >= B.Verts) continue;
		const double D = bLattice ? double(Lattice(A, Ca, Ra) - Lattice(B, Cb, Rb)) * StepM : A.HeightM(Ca, Ra) - B.HeightM(Cb, Rb);
		R.TerrainWorstM = FMath::Max(R.TerrainWorstM, FMath::Abs(D)); ++R.TerrainVerts;
	}
	if (!bLattice) R.Names.Add(FString::Printf(TEXT("the tiles quantise heights on different lattices (z scale %.6f vs %.6f): steps up to %.3f m at the seam are the quantisation, not the DEM; build the region with one z_scale"), A.ZScale, B.ZScale, 0.5 * (A.ZScale + B.ZScale) / 12800.0));
	TilesVerdict(R);
}

void HtsCorridorTiles::MatchEnds(const TArray<FEdgeEnd>& A, const TArray<FEdgeEnd>& B, const FSeamLine& S, FSeamReport& R)
{
	auto OnLine = [&](const FEdgeEnd& E) { const double U = S.Axis == 0 ? E.P.X : E.P.Y, V = S.Axis == 0 ? E.P.Y : E.P.X; return FMath::Abs(U - S.At) <= PlanTolM && V >= S.Lo - PlanTolM && V <= S.Hi + PlanTolM; };
	TArray<const FEdgeEnd*> Ea, Eb;
	for (const FEdgeEnd& E : A) if (OnLine(E)) Ea.Add(&E);
	for (const FEdgeEnd& E : B) if (OnLine(E)) Eb.Add(&E);
	R.EndsA = Ea.Num(); R.EndsB = Eb.Num(); R.Pairs = 0; R.Unmatched = 0; R.Edge = S.Text;
	TArray<bool> Used; Used.Init(false, Eb.Num());
	for (const FEdgeEnd* Pa : Ea)
	{
		int32 Best = INDEX_NONE; double BestD = PlanTolM;
		for (int32 j = 0; j < Eb.Num(); ++j) { if (Used[j]) continue; const double D = FVector2d(Pa->P.X - Eb[j]->P.X, Pa->P.Y - Eb[j]->P.Y).Size(); if (D <= BestD) { BestD = D; Best = j; } }
		if (Best == INDEX_NONE) { ++R.Unmatched; R.Names.Add(FString::Printf(TEXT("way %lld end at (%.2f, %.2f) on tile A: no partner on tile B within %.0f cm"), Pa->Way, Pa->P.X, Pa->P.Y, 100.0 * PlanTolM)); continue; }
		Used[Best] = true; ++R.Pairs;
		const FEdgeEnd* Pb = Eb[Best];
		const double Dz = FMath::Abs(Pa->P.Z - Pb->P.Z), Dw = FMath::Abs(Pa->WidthM - Pb->WidthM);
		const FVector2d Ta = Pa->Out, Tb = -Pb->Out;
		const double Bend = FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(Ta.X * Tb.Y - Ta.Y * Tb.X), FVector2d::DotProduct(Ta, Tb)));
		R.WorstDzM = FMath::Max(R.WorstDzM, Dz); R.WorstPlanM = FMath::Max(R.WorstPlanM, BestD); R.WorstBendDeg = FMath::Max(R.WorstBendDeg, Bend); R.WorstWidthM = FMath::Max(R.WorstWidthM, Dw);
		if (Dz > DzTolM || Bend > BendTolDeg || Dw > WidthTolM) R.Names.Add(FString::Printf(TEXT("way %lld / %lld at (%.2f, %.2f): dz %.3f m, bend %.2f deg, width %.3f vs %.3f m"), Pa->Way, Pb->Way, Pa->P.X, Pa->P.Y, Dz, Bend, Pa->WidthM, Pb->WidthM));
	}
	for (int32 j = 0; j < Eb.Num(); ++j) if (!Used[j]) { ++R.Unmatched; R.Names.Add(FString::Printf(TEXT("way %lld end at (%.2f, %.2f) on tile B: no partner on tile A within %.0f cm"), Eb[j]->Way, Eb[j]->P.X, Eb[j]->P.Y, 100.0 * PlanTolM)); }
	TilesVerdict(R);
}

bool HtsCorridorTiles::LoadEdgeEnds(const FString& CorridorJson, TArray<FEdgeEnd>& Out, FString& OutError)
{
	Out.Reset();
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *CorridorJson)) { OutError = FString::Printf(TEXT("cannot read %s"), *CorridorJson); return false; }
	Bytes.Add(0);
	rapidjson::Document D;
	D.ParseInsitu<rapidjson::kParseFullPrecisionFlag>(reinterpret_cast<char*>(Bytes.GetData()));
	if (D.HasParseError() || !D.IsObject()) { OutError = FString::Printf(TEXT("%s is not a JSON object"), *CorridorJson); return false; }
	if (!D.HasMember("edge_ends") || !D["edge_ends"].IsArray()) { OutError = FString::Printf(TEXT("%s has no edge_ends (built before R2c?)"), *CorridorJson); return false; }
	for (const rapidjson::Value& V : D["edge_ends"].GetArray())
	{
		if (!V.IsObject()) continue;
		auto Num = [&](const char* K) { return V.HasMember(K) && V[K].IsNumber() ? V[K].GetDouble() : 0.0; };
		FEdgeEnd E;
		E.Way = V.HasMember("way") && V["way"].IsInt64() ? V["way"].GetInt64() : 0; E.Node = V.HasMember("node") && V["node"].IsInt64() ? V["node"].GetInt64() : 0;
		E.Road = int32(Num("road")); E.bAtStart = V.HasMember("at") && V["at"].IsString() && FCStringAnsi::Strcmp(V["at"].GetString(), "start") == 0;
		E.P = FVector3d(Num("x"), Num("y"), Num("z"));
		if (V.HasMember("out") && V["out"].IsArray() && V["out"].Size() >= 2) E.Out = FVector2d(V["out"][0].GetDouble(), V["out"][1].GetDouble());
		E.WidthM = Num("width_m"); E.HeightM = Num("height_m"); E.BlendM = Num("blend_m");
		Out.Add(E);
	}
	return true;
}

bool HtsCorridorTiles::CheckSeams(const FString& DirA, const FString& DirB, FSeamReport& R, FString& OutError)
{
	R = FSeamReport();
	FTerrain Ta, Tb; TArray<FEdgeEnd> Ea, Eb; FSeamLine S;
	if (!LoadTerrain(DirA / TEXT("terrain.json"), Ta, OutError) || !LoadTerrain(DirB / TEXT("terrain.json"), Tb, OutError)) return false;
	if (!FindSeam(Ta, Tb, S, OutError)) return false;
	if (!LoadEdgeEnds(DirA / TEXT("corridor.json"), Ea, OutError) || !LoadEdgeEnds(DirB / TEXT("corridor.json"), Eb, OutError)) return false;
	CompareTerrainEdge(Ta, Tb, R);
	MatchEnds(Ea, Eb, S, R);
	return true;
}
