#include "HtsTest.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "Vehicle/Core/HtsVehSurface.h"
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

	void RunFor(World& W, double Seconds, double Step = 60.0)
	{
		for (double T = 0.0; T < Seconds; T += Step) W.StepSim(std::min(Step, Seconds - T));
	}
}

HTS_TEST(EnvSurface_ADryWorldStaysDry)
{
	World W = Fresh(10, 12, 12.0, Forced(Regime::Clear));
	for (double A : { 300.0, 1000.0, 2000.0, 3500.0 })
	{
		const Surface S = W.SurfaceAt(A);
		HTS_CHECK(S.Wetness < 0.01);
		HTS_CHECK(S.Puddle < 0.01);
		HTS_CHECK(S.SnowM < 0.001);
		HTS_CHECK(S.Ice < 0.01);
	}
}

HTS_TEST(EnvSurface_RainWetsTheRoadInMinutes)
{
	World W = Fresh(7, 10, 12.0, Forced(Regime::Clear));
	W.SetOverrides(Forced(Regime::Rain, 0.5));
	double Prev = 0.0;
	double TWet = -1.0;
	for (int Min = 1; Min <= 30; ++Min)
	{
		W.StepSim(60.0);
		const double Wet = W.SurfaceAt(1000.0).Wetness;
		HTS_REQUIRE(Wet >= Prev - 1e-4);   // rain only wets (the film tracks the gusts by a hair when it is full)
		Prev = Wet;
		if (TWet < 0.0 && Wet > 0.9) TWet = Min;
	}
	HTS_CHECK(TWet > 0.0 && TWet <= 12.0);   // soaked within a few minutes of steady rain
	HTS_CHECK(Prev > 0.97);
}

HTS_TEST(EnvSurface_DryingTakesMinutesInSunAndHoursInTheColdNight)
{
	// noon sun in June: a soaked road dries in well under an hour
	World Sun = Fresh(6, 10, 11.0, Forced(Regime::Clear));
	Sun.SeekWithHistory(Clock::FromDate(2026, 6, 10, 11.0), Forced(Regime::Rain, 0.7), 0.0);
	HTS_CHECK(Sun.SurfaceAt(1000.0).Wetness > 0.95);
	RunFor(Sun, 3600.0);
	HTS_CHECK(Sun.SurfaceAt(1000.0).Wetness < 0.12);
	// a December night, overcast and humid: still wet after six hours
	Overrides Cloudy = Forced(Regime::Overcast);
	World Night = Fresh(12, 10, 20.0, Cloudy);
	Night.SeekWithHistory(Clock::FromDate(2026, 12, 10, 20.0), Forced(Regime::Rain, 0.7), 0.0);
	HTS_CHECK(Night.SurfaceAt(1000.0).Wetness > 0.95);
	RunFor(Night, 6.0 * 3600.0, 300.0);
	HTS_CHECK(Night.SurfaceAt(1000.0).Wetness > 0.5);
}

HTS_TEST(EnvSurface_StepSizeDoesNotChangeTheResult)
{
	// time-lapse stability: one hour of rain then one hour of sun, in 0.1 s steps, 1 s steps, 30 s steps and 600 s steps
	auto Run = [](double Step) {
		World W = Fresh(7, 10, 11.0, Forced(Regime::Clear));
		W.SetOverrides(Forced(Regime::Rain, 0.6));
		for (double T = 0.0; T < 3600.0; T += Step) W.StepSim(Step);
		W.SetOverrides(Forced(Regime::Fair));
		for (double T = 0.0; T < 3600.0; T += Step) W.StepSim(Step);
		return W.SurfaceAt(1000.0);
	};
	const Surface A = Run(0.1), B = Run(1.0), C = Run(30.0), D = Run(600.0);
	HTS_CHECK_NEAR(A.Wetness, B.Wetness, 0.01);
	HTS_CHECK_NEAR(A.Wetness, C.Wetness, 0.02);
	HTS_CHECK_NEAR(A.Wetness, D.Wetness, 0.06);
	HTS_CHECK_NEAR(A.Puddle, C.Puddle, 0.02);
	HTS_CHECK(std::isfinite(D.Wetness) && D.Wetness >= 0.0 && D.Wetness <= 1.0);
}

HTS_TEST(EnvSurface_PuddlesNeedHeavyRainAndOutlastTheWetFilm)
{
	World Light = Fresh(7, 10, 8.0, Forced(Regime::Clear));
	Light.SetOverrides(Forced(Regime::LightRain, 1.0));
	RunFor(Light, 3.0 * 3600.0, 120.0);
	HTS_CHECK(Light.SurfaceAt(1000.0).Wetness > 0.9);
	HTS_CHECK(Light.SurfaceAt(1000.0).Puddle < 0.05);   // drizzle wets the road but leaves no standing water

	World Heavy = Fresh(7, 10, 8.0, Forced(Regime::Clear));
	Heavy.SetOverrides(Forced(Regime::Storm, 0.8));
	RunFor(Heavy, 3600.0, 60.0);
	HTS_CHECK(Heavy.SurfaceAt(1000.0).Puddle > 0.6);
	// after the storm the film dries first and the puddles stay for hours
	Heavy.SetOverrides(Forced(Regime::Cloudy));
	RunFor(Heavy, 2.0 * 3600.0, 120.0);
	const Surface S = Heavy.SurfaceAt(1000.0);
	HTS_CHECK(S.Puddle > 0.25);
	HTS_CHECK(S.Puddle > S.Wetness);
}

HTS_TEST(EnvSurface_SnowLineRisesWithAltitudeAndSnowMelts)
{
	Overrides Cold = Forced(Regime::Rain, 0.5);
	Cold.TempOffsetC = -6.0;
	World W = Fresh(1, 15, 6.0, Forced(Regime::Clear));
	W.SetOverrides(Cold);
	RunFor(W, 6.0 * 3600.0, 300.0);
	const double S500 = W.SurfaceAt(500.0).SnowM, S1500 = W.SurfaceAt(1500.0).SnowM, S2500 = W.SurfaceAt(2500.0).SnowM, S3500 = W.SurfaceAt(3500.0).SnowM;
	if (HtsTest::G.bVerbose) std::printf("    snow m: 500 m %.3f, 1500 m %.3f, 2500 m %.3f, 3500 m %.3f\n", S500, S1500, S2500, S3500);
	HTS_CHECK(S500 < S1500);
	HTS_CHECK(S500 < S2500 && S500 <= S3500);
	HTS_CHECK(S2500 > 0.05);
	HTS_CHECK(S3500 > 0.05);
	HTS_CHECK(S3500 <= 2.0);   // the model caps the depth
	// the wet film turns to snow where it snows: no soaked road under the snowfall at 3,500 m
	HTS_CHECK(W.SurfaceAt(3500.0).Wetness < 0.9);
	// warm weather melts it in a few days, depth never negative
	Overrides Warm = Forced(Regime::Clear);
	Warm.TempOffsetC = 8.0;
	W.SetOverrides(Warm);
	double Prev = W.SurfaceAt(2500.0).SnowM;
	for (int H = 0; H < 72; ++H)
	{
		RunFor(W, 3600.0, 600.0);
		const double Now = W.SurfaceAt(2500.0).SnowM;
		HTS_REQUIRE(Now >= 0.0 && Now <= Prev + 1e-9);
		Prev = Now;
	}
	HTS_CHECK(Prev < 0.02);
}

HTS_TEST(EnvSurface_BlackIceOnAWetFreezingRoad)
{
	Overrides O = Forced(Regime::Overcast);
	O.TempOffsetC = -10.0;
	World W = Fresh(1, 15, 2.0, Forced(Regime::Clear));
	W.SeekWithHistory(Clock::FromDate(2026, 1, 15, 2.0), Forced(Regime::LightRain, 0.5), 0.0);   // wet, then a freezing night
	W.SetOverrides(O);
	RunFor(W, 2.0 * 3600.0, 120.0);
	SiteQuery Q;
	Q.AltitudeM = 1500.0;
	const Sample S = W.SampleAt(Q);
	HTS_CHECK(S.TempC < -2.0);
	HTS_CHECK(S.Ice01 > 0.4 || S.SnowCover01 > 0.5);
	HTS_CHECK(S.GripScale < 0.5);
	HTS_CHECK(S.bFreezing == 1);
}

HTS_TEST(EnvSurface_GripAgreesWithTheVehicleCoreWetFactor)
{
	// integration with the physics core: on an asphalt road with no snow, ice or puddle the grip scale is HtsVeh::WetMu(asphalt, wetness) / dry mu
	World W = Fresh(7, 10, 11.0, Forced(Regime::Clear));
	W.SetOverrides(Forced(Regime::LightRain, 0.3));
	for (int Step = 0; Step < 40; ++Step)
	{
		W.StepSim(15.0);
		SiteQuery Q;
		Q.AltitudeM = 1000.0;
		const Sample S = W.SampleAt(Q);
		const double Expect = HtsVeh::WetMu(HtsVeh::Surface::AsphaltDry, S.Wetness) / HtsVeh::SurfaceOf(HtsVeh::Surface::AsphaltDry).Mu;
		HTS_REQUIRE(S.Puddle < 0.02 && S.SnowDepthM == 0.0);
		HTS_REQUIRE(std::fabs(S.GripScale - Expect) < 0.01);
	}
	// a soaked road with standing water is a little worse than the table's wet asphalt, never better
	World H = Fresh(7, 10, 11.0, Forced(Regime::Clear));
	H.SetOverrides(Forced(Regime::Storm, 0.9));
	RunFor(H, 3600.0);
	SiteQuery Q;
	Q.AltitudeM = 1000.0;
	const Sample S = H.SampleAt(Q);
	HTS_CHECK(S.Puddle > 0.5);
	HTS_CHECK(S.GripScale <= HtsVeh::WetMu(HtsVeh::Surface::AsphaltDry, S.Wetness) + 1e-9);
	HTS_CHECK(S.GripScale > 0.45);
	// the dry value is exactly 1
	World D = Fresh(10, 12, 12.0, Forced(Regime::Clear));
	HTS_CHECK_NEAR(D.SampleAt(Q).GripScale, 1.0, 1e-3);
}

HTS_TEST(EnvSurface_GripNeverLeavesItsRange)
{
	World W = Fresh(1, 15, 3.0, Forced(Regime::Clear));
	for (int I = 0; I < 200; ++I)
	{
		Overrides O = Forced(static_cast<Regime>(I % 7), (I % 5) * 0.25);
		O.TempOffsetC = -15.0 + (I % 7) * 5.0;
		W.SetOverrides(O);
		W.StepSim(900.0);
		for (double A : { -200.0, 500.0, 2000.0, 4500.0 })
		{
			SiteQuery Q;
			Q.AltitudeM = A;
			const Sample S = W.SampleAt(Q);
			HTS_REQUIRE(S.GripScale >= 0.05 && S.GripScale <= 1.0);
			HTS_REQUIRE(S.Wetness >= 0.0 && S.Wetness <= 1.0 && S.Puddle >= 0.0 && S.Puddle <= 1.0 && S.Ice01 >= 0.0 && S.Ice01 <= 1.0);
			HTS_REQUIRE(S.SnowDepthM >= 0.0 && S.SnowDepthM <= 2.0);
		}
	}
}

HTS_TEST(EnvSurface_FrozenSurfacesStayWhileTheClockRuns)
{
	World W = Fresh(7, 10, 11.0, Forced(Regime::Clear));
	W.SetOverrides(Forced(Regime::Rain, 0.6));
	RunFor(W, 900.0);
	const double Wet = W.SurfaceAt(1000.0).Wetness;
	W.bFreezeSurfaces = true;
	W.SetOverrides(Forced(Regime::Clear));
	RunFor(W, 3.0 * 3600.0, 300.0);
	HTS_CHECK_EQ(W.SurfaceAt(1000.0).Wetness, Wet);
	HTS_CHECK(W.GetClock().Hour() > 13.9);   // the clock ran
}

HTS_TEST(EnvSurface_AFrozenClockStillWetsTheRoad)
{
	// 30 Oct (the head): a frozen clock holds the sun and the hour, not the road. A shot at a fixed night hour in which the rain starts gets a wet road, as a running clock would give it.
	Config C;
	C.TimeScale = 15.0;
	World W(C);
	W.SetOverrides(Forced(Regime::Clear));
	W.SeekTo(Clock::FromDate(2026, 11, 9, 22.0));
	W.bFreezeTime = true;
	HTS_CHECK(W.SurfaceAt(1000.0).Wetness < 0.01);
	const Clock Before = W.GetClock();
	const double Sun0 = W.CurrentSun().ElevDeg;
	W.SetOverrides(Forced(Regime::Rain, 1.0));
	for (int I = 0; I < 400; ++I) W.Advance(0.1);        // 40 real seconds = 10 minutes of weather
	HTS_CHECK(W.SurfaceAt(1000.0).Wetness > 0.95);
	HTS_CHECK(W.MistLevel() > 0.5);                       // the mist of the rain builds too
	HTS_CHECK_EQ(W.GetClock().Day, Before.Day);
	HTS_CHECK_EQ(W.GetClock().SecOfDay, Before.SecOfDay);  // the hour did not move
	HTS_CHECK_EQ(W.CurrentSun().ElevDeg, Sun0);            // nor the sun
	W.bFreezeSurfaces = true;                              // and the explicit hold still holds
	const double Wet = W.SurfaceAt(1000.0).Wetness;
	W.SetOverrides(Forced(Regime::Clear));
	for (int I = 0; I < 2000; ++I) W.Advance(0.1);
	HTS_CHECK_EQ(W.SurfaceAt(1000.0).Wetness, Wet);
}

HTS_TEST(EnvSurface_SettleIsTheSteadyStateOfTheStepModel)
{
	// one model, not two numbers: SettleSurfaces() must land where an endless spell of the same weather stepped by the film model lands (a standing clock keeps the weather of the moment constant)
	for (const double Intensity : { 0.3, 0.6, 1.0 })
	{
		auto Make = [&]()
		{
			Config C;
			C.TimeScale = 3000.0;                           // 0.1 real seconds = 5 minutes
			World W(C);
			W.SetOverrides(Forced(Regime::Clear));
			W.SeekTo(Clock::FromDate(2026, 8, 10, 14.0));
			W.bFreezeTime = true;
			W.SetOverrides(Forced(Regime::Rain, Intensity));
			return W;
		};
		World Stepped = Make(), Settled = Make();
		for (int I = 0; I < 600; ++I) Stepped.Advance(0.1);   // 50 hours of that weather
		Settled.SettleSurfaces();
		for (const double Alt : { 500.0, 1000.0, 1600.0 })
		{
			const Surface A = Settled.SurfaceAt(Alt), B = Stepped.SurfaceAt(Alt);
			HTS_CHECK_NEAR(A.Wetness, B.Wetness, 0.01);
			HTS_CHECK_NEAR(A.Puddle, B.Puddle, 0.03);
		}
	}
	// settled dry: a clear sky leaves no film; settling twice changes nothing; the clock and the snow stay
	World W = Fresh(8, 10, 14.0, Forced(Regime::Rain, 1.0));
	const Clock At = W.GetClock();
	W.SetOverrides(Forced(Regime::Clear));
	W.SettleSurfaces();
	HTS_CHECK(W.SurfaceAt(1000.0).Wetness < 0.001);
	const Surface Once = W.SurfaceAt(1000.0);
	W.SettleSurfaces();
	HTS_CHECK_EQ(W.SurfaceAt(1000.0).Wetness, Once.Wetness);
	HTS_CHECK_EQ(W.GetClock().SecOfDay, At.SecOfDay);
	World Snowy = Fresh(1, 18, 10.0, Forced(Regime::LightRain, 1.0));
	Snowy.SetOverrides(Forced(Regime::LightRain, 1.0));
	const double Snow = Snowy.SurfaceAt(3000.0).SnowM;
	Snowy.SettleSurfaces();
	HTS_CHECK_EQ(Snowy.SurfaceAt(3000.0).SnowM, Snow);
}

HTS_TEST(EnvSurface_ARainingPresetStartsOnASoakedRoad)
{
	// a preset that rains is "it has been raining like this for a while": the road sits at the film model's steady state at once
	for (const Preset P : { Preset::MonsoonDusk, Preset::StormAfternoon })
	{
		World W;
		W.ApplyPreset(P);
		const Surface S = W.SurfaceAt(1000.0);
		HTS_CHECK(S.Wetness > 0.97);
		HTS_CHECK(S.Puddle > 0.3);
		World Twin;
		Twin.ApplyPreset(P);
		Twin.SettleSurfaces();                              // already settled: settling again moves nothing
		HTS_CHECK_NEAR(Twin.SurfaceAt(1000.0).Wetness, S.Wetness, 1e-9);
		HTS_CHECK_NEAR(Twin.SurfaceAt(1000.0).Puddle, S.Puddle, 1e-9);
	}
	World Night;                                            // a preset with a designed road history keeps it: the road dried 6 hours ago
	Night.ApplyPreset(Preset::NightHeadlights);
	HTS_CHECK(Night.SurfaceAt(1000.0).Wetness < 0.5);
}

HTS_TEST(EnvSurface_BreakAttemptsSettleAndTheStandingClock)
{
	// break attempts: hostile intensities, a zero and a huge time scale, a thousand edits in one frozen second, settling at every altitude: nothing leaves 0 .. 1 or turns into NaN
	const double NaN = std::numeric_limits<double>::quiet_NaN(), Inf = std::numeric_limits<double>::infinity();
	for (const double Scale : { 0.0, 1.0, 100000.0 })
	{
		Config C;
		C.TimeScale = Scale;
		World W(C);
		W.SeekTo(Clock::FromDate(2026, 7, 20, 12.0));
		W.bFreezeTime = true;
		for (const double Intensity : { NaN, Inf, -Inf, -5.0, 1e300, 0.5 })
		{
			W.SetOverrides(Forced(Regime::Storm, Intensity));
			W.SettleSurfaces();
			for (int I = 0; I < 50; ++I) W.Advance(0.1);
			for (double Alt = -500.0; Alt <= 5000.0; Alt += 250.0)
			{
				const Surface S = W.SurfaceAt(Alt);
				HTS_CHECK(std::isfinite(S.Wetness) && S.Wetness >= 0.0 && S.Wetness <= 1.0);
				HTS_CHECK(std::isfinite(S.Puddle) && S.Puddle >= 0.0 && S.Puddle <= 1.0);
				HTS_CHECK(std::isfinite(S.SnowM) && S.SnowM >= 0.0 && std::isfinite(S.Ice));
			}
		}
	}
	World W;
	W.ApplyPreset(Preset::GoldenHour);
	const double Wet = W.SurfaceAt(1000.0).Wetness;
	for (int I = 0; I < 1000; ++I) { W.Advance(0.001); }   // untouched frozen preset: the road keeps the composed look
	HTS_CHECK_EQ(W.SurfaceAt(1000.0).Wetness, Wet);
}
