#pragma once

#include "CoreMinimal.h"
#include "HtsGenerate.h"

/**
 * The plugin's own test bench (producer, 2026-10-20: "test every edge case, create a lot of test cases so that it becomes perfect: tunnel, sharp turn, anything, and in future when we put more data
 * it should easily build those roads too"). A scenario is a small synthetic map - a network, the terrain under it, lakes and rivers - that is built with the real generator (FHtsGenerator::Run, in memory,
 * about a second each). What a scenario must satisfy:
 *   - the invariants of every scenario (Invariants in HtsSelfTest.cpp): the generator finishes, no critical acceptance test fails, and EVERY acceptance test passes unless the scenario names it
 *     in AllowFail (with the reason) or expects it to fire (ExpectFail: a detector that must see the defect the scenario plants);
 *   - the checks of the scenario itself (Expect): a junction where roads meet, a turning area at a dead end, a deck over the water, a tunnel with its hill over it, ...;
 *   - the metamorphic checks: the same scenario turned by 37 degrees, mirrored and moved gives the same kind of result (a defect that depends on the direction of the road is a bug).
 * Scenarios register themselves from their own .cpp (HTS_SCENARIO); fuzz scenarios are made from a seed. `-run=HtsWorldGen -Task=SelfTest [-Only=text] [-Group=name] [-List] [-NoTransforms] [-Fuzz=N]`.
 */
namespace HtsSelfTest
{
	using FGroundFn = TFunction<double(double, double)>;

	struct FChecks
	{
		struct FOne { FString Name; bool bPass; FString Detail; };
		TArray<FOne> All;
		void Expect(bool bOk, const FString& Name, const FString& Detail = FString()) { All.Add({ Name, bOk, Detail }); }
		int32 Failed() const { int32 N = 0; for (const FOne& O : All) N += O.bPass ? 0 : 1; return N; }
	};

	struct FScenario;
	using FExpectFn = TFunction<void(FChecks&, const FScenario&, const FHtsGenerateResult&)>;

	struct FScenario
	{
		FString Name;
		FString Group;
		FHtsRoadNetwork Net;
		FHtsCarveInputs Inputs;
		FGroundFn Ground = [](double, double) { return 100.0; };
		FHtsGeoRef Geo;                              // the landscape of the scenario (SmallGeo(): 385 x 385 vertices, 2 m)
		TFunction<void(FHtsGenerateOptions&)> Tweak; // changes the options of the run (width slider, switches)
		FExpectFn Expect;                            // the checks of this scenario beyond the invariants
		TSet<FString> AllowFail;                     // acceptance tests that may fail here (the data of the scenario is meant to break them)
		TSet<FString> ExpectFail;                    // acceptance tests that must fail here: the scenario plants the defect, the detector has to see it
		bool bOnlyCritical = false;                  // random scenarios: only the critical tests have to pass (the data is not designed to be clean)
		bool bTransforms = true;                     // also run it turned / mirrored / moved
		double MaxSeconds = 25.0;
		double MaxTriangles = 3.0e6;

		FScenario();
		explicit FScenario(const TCHAR* InName, const TCHAR* InGroup = TEXT("misc"));
	};

	FHtsGeoRef SmallGeo(int32 Verts = 385, double Quad = 2.0);

	// ------------------------------------------------------------------------------------------------ building
	/** A road along a plan course (resampled to a point about every Spacing metres), on the ground of the scenario plus ZOff. */
	void AddRoad(FScenario& S, int32 Uid, int32 Cls, double Width, const TArray<FVector2d>& Course, double Spacing = 5.0, double ZOff = 0.3);
	/** A road with the heights given (no ground lookup). */
	void AddRoad3(FScenario& S, int32 Uid, int32 Cls, double Width, const TArray<FVector3d>& Pts);
	FHtsRoad& Road(FScenario& S, int32 Uid);

	TArray<FVector2d> Line(const FVector2d& A, const FVector2d& B);
	TArray<FVector2d> Arc(const FVector2d& Centre, double Radius, double FromDeg, double ToDeg, double ChordM = 2.0);
	TArray<FVector2d> Join(const TArray<FVector2d>& A, const TArray<FVector2d>& B);
	TArray<FVector2d> Polyline(std::initializer_list<FVector2d> Pts);
	/** A line from A to B with a point every Wavelength metres, each pushed sideways by up to Amp metres (deterministic from Seed). */
	TArray<FVector2d> Wiggle(const FVector2d& A, const FVector2d& B, double Amp, double Wavelength, uint32 Seed);

	// ground functions
	FGroundFn Flat(double Z);
	FGroundFn Slope(double Z0, double Gx, double Gy);
	FGroundFn Rolling(uint32 Seed, double Z0, double Amplitude, double Wavelength);
	FGroundFn WithHill(const FGroundFn& Base, double Cx, double Cy, double Height, double Radius);
	FGroundFn WithGully(const FGroundFn& Base, double Cx, double Depth, double HalfWidth);   // a gully along y at x = Cx

	/** Runs the real generator on a scenario (in memory, no files); the carved ground is kept in the result. */
	bool Run(const FScenario& S, FHtsGenerateResult& Out, FString& Error, double& Seconds);

	// ------------------------------------------------------------------------------------------------ reading a result
	const FHtsTestResult* FindTest(const FHtsAcceptanceReport& A, const TCHAR* Id);
	int32 CountDefects(const FHtsQualityReport& Q, const TCHAR* Kind, const TCHAR* Stage = nullptr);
	bool HasJunction(const FHtsRoadNetwork& Net, const FVector2d& At, double Within, int32 MinArms);
	int32 CountSlotTriangles(const FHtsMeshCells& Cells, const TCHAR* SlotName);
	/** The least and the largest ground height over the stretch of a road, for the checks about tunnels (a hill must stay over the tube). */
	double GroundAt(const FScenario& S, double X, double Y);

	/** The road graph tests (T01-T17) a scenario may fail because its data is degenerate on purpose (HtsSelfTestRoadGraph.cpp). */
	bool RoadGraphAllows(const FString& Scenario, const FString& TestId);

	/** A random network on rolling ground made from a seed (HtsSelfTestFuzz.cpp): the same seed gives the same scenario. */
	FScenario MakeFuzzScenario(int32 Seed);

	// ------------------------------------------------------------------------------------------------ expectations
	inline double CarvedAt(const FHtsGenerateResult& R, double X, double Y) { return R.Carved.IsValid() ? R.Carved->At(X, Y) : 0.0; }
	inline void ExpectJunction(FChecks& C, const FScenario& S, const FHtsGenerateResult& R, double X, double Y, int32 Arms, double Within = 14.0)
	{
		C.Expect(HasJunction(R.Prepared, FVector2d(X, Y), Within, Arms), FString::Printf(TEXT("%s: a junction with at least %d arms near (%.0f, %.0f)"), *S.Name, Arms, X, Y));
	}
	inline void ExpectAtLeast(FChecks& C, const FScenario& S, const TCHAR* What, double Value, double Min)
	{
		C.Expect(Value >= Min, FString::Printf(TEXT("%s: %s"), *S.Name, What), FString::Printf(TEXT("%.2f (at least %.2f)"), Value, Min));
	}
	inline void ExpectAtMost(FChecks& C, const FScenario& S, const TCHAR* What, double Value, double Max)
	{
		C.Expect(Value <= Max, FString::Printf(TEXT("%s: %s"), *S.Name, What), FString::Printf(TEXT("%.2f (at most %.2f)"), Value, Max));
	}

	// ------------------------------------------------------------------------------------------------ registry
	using FFactory = FScenario (*)();
	struct FRegistrar { FRegistrar(const TCHAR* Name, FFactory Fn); };
	TArray<TPair<FString, FFactory>>& Registry();
}

#define HTS_SCENARIO(Name) \
	static HtsSelfTest::FScenario HtsMake_##Name(); \
	static HtsSelfTest::FRegistrar HtsReg_##Name(TEXT(#Name), &HtsMake_##Name); \
	static HtsSelfTest::FScenario HtsMake_##Name()
