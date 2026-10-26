// Frame cost of the environment core. The budget of the brief: the world-state step under 0.05 ms per call. The steps are measured on this machine in a release build; under the address sanitizer the
// numbers are printed only (they are 5-10 times slower there and mean nothing).
#include "HtsTest.h"

#include <algorithm>
#include <chrono>

#include "World/Core/HtsEnvState.h"

using namespace HtsEnv;

namespace
{
#if defined(__SANITIZE_ADDRESS__)
	constexpr bool bEnforce = false;
#else
	constexpr bool bEnforce = true;
#endif

	template <class F>
	double MicrosPerCall(int N, F&& Fn)
	{
		double Best = 1e30;   // the best of three runs: other jobs on the machine only ever make a run slower
		for (int Run = 0; Run < 3; ++Run)
		{
			const auto T0 = std::chrono::steady_clock::now();
			for (int I = 0; I < N; ++I) Fn(I);
			Best = std::min(Best, std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - T0).count() / N);
		}
		return Best;
	}
}

HTS_TEST(EnvPerf_StateStepUnderFiftyMicroseconds)
{
	World W;
	W.ApplyPreset(Preset::MonsoonDusk);
	W.bFreezeTime = false;
	const double Us = MicrosPerCall(20000, [&](int) { W.StepSim(0.1); });
	if (HtsTest::G.bVerbose || !bEnforce) std::printf("    StepSim(0.1 s): %.2f us per call (budget 50 us)\n", Us);
	if (bEnforce) HTS_CHECK(Us < 50.0);
	// the time-lapse step (a full 300 s chunk) is still cheap
	const double Us2 = MicrosPerCall(2000, [&](int) { W.StepSim(300.0); });
	if (HtsTest::G.bVerbose || !bEnforce) std::printf("    StepSim(300 s): %.2f us per call\n", Us2);
	if (bEnforce) HTS_CHECK(Us2 < 250.0);   // no budget of the brief: a time-lapse chunk only has to stay cheap
}

HTS_TEST(EnvPerf_SamplesAndLooksAreCheap)
{
	World W;
	W.ApplyPreset(Preset::StormAfternoon);
	SiteQuery Q;
	double Sink = 0.0;
	const double Us = MicrosPerCall(20000, [&](int I) { Q.XGame = I; Sink += W.SampleAt(Q).GripScale; });
	const double UsLook = MicrosPerCall(20000, [&](int I) { Q.XGame = I; Sink += W.MakeLook(Q).SunLux; });
	if (HtsTest::G.bVerbose || !bEnforce) std::printf("    SampleAt: %.2f us, MakeLook: %.2f us (%g)\n", Us, UsLook, Sink);
	if (bEnforce)
	{
		HTS_CHECK(Us < 20.0);        // 30 vehicles = under 0.6 ms
		HTS_CHECK(UsLook < 20.0);
	}
}

HTS_TEST(EnvPerf_TenHertzStepsAreSpreadOverFrames)
{
	// at 60 fps the state steps only every sixth frame; the frames in between cost nothing
	World W;
	W.ApplyPreset(Preset::ClearNoon);
	W.bFreezeTime = false;
	double Worst = 0.0, Sum = 0.0;
	const int Frames = 6000;
	for (int I = 0; I < Frames; ++I)
	{
		const auto T0 = std::chrono::steady_clock::now();
		W.Advance(1.0 / 60.0);
		const double Us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - T0).count();
		Worst = std::max(Worst, Us);
		Sum += Us;
	}
	if (HtsTest::G.bVerbose || !bEnforce) std::printf("    Advance per frame at 60 fps: mean %.2f us, worst %.1f us\n", Sum / Frames, Worst);
	if (bEnforce) HTS_CHECK(Sum / Frames < 25.0);
}

HTS_TEST(EnvPerf_SeekIsAFewMilliseconds)
{
	World W;
	const double Us = MicrosPerCall(200, [&](int I) { W.SeekTo(Clock::FromDate(2026, 7, 1 + I % 25, 12.0)); });
	if (HtsTest::G.bVerbose || !bEnforce) std::printf("    SeekTo (36 h of history): %.0f us\n", Us);
	if (bEnforce) HTS_CHECK(Us < 8000.0);
}
