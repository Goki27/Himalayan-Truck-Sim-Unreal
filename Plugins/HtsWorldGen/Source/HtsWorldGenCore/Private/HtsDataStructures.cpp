#include "HtsDataStructures.h"

#include "HtsFinalizeCommon.h"
#include "HtsFinalizePart4.h"
#include "HtsRoadBuildIo.h"
#include "HtsRoadBuildMath.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "RapidJsonIncludes.h"

#include <algorithm>
#include <cmath>

using namespace HtsRoadBuildMath;
using namespace HtsFinalizeCommon;
using namespace HtsFinalizeState;

namespace HtsDataStructuresImpl
{
	// ---- Tools/roads/structures.py, netutil.py
	constexpr double FillM = 12.0, CutM = 16.0, MinRunM = 40.0, MergeGapM = 30.0, PadM = 8.0, OsmMinClearanceM = 3.0, RiverMarginM = 7.0, MinRiverSpanM = 14.0;
	constexpr double MinOsmSpanM = 12.0, MinRiverPieceM = 10.0, RiverMergeGapM = 6.0;
	constexpr double StackDzM = 5.0, StackMinM = 1.0, StackMaxM = 140.0, StackNearPadM = 16.0, StackGapM = 10.0;
	constexpr int32 StackMaxCls = 3;
	constexpr double RiverGrid = 64.0, StackGrid = 32.0;

	/** The kinds, in the order of their names (river < tunnel < viaduct): the sort of the intervals compares the names. */
	enum EKind : int32 { KNone = -1, KRiver = 0, KTunnel = 1, KViaduct = 2, KOsm = 3 };
	const TCHAR* KindName(int32 K) { switch (K) { case KRiver: return TEXT("river"); case KTunnel: return TEXT("tunnel"); case KViaduct: return TEXT("viaduct"); case KOsm: return TEXT("osm"); default: return TEXT(""); } }

	struct FIv { double A, B; };
	struct FKindIv { double A, B; int32 Kind; };

	/** structures.runs_of: the path-distance intervals of the runs of consecutive true samples. */
	void RunsOf(const TArray<uint8>& Mask, const TArray<double>& S, TArray<FIv>& Out)
	{
		Out.Reset();
		const int32 N = Mask.Num();
		int32 I = 0;
		while (I < N)
		{
			if (!Mask[I]) { ++I; continue; }
			int32 J = I;
			while (J + 1 < N && Mask[J + 1]) ++J;
			Out.Add(FIv{ I > 0 ? S[FMath::Max(I - 1, 0)] : S[I], J < N - 1 ? S[FMath::Min(J + 1, N - 1)] : S[J] });
			I = J + 1;
		}
	}

	/** structures.merge: sort the intervals and join those that lie within Gap of the one before. */
	void MergeIv(TArray<FIv>& Iv, double Gap)
	{
		std::stable_sort(Iv.GetData(), Iv.GetData() + Iv.Num(), [](const FIv& L, const FIv& R) { return L.A != R.A ? L.A < R.A : L.B < R.B; });
		TArray<FIv> Out;
		for (const FIv& V : Iv)
		{
			if (Out.Num() > 0 && V.A - Out.Last().B <= Gap) Out.Last().B = FMath::Max(Out.Last().B, V.B);
			else Out.Add(V);
		}
		Iv = MoveTemp(Out);
	}

	struct FRiver { double Width = 0.0; TArray<FVector3d> Pts; };

	bool LoadRivers(const FString& File, TArray<FRiver>& Out, FString& Err)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *File)) { Err = FString::Printf(TEXT("cannot read %s"), *File); return false; }
		Bytes.Add(0);
		rapidjson::Document Doc;
		Doc.ParseInsitu(reinterpret_cast<char*>(Bytes.GetData()));
		if (Doc.HasParseError() || !Doc.IsObject() || !Doc.HasMember("rivers") || !Doc["rivers"].IsArray()) { Err = FString::Printf(TEXT("%s: no rivers array"), *File); return false; }
		for (const rapidjson::Value& E : Doc["rivers"].GetArray())
		{
			FRiver R;
			R.Width = E["width"].GetDouble();
			for (const rapidjson::Value& P : E["pts"].GetArray()) R.Pts.Add(FVector3d(P[0].GetDouble(), P[1].GetDouble(), P[2].GetDouble()));
			Out.Add(MoveTemp(R));
		}
		return true;
	}

	struct FSample { int32 Road; double T, X, Y, Z, Half; };

	/** structures.find_stacks: the stretches of a road that lie over another road (or another leg of itself) that is 5 m or more lower: road uid -> (s0, s1) stretches. */
	void FindStacks(const TArray<FHtsBuiltRoad>& Roads, const TArray<FJunction>& Juncs, TMap<int32, TArray<FIv>>& Out)
	{
		const double G = StackGrid;
		struct FRoadSmp { TArray<double> T, X, Y, Z; double Half = 0.0; };
		TArray<FRoadSmp> Smp;
		Smp.SetNum(Roads.Num());
		TMap<int64, TArray<FSample>> Cells;
		for (int32 ri = 0; ri < Roads.Num(); ++ri)
		{
			const FHtsBuiltRoad& R = Roads[ri];
			FRoadSmp& M = Smp[ri];
			const int32 N = R.Pts.Num();
			TArray<double> S, Px, Py, Pz;
			Cumulative(R.Pts, S);
			Px.SetNumUninitialized(N); Py.SetNumUninitialized(N); Pz.SetNumUninitialized(N);
			for (int32 i = 0; i < N; ++i) { Px[i] = R.Pts[i].X; Py[i] = R.Pts[i].Y; Pz[i] = R.Pts[i].Z; }
			NpArange(S[N - 1] + 1.0e-6, 2.0, M.T);
			const int32 K = M.T.Num();
			M.X.SetNumUninitialized(K); M.Y.SetNumUninitialized(K); M.Z.SetNumUninitialized(K);
			for (int32 k = 0; k < K; ++k)
			{
				M.X[k] = NpInterp(M.T[k], S.GetData(), Px.GetData(), N); M.Y[k] = NpInterp(M.T[k], S.GetData(), Py.GetData(), N); M.Z[k] = NpInterp(M.T[k], S.GetData(), Pz.GetData(), N);
			}
			M.Half = R.Width * 0.5 + FHtsRoadClasses::Get(R.Cls).Shoulder;
			for (int32 k = 0; k < K; ++k) Cells.FindOrAdd(CellKey(PyCell(M.X[k], G), PyCell(M.Y[k], G))).Add(FSample{ ri, M.T[k], M.X[k], M.Y[k], M.Z[k], M.Half });
		}
		// the pads in a hash (a road only looks at the pads near it)
		const double PadG = 256.0;
		TMap<int64, TArray<int32>> PadGrid;
		for (int32 ji = 0; ji < Juncs.Num(); ++ji) PadGrid.FindOrAdd(CellKey(PyCell(Juncs[ji].X, PadG), PyCell(Juncs[ji].Y, PadG))).Add(ji);
		for (int32 ri = 0; ri < Roads.Num(); ++ri)
		{
			const FHtsBuiltRoad& R = Roads[ri];
			if (R.Cls > StackMaxCls || R.bBridge || R.bTunnel) continue;
			const FRoadSmp& M = Smp[ri];
			const int32 K = M.T.Num();
			if (K < 3) continue;
			double MinX = M.X[0], MaxX = M.X[0], MinY = M.Y[0], MaxY = M.Y[0];
			for (int32 k = 1; k < K; ++k) { MinX = FMath::Min(MinX, M.X[k]); MaxX = FMath::Max(MaxX, M.X[k]); MinY = FMath::Min(MinY, M.Y[k]); MaxY = FMath::Max(MaxY, M.Y[k]); }
			TArray<const TArray<FSample>*> Want;
			for (int64 Gi = PyCell(MinX, G) - 1; Gi < PyCell(MaxX, G) + 2; ++Gi)
			{
				for (int64 Gj = PyCell(MinY, G) - 1; Gj < PyCell(MaxY, G) + 2; ++Gj)
				{
					if (const TArray<FSample>* L = Cells.Find(CellKey(Gi, Gj))) Want.Add(L);
				}
			}
			if (Want.Num() == 0) continue;
			TArray<uint8> Over;
			Over.Init(0, K);
			bool bAny = false;
			for (int32 k = 0; k < K; ++k)
			{
				bool bHit = false;
				for (const TArray<FSample>* L : Want)
				{
					for (const FSample& C : *L)
					{
						const double Dx = M.X[k] - C.X, Dy = M.Y[k] - C.Y;
						const double Reach = M.Half + C.Half + 1.0;
						if (!(Dx * Dx + Dy * Dy < Reach * Reach)) continue;
						if (!(M.Z[k] - C.Z >= StackDzM)) continue;
						if (C.Road == ri && std::fabs(M.T[k] - C.T) < 40.0) continue;               // a road's own neighbouring stretch is no other leg
						bHit = true;
						break;
					}
					if (bHit) break;
				}
				Over[k] = bHit;
				if (bHit) bAny = true;
			}
			if (!bAny) continue;
			if (Juncs.Num() > 0)                                                                     // not at the approach to a junction
			{
				const double Mx = NpSum(M.X.GetData(), K) / static_cast<double>(K), My = NpSum(M.Y.GetData(), K) / static_cast<double>(K);
				const double Sel = 0.5 * M.T.Last() + 80.0;
				TArray<uint8> Near;
				Near.Init(0, K);
				const int64 Span = static_cast<int64>(std::ceil(Sel / PadG)) + 1;
				for (int64 Gi = PyCell(Mx, PadG) - Span; Gi <= PyCell(Mx, PadG) + Span; ++Gi)
				{
					for (int64 Gj = PyCell(My, PadG) - Span; Gj <= PyCell(My, PadG) + Span; ++Gj)
					{
						const TArray<int32>* L = PadGrid.Find(CellKey(Gi, Gj));
						if (!L) continue;
						for (const int32 ji : *L)
						{
							const FJunction& J = Juncs[ji];
							if (!(std::hypot(J.X - Mx, J.Y - My) < Sel)) continue;
							for (int32 k = 0; k < K; ++k) { if (std::hypot(M.X[k] - J.X, M.Y[k] - J.Y) < J.R + StackNearPadM) Near[k] = 1; }
						}
					}
				}
				for (int32 k = 0; k < K; ++k) { if (Near[k]) Over[k] = 0; }
			}
			TArray<FIv> Ivs;
			int32 I = 0;
			while (I < K)
			{
				if (!Over[I]) { ++I; continue; }
				int32 J = I;
				while (J + 1 < K && Over[J + 1]) ++J;
				Ivs.Add(FIv{ M.T[I] - 1.0, M.T[J] + 1.0 });
				I = J + 1;
			}
			TArray<FIv> Merged;
			for (const FIv& V : Ivs)
			{
				if (Merged.Num() > 0 && V.A - Merged.Last().B <= StackGapM) Merged.Last().B = V.B;
				else Merged.Add(V);
			}
			TArray<FIv> Keep;
			for (const FIv& V : Merged)
			{
				const double A = FMath::Max(V.A, 0.0), B = FMath::Min(V.B, M.T.Last());
				if (StackMinM <= B - A && B - A <= StackMaxM) Keep.Add(FIv{ A, B });
			}
			if (Keep.Num() > 0) Out.Add(R.Uid, MoveTemp(Keep));
		}
	}
}

FString FHtsDataStructuresStats::ToString() const
{
	return FString::Printf(TEXT("%lld roads -> %lld pieces; stacks: %lld stretches (%.1f km); pieces: viaduct %lld (%.1f km), river %lld (%.1f km), osm %lld (%.1f km), tunnel %lld (%.1f km); %lld map bridge / tunnel flags dropped (no real clearance)\n"
		"seconds: read %.1f, stacks %.1f, roads %.1f, write %.1f, total %.1f"),
		RoadsIn, RoadsOut, StackStretches, StackKm, Viaducts, ViaductKm, Rivers, RiverKm, Osm, OsmKm, Tunnels, TunnelKm, Unflagged, SecondsRead, SecondsStacks, SecondsRoads, SecondsWrite, SecondsTotal);
}

bool FHtsDataStructures::Run(const FHtsDataStructuresOptions& Options, FString& OutError)
{
	using namespace HtsDataStructuresImpl;
	const double T0 = FPlatformTime::Seconds();
	Stats = FHtsDataStructuresStats();
	TArray<FHtsBuiltRoad> Roads;
	TArray<FJunction> Juncs;
	if (!HtsRoadBuildIo::ReadRawNetwork(Options.RoadsFile, Roads, OutError) || !HtsRoadBuildIo::ReadJunctions(Options.RoadsFile, Juncs, OutError)) return false;
	FHtsGeoRef Geo;
	Geo.LandscapeVerts = Options.LandscapeVerts;
	FTerrain Terrain;
	if (!Terrain.LoadNpy(Options.TerrainFile, Geo.LandscapeVerts, Geo.LandscapeCornerM(), Geo.LandscapeQuadM, OutError)) return false;
	TArray<FRiver> Rivers;
	if (!LoadRivers(Options.RiversFile, Rivers, OutError)) return false;
	Stats.RoadsIn = Roads.Num();
	Stats.SecondsRead = FPlatformTime::Seconds() - T0;
	double T = FPlatformTime::Seconds();

	// river segments in a hash grid
	const double G = RiverGrid;
	TMap<int64, TArray<TPair<int32, int32>>> Rg;
	for (int32 ri = 0; ri < Rivers.Num(); ++ri)
	{
		const FRiver& Rv = Rivers[ri];
		for (int32 k = 0; k + 1 < Rv.Pts.Num(); ++k)
		{
			const double X0 = FMath::Min(Rv.Pts[k].X, Rv.Pts[k + 1].X), X1 = FMath::Max(Rv.Pts[k].X, Rv.Pts[k + 1].X);
			const double Y0 = FMath::Min(Rv.Pts[k].Y, Rv.Pts[k + 1].Y), Y1 = FMath::Max(Rv.Pts[k].Y, Rv.Pts[k + 1].Y);
			for (int64 Gi = PyCell(X0 - Rv.Width, G); Gi < PyCell(X1 + Rv.Width, G) + 1; ++Gi)
			{
				for (int64 Gj = PyCell(Y0 - Rv.Width, G); Gj < PyCell(Y1 + Rv.Width, G) + 1; ++Gj) Rg.FindOrAdd(CellKey(Gi, Gj)).Emplace(ri, k);
			}
		}
	}
	TMap<int32, TArray<FIv>> Stacks;
	FindStacks(Roads, Juncs, Stacks);
	{
		int64 N = 0;
		double Len = 0.0;
		for (const TPair<int32, TArray<FIv>>& S : Stacks) { N += S.Value.Num(); for (const FIv& V : S.Value) Len += V.B - V.A; }
		Stats.StackStretches = N;
		Stats.StackKm = Len / 1000.0;
		UE_LOG(LogHtsWorldGen, Log, TEXT("data structures: stacked roads: %lld road stretches (%.1f km) lie over another road and become bridge decks"), N, Len / 1000.0);
	}
	Stats.SecondsStacks = FPlatformTime::Seconds() - T;
	T = FPlatformTime::Seconds();

	int32 NextUid = 0;
	for (const FHtsBuiltRoad& R : Roads) NextUid = FMath::Max(NextUid, R.Uid);
	++NextUid;
	int32 NKey = 0;
	TArray<FHtsBuiltRoad> Out;
	TMap<int32, int32> RemapLast;                                  // old uid -> uid of the piece that now holds the road's END
	for (const FHtsBuiltRoad& R0 : Roads)
	{
		FHtsBuiltRoad R = R0;
		const TArray<FVector3d>& P = R.Pts;
		const int32 N = P.Num();
		TArray<double> S, Px, Py, Pz;
		Cumulative(P, S);
		Px.SetNumUninitialized(N); Py.SetNumUninitialized(N); Pz.SetNumUninitialized(N);
		for (int32 i = 0; i < N; ++i) { Px[i] = P[i].X; Py[i] = P[i].Y; Pz[i] = P[i].Z; }
		const double L = S.Last();
		TArray<double> Dz;
		Dz.SetNumUninitialized(N);
		double DzMax = 0.0;
		for (int32 i = 0; i < N; ++i) { Dz[i] = P[i].Z - Terrain.Sample(P[i].X, P[i].Y); if (i == 0 || Dz[i] > DzMax) DzMax = Dz[i]; }
		TArray<FKindIv> Ivs;
		// --- map flags: real clearance only
		if (R.bBridge && (DzMax < OsmMinClearanceM || L < MinOsmSpanM)) { R.bBridge = false; ++Stats.Unflagged; }
		if (R.bTunnel && L < 60.0) { R.bTunnel = false; ++Stats.Unflagged; }
		const int32 Whole = R.bBridge ? KOsm : (R.bTunnel ? KTunnel : KNone);
		if (Whole == KNone)
		{
			// --- viaducts and tunnels from the profile
			TArray<uint8> Mask;
			TArray<FIv> Runs;
			Mask.SetNumUninitialized(N);
			for (int32 i = 0; i < N; ++i) Mask[i] = Dz[i] > FillM;
			RunsOf(Mask, S, Runs);
			MergeIv(Runs, MergeGapM);
			for (const FIv& V : Runs) { if (V.B - V.A >= MinRunM) Ivs.Add(FKindIv{ V.A, V.B, KViaduct }); }
			if (R.Cls <= 2)
			{
				for (int32 i = 0; i < N; ++i) Mask[i] = -Dz[i] > CutM;
				RunsOf(Mask, S, Runs);
				MergeIv(Runs, MergeGapM);
				for (const FIv& V : Runs) { if (V.B - V.A >= MinRunM) Ivs.Add(FKindIv{ V.A, V.B, KTunnel }); }
			}
			// --- river crossings
			TSet<FIntVector> Seen;
			for (int32 k = 0; k + 1 < N; ++k)
			{
				const FVector3d &A = P[k], &B = P[k + 1];
				int64 CellKeys[2] = { CellKey(PyCell(A.X, G), PyCell(A.Y, G)), CellKey(PyCell(B.X, G), PyCell(B.Y, G)) };
				const int32 NCells = CellKeys[0] == CellKeys[1] ? 1 : 2;
				for (int32 Ci = 0; Ci < NCells; ++Ci)
				{
					const TArray<TPair<int32, int32>>* List = Rg.Find(CellKeys[Ci]);
					if (!List) continue;
					for (const TPair<int32, int32>& E : *List)
					{
						const int32 Ri = E.Key, Kk = E.Value;
						const FIntVector Id(Ri, Kk, k);
						if (Seen.Contains(Id)) continue;
						Seen.Add(Id);
						const FRiver& Rv = Rivers[Ri];
						const FVector3d &Cq = Rv.Pts[Kk], &Dq = Rv.Pts[Kk + 1];
						const double R1x = B.X - A.X, R1y = B.Y - A.Y;
						const double R2x = Dq.X - Cq.X, R2y = Dq.Y - Cq.Y;
						const double Den = R1x * R2y - R1y * R2x;
						if (std::fabs(Den) < 1.0e-9) continue;
						const double Tt = ((Cq.X - A.X) * R2y - (Cq.Y - A.Y) * R2x) / Den;
						const double Uu = ((Cq.X - A.X) * R1y - (Cq.Y - A.Y) * R1x) / Den;
						if (!(0.0 <= Tt && Tt <= 1.0 && 0.0 <= Uu && Uu <= 1.0)) continue;
						const double Zr = Cq.Z + Uu * (Dq.Z - Cq.Z);
						const double ZRoad = A.Z + Tt * (B.Z - A.Z);
						if (ZRoad - Zr < 0.6) continue;                                      // the road lies in the water: leave it to the carve (a ford)
						const double Sq = S[k] + Tt * (S[k + 1] - S[k]);
						const double Half = Rv.Width * 0.5 + RiverMarginM;
						Ivs.Add(FKindIv{ FMath::Max(0.0, Sq - Half), FMath::Min(L, Sq + Half), KRiver });
					}
				}
			}
		}
		if (Whole == KNone)
		{
			if (const TArray<FIv>* St = Stacks.Find(R.Uid)) { for (const FIv& V : *St) Ivs.Add(FKindIv{ V.A, V.B, KViaduct }); }
		}
		// merge, extend by the approach ramp, drop the ones too short
		std::stable_sort(Ivs.GetData(), Ivs.GetData() + Ivs.Num(), [](const FKindIv& X, const FKindIv& Y) { if (X.A != Y.A) return X.A < Y.A; if (X.B != Y.B) return X.B < Y.B; return X.Kind < Y.Kind; });
		TArray<FKindIv> Merged;
		for (const FKindIv& V : Ivs)
		{
			if (Merged.Num() > 0 && V.A - Merged.Last().B <= (V.Kind == KRiver ? RiverMergeGapM : MergeGapM) && Merged.Last().Kind == V.Kind) Merged.Last().B = FMath::Max(Merged.Last().B, V.B);
			else Merged.Add(V);
		}
		TArray<FKindIv> Final;
		for (const FKindIv& V0 : Merged)
		{
			double A = V0.A, B = V0.B;
			const int32 Kind = V0.Kind;
			if (Kind == KRiver && B - A < MinRiverSpanM) B = A + MinRiverSpanM;
			if (Kind == KRiver && FMath::Min(L, B) - FMath::Max(0.0, A) < MinRiverPieceM) continue;
			A = FMath::Max(0.0, A - (Kind != KRiver ? PadM : 0.0)); B = FMath::Min(L, B + (Kind != KRiver ? PadM : 0.0));
			if (Final.Num() > 0 && A <= Final.Last().B + 1.0)
			{
				FKindIv& F = Final.Last();
				if (F.Kind == Kind || Kind == KRiver || F.Kind == KRiver)
				{
					F.B = FMath::Max(F.B, B);
					if (F.Kind == KRiver) F.Kind = Kind;
					continue;
				}
				A = F.B;
			}
			Final.Add(FKindIv{ A, B, Kind });
		}
		if (Whole != KNone) { Final.Reset(); Final.Add(FKindIv{ 0.0, L, Whole }); }
		if (Final.Num() == 0) { Out.Add(MoveTemp(R)); continue; }
		// cut the road into pieces
		TArray<double> Cuts;
		Cuts.Add(0.0);
		for (const FKindIv& F : Final)
		{
			const double Vs[2] = { F.A, F.B };
			for (const double V : Vs) { if (3.0 < V && V < L - 3.0 && V - Cuts.Last() > 3.0) Cuts.Add(V); }
		}
		Cuts.Add(L);
		auto KindOf = [&](double S0, double S1)
		{
			const double Mid = 0.5 * (S0 + S1);
			for (const FKindIv& F : Final) { if (F.A - 1.0e-6 <= Mid && Mid <= F.B + 1.0e-6) return F.Kind; }
			return static_cast<int32>(KNone);
		};
		struct FPiece { double S0, S1; int32 Kind; TArray<FVector3d> Pts; };
		TArray<FPiece> Pieces;
		for (int32 n = 0; n + 1 < Cuts.Num(); ++n)
		{
			const double S0 = Cuts[n], S1 = Cuts[n + 1];
			FPiece Pc;
			Pc.S0 = S0; Pc.S1 = S1; Pc.Kind = KindOf(S0, S1);
			Pc.Pts.Add(FVector3d(NpInterp(S0, S.GetData(), Px.GetData(), N), NpInterp(S0, S.GetData(), Py.GetData(), N), NpInterp(S0, S.GetData(), Pz.GetData(), N)));
			for (int32 i = 0; i < N; ++i) { if (S[i] > S0 + 0.01 && S[i] < S1 - 0.01) Pc.Pts.Add(P[i]); }
			Pc.Pts.Add(FVector3d(NpInterp(S1, S.GetData(), Px.GetData(), N), NpInterp(S1, S.GetData(), Py.GetData(), N), NpInterp(S1, S.GetData(), Pz.GetData(), N)));
			for (FVector3d& V : Pc.Pts) V = FVector3d(RoundPy(V.X, 2), RoundPy(V.Y, 2), RoundPy(V.Z, 2));
			Pieces.Add(MoveTemp(Pc));
		}
		// merge neighbouring pieces of the same kind (a cut that did not need to be)
		TArray<FPiece> MergedP;
		for (FPiece& Pc : Pieces)
		{
			if (MergedP.Num() > 0 && MergedP.Last().Kind == Pc.Kind)
			{
				FPiece& Prev = MergedP.Last();
				Prev.S1 = Pc.S1;
				for (int32 i = 1; i < Pc.Pts.Num(); ++i) Prev.Pts.Add(Pc.Pts[i]);
			}
			else MergedP.Add(MoveTemp(Pc));
		}
		TArray<int32> Uids;
		Uids.Add(R.Uid);
		for (int32 n = 0; n + 1 < MergedP.Num(); ++n) Uids.Add(NextUid + n);
		NextUid += MergedP.Num() - 1;
		const int32 First = Out.Num();
		for (int32 n = 0; n < MergedP.Num(); ++n)
		{
			FHtsBuiltRoad R2 = R;
			R2.Uid = Uids[n];
			R2.Pts = MoveTemp(MergedP[n].Pts);
			if (n == 0) SetNode(R2, 0, NodeA(R));
			else { ++NKey; SetNode(R2, 0, FakeNode(5000000, NKey)); }
			if (n == MergedP.Num() - 1) SetNode(R2, 1, NodeB(R));
			R2.bBridge = MergedP[n].Kind == KViaduct || MergedP[n].Kind == KRiver || MergedP[n].Kind == KOsm;
			R2.bTunnel = MergedP[n].Kind == KTunnel;
			R2.Structure = KindName(MergedP[n].Kind);
			R2.bHasStructure = true;
			if (!Options.bPythonTags && n > 0 && R.Way != 0) R2.WayOff = R.WayOff + R.WayDir * R.RealM * (MergedP[n].S0 / FMath::Max(L, 1.0e-6));      // a piece cut out of a road starts further along its way
			Out.Add(MoveTemp(R2));
		}
		for (int32 n = 0; n + 1 < MergedP.Num(); ++n) SetNode(Out[First + n], 1, NodeA(Out[First + n + 1]));      // the end key of piece n is the start key of piece n+1
		RemapLast.Add(R.Uid, Uids.Last());
		for (const FPiece& Pc : MergedP)
		{
			const double Km = (Pc.S1 - Pc.S0) / 1000.0;
			switch (Pc.Kind)
			{
			case KViaduct: ++Stats.Viaducts; Stats.ViaductKm += Km; break;
			case KRiver: ++Stats.Rivers; Stats.RiverKm += Km; break;
			case KOsm: ++Stats.Osm; Stats.OsmKm += Km; break;
			case KTunnel: ++Stats.Tunnels; Stats.TunnelKm += Km; break;
			default: break;
			}
		}
	}
	// junction arms: the road's end now belongs to its last piece
	for (FJunction& J : Juncs)
	{
		for (TPair<int32, int32>& A : J.Arms) { if (A.Value == 1) { if (const int32* Last = RemapLast.Find(A.Key)) A.Key = *Last; } }
	}
	Stats.RoadsOut = Out.Num();
	Stats.SecondsRoads = FPlatformTime::Seconds() - T;
	T = FPlatformTime::Seconds();
	if (!Options.OutFolder.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*Options.OutFolder, true);
		if (!HtsFinalizePart4::WriteNetwork(Options.OutFolder / TEXT("kumaon_roads.json"), Out, Juncs, OutError)) return false;
	}
	Stats.SecondsWrite = FPlatformTime::Seconds() - T;
	Stats.SecondsTotal = FPlatformTime::Seconds() - T0;
	return true;
}
