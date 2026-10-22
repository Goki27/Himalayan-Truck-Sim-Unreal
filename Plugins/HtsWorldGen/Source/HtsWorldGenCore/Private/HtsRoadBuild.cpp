#include "HtsRoadBuild.h"

#include "HtsRoadBuildIo.h"
#include "HtsRoadBuildMath.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"
#include "Async/ParallelFor.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RapidJsonIncludes.h"

#include <algorithm>
#include <cmath>

using namespace HtsRoadBuildMath;

namespace HtsRoadBuildImpl
{
	// ---- the numbers of Tools/roads/network.py
	constexpr double StepM = 5.0;                 // build_roads.STEP_M: game metres between road samples
	constexpr double SimplifyM = 4.0;             // build_roads.SIMPLIFY_M
	constexpr double CellM = 3.0;                 // occupancy raster cell
	constexpr double JoinExemptM = 10.0;          // a road may overlap another within this distance of its own ends
	constexpr double AdjExemptM = 22.0;           // ... and within this distance of an end it shares with that very road
	constexpr double MinKeepM = 12.0;
	const double GapM[6] = { 0.8, 1.0, 1.0, 2.0, 3.5, 3.0 };
	const double DropFraction[6] = { 0.20, 0.15, 0.15, 0.15, 0.15, 0.15 };
	const double DropFull[6] = { 0.85, 0.85, 0.85, 0.70, 0.70, 0.70 };
	const double TrimMinLen[6] = { 0.0, 0.0, 0.0, 80.0, 80.0, 80.0 };      // classes 3-5 only

	/** A node of the network: (round(lat, 7), round(lon, 7)) as integers of 1e-7 degree. */
	struct FNodeKey
	{
		int64 A = 0, B = 0;
		bool operator==(const FNodeKey& O) const { return A == O.A && B == O.B; }
		bool operator!=(const FNodeKey& O) const { return !(*this == O); }
	};
	FORCEINLINE uint32 GetTypeHash(const FNodeKey& K) { return HashCombineFast(::GetTypeHash(K.A), ::GetTypeHash(K.B)); }

	FNodeKey MakeKey(double Lat, double Lon) { return FNodeKey{ static_cast<int64>(std::llround(Lat * 1.0e7)), static_cast<int64>(std::llround(Lon * 1.0e7)) }; }

	/** One way of the file that the builder keeps. */
	struct FWay
	{
		int64 Id = 0;
		int32 Cls = 0;
		bool bDual = false, bTunnel = false, bBridge = false, bRoundabout = false;
		FString Ref, Name, Surface, Lanes, TrackType, Smoothness;
		int32 Flow = 0;                 // +1 only along the points, -1 only against them (0 for a dual carriageway)
		int32 Speed = 0, Access = 0;
		double MaxWeight = 0.0, MaxHeight = 0.0;
		TArray<double> Lat, Lon;        // the points that stay after the cut at the landscape border
		TArray<FNodeKey> Keys;
		TArray<double> Cum;             // real metres from the first stored point of the way in the file to each point (also the part cut off at the border)
	};

	struct FSeg
	{
		int32 Way = 0;
		int32 I0 = 0, I1 = 0;           // point range of the way, both included
		FNodeKey A, B;
	};

	struct FPiece
	{
		int32 Seg = 0;
		bool bReversed = false;         // the piece runs against its stored order in the merged line
	};

	/** A road between junctions: the line of the chain with the tags of its pieces. */
	struct FMerged
	{
		int32 Seed = 0;                 // the segment the chain grew from: its fields (ref, name, ...) name the road
		FNodeKey A, B;
		TArray<double> Lat, Lon;
		int64 Way = 0;
		double WayOff = 0.0;
		int32 WayDir = 1;
		int32 Speed = 0, Flow = 0, Access = 0;
		double MaxWeight = 0.0, MaxHeight = 0.0;
	};

	bool KindEqual(const FWay& X, const FWay& Y)
	{
		return X.Cls == Y.Cls && X.bDual == Y.bDual && X.bTunnel == Y.bTunnel && X.bBridge == Y.bBridge && X.Surface == Y.Surface;
	}

	// ---- tag parsing -------------------------------------------------------------------------------------------------------------------------------------

	/** Reads a number at the start of the text: digits with a decimal point or comma. Returns the number of characters used (0 when there is none). */
	int32 ScanNumber(const FString& S, int32 From, double& Out)
	{
		int32 i = From;
		while (i < S.Len() && S[i] == ' ') ++i;
		const int32 Start = i;
		FString Digits;
		bool bDot = false;
		while (i < S.Len())
		{
			const TCHAR C = S[i];
			if (C >= '0' && C <= '9') Digits.AppendChar(C);
			else if ((C == '.' || C == ',') && !bDot && Digits.Len() > 0) { bDot = true; Digits.AppendChar('.'); }
			else break;
			++i;
		}
		if (Digits.Len() == 0 || Digits == TEXT(".")) return 0;
		Out = FCString::Atod(*Digits);
		(void)Start;
		return i - From;
	}

	FString Rest(const FString& S, int32 From)
	{
		return From < S.Len() ? S.Mid(From).TrimStartAndEnd().ToLower() : FString();
	}

	bool IsDestination(const FString& V) { return V == TEXT("destination") || V == TEXT("customers") || V == TEXT("delivery"); }
	bool IsClosed(const FString& V) { return V == TEXT("no") || V == TEXT("private") || V == TEXT("permit"); }

	int32 AccessBits(const FString& Access, const FString& Vehicle, const FString& MotorVehicle, const FString& Hgv, const FString& Goods)
	{
		const FString& Motor = !MotorVehicle.IsEmpty() ? MotorVehicle : (!Vehicle.IsEmpty() ? Vehicle : Access);
		const FString& Heavy = !Hgv.IsEmpty() ? Hgv : Goods;
		int32 Bits = 0;
		if (IsClosed(Motor)) Bits |= 1;
		if (IsClosed(Heavy)) Bits |= 2;
		if (IsDestination(Motor) || IsDestination(Heavy)) Bits |= 4;
		return Bits;
	}

	/** Reads the text of a string member of the tags ("" when there is none). */
	FString TagText(const rapidjson::Value& Tags, const char* Key)
	{
		const auto It = Tags.FindMember(Key);
		if (It == Tags.MemberEnd() || !It->value.IsString()) return FString();
		return FString(UTF8_TO_TCHAR(It->value.GetString()));
	}
	bool TagHas(const rapidjson::Value& Tags, const char* Key)
	{
		const auto It = Tags.FindMember(Key);
		return It != Tags.MemberEnd() && It->value.IsString();
	}

	bool OneOf(const FString& V, std::initializer_list<const TCHAR*> List)
	{
		for (const TCHAR* L : List) { if (V.Equals(L, ESearchCase::CaseSensitive)) return true; }
		return false;
	}

	int32 ClassOfHighway(const FString& Highway)
	{
		FString Hw = Highway;
		Hw.ReplaceInline(TEXT("_link"), TEXT(""), ESearchCase::CaseSensitive);
		for (const FHtsRoadClass& C : FHtsRoadClasses::All())
		{
			for (const FString& O : C.OsmHighway) { if (O.Equals(Hw, ESearchCase::CaseSensitive)) return C.Id; }
		}
		return -1;
	}

	/** The bits of the occupancy raster: owner road index of every cell, -1 free. */
	class FOccupancy
	{
	public:
		FOccupancy(double Corner, double Extent)
		{
			N = static_cast<int32>(std::ceil(Extent / CellM)) + 2;
			Owner.Init(-1, static_cast<int64>(N) * N);
			CornerM = Corner;
		}

		void Index(double X, double Y, int32& J, int32& I) const
		{
			J = static_cast<int32>((Y - CornerM) / CellM);        // truncation toward zero, as astype(int)
			I = static_cast<int32>((X - CornerM) / CellM);
		}

		/** Owner at each point (and its 8 neighbours): -1 when free, else the first foreign owner in the order dj, di = -1..1. */
		void Test(const TArray<FVector2d>& Pts, int32 SelfId, TArray<int32>& Out) const
		{
			Out.Init(-1, Pts.Num());
			for (int32 p = 0; p < Pts.Num(); ++p)
			{
				int32 J, I;
				Index(Pts[p].X, Pts[p].Y, J, I);
				if (!(I >= 1 && I < N - 1 && J >= 1 && J < N - 1)) continue;
				int32 Found = -1;
				for (int32 Dj = -1; Dj <= 1 && Found < 0; ++Dj)
				{
					for (int32 Di = -1; Di <= 1; ++Di)
					{
						const int32 V = Owner[static_cast<int64>(J + Dj) * N + (I + Di)];
						if (V >= 0 && V != SelfId) { Found = V; break; }
					}
				}
				Out[p] = Found;
			}
		}

		void Paint(const TArray<FVector2d>& Pts, double Radius, int32 Rid)
		{
			const int32 R = FMath::Max(1, static_cast<int32>(std::ceil(Radius / CellM)));
			for (int32 Dj = -R; Dj <= R; ++Dj)
			{
				for (int32 Di = -R; Di <= R; ++Di)
				{
					if (std::hypot(static_cast<double>(Dj), static_cast<double>(Di)) > R + 0.5) continue;
					for (const FVector2d& P : Pts)
					{
						int32 J, I;
						Index(P.X, P.Y, J, I);
						const int32 Jj = J + Dj, Ii = I + Di;
						if (Ii < 0 || Ii >= N || Jj < 0 || Jj >= N) continue;
						int32& Cell = Owner[static_cast<int64>(Jj) * N + Ii];
						if (Cell < 0) Cell = Rid;
					}
				}
			}
		}

	private:
		int32 N = 0;
		double CornerM = 0.0;
		TArray<int32> Owner;
	};
}

using namespace HtsRoadBuildImpl;

// ---- public parsing helpers ----------------------------------------------------------------------------------------------------------------------------

int32 HtsRoadBuild::ParseMaxSpeed(const FString& Value)
{
	TArray<FString> Parts;
	Value.ParseIntoArray(Parts, TEXT(";"));
	int32 Best = 0;
	for (const FString& P : Parts)
	{
		double V = 0.0;
		const int32 Used = ScanNumber(P, 0, V);
		if (Used == 0 || V <= 0.0) continue;
		const FString Unit = Rest(P, Used);
		if (Unit.StartsWith(TEXT("mph"))) V *= 1.609344;
		else if (Unit.StartsWith(TEXT("knots"))) V *= 1.852;
		const int32 Kmh = FMath::RoundToInt(V);
		if (Kmh > 0 && (Best == 0 || Kmh < Best)) Best = Kmh;
	}
	return Best;
}

double HtsRoadBuild::ParseMaxWeight(const FString& Value)
{
	TArray<FString> Parts;
	Value.ParseIntoArray(Parts, TEXT(";"));
	double Best = 0.0;
	for (const FString& P : Parts)
	{
		double V = 0.0;
		const int32 Used = ScanNumber(P, 0, V);
		if (Used == 0 || V <= 0.0) continue;
		const FString Unit = Rest(P, Used);
		double T = V;                                                   // tonnes
		if (Unit.StartsWith(TEXT("kg"))) T = V / 1000.0;
		else if (Unit.StartsWith(TEXT("lbs")) || Unit.StartsWith(TEXT("lb"))) T = V * 0.00045359237;
		else if (Unit.StartsWith(TEXT("st"))) T = V * 0.90718474;       // short tons
		else if (Unit.IsEmpty() && V > 100.0) T = V / 1000.0;           // a bare number over 100 t is kilograms
		if (T > 0.0 && (Best == 0.0 || T < Best)) Best = T;
	}
	return Best;
}

double HtsRoadBuild::ParseMaxHeight(const FString& Value)
{
	TArray<FString> Parts;
	Value.ParseIntoArray(Parts, TEXT(";"));
	double Best = 0.0;
	for (const FString& P : Parts)
	{
		double V = 0.0;
		const int32 Used = ScanNumber(P, 0, V);
		if (Used == 0 || V <= 0.0) continue;
		const FString Unit = Rest(P, Used);
		double M = V;                                                   // metres
		if (Unit.StartsWith(TEXT("'")))
		{
			// feet and inches: 13'6"
			M = V * 0.3048;
			double In = 0.0;
			const int32 N2 = ScanNumber(Unit, 1, In);
			if (N2 > 0) M += In * 0.0254;
		}
		else if (Unit.StartsWith(TEXT("ft")) || Unit.StartsWith(TEXT("feet"))) M = V * 0.3048;
		if (M > 0.0 && (Best == 0.0 || M < Best)) Best = M;
	}
	return Best;
}

bool HtsRoadBuild::LoadRegionCentre(const FString& RegionsFile, const FString& RegionId, double& OutLat, double& OutLon, FString& OutError)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *RegionsFile)) { OutError = FString::Printf(TEXT("cannot read %s"), *RegionsFile); return false; }
	rapidjson::Document Doc;
	const FTCHARToUTF8 Utf8(*Text);
	Doc.Parse(Utf8.Get());
	if (Doc.HasParseError() || !Doc.IsObject()) { OutError = FString::Printf(TEXT("%s: JSON error"), *RegionsFile); return false; }
	const auto Regions = Doc.FindMember("regions");
	if (Regions == Doc.MemberEnd() || !Regions->value.IsObject()) { OutError = FString::Printf(TEXT("%s: no regions"), *RegionsFile); return false; }
	const FTCHARToUTF8 Id(*RegionId);
	const auto One = Regions->value.FindMember(Id.Get());
	if (One == Regions->value.MemberEnd() || !One->value.IsObject()) { OutError = FString::Printf(TEXT("region '%s' not found in %s"), *RegionId, *RegionsFile); return false; }
	const auto Centre = One->value.FindMember("center");
	if (Centre == One->value.MemberEnd() || !Centre->value.IsArray() || Centre->value.Size() < 2) { OutError = FString::Printf(TEXT("region '%s' has no center"), *RegionId); return false; }
	OutLat = Centre->value[0].GetDouble();
	OutLon = Centre->value[1].GetDouble();
	return true;
}

FString FHtsRoadBuildStats::ToString() const
{
	FString S = FString::Printf(TEXT("%lld elements, %lld ways kept (%lld cut at the landscape border, %lld carriageways against the main direction dropped), %lld segments, %lld roads between junctions, %lld roads built, kept %lld (%lld cut), dropped %lld whole"),
		Elements, WaysKept, WaysTrimmed, WaysDualDropped, Segments, Merged, RoadsBuilt, RoadsKept, RoadsCut, RoadsDropped);
	S += FString::Printf(TEXT("\nroads with a way id %lld, a posted speed %lld, a one-way direction %lld, access bits %lld, a weight limit %lld, a height limit %lld"), WithWay, WithSpeed, WithOneWay, WithAccess, WithWeight, WithHeight);
	for (int32 c = 0; c < 6; ++c)
	{
		if (Built[c] == 0) continue;
		S += FString::Printf(TEXT("\nclass %d %s: %d roads, real %.0f km -> game %.1f km (1:%.0f), kept %d roads %.1f km, dropped %d roads %.0f km"), c, *FHtsRoadClasses::Get(c).Name, Built[c], RealKm[c], GameKm[c], RealKm[c] / FMath::Max(GameKm[c], 1.0e-6), Kept[c], KeptKm[c], Dropped[c], DroppedKm[c]);
	}
	S += FString::Printf(TEXT("\nseconds: read %.1f, merge %.1f, geometry %.1f, overlap %.1f, write %.1f, total %.1f"), SecondsRead, SecondsMerge, SecondsGeometry, SecondsOverlap, SecondsWrite, SecondsTotal);
	return S;
}

bool FHtsRoadBuilder::Run(const FHtsGeoRef& Geo, const FHtsRoadBuildOptions& Options, FString& OutError)
{
	const double T0 = FPlatformTime::Seconds();
	Roads.Reset();
	Stats = FHtsRoadBuildStats();
	const bool bTags = Options.bTags;

	// ---- the numbers of mapspec.py for this geo reference
	const double Corner = Geo.LandscapeCornerM();
	const double Extent = Geo.LandscapeExtentM();
	const double HalfRegionM = Extent * 0.5 * Geo.HScale;                  // the region square in real metres: everything inside belongs to the map
	const double HalfRealM = Extent * 0.5 * Geo.HScale - 60.0;             // the landscape square, less a margin: roads are cut at it
	TSet<int32> Wanted;
	for (int32 C : Options.Classes) Wanted.Add(C);

	FTerrain Terrain;
	if (!Terrain.LoadNpy(Options.TerrainFile, Geo.LandscapeVerts, Corner, Geo.LandscapeQuadM, OutError)) return false;

	// ---- read roads.json
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *Options.RoadsFile)) { OutError = FString::Printf(TEXT("cannot read %s"), *Options.RoadsFile); return false; }
	Bytes.Add(0);
	rapidjson::Document Doc;
	Doc.ParseInsitu(reinterpret_cast<char*>(Bytes.GetData()));
	if (Doc.HasParseError() || !Doc.IsObject()) { OutError = FString::Printf(TEXT("%s: JSON error at byte %d"), *Options.RoadsFile, static_cast<int32>(Doc.GetErrorOffset())); return false; }
	const auto ElementsIt = Doc.FindMember("elements");
	if (ElementsIt == Doc.MemberEnd() || !ElementsIt->value.IsArray()) { OutError = FString::Printf(TEXT("%s: no elements array"), *Options.RoadsFile); return false; }
	const rapidjson::Value& Elements = ElementsIt->value;
	Stats.Elements = Elements.Size();

	TArray<FWay> Ways;
	TArray<double> LatTmp, LonTmp, Xr, Yr;
	for (rapidjson::SizeType ei = 0; ei < Elements.Size(); ++ei)
	{
		if (Options.MaxWays > 0 && Ways.Num() >= Options.MaxWays) break;
		const rapidjson::Value& E = Elements[ei];
		const auto TypeIt = E.FindMember("type");
		const auto TagsIt = E.FindMember("tags");
		const auto GeomIt = E.FindMember("geometry");
		if (TypeIt == E.MemberEnd() || !TypeIt->value.IsString() || FCStringAnsi::Strcmp(TypeIt->value.GetString(), "way") != 0) continue;
		if (TagsIt == E.MemberEnd() || !TagsIt->value.IsObject() || !TagHas(TagsIt->value, "highway")) continue;
		if (GeomIt == E.MemberEnd() || !GeomIt->value.IsArray() || GeomIt->value.Empty()) continue;
		const rapidjson::Value& T = TagsIt->value;
		const FString Highway = TagText(T, "highway");
		const int32 Cls = ClassOfHighway(Highway);
		if (Cls < 0 || !Wanted.Contains(Cls)) continue;

		const rapidjson::Value& G = GeomIt->value;
		const int32 N = static_cast<int32>(G.Size());
		LatTmp.SetNumUninitialized(N); LonTmp.SetNumUninitialized(N); Xr.SetNumUninitialized(N); Yr.SetNumUninitialized(N);
		for (int32 k = 0; k < N; ++k)
		{
			LatTmp[k] = G[k]["lat"].GetDouble();
			LonTmp[k] = G[k]["lon"].GetDouble();
			const FVector2d R = Geo.LatLonToReal(LatTmp[k], LonTmp[k]);
			Xr[k] = R.X; Yr[k] = R.Y;
		}
		bool bAnyInside = false;
		for (int32 k = 0; k < N && !bAnyInside; ++k) bAnyInside = std::fabs(Xr[k]) < HalfRegionM && std::fabs(Yr[k]) < HalfRegionM;
		if (!bAnyInside) continue;

		// cumulative real metres along the points of the file (kept for the way offsets)
		TArray<double> CumAll;
		CumAll.SetNumUninitialized(N);
		CumAll[0] = 0.0;
		for (int32 k = 1; k < N; ++k) CumAll[k] = CumAll[k - 1] + std::hypot(Xr[k] - Xr[k - 1], Yr[k] - Yr[k - 1]);

		// a road that leaves the landscape is cut at its border: the longest part inside is kept
		int32 I0 = 0, I1 = N;
		bool bInland = true;
		for (int32 k = 0; k < N && bInland; ++k) bInland = std::fabs(Xr[k]) < HalfRealM && std::fabs(Yr[k]) < HalfRealM;
		if (!bInland)
		{
			int32 BestLen = 0, BestI = 0, BestJ = 0, i = 0;
			while (i < N)
			{
				if (!(std::fabs(Xr[i]) < HalfRealM && std::fabs(Yr[i]) < HalfRealM)) { ++i; continue; }
				int32 j = i;
				while (j + 1 < N && std::fabs(Xr[j + 1]) < HalfRealM && std::fabs(Yr[j + 1]) < HalfRealM) ++j;
				if (j - i > BestLen) { BestLen = j - i; BestI = i; BestJ = j; }
				i = j + 1;
			}
			if (BestLen < 1) continue;
			I0 = BestI; I1 = BestJ + 1;
			bool bStill = false;
			for (int32 k = I0; k < I1 && !bStill; ++k) bStill = std::fabs(Xr[k]) < HalfRegionM && std::fabs(Yr[k]) < HalfRegionM;
			if (!bStill) continue;
			++Stats.WaysTrimmed;
		}

		const FString Oneway = TagText(T, "oneway");
		const FString Junction = TagText(T, "junction");
		bool bDual = false;
		if (Cls <= 2 && OneOf(Oneway, { TEXT("yes"), TEXT("1"), TEXT("true") }) && !Highway.EndsWith(TEXT("_link"), ESearchCase::CaseSensitive) && Junction != TEXT("roundabout"))
		{
			if ((Xr[I1 - 1] - Xr[I0]) + 0.3 * (Yr[I1 - 1] - Yr[I0]) < 0.0) { ++Stats.WaysDualDropped; continue; }
			bDual = true;
		}

		FWay W;
		const auto IdIt = E.FindMember("id");
		W.Id = (IdIt != E.MemberEnd() && IdIt->value.IsInt64()) ? IdIt->value.GetInt64() : 0;
		W.Cls = Cls;
		W.bDual = bDual;
		W.Ref = TagText(T, "ref");
		{
			const FString NameEn = TagText(T, "name:en");
			W.Name = !NameEn.IsEmpty() ? NameEn : TagText(T, "name");
		}
		W.Surface = TagText(T, "surface");
		W.Lanes = TagText(T, "lanes");
		W.bTunnel = OneOf(TagText(T, "tunnel"), { TEXT("yes"), TEXT("building_passage"), TEXT("avalanche_protector") });
		W.bBridge = OneOf(TagText(T, "bridge"), { TEXT("yes"), TEXT("viaduct"), TEXT("movable"), TEXT("covered"), TEXT("aqueduct") });
		W.bRoundabout = Junction == TEXT("roundabout");
		W.TrackType = TagText(T, "tracktype");
		W.Smoothness = TagText(T, "smoothness");
		if (bTags)
		{
			if (OneOf(Oneway, { TEXT("yes"), TEXT("1"), TEXT("true") })) W.Flow = 1;
			else if (OneOf(Oneway, { TEXT("-1"), TEXT("reverse") })) W.Flow = -1;
			else if (Oneway.IsEmpty() && W.bRoundabout && Options.bRoundaboutOneWay) W.Flow = 1;
			if (bDual) W.Flow = 0;                       // one road already stands for both carriageways
			int32 Speed = HtsRoadBuild::ParseMaxSpeed(TagText(T, "maxspeed"));
			if (Speed == 0)
			{
				const int32 Fwd = HtsRoadBuild::ParseMaxSpeed(TagText(T, "maxspeed:forward"));
				const int32 Bwd = HtsRoadBuild::ParseMaxSpeed(TagText(T, "maxspeed:backward"));
				Speed = (Fwd > 0 && Bwd > 0) ? FMath::Min(Fwd, Bwd) : FMath::Max(Fwd, Bwd);
			}
			W.Speed = Speed;
			W.Access = AccessBits(TagText(T, "access"), TagText(T, "vehicle"), TagText(T, "motor_vehicle"), TagText(T, "hgv"), TagText(T, "goods"));
			W.MaxWeight = HtsRoadBuild::ParseMaxWeight(TagText(T, "maxweight"));
			W.MaxHeight = HtsRoadBuild::ParseMaxHeight(TagText(T, "maxheight"));
		}
		const int32 Count = I1 - I0;
		W.Lat.SetNumUninitialized(Count); W.Lon.SetNumUninitialized(Count); W.Keys.SetNumUninitialized(Count); W.Cum.SetNumUninitialized(Count);
		for (int32 k = 0; k < Count; ++k)
		{
			W.Lat[k] = LatTmp[I0 + k]; W.Lon[k] = LonTmp[I0 + k];
			W.Keys[k] = MakeKey(W.Lat[k], W.Lon[k]);
			W.Cum[k] = CumAll[I0 + k];
		}
		Ways.Add(MoveTemp(W));
	}
	Stats.WaysKept = Ways.Num();
	Stats.SecondsRead = FPlatformTime::Seconds() - T0;
	UE_LOG(LogHtsWorldGen, Log, TEXT("road build: %lld elements, %d ways kept (%.1f s)"), Stats.Elements, Ways.Num(), Stats.SecondsRead);

	// ---- cut at junction nodes (a node used 3+ times; way ends count twice)
	const double TMerge = FPlatformTime::Seconds();
	TMap<FNodeKey, int32> Deg;
	{
		int64 Points = 0;
		for (const FWay& W : Ways) Points += W.Keys.Num();
		Deg.Reserve(static_cast<int32>(Points / 2));
	}
	for (const FWay& W : Ways)
	{
		for (const FNodeKey& K : W.Keys) Deg.FindOrAdd(K)++;
		Deg.FindOrAdd(W.Keys[0])++;
		Deg.FindOrAdd(W.Keys.Last())++;
	}
	TArray<FSeg> Segs;
	for (int32 wi = 0; wi < Ways.Num(); ++wi)
	{
		const FWay& W = Ways[wi];
		int32 Start = 0;
		for (int32 i = 1; i < W.Keys.Num(); ++i)
		{
			if (Deg[W.Keys[i]] >= 3 || i == W.Keys.Num() - 1)
			{
				FSeg S;
				S.Way = wi; S.I0 = Start; S.I1 = i; S.A = W.Keys[Start]; S.B = W.Keys[i];
				Segs.Add(S);
				Start = i;
			}
		}
	}
	Stats.Segments = Segs.Num();

	// ---- merge chains of segments of the same kind through nodes where exactly two segments meet
	TMap<FNodeKey, TArray<int32, TInlineAllocator<4>>> Ends;
	Ends.Reserve(Segs.Num() * 2);
	for (int32 i = 0; i < Segs.Num(); ++i)
	{
		Ends.FindOrAdd(Segs[i].A).Add(i);
		Ends.FindOrAdd(Segs[i].B).Add(i);
	}
	TBitArray<> Used(false, Segs.Num());
	TArray<FMerged> Merged;
	Merged.Reserve(Segs.Num());
	for (int32 i = 0; i < Segs.Num(); ++i)
	{
		if (Used[i]) continue;
		Used[i] = true;
		const FSeg& S = Segs[i];
		const FWay& SW = Ways[S.Way];
		TArray<FPiece> Front, Back;                      // pieces added at the A end (in the order found, walking away from A) and at the B end
		FNodeKey A = S.A, B = S.B;
		for (int32 Direction = 0; Direction < 2; ++Direction)
		{
			while (true)
			{
				const FNodeKey Tip = Direction == 0 ? B : A;
				const TArray<int32, TInlineAllocator<4>>* EndList = Ends.Find(Tip);
				if (!EndList || EndList->Num() != 2 || A == B) break;
				int32 NextCount = 0, J = -1;
				for (int32 Cand : *EndList) { if (!Used[Cand]) { ++NextCount; J = Cand; } }
				if (NextCount != 1) break;
				const FSeg& SJ = Segs[J];
				const FWay& JW = Ways[SJ.Way];
				if (!KindEqual(JW, SW)) break;
				const bool bStartsAtTip = SJ.A == Tip;
				const bool bReversed = Direction == 0 ? !bStartsAtTip : bStartsAtTip;      // against its stored order in the line that grows from the seed
				if (bTags)
				{
					const int32 FlowInLine = bReversed ? -JW.Flow : JW.Flow;
					if (FlowInLine != SW.Flow || JW.Speed != SW.Speed || JW.Access != SW.Access) break;
				}
				Used[J] = true;
				FPiece P;
				P.Seg = J; P.bReversed = bReversed;
				const FNodeKey Other = bStartsAtTip ? SJ.B : SJ.A;
				if (Direction == 0) { Back.Add(P); B = Other; }
				else { Front.Add(P); A = Other; }
			}
		}
		// the pieces in stored order: Front (last found first), the seed, Back
		TArray<FPiece> Order;
		for (int32 k = Front.Num() - 1; k >= 0; --k) Order.Add(Front[k]);
		Order.Add(FPiece{ i, false });
		Order.Append(Back);

		FMerged M;
		M.Seed = i; M.A = A; M.B = B;
		int32 Total = 1;
		for (const FPiece& P : Order) Total += Segs[P.Seg].I1 - Segs[P.Seg].I0;
		M.Lat.Reserve(Total); M.Lon.Reserve(Total);
		for (int32 pi = 0; pi < Order.Num(); ++pi)
		{
			const FSeg& SP = Segs[Order[pi].Seg];
			const FWay& PW = Ways[SP.Way];
			if (!Order[pi].bReversed)
			{
				for (int32 k = SP.I0 + (pi > 0 ? 1 : 0); k <= SP.I1; ++k) { M.Lat.Add(PW.Lat[k]); M.Lon.Add(PW.Lon[k]); }
			}
			else
			{
				for (int32 k = SP.I1 - (pi > 0 ? 1 : 0); k >= SP.I0; --k) { M.Lat.Add(PW.Lat[k]); M.Lon.Add(PW.Lon[k]); }
			}
			if (bTags)
			{
				M.MaxWeight = M.MaxWeight == 0.0 ? PW.MaxWeight : (PW.MaxWeight == 0.0 ? M.MaxWeight : FMath::Min(M.MaxWeight, PW.MaxWeight));
				M.MaxHeight = M.MaxHeight == 0.0 ? PW.MaxHeight : (PW.MaxHeight == 0.0 ? M.MaxHeight : FMath::Min(M.MaxHeight, PW.MaxHeight));
			}
		}
		if (bTags)
		{
			const FSeg& First = Segs[Order[0].Seg];
			const FWay& FW = Ways[First.Way];
			M.Way = FW.Id;
			if (Order[0].bReversed) { M.WayOff = FW.Cum[First.I1]; M.WayDir = -1; }
			else { M.WayOff = FW.Cum[First.I0]; M.WayDir = 1; }
			M.Speed = SW.Speed; M.Access = SW.Access; M.Flow = SW.Flow;
		}
		Merged.Add(MoveTemp(M));
	}
	Stats.Merged = Merged.Num();
	Stats.SecondsMerge = FPlatformTime::Seconds() - TMerge;
	UE_LOG(LogHtsWorldGen, Log, TEXT("road build: %lld segments, %d roads between junctions (%.1f s)"), Stats.Segments, Merged.Num(), Stats.SecondsMerge);

	// ---- every road: compress, simplify, smooth, resample, drape, profile
	const double TGeom = FPlatformTime::Seconds();
	TMap<FNodeKey, double> JunctionZ;
	{
		TArray<FNodeKey> Unique;
		TSet<FNodeKey> Seen;
		for (const FMerged& M : Merged)
		{
			if (!Seen.Contains(M.A)) { Seen.Add(M.A); Unique.Add(M.A); }
			if (!Seen.Contains(M.B)) { Seen.Add(M.B); Unique.Add(M.B); }
		}
		JunctionZ.Reserve(Unique.Num());
		TArray<double> Zs;
		Zs.SetNumUninitialized(Unique.Num());
		ParallelFor(Unique.Num(), [&](int32 k)
		{
			const FVector2d G = Geo.LatLonToGame(Unique[k].A / 1.0e7, Unique[k].B / 1.0e7);
			Zs[k] = JunctionHeight(Terrain, G.X, G.Y);
		});
		for (int32 k = 0; k < Unique.Num(); ++k) JunctionZ.Add(Unique[k], Zs[k]);
	}
	struct FBuilt { bool bValid = false; FHtsBuiltRoad Road; double RealLen = 0.0, GameLen = 0.0; };
	TArray<FBuilt> Built;
	Built.SetNum(Merged.Num());
	ParallelFor(Merged.Num(), [&](int32 mi)
	{
		const FMerged& M = Merged[mi];
		const FSeg& Seed = Segs[M.Seed];
		const FWay& SW = Ways[Seed.Way];
		const FHtsRoadClass& Spec = FHtsRoadClasses::Get(SW.Cls);
		const int32 N = M.Lat.Num();
		TArray<double> X, Y;
		X.SetNumUninitialized(N); Y.SetNumUninitialized(N);
		bool bInside = false;
		for (int32 k = 0; k < N; ++k)
		{
			const FVector2d R = Geo.LatLonToReal(M.Lat[k], M.Lon[k]);
			X[k] = R.X; Y[k] = R.Y;
			bInside = bInside || (std::fabs(R.X) < HalfRegionM && std::fabs(R.Y) < HalfRegionM);
		}
		if (!bInside) return;
		TArray<double> Step;
		Step.SetNumUninitialized(FMath::Max(N - 1, 0));
		for (int32 k = 0; k + 1 < N; ++k) Step[k] = std::hypot(X[k + 1] - X[k], Y[k + 1] - Y[k]);
		const double RealLen = NpSum(Step.GetData(), Step.Num());
		TArray<FVector2d> P0, P1, P;
		P0.SetNumUninitialized(N);
		for (int32 k = 0; k < N; ++k) P0[k] = FVector2d(X[k] / Geo.HScale, -Y[k] / Geo.HScale);
		DouglasPeucker(P0, SimplifyM, P1);
		Chaikin(P1, 2);
		SmoothLine(P1, Spec.Sigma, 2.0, P0);
		TArray<double> Sd;
		Resample(P0, StepM, P, Sd);
		if (P.Num() < 2) return;
		const int32 Np = P.Num();
		TArray<double> Zt;
		Zt.SetNumUninitialized(Np);
		for (int32 k = 0; k < Np; ++k) Zt[k] = Terrain.Sample(P[k].X, P[k].Y);
		const double Za = JunctionZ[M.A], Zb = JunctionZ[M.B];
		if (SW.bTunnel || SW.bBridge)
		{
			// a tunnel or bridge deck does not follow the ground: a straight grade between the portals' / abutments' heights
			const double Xp[2] = { 0.0, static_cast<double>(Np - 1) };
			const double Fp[2] = { Za, Zb };
			for (int32 k = 0; k < Np; ++k) Zt[k] = NpInterp(static_cast<double>(k), Xp, Fp, 2);
		}
		TArray<double> Zr;
		FitProfile(Zt, StepM, Spec.Grade, Za, Zb, Zr);
		double MinDiff = 0.0, MaxDiff = 0.0;
		for (int32 k = 0; k < Np; ++k)
		{
			const double D = Zr[k] - Zt[k];
			if (k == 0 || D < MinDiff) MinDiff = D;
			if (k == 0 || D > MaxDiff) MaxDiff = D;
		}
		bool bSteep = false;
		const double GradeLimit = Spec.Grade * 1.02;
		for (int32 k = 0; k + 1 < Np; ++k) bSteep = bSteep || (std::fabs(Zr[k + 1] - Zr[k]) / StepM > GradeLimit);

		FBuilt& B = Built[mi];
		B.bValid = true;
		B.RealLen = RealLen;
		B.GameLen = Sd.Last();
		FHtsBuiltRoad& R = B.Road;
		R.Cls = SW.Cls; R.Ref = SW.Ref; R.Name = SW.Name; R.bDual = SW.bDual;
		R.Width = Spec.Width * (SW.bDual ? 2.0 : 1.0);
		R.RealM = RoundPy(RealLen, 1);
		R.bNeedsSwitchbacks = bSteep;
		R.KeyA[0] = M.A.A; R.KeyA[1] = M.A.B; R.KeyB[0] = M.B.A; R.KeyB[1] = M.B.B;
		R.Surface = SW.Surface; R.Lanes = SW.Lanes; R.bTunnel = SW.bTunnel; R.bBridge = SW.bBridge; R.bRoundabout = SW.bRoundabout;
		R.TrackType = SW.TrackType; R.Smoothness = SW.Smoothness;
		R.Pts.SetNumUninitialized(Np);
		for (int32 k = 0; k < Np; ++k) R.Pts[k] = FVector3d(RoundPy(P[k].X, 2), RoundPy(P[k].Y, 2), RoundPy(Zr[k], 2));
		R.MaxCut = RoundPy(-MinDiff, 2);
		R.MaxFill = RoundPy(MaxDiff, 2);
		if (bTags)
		{
			R.Way = M.Way; R.WayOff = M.WayOff; R.WayDir = M.WayDir;
			R.MaxSpeed = M.Speed; R.OneWayDir = SW.bDual ? 0 : M.Flow; R.Access = M.Access; R.MaxWeight = M.MaxWeight; R.MaxHeight = M.MaxHeight;
		}
	});
	TArray<FHtsBuiltRoad> RoadList;
	TArray<int32> RoadMerged;                       // the merged road each built road comes from
	RoadList.Reserve(Merged.Num());
	RoadMerged.Reserve(Merged.Num());
	for (int32 mi = 0; mi < Merged.Num(); ++mi)
	{
		FBuilt& B = Built[mi];
		if (!B.bValid) continue;
		const int32 Cls = B.Road.Cls;
		Stats.RealKm[Cls] += B.RealLen / 1000.0;
		Stats.GameKm[Cls] += B.GameLen / 1000.0;
		Stats.Built[Cls]++;
		RoadList.Add(MoveTemp(B.Road));
		RoadMerged.Add(mi);
	}
	Built.Empty();
	Stats.RoadsBuilt = RoadList.Num();
	Stats.SecondsGeometry = FPlatformTime::Seconds() - TGeom;
	UE_LOG(LogHtsWorldGen, Log, TEXT("road build: %d roads built (%.1f s)"), RoadList.Num(), Stats.SecondsGeometry);

	// ---- remove overlaps: priority = class, then length. A road that lies mostly on top of earlier roads is dropped; one that only runs along them for a stretch is cut
	const double TOverlap = FPlatformTime::Seconds();
	TArray<int32> Order;
	Order.SetNumUninitialized(RoadList.Num());
	for (int32 i = 0; i < Order.Num(); ++i) Order[i] = i;
	std::stable_sort(Order.GetData(), Order.GetData() + Order.Num(), [&](int32 L, int32 R)
	{
		if (RoadList[L].Cls != RoadList[R].Cls) return RoadList[L].Cls < RoadList[R].Cls;
		return RoadList[L].RealM > RoadList[R].RealM;
	});
	TMap<FNodeKey, TArray<int32, TInlineAllocator<4>>> NodeRoads;
	NodeRoads.Reserve(RoadList.Num() * 2);
	for (int32 i = 0; i < RoadList.Num(); ++i)
	{
		NodeRoads.FindOrAdd(FNodeKey{ RoadList[i].KeyA[0], RoadList[i].KeyA[1] }).AddUnique(i);
		NodeRoads.FindOrAdd(FNodeKey{ RoadList[i].KeyB[0], RoadList[i].KeyB[1] }).AddUnique(i);
	}
	FOccupancy Occ(Corner, Extent);
	TArray<FHtsDroppedRoad> Dropped;
	int64 Fake = 0;
	TArray<double> D, T;
	TArray<FVector2d> Q;
	TArray<int32> Owner;
	TArray<uint8> Inner, Exempt, Foreign, Bad;
	for (const int32 Rid : Order)
	{
		const FHtsBuiltRoad& R = RoadList[Rid];
		const int32 Cls = R.Cls;
		const int32 Np = R.Pts.Num();
		// test on a 2.5 m resample of the centre line
		D.SetNumUninitialized(Np);
		D[0] = 0.0;
		{
			double Acc = 0.0;
			for (int32 k = 1; k < Np; ++k) { Acc += std::hypot(R.Pts[k].X - R.Pts[k - 1].X, R.Pts[k].Y - R.Pts[k - 1].Y); D[k] = Acc; }
		}
		const double L = D[Np - 1];
		const int32 N = FMath::Max(2, static_cast<int32>(L / 2.5) + 1);
		NpLinspace(L, N, T);
		TArray<double> Px, Py;
		Px.SetNumUninitialized(Np); Py.SetNumUninitialized(Np);
		for (int32 k = 0; k < Np; ++k) { Px[k] = R.Pts[k].X; Py[k] = R.Pts[k].Y; }
		Q.SetNumUninitialized(N);
		for (int32 k = 0; k < N; ++k) Q[k] = FVector2d(NpInterp(T[k], D.GetData(), Px.GetData(), Np), NpInterp(T[k], D.GetData(), Py.GetData(), Np));
		Occ.Test(Q, Rid, Owner);
		Inner.SetNumUninitialized(N); Exempt.Init(0, N); Foreign.SetNumUninitialized(N);
		int32 InnerCount = 0;
		for (int32 k = 0; k < N; ++k) Inner[k] = (T[k] > JoinExemptM) && (T[k] < L - JoinExemptM);
		const TArray<int32, TInlineAllocator<4>>* AdjAList = NodeRoads.Find(FNodeKey{ R.KeyA[0], R.KeyA[1] });
		const TArray<int32, TInlineAllocator<4>>* AdjBList = NodeRoads.Find(FNodeKey{ R.KeyB[0], R.KeyB[1] });
		auto InAdj = [&](const TArray<int32, TInlineAllocator<4>>* List, int32 Own) { if (!List) return false; for (int32 V : *List) { if (V == Rid) continue; if (V == Own) return true; } return false; };
		for (int32 k = 0; k < N; ++k)
		{
			if (T[k] < AdjExemptM && InAdj(AdjAList, Owner[k])) Exempt[k] = 1;
			if (T[k] > L - AdjExemptM && InAdj(AdjBList, Owner[k])) Exempt[k] = 1;
		}
		int32 ForeignCount = 0;
		for (int32 k = 0; k < N; ++k)
		{
			if (Exempt[k]) Inner[k] = 0;
			Foreign[k] = (Owner[k] >= 0) && Inner[k];
			InnerCount += Inner[k];
			ForeignCount += Foreign[k];
		}
		const double Frac = InnerCount > 0 ? static_cast<double>(ForeignCount) / static_cast<double>(InnerCount) : 0.0;

		struct FRange { double Ta, Tb; bool bKa, bKb; };
		TArray<FRange> Pieces;
		Pieces.Add(FRange{ 0.0, L, false, false });
		bool bCut = false;
		if (InnerCount > 0 && Frac > DropFraction[Cls])
		{
			if (Frac > DropFull[Cls] || (Cls >= 3 && L < TrimMinLen[Cls]))
			{
				Stats.Dropped[Cls]++; Stats.DroppedKm[Cls] += L / 1000.0; Stats.RoadsDropped++;
				FHtsDroppedRoad Dr;
				Dr.Cls = Cls; Dr.Ref = R.Ref; Dr.Frac = RoundPy(Frac, 2); Dr.LenM = RoundPy(L, 1);
				FMemory::Memcpy(Dr.KeyA, R.KeyA, sizeof(Dr.KeyA)); FMemory::Memcpy(Dr.KeyB, R.KeyB, sizeof(Dr.KeyB));
				for (int32 k = 0; k < Np; k += 3) Dr.Pts.Add(FVector2d(RoundPy(R.Pts[k].X, 1), RoundPy(R.Pts[k].Y, 1)));
				Dropped.Add(MoveTemp(Dr));
				continue;
			}
			// cut out the overlapped stretches (with a 2.5 m margin each side)
			Bad.SetNumUninitialized(N);
			for (int32 k = 0; k < N; ++k) Bad[k] = Foreign[k] || (k > 0 && Foreign[k - 1]) || (k + 1 < N && Foreign[k + 1]);
			Pieces.Reset();
			int32 i = 0;
			while (i < N)
			{
				if (Bad[i]) { ++i; continue; }
				int32 j = i;
				while (j + 1 < N && !Bad[j + 1]) ++j;
				const double Ta = T[i], Tb = T[j];
				if (Tb - Ta >= MinKeepM)
				{
					// every piece takes two fake end numbers whether it needs them or not, as the Python builder counts
					FRange Rg{ Ta, Tb, i != 0, j != N - 1 };
					Pieces.Add(Rg);
				}
				i = j + 1;
			}
			if (Pieces.Num() == 0)
			{
				Stats.Dropped[Cls]++; Stats.DroppedKm[Cls] += L / 1000.0; Stats.RoadsDropped++;
				continue;
			}
			bCut = true;
			Stats.RoadsCut++;
		}
		for (const FRange& Rg : Pieces)
		{
			FHtsBuiltRoad Piece;
			if (!bCut && Rg.Ta == 0.0 && Rg.Tb == L)
			{
				Piece = R;
			}
			else
			{
				Piece = R;
				Piece.Pts.Reset();
				auto At = [&](double Tt) { return FVector3d(NpInterp(Tt, D.GetData(), Px.GetData(), Np), NpInterp(Tt, D.GetData(), Py.GetData(), Np), 0.0); };
				TArray<double> Pz;
				Pz.SetNumUninitialized(Np);
				for (int32 k = 0; k < Np; ++k) Pz[k] = R.Pts[k].Z;
				auto Add = [&](const FVector3d& V) { Piece.Pts.Add(FVector3d(RoundPy(V.X, 2), RoundPy(V.Y, 2), RoundPy(V.Z, 2))); };
				FVector3d First = At(Rg.Ta); First.Z = NpInterp(Rg.Ta, D.GetData(), Pz.GetData(), Np);
				Add(First);
				for (int32 m = 0; m < Np; ++m)
				{
					if (D[m] > Rg.Ta + 0.01 && D[m] < Rg.Tb - 0.01) Piece.Pts.Add(R.Pts[m]);          // the points of the road are already rounded
				}
				FVector3d Last = At(Rg.Tb); Last.Z = NpInterp(Rg.Tb, D.GetData(), Pz.GetData(), Np);
				Add(Last);
				// the cut ends get fake nodes: (-1e6 - n, 0)
				if (Rg.bKa) { Piece.KeyA[0] = -(1000000LL + Fake) * 10000000LL; Piece.KeyA[1] = 0; }
				if (Rg.bKb) { Piece.KeyB[0] = -(1000000LL + Fake + 1) * 10000000LL; Piece.KeyB[1] = 0; }
				Piece.RealM = RoundPy(R.RealM * (Rg.Tb - Rg.Ta) / FMath::Max(L, 1.0e-6), 1);
				if (bTags && R.Way != 0 && Rg.Ta > 0.0)
				{
					// the piece starts Ta along the smoothed line: its offset is the real distance along the original line to the point nearest to that spot (the share of the length decides between equally near points of a winding line)
					const FMerged& M = Merged[RoadMerged[Rid]];
					const FVector2d P(Piece.Pts[0].X, Piece.Pts[0].Y);
					const double Estimate = R.RealM * (Rg.Ta / FMath::Max(L, 1.0e-6));
					double Cum = 0.0, BestDist = 1.0e30, BestS = Estimate;
					TArray<TPair<double, double>> Near;                     // (distance, real metres along the line) of the nearest point of each stretch
					FVector2d Prev = Geo.LatLonToGame(M.Lat[0], M.Lon[0]);
					for (int32 k = 1; k < M.Lat.Num(); ++k)
					{
						const FVector2d Cur = Geo.LatLonToGame(M.Lat[k], M.Lon[k]);
						const FVector2d Ab = Cur - Prev;
						const double Len2 = Ab.X * Ab.X + Ab.Y * Ab.Y;
						const double F = Len2 > 0.0 ? FMath::Clamp(((P.X - Prev.X) * Ab.X + (P.Y - Prev.Y) * Ab.Y) / Len2, 0.0, 1.0) : 0.0;
						const FVector2d Qp(Prev.X + Ab.X * F, Prev.Y + Ab.Y * F);
						const double Dist = std::hypot(P.X - Qp.X, P.Y - Qp.Y);
						const double StepReal = std::sqrt(Len2) * Geo.HScale;
						Near.Emplace(Dist, Cum + StepReal * F);
						BestDist = FMath::Min(BestDist, Dist);
						Cum += StepReal; Prev = Cur;
					}
					double BestGap = 1.0e30;
					for (const TPair<double, double>& N2 : Near)
					{
						if (N2.Key > BestDist + 2.0) continue;
						const double Gap = std::fabs(N2.Value - Estimate);
						if (Gap < BestGap) { BestGap = Gap; BestS = N2.Value; }
					}
					Piece.WayOff = R.WayOff + R.WayDir * BestS;
				}
				Fake += 2;
			}
			Roads.Add(MoveTemp(Piece));
			Stats.KeptKm[Cls] += (Rg.Tb - Rg.Ta) / 1000.0;
			Stats.Kept[Cls]++;
			// paint the corridor of the road on the points of the stretch
			TArray<FVector2d> Sel;
			for (int32 k = 0; k < N; ++k) { if (T[k] >= Rg.Ta - 1.0e-6 && T[k] <= Rg.Tb + 1.0e-6) Sel.Add(Q[k]); }
			const FHtsRoadClass& Spec = FHtsRoadClasses::Get(Cls);
			Occ.Paint(Sel, R.Width * 0.5 + Spec.Shoulder + GapM[Cls], Rid);
		}
	}
	Stats.RoadsKept = Roads.Num();
	Stats.SecondsOverlap = FPlatformTime::Seconds() - TOverlap;
	for (const FHtsBuiltRoad& R : Roads)
	{
		Stats.WithWay += R.Way != 0; Stats.WithSpeed += R.MaxSpeed != 0; Stats.WithOneWay += R.OneWayDir != 0; Stats.WithAccess += R.Access != 0; Stats.WithWeight += R.MaxWeight != 0.0; Stats.WithHeight += R.MaxHeight != 0.0;
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("road build: overlap removal kept %lld roads (%lld cut), dropped %lld (%.1f s)"), Stats.RoadsKept, Stats.RoadsCut, Stats.RoadsDropped, Stats.SecondsOverlap);

	// ---- write
	const double TWrite = FPlatformTime::Seconds();
	if (Options.bWrite)
	{
		if (Options.OutFolder.IsEmpty()) { OutError = TEXT("no output folder"); return false; }
		IFileManager::Get().MakeDirectory(*Options.OutFolder, true);
		if (!HtsRoadBuildIo::WriteDropped(Options.OutFolder / TEXT("kumaon_roads_dropped.json"), Dropped, OutError)) return false;
		if (!HtsRoadBuildIo::WriteRawNetwork(Options.OutFolder / TEXT("kumaon_roads_raw.json"), Roads, bTags, StepM, OutError)) return false;
	}
	Stats.SecondsWrite = FPlatformTime::Seconds() - TWrite;
	Stats.SecondsTotal = FPlatformTime::Seconds() - T0;
	if (Options.bWrite) FFileHelper::SaveStringToFile(Stats.ToString() + TEXT("\n"), *(Options.OutFolder / TEXT("road_build_stats.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	UE_LOG(LogHtsWorldGen, Log, TEXT("road build: %lld roads written (%.1f s in all)"), Stats.RoadsKept, Stats.SecondsTotal);
	return true;
}
