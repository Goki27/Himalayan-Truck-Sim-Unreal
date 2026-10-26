// Attempts to break the environment core on purpose (Docs/WEATHER_SYSTEM.md section "What was tried to break it"): hostile steps, year and leap-day rollover under weather, a reseed in the middle of a run,
// the other side of the world, a day per second, a flapping override, a copy read from another thread. Every break that was found is kept here as a regression test.
#include "HtsTest.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <limits>
#include <thread>
#include <vector>

#include "World/Core/HtsEnvMath.h"
#include "World/Core/HtsEnvState.h"

using namespace HtsEnv;

namespace
{
	bool Sane(const Sample& S)
	{
		return std::isfinite(S.GripScale) && S.GripScale >= 0.05 && S.GripScale <= 1.0 && std::isfinite(S.VisibilityM) && S.VisibilityM > 0.0 && std::isfinite(S.AirDensityKgM3) && S.AirDensityKgM3 > 0.2
			&& S.AirDensityKgM3 < 2.0 && std::isfinite(S.WindSpeedMs) && S.WindSpeedMs <= 45.0 && S.Wetness >= 0.0 && S.Wetness <= 1.0 && std::isfinite(S.TempC);
	}

	int CountEvents(World& W, Event::Kind K)
	{
		int N = 0;
		Event E[16];
		int Got;
		while ((Got = W.PopEvents(E, 16)) > 0)
			for (int I = 0; I < Got; ++I) if (E[I].What == K) ++N;
		return N;
	}
}

HTS_TEST(EnvBreak_NewYearsEveUnderRainHasNoJump)
{
	World W;
	Overrides O;
	O.bRegime = true;
	O.Forced = Regime::Rain;
	O.Intensity01 = 0.5;
	W.SetOverrides(O);
	W.SeekTo(Clock::FromDate(2026, 12, 31, 23.0));
	SiteQuery Q;
	Q.AltitudeM = 1000.0;
	double Prev = W.SampleAt(Q).Wetness;
	double Worst = 0.0;
	for (int I = 0; I < 7200; ++I)   // two hours in one-second steps, across midnight and the new year
	{
		W.StepSim(1.0);
		const Sample S = W.SampleAt(Q);
		Worst = std::max(Worst, std::fabs(S.Wetness - Prev));
		Prev = S.Wetness;
		HTS_REQUIRE(Sane(S));
	}
	HTS_CHECK_EQ(W.GetClock().Year(), 2027);
	HTS_CHECK(Worst < 0.01);
}

HTS_TEST(EnvBreak_LeapDayIsAnOrdinaryDay)
{
	World W;
	W.SeekTo(Clock::FromDate(2028, 2, 28, 12.0));
	std::vector<double> Elev;
	for (int D = 0; D < 3; ++D)
	{
		W.StepSim(86400.0);
		Elev.push_back(W.CurrentSun().ElevDeg);
	}
	HTS_CHECK_EQ(W.GetClock().Month(), 3);
	HTS_CHECK_EQ(W.GetClock().DayOfMonth(), 2);
	for (double E : Elev) HTS_CHECK(E > 50.0 && E < 75.0);   // noon on three days in a row: the same sun
}

HTS_TEST(EnvBreak_ReseedInTheMiddleOfARun)
{
	World A, B;
	A.SeekTo(Clock::FromDate(2026, 7, 5, 10.0));
	B.SeekTo(Clock::FromDate(2026, 7, 5, 10.0));
	for (int I = 0; I < 100; ++I) { A.StepSim(30.0); B.StepSim(30.0); }   // the same clock, the same overrides: only the seed will differ from here
	A.SetSeed(99);
	B.SetSeed(99);
	SiteQuery Q;
	Q.AltitudeM = 1300.0;
	const Sample SA = A.SampleAt(Q), SB = B.SampleAt(Q);
	HTS_CHECK(Sane(SA));
	HTS_CHECK_EQ(SA.RainMmH, SB.RainMmH);          // a reseed rebuilds the world for the new seed, whatever ran before
	HTS_CHECK_EQ(SA.Wetness, SB.Wetness);
	HTS_CHECK_EQ(SA.WindSpeedMs, SB.WindSpeedMs);
}

HTS_TEST(EnvBreak_TheOtherSideOfTheWorld)
{
	struct Where { double Lat, Lon, Off; };
	for (const Where& P : { Where{ -33.9, 151.2, 11.0 }, Where{ 64.1, -21.9, 0.0 }, Where{ 0.0, 179.9, 12.0 }, Where{ 89.5, 0.0, 0.0 }, Where{ -89.5, 0.0, 0.0 }, Where{ 34.1, 77.6, 5.5 } })
	{
		Config C;
		C.Where.LatDeg = P.Lat;
		C.Where.LonDeg = P.Lon;
		C.Where.UtcOffsetH = P.Off;
		World W(C);
		W.SeekTo(Clock::FromDate(2026, 6, 21, 0.0));
		for (int I = 0; I < 48; ++I)
		{
			W.StepSim(1800.0);
			SiteQuery Q;
			Q.AltitudeM = 1000.0;
			HTS_REQUIRE(Sane(W.SampleAt(Q)));
		}
		const SunTimes T = W.TodaySunTimes();
		HTS_CHECK(std::isfinite(T.DayLengthH) && T.DayLengthH >= 0.0 && T.DayLengthH <= 24.0);
		if (T.bRises) HTS_CHECK(CountEvents(W, Event::Kind::Sunrise) <= 2);
	}
}

HTS_TEST(EnvBreak_ADayPerSecondTimeLapse)
{
	Config C;
	C.TimeScale = 86400.0;   // a whole day every real second
	World W(C);
	W.SeekTo(Clock::FromDate(2026, 8, 1, 6.0));
	SiteQuery Q;
	Q.AltitudeM = 1500.0;
	double MaxMs = 0.0;
	for (int I = 0; I < 600; ++I)   // ten real seconds at 60 fps
	{
		const auto T0 = std::chrono::steady_clock::now();
		W.Advance(1.0 / 60.0);
		MaxMs = std::max(MaxMs, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count());
		HTS_REQUIRE(Sane(W.SampleAt(Q)));
		HTS_REQUIRE(std::isfinite(W.MakeLook(Q).SunElevDeg));
	}
	// about ten simulated days passed (the 10 Hz steps sum whole 0.1 s)
	HTS_CHECK(W.GetClock().AbsSeconds() - Clock::FromDate(2026, 8, 1, 6.0).AbsSeconds() > 9.5 * 86400.0);
	HTS_CHECK(W.DroppedEvents() >= 0);
	if (HtsTest::G.bVerbose) std::printf("    slowest frame at a day per second: %.3f ms\n", MaxMs);
#if !defined(__SANITIZE_ADDRESS__)
	HTS_CHECK(MaxMs < 120.0);   // even this absurd rate is a few chunks per frame, not a hitch (not enforced under the sanitizer, which is 5-10 times slower)
#endif
}

HTS_TEST(EnvBreak_FlappingOverridesStayBounded)
{
	World W;
	W.SeekTo(Clock::FromDate(2026, 1, 10, 8.0));
	SiteQuery Q;
	Q.AltitudeM = 2200.0;
	for (int I = 0; I < 3000; ++I)
	{
		Overrides O;
		O.bRegime = (I % 3) != 0;
		O.Forced = (I % 2) ? Regime::Storm : Regime::Clear;
		O.TempOffsetC = (I % 5) * -4.0;
		W.SetOverrides(O);
		W.StepSim(120.0);
		const Sample S = W.SampleAt(Q);
		HTS_REQUIRE(Sane(S));
		HTS_REQUIRE(S.SnowDepthM <= 2.0 && S.Puddle <= 1.0 && S.Ice01 <= 1.0);
	}
}

HTS_TEST(EnvBreak_AWorldCopyCanBeReadFromAnotherThreadWhileTheOriginalSteps)
{
	// the physics thread never reads the World: it is handed Sample values or a copy. This is that contract under load.
	World Owner;
	Owner.SeekTo(Clock::FromDate(2026, 7, 20, 15.0));
	Overrides O;
	O.bRegime = true;
	O.Forced = Regime::Storm;
	Owner.SetOverrides(O);
	Owner.StepSim(600.0);
	const World Snapshot = Owner;
	std::atomic<bool> bStop{ false };
	std::atomic<int> Bad{ 0 };
	std::atomic<long> Reads{ 0 };
	std::thread Reader([&]() {
		World Mine = Snapshot;   // each reader works on its own copy of the published snapshot
		SiteQuery Q;
		while (!bStop.load())
		{
			Q.XGame += 1.0;
			if (!Sane(Mine.SampleAt(Q))) ++Bad;
			++Reads;
		}
	});
	for (int I = 0; I < 3000; ++I)
	{
		Owner.StepSim(0.1);
		SiteQuery Q;
		HTS_REQUIRE(Sane(Owner.SampleAt(Q)));
	}
	for (int Wait = 0; Wait < 500 && Reads.load() < 200; ++Wait) std::this_thread::sleep_for(std::chrono::milliseconds(10));   // a loaded machine may not have run the reader yet
	bStop = true;
	Reader.join();
	HTS_CHECK_EQ(Bad.load(), 0);
	HTS_CHECK(Reads.load() >= 200);
}

HTS_TEST(EnvBreak_TinyStepsAreHarmlessAndTheClockNeverStalls)
{
	World W;
	W.SeekTo(Clock::FromDate(2026, 7, 20, 12.0));
	const double T0 = W.GetClock().AbsSeconds();
	for (int I = 0; I < 100000; ++I) W.StepSim(1e-9);   // a billionth of a second a step: lost in the clock's precision, never a crash or a NaN
	SiteQuery Q;
	HTS_CHECK(Sane(W.SampleAt(Q)));
	HTS_CHECK(W.GetClock().AbsSeconds() >= T0);
	for (int I = 0; I < 100000; ++I) W.StepSim(0.01);   // and ordinary small steps add up to a quarter of an hour
	HTS_CHECK_NEAR(W.GetClock().AbsSeconds() - T0, 1000.0, 0.5);
}

HTS_TEST(EnvBreak_PresetsOnOtherSites)
{
	for (double Lat : { 29.38, 34.1, 27.7, 0.0, -45.0 })
		for (int I = 0; I < static_cast<int>(Preset::Count); ++I)
		{
			Config C;
			C.Where.LatDeg = Lat;
			World W(C);
			W.ApplyPreset(static_cast<Preset>(I));
			SiteQuery Q;
			Q.AltitudeM = 1500.0;
			HTS_REQUIRE(Sane(W.SampleAt(Q)));
			HTS_REQUIRE(std::isfinite(W.MakeLook(Q).SuggestedEV100));
		}
}

HTS_TEST(EnvBreak_ApplyingAnInvalidPresetChangesNothing)
{
	World W;
	W.ApplyPreset(Preset::GoldenHour);
	SiteQuery Q;
	const Sample Before = W.SampleAt(Q);
	W.ApplyPreset(Preset::Count);
	W.ApplyPreset(static_cast<Preset>(200));
	const Sample After = W.SampleAt(Q);
	HTS_CHECK_EQ(Before.GripScale, After.GripScale);
	HTS_CHECK_EQ(Before.SunElevDeg, After.SunElevDeg);
}
