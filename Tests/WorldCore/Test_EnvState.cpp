#include "HtsTest.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

#include "World/Core/HtsEnvMath.h"
#include "World/Core/HtsEnvState.h"

using namespace HtsEnv;

namespace
{
	Overrides Forced(Regime R, double Intensity = -1.0)
	{
		Overrides O;
		O.bRegime = true;
		O.Forced = R;
		O.Intensity01 = Intensity;
		return O;
	}

	World Fresh(int Month, int Day, double Hour, const Overrides& O, uint64_t Seed = 1)
	{
		Config C;
		C.Seed = Seed;
		World W(C);
		W.SetOverrides(O);
		W.SeekTo(Clock::FromDate(2026, Month, Day, Hour));
		return W;
	}

	SiteQuery At(double Alt, double Valley = 0.5)
	{
		SiteQuery Q;
		Q.AltitudeM = Alt;
		Q.ValleyDepth01 = Valley;
		return Q;
	}

	bool AllFinite(const Sample& S)
	{
		const double* P = reinterpret_cast<const double*>(&S);
		const size_t N = offsetof(Sample, bNeedHeadlights) / sizeof(double);
		for (size_t I = 0; I < N; ++I) if (!std::isfinite(P[I])) return false;
		return true;
	}

	bool AllFinite(const Look& L)
	{
		const double* P = reinterpret_cast<const double*>(&L);
		const size_t N = offsetof(Look, bHeadlights) / sizeof(double);
		for (size_t I = 0; I < N; ++I) if (!std::isfinite(P[I])) return false;
		return true;
	}

	std::vector<Event> Drain(World& W)
	{
		std::vector<Event> Out;
		Event E[16];
		int N;
		while ((N = W.PopEvents(E, 16)) > 0) Out.insert(Out.end(), E, E + N);
		return Out;
	}

	int CountKind(const std::vector<Event>& V, Event::Kind K)
	{
		int N = 0;
		for (const Event& E : V) if (E.What == K) ++N;
		return N;
	}
}

HTS_TEST(EnvState_TheClockRunsAtTheTimeScaleAndStopsWhenFrozen)
{
	Config C;
	C.TimeScale = 60.0;
	World W(C);
	W.SeekTo(Clock::FromDate(2026, 10, 12, 8.0));
	for (int I = 0; I < 100; ++I) W.Advance(0.1);   // ten real seconds
	HTS_CHECK_NEAR(W.GetClock().Hour(), 8.0 + 600.0 / 3600.0, 0.003);
	W.bFreezeTime = true;
	const Clock Before = W.GetClock();
	for (int I = 0; I < 100; ++I) W.Advance(0.1);
	HTS_CHECK_EQ(W.GetClock().Day, Before.Day);
	HTS_CHECK_EQ(W.GetClock().SecOfDay, Before.SecOfDay);
}

HTS_TEST(EnvState_AdvanceSumsFramesIntoTenHertzSteps)
{
	World W;
	W.SeekTo(Clock::FromDate(2026, 10, 12, 8.0));
	const uint64_t S0 = W.StepCount();
	for (int I = 0; I < 600; ++I) W.Advance(1.0 / 60.0);   // ten seconds at 60 fps
	const uint64_t Steps = W.StepCount() - S0;
	HTS_CHECK(Steps >= 95 && Steps <= 105);   // about 10 Hz, not 60
	HTS_CHECK_NEAR(W.GetClock().Hour(), 8.0 + 10.0 / 3600.0, 0.0005);
}

HTS_TEST(EnvState_HostileStepsAreIgnoredOrCut)
{
	World W;
	W.SeekTo(Clock::FromDate(2026, 10, 12, 8.0));
	const Clock T0 = W.GetClock();
	W.Advance(-5.0);
	W.Advance(std::numeric_limits<double>::quiet_NaN());
	W.StepSim(-1.0);
	W.StepSim(std::numeric_limits<double>::quiet_NaN());
	HTS_CHECK_EQ(W.GetClock().Day, T0.Day);
	HTS_CHECK_EQ(W.GetClock().SecOfDay, T0.SecOfDay);
	W.Advance(1e9);   // a hitch of a hundred million seconds is cut to one second of real time
	HTS_CHECK(W.GetClock().AbsSeconds() - T0.AbsSeconds() <= 1.0 + 1e-6);
	W.SetTimeScale(std::numeric_limits<double>::infinity());
	W.Advance(0.2);
	HTS_CHECK(std::isfinite(W.GetClock().AbsSeconds()));
	W.SetTimeScale(-3.0);
	const double T1 = W.GetClock().AbsSeconds();
	W.Advance(1.0);
	HTS_CHECK(W.GetClock().AbsSeconds() >= T1);   // the clock never runs backwards
	W.StepSim(1e15);   // a hostile step is cut to a year
	HTS_CHECK(std::isfinite(W.GetClock().AbsSeconds()));
	SiteQuery Q = At(1000.0);
	HTS_CHECK(AllFinite(W.SampleAt(Q)));
}

HTS_TEST(EnvState_SeekGivesTheSameWorldAsRunningThere)
{
	Config C;
	C.Seed = 123;
	World Run(C), Jump(C);
	Run.SeekTo(Clock::FromDate(2026, 7, 14, 0.0));
	for (int I = 0; I < 6 * 3600 * 2; ++I) Run.StepSim(0.5);   // six hours in half-second steps
	Jump.SeekTo(Clock::FromDate(2026, 7, 14, 6.0));
	HTS_CHECK_NEAR(Run.GetClock().Hour(), 6.0, 1e-6);
	for (double A : { 500.0, 1000.0, 2000.0 })
	{
		const Surface R = Run.SurfaceAt(A), J = Jump.SurfaceAt(A);
		HTS_CHECK_NEAR(R.Wetness, J.Wetness, 0.05);
		HTS_CHECK_NEAR(R.Puddle, J.Puddle, 0.05);
		HTS_CHECK_NEAR(R.SnowM, J.SnowM, 0.02);
	}
	// the same seek twice is bit-for-bit the same, whatever happened in between
	World A(C), B(C);
	A.SeekTo(Clock::FromDate(2026, 8, 3, 15.0));
	B.SeekTo(Clock::FromDate(2026, 1, 1, 1.0));
	B.StepSim(5000.0);
	B.SeekTo(Clock::FromDate(2026, 8, 3, 15.0));
	const Sample SA = A.SampleAt(At(1500.0)), SB = B.SampleAt(At(1500.0));
	HTS_CHECK(std::memcmp(&SA, &SB, sizeof(Sample)) == 0);
}

HTS_TEST(EnvState_DifferentSeedsGiveDifferentDays)
{
	int Different = 0;
	for (uint64_t Seed = 1; Seed <= 20; ++Seed)
	{
		World A = Fresh(7, 20, 12.0, Overrides(), Seed), B = Fresh(7, 20, 12.0, Overrides(), Seed + 100);
		if (A.CurrentDrivers().Now != B.CurrentDrivers().Now) ++Different;
	}
	HTS_CHECK(Different >= 4);
}

HTS_TEST(EnvState_SampleChangesWithAltitude)
{
	World W = Fresh(10, 12, 13.0, Forced(Regime::Clear));
	const Sample Low = W.SampleAt(At(500.0)), Mid = W.SampleAt(At(1500.0)), High = W.SampleAt(At(2800.0));
	HTS_CHECK(Low.TempC > Mid.TempC && Mid.TempC > High.TempC);
	HTS_CHECK_NEAR(Low.TempC - High.TempC, 6.0 * 2.3, 3.5);
	HTS_CHECK(Low.PressureHpa > Mid.PressureHpa && Mid.PressureHpa > High.PressureHpa);
	HTS_CHECK(Low.AirDensityKgM3 > Mid.AirDensityKgM3 && Mid.AirDensityKgM3 > High.AirDensityKgM3);
	HTS_CHECK(High.AirDensityKgM3 / Low.AirDensityKgM3 < 0.82);
	HTS_CHECK(Low.AirDensityKgM3 > 1.05 && Low.AirDensityKgM3 < 1.2);
	// wind: calmer in the valley than on the pass
	HTS_CHECK(High.WindSpeedMs > Low.WindSpeedMs);
	HTS_CHECK(Low.WindSpeedMs < 4.0);
}

HTS_TEST(EnvState_RainIsLiftedByTheHillsAndTurnsToSnowWhereItIsCold)
{
	Overrides O = Forced(Regime::Rain, 0.6);
	O.TempOffsetC = -14.0;
	World W = Fresh(1, 12, 9.0, O);
	const Sample Low = W.SampleAt(At(500.0)), Mid = W.SampleAt(At(1800.0)), High = W.SampleAt(At(3000.0));
	HTS_CHECK(Low.RainMmH + Low.SnowfallMmH > 0.0);
	HTS_CHECK(High.SnowfallMmH > High.RainMmH);                    // snow on the pass
	HTS_CHECK(High.TempC < Mid.TempC && Mid.TempC < Low.TempC);
	HTS_CHECK(Low.SnowfallMmH <= Mid.SnowfallMmH + 1e-9);
	
	HTS_CHECK(High.bPrecipitation == 1);
	World R = Fresh(7, 12, 14.0, Forced(Regime::Rain, 0.6));
	const double Lowland = R.SampleAt(At(500.0)).RainMmH, Hills = R.SampleAt(At(1800.0)).RainMmH;
	HTS_CHECK(Hills > Lowland * 1.2);   // the windward hills get more rain than the plain
	HTS_CHECK(R.SampleAt(At(500.0)).SnowfallMmH == 0.0);
}

HTS_TEST(EnvState_VisibilityFallsInHeavyRainAndFogSlowsTheTraffic)
{
	World Clear = Fresh(10, 20, 12.0, Forced(Regime::Clear));
	const Sample C = Clear.SampleAt(At(1000.0));
	HTS_CHECK(C.VisibilityM > 15000.0);
	HTS_CHECK(C.bFog == 0 && C.bNeedHeadlights == 0);
	World Storm = Fresh(7, 20, 15.0, Forced(Regime::Storm, 1.0));
	const Sample S = Storm.SampleAt(At(1000.0));
	HTS_CHECK(S.RainMmH > 20.0);
	HTS_CHECK(S.VisibilityM < 1500.0);
	HTS_CHECK(S.bNeedHeadlights == 1);
	HTS_CHECK(S.ExtinctionPerM > C.ExtinctionPerM);
	HTS_CHECK_NEAR(S.VisibilityM, 3.912 / S.ExtinctionPerM, 3.912 / S.ExtinctionPerM * 0.01 + 1.0);   // visibility IS the extinction law
}

HTS_TEST(EnvState_ValleyFogFormsBeforeDawnAndLiftsInTheMorning)
{
	Overrides O = Forced(Regime::Fair);
	O.FogBias = 0.9;
	const SunTimes T = SunTimesOfDay(Site(), Clock::FromDate(2026, 12, 10).Day);
	World W = Fresh(12, 10, T.RiseH + 0.2, O);
	const Sample Valley = W.SampleAt(At(700.0, 1.0)), Ridge = W.SampleAt(At(700.0, 0.0));
	HTS_CHECK(Valley.FogAmount01 > 0.5);
	HTS_CHECK(Valley.VisibilityM < 300.0);
	HTS_CHECK(Valley.bFog == 1);
	HTS_CHECK(Ridge.FogAmount01 < 0.15);          // the ridge above the bank sees the sun
	HTS_CHECK(Ridge.VisibilityM > 3000.0);
	HTS_CHECK(W.ValleyFogBank() > 0.5);
	// noon: lifted
	W.SeekTo(Clock::FromDate(2026, 12, 10, 12.5));
	HTS_CHECK(W.SampleAt(At(700.0, 1.0)).FogAmount01 < 0.1);
	// at night before it forms: nothing
	W.SeekTo(Clock::FromDate(2026, 12, 10, 21.0));
	HTS_CHECK(W.ValleyFogBank() < 0.05);
	// the bank is a daily pulse that goes up and down once
	int Ups = 0;
	double Prev = 0.0;
	for (int H = 0; H < 24 * 4; ++H)
	{
		W.SeekTo(Clock::FromDate(2026, 12, 10, H * 0.25));
		const double B = W.ValleyFogBank();
		if (Prev < 0.2 && B >= 0.2) ++Ups;
		Prev = B;
	}
	HTS_CHECK_EQ(Ups, 1);
}

HTS_TEST(EnvState_TheHillsAreInTheCloudInTheMonsoon)
{
	World W = Fresh(7, 20, 11.0, Forced(Regime::Rain, 0.5));
	const double Base = W.CurrentDrivers().CloudBaseM;
	const Sample Below = W.SampleAt(At(std::max(300.0, Base - 600.0), 0.0));
	const Sample Inside = W.SampleAt(At(Base + 300.0, 0.0));
	HTS_CHECK(Inside.FogAmount01 > Below.FogAmount01 + 0.3);
	HTS_CHECK(Inside.VisibilityM < 400.0);
	HTS_CHECK(Inside.bFog == 1);
	const Look L = W.MakeLook(At(Base + 300.0, 0.0));
	HTS_CHECK(L.CloudImmersion01 > 0.5);
	HTS_CHECK(W.MakeLook(At(std::max(300.0, Base - 600.0), 0.0)).CloudImmersion01 < 0.1);
	// a clear sky has no cloud to drive into
	World C = Fresh(10, 20, 11.0, Forced(Regime::Clear));
	HTS_CHECK(C.SampleAt(At(2400.0, 0.0)).FogAmount01 < 0.05);
}

HTS_TEST(EnvState_MistHangsAboutAfterRain)
{
	World W = Fresh(8, 5, 6.0, Forced(Regime::Clear));
	W.SeekWithHistory(Clock::FromDate(2026, 8, 5, 6.0), Forced(Regime::Rain, 0.7), 0.0);
	const double Fresh0 = W.MistLevel();
	HTS_CHECK(Fresh0 > 0.5);
	W.SetOverrides(Forced(Regime::Cloudy));
	for (int M = 0; M < 6 * 60; ++M) W.StepSim(60.0);
	HTS_CHECK(W.MistLevel() < 0.35 * Fresh0);   // it thins out over a few hours
	HTS_CHECK(W.MistLevel() >= 0.0);
}

HTS_TEST(EnvState_CoveredPlacesGetNoWeatherOnTheirHead)
{
	World W = Fresh(7, 20, 15.0, Forced(Regime::Storm, 0.9));
	SiteQuery Open = At(1200.0), Tunnel = At(1200.0);
	Tunnel.bCovered = true;
	const Sample O = W.SampleAt(Open), T = W.SampleAt(Tunnel);
	HTS_CHECK(O.RainMmH > 5.0);
	HTS_CHECK_EQ(T.RainMmH, 0.0);
	HTS_CHECK_EQ(T.SnowfallMmH, 0.0);
	HTS_CHECK(T.WindSpeedMs < 0.3 * O.WindSpeedMs + 0.01);
	HTS_CHECK(T.Wetness <= O.Wetness);
	HTS_CHECK_EQ(T.Lightning01, 0.0);
}

HTS_TEST(EnvState_NightAndTheHeadlights)
{
	World Day = Fresh(10, 12, 12.0, Forced(Regime::Clear));
	World Dusk = Fresh(10, 12, SunTimesOfDay(Site(), Clock::FromDate(2026, 10, 12).Day).SetH + 0.5, Forced(Regime::Clear));
	World Night = Fresh(10, 12, 23.0, Forced(Regime::Clear));
	HTS_CHECK(Day.SampleAt(At(1000.0)).Darkness01 < 0.05);
	HTS_CHECK(Day.SampleAt(At(1000.0)).bNeedHeadlights == 0);
	HTS_CHECK(Dusk.SampleAt(At(1000.0)).bNeedHeadlights == 1);
	HTS_CHECK(Dusk.SampleAt(At(1000.0)).Darkness01 > 0.4);
	HTS_CHECK(Night.SampleAt(At(1000.0)).Darkness01 > 0.97);
	HTS_CHECK(Night.MakeLook(At(1000.0)).bHeadlights == 1);
}

HTS_TEST(EnvState_LookFollowsTheLight)
{
	World Noon = Fresh(6, 21, 12.2, Forced(Regime::Clear));
	const Look N = Noon.MakeLook(At(1000.0));
	HTS_CHECK(N.SunElevDeg > 80.0);
	HTS_CHECK(N.SunLux > 85000.0 && N.SkyLux > 8000.0);
	HTS_CHECK(N.SceneLux > 90000.0);
	HTS_CHECK(N.SunTopLux > 120000.0 && N.SunTopLux <= 127500.0);   // the engine sun light before the air: the solar constant in lux, less the cloud that is there
	HTS_CHECK(N.SunTopLux > N.SunLux);
	HTS_CHECK_NEAR(N.SuggestedEV100, std::log2(N.SceneLux / 2.5), 0.01);
	HTS_CHECK(N.SuggestedEV100 > 14.5 && N.SuggestedEV100 < 16.5);
	HTS_CHECK(N.ExposureMinEV < N.SuggestedEV100 && N.SuggestedEV100 < N.ExposureMaxEV);
	HTS_CHECK(N.StarVisibility01 == 0.0);
	World Over = Fresh(6, 21, 12.2, Forced(Regime::Overcast));
	const Look O = Over.MakeLook(At(1000.0));
	HTS_CHECK(O.SunLux < 0.2 * N.SunLux);                 // overcast takes the direct sun away
	HTS_CHECK(O.SkyLux > 0.5 * N.SkyLux);                 // but the sky is bright
	HTS_CHECK(O.SceneLux < 0.45 * N.SceneLux && O.SceneLux > 0.12 * N.SceneLux);
	HTS_CHECK(O.SaturationScale < N.SaturationScale);
	World Night = Fresh(11, 9, 23.0, Forced(Regime::Clear));
	const Look Ni = Night.MakeLook(At(1000.0));
	HTS_CHECK(Ni.SunLux == 0.0);
	HTS_CHECK(Ni.StarVisibility01 > 0.6);
	HTS_CHECK(Ni.bHeadlights == 1 && Ni.SuggestedEV100 >= 0.99 && Ni.SuggestedEV100 < 3.0);   // a night drive is exposed for the road the headlamps light (1 EV100 = 5 lux), not for the starlight: the beam must not burn out
	HTS_CHECK(Ni.Darkness01 > 0.97);
	World Rain = Fresh(7, 20, 15.0, Forced(Regime::Storm, 1.0));
	const Look R = Rain.MakeLook(At(1000.0));
	HTS_CHECK(R.Rain01 > 0.5 && R.Rain01 <= 1.0);
	HTS_CHECK(R.Snow01 == 0.0);
	HTS_CHECK(R.Wetness > 0.9);
	HTS_CHECK(R.FogExtinctionPerM > N.FogExtinctionPerM);
	HTS_CHECK(R.CloudCover > 0.95);
}

HTS_TEST(EnvState_LightningIsPureAndBelongsToStorms)
{
	World Storm = Fresh(7, 20, 16.0, Forced(Regime::Storm, 0.8));
	World Clear = Fresh(7, 20, 16.0, Forced(Regime::Clear));
	const double T0 = Storm.GetClock().AbsSeconds();
	int Bright = 0;
	for (int I = 0; I < 6000; ++I)
	{
		const double L = Storm.LightningAt(T0 + I * 0.1);
		HTS_REQUIRE(L >= 0.0 && L <= 1.0);
		HTS_REQUIRE(L == Storm.LightningAt(T0 + I * 0.1));
		if (L > 0.5) ++Bright;
		HTS_REQUIRE(Clear.LightningAt(T0 + I * 0.1) == 0.0);
	}
	HTS_CHECK(Bright >= 8);   // ten minutes of storm
	HTS_CHECK(Bright < 3000);
	// a flash is short
	double Run = 0.0, Longest = 0.0;
	for (int I = 0; I < 6000; ++I)
	{
		if (Storm.LightningAt(T0 + I * 0.1) > 0.2) { Run += 0.1; Longest = std::max(Longest, Run); } else Run = 0.0;
	}
	HTS_CHECK(Longest < 1.0);
}

HTS_TEST(EnvState_EventsRainSunLightsAndThunder)
{
	World W = Fresh(7, 20, 4.0, Forced(Regime::Clear));
	W.SetOverrides(Forced(Regime::Clear));
	W.StepSim(10.0);
	Drain(W);
	W.SetOverrides(Forced(Regime::Rain, 0.6));
	for (int I = 0; I < 120; ++I) W.StepSim(10.0);   // twenty minutes
	std::vector<Event> E = Drain(W);
	HTS_CHECK_EQ(CountKind(E, Event::Kind::RainStart), 1);
	HTS_CHECK(CountKind(E, Event::Kind::Sunrise) <= 1);
	W.SetOverrides(Forced(Regime::Cloudy));
	for (int I = 0; I < 120; ++I) W.StepSim(10.0);
	E = Drain(W);
	HTS_CHECK_EQ(CountKind(E, Event::Kind::RainStop), 1);

	// a whole day: exactly one sunrise, one sunset, lights on at dusk and off in the morning
	World D = Fresh(10, 12, 0.0, Forced(Regime::Clear));
	Drain(D);
	for (int I = 0; I < 24 * 60; ++I) D.StepSim(60.0);
	E = Drain(D);
	HTS_CHECK_EQ(CountKind(E, Event::Kind::Sunrise), 1);
	HTS_CHECK_EQ(CountKind(E, Event::Kind::Sunset), 1);
	HTS_CHECK_EQ(CountKind(E, Event::Kind::LightsOn), 1);
	HTS_CHECK_EQ(CountKind(E, Event::Kind::LightsOff), 1);
	for (size_t I = 1; I < E.size(); ++I) HTS_REQUIRE(E[I].AbsTime >= E[I - 1].AbsTime - 1e-6 || E[I].What == Event::Kind::Thunder);

	// storm: each thunder comes d / 343 s after its flash
	World S = Fresh(7, 20, 16.0, Forced(Regime::Storm, 0.8));
	Drain(S);
	for (int I = 0; I < 600; ++I) S.StepSim(1.0);
	E = Drain(S);
	const int Flashes = CountKind(E, Event::Kind::Lightning);
	HTS_CHECK(Flashes >= 3);
	HTS_CHECK(CountKind(E, Event::Kind::Thunder) >= Flashes - 3);   // the last ones are still in the air
	for (const Event& Th : E)
	{
		if (Th.What != Event::Kind::Thunder) continue;
		bool bFound = false;
		for (const Event& Fl : E)
			if (Fl.What == Event::Kind::Lightning && std::fabs((Fl.AbsTime + Fl.Value / 343.0) - Th.AbsTime) < 1e-6 && Fl.Value == Th.Value) bFound = true;
		HTS_CHECK(bFound);
		HTS_CHECK(Th.Value >= 300.0 && Th.Value <= 9000.0);
	}
}

HTS_TEST(EnvState_EventQueueOverflowsSafely)
{
	World W = Fresh(7, 20, 16.0, Forced(Regime::Storm, 1.0));
	Drain(W);
	for (int I = 0; I < 3000; ++I) W.StepSim(1.0);   // far more than 64 events and nobody listens
	HTS_CHECK(W.PendingEvents() <= 64);
	HTS_CHECK(W.DroppedEvents() > 0);
	Event E[8];
	HTS_CHECK_EQ(W.PopEvents(E, 0), 0);
	HTS_CHECK_EQ(W.PopEvents(E, -4), 0);
	HTS_CHECK_EQ(W.PopEvents(nullptr, 8), 0);
	const int N = W.PopEvents(E, 8);
	HTS_CHECK_EQ(N, 8);
	for (int I = 1; I < N; ++I) HTS_CHECK(E[I].AbsTime >= E[I - 1].AbsTime - 400.0);
}

HTS_TEST(EnvState_PresetsAreTheTrailerLooks)
{
	for (int I = 0; I < static_cast<int>(Preset::Count); ++I)
	{
		const Preset P = static_cast<Preset>(I);
		const char* Name = PresetName(P);
		HTS_CHECK(std::strlen(Name) > 3 && std::strcmp(Name, "?") != 0);
		HTS_CHECK(PresetFromName(Name) == P);
	}
	HTS_CHECK(PresetFromName("golden hour") == Preset::GoldenHour);
	HTS_CHECK(PresetFromName("GOLDEN_HOUR") == Preset::GoldenHour);
	HTS_CHECK(PresetFromName("monsoon-dusk") == Preset::MonsoonDusk);
	HTS_CHECK(PresetFromName("nonsense") == Preset::Count);
	HTS_CHECK(PresetFromName(nullptr) == Preset::Count);
	HTS_CHECK(PresetFromName("") == Preset::Count);
	HTS_CHECK(std::strcmp(PresetName(Preset::Count), "?") == 0);
}

HTS_TEST(EnvState_EachPresetLooksAsNamed)
{
	SiteQuery Road = At(1200.0, 0.3);
	{
		World W;
		W.ApplyPreset(Preset::ClearNoon);
		const Look L = W.MakeLook(Road);
		const Sample S = W.SampleAt(Road);
		HTS_CHECK(L.SunElevDeg > 45.0);
		HTS_CHECK(L.CloudCover < 0.3 && S.RainMmH == 0.0 && S.VisibilityM > 15000.0);
		HTS_CHECK(S.Wetness < 0.05);
		HTS_CHECK(W.bFreezeTime);
	}
	{
		World W;
		W.ApplyPreset(Preset::GoldenHour);
		const Look L = W.MakeLook(Road);
		HTS_CHECK(L.SunElevDeg > 2.0 && L.SunElevDeg < 16.0);
		HTS_CHECK(L.SunKelvin < 4300.0);
		HTS_CHECK(L.CloudCover < 0.7);
		HTS_CHECK(L.Wetness > 0.02 && L.Wetness < 0.95);   // the road is still drying from the rain of the afternoon
		HTS_CHECK(L.SunAzDeg > 230.0);                     // low sun in the west
	}
	{
		World W;
		W.ApplyPreset(Preset::MonsoonDusk);
		const Look L = W.MakeLook(Road);
		const Sample S = W.SampleAt(Road);
		HTS_CHECK(L.SunElevDeg < 3.0 && L.SunElevDeg > -10.0);
		HTS_CHECK(S.RainMmH > 3.0 && L.Wetness > 0.9 && L.Puddle > 0.3);
		HTS_CHECK(S.bNeedHeadlights == 1);
		HTS_CHECK(L.CloudCover > 0.95);
	}
	{
		World W;
		W.ApplyPreset(Preset::ValleyFogDawn);
		const Sample V = W.SampleAt(At(700.0, 1.0));
		const Look L = W.MakeLook(At(700.0, 1.0));
		HTS_CHECK(L.SunElevDeg > -6.0 && L.SunElevDeg < 8.0);
		HTS_CHECK(V.FogAmount01 > 0.5 && V.VisibilityM < 300.0);
		HTS_CHECK(L.FogExtinctionPerM > 0.01);
	}
	{
		World W;
		W.ApplyPreset(Preset::SnowPass);
		const Sample S = W.SampleAt(At(2000.0));
		const Look L = W.MakeLook(At(2000.0));
		HTS_CHECK(S.TempC < 0.5);
		HTS_CHECK(L.SnowCover01 > 0.5);
		HTS_CHECK(L.Snow01 > 0.0 || S.SnowDepthM > 0.05);
		HTS_CHECK(S.GripScale < 0.45);
	}
	{
		World W;
		W.ApplyPreset(Preset::NightHeadlights);
		const Look L = W.MakeLook(Road);
		HTS_CHECK(L.SunElevDeg < -18.0);
		HTS_CHECK(L.bHeadlights == 1 && L.Darkness01 > 0.97);
		HTS_CHECK(L.StarVisibility01 > 0.5);
		HTS_CHECK(L.MoonIlluminated < 0.35 || L.MoonElevDeg < 0.0);   // a dark night: new moon or no moon in the sky
		HTS_CHECK(L.RainMmH == 0.0);
	}
	{
		World W;
		W.ApplyPreset(Preset::StormInCloud);
		const Look L = W.MakeLook(Road);
		HTS_CHECK(L.RainMmH > 8.0 && L.CloudThickness > 0.9);
		HTS_CHECK(W.CurrentDrivers().ThunderPerMin > 0.8);
	}
	{
		World W;
		W.ApplyPreset(Preset::OvercastWet);
		const Look L = W.MakeLook(Road);
		HTS_CHECK(L.CloudCover > 0.88 && L.Wetness > 0.3);
		HTS_CHECK(L.SunLux < 0.3 * 60000.0);
	}
}

HTS_TEST(EnvState_PresetsReplayExactly)
{
	for (int I = 0; I < static_cast<int>(Preset::Count); ++I)
	{
		Config C;
		C.Seed = 777;
		World A(C), B(C);
		B.SeekTo(Clock::FromDate(2026, 3, 3, 3.0));   // some other history first
		B.StepSim(4000.0);
		A.ApplyPreset(static_cast<Preset>(I));
		B.ApplyPreset(static_cast<Preset>(I));
		const Sample SA = A.SampleAt(At(1500.0)), SB = B.SampleAt(At(1500.0));
		HTS_CHECK(std::memcmp(&SA, &SB, sizeof(Sample)) == 0);
		const Look LA = A.MakeLook(At(1500.0)), LB = B.MakeLook(At(1500.0));
		HTS_CHECK(std::memcmp(&LA, &LB, sizeof(Look)) == 0);
	}
}

HTS_TEST(EnvState_FrozenPresetKeepsTheShot)
{
	World W;
	W.ApplyPreset(Preset::GoldenHour);
	const Look Before = W.MakeLook(At(1200.0));
	for (int I = 0; I < 600; ++I) W.Advance(1.0 / 60.0);
	const Look After = W.MakeLook(At(1200.0));
	HTS_CHECK(std::memcmp(&Before, &After, sizeof(Look)) == 0);
	W.bFreezeTime = false;   // the director lets the sun move: time-lapse a quarter hour in a few real seconds
	W.SetTimeScale(180.0);
	for (int I = 0; I < 300; ++I) W.Advance(1.0 / 60.0);   // five real seconds = fifteen minutes
	HTS_CHECK(W.MakeLook(At(1200.0)).SunElevDeg < Before.SunElevDeg - 2.0);
}

HTS_TEST(EnvState_FuzzNeverProducesANonFiniteNumber)
{
	const double NaN = std::numeric_limits<double>::quiet_NaN(), Inf = std::numeric_limits<double>::infinity();
	const double Nasty[] = { NaN, Inf, -Inf, 0.0, -1.0, 1e300, -1e300, 1e-300, 5000.0, -5000.0, 123.456 };
	World W = Fresh(7, 20, 12.0, Overrides());
	uint64_t R = HtsTest::G.Seed;
	auto Pick = [&]() { R = Mix64(R); return Nasty[R % (sizeof(Nasty) / sizeof(Nasty[0]))]; };
	for (int I = 0; I < 4000; ++I)
	{
		SiteQuery Q;
		Q.AltitudeM = Pick();
		Q.ValleyDepth01 = Pick();
		Q.Exposure01 = Pick();
		Q.XGame = Pick();
		Q.YGame = Pick();
		Q.bCovered = (R & 1) != 0;
		const Sample S = W.SampleAt(Q);
		HTS_REQUIRE(AllFinite(S));
		HTS_REQUIRE(S.GripScale >= 0.05 && S.GripScale <= 1.0);
		HTS_REQUIRE(S.VisibilityM > 0.0 && S.WindSpeedMs < 46.0);
		HTS_REQUIRE(AllFinite(W.MakeLook(Q)));
		if (I % 50 == 0)
		{
			Overrides O;
			O.bRegime = (R & 2) != 0;
			O.Forced = static_cast<Regime>(R % 9);   // even a regime value that does not exist
			O.Intensity01 = Pick();
			O.RainScale = Pick();
			O.CloudBias = Pick();
			O.TempOffsetC = Pick();
			O.FogBias = Pick();
			O.WindScale = Pick();
			W.SetOverrides(O);
			W.StepSim(Pick());
			W.Advance(Pick());
			W.SetTimeScale(Pick());
		}
	}
	// extreme dates
	for (double Abs : { -1e12, 1e12, 4.1e9, -4.1e9 })
	{
		W.SeekTo(Clock::FromAbsSeconds(Abs));
		HTS_REQUIRE(AllFinite(W.SampleAt(At(1000.0))));
		HTS_REQUIRE(AllFinite(W.MakeLook(At(1000.0))));
	}
	Site Bad;
	Bad.LatDeg = NaN;
	Bad.LonDeg = Inf;
	W.SetSite(Bad);
	HTS_CHECK(AllFinite(W.MakeLook(At(1000.0))));
}

HTS_TEST(EnvState_WorldIsACopyableSnapshot)
{
	World A = Fresh(7, 20, 15.0, Forced(Regime::Rain, 0.6));
	World B = A;
	A.StepSim(3600.0);
	const Sample SA = A.SampleAt(At(1000.0)), SB = B.SampleAt(At(1000.0));
	HTS_CHECK(SB.Wetness > 0.9 && SA.Wetness > 0.9);
	HTS_CHECK_NEAR(B.GetClock().Hour(), 15.0, 1e-6);   // the copy did not move
	B.StepSim(3600.0);
	const Sample SB2 = B.SampleAt(At(1000.0));
	HTS_CHECK(std::memcmp(&SA, &SB2, sizeof(Sample)) == 0);   // and walks the same road
}

// The light for the traffic: UHtsTrafficSubsystem::SetAmbient takes Daylight01 (0 night .. 1 full day), each driver switches his headlights at his own level between 0.25 and 0.45 (Hts::HeadlightsByLight)
HTS_TEST(EnvState_DaylightForTheTrafficFollowsTheSceneLight)
{
	HTS_CHECK_NEAR(DaylightFromSceneLux(0.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(DaylightFromSceneLux(0.05), 0.0, 1e-12);        // a moonless night
	HTS_CHECK_NEAR(DaylightFromSceneLux(120000.0), 1.0, 1e-12);    // a clear noon
	HTS_CHECK_NEAR(DaylightFromSceneLux(1e12), 1.0, 1e-12);
	// monotone in the light, always inside 0..1
	double Last = -1.0;
	for (double Lux = 0.01; Lux < 2e5; Lux *= 1.07)
	{
		const double D = DaylightFromSceneLux(Lux);
		HTS_CHECK(D >= Last - 1e-12 && D >= 0.0 && D <= 1.0);
		Last = D;
	}
	// hostile numbers never give a non-finite or out-of-range value (dark is the safe side: headlights on)
	for (double Bad : { std::numeric_limits<double>::quiet_NaN(), -std::numeric_limits<double>::infinity(), -5.0 })
	{
		const double D = DaylightFromSceneLux(Bad);
		HTS_CHECK(std::isfinite(D) && D >= 0.0 && D <= 1.0);
	}
	HTS_CHECK(DaylightFromSceneLux(std::numeric_limits<double>::infinity()) == 1.0);
	// a drive's drivers: the dusk of the trailer asks for lights, the clear noon does not, a monsoon noon (heavy overcast, thousands of lux) is still day
	SiteQuery Road = At(1200.0, 0.3);
	{
		World W;
		W.ApplyPreset(Preset::ClearNoon);
		HTS_CHECK(DaylightFromSceneLux(W.MakeLook(Road).SceneLux) > 0.95);
	}
	{
		World W;
		W.ApplyPreset(Preset::NightHeadlights);
		HTS_CHECK(DaylightFromSceneLux(W.MakeLook(Road).SceneLux) < 0.1);
	}
	{
		World W;
		W.ApplyPreset(Preset::MonsoonDusk);
		const double D = DaylightFromSceneLux(W.MakeLook(Road).SceneLux);
		HTS_CHECK(D < 0.5);   // dusk in the rain: the drivers have their lights on
	}
	{
		World W;
		W.ApplyPreset(Preset::OvercastWet);
		HTS_CHECK(DaylightFromSceneLux(W.MakeLook(Road).SceneLux) > 0.45);   // a grey day is a day: no driver switches the lights on for the light alone (the wet road and the rain are the weather's part)
	}
	// along a clear day the value rises through dawn and falls through dusk
	{
		World W = Fresh(10, 14, 3.0, Overrides());
		double Midnight = DaylightFromSceneLux(W.MakeLook(Road).SceneLux);
		W.SeekTo(Clock::FromDate(2026, 10, 14, 12.0));
		const double Noon = DaylightFromSceneLux(W.MakeLook(Road).SceneLux);
		HTS_CHECK(Midnight < 0.1 && Noon > 0.9);
	}
}

// The night exposure follows the headlamps: with the lights on the auto exposure window never goes more sensitive than the road a dipped beam lights (a 25 lux patch of dark asphalt is 0.8 cd/m2: EV100 1 shows it mid grey; at the
// starlight's -9 it was a white blob and the rest of the road black)
HTS_TEST(EnvState_NightExposureServesTheHeadlamps)
{
	double Last = -100.0;
	for (double Hour = 12.0; Hour <= 30.0; Hour += 0.25)   // noon to the next dawn
	{
		World W = Fresh(11, 9, std::fmod(Hour, 24.0), Forced(Regime::Clear));
		const Look L = W.MakeLook(At(1000.0));
		HTS_CHECK(std::isfinite(L.SuggestedEV100) && L.ExposureMinEV < L.SuggestedEV100 && L.SuggestedEV100 < L.ExposureMaxEV);
		if (L.bHeadlights) { HTS_CHECK(L.SuggestedEV100 >= 0.99); HTS_CHECK_NEAR(L.SuggestedEV100 - L.ExposureMinEV, 3.0, 1e-9); HTS_CHECK(L.ExposureMaxEV - L.SuggestedEV100 >= 1.4); }   // lights on: the centre is the lit road (EV 1), the window reaches 3 EV down (30 Oct: was 5, then 1: too dark in the cab; see EnvState_ANightWithLampsDoesNotBrightenTheDarkAHeadlampLitSceneIsNotWhite), no further: an unlit road stays dark (night A/B 2026-10-29: 9 EV down made a moonless night look like dusk)
		else { HTS_CHECK(L.SuggestedEV100 > 3.0); HTS_CHECK_NEAR(L.SuggestedEV100 - L.ExposureMinEV, 1.5, 1e-9); }   // lights off: bright enough that the plain formula and the narrow window apply
		(void)Last;
	}
	// the day is untouched: noon follows the light exactly
	World Noon = Fresh(6, 21, 12.2, Forced(Regime::Clear));
	const Look N = Noon.MakeLook(At(1000.0));
	HTS_CHECK_NEAR(N.SuggestedEV100, std::log2(N.SceneLux / 2.5), 1e-6);
	// a dark storm afternoon needs lights too and is exposed for them, not for the dark sky alone
	World Storm = Fresh(7, 20, 15.0, Forced(Regime::Storm, 1.0));
	const Look S = Storm.MakeLook(At(1000.0));
	HTS_CHECK(!S.bHeadlights || S.SuggestedEV100 >= 0.99);
}

// The natural night sky on the ground (31 Oct, TIMELINE #23; it replaced a design floor of 0.04 lux, "airglow plus a village's glow", which lit the off-beam ground of the
// corridor's night frames at about 0.05 lux, 50 times the natural sky): a moonless clear sky gives 0.8 mlux (the US National Park Service Night Skies Program's natural
// reference condition for moonless nights, horizontal illuminance) [S]; an overcast one about 0.1 mlux (clouds hide the stars and the airglow; orders-of-magnitude
// tables) [S2]. Zero by day, fading in through nautical twilight (the sun from -6 to -14 deg), never added on top of a real moon. A town's glow belongs only near towns (not in this sky term).
HTS_TEST(EnvState_TheMoonlessNightIsAsDarkAsTheNaturalSky)
{
	HTS_CHECK_NEAR(NightSkyClearLux, 0.0008, 1e-12);
	HTS_CHECK(NightSkyOvercastLux > 0.0 && NightSkyOvercastLux < NightSkyClearLux);
	World Noon = Fresh(6, 21, 12.2, Forced(Regime::Clear));
	HTS_CHECK_NEAR(Noon.MakeLook(At(1000.0)).GlowLux, 0.0, 1e-12);
	World Night = Fresh(11, 9, 23.0, Forced(Regime::Clear));
	const Look N = Night.MakeLook(At(1000.0));
	HTS_CHECK(N.GlowElevDeg > 30.0 && N.GlowElevDeg < 85.0);   // from above: the ground and the road are lit, the walls less
	int Moonless = 0;
	for (int Day = 1; Day <= 28; ++Day)
	{
		World Clear = Fresh(11, Day, 23.0, Forced(Regime::Clear)), Over = Fresh(11, Day, 23.0, Forced(Regime::Overcast));
		const Look C = Clear.MakeLook(At(1000.0)), O = Over.MakeLook(At(1000.0));
		const double MoonOnGround = C.MoonLux * std::max(0.0, std::sin(C.MoonElevDeg * 3.14159265358979 / 180.0));   // a moon under the horizon lights nothing
		HTS_CHECK(C.GlowLux >= 0.0 && C.GlowLux <= NightSkyClearLux + 1e-12 && std::isfinite(C.GlowLux));
		HTS_CHECK(C.GlowLux + MoonOnGround <= std::max(NightSkyClearLux, MoonOnGround) + 1e-12);   // the moon counts
		HTS_CHECK(O.GlowLux <= C.GlowLux + 1e-12);                                                   // cloud only darkens it
		if (C.MoonElevDeg < 0.0)
		{
			// a Clear regime still carries a little cloud, an Overcast one is not always a full deck: within the sourced span, cloud at least halving it
			++Moonless;
			HTS_CHECK_MSG(C.GlowLux >= 0.9 * NightSkyClearLux && C.GlowLux <= NightSkyClearLux + 1e-12, "clear moonless night " + std::to_string(C.GlowLux) + " lux");
			HTS_CHECK_MSG(O.GlowLux >= NightSkyOvercastLux - 1e-12 && O.GlowLux <= 0.5 * NightSkyClearLux, "overcast moonless night " + std::to_string(O.GlowLux) + " lux");
		}
	}
	HTS_CHECK(Moonless > 3);   // the month has moonless 11 pm skies to test
	for (double Hour = 16.0; Hour <= 21.0; Hour += 0.1)   // the dusk: none while the sun is above -6 deg, the night sky once it is under -14 deg (and no moon)
	{
		World W = Fresh(11, 9, Hour, Forced(Regime::Clear));
		const Look L = W.MakeLook(At(1000.0));
		HTS_CHECK(L.GlowLux >= 0.0 && L.GlowLux <= NightSkyClearLux + 1e-12 && std::isfinite(L.GlowLux));
		if (L.SunElevDeg > -6.0) HTS_CHECK_NEAR(L.GlowLux, 0.0, 1e-12);
		if (L.SunElevDeg < -14.0 && L.MoonElevDeg < 0.0) HTS_CHECK(L.GlowLux >= NightSkyOvercastLux - 1e-12);
	}
}

HTS_TEST(EnvState_ANightWithLampsDoesNotBrightenTheDarkAHeadlampLitSceneIsNotWhite)
{
	// 30 Oct (night A/B, exposure ladder claude_temp/sky_p5/sheets/exposure_ladder.png): the auto exposure may go down to ExposureMinEV. A surface of luminance L reaches white when L >= 1.2 * 2^EV (the engine's
	// exposure scale 1 / (1.2 * 2^EV100)). With the window 5 EV below the lit road (EV -4) white starts at 0.075 cd/m2: a verge 20 m ahead lit at 5 lx (2,012 cd) with an albedo of only 0.05 is white, so every
	// headlamp-lit surface clipped. Real night pictures under headlamps are exposed around EV 1 .. 3 (ISO 3200, f/2, 1/30 s is EV100 1.9): white starts at 2.4 .. 10 cd/m2. The floor is EV 0 (white at 1.2 cd/m2):
	// the cab and the road were black at EV 0, so the floor is EV -2 (white at 0.3 cd/m2): the refitted beam lights a verge 20 m aside with 2 .. 3 lx, an albedo of 0.25 or more clips it, a road at 0.06 .. 0.16 cd/m2 reads at 20-50 % of white.
	World W;
	W.ApplyPreset(Preset::NightHeadlights);
	const Look L = W.MakeLook(At(1000.0));
	HTS_REQUIRE(L.bHeadlights);
	HTS_CHECK(L.ExposureMinEV >= -2.01 && L.ExposureMinEV <= -1.99);   // -2: white at 0.3 cd/m2 (the ladder of 30 Oct, sheets/exposure_floor_ladder.png: EV 0 left the cab and the road black, -3 was readable but bright)
	const double WhiteCdM2 = 1.2 * std::pow(2.0, L.ExposureMinEV);
	const double VergeLux = 1320.0 / (20.0 * 20.0);   // after the UMTRI refit: the median lamp at 20 deg aside, 3 D, x1.16 = 820 .. 1,320 cd
	HTS_CHECK(WhiteCdM2 * HtsEnv::Pi / VergeLux > 0.25);   // the albedo a lit verge needs to clip at the darkest the exposure may get: above a dry soil (0.15 .. 0.25)
}

HTS_TEST(EnvState_AnOvercastDayRendersTheDiffuseLightTheCoreAdvertises)
{
	// 30 Oct (road's wet frames: OvercastWet at 10:30 was about two stops darker than the Bhowali overcast photo): the core sets the exposure from SceneLux = sun on the ground + SkyLux (19 klx under a thick overcast at 59 deg
	// sun), but the engine only lights the world with the sun light (cut to 3 % under the clouds) and a SkyLight that captures a sky atmosphere lit by that same cut sun: the diffuse light that makes an overcast day (15 klx)
	// was never put in the scene, the ground got a quarter of the light the exposure assumed. SkyDiffuseBoost is the factor the SkyLight (and the sky's luminance) needs so that the diffuse light rendered = SkyLux.
	World W;
	W.ApplyPreset(Preset::OvercastWet);
	const Look L = W.MakeLook(At(1000.0));
	const double SinSun = std::sin(L.SunElevDeg * HtsEnv::Pi / 180.0);
	const double Captured = SkyLux(L.SunElevDeg) * L.SunTopLux / 127500.0;       // what the capture of the sun-lit atmosphere gives
	HTS_CHECK_MSG(L.SkyDiffuseBoost > 4.0 && L.SkyDiffuseBoost <= 12.0, "boost " + std::to_string(L.SkyDiffuseBoost));
	HTS_CHECK_NEAR((L.SunLux * SinSun + L.SkyDiffuseBoost * Captured) / L.SceneLux, 1.0, 0.1);   // the light rendered is the light the exposure was set for
	World Clear;
	Clear.ApplyPreset(Preset::ClearNoon);
	const Look C = Clear.MakeLook(At(1000.0));
	HTS_CHECK_MSG(C.SkyDiffuseBoost >= 1.0 && C.SkyDiffuseBoost < 1.1, "clear noon boost " + std::to_string(C.SkyDiffuseBoost));   // a clear sky needs nothing
	World Night;
	Night.ApplyPreset(Preset::NightHeadlights);
	HTS_CHECK_EQ(Night.MakeLook(At(1000.0)).SkyDiffuseBoost, 1.0);               // no day light at night
	// break attempts: every preset, every hour, every cloud and fog: finite, at least 1, at most 12
	for (int P = 0; P < static_cast<int>(Preset::Count); ++P)
	{
		World X;
		X.ApplyPreset(static_cast<Preset>(P));
		for (double Hour = 0.0; Hour < 24.0; Hour += 1.5)
		{
			X.SeekTo(Clock::FromDate(2026, 8, 10, Hour));
			const double B = X.MakeLook(At(1000.0)).SkyDiffuseBoost;
			HTS_CHECK_MSG(std::isfinite(B) && B >= 1.0 && B <= 12.0, "preset " + std::to_string(P) + " hour " + std::to_string(Hour) + ": " + std::to_string(B));
		}
	}
}

HTS_TEST(EnvState_AStormCanRainBelowItsCloudOrInIt)
{
	// 30 Oct (head): both are real Himalayan situations. StormInCloud (the old StormAfternoon): the regime's cloud base is 1,100 m a.s.l., a road at 1,600 m is in the cloud: fog 40 m in its heart, 44 m of sight.
	// StormBelowCloud: a convective storm over the valley with its base 1,000 m above the road (monsoon cloud bases are 500 .. 1,000 m above ground in lidar at Pune and under 2 km in aircraft data; nothing specific to Kumaon
	// was found: class E, see Docs/WEATHER_SYSTEM.md), the rain falls under it and the sight is the rain's own: a few hundred metres at 70 mm/h.
	HTS_CHECK(PresetFromName("StormInCloud") == Preset::StormInCloud);
	HTS_CHECK(PresetFromName("StormAfternoon") == Preset::StormInCloud);          // the old name keeps working (road's scripts, the level's enum)
	HTS_CHECK(PresetFromName("storm_below_cloud") == Preset::StormBelowCloud);
	HTS_CHECK(std::string(PresetName(Preset::StormInCloud)) == "StormInCloud" && std::string(PresetName(Preset::StormBelowCloud)) == "StormBelowCloud");
	const SiteQuery Road = At(1600.0, 0.3);
	World In;
	In.ApplyPreset(Preset::StormInCloud);
	const Sample SIn = In.SampleAt(Road);
	const Look LIn = In.MakeLook(Road);
	HTS_CHECK_MSG(SIn.VisibilityM < 100.0 && SIn.FogAmount01 > 0.8 && LIn.CloudImmersion01 > 0.5, "in cloud: vis " + std::to_string(SIn.VisibilityM) + " m, fog " + std::to_string(SIn.FogAmount01));
	World Below;
	Below.ApplyPreset(Preset::StormBelowCloud);
	const Sample SB = Below.SampleAt(Road);
	const Look LB = Below.MakeLook(Road);
	HTS_CHECK_MSG(SB.RainMmH > 25.0, "rain " + std::to_string(SB.RainMmH));
	HTS_CHECK_MSG(SB.FogAmount01 < 0.3 && SB.VisibilityM > 250.0 && SB.VisibilityM < 1500.0, "below cloud: vis " + std::to_string(SB.VisibilityM) + " m, fog " + std::to_string(SB.FogAmount01));
	HTS_CHECK_NEAR(LB.CloudBaseM, 1600.0 + 1000.0, 1.0);                           // above the road, whatever the road's altitude
	HTS_CHECK(LB.CloudImmersion01 < 0.01);
	HTS_CHECK_NEAR(Below.MakeLook(At(300.0)).CloudBaseM, 300.0 + 1000.0, 1.0);
	HTS_CHECK(Below.CurrentDrivers().ThunderPerMin > 0.8 && LB.CloudThickness > 0.9);    // still a thunderstorm
	// break attempts: a hostile base above ground is ignored (the regime's own base), every altitude finite
	for (const double Base : { std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(), -500.0, 0.0, 1e300 })
	{
		World X;
		Overrides O = Below.GetOverrides();
		O.CloudBaseAboveGroundM = Base;
		X.SetOverrides(O);
		for (double Alt = -500.0; Alt <= 9000.0; Alt += 500.0)
		{
			const Look L = X.MakeLook(At(Alt));
			HTS_CHECK(std::isfinite(L.CloudBaseM) && std::isfinite(L.CloudImmersion01) && std::isfinite(L.VisibilityM));
		}
	}
}

HTS_TEST(EnvState_AnOvercastSkyLightsInNeutralGreyNotBlue)
{
	// 30 Oct (road's corridor frames and the Lansdowne monsoon photo): with SkyDiffuseBoost the overcast light came out blue, because the engine's sky is the clear atmosphere (Rayleigh blue, a clear blue sky is 12,000 .. 27,000 K)
	// scaled up. Overcast daylight is about 6,500 .. 7,000 K (uniform overcast 7,000 K, overcast daylight 6,500 K: colour temperature tables). SkyDiffuseTint turns the sky light and the sky dome from the engine's
	// clear-sky colour (taken as 15,000 K, class E) to 6,750 K in proportion to the cloud's attenuation, keeping the luminance (Rec.709 Y = 1).
	auto Y = [](const Look& L) { return 0.2126 * L.SkyDiffuseTint[0] + 0.7152 * L.SkyDiffuseTint[1] + 0.0722 * L.SkyDiffuseTint[2]; };
	World Over;
	Over.ApplyPreset(Preset::OvercastWet);
	const Look O = Over.MakeLook(At(1000.0));
	HTS_CHECK_NEAR(Y(O), 1.0, 0.01);
	HTS_CHECK_MSG(O.SkyDiffuseTint[0] > 1.1 && O.SkyDiffuseTint[2] < 0.8, "overcast tint " + std::to_string(O.SkyDiffuseTint[0]) + " " + std::to_string(O.SkyDiffuseTint[1]) + " " + std::to_string(O.SkyDiffuseTint[2]));   // warmer: less blue, more red
	World Clear;
	Clear.ApplyPreset(Preset::ClearNoon);
	const Look C = Clear.MakeLook(At(1000.0));
	for (int K = 0; K < 3; ++K) HTS_CHECK_NEAR(C.SkyDiffuseTint[K], 1.0, 0.05);   // a clear sky keeps its own blue
	World Night;
	Night.ApplyPreset(Preset::NightHeadlights);
	const Look N = Night.MakeLook(At(1000.0));
	for (int K = 0; K < 3; ++K) HTS_CHECK_EQ(N.SkyDiffuseTint[K], 1.0);
	for (int P = 0; P < static_cast<int>(Preset::Count); ++P)                       // break attempts: every preset and hour, finite, luminance kept, never a negative channel
	{
		World X;
		X.ApplyPreset(static_cast<Preset>(P));
		for (double Hour = 0.0; Hour < 24.0; Hour += 1.5)
		{
			X.SeekTo(Clock::FromDate(2026, 8, 10, Hour));
			const Look L = X.MakeLook(At(1000.0));
			HTS_CHECK(std::isfinite(Y(L)) && std::fabs(Y(L) - 1.0) < 0.01 && L.SkyDiffuseTint[0] > 0.0 && L.SkyDiffuseTint[1] > 0.0 && L.SkyDiffuseTint[2] > 0.0);
		}
	}
}

HTS_TEST(EnvState_TheFogScattersForwardAsWaterDropletsDo)
{
	// 31 Oct (the headlamps in fog and rain): the volumetric fog's Henyey-Greenstein phase is the one of water droplets in the visible: g 0.83 .. 0.87
	// for spheres, about 97 % of the light scattered forward of 90 deg (Kokhanovsky, "Optical properties of terrestrial clouds", sec. 3.1.4 / 3.2.4).
	// The engine's default (0.2) sends a third back to a driver behind his own lamps: the white wall of the first rain frames.
	const auto Backward = [](double G) { return (1.0 - G * G) / (2.0 * G) * (1.0 / std::sqrt(1.0 + G * G) - 1.0 / (1.0 + G)); };   // the HG phase integrated over 90 .. 180 deg
	HTS_CHECK(FogDropletPhaseG >= 0.83 && FogDropletPhaseG <= 0.87);
	HTS_CHECK_MSG(Backward(FogDropletPhaseG) >= 0.02 && Backward(FogDropletPhaseG) <= 0.04, "backward share " + std::to_string(Backward(FogDropletPhaseG)));
	HTS_CHECK(Backward(0.2) > 0.3);   // the engine's default
}
