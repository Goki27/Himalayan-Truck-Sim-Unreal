#include "HtsRoadBuild.h"

#include "HtsRoadBuildMath.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include <cmath>

using namespace HtsRoadBuildMath;

namespace HtsRoadBuildSelfTestImpl
{
#include "HtsRoadBuildSelfTestData.inl"

	struct FTester
	{
		FString Report;
		int32 Checks = 0, Failures = 0;
		void Check(bool bOk, const FString& What)
		{
			++Checks;
			if (!bOk) { ++Failures; Report += TEXT("FAIL ") + What + TEXT("\n"); }
		}
		void Near(double A, double B, double Tol, const FString& What)
		{
			++Checks;
			if (!(std::fabs(A - B) <= Tol)) { ++Failures; Report += FString::Printf(TEXT("FAIL %s: %.15g vs %.15g\n"), *What, A, B); }
		}
	};

	template <int32 N> TArray<double> ToArray(const double (&A)[N]) { TArray<double> R; R.Append(A, N); return R; }

	template <int32 N> TArray<FVector2d> ToPoints(const double (&A)[N]) { TArray<FVector2d> R; for (int32 i = 0; i + 1 < N; i += 2) R.Add(FVector2d(A[i], A[i + 1])); return R; }

	void ComparePoints(FTester& T, const TArray<FVector2d>& Got, const TArray<FVector2d>& Want, double Tol, const TCHAR* Name)
	{
		T.Check(Got.Num() == Want.Num(), FString::Printf(TEXT("%s: %d points, expected %d"), Name, Got.Num(), Want.Num()));
		if (Got.Num() != Want.Num()) return;
		double Max = 0.0;
		for (int32 i = 0; i < Got.Num(); ++i) Max = FMath::Max(Max, FMath::Max(std::fabs(Got[i].X - Want[i].X), std::fabs(Got[i].Y - Want[i].Y)));
		T.Check(Max <= Tol, FString::Printf(TEXT("%s: largest difference %.3g"), Name, Max));
	}

	void CompareValues(FTester& T, const TArray<double>& Got, const double* Want, int32 WantNum, double Tol, const TCHAR* Name)
	{
		T.Check(Got.Num() == WantNum, FString::Printf(TEXT("%s: %d values, expected %d"), Name, Got.Num(), WantNum));
		if (Got.Num() != WantNum) return;
		double Max = 0.0;
		for (int32 i = 0; i < Got.Num(); ++i) Max = FMath::Max(Max, std::fabs(Got[i] - Want[i]));
		T.Check(Max <= Tol, FString::Printf(TEXT("%s: largest difference %.3g"), Name, Max));
	}

#define COMPARE(Name, Expect, Tol) CompareValues(T, Name, Expect, UE_ARRAY_COUNT(Expect), Tol, TEXT(#Expect))

	void TestMath(FTester& T)
	{
		// np.interp
		{
			TArray<double> Got;
			for (double X : kInterpXs) Got.Add(NpInterp(X, kInterpXp, kInterpFp, UE_ARRAY_COUNT(kInterpXp)));
			COMPARE(Got, kInterpExpect, 0.0);
		}
		// np.linspace
		{
			TArray<double> L;
			NpLinspace(10.0, 5, L); COMPARE(L, kLin1, 0.0);
			NpLinspace(7.3, 4, L); COMPARE(L, kLin2, 0.0);
			NpLinspace(123.456789, 37, L); COMPARE(L, kLin3, 0.0);
			NpLinspace(0.0, 2, L); COMPARE(L, kLin4, 0.0);
		}
		// np.sum, np.mean of nine values
		T.Check(NpSum(kSumData, UE_ARRAY_COUNT(kSumData)) == kSumExpect, TEXT("NpSum of 137 values equals numpy bit for bit"));
		T.Check(NpSum(kMean9Data, 9) / 9.0 == kMean9Expect, TEXT("mean of nine values equals numpy bit for bit"));
		// round
		for (int32 i = 0; i < UE_ARRAY_COUNT(kRoundIn); ++i)
		{
			T.Check(RoundPy(kRoundIn[i], 2) == kRound2[i] && std::signbit(RoundPy(kRoundIn[i], 2)) == std::signbit(kRound2[i]), FString::Printf(TEXT("round(%.17g, 2) = %.17g, expected %.17g"), kRoundIn[i], RoundPy(kRoundIn[i], 2), kRound2[i]));
			T.Check(RoundPy(kRoundIn[i], 1) == kRound1[i] && std::signbit(RoundPy(kRoundIn[i], 1)) == std::signbit(kRound1[i]), FString::Printf(TEXT("round(%.17g, 1) = %.17g, expected %.17g"), kRoundIn[i], RoundPy(kRoundIn[i], 1), kRound1[i]));
		}
		// np.pad(mode='reflect', reflect_type='odd'): a pad longer than the line reflects again
		{
			TArray<double> P;
			PadReflectOdd(kPad1In, UE_ARRAY_COUNT(kPad1In), kPad1K, P); COMPARE(P, kPad1Expect, 1.0e-12);
			PadReflectOdd(kPad2In, UE_ARRAY_COUNT(kPad2In), kPad2K, P); COMPARE(P, kPad2Expect, 1.0e-12);
			PadReflectOdd(kPad3In, UE_ARRAY_COUNT(kPad3In), kPad3K, P); COMPARE(P, kPad3Expect, 1.0e-12);
			PadReflectOdd(kPad4In, UE_ARRAY_COUNT(kPad4In), kPad4K, P); COMPARE(P, kPad4Expect, 1.0e-12);
		}
		// the line operations
		{
			const TArray<FVector2d> Poly = ToPoints(kPolyIn);
			TArray<FVector2d> Dp;
			DouglasPeucker(Poly, 4.0, Dp);
			ComparePoints(T, Dp, ToPoints(kDpExpect), 0.0, TEXT("douglas_peucker"));
			TArray<FVector2d> Ch = Dp;
			Chaikin(Ch, 2);
			ComparePoints(T, Ch, ToPoints(kChaikinExpect), 1.0e-12, TEXT("chaikin"));
			TArray<FVector2d> Rs;
			TArray<double> Rt;
			Resample(Ch, 5.0, Rs, Rt);
			ComparePoints(T, Rs, ToPoints(kResampleExpect), 1.0e-9, TEXT("resample"));
			COMPARE(Rt, kResampleT, 1.0e-9);
			TArray<FVector2d> Sm;
			SmoothLine(Ch, 6.0, 2.0, Sm); ComparePoints(T, Sm, ToPoints(kSmooth6Expect), 1.0e-9, TEXT("smooth_line sigma 6"));
			SmoothLine(Ch, 3.0, 2.0, Sm); ComparePoints(T, Sm, ToPoints(kSmooth3Expect), 1.0e-9, TEXT("smooth_line sigma 3"));
			SmoothLine(ToPoints(kShortIn), 6.0, 2.0, Sm); ComparePoints(T, Sm, ToPoints(kShortSmoothExpect), 1.0e-9, TEXT("smooth_line of a short road"));
		}
		// the vertical profile
		{
			TArray<double> Z;
			FitProfile(ToArray(kProfileIn), 5.0, 0.1, kProfileZa, kProfileZb, Z); COMPARE(Z, kProfileExpect, 1.0e-9);
			FitProfile(ToArray(kProfileShortIn), 5.0, 0.12, kProfileShortIn[0], kProfileShortIn[UE_ARRAY_COUNT(kProfileShortIn) - 1], Z); COMPARE(Z, kProfileShortExpect, 1.0e-9);
		}
		// the terrain
		{
			TArray<float> Data;
			for (double V : kTerrainZ) Data.Add(static_cast<float>(V));
			FTerrain Terr;
			Terr.SetData(MoveTemp(Data), 7, -6.0, 2.0);
			TArray<double> Got;
			for (int32 i = 0; i < UE_ARRAY_COUNT(kTerrainX); ++i) Got.Add(Terr.Sample(kTerrainX[i], kTerrainY[i]));
			COMPARE(Got, kTerrainExpect, 1.0e-9);
			T.Near(JunctionHeight(Terr, 0.7, -1.3), kJunctionExpect, 1.0e-9, TEXT("junction height"));
		}
	}

	void TestParsers(FTester& T)
	{
		T.Check(HtsRoadBuild::ParseMaxSpeed(TEXT("50")) == 50, TEXT("maxspeed 50"));
		T.Check(HtsRoadBuild::ParseMaxSpeed(TEXT("50 mph")) == 80, TEXT("maxspeed 50 mph = 80"));
		T.Check(HtsRoadBuild::ParseMaxSpeed(TEXT("40;90")) == 40, TEXT("maxspeed 40;90 = the smaller"));
		T.Check(HtsRoadBuild::ParseMaxSpeed(TEXT("none")) == 0 && HtsRoadBuild::ParseMaxSpeed(TEXT("signals")) == 0 && HtsRoadBuild::ParseMaxSpeed(TEXT("IN:urban")) == 0 && HtsRoadBuild::ParseMaxSpeed(TEXT("")) == 0, TEXT("maxspeed none / signals / IN:urban / empty = 0"));
		T.Check(HtsRoadBuild::ParseMaxSpeed(TEXT("30 km/h")) == 30, TEXT("maxspeed 30 km/h"));
		T.Near(HtsRoadBuild::ParseMaxWeight(TEXT("7.5")), 7.5, 1.0e-9, TEXT("maxweight 7.5"));
		T.Near(HtsRoadBuild::ParseMaxWeight(TEXT("7.5 t")), 7.5, 1.0e-9, TEXT("maxweight 7.5 t"));
		T.Near(HtsRoadBuild::ParseMaxWeight(TEXT("7500 kg")), 7.5, 1.0e-9, TEXT("maxweight 7500 kg"));
		T.Near(HtsRoadBuild::ParseMaxWeight(TEXT("7500")), 7.5, 1.0e-9, TEXT("maxweight 7500 = kilograms"));
		T.Near(HtsRoadBuild::ParseMaxWeight(TEXT("none")), 0.0, 1.0e-9, TEXT("maxweight none"));
		T.Near(HtsRoadBuild::ParseMaxHeight(TEXT("4.2")), 4.2, 1.0e-9, TEXT("maxheight 4.2"));
		T.Near(HtsRoadBuild::ParseMaxHeight(TEXT("4,5 m")), 4.5, 1.0e-9, TEXT("maxheight 4,5 m"));
		T.Near(HtsRoadBuild::ParseMaxHeight(TEXT("13'6\"")), 13 * 0.3048 + 6 * 0.0254, 1.0e-9, TEXT("maxheight 13'6\""));
		T.Near(HtsRoadBuild::ParseMaxHeight(TEXT("default")), 0.0, 1.0e-9, TEXT("maxheight default"));
	}

	/** Writes a .npy file of a small float32 grid (version 1.0, C order). */
	bool WriteNpy(const FString& File, int32 N, TFunctionRef<float(int32 Row, int32 Col)> Value)
	{
		FString Dict = FString::Printf(TEXT("{'descr': '<f4', 'fortran_order': False, 'shape': (%d, %d), }"), N, N);
		while ((10 + Dict.Len() + 1) % 64 != 0) Dict.AppendChar(' ');
		Dict.AppendChar('\n');
		TArray<uint8> B;
		const uint8 Magic[8] = { 0x93, 'N', 'U', 'M', 'P', 'Y', 1, 0 };
		B.Append(Magic, 8);
		B.Add(static_cast<uint8>(Dict.Len() & 255)); B.Add(static_cast<uint8>(Dict.Len() >> 8));
		for (int32 i = 0; i < Dict.Len(); ++i) B.Add(static_cast<uint8>(Dict[i]));
		for (int32 r = 0; r < N; ++r)
		{
			for (int32 c = 0; c < N; ++c)
			{
				const float V = Value(r, c);
				const uint8* P = reinterpret_cast<const uint8*>(&V);
				B.Append(P, 4);
			}
		}
		return FFileHelper::SaveArrayToFile(B, *File);
	}

	struct FWayText
	{
		int64 Id;
		FString Highway;
		TArray<TPair<FString, FString>> Tags;
		TArray<FVector2d> LatLon;
	};

	FString WaysJson(const TArray<FWayText>& Ways)
	{
		FString S = TEXT("{\"version\": 0.6, \"elements\": [\n");
		for (int32 i = 0; i < Ways.Num(); ++i)
		{
			const FWayText& W = Ways[i];
			S += FString::Printf(TEXT("%s{\"type\": \"way\", \"id\": %lld, \"tags\": {\"highway\": \"%s\""), i ? TEXT(",\n") : TEXT(""), W.Id, *W.Highway);
			for (const TPair<FString, FString>& T : W.Tags) S += FString::Printf(TEXT(", \"%s\": \"%s\""), *T.Key, *T.Value.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")));
			S += TEXT("}, \"geometry\": [");
			for (int32 k = 0; k < W.LatLon.Num(); ++k) S += FString::Printf(TEXT("%s{\"lat\": %.7f, \"lon\": %.7f}"), k ? TEXT(", ") : TEXT(""), W.LatLon[k].X, W.LatLon[k].Y);
			S += TEXT("]}");
		}
		S += TEXT("\n]}\n");
		return S;
	}

	FWayText MakeWay(int64 Id, const TCHAR* Highway, double Lat, std::initializer_list<double> Lons, std::initializer_list<TPair<FString, FString>> Tags = {})
	{
		FWayText W;
		W.Id = Id; W.Highway = Highway;
		for (const TPair<FString, FString>& T : Tags) W.Tags.Add(T);
		for (double Lon : Lons) W.LatLon.Add(FVector2d(Lat, Lon));
		return W;
	}

	const FHtsBuiltRoad* FindRoad(const TArray<FHtsBuiltRoad>& Roads, int64 Way)
	{
		for (const FHtsBuiltRoad& R : Roads) { if (R.Way == Way) return &R; }
		return nullptr;
	}

	void TestBuild(FTester& T, const FString& Work)
	{
		IFileManager::Get().MakeDirectory(*Work, true);
		FHtsGeoRef Geo;
		Geo.Lat0 = 30.0; Geo.Lon0 = 80.0; Geo.LandscapeVerts = 129; Geo.Update();      // a landscape of 256 m game, 4864 m real
		const FString Terrain = Work / TEXT("terrain.npy");
		T.Check(WriteNpy(Terrain, 129, [](int32 Row, int32 Col) { return 100.0f + 0.02f * Col + 0.01f * Row; }), TEXT("the test terrain is written"));

		TArray<FWayText> Ways;
		// 1: a chain of three ways of one road, the middle one first: the way before it is stored against its course, so the line starts with a piece run backwards
		Ways.Add(MakeWay(13, TEXT("tertiary"), 29.982, { 79.998, 80.000 }, { { TEXT("maxspeed"), TEXT("50") } }));
		Ways.Add(MakeWay(11, TEXT("tertiary"), 29.982, { 79.998, 79.996 }, { { TEXT("maxspeed"), TEXT("50") } }));
		Ways.Add(MakeWay(12, TEXT("tertiary"), 29.982, { 80.004, 80.002, 80.000 }, { { TEXT("maxspeed"), TEXT("50") } }));
		// 2: two ways that differ in their posted speed
		Ways.Add(MakeWay(21, TEXT("tertiary"), 29.986, { 79.996, 79.998, 80.000 }, { { TEXT("maxspeed"), TEXT("50") } }));
		Ways.Add(MakeWay(22, TEXT("tertiary"), 29.986, { 80.000, 80.002, 80.004 }, { { TEXT("maxspeed"), TEXT("30") } }));
		// 3: one-way streets that flow the same way along the joint (the second is stored the other way round and tagged -1)
		Ways.Add(MakeWay(31, TEXT("residential"), 29.990, { 79.996, 79.998, 80.000 }, { { TEXT("oneway"), TEXT("yes") } }));
		Ways.Add(MakeWay(33, TEXT("residential"), 29.990, { 80.004, 80.002, 80.000 }, { { TEXT("oneway"), TEXT("-1") } }));
		// 4: two one-way streets that run head on into the same node
		Ways.Add(MakeWay(41, TEXT("residential"), 29.994, { 79.996, 79.998, 80.000 }, { { TEXT("oneway"), TEXT("yes") } }));
		Ways.Add(MakeWay(42, TEXT("residential"), 29.994, { 80.004, 80.002, 80.000 }, { { TEXT("oneway"), TEXT("yes") } }));
		// 5: the two carriageways of a one-way trunk road: the one against the main direction is dropped, the other stands for both
		Ways.Add(MakeWay(51, TEXT("trunk"), 29.998, { 79.996, 79.998, 80.000, 80.002 }, { { TEXT("oneway"), TEXT("yes") } }));
		Ways.Add(MakeWay(52, TEXT("trunk"), 29.998, { 80.002, 80.000, 79.998, 79.996 }, { { TEXT("oneway"), TEXT("yes") } }));
		// 6: a roundabout without a oneway tag
		{
			FWayText W = MakeWay(61, TEXT("residential"), 30.002, {}, { { TEXT("junction"), TEXT("roundabout") } });
			W.LatLon = { FVector2d(30.002, 79.998), FVector2d(30.002, 80.000), FVector2d(30.006, 80.000), FVector2d(30.006, 79.998), FVector2d(30.002, 79.998) };
			Ways.Add(W);
		}
		// 7: access and limits
		Ways.Add(MakeWay(71, TEXT("service"), 30.010, { 79.996, 79.998, 80.000 }, { { TEXT("access"), TEXT("private") }, { TEXT("hgv"), TEXT("no") }, { TEXT("maxweight"), TEXT("7.5") }, { TEXT("maxheight"), TEXT("13'6\"") }, { TEXT("maxspeed"), TEXT("50 mph") } }));
		Ways.Add(MakeWay(72, TEXT("residential"), 30.013, { 79.996, 79.998, 80.000 }, { { TEXT("access"), TEXT("destination") } }));
		Ways.Add(MakeWay(81, TEXT("residential"), 30.016, { 79.996, 79.998, 80.000 }, { { TEXT("maxspeed"), TEXT("40;90") } }));
		Ways.Add(MakeWay(82, TEXT("residential"), 30.019, { 79.996, 79.998, 80.000 }, { { TEXT("maxspeed"), TEXT("none") } }));
		// 9: a short road lying inside the corridor of a longer one: dropped by the overlap removal
		Ways.Add(MakeWay(91, TEXT("residential"), 29.979, { 79.996, 79.998, 80.000, 80.002, 80.004 }));
		Ways.Add(MakeWay(92, TEXT("residential"), 29.97902, { 79.994, 79.996, 79.998, 80.000, 80.002, 80.004, 80.006 }));
		// not a road of ours: a footway, and a way outside the landscape
		Ways.Add(MakeWay(99, TEXT("footway"), 30.000, { 79.996, 79.998 }));
		Ways.Add(MakeWay(98, TEXT("tertiary"), 31.500, { 79.996, 79.998 }));
		const FString RoadsFile = Work / TEXT("roads.json");
		T.Check(FFileHelper::SaveStringToFile(WaysJson(Ways), *RoadsFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM), TEXT("the test roads are written"));

		// with tags
		{
			FHtsRoadBuildOptions O;
			O.RoadsFile = RoadsFile; O.TerrainFile = Terrain; O.OutFolder = Work / TEXT("tags");
			FHtsRoadBuilder B;
			FString Err;
			T.Check(B.Run(Geo, O, Err), FString::Printf(TEXT("the build with tags runs: %s"), *Err));
			T.Check(B.Stats.WaysKept == 17, FString::Printf(TEXT("17 ways kept (footway and outside way left out, one carriageway dropped later), got %lld"), B.Stats.WaysKept));
			T.Check(B.Stats.WaysDualDropped == 1, TEXT("one carriageway of the trunk road dropped"));
			T.Check(B.Roads.Num() == 13 && B.Stats.RoadsDropped == 1, FString::Printf(TEXT("13 roads kept and one dropped by the overlap removal, got %d kept and %lld dropped"), B.Roads.Num(), B.Stats.RoadsDropped));
			const double Real = 0.002 * Geo.MetresPerDegLon;                           // real metres of one 0.002 degree step east
			if (const FHtsBuiltRoad* R = FindRoad(B.Roads, 11))
			{
				T.Check(R->WayDir == -1, TEXT("the chain starts with a piece run backwards: way direction -1"));
				T.Near(R->WayOff, Real, 0.01, TEXT("... and the offset of its first point is the length of that way"));
				T.Near(R->RealM, 4.0 * Real, 0.11, TEXT("the chain of three ways is one road of 8 steps"));
				T.Check(R->MaxSpeed == 50 && R->OneWayDir == 0, TEXT("speed 50, two-way"));
			}
			else T.Check(false, TEXT("the chain has a road with way 11"));
			T.Check(FindRoad(B.Roads, 13) == nullptr && FindRoad(B.Roads, 12) == nullptr, TEXT("the other two ways of the chain are no roads of their own"));
			const FHtsBuiltRoad* R21 = FindRoad(B.Roads, 21);
			const FHtsBuiltRoad* R22 = FindRoad(B.Roads, 22);
			T.Check(R21 && R22 && R21->MaxSpeed == 50 && R22->MaxSpeed == 30, TEXT("roads of different posted speed stay apart"));
			if (const FHtsBuiltRoad* R = FindRoad(B.Roads, 31))
			{
				T.Check(R->OneWayDir == 1 && R->WayDir == 1, TEXT("one-way streets that agree along the joint are one road, flowing along its points"));
				T.Near(R->RealM, 4.0 * Real, 0.11, TEXT("... of four steps"));
			}
			else T.Check(false, TEXT("a road with way 31"));
			T.Check(FindRoad(B.Roads, 33) == nullptr, TEXT("way 33 joined way 31"));
			const FHtsBuiltRoad* R41 = FindRoad(B.Roads, 41);
			const FHtsBuiltRoad* R42 = FindRoad(B.Roads, 42);
			T.Check(R41 && R42 && R41->OneWayDir == 1 && R42->OneWayDir == 1, TEXT("one-way streets that meet head on stay apart"));
			if (const FHtsBuiltRoad* R = FindRoad(B.Roads, 51))
			{
				T.Check(R->bDual && R->OneWayDir == 0 && std::fabs(R->Width - 14.0) < 1.0e-9, TEXT("the dual carriageway is one road, twice as wide, two-way"));
			}
			else T.Check(false, TEXT("a road with way 51"));
			T.Check(FindRoad(B.Roads, 52) == nullptr, TEXT("the carriageway against the main direction is gone"));
			if (const FHtsBuiltRoad* R = FindRoad(B.Roads, 61)) T.Check(R->bRoundabout && R->OneWayDir == 1, TEXT("a roundabout flows along its points"));
			else T.Check(false, TEXT("a road with way 61"));
			if (const FHtsBuiltRoad* R = FindRoad(B.Roads, 71))
			{
				T.Check(R->Access == 3, FString::Printf(TEXT("private service road closed to goods vehicles: access bits 3, got %d"), R->Access));
				T.Near(R->MaxWeight, 7.5, 1.0e-9, TEXT("weight limit 7.5 t"));
				T.Near(R->MaxHeight, 13 * 0.3048 + 6 * 0.0254, 0.006, TEXT("height limit 13'6\""));
				T.Check(R->MaxSpeed == 80, TEXT("50 mph is 80 km/h"));
			}
			else T.Check(false, TEXT("a road with way 71"));
			if (const FHtsBuiltRoad* R = FindRoad(B.Roads, 72)) T.Check(R->Access == 4, FString::Printf(TEXT("access destination: bit 4, got %d"), R->Access));
			else T.Check(false, TEXT("a road with way 72"));
			const FHtsBuiltRoad* R81 = FindRoad(B.Roads, 81);
			const FHtsBuiltRoad* R82 = FindRoad(B.Roads, 82);
			T.Check(R81 && R82 && R81->MaxSpeed == 40 && R82->MaxSpeed == 0, TEXT("maxspeed 40;90 is 40, none is 0"));
			T.Check((FindRoad(B.Roads, 92) != nullptr) && (FindRoad(B.Roads, 91) == nullptr), TEXT("the longer of two roads on top of each other stays"));
			for (const FHtsBuiltRoad& R : B.Roads)
			{
				T.Check(R.Pts.Num() >= 2 && R.Pts[0].Z > 99.0 && R.Pts[0].Z < 110.0, TEXT("every road is draped on the terrain"));
			}
			// the tags against the ways of the file
			HtsRoadBuild::FCompareResult C;
			T.Check(HtsRoadBuild::CheckTags(O.OutFolder / TEXT("kumaon_roads_raw.json"), RoadsFile, Geo, C, Err), FString::Printf(TEXT("the tag check runs: %s"), *Err));
			T.Check(C.TagsChecked == 13 && C.TagMismatches == 0, FString::Printf(TEXT("the tags of the 13 roads agree with their ways (checked %lld, mismatches %lld) %s"), C.TagsChecked, C.TagMismatches, C.Examples.Num() ? *C.Examples[0] : TEXT("")));
			// the written file and the one read back are the same network
			HtsRoadBuild::FCompareResult Same;
			T.Check(HtsRoadBuild::CompareNetworks(O.OutFolder / TEXT("kumaon_roads_raw.json"), O.OutFolder / TEXT("kumaon_roads_raw.json"), Same, Err) && Same.IsSame(0.0) && Same.Matched == 13 && Same.DroppedReference == 1, TEXT("a network equals itself"));
		}
		// without tags: the Python result
		{
			FHtsRoadBuildOptions O;
			O.RoadsFile = RoadsFile; O.TerrainFile = Terrain; O.OutFolder = Work / TEXT("notags"); O.bTags = false;
			FHtsRoadBuilder B;
			FString Err;
			T.Check(B.Run(Geo, O, Err), FString::Printf(TEXT("the build without tags runs: %s"), *Err));
			T.Check(B.Roads.Num() == 11, FString::Printf(TEXT("11 roads without tags (speed and flow do not keep ways apart), got %d"), B.Roads.Num()));
			bool bAnyTag = false;
			for (const FHtsBuiltRoad& R : B.Roads) bAnyTag = bAnyTag || R.Way != 0 || R.MaxSpeed != 0 || R.OneWayDir != 0 || R.Access != 0;
			T.Check(!bAnyTag, TEXT("no tags in the roads"));
			FString Text;
			FFileHelper::LoadFileToString(Text, *(O.OutFolder / TEXT("kumaon_roads_raw.json")));
			T.Check(!Text.Contains(TEXT("\"way\"")) && !Text.Contains(TEXT("maxspeed")) && !Text.Contains(TEXT("oneway_dir")), TEXT("no tag keys in the file"));
		}
	}
}

bool HtsRoadBuild::RunSelfTest(const FString& WorkFolder, FString& OutReport)
{
	HtsRoadBuildSelfTestImpl::FTester T;
	HtsRoadBuildSelfTestImpl::TestMath(T);
	HtsRoadBuildSelfTestImpl::TestParsers(T);
	HtsRoadBuildSelfTestImpl::TestBuild(T, WorkFolder);
	OutReport = T.Report + FString::Printf(TEXT("%d checks, %d failed"), T.Checks, T.Failures);
	return T.Failures == 0;
}
