#include "HtsSelfTest.h"
#include "HtsRoadClasses.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"

/**
 * Data, configuration and pipeline: what a customer's files will contain (numbers that are not numbers, ids that repeat, widths of zero, names with quotes), other landscapes (1 m and 4 m quads), the
 * width slider, and the guarantees of the whole pipeline - the same data gives the same mesh, building the plugin's own output again changes nothing, the network file survives a round trip.
 */
using namespace HtsSelfTest;

namespace
{
	FScenario Tee(const TCHAR* Name, const FHtsGeoRef& Geo, double Reach)
	{
		FScenario Sc(Name);
		Sc.Geo = Geo;
		AddRoad(Sc, 1, 1, 6.0, Line(FVector2d(-Reach, 0), FVector2d(Reach, 0)));
		AddRoad(Sc, 2, 3, 4.8, Line(FVector2d(0, 0), FVector2d(0, Reach)));
		AddRoad(Sc, 3, 3, 4.8, Line(FVector2d(Reach * 0.4, 0), FVector2d(Reach * 0.85, -Reach * 0.5)));       // a branch that leaves at about 48 degrees
		return Sc;
	}

	double Checksum(const FHtsMeshCells& Cells)
	{
		double Sum = 0.0;
		int64 Tris = 0;
		for (const TPair<FIntPoint, FHtsMeshCells::FCell>& CP : Cells.All())
		{
			for (const FVector3d& P : CP.Value.P) Sum += P.X + 3.0 * P.Y + 7.0 * P.Z;
			for (const TPair<int32, TArray<int32>>& SP : CP.Value.TrisBySlot) Tris += SP.Value.Num() / 3;
		}
		return Sum + static_cast<double>(Tris);
	}
}

// ============================================================================================================================ broken data
HTS_SCENARIO(data_bad_records)
{
	FScenario Sc(TEXT("data_bad_records"));
	AddRoad(Sc, 1, 1, 6.0, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 1, 6.0, Line(FVector2d(-200, 60), FVector2d(200, 60)));
	Sc.Net.Roads[1].Pts[Sc.Net.Roads[1].Pts.Num() / 2].Y = std::numeric_limits<double>::quiet_NaN();      // a coordinate that is not a number
	AddRoad(Sc, 1, 1, 6.0, Line(FVector2d(-200, -60), FVector2d(200, -60)));                            // road id 1 again
	FHtsRoad One;                                                                                       // a road with a single point
	One.Uid = 4; One.Cls = 1; One.Width = 6.0; One.Pts.Add(FVector3d(10, 10, 100));
	Sc.Net.Roads.Add(One);
	AddRoad(Sc, 5, 9, -1.0, Line(FVector2d(-200, 120), FVector2d(200, 120)));                           // class 9, width -1
	FHtsJunction J;
	J.X = 0; J.Y = 0; J.Z = 100; J.R = 8; J.Arms.Add({ 1, 0 }); J.Arms.Add({ 99, 0 });                  // an arm that names road 99
	Sc.Net.Junctions.Add(J);
	Sc.bTransforms = false;
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("every broken thing in the data is noticed"), R.MeshStats.Input.Notes.Num(), 5);
		ExpectAtLeast(C, S, TEXT("the defect register says which road and what was repaired"), CountDefects(R.Quality, TEXT("input")), 5);
		ExpectAtLeast(C, S, TEXT("the roads that are sound are still built"), R.Prepared.Roads.Num(), 3);
	};
	return Sc;
}

HTS_SCENARIO(data_empty)
{
	FScenario Sc(TEXT("data_empty"));
	Sc.bTransforms = false;
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { C.Expect(R.Cells.IsValid() && R.Cells->TriangleCount() == 0, S.Name + TEXT(": no roads, no triangles")); };
	return Sc;
}

HTS_SCENARIO(data_nan_height)
{
	FScenario Sc(TEXT("data_nan_height"));
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	Sc.Net.Roads[0].Pts[Sc.Net.Roads[0].Pts.Num() / 3].Z = std::numeric_limits<double>::quiet_NaN();
	Sc.bTransforms = false;
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectAtLeast(C, S, TEXT("the road with a height that is not a number is repaired and built"), R.Prepared.Roads.Num(), 1); ExpectAtLeast(C, S, TEXT("the repair is noted"), R.MeshStats.Input.Notes.Num(), 1); };
	return Sc;
}

HTS_SCENARIO(data_huge_width)
{
	FScenario Sc(TEXT("data_huge_width"));
	AddRoad(Sc, 1, 2, 50.0, Line(FVector2d(-200, 0), FVector2d(200, 0)));                              // a 50 m wide road
	AddRoad(Sc, 2, 3, 4.8, Line(FVector2d(0, 0), FVector2d(0, 150)));
	Sc.AllowFail = { TEXT("M04"), TEXT("P04"), TEXT("G03"), TEXT("G01"), TEXT("N19"), TEXT("N12") };      // (P04 and M04: the turning area of a 50 m wide road folds over itself)
	Sc.bTransforms = false;
	return Sc;
}

HTS_SCENARIO(data_zero_width)
{
	FScenario Sc(TEXT("data_zero_width"));
	AddRoad(Sc, 1, 2, 0.0, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 3, 0.1, Line(FVector2d(-200, 50), FVector2d(200, 50)));
	Sc.bTransforms = false;
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectAtLeast(C, S, TEXT("both roads are built with a usable width"), R.Prepared.Roads.Num(), 2); };
	return Sc;
}

HTS_SCENARIO(data_ids_odd)
{
	FScenario Sc(TEXT("data_ids_odd"));
	AddRoad(Sc, 17, 2, 5.4, Line(FVector2d(-200, 0), FVector2d(0, 0)));
	AddRoad(Sc, 1073741824, 2, 5.4, Line(FVector2d(0, 0), FVector2d(200, 0)));
	AddRoad(Sc, 5, 3, 4.8, Line(FVector2d(0, 0), FVector2d(0, 150)));
	AddRoad(Sc, 0, 3, 4.8, Line(FVector2d(0, 0), FVector2d(0, -150)));
	Sc.bTransforms = false;
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectJunction(C, S, R, 0, 0, 4, 16.0); };
	return Sc;
}

HTS_SCENARIO(data_junction_records_only)
{
	FScenario Sc(TEXT("data_junction_records_only"));
	FHtsJunction J;
	J.X = 0; J.Y = 0; J.Z = 100; J.R = 8; J.Arms.Add({ 1, 0 }); J.Arms.Add({ 2, 0 });
	Sc.Net.Junctions.Add(J);
	Sc.bTransforms = false;
	Sc.AllowFail = { TEXT("N04") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { C.Expect(R.Cells.IsValid() && R.Cells->TriangleCount() == 0, S.Name + TEXT(": junctions without roads build nothing")); };
	return Sc;
}

HTS_SCENARIO(data_height_spike)
{
	FScenario Sc(TEXT("data_height_spike"));
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	Sc.Net.Roads[0].Pts[Sc.Net.Roads[0].Pts.Num() / 2].Z += 400.0;                                   // one point 400 m too high
	Sc.bTransforms = false;
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectAtLeast(C, S, TEXT("the height spike is found and repaired"), R.MeshStats.Input.Spikes, 1); };
	return Sc;
}

HTS_SCENARIO(data_one_place)
{
	FScenario Sc(TEXT("data_one_place"));
	AddRoad3(Sc, 1, 2, 5.4, { FVector3d(5, 5, 100), FVector3d(5, 5, 100), FVector3d(5, 5, 100), FVector3d(5, 5.0001, 100) });
	AddRoad(Sc, 2, 2, 5.4, Line(FVector2d(-200, 50), FVector2d(200, 50)));
	Sc.bTransforms = false;
	Sc.AllowFail = { TEXT("N03") };
	return Sc;
}

HTS_SCENARIO(data_far_away)
{
	FScenario Sc(TEXT("data_far_away"));
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad3(Sc, 2, 2, 5.4, { FVector3d(1.0e7, 1.0e7, 100), FVector3d(1.0e7 + 100, 1.0e7, 100) });
	Sc.bTransforms = false;
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the road 10 000 km away is dropped and noted"), R.MeshStats.Input.TooShort, 1);
		ExpectAtLeast(C, S, TEXT("the road inside is built"), R.Prepared.Roads.Num(), 1);
	};
	return Sc;
}

HTS_SCENARIO(data_names_with_quotes)
{
	// names with quotes, backslashes, line breaks and unicode must survive the network file (the prepared network is written and read back)
	FScenario Sc(TEXT("data_names_with_quotes"));
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	FHtsRoad& R = Road(Sc, 1);
	R.Name = TEXT("Rani \"Khet\" Road \\ नैनीताल tab\there"); R.Ref = TEXT("SH 9/\"A\""); R.Surface = TEXT("asphalt\npaved"); R.Lanes = TEXT("2");
	Sc.bTransforms = false;
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R2)
	{
		const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/selftest/roundtrip_names.json"));
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
		FString Err;
		C.Expect(R2.Prepared.SaveJson(File, Err), S.Name + TEXT(": the prepared network is written"), Err);
		FHtsRoadNetwork Back;
		const bool bLoaded = Back.LoadJson(File, Err);
		C.Expect(bLoaded, S.Name + TEXT(": the written file is read back"), Err);
		if (!bLoaded || Back.Roads.Num() != R2.Prepared.Roads.Num()) { C.Expect(false, S.Name + TEXT(": the same roads come back"), FString::Printf(TEXT("%d / %d"), Back.Roads.Num(), R2.Prepared.Roads.Num())); return; }
		bool bSame = true; FString Why;
		for (int32 i = 0; i < Back.Roads.Num(); ++i)
		{
			const FHtsRoad &A = R2.Prepared.Roads[i], &B = Back.Roads[i];
			if (A.Uid != B.Uid || A.Cls != B.Cls || FMath::Abs(A.Width - B.Width) > 1e-3 || A.bBridge != B.bBridge || A.bTunnel != B.bTunnel || A.Pts.Num() != B.Pts.Num()) { bSame = false; Why = FString::Printf(TEXT("road %d differs in its numbers"), A.Uid); break; }
			if (A.Name != B.Name || A.Ref != B.Ref || A.Surface != B.Surface || A.Lanes != B.Lanes || A.Structure != B.Structure) { bSame = false; Why = FString::Printf(TEXT("road %d: text '%s' came back as '%s'"), A.Uid, *A.Name, *B.Name); break; }
		}
		C.Expect(bSame, S.Name + TEXT(": every road comes back from the file as it went in (names with quotes included)"), Why);
	};
	return Sc;
}

// ============================================================================================================================ other landscapes
HTS_SCENARIO(config_quad_1m)
{
	FScenario Sc = Tee(TEXT("config_quad_1m"), SmallGeo(385, 1.0), 150.0);                              // 384 m of 1 m quads
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectJunction(C, S, R, 0, 0, 3, 16.0); };
	return Sc;
}

HTS_SCENARIO(config_quad_4m)
{
	FScenario Sc = Tee(TEXT("config_quad_4m"), SmallGeo(193, 4.0), 200.0);                              // 768 m of 4 m quads
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectJunction(C, S, R, 0, 0, 3, 16.0); };
	return Sc;
}

HTS_SCENARIO(config_quad_2m_small)
{
	FScenario Sc = Tee(TEXT("config_quad_2m_small"), SmallGeo(129, 2.0), 100.0);                        // a 256 m landscape: one mesh cell
	Sc.bTransforms = false;                                                                             // (a turned copy of a 256 m map leaves the landscape: the roads are cut at its border, so the counts differ by design)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectJunction(C, S, R, 0, 0, 3, 16.0); };
	return Sc;
}

// ============================================================================================================================ the width slider
HTS_SCENARIO(width_slider_150)
{
	FScenario Sc = Tee(TEXT("width_slider_150"), SmallGeo(), 180.0);
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Mesher.Widen.Scale = 1.5; };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		FHtsWidthOptions W; W.Scale = 1.5;
		bool bOk = true; FString Why;
		for (const FHtsRoad& Rd : R.Prepared.Roads) { if (!Rd.bDual && Rd.Width < W.WantM(Rd.Cls) - 0.01) { bOk = false; Why = FString::Printf(TEXT("road %d is %.2f m, wanted %.2f m"), Rd.Uid, Rd.Width, W.WantM(Rd.Cls)); } }
		C.Expect(bOk, S.Name + TEXT(": every road is 1.5 times its class minimum"), Why);
	};
	return Sc;
}

HTS_SCENARIO(width_slider_too_narrow)
{
	// the slider set to 0.6: the roads are too narrow for two trucks, and the plugin has to say so
	FScenario Sc = Tee(TEXT("width_slider_too_narrow"), SmallGeo(), 180.0);
	Road(Sc, 2).Width = 3.0; Road(Sc, 3).Width = 3.0;                                                    // the real width of a village road
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Mesher.Widen.Scale = 0.6; };
	Sc.ExpectFail = { TEXT("N18") };
	Sc.AllowFail = { TEXT("N19") };
	return Sc;
}

HTS_SCENARIO(width_disabled)
{
	FScenario Sc = Tee(TEXT("width_disabled"), SmallGeo(), 180.0);
	Road(Sc, 2).Width = 3.0;                                                                           // the real width of a village road
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Mesher.Widen.bEnabled = false; };
	Sc.ExpectFail = { TEXT("N09"), TEXT("N18") };
	return Sc;
}

HTS_SCENARIO(width_extra_metre)
{
	FScenario Sc = Tee(TEXT("width_extra_metre"), SmallGeo(), 180.0);
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Mesher.Widen.ExtraM = 1.0; };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		FHtsWidthOptions W; W.ExtraM = 1.0;
		bool bOk = true; FString Why;
		for (const FHtsRoad& Rd : R.Prepared.Roads) { if (!Rd.bDual && Rd.Width < W.WantM(Rd.Cls) - 0.01) { bOk = false; Why = FString::Printf(TEXT("road %d is %.2f m, wanted %.2f m"), Rd.Uid, Rd.Width, W.WantM(Rd.Cls)); } }
		C.Expect(bOk, S.Name + TEXT(": every road is a metre wider than its class minimum"), Why);
	};
	return Sc;
}

// ============================================================================================================================ pipeline guarantees
HTS_SCENARIO(pipeline_determinism)
{
	FScenario Sc = Tee(TEXT("pipeline_determinism"), SmallGeo(), 180.0);
	Sc.bTransforms = false;
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		FHtsGenerateResult R2; FString Err; double Secs = 0.0;
		const bool bOk = Run(S, R2, Err, Secs);
		C.Expect(bOk, S.Name + TEXT(": the second run finishes"), Err);
		if (!bOk) return;
		const double A = Checksum(*R.Cells), B = Checksum(*R2.Cells);
		C.Expect(A == B && R.Cells->TriangleCount() == R2.Cells->TriangleCount(), S.Name + TEXT(": the same data gives the same mesh, vertex for vertex"), FString::Printf(TEXT("checksums %.6f / %.6f, %d / %d triangles"), A, B, R.Cells->TriangleCount(), R2.Cells->TriangleCount()));
	};
	return Sc;
}

HTS_SCENARIO(pipeline_idempotent)
{
	// the plugin's own output is valid input: building the prepared network again must not change it (no road is dropped, merged or linked twice)
	FScenario Sc = Tee(TEXT("pipeline_idempotent"), SmallGeo(), 180.0);
	Sc.bTransforms = false;
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		FScenario Again = S;
		Again.Net = R.Prepared;
		FHtsGenerateResult R2; FString Err; double Secs = 0.0;
		const bool bOk = Run(Again, R2, Err, Secs);
		C.Expect(bOk, S.Name + TEXT(": the prepared network builds again"), Err);
		if (!bOk) return;
		C.Expect(R2.Prepared.Roads.Num() == R.Prepared.Roads.Num(), S.Name + TEXT(": the same number of roads after the second preparation"), FString::Printf(TEXT("%d / %d"), R.Prepared.Roads.Num(), R2.Prepared.Roads.Num()));
		C.Expect(R2.Prepared.Junctions.Num() == R.Prepared.Junctions.Num(), S.Name + TEXT(": the same number of junctions after the second preparation"), FString::Printf(TEXT("%d / %d"), R.Prepared.Junctions.Num(), R2.Prepared.Junctions.Num()));
	};
	return Sc;
}

HTS_SCENARIO(pipeline_fuzz_determinism)
{
	FScenario Sc = MakeFuzzScenario(3);
	Sc.Name = TEXT("pipeline_fuzz_determinism");
	Sc.bTransforms = false;
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		FHtsGenerateResult R2; FString Err; double Secs = 0.0;
		const bool bOk = Run(S, R2, Err, Secs);
		C.Expect(bOk, S.Name + TEXT(": the second run finishes"), Err);
		if (!bOk) return;
		const double A = Checksum(*R.Cells), B = Checksum(*R2.Cells);
		C.Expect(A == B, S.Name + TEXT(": a random network gives the same mesh twice"), FString::Printf(TEXT("checksums %.6f / %.6f"), A, B));
	};
	return Sc;
}
