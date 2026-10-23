#include "HtsEnvGen.h"

#include "Algo/Reverse.h"
#include "Algo/StableSort.h"
#include "HtsEnvCommon.h"
#include "HtsJsonText.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RapidJsonIncludes.h"

#include <algorithm>
#include <charconv>

// the numbers of the Python tools: every float operation rounds as written
#if defined(_MSC_VER)
#pragma float_control(precise, on)
#endif

/** Rivers and lakes of a map from OpenStreetMap: C++ port of Tools/kumaon/build_rivers.py and build_lakes.py (and the polyline helpers of build_roads.py they use). */

TArray<FVector2d> HtsEnv::DouglasPeucker(const TArray<FVector2d>& P, double Tol)
{
	if (P.Num() < 3) return P;
	TArray<uint8> Keep;
	Keep.Init(0, P.Num());
	Keep[0] = Keep.Last() = 1;
	TArray<TPair<int32, int32>> Stack;
	Stack.Add({ 0, P.Num() - 1 });
	while (Stack.Num())
	{
		const TPair<int32, int32> Ab = Stack.Pop();
		const int32 A = Ab.Key, B = Ab.Value;
		if (B <= A + 1) continue;
		const double Abx = P[B].X - P[A].X, Aby = P[B].Y - P[A].Y, L = std::hypot(Abx, Aby);
		int32 Best = -1;
		double BestD = -1.0;
		for (int32 I = A + 1; I < B; ++I)
		{
			const double Sx = P[I].X - P[A].X, Sy = P[I].Y - P[A].Y;
			const double D = L > 1e-9 ? std::fabs(Sx * Aby - Sy * Abx) / L : std::hypot(Sx, Sy);
			if (D > BestD) { BestD = D; Best = I; }                                // the first maximum, like argmax
		}
		if (BestD > Tol) { Keep[Best] = 1; Stack.Add({ A, Best }); Stack.Add({ Best, B }); }
	}
	TArray<FVector2d> Out;
	for (int32 I = 0; I < P.Num(); ++I) if (Keep[I]) Out.Add(P[I]);
	return Out;
}

TArray<FVector2d> HtsEnv::Chaikin(const TArray<FVector2d>& In, int32 Rounds)
{
	TArray<FVector2d> P = In;
	for (int32 R = 0; R < Rounds; ++R)
	{
		if (P.Num() < 3) break;
		TArray<FVector2d> Q;
		Q.Add(P[0]);
		for (int32 I = 0; I + 1 < P.Num(); ++I)
		{
			Q.Add(FVector2d(0.75 * P[I].X + 0.25 * P[I + 1].X, 0.75 * P[I].Y + 0.25 * P[I + 1].Y));
			Q.Add(FVector2d(0.25 * P[I].X + 0.75 * P[I + 1].X, 0.25 * P[I].Y + 0.75 * P[I + 1].Y));
		}
		Q.Add(P.Last());
		P = MoveTemp(Q);
	}
	return P;
}

TArray<FVector2d> HtsEnv::Resample(const TArray<FVector2d>& P, double Step, TArray<double>& OutS)
{
	TArray<double> S;
	S.Add(0.0);
	for (int32 I = 1; I < P.Num(); ++I) S.Add(S.Last() + std::hypot(P[I].X - P[I - 1].X, P[I].Y - P[I - 1].Y));        // np.cumsum: left to right
	const double Total = S.Last();
	const int32 N = FMath::Max(2, Trunc(Total / Step) + 1);
	const double Dt = Total / (N - 1);                                                                               // np.linspace(0, Total, N)
	OutS.Reset();
	TArray<FVector2d> Out;
	for (int32 K = 0; K < N; ++K)
	{
		const double T = K == N - 1 ? Total : K * Dt;
		OutS.Add(T);
		// np.interp: the last segment that starts at or before T
		int32 J = static_cast<int32>(std::upper_bound(S.GetData(), S.GetData() + S.Num(), T) - S.GetData()) - 1;
		if (J < 0) Out.Add(P[0]);
		else if (J >= S.Num() - 1) Out.Add(P.Last());
		else
		{
			const double Dx = S[J + 1] - S[J];
			const double Sx = (P[J + 1].X - P[J].X) / Dx, Sy = (P[J + 1].Y - P[J].Y) / Dx;
			Out.Add(FVector2d(Sx * (T - S[J]) + P[J].X, Sy * (T - S[J]) + P[J].Y));
		}
	}
	return Out;
}

double HtsEnv::Percentile(TArray<double> V, double Q)
{
	if (V.Num() == 0) return 0.0;
	V.Sort();
	const double Virtual = (V.Num() - 1) * (Q / 100.0);
	const int32 Lo = FMath::Clamp(static_cast<int32>(std::floor(Virtual)), 0, V.Num() - 1), Hi = FMath::Min(Lo + 1, V.Num() - 1);
	const double T = Virtual - Lo, Diff = V[Hi] - V[Lo];
	return T >= 0.5 ? V[Hi] - Diff * (1.0 - T) : V[Lo] + Diff * T;                                                   // numpy's lerp
}

namespace
{
	using namespace HtsEnv;

	struct FWays
	{
		TArray<uint8> Bytes;
		rapidjson::Document Doc;
	};

	bool LoadWays(const FString& File, FWays& W, FString& Err)
	{
		if (!FFileHelper::LoadFileToArray(W.Bytes, *File)) { Err = FString::Printf(TEXT("cannot read %s"), *File); return false; }
		W.Bytes.Add(0);
		W.Doc.ParseInsitu(reinterpret_cast<char*>(W.Bytes.GetData()));
		if (W.Doc.HasParseError() || !W.Doc.IsObject()) { Err = FString::Printf(TEXT("%s: JSON error at byte %d"), *File, static_cast<int32>(W.Doc.GetErrorOffset())); return false; }
		const auto It = W.Doc.FindMember("elements");
		if (It == W.Doc.MemberEnd() || !It->value.IsArray()) { Err = FString::Printf(TEXT("%s has no elements array"), *File); return false; }
		return true;
	}

	const char* Tag(const rapidjson::Value& E, const char* Key)
	{
		const auto T = E.FindMember("tags");
		if (T == E.MemberEnd() || !T->value.IsObject()) return nullptr;
		const auto V = T->value.FindMember(Key);
		return (V != T->value.MemberEnd() && V->value.IsString()) ? V->value.GetString() : nullptr;
	}

	/** The real-metre line of a way, with the lat / lon of its first and last point; false when the geometry is not a list of lat / lon objects. */
	bool WayLine(const rapidjson::Value& E, const FHtsGeoRef& Geo, TArray<FVector2d>& Real, double* FirstLast)
	{
		const auto G = E.FindMember("geometry");
		if (G == E.MemberEnd() || !G->value.IsArray()) return false;
		Real.Reset();
		for (const rapidjson::Value& Q : G->value.GetArray())
		{
			if (!Q.IsObject()) return false;
			const auto La = Q.FindMember("lat"), Lo = Q.FindMember("lon");
			if (La == Q.MemberEnd() || Lo == Q.MemberEnd() || !La->value.IsNumber() || !Lo->value.IsNumber()) return false;
			const double Lat = La->value.GetDouble(), Lon = Lo->value.GetDouble();
			if (Real.Num() == 0 && FirstLast) { FirstLast[0] = Lat; FirstLast[1] = Lon; }
			if (FirstLast) { FirstLast[2] = Lat; FirstLast[3] = Lon; }
			Real.Add(Geo.LatLonToReal(Lat, Lon));
		}
		return true;
	}

	/** The ground of the natural landscape at the vertex nearest to a game position (float32 heights as numpy reads them). */
	struct FGroundAt
	{
		const FHtsGeoRef& Geo;
		const TArray<float>& Z;
		double operator()(double X, double Y) const
		{
			const int32 N = Geo.LandscapeVerts;
			const int32 I = FMath::Clamp(RoundEven((X - Geo.LandscapeCornerM()) / Geo.LandscapeQuadM), 0, N - 1), J = FMath::Clamp(RoundEven((Y - Geo.LandscapeCornerM()) / Geo.LandscapeQuadM), 0, N - 1);
			return static_cast<double>(Z[static_cast<int64>(J) * N + I]);
		}
	};

	bool CheckBase(const FHtsGeoRef& Geo, const TArray<float>& BaseZ, FString& Err)
	{
		const int64 Need = static_cast<int64>(Geo.LandscapeVerts) * Geo.LandscapeVerts;
		if (BaseZ.Num() != Need) { Err = FString::Printf(TEXT("the natural heights have %d values, a %d x %d landscape needs %lld"), BaseZ.Num(), Geo.LandscapeVerts, Geo.LandscapeVerts, Need); return false; }
		return true;
	}

	FString Strip(const FString& S) { return S.TrimStartAndEnd(); }

	/** Python's repr of a float that is not rounded (the river width): the shortest text that reads back as the same number, at least one decimal. */
	void PutRepr(TArray<char>& B, double V)
	{
		char Buf[64];
		const auto R = std::to_chars(Buf, Buf + sizeof(Buf), V, std::chars_format::fixed);
		FString S = FString(static_cast<int32>(R.ptr - Buf), Buf);
		if (!S.Contains(TEXT("."))) S += TEXT(".0");
		HtsRoadBuildIoImpl::Put(B, TCHAR_TO_UTF8(*S));
	}
}

bool FHtsEnvGen::BuildRivers(const FString& WaterJson, const FHtsGeoRef& Geo, const TArray<float>& BaseZ, TArray<FHtsRiver>& Out, FString& Err)
{
	if (!CheckBase(Geo, BaseZ, Err)) return false;
	FWays W;
	if (!LoadWays(WaterJson, W, Err)) return false;
	const FGroundAt Ground{ Geo, BaseZ };
	const double Half = Geo.LandscapeExtentM() * 0.5 * Geo.HScale, Lim = Half - 60.0;
	struct FNamed { FString Name; TArray<TArray<FVector2d>> Parts; };          // by name in the order the names first occur; the names are compared exactly (a TMap of FString ignores the case)
	TArray<FNamed> Named;

	for (const rapidjson::Value& E : W.Doc["elements"].GetArray())
	{
		if (!E.IsObject()) continue;
		const auto Ty = E.FindMember("type");
		const char* Way = Tag(E, "waterway");
		if (Ty == E.MemberEnd() || !Ty->value.IsString() || FCStringAnsi::Strcmp(Ty->value.GetString(), "way") != 0 || !Way || FCStringAnsi::Strcmp(Way, "river") != 0) continue;
		const char* Nm = Tag(E, "name:en");
		if (!Nm || !*Nm) Nm = Tag(E, "name");
		FString Name = Nm ? FString(UTF8_TO_TCHAR(Nm)) : FString();
		const int32 Cut = Name.Find(TEXT(" ("), ESearchCase::CaseSensitive);
		if (Cut != INDEX_NONE) Name = Name.Left(Cut);                                                                // split(' (')[0]
		Name = Strip(Name.Replace(TEXT(" River"), TEXT(""), ESearchCase::CaseSensitive).Replace(TEXT(" Nadi"), TEXT(""), ESearchCase::CaseSensitive));
		TArray<FVector2d> Real;
		if (!WayLine(E, Geo, Real, nullptr)) continue;
		bool bAny = false;
		for (const FVector2d& R : Real) bAny |= FMath::Abs(R.X) < Half && FMath::Abs(R.Y) < Half;
		if (!bAny) continue;
		// a river that leaves the landscape is cut at its border: each run inside is its own piece
		int32 I = 0;
		while (I < Real.Num())
		{
			auto Inland = [&](int32 K) { return FMath::Abs(Real[K].X) < Lim && FMath::Abs(Real[K].Y) < Lim; };
			if (!Inland(I)) { ++I; continue; }
			int32 J = I;
			while (J + 1 < Real.Num() && Inland(J + 1)) ++J;
			if (J > I)
			{
				const FString Key = Name.IsEmpty() ? FString(TEXT("?")) : Name;
				FNamed* N = Named.FindByPredicate([&Key](const FNamed& X) { return X.Name.Equals(Key, ESearchCase::CaseSensitive); });
				if (!N) { N = &Named.AddDefaulted_GetRef(); N->Name = Key; }
				TArray<FVector2d>& Part = N->Parts.AddDefaulted_GetRef();
				for (int32 K = I; K <= J; ++K) Part.Add(Real[K]);
			}
			I = J + 1;
		}
	}
	static const struct { const char* Key; double W; } Major[] = { { "kali", 90 }, { "sharda", 120 }, { "gori", 60 }, { "saryu", 60 }, { "ramganga", 70 }, { "kosi", 55 }, { "gaula", 50 }, { "pindar", 50 },
		{ "ladhiya", 35 }, { "dhauliganga", 45 }, { "gomti", 30 }, { "panar", 30 }, { "jakandi", 25 } };
	Out.Reset();
	for (const FNamed& Entry : Named)
	{
		const FString& Name = Entry.Name;
		double WidthReal = 20.0;
		const FString Lower = Name.ToLower();
		for (const auto& M : Major) if (Lower.Contains(UTF8_TO_TCHAR(M.Key))) { WidthReal = M.W; break; }
		const double Width = FMath::Clamp(WidthReal / 3.0, 5.0, 24.0);
		for (const TArray<FVector2d>& Part : Entry.Parts)
		{
			TArray<FVector2d> P;
			for (const FVector2d& R : Part) P.Add(FVector2d(R.X / Geo.HScale, -R.Y / Geo.HScale));
			P = DouglasPeucker(P, 6.0); P = Chaikin(P, 2);
			TArray<double> S;
			P = Resample(P, 25.0, S);
			if (P.Num() < 4 || S.Last() < 150.0) continue;
			for (int32 K = 1; K + 1 < P.Num(); ++K)                                                                  // snap sideways to the lowest ground within 12 m
			{
				double Tx = P[K + 1].X - P[K - 1].X, Ty = P[K + 1].Y - P[K - 1].Y;
				const double Len = FMath::Max(1e-6, std::hypot(Tx, Ty));
				Tx /= Len; Ty /= Len;
				const double Nx = -Ty, Ny = Tx;
				FVector2d Best = P[K];
				double BestZ = 1e300;
				for (int32 O = 0; O < 13; ++O)
				{
					const double Off = -12.0 + O * 2.0;
					const FVector2d C(P[K].X + Off * Nx, P[K].Y + Off * Ny);
					const double G = Ground(C.X, C.Y);
					if (G < BestZ) { BestZ = G; Best = C; }
				}
				P[K] = Best;
			}
			TArray<double> G, Zz;
			for (const FVector2d& V : P) { G.Add(Ground(V.X, V.Y)); Zz.Add(G.Last() - 0.4); }
			if (Zz[0] < Zz.Last()) { Algo::Reverse(P); Algo::Reverse(Zz); Algo::Reverse(G); }                           // flow downhill
			for (int32 K = 1; K < Zz.Num(); ++K) Zz[K] = FMath::Max(FMath::Min(Zz[K], Zz[K - 1]), G[K] - 6.0);        // monotone, never more than 6 m under the ground
			FHtsRiver R;
			R.Name = Name; R.Width = Width;
			for (int32 K = 0; K < P.Num(); ++K) R.Pts.Add(FVector4d(P[K].X, P[K].Y, Zz[K], Width));
			Out.Add(MoveTemp(R));
		}
	}
	return true;
}

bool FHtsEnvGen::BuildLakes(const FString& WaterJson, const FHtsGeoRef& Geo, const TArray<float>& BaseZ, TArray<FHtsLake>& Out, FString& Err)
{
	if (!CheckBase(Geo, BaseZ, Err)) return false;
	FWays W;
	if (!LoadWays(WaterJson, W, Err)) return false;
	const FGroundAt Ground{ Geo, BaseZ };
	const double Half = Geo.LandscapeExtentM() * 0.5 * Geo.HScale, Lim = Half - 60.0;
	constexpr double MinAreaHa = 1.0;
	Out.Reset();
	for (const rapidjson::Value& E : W.Doc["elements"].GetArray())
	{
		if (!E.IsObject()) continue;
		const auto Ty = E.FindMember("type");
		const char* Nat = Tag(E, "natural");
		if (Ty == E.MemberEnd() || !Ty->value.IsString() || FCStringAnsi::Strcmp(Ty->value.GetString(), "way") != 0 || !Nat || FCStringAnsi::Strcmp(Nat, "water") != 0) continue;
		const char* Wt = Tag(E, "water");
		const FString Kind = Wt ? FString(UTF8_TO_TCHAR(Wt)) : FString(TEXT("lake"));
		auto Is = [&Kind](const TCHAR* S) { return Kind.Equals(S, ESearchCase::CaseSensitive); };
		if (!Is(TEXT("lake")) && !Is(TEXT("pond")) && !Is(TEXT("reservoir")) && !Is(TEXT("basin"))) continue;
		TArray<FVector2d> Real;
		double Fl[4] = { 0, 0, 0, 0 };
		if (!WayLine(E, Geo, Real, Fl) || Real.Num() < 4 || Fl[0] != Fl[2] || Fl[1] != Fl[3]) continue;               // closed ways only
		bool bAny = false;
		int32 Inside = 0;
		for (const FVector2d& R : Real) { bAny |= FMath::Abs(R.X) < Half && FMath::Abs(R.Y) < Half; Inside += (FMath::Abs(R.X) < Lim && FMath::Abs(R.Y) < Lim) ? 1 : 0; }
		if (!bAny) continue;
		if (static_cast<double>(Inside) / Real.Num() < 0.9) continue;                                                // a lake that mostly lies beyond the landscape belongs to the neighbouring map
		double Sum = 0.0;
		for (int32 I = 0; I + 1 < Real.Num(); ++I) Sum += Real[I].X * Real[I + 1].Y - Real[I + 1].X * Real[I].Y;
		const double Area = std::fabs(Sum) / 2.0;
		if (Area < MinAreaHa * 1e4) continue;
		TArray<FVector2d> G;
		for (const FVector2d& R : Real) G.Add(FVector2d(R.X / Geo.HScale, -R.Y / Geo.HScale));
		TArray<FVector2d> P = DouglasPeucker(G, 1.0);
		auto Close = [](double A, double B) { return std::fabs(A - B) <= 1e-8 + 1e-5 * std::fabs(B); };               // np.allclose
		if (Close(P[0].X, P.Last().X) && Close(P[0].Y, P.Last().Y)) P.Pop();
		if (P.Num() < 3) continue;
		TArray<double> Shore;                                                                                        // the shore ground every 2 m along the ring
		for (int32 K = 0; K < P.Num(); ++K)
		{
			const FVector2d &A = P[K], &B = P[(K + 1) % P.Num()];
			const int32 N = FMath::Max(1, Trunc(std::hypot(B.X - A.X, B.Y - A.Y) / 2.0));
			const double Sx = (B.X - A.X) / N, Sy = (B.Y - A.Y) / N;
			for (int32 I = 0; I < N; ++I) Shore.Add(Ground(I * Sx + A.X, I * Sy + A.Y));
		}
		const double Level = Percentile(Shore, 15.0) - 0.2;
		FHtsLake L;
		const char* Nm = Tag(E, "name:en");
		if (!Nm || !*Nm) Nm = Tag(E, "name");
		L.Name = Nm ? Strip(FString(UTF8_TO_TCHAR(Nm))) : FString();
		L.Z = Level;
		const double AreaHa = Area / 1e4;
		L.AreaHa = std::nearbyint(AreaHa * 10.0) / 10.0;
		L.Depth = AreaHa >= 10.0 ? 2.5 : 1.5;
		L.Pts = P;
		Out.Add(MoveTemp(L));
	}
	Algo::StableSort(Out, [](const FHtsLake& A, const FHtsLake& B) { return A.AreaHa > B.AreaHa; });
	return true;
}

bool FHtsEnvGen::SaveRiversJson(const TArray<FHtsRiver>& Rivers, const FString& File, FString& Err)
{
	using namespace HtsRoadBuildIoImpl;
	TArray<char> B;
	Put(B, "{\"rivers\": [");
	for (int32 I = 0; I < Rivers.Num(); ++I)
	{
		if (I) Put(B, ", ");
		Put(B, "{\"name\": "); PutString(B, Rivers[I].Name); Put(B, ", \"width\": "); PutRepr(B, Rivers[I].Width); Put(B, ", \"pts\": [");
		for (int32 K = 0; K < Rivers[I].Pts.Num(); ++K)
		{
			const FVector4d& P = Rivers[I].Pts[K];
			if (K) Put(B, ", ");
			Put(B, "["); PutDouble(B, P.X, 2); Put(B, ", "); PutDouble(B, P.Y, 2); Put(B, ", "); PutDouble(B, P.Z, 2); Put(B, ", "); PutRepr(B, P.W); Put(B, "]");
		}
		Put(B, "]}");
	}
	Put(B, "]}");
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
	if (!FFileHelper::SaveArrayToFile(TArrayView<const uint8>(reinterpret_cast<const uint8*>(B.GetData()), B.Num()), *File)) { Err = TEXT("cannot write ") + File; return false; }
	return true;
}

bool FHtsEnvGen::SaveLakesJson(const TArray<FHtsLake>& Lakes, const FString& File, FString& Err)
{
	using namespace HtsRoadBuildIoImpl;
	TArray<char> B;
	Put(B, "{\"lakes\": [");
	for (int32 I = 0; I < Lakes.Num(); ++I)
	{
		const FHtsLake& L = Lakes[I];
		if (I) Put(B, ", ");
		Put(B, "{\"name\": "); PutString(B, L.Name); Put(B, ", \"z\": "); PutDouble(B, L.Z, 2); Put(B, ", \"depth\": "); PutRepr(B, L.Depth); Put(B, ", \"area_ha\": "); PutDouble(B, L.AreaHa, 1); Put(B, ", \"pts\": [");
		for (int32 K = 0; K < L.Pts.Num(); ++K)
		{
			if (K) Put(B, ", ");
			Put(B, "["); PutDouble(B, L.Pts[K].X, 2); Put(B, ", "); PutDouble(B, L.Pts[K].Y, 2); Put(B, "]");
		}
		Put(B, "]}");
	}
	Put(B, "]}");
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
	if (!FFileHelper::SaveArrayToFile(TArrayView<const uint8>(reinterpret_cast<const uint8*>(B.GetData()), B.Num()), *File)) { Err = TEXT("cannot write ") + File; return false; }
	return true;
}
