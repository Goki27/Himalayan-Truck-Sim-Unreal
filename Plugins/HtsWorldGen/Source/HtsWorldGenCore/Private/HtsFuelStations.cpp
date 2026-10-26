#include "HtsFuelStations.h"

#include "Algo/StableSort.h"
#include "HtsEnvCommon.h"
#include "HtsEnvJson.h"
#include "HtsJsonText.h"
#include "HtsRoadBuildIo.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RapidJsonIncludes.h"

namespace
{
	using namespace HtsEnv;

	constexpr double Pi = 3.14159265358979323846;
	constexpr double DiscFlat = FHtsFuel::DiscR + FHtsFuel::FlatExtraM;      // the radius the carve stage flattens
	constexpr double DiscGapM = 0.8;                                          // smallest gap between a flat disc and the verge of any road

	/** The points of every road with the half width of the strip a pad must not touch (carriageway + shoulder + verge), in cells of 40 m (the landmark tool's measure). */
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

		/** Smallest gap between the flat disc at (X, Y) of radius Flat and the verge of any road. */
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

	uint32 Hash(int64 Id) { uint64 H = static_cast<uint64>(Id) * 0x9E3779B97F4A7C15ull; H ^= H >> 29; H *= 0xBF58476D1CE4E5B9ull; H ^= H >> 32; return static_cast<uint32>(H); }

	/** The variants a station may be, best first: by the class of the road, the altitude and a hash of the OSM id (a bigger pump on a busier road, a few six-bay ones). */
	TArray<FString> Preference(int32 RoadClass, double RealAltM, int64 OsmId)
	{
		const uint32 H = Hash(OsmId);
		TArray<FString> P;
		if (RealAltM > 1500.0) { P = { TEXT("hill_2"), TEXT("town_2") }; return P; }
		if (RoadClass <= 0) P = { H % 3 == 0 ? TEXT("highway_6") : TEXT("highway_4"), TEXT("highway_4"), TEXT("town_4"), TEXT("town_2"), TEXT("hill_2") };
		else if (RoadClass == 1) P = { H % 4 == 0 ? TEXT("town_6") : TEXT("town_4"), TEXT("town_4"), TEXT("town_2"), TEXT("hill_2") };
		else if (RoadClass <= 3) P = { H % 3 == 0 ? TEXT("town_4") : TEXT("town_2"), TEXT("town_2"), TEXT("hill_2") };
		else P = { TEXT("hill_2"), TEXT("town_2") };
		return P;
	}

	double GroundAt(const FHtsGeoRef& Geo, const TArray<float>& BaseZ, double X, double Y)
	{
		const int32 Ls = Geo.LandscapeVerts;
		const int32 I = FMath::Clamp(RoundEven((X - Geo.LandscapeCornerM()) / Geo.LandscapeQuadM), 0, Ls - 1), J = FMath::Clamp(RoundEven((Y - Geo.LandscapeCornerM()) / Geo.LandscapeQuadM), 0, Ls - 1);
		return static_cast<double>(BaseZ[static_cast<int64>(J) * Ls + I]);
	}

	bool NumberOf(const rapidjson::Value& E, const char* K, double& Out)
	{
		const auto It = E.FindMember(K);
		if (It == E.MemberEnd() || !It->value.IsNumber()) return false;
		Out = It->value.GetDouble();
		return std::isfinite(Out);
	}

	FString TextOf(const rapidjson::Value& E, const char* K)
	{
		const auto It = E.FindMember(K);
		return It != E.MemberEnd() && It->value.IsString() ? FString(UTF8_TO_TCHAR(It->value.GetString())) : FString();
	}
}

bool FHtsFuel::LoadSites(const FString& PoisJson, const FHtsGeoRef& Geo, TArray<FHtsFuelSite>& Sites, int32& Outside, FString& Err)
{
	TArray<uint8> Bytes;
	rapidjson::Document Doc;
	if (!ParseFile(PoisJson, Bytes, Doc, Err)) return false;
	const auto El = Doc.IsObject() ? Doc.FindMember("elements") : Doc.MemberEnd();
	if (!Doc.IsObject() || El == Doc.MemberEnd() || !El->value.IsArray()) { Err = FString::Printf(TEXT("%s has no \"elements\" list"), *PoisJson); return false; }
	Sites.Reset(); Outside = 0;
	const double Lim = Geo.LandscapeExtentM() * 0.5 - 60.0;
	for (const rapidjson::Value& E : El->value.GetArray())
	{
		if (!E.IsObject() || TextOf(E, "type") != TEXT("node")) continue;
		const auto Tags = E.FindMember("tags");
		if (Tags == E.MemberEnd() || !Tags->value.IsObject() || TextOf(Tags->value, "amenity") != TEXT("fuel")) continue;
		double Lat, Lon, Id;
		if (!NumberOf(E, "lat", Lat) || !NumberOf(E, "lon", Lon) || !NumberOf(E, "id", Id)) continue;
		const FVector2d G = Geo.LatLonToGame(Lat, Lon);
		if (!(FMath::Abs(G.X) <= Lim && FMath::Abs(G.Y) <= Lim)) { ++Outside; continue; }
		FHtsFuelSite S; S.OsmId = static_cast<int64>(Id); S.X = G.X; S.Y = G.Y; S.Lat = Lat; S.Lon = Lon;
		Sites.Add(S);
	}
	return true;
}

bool FHtsFuel::LoadKit(const FString& KitJson, FHtsFuelKit& Kit, FString& Err)
{
	TArray<uint8> Bytes;
	rapidjson::Document Doc;
	if (!ParseFile(KitJson, Bytes, Doc, Err)) return false;
	const auto Vs = Doc.IsObject() ? Doc.FindMember("variants") : Doc.MemberEnd();
	if (!Doc.IsObject() || Vs == Doc.MemberEnd() || !Vs->value.IsObject() || Vs->value.MemberCount() == 0) { Err = FString::Printf(TEXT("%s has no \"variants\""), *KitJson); return false; }
	Kit.Variants.Reset();
	for (auto It = Vs->value.MemberBegin(); It != Vs->value.MemberEnd(); ++It)
	{
		const FString Name = UTF8_TO_TCHAR(It->name.GetString());
		FHtsFuelVariant V; V.Name = Name; V.Kind = TextOf(It->value, "kind");
		double Bays;
		if (!It->value.IsObject() || V.Kind.IsEmpty() || !NumberOf(It->value, "bays", Bays) || !NumberOf(It->value, "x_min", V.XMin) || !NumberOf(It->value, "x_max", V.XMax) || !NumberOf(It->value, "rear_m", V.Rear) || !NumberOf(It->value, "front_m", V.Front))
		{ Err = FString::Printf(TEXT("%s: variant '%s' needs kind, bays, x_min, x_max, rear_m and front_m"), *KitJson, *Name); return false; }
		V.Bays = static_cast<int32>(Bays);
		if (V.Bays < 1 || !(V.XMin < V.XMax) || !(V.Rear < 0.0 && V.Front > 0.0)) { Err = FString::Printf(TEXT("%s: variant '%s' has no sense (bays %d, x %.1f to %.1f, rear %.1f, front %.1f)"), *KitJson, *Name, V.Bays, V.XMin, V.XMax, V.Rear, V.Front); return false; }
		const auto Pc = It->value.FindMember("pieces");
		if (Pc != It->value.MemberEnd())
		{
			if (!Pc->value.IsArray()) { Err = FString::Printf(TEXT("%s: variant '%s': \"pieces\" must be a list"), *KitJson, *Name); return false; }
			for (const rapidjson::Value& E : Pc->value.GetArray())
			{
				FHtsFuelPiece P;
				P.Piece = E.IsObject() ? TextOf(E, "piece") : FString();
				double Z = 0.0, Yaw = 0.0;
				if (P.Piece.IsEmpty() || P.Piece.Contains(TEXT("/")) || !NumberOf(E, "x", P.X) || !NumberOf(E, "y", P.Y) || (E.HasMember("z") && !NumberOf(E, "z", Z)) || (E.HasMember("yaw") && !NumberOf(E, "yaw", Yaw)))
				{ Err = FString::Printf(TEXT("%s: variant '%s': every piece needs a name (no path) and numbers x, y (z, yaw optional)"), *KitJson, *Name); return false; }
				P.Z = Z; P.Yaw = Yaw;
				V.Pieces.Add(MoveTemp(P));
			}
		}
		Kit.Variants.Add(Name, V);
	}
	return true;
}

FVector2d FHtsFuel::ToWorld(const FHtsFuelStation& S, double Kx, double Ky)
{
	const double T = FMath::DegreesToRadians(S.Yaw), C = std::cos(T), Sn = std::sin(T);
	return FVector2d(S.X + C * Kx + Sn * Ky, S.Y + Sn * Kx - C * Ky);
}

void FHtsFuel::PadDiscs(const FHtsFuelStation& S, TArray<FVector2d>& Centres)
{
	Centres.Reset();
	const int32 Nx = FMath::Max(1, static_cast<int32>(std::ceil((S.XMax - S.XMin) / CellM - 1e-9))), Ny = FMath::Max(1, static_cast<int32>(std::ceil((S.Front - S.Rear) / CellM - 1e-9)));
	for (int32 J = 0; J < Ny; ++J)
		for (int32 I = 0; I < Nx; ++I) Centres.Add(ToWorld(S, S.XMin + CellM * (I + 0.5), S.Rear + CellM * (J + 0.5)));
}

double FHtsFuel::PadClearance(const FHtsRoadNetwork& Roads, const FHtsFuelStation& S)
{
	const FRoadPoints Rp(Roads);
	TArray<FVector2d> D;
	PadDiscs(S, D);
	double Best = 1e9;
	for (const FVector2d& C : D) Best = FMath::Min(Best, Rp.Clearance(C.X, C.Y, DiscFlat));
	return Best;
}

bool FHtsFuel::Place(const TArray<FHtsFuelSite>& SitesIn, const FHtsFuelKit& Kit, const FHtsRoadNetwork& Roads, const FHtsGeoRef& Geo, const TArray<float>& BaseZ, TArray<FHtsFuelStation>& Out, TArray<FString>& Log, FString& Err)
{
	Out.Reset(); Log.Reset();
	const int32 Ls = Geo.LandscapeVerts;
	if (BaseZ.Num() != static_cast<int64>(Ls) * Ls) { Err = FString::Printf(TEXT("the natural heights have %d values, a %d x %d landscape needs %lld"), BaseZ.Num(), Ls, Ls, static_cast<int64>(Ls) * Ls); return false; }
	if (Kit.Variants.Num() == 0) { Err = TEXT("the fuel station kit has no variants"); return false; }
	if (SitesIn.Num() == 0) return true;
	const FRoadPoints Rp(Roads);
	if (Rp.P.Num() == 0) { Err = TEXT("the road network has no points: nowhere to put a station beside a road"); return false; }
	TArray<FHtsFuelSite> Sites;
	TSet<int64> Seen;
	for (const FHtsFuelSite& S : SitesIn) if (!Seen.Contains(S.OsmId)) { Seen.Add(S.OsmId); Sites.Add(S); }
	Algo::StableSort(Sites, [](const FHtsFuelSite& A, const FHtsFuelSite& B) { return A.OsmId < B.OsmId; });

	for (const FHtsFuelSite& Site : Sites)
	{
		TArray<double> D;
		double Dmin = 1e300;
		for (const FRoadPoints::FPt& P : Rp.P) { D.Add(std::hypot(P.X - Site.X, P.Y - Site.Y)); Dmin = FMath::Min(Dmin, D.Last()); }
		TArray<int32> Near;
		for (int32 I = 0; I < D.Num(); ++I) if (D[I] < Dmin + 100.0) Near.Add(I);
		Algo::StableSort(Near, [&D](int32 A, int32 B) { return D[A] < D[B]; });
		if (Near.Num() > 50) Near.SetNum(50);
		const FRoadPoints::FPt& Closest = Rp.P[Near.Num() ? Near[0] : 0];
		const double AltM = Closest.Z * Geo.VScale;
		const TArray<FString> Prefs = Preference(Roads.Roads[Closest.Road].Cls, AltM, Site.OsmId);
		bool bPlaced = false;
		int32 NoGap = 0, NoEarth = 0, Tried = 0;                                                  // why the candidates failed, for the log of a left-out site
		double LeastEarth = 1e9;
		FString Why = TEXT("no variant of the kit is wanted here");
		for (const FString& VName : Prefs)
		{
			const FHtsFuelVariant* V = Kit.Variants.Find(VName);
			if (!V) continue;
			Why = FString::Printf(TEXT("no room for %s beside a road within 100 m"), *VName);
			bool bBest = false;
			double BestScore = 0.0;
			FHtsFuelStation Best;
			for (const int32 I : Near)
			{
				const FRoadPoints::FPt& P = Rp.P[I];
				const FHtsRoad& Road = Roads.Roads[P.Road];
				const FVector3d &A = Road.Pts[FMath::Max(0, P.K - 2)], &B = Road.Pts[FMath::Min(Road.Pts.Num() - 1, P.K + 2)];
				double Tx = B.X - A.X, Ty = B.Y - A.Y;
				const double Len = std::hypot(Tx, Ty);
				if (Len < 1e-6) continue;
				Tx /= Len; Ty /= Len;
				const double Nx = -Ty, Ny = Tx;
				for (const double Back : { 0.0, 8.0, 20.0 })
					for (const int32 Side : { 1, -1 })
					{
						const double Dist = P.Half + SetbackM + V->Front + Back;
						FHtsFuelStation S;
						S.X = P.X + Nx * Side * Dist; S.Y = P.Y + Ny * Side * Dist; S.Z = P.Z;
						const double Dx = -Nx * Side, Dy = -Ny * Side;                              // from the station to the road
						S.Yaw = FMath::RadiansToDegrees(std::atan2(Dx, -Dy));
						S.XMin = V->XMin; S.XMax = V->XMax; S.Rear = V->Rear; S.Front = V->Front;
						TArray<FVector2d> Discs;
						PadDiscs(S, Discs);
						double Gap = 1e9, Earth = 0.0;
						for (const FVector2d& C : Discs) { Gap = FMath::Min(Gap, Rp.Clearance(C.X, C.Y, DiscFlat)); Earth += std::fabs(GroundAt(Geo, BaseZ, C.X, C.Y) - P.Z); }
						++Tried;
						if (Gap < DiscGapM) { ++NoGap; continue; }                                               // a flat disc would touch a road
						Earth /= Discs.Num();
						LeastEarth = FMath::Min(LeastEarth, Earth);
						if (Earth > MaxEarthworkM) { ++NoEarth; continue; }
						const FVector2d Centre = ToWorld(S, (V->XMin + V->XMax) * 0.5, (V->Rear + V->Front) * 0.5);
						const double Score = Earth + 0.05 * std::hypot(Centre.X - Site.X, Centre.Y - Site.Y) + 0.02 * Back;
						if (!bBest || Score < BestScore)
						{
							bBest = true; BestScore = Score; Best = S;
							Best.Gap = Gap; Best.Side = Side; Best.Road = Road.Ref; Best.RoadUid = Road.Uid; Best.RoadClass = Road.Cls; Best.RoadDist = std::hypot(Centre.X - Site.X, Centre.Y - Site.Y);
						}
					}
			}
			if (!bBest) continue;
			Best.Id = FString::Printf(TEXT("FS_%lld"), Site.OsmId); Best.Variant = V->Name; Best.Kind = V->Kind; Best.Bays = V->Bays; Best.OsmId = Site.OsmId; Best.Lat = Site.Lat; Best.Lon = Site.Lon;
			Best.RealAltM = Best.Z * Geo.VScale;
			Best.PriceMultiplier = 1.0 + 0.03 * FMath::Clamp(Best.RealAltM / 1000.0, 0.0, 3.0);
			Log.Add(FString::Printf(TEXT("%-12s %-10s at %8.1f %8.1f z %6.1f m beside %s (side %d, %.0f m from the real site, gap %.1f m)"), *Best.Id, *Best.Variant, Best.X, Best.Y, Best.Z, Best.Road.IsEmpty() ? TEXT("road") : *Best.Road, Best.Side, Best.RoadDist, Best.Gap));
			Out.Add(MoveTemp(Best));
			bPlaced = true;
			break;
		}
		if (!bPlaced) Log.Add(FString::Printf(TEXT("FS_%lld left out: %s (nearest road %.0f m away; %d candidates over all variants: %d too close to a road, %d too steep (least earthwork %.1f m, the limit is %.1f m))"), Site.OsmId, *Why, Dmin, Tried, NoGap, NoEarth, LeastEarth, MaxEarthworkM));
	}
	return true;
}

bool FHtsFuel::SaveStations(const TArray<FHtsFuelStation>& Stations, const FString& File, FString& Err)
{
	using namespace HtsRoadBuildIoImpl;
	TArray<char> B;
	Put(B, "{\"version\": 1, \"frame\": \"kit: x along the island row, +y toward the road; engine local = (x, -y); x, y, z = the origin of the kit frame in game metres; yaw degrees\", \"stations\": [");
	for (int32 I = 0; I < Stations.Num(); ++I)
	{
		const FHtsFuelStation& S = Stations[I];
		Put(B, I ? ",\n " : "\n ");
		Put(B, "{\"id\": "); PutString(B, S.Id); Put(B, ", \"variant\": "); PutString(B, S.Variant); Put(B, ", \"kind\": "); PutString(B, S.Kind); Put(B, ", \"bays\": "); Put(B, TCHAR_TO_UTF8(*FString::FromInt(S.Bays)));
		Put(B, ", \"osm_id\": "); Put(B, TCHAR_TO_UTF8(*FString::Printf(TEXT("%lld"), S.OsmId)));
		Put(B, ", \"x\": "); PutDouble(B, S.X, 2); Put(B, ", \"y\": "); PutDouble(B, S.Y, 2); Put(B, ", \"z\": "); PutDouble(B, S.Z, 2); Put(B, ", \"yaw\": "); PutDouble(B, S.Yaw, 1);
		Put(B, ", \"x_min\": "); PutDouble(B, S.XMin, 2); Put(B, ", \"x_max\": "); PutDouble(B, S.XMax, 2); Put(B, ", \"rear_m\": "); PutDouble(B, S.Rear, 2); Put(B, ", \"front_m\": "); PutDouble(B, S.Front, 2);
		Put(B, ", \"road\": "); PutString(B, S.Road); Put(B, ", \"road_uid\": "); Put(B, TCHAR_TO_UTF8(*FString::FromInt(S.RoadUid))); Put(B, ", \"road_class\": "); Put(B, TCHAR_TO_UTF8(*FString::FromInt(S.RoadClass)));
		Put(B, ", \"road_dist\": "); PutDouble(B, S.RoadDist, 1); Put(B, ", \"gap\": "); PutDouble(B, S.Gap, 2); Put(B, ", \"side\": "); Put(B, TCHAR_TO_UTF8(*FString::FromInt(S.Side)));
		Put(B, ", \"real_alt_m\": "); PutDouble(B, S.RealAltM, 1); Put(B, ", \"price_multiplier\": "); PutDouble(B, S.PriceMultiplier, 4);
		Put(B, ", \"lat\": "); PutDouble(B, S.Lat, 7); Put(B, ", \"lon\": "); PutDouble(B, S.Lon, 7); Put(B, "}");
	}
	Put(B, Stations.Num() ? "\n]}" : "]}");
	return WriteBytes(File, B, Err);
}

bool FHtsFuel::LoadStations(const FString& File, TArray<FHtsFuelStation>& Out, FString& Err)
{
	TArray<uint8> Bytes;
	rapidjson::Document Doc;
	if (!ParseFile(File, Bytes, Doc, Err)) return false;
	const auto St = Doc.IsObject() ? Doc.FindMember("stations") : Doc.MemberEnd();
	if (!Doc.IsObject() || St == Doc.MemberEnd() || !St->value.IsArray()) { Err = FString::Printf(TEXT("%s has no \"stations\" list"), *File); return false; }
	Out.Reset();
	int32 N = 0;
	for (const rapidjson::Value& E : St->value.GetArray())
	{
		FHtsFuelStation S;
		double Bays, Id, Uid, Cls, Side;
		S.Id = TextOf(E, "id"); S.Variant = TextOf(E, "variant"); S.Kind = TextOf(E, "kind"); S.Road = TextOf(E, "road");
		if (!E.IsObject() || S.Id.IsEmpty() || S.Variant.IsEmpty() || !NumberOf(E, "bays", Bays) || !NumberOf(E, "osm_id", Id) || !NumberOf(E, "x", S.X) || !NumberOf(E, "y", S.Y) || !NumberOf(E, "z", S.Z) || !NumberOf(E, "yaw", S.Yaw)
			|| !NumberOf(E, "x_min", S.XMin) || !NumberOf(E, "x_max", S.XMax) || !NumberOf(E, "rear_m", S.Rear) || !NumberOf(E, "front_m", S.Front) || !NumberOf(E, "price_multiplier", S.PriceMultiplier))
		{ Err = FString::Printf(TEXT("%s: station %d is missing its id, variant or numbers"), *File, N); return false; }
		NumberOf(E, "road_uid", Uid); NumberOf(E, "road_class", Cls); NumberOf(E, "side", Side); NumberOf(E, "road_dist", S.RoadDist); NumberOf(E, "gap", S.Gap); NumberOf(E, "real_alt_m", S.RealAltM); NumberOf(E, "lat", S.Lat); NumberOf(E, "lon", S.Lon);
		S.Bays = static_cast<int32>(Bays); S.OsmId = static_cast<int64>(Id); S.RoadUid = static_cast<int32>(Uid); S.RoadClass = static_cast<int32>(Cls); S.Side = static_cast<int32>(Side);
		Out.Add(MoveTemp(S)); ++N;
	}
	return true;
}

bool FHtsFuel::SavePads(const TArray<FHtsFuelStation>& Stations, const FString& File, FString& Err)
{
	using namespace HtsRoadBuildIoImpl;
	TArray<char> B;
	bool bFirst = true;
	Put(B, "[");
	for (const FHtsFuelStation& S : Stations)
	{
		TArray<FVector2d> D;
		PadDiscs(S, D);
		for (int32 K = 0; K < D.Num(); ++K)
		{
			Put(B, bFirst ? "\n {" : ",\n {"); bFirst = false;
			Put(B, "\"name\": "); PutString(B, FString::Printf(TEXT("%s d%02d"), *S.Id, K)); Put(B, ", \"model\": \"\", \"x\": "); PutDouble(B, D[K].X, 2); Put(B, ", \"y\": "); PutDouble(B, D[K].Y, 2); Put(B, ", \"z\": "); PutDouble(B, S.Z, 2);
			Put(B, ", \"yaw\": "); PutDouble(B, S.Yaw, 1); Put(B, ", \"r\": "); PutDouble(B, FHtsFuel::DiscR, 1); Put(B, ", \"road\": "); PutString(B, S.Road); Put(B, ", \"road_dist\": "); PutDouble(B, S.RoadDist, 1); Put(B, "}");
		}
	}
	Put(B, bFirst ? "]" : "\n]");
	return WriteBytes(File, B, Err);
}
