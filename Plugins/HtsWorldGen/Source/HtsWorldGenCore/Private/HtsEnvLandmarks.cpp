#include "HtsEnvGen.h"

#include "Algo/StableSort.h"
#include "HtsEnvCommon.h"
#include "HtsJsonText.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RapidJsonIncludes.h"

// the numbers of the Python tools: every float operation rounds as written
#if defined(_MSC_VER)
#pragma float_control(precise, on)
#endif

/** Landmarks of a region map: C++ port of Tools/kumaon/build_landmark_sites.py and place_landmarks.py. */
namespace
{
	using namespace HtsEnv;

	constexpr double Pi = 3.14159265358979323846;
	constexpr double FlatExtraM = 1.0 + 2.2;        // the plugin carve: flat disc = radius + JunctionExtraM + DrainM
	constexpr double ClearM = 4.0;                  // kept clear between the flat disc and the verge of any road
	constexpr double GenericHalf = 14.5;            // half footprint of the generic temple kit; sites without their own model use it

	/** The points of every road (not only the roads outside tunnels: the Python tool takes all) with the half width of the strip a terrace must not touch (carriageway + shoulder + verge), in cells of 40 m. */
	struct FRoadPoints
	{
		struct FPt { double X, Y, Z; int32 Road, K; double Half; };
		TArray<FPt> P;
		TMap<int64, TArray<int32>> Grid;

		static int64 Key(int32 Cx, int32 Cy) { return (static_cast<int64>(Cx) << 32) ^ static_cast<int64>(static_cast<uint32>(Cy)); }
		static int32 Cell(double V) { return static_cast<int32>(std::floor(V / 40.0)); }

		explicit FRoadPoints(const FHtsRoadNetwork& N)
		{
			for (int32 Ri = 0; Ri < N.Roads.Num(); ++Ri)
			{
				const FHtsRoad& R = N.Roads[Ri];
				const double Half = R.Width * 0.5 + 1.5 + 2.2;
				for (int32 K = 0; K < R.Pts.Num(); ++K)
				{
					P.Add({ R.Pts[K].X, R.Pts[K].Y, R.Pts[K].Z, Ri, K, Half });
					Grid.FindOrAdd(Key(Cell(R.Pts[K].X), Cell(R.Pts[K].Y))).Add(P.Num() - 1);
				}
			}
		}

		/** Smallest gap between the flat disc at (X, Y) and the verge of any road. */
		double Clearance(double X, double Y, double Flat) const
		{
			double Best = 1e9;
			const int32 Kk = static_cast<int32>(std::floor((Flat + 40.0) / 40.0)) + 1, Cx = Cell(X), Cy = Cell(Y);
			for (int32 Dx = -Kk; Dx <= Kk; ++Dx)
				for (int32 Dy = -Kk; Dy <= Kk; ++Dy)
					if (const TArray<int32>* Idx = Grid.Find(Key(Cx + Dx, Cy + Dy)))
						for (const int32 I : *Idx) Best = FMath::Min(Best, std::hypot(P[I].X - X, P[I].Y - Y) - P[I].Half - Flat);
			return Best;
		}
	};

	bool ParseFile(const FString& File, TArray<uint8>& Bytes, rapidjson::Document& Doc, FString& Err)
	{
		if (!FFileHelper::LoadFileToArray(Bytes, *File)) { Err = FString::Printf(TEXT("cannot read %s"), *File); return false; }
		Bytes.Add(0);
		Doc.ParseInsitu(reinterpret_cast<char*>(Bytes.GetData()));
		if (Doc.HasParseError()) { Err = FString::Printf(TEXT("%s: JSON error at byte %d"), *File, static_cast<int32>(Doc.GetErrorOffset())); return false; }
		return true;
	}

	bool Write(const FString& File, const TArray<char>& B, FString& Err)
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
		if (!FFileHelper::SaveArrayToFile(TArrayView<const uint8>(reinterpret_cast<const uint8*>(B.GetData()), B.Num()), *File)) { Err = TEXT("cannot write ") + File; return false; }
		return true;
	}
}

bool FHtsEnvGen::LoadLandmarkSites(const FString& LandmarksJson, const FHtsGeoRef& Geo, TArray<TPair<FString, FVector2d>>& Sites, TMap<FString, FString>& Models, TArray<FString>& Outside, FString& Err)
{
	TArray<uint8> Bytes;
	rapidjson::Document Doc;
	if (!ParseFile(LandmarksJson, Bytes, Doc, Err)) return false;
	const auto S = Doc.IsObject() ? Doc.FindMember("sites") : Doc.MemberEnd();
	if (!Doc.IsObject() || S == Doc.MemberEnd() || !S->value.IsArray()) { Err = FString::Printf(TEXT("%s has no sites array"), *LandmarksJson); return false; }
	const double Lim = Geo.LandscapeExtentM() * 0.5 - 60.0;
	Sites.Reset(); Models.Reset(); Outside.Reset();
	for (const rapidjson::Value& E : S->value.GetArray())
	{
		if (!E.IsObject()) continue;
		const auto Nm = E.FindMember("name"), La = E.FindMember("lat"), Lo = E.FindMember("lon"), Md = E.FindMember("model");
		if (Nm == E.MemberEnd() || La == E.MemberEnd() || Lo == E.MemberEnd() || !Nm->value.IsString() || !La->value.IsNumber() || !Lo->value.IsNumber()) continue;
		const FString Name = UTF8_TO_TCHAR(Nm->value.GetString());
		const FVector2d G = Geo.LatLonToGame(La->value.GetDouble(), Lo->value.GetDouble());
		if (!(FMath::Abs(G.X) <= Lim && FMath::Abs(G.Y) <= Lim)) { Outside.Add(Name); continue; }
		Sites.Add(TPair<FString, FVector2d>(Name, FVector2d(std::nearbyint(G.X * 100.0) / 100.0, std::nearbyint(G.Y * 100.0) / 100.0)));
		if (Md != E.MemberEnd() && Md->value.IsString() && *Md->value.GetString()) Models.Add(Name, UTF8_TO_TCHAR(Md->value.GetString()));
	}
	return true;
}

double FHtsEnvGen::LandmarkClearance(const FHtsRoadNetwork& Roads, double X, double Y, double R)
{
	return FRoadPoints(Roads).Clearance(X, Y, R + FlatExtraM);
}

bool FHtsEnvGen::PlaceLandmarks(const TArray<TPair<FString, FVector2d>>& Sites, const TMap<FString, FString>& ModelFile, const FHtsRoadNetwork& Roads, const FHtsGeoRef& Geo, const TArray<float>& BaseZ,
	TArray<FHtsLandmarkPlacement>& Out, TArray<FString>& Log, FString& Err)
{
	const int32 Ls = Geo.LandscapeVerts;
	if (BaseZ.Num() != static_cast<int64>(Ls) * Ls) { Err = FString::Printf(TEXT("the natural heights have %d values, a %d x %d landscape needs %lld"), BaseZ.Num(), Ls, Ls, static_cast<int64>(Ls) * Ls); return false; }
	const FRoadPoints Rp(Roads);
	if (Sites.Num() > 0 && Rp.P.Num() == 0) { Err = TEXT("the road network has no points: nowhere to set a landmark back from"); return false; }
	// model and half footprint per site: the Kainchi Dham model has its own size, the others the generic temple unless the file names a model that is known
	TMap<FString, TPair<FString, double>> Models;
	Models.Add(TEXT("LM_KainchiDham"), TPair<FString, double>(TEXT("LM_KainchiDham"), 11.0));
	for (const TPair<FString, FString>& M : ModelFile)
		if (!Models.Contains(M.Key)) Models.Add(M.Key, TPair<FString, double>(M.Value, Models.Contains(M.Value) ? Models[M.Value].Value : GenericHalf));
	auto Ground = [&](double X, double Y)
	{
		const int32 I = FMath::Clamp(RoundEven((X - Geo.LandscapeCornerM()) / Geo.LandscapeQuadM), 0, Ls - 1), J = FMath::Clamp(RoundEven((Y - Geo.LandscapeCornerM()) / Geo.LandscapeQuadM), 0, Ls - 1);
		return static_cast<double>(BaseZ[static_cast<int64>(J) * Ls + I]);
	};
	auto Earthwork = [&](double X, double Y, double Rad, double Level)
	{
		double Sum = std::fabs(Ground(X, Y) - Level);
		for (int32 T = 0; T < 16; ++T) { const double A = T * (2.0 * Pi / 16.0); Sum += std::fabs(Ground(X + Rad * std::cos(A), Y + Rad * std::sin(A)) - Level); }
		for (int32 T = 0; T < 16; ++T) { const double A = T * (2.0 * Pi / 16.0); Sum += std::fabs(Ground(X + 0.5 * Rad * std::cos(A), Y + 0.5 * Rad * std::sin(A)) - Level); }
		return Sum / 33.0;
	};
	Out.Reset(); Log.Reset();
	for (const TPair<FString, FVector2d>& Site : Sites)
	{
		const double Sx = Site.Value.X, Sy = Site.Value.Y;
		const TPair<FString, double>* Md = Models.Find(Site.Key);
		const FString Model = Md ? Md->Key : FString(TEXT("KIT_HinduTemple"));
		const double Half = Md ? Md->Value : GenericHalf;
		const double R = Half + 2.0, Flat = R + FlatExtraM;
		TArray<double> D;
		double Dmin = 1e300;
		for (const FRoadPoints::FPt& P : Rp.P) { D.Add(std::hypot(P.X - Sx, P.Y - Sy)); Dmin = FMath::Min(Dmin, D.Last()); }
		TArray<int32> Near;
		for (int32 I = 0; I < D.Num(); ++I) if (D[I] < Dmin + 120.0) Near.Add(I);
		Algo::StableSort(Near, [&D](int32 A, int32 B) { return D[A] < D[B]; });
		if (Near.Num() > 60) Near.SetNum(60);
		bool bBest = false;
		double BestScore = 0.0, Bx = 0.0, By = 0.0, Bz = 0.0, Brx = 0.0, Bry = 0.0, BestBack = 0.0, BestClr = 0.0;
		int32 BestRoad = INDEX_NONE;
		for (const int32 I : Near)
		{
			const FRoadPoints::FPt& P = Rp.P[I];
			const FHtsRoad& Road = Roads.Roads[P.Road];
			const FVector3d &A = Road.Pts[FMath::Max(0, P.K - 2)], &B = Road.Pts[FMath::Min(Road.Pts.Num() - 1, P.K + 2)];
			double Tx = B.X - A.X, Ty = B.Y - A.Y;
			const double Len = FMath::Max(1e-6, std::hypot(Tx, Ty));
			Tx /= Len; Ty /= Len;
			const double Nx = -Ty, Ny = Tx, Base = P.Half + Flat + ClearM;
			const double Backs[4] = { Base, Base + 6.0, Base + 14.0, Base + 26.0 };
			for (const double Back : Backs)
			{
				for (const double Side : { 1.0, -1.0 })
				{
					const double X = P.X + Nx * Back * Side, Y = P.Y + Ny * Back * Side;
					const double Clr = Rp.Clearance(X, Y, Flat);
					if (Clr < ClearM - 1.0) continue;                                                              // the terrace would touch a road
					const double Score = Earthwork(X, Y, Flat, P.Z) * 1.0 + 0.04 * std::hypot(X - Sx, Y - Sy) + 0.02 * Back;
					if (!bBest || Score < BestScore) { bBest = true; BestScore = Score; Bx = X; By = Y; Bz = P.Z; Brx = P.X; Bry = P.Y; BestRoad = P.Road; BestBack = Back; BestClr = Clr; }
				}
			}
		}
		if (!bBest) { Log.Add(FString::Printf(TEXT("%-22s no place for the terrace beside a road within 120 m: left out"), *Site.Key)); continue; }
		FHtsLandmarkPlacement L;
		L.Name = Site.Key; L.Model = Model; L.X = Bx; L.Y = By; L.Z = Bz;
		L.Yaw = std::atan2(Bry - By, Brx - Bx) * (180.0 / Pi);                                                      // facing the road (Unreal yaw: +X = 0, +Y = 90)
		L.R = R; L.Road = Roads.Roads[BestRoad].Ref; L.RoadDist = std::hypot(Bx - Sx, By - Sy);
		Log.Add(FString::Printf(TEXT("%-22s %-16s at %8.1f %8.1f z %6.1f m, beside %s (back %.0f m, %.0f m from the real site, clear %.1f m)"), *L.Name, *L.Model, L.X, L.Y, L.Z, L.Road.IsEmpty() ? TEXT("road") : *L.Road, BestBack, L.RoadDist, BestClr));
		Out.Add(MoveTemp(L));
	}
	return true;
}

bool FHtsEnvGen::SaveLandmarkSites(const TArray<TPair<FString, FVector2d>>& Sites, const TMap<FString, FString>& Models, const FString& SitesFile, const FString& ModelsFile, FString& Err)
{
	using namespace HtsRoadBuildIoImpl;
	TArray<char> B;
	if (Sites.Num() == 0) Put(B, "{}");
	else
	{
		Put(B, "{\n");
		for (int32 I = 0; I < Sites.Num(); ++I)
		{
			Put(B, " "); PutString(B, Sites[I].Key); Put(B, ": [\n  "); PutDouble(B, Sites[I].Value.X, 2); Put(B, ",\n  "); PutDouble(B, Sites[I].Value.Y, 2); Put(B, "\n ]"); Put(B, I + 1 < Sites.Num() ? ",\n" : "\n");
		}
		Put(B, "}");
	}
	if (!Write(SitesFile, B, Err)) return false;
	B.Reset();
	TArray<FString> Named;
	for (const TPair<FString, FVector2d>& S : Sites) if (Models.Contains(S.Key)) Named.Add(S.Key);
	if (Named.Num() == 0) Put(B, "{}");
	else
	{
		Put(B, "{\n");
		for (int32 I = 0; I < Named.Num(); ++I) { Put(B, " "); PutString(B, Named[I]); Put(B, ": "); PutString(B, Models[Named[I]]); Put(B, I + 1 < Named.Num() ? ",\n" : "\n"); }
		Put(B, "}");
	}
	return Write(ModelsFile, B, Err);
}

bool FHtsEnvGen::SaveLandmarkPlacements(const TArray<FHtsLandmarkPlacement>& Placed, const FString& File, FString& Err)
{
	using namespace HtsRoadBuildIoImpl;
	TArray<char> B;
	if (Placed.Num() == 0) Put(B, "[]");
	else
	{
		Put(B, "[\n");
		for (int32 I = 0; I < Placed.Num(); ++I)
		{
			const FHtsLandmarkPlacement& L = Placed[I];
			Put(B, " {\n  \"name\": "); PutString(B, L.Name); Put(B, ",\n  \"model\": "); PutString(B, L.Model);
			Put(B, ",\n  \"x\": "); PutDouble(B, L.X, 2); Put(B, ",\n  \"y\": "); PutDouble(B, L.Y, 2); Put(B, ",\n  \"z\": "); PutDouble(B, L.Z, 2);
			Put(B, ",\n  \"yaw\": "); PutDouble(B, L.Yaw, 1); Put(B, ",\n  \"r\": "); PutDouble(B, L.R, 1);
			Put(B, ",\n  \"road\": "); PutString(B, L.Road); Put(B, ",\n  \"road_dist\": "); PutDouble(B, L.RoadDist, 1);
			Put(B, "\n }"); Put(B, I + 1 < Placed.Num() ? ",\n" : "\n");
		}
		Put(B, "]");
	}
	return Write(File, B, Err);
}

bool FHtsEnvGen::LoadLandmarkPlacements(const FString& File, TArray<FHtsLandmarkPlacement>& Out, FString& Err)
{
	TArray<uint8> Bytes;
	rapidjson::Document Doc;
	if (!ParseFile(File, Bytes, Doc, Err)) return false;
	if (!Doc.IsArray()) { Err = FString::Printf(TEXT("%s is not a list of landmarks"), *File); return false; }
	Out.Reset();
	auto Num = [](const rapidjson::Value& E, const char* K) { const auto It = E.FindMember(K); return It != E.MemberEnd() && It->value.IsNumber() ? It->value.GetDouble() : 0.0; };
	for (const rapidjson::Value& E : Doc.GetArray())
	{
		if (!E.IsObject()) continue;
		FHtsLandmarkPlacement L;
		const auto Nm = E.FindMember("name");
		if (Nm != E.MemberEnd() && Nm->value.IsString()) L.Name = UTF8_TO_TCHAR(Nm->value.GetString());
		L.X = Num(E, "x"); L.Y = Num(E, "y"); L.Z = Num(E, "z"); L.Yaw = Num(E, "yaw"); L.R = Num(E, "r"); L.RoadDist = Num(E, "road_dist");
		Out.Add(MoveTemp(L));
	}
	return true;
}
