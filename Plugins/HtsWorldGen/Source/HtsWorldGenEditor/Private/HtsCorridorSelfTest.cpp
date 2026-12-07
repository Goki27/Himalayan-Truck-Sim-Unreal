#include "HtsAcceptance.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionMin.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "HtsRoadClasses.h"
#include "HtsCorridor.h"
#include "HtsCorridorLevel.h"
#include "HtsCorridorMaterial.h"
#include "HtsCorridorOsm.h"
#include "HtsCorridorRoads.h"
#include "HtsCorridorTiles.h"
#include "HtsCorridorWater.h"
#include "HtsBridgeParams.h"
#include "HtsBridgeAssembler.h"
#include "HtsBridgeGlue.h"
#include "HtsAlbedo.h"
#include "HtsTreeCover.h"
#include "HtsCorridorTrees.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshAttributes.h"
#include "MeshDescription.h"
#include "HtsCellImport.h"
#include "HtsHeightField.h"
#include "HtsMeshCells.h"
#include "HtsGeodesy.h"
#include "HtsGeoRef.h"
#include "HtsRoadWidth.h"
#include "HtsTerrainGen.h"
#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenCore.h"
#include "HAL/FileManager.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

/**
 * -Task=CorridorSelfTest : the cores of the real-scale corridor (projection, geodesic distance, width records) against published values and against each other. Exit 0 when all pass, 5 when not.
 * The reference values: T. Vincenty, Survey Review 23 (176), 1975, and the Geoscience Australia GDA technical manual example "Flinders Peak to Buninyong" (distance 54,972.271 m,
 * azimuth 306 52 05.37; Flinders Peak in MGA zone 55: E 273,741.297, N 5,796,489.777).
 */
namespace HtsCorridorTests
{
	struct FChecks
	{
		int32 Run = 0, Failed = 0;
		TArray<FString> Lines;
		void Check(bool bOk, const FString& What)
		{
			++Run;
			if (!bOk) { ++Failed; Lines.Add(TEXT("FAIL ") + What); }
		}
		void Near(double Got, double Want, double Tol, const FString& What)
		{
			const bool bOk = FMath::IsFinite(Got) && FMath::Abs(Got - Want) <= Tol;
			Check(bOk, FString::Printf(TEXT("%s: got %.9f want %.9f tol %.3g"), *What, Got, Want, Tol));
		}
	};

	double Dms(double D, double M, double S) { return (D < 0 ? -1.0 : 1.0) * (FMath::Abs(D) + M / 60.0 + S / 3600.0); }

	void Geodesy(FChecks& C)
	{
		using namespace HtsGeodesy;
		const FEllipsoid E;
		// published geodesic (GRS 80; WGS 84 differs in the flattening's 10th digit, far below the tolerance)
		const double FlatA = Dms(-37, 57, 3.72030), FlonA = Dms(144, 25, 29.52440);
		const double BlatB = Dms(-37, 39, 10.15610), BlonB = Dms(143, 55, 35.38390);
		double Az = 0.0;
		C.Near(GeodesicDistance(E, FlatA, FlonA, BlatB, BlonB, &Az), 54972.271, 0.002, TEXT("G1 Vincenty Flinders Peak - Buninyong distance"));
		C.Near(Az, Dms(306, 52, 5.37), 0.02 / 3600.0, TEXT("G1 Vincenty forward azimuth"));
		C.Near(GeodesicDistance(E, 29.6, 79.6, 29.6, 79.6), 0.0, 1e-9, TEXT("G1 same point distance 0"));

		// UTM zone 55 south, Flinders Peak
		const FTransverseMercator Z55 = Utm(55, false);
		const FVector2d F = Z55.Forward(FlatA, FlonA);
		C.Near(F.X, 273741.297, 0.005, TEXT("G2 UTM 55S easting of Flinders Peak"));
		C.Near(F.Y, 5796489.777, 0.005, TEXT("G2 UTM 55S northing of Flinders Peak"));

		// UTM 44N: the central meridian 81 E at the equator is (500000, 0); scale factor 0.9996 on the meridian
		const FTransverseMercator Z44 = Utm(44, true);
		const FVector2d O = Z44.Forward(0.0, 81.0);
		C.Near(O.X, 500000.0, 1e-6, TEXT("G3 UTM 44N false easting on the central meridian"));
		C.Near(O.Y, 0.0, 1e-6, TEXT("G3 UTM 44N equator northing"));
		C.Near(Z44.ScaleFactor(29.6, 81.0), 0.9996, 1e-12, TEXT("G3 UTM 44N scale on the central meridian"));

		// round trip, 3.5 degrees either side of the meridian, 0..60 N (the corridor needs 0.2 degrees)
		double WorstDeg = 0.0;
		for (int32 i = 0; i <= 12; ++i)
		{
			for (int32 j = -7; j <= 7; ++j)
			{
				const double La = 5.0 * i, Lo = 81.0 + 0.5 * j;
				const FVector2d P = Z44.Forward(La, Lo);
				const FVector2d Q = Z44.Inverse(P.X, P.Y);
				WorstDeg = FMath::Max(WorstDeg, FMath::Max(FMath::Abs(Q.X - La), FMath::Abs(Q.Y - Lo)));
			}
		}
		C.Near(WorstDeg, 0.0, 1e-10, TEXT("G4 forward / inverse round trip (degrees, 1e-10 = 0.01 mm)"));

		// the point scale factor against an independent measurement: grid length / geodesic length of 50 m lines (Almora is 1.34 deg west of the meridian)
		double WorstK = 0.0;
		for (double Lo : { 79.4, 79.66, 81.0, 83.5 })
		{
			for (double Az2 : { 0.0, 45.0, 90.0 })
			{
				const double La = 29.6, D = 50.0 / 111000.0;
				const double La2 = La + D * FMath::Cos(FMath::DegreesToRadians(Az2)), Lo2 = Lo + D * FMath::Sin(FMath::DegreesToRadians(Az2)) / FMath::Cos(FMath::DegreesToRadians(La));
				const double Grid = (Z44.Forward(La2, Lo2) - Z44.Forward(La, Lo)).Size();
				const double Geo = GeodesicDistance(E, La, Lo, La2, Lo2);
				const double K = Z44.ScaleFactor(0.5 * (La + La2), 0.5 * (Lo + Lo2));
				WorstK = FMath::Max(WorstK, FMath::Abs(Grid / Geo - K));
			}
		}
		C.Near(WorstK, 0.0, 2e-8, TEXT("G5 scale factor = grid / geodesic length of 50 m lines"));

		// a ground grid at the corridor: origin at the centre, true to the ground at the mean height
		const FTransverseMercator G = GroundGrid(29.55, 79.58, 1400.0);
		const FVector2d C0 = G.Forward(29.55, 79.58);
		C.Near(C0.X, 0.0, 1e-9, TEXT("G6 ground grid origin x"));
		C.Near(C0.Y, 0.0, 1e-9, TEXT("G6 ground grid origin y"));
		C.Near(CombinedFactor(G, 29.55, 79.58, 1400.0), 1.0, 1e-9, TEXT("G6 combined factor 1 at the centre at the mean height"));
		{
			// 25 km NE of the centre: a transverse Mercator grows as x^2 / 2R^2 off its meridian (x = 16.5 km east here: 3.4 ppm); the measured factor must follow that, not more
			const FVector2d P = G.Forward(29.75, 79.75);
			const double R = MeanRadius(G.E, 29.65);
			const double Want = P.X * P.X / (2.0 * R * R);
			C.Near(CombinedFactor(G, 29.75, 79.75, 1400.0) - 1.0, Want, 0.3e-6, TEXT("G6 combined factor off the meridian = x^2 / 2R^2"));
		}
		C.Check(FMath::Abs(CombinedFactor(Z44, 29.6, 79.66, 1640.0) - 1.0) > 4e-4, TEXT("G6 UTM 44N at Almora is 0.04 % off the ground (why the corridor uses its own grid)"));

		// break: a NaN in, a NaN out, no crash, no hang; antipodal points do not hang
		C.Check(!FMath::IsFinite(Z44.Forward(NAN, 79.0).X), TEXT("G7 NaN latitude gives a NaN, not a number"));
		const double Anti = GeodesicDistance(E, 0.0, 0.0, 0.5, 179.7);
		C.Check(Anti == -1.0 || (Anti > 1.9e7 && Anti < 2.01e7), TEXT("G7 nearly antipodal points: -1 or a plausible distance"));
	}

	void Widths(FChecks& C)
	{
		using namespace HtsRoadWidth;
		const FDateTime T(2024, 3, 5, 10, 0, 0);
		auto R = [&](std::initializer_list<TPair<FString, FString>> Kv) { TMap<FString, FString> M; for (const auto& P : Kv) M.Add(P.Key, P.Value); return Resolve(M, T); };

		{
			const FRecord X = R({ { TEXT("highway"), TEXT("tertiary") }, { TEXT("width"), TEXT("2.8") } });
			C.Check(X.Method == EMethod::Tagged && FMath::IsNearlyEqual(X.FinalM, 2.8) && X.SourceKey == TEXT("width"), TEXT("W1 a mapped 2.8 m road stays 2.8 m (no floor)"));
			C.Check(X.SourceTimestamp == T && X.Confidence == EConfidence::Medium, TEXT("W1 timestamp kept, confidence medium"));
		}
		struct FCase { const TCHAR* V; double M; const TCHAR* Unit; };
		const FCase Good[] = { { TEXT("3,5"), 3.5, TEXT("") }, { TEXT("4 m"), 4.0, TEXT("m") }, { TEXT("3.5m"), 3.5, TEXT("m") }, { TEXT("350 cm"), 3.5, TEXT("cm") }, { TEXT("12'"), 3.6576, TEXT("ft") },
			{ TEXT("12'6\""), 3.81, TEXT("ft+in") }, { TEXT("12 ft"), 3.6576, TEXT("ft") }, { TEXT("  3.5  m "), 3.5, TEXT("m") }, { TEXT("7"), 7.0, TEXT("") } };
		for (const FCase& G : Good)
		{
			double M = 0.0; FString U;
			const bool bOk = ParseLength(G.V, M, U);
			C.Check(bOk && FMath::Abs(M - G.M) < 1e-9 && U == G.Unit, FString::Printf(TEXT("W2 parse '%s' -> %.4f %s (got %d %.4f '%s')"), G.V, G.M, G.Unit, bOk, M, *U));
		}
		const TCHAR* Bad[] = { TEXT(""), TEXT("abc"), TEXT("3-4"), TEXT("3;4"), TEXT("-2"), TEXT("0"), TEXT("nan"), TEXT("inf"), TEXT("1e9"), TEXT("3..5"), TEXT("m"), TEXT("3 m m"), TEXT("approx 4") };
		for (const TCHAR* B : Bad)
		{
			double M = 0.0; FString U;
			C.Check(!ParseLength(B, M, U), FString::Printf(TEXT("W3 reject '%s'"), B));
		}
		{
			const FRecord X = R({ { TEXT("highway"), TEXT("tertiary") }, { TEXT("width"), TEXT("approx 4") } });
			C.Check(X.Method == EMethod::ClassEstimate && X.SourceValue == TEXT("approx 4") && X.Note.Contains(TEXT("width")), TEXT("W3 an unusable width tag is kept as source, the class estimate decides, a note says why"));
		}
		for (const TCHAR* Odd : { TEXT("0.5"), TEXT("40.1"), TEXT("120") })
		{
			const FRecord X = R({ { TEXT("highway"), TEXT("secondary") }, { TEXT("width"), Odd } });
			C.Check(X.Method == EMethod::ClassEstimate && X.Note.Contains(TEXT("implausible")), FString::Printf(TEXT("W3 implausible width %s falls through with a note"), Odd));
		}
		{
			const FRecord X = R({ { TEXT("highway"), TEXT("tertiary") } });
			C.Check(X.Method == EMethod::ClassEstimate && X.Confidence == EConfidence::Low && FMath::IsNearlyEqual(X.FinalM, 3.75) && X.Basis.Contains(TEXT("IRC")), TEXT("W4 tertiary without tags: estimate 3.75 m, low, IRC basis"));
			C.Check(X.SourceKey.IsEmpty() && X.SourceValue.IsEmpty(), TEXT("W4 an estimate has no source value"));
		}
		{
			const FRecord A = R({ { TEXT("highway"), TEXT("unclassified") }, { TEXT("lanes"), TEXT("2") } });
			C.Check(A.Method == EMethod::Lanes && FMath::IsNearlyEqual(A.FinalM, 7.0) && A.SourceKey == TEXT("lanes"), TEXT("W5 lanes=2 -> 7.0 m"));
			const FRecord B = R({ { TEXT("highway"), TEXT("trunk") }, { TEXT("lanes"), TEXT("1") } });
			C.Check(B.Method == EMethod::Lanes && FMath::IsNearlyEqual(B.FinalM, 3.75), TEXT("W5 lanes=1 -> 3.75 m, even on a trunk (no class floor)"));
			const FRecord D = R({ { TEXT("highway"), TEXT("primary") }, { TEXT("lanes"), TEXT("2;3") } });
			C.Check(D.Method == EMethod::ClassEstimate && D.Note.Contains(TEXT("lanes")), TEXT("W5 lanes=2;3 rejected, class decides"));
		}
		{
			const FRecord X = R({ { TEXT("highway"), TEXT("track") }, { TEXT("est_width"), TEXT("2.5") } });
			C.Check(X.Method == EMethod::TaggedEstimate && FMath::IsNearlyEqual(X.FinalM, 2.5) && X.Confidence == EConfidence::Low, TEXT("W6 est_width 2.5 used, low"));
		}
		{
			const FRecord X = R({ { TEXT("highway"), TEXT("primary") }, { TEXT("width"), TEXT("5") }, { TEXT("lanes"), TEXT("2") }, { TEXT("est_width"), TEXT("9") } });
			C.Check(X.Method == EMethod::Tagged && FMath::IsNearlyEqual(X.FinalM, 5.0), TEXT("W7 width wins over est_width and lanes"));
		}
		{
			const FRecord X = R({ { TEXT("highway"), TEXT("footway") } });
			C.Check(X.FinalM == 0.0 && X.Note.Contains(TEXT("not a road")), TEXT("W8 a footway gets no carriageway"));
			double M1 = 0, M2 = 0; FString B1, B2;
			C.Check(ClassEstimate(TEXT("primary_link"), M1, B1) && ClassEstimate(TEXT("primary"), M2, B2) && M1 == M2, TEXT("W8 a _link has its parent's estimate"));
		}
		{
			// break: every class estimate is a real carriageway, under the old floors where the standard says so (no hidden floor)
			const TCHAR* Classes[] = { TEXT("motorway"), TEXT("trunk"), TEXT("primary"), TEXT("secondary"), TEXT("tertiary"), TEXT("unclassified"), TEXT("residential"), TEXT("living_street"), TEXT("service"), TEXT("road"), TEXT("track") };
			for (const TCHAR* Cl : Classes)
			{
				double M = 0; FString B;
				C.Check(ClassEstimate(Cl, M, B) && M >= MinPlausibleM && M <= 7.5 && !B.IsEmpty(), FString::Printf(TEXT("W9 class %s estimate %.2f m with a basis"), Cl, M));
			}
			double Sec = 0, Res = 0; FString B;
			ClassEstimate(TEXT("secondary"), Sec, B); ClassEstimate(TEXT("residential"), Res, B);
			C.Check(Sec < 6.0 && Res < 5.4, TEXT("W9 no two-truck floor in the class table (secondary < 6.0, residential < 5.4)"));
		}
	}

#include "HtsCorridorOsmTests.inc"
#include "HtsCorridorBuildTests.inc"
#include "HtsN40Tests.inc"
#include "HtsCorridorLevelTests.inc"
#include "HtsCorridorRoadsTests.inc"
#include "HtsCorridorWaterTests.inc"
#include "HtsBridgeParamsTests.inc"
#include "HtsBridgeAssemblerTests.inc"
#include "HtsBridgeGlueTests.inc"
#include "HtsAlbedoTests.inc"
#include "HtsTreeCoverTests.inc"
#include "HtsCorridorTreesTests.inc"

	int32 Main(const FString& Params)
	{
		FChecks C;
		Geodesy(C);
		Widths(C);
		FString Work, Catalogue;
		if (!FParse::Value(*Params, TEXT("Work="), Work) || Work.IsEmpty()) Work = FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/corridor_selftest");
		Work = FPaths::ConvertRelativePathToFull(Work);
		if (!FParse::Value(*Params, TEXT("Catalogue="), Catalogue)) Catalogue = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../HimalayanTruckSim/Data/Vehicles/catalogue.json"));
		OsmSnapshot(C, Work);
		CorridorGeometry(C);
		CorridorEdges(C);
		CorridorJoinHeights(C);
		CorridorTruck(C, Catalogue);
		CorridorBuildSynthetic(C, Work, Catalogue);
		CorridorTerrain(C, Work);
		N40Baseline(C, Work);
		CorridorLevel(C, Work);
		CorridorWater(C, Work);
		BridgeParams(C);
		BridgeAssembler(C);
		BridgeGlue(C, Work);
		AlbedoTint(C);
		TreeCover(C, Work);
		CorridorTrees(C);
		CorridorRoads(C, Work);
		CorridorBridges(C, Work);
		CorridorSquare(C, Work);
		for (const FString& L : C.Lines) UE_LOG(LogHtsWorldGen, Log, TEXT("corridor self test: %s"), *L);
		UE_LOG(LogHtsWorldGen, Log, TEXT("corridor self test: %d checks, %d failed: %s"), C.Run, C.Failed, C.Failed == 0 ? TEXT("PASS") : TEXT("FAIL"));
		return C.Failed == 0 ? 0 : 5;
	}

	FHtsCommandRegistrar GCorridorSelfTest(TEXT("CorridorSelfTest"), &Main);
}
