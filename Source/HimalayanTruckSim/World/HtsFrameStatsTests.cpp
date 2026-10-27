// Tests of the frame statistics (World/HtsFrameStats): the summary of a run, hostile values. Run: Automation RunTests Hts.FrameStats
#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include <cmath>
#include "Misc/AutomationTest.h"
#include "World/HtsFrameStats.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsFrameStatsSummaryTest, "Hts.FrameStats.Summary", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsFrameStatsSummaryTest::RunTest(const FString&)
{
	// 1..100 ms, shuffled: the nearest-rank percentiles are exact
	TArray<double> V;
	for (int32 I = 100; I >= 1; --I) V.Add(I);
	HtsFrameStats::FSummary S = HtsFrameStats::Summarise(V);
	TestEqual(TEXT("100 frames"), S.Frames, 100);
	TestEqual(TEXT("mean 50.5"), S.MeanMs, 50.5);
	TestEqual(TEXT("p50 = 50"), S.P50Ms, 50.0);
	TestEqual(TEXT("p95 = 95"), S.P95Ms, 95.0);
	TestEqual(TEXT("p99 = 99"), S.P99Ms, 99.0);
	TestEqual(TEXT("max = 100"), S.MaxMs, 100.0);

	S = HtsFrameStats::Summarise({});
	TestTrue(TEXT("no frames: zeros, no crash"), S.Frames == 0 && S.MeanMs == 0.0 && S.MaxMs == 0.0);
	S = HtsFrameStats::Summarise({ 16.0 });
	TestTrue(TEXT("one frame: every number is it"), S.Frames == 1 && S.MeanMs == 16.0 && S.P50Ms == 16.0 && S.P99Ms == 16.0 && S.MaxMs == 16.0);
	S = HtsFrameStats::Summarise({ 10.0, std::nan(""), -5.0, INFINITY, -INFINITY, 20.0 });
	TestTrue(TEXT("NaN, infinite and negative frame times are left out"), S.Frames == 2 && S.MeanMs == 15.0 && S.MaxMs == 20.0);
	S = HtsFrameStats::Summarise({ 1e300, 1e300 });
	TestTrue(TEXT("huge values stay finite per frame (the mean may overflow to infinity but nothing crashes)"), S.Frames == 2 && S.MaxMs == 1e300);
	return true;
}

#endif
