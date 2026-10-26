#include "HtsTest.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include "World/Core/HtsEnvMath.h"
#include "World/Core/HtsEnvWeather.h"

using namespace HtsEnv;

namespace
{
	double AbsOf(int Y, int M, int D, double H) { return Clock::FromDate(Y, M, D, H).AbsSeconds(); }

	bool SameDrivers(const Drivers& A, const Drivers& B)
	{
		return A.Now == B.Now && A.Before == B.Before && A.Blend == B.Blend && A.CloudCover == B.CloudCover && A.RainMmH == B.RainMmH && A.ThunderPerMin == B.ThunderPerMin
			&& A.WindScale == B.WindScale && A.Humidity == B.Humidity && A.CloudBaseM == B.CloudBaseM && A.FogDay01 == B.FogDay01;
	}

	/** Statistics of one month over several years: share of blocks raining, mean cloud, number of blocks. */
	struct MonthStats
	{
		double RainShare = 0.0, MeanCloud = 0.0, StormAfternoon = 0.0, StormMorning = 0.0, MeanRunBlocks = 0.0;
		int Blocks = 0;
		int BigJumps = 0, Transitions = 0;
	};

	MonthStats Collect(uint64_t Seed, int Month, int Years)
	{
		Weather W(Seed);
		MonthStats S;
		int Rainy = 0;
		double Cloud = 0.0;
		int Runs = 0, RunLen = 0, InRun = 0;
		for (int Y = 0; Y < Years; ++Y)
		{
			const int64_t First = static_cast<int64_t>(std::floor(AbsOf(2026 + Y, Month, 1, 0.0) / Weather::BlockS));
			const int64_t Last = static_cast<int64_t>(std::floor(AbsOf(2026 + Y, Month, DaysInMonth(2026 + Y, Month), 23.9) / Weather::BlockS));
			Regime Prev = W.RegimeOfBlock(First);
			for (int64_t B = First; B <= Last; ++B)
			{
				const Regime R = W.RegimeOfBlock(B);
				const bool bRain = R == Regime::LightRain || R == Regime::Rain || R == Regime::Storm;
				++S.Blocks;
				if (bRain) ++Rainy;
				Cloud += W.At((B + 0.5) * Weather::BlockS).CloudCover;
				const double Hour = std::fmod((B + 0.5) * Weather::BlockS / 3600.0, 24.0);
				if (R == Regime::Storm) { if (Hour >= 12.0 && Hour <= 21.0) S.StormAfternoon += 1.0; else if (Hour < 9.0) S.StormMorning += 1.0; }
				if (B > First)
				{
					++S.Transitions;
					if (std::abs(static_cast<int>(R) - static_cast<int>(Prev)) >= 5) ++S.BigJumps;
				}
				if (bRain) { ++RunLen; InRun = 1; }
				else if (InRun) { ++Runs; S.MeanRunBlocks += RunLen; RunLen = 0; InRun = 0; }
				Prev = R;
			}
		}
		S.RainShare = static_cast<double>(Rainy) / std::max(1, S.Blocks);
		S.MeanCloud = Cloud / std::max(1, S.Blocks);
		S.MeanRunBlocks = Runs ? S.MeanRunBlocks / Runs : 0.0;
		return S;
	}
}

HTS_TEST(EnvWeather_StationaryDistributionsAddUpAndFollowTheClimate)
{
	for (int M = 1; M <= 12; ++M)
		for (double H : { 1.5, 7.5, 13.5, 19.5 })
		{
			double P[7];
			Weather::Stationary(ClimateOfMonth(M), H, P);
			double Sum = 0.0;
			for (int I = 0; I < 7; ++I) { HTS_REQUIRE(P[I] >= 0.0 && P[I] <= 1.0); Sum += P[I]; }
			HTS_CHECK_NEAR(Sum, 1.0, 1e-9);
		}
	// the rain share of the distribution is the rain fraction of the month (averaged over the day)
	for (int M : { 1, 7, 11 })
	{
		double Rain = 0.0;
		for (int B = 0; B < 8; ++B)
		{
			double P[7];
			Weather::Stationary(ClimateOfMonth(M), B * 3.0 + 1.5, P);
			Rain += (P[4] + P[5] + P[6]) / 8.0;
		}
		HTS_CHECK_NEAR(Rain, ClimateOfMonth(M).RainFraction, 0.012);
	}
	double Aft[7], Mor[7];
	Weather::Stationary(ClimateOfMonth(7), 16.5, Aft);
	Weather::Stationary(ClimateOfMonth(7), 4.5, Mor);
	HTS_CHECK(Aft[6] > 2.0 * Mor[6]);   // storms build up in the afternoon
}

HTS_TEST(EnvWeather_SameSeedSameWeatherAnyOrder)
{
	const double T0 = AbsOf(2026, 7, 10, 0.0);
	std::vector<double> Times;
	for (int I = 0; I < 3000; ++I) Times.push_back(T0 + I * 97.0);   // about three days
	Weather A(42);
	std::vector<Drivers> Forward;
	for (double T : Times) Forward.push_back(A.At(T));
	Weather B(42);   // fresh object, reverse order: nothing may depend on what was asked before
	for (int I = static_cast<int>(Times.size()) - 1; I >= 0; --I) HTS_REQUIRE(SameDrivers(B.At(Times[I]), Forward[I]));
	Weather C(42);   // and a shuffled order
	for (size_t K = 0; K < Times.size(); ++K)
	{
		const size_t I = (K * 7919) % Times.size();
		HTS_REQUIRE(SameDrivers(C.At(Times[I]), Forward[I]));
	}
}

HTS_TEST(EnvWeather_DifferentSeedsDiffer)
{
	int Different = 0;
	Weather A(1), B(2);
	for (int I = 0; I < 200; ++I)
	{
		const double T = AbsOf(2026, 7, 1, 0.0) + I * 3.0 * 3600.0;
		if (A.RegimeOfBlock(static_cast<int64_t>(T / Weather::BlockS)) != B.RegimeOfBlock(static_cast<int64_t>(T / Weather::BlockS))) ++Different;
	}
	HTS_CHECK(Different > 30);
}

HTS_TEST(EnvWeather_ClimatologyFollowsTheMonth)
{
	const MonthStats Jul = Collect(7, 7, 8), Dec = Collect(7, 12, 8), Nov = Collect(7, 11, 8);
	if (HtsTest::G.bVerbose) std::printf("    July rain %.3f cloud %.3f | Dec rain %.3f cloud %.3f | Nov cloud %.3f\n", Jul.RainShare, Jul.MeanCloud, Dec.RainShare, Dec.MeanCloud, Nov.MeanCloud);
	HTS_CHECK(Jul.RainShare > 0.25 && Jul.RainShare < 0.5);
	HTS_CHECK(Dec.RainShare < 0.09);
	HTS_CHECK(Jul.MeanCloud > 0.70);
	HTS_CHECK(Nov.MeanCloud < 0.30);
	HTS_CHECK(Dec.MeanCloud < Jul.MeanCloud - 0.4);
}

HTS_TEST(EnvWeather_StormsPreferTheAfternoon)
{
	double Aft = 0.0, Mor = 0.0;
	for (int M : { 6, 7, 8 })
		for (uint64_t Seed : { 1ull, 2ull, 3ull })
		{
			const MonthStats S = Collect(Seed, M, 4);
			Aft += S.StormAfternoon;
			Mor += S.StormMorning;
		}
	if (HtsTest::G.bVerbose) std::printf("    storm blocks afternoon %.0f morning %.0f\n", Aft, Mor);
	HTS_CHECK(Aft > 20.0);
	HTS_CHECK(Aft > 1.8 * Mor);
}

HTS_TEST(EnvWeather_TransitionsAreBelievable)
{
	int Big = 0, All = 0;
	double RunSum = 0.0;
	for (int M : { 7, 9, 1 })
	{
		const MonthStats S = Collect(11, M, 6);
		Big += S.BigJumps;
		All += S.Transitions;
		if (M == 7) RunSum = S.MeanRunBlocks;
	}
	HTS_CHECK(Big * 100 < All);        // clear sky almost never turns straight into a storm
	HTS_CHECK(RunSum > 1.4 && RunSum < 9.0);   // monsoon rain lasts hours to a day and a half, not one block and not for ever
}

HTS_TEST(EnvWeather_DriversAreContinuous)
{
	Weather W(5);
	Drivers Prev = W.At(AbsOf(2026, 7, 1, 0.0));
	double MaxCloud = 0.0, MaxRainRel = 0.0, MaxWind = 0.0;
	for (int I = 1; I < 60 * 24 * 20; ++I)   // twenty monsoon days at one-minute steps
	{
		const Drivers D = W.At(AbsOf(2026, 7, 1, 0.0) + I * 60.0);
		MaxCloud = std::max(MaxCloud, std::fabs(D.CloudCover - Prev.CloudCover));
		MaxRainRel = std::max(MaxRainRel, std::fabs(D.RainMmH - Prev.RainMmH));
		MaxWind = std::max(MaxWind, std::fabs(D.WindScale - Prev.WindScale));
		HTS_REQUIRE(D.CloudCover >= 0.0 && D.CloudCover <= 1.0);
		HTS_REQUIRE(D.CloudThickness >= 0.0 && D.CloudThickness <= 1.0);
		HTS_REQUIRE(D.RainMmH >= 0.0 && D.RainMmH <= 90.0);
		HTS_REQUIRE(D.ThunderPerMin >= 0.0 && D.ThunderPerMin <= 8.0);
		HTS_REQUIRE(D.Humidity >= 0.0 && D.Humidity <= 1.0);
		HTS_REQUIRE(D.WindScale >= 0.3 && D.WindScale <= 4.0);
		HTS_REQUIRE(D.CloudBaseM >= 400.0 && D.CloudBaseM <= 6000.0);
		HTS_REQUIRE(D.Blend >= 0.0 && D.Blend <= 1.0);
		HTS_REQUIRE(D.FogDay01 >= 0.0 && D.FogDay01 <= 1.0);
		Prev = D;
	}
	if (HtsTest::G.bVerbose) std::printf("    max step per minute: cloud %.4f rain %.2f wind %.4f\n", MaxCloud, MaxRainRel, MaxWind);
	HTS_CHECK(MaxCloud < 0.04);
	HTS_CHECK(MaxRainRel < 15.0);
	HTS_CHECK(MaxWind < 0.08);
}

HTS_TEST(EnvWeather_RainStartsGraduallyNotLikeASwitch)
{
	// find a dry -> rain boundary and check that rain grows over about 40 minutes, not in one step
	Weather W(3);
	for (int64_t B = static_cast<int64_t>(AbsOf(2026, 7, 1, 0.0) / Weather::BlockS); B < static_cast<int64_t>(AbsOf(2026, 9, 30, 0.0) / Weather::BlockS); ++B)
	{
		const Regime A = W.RegimeOfBlock(B), N = W.RegimeOfBlock(B + 1);
		if ((A == Regime::Cloudy || A == Regime::Overcast) && (N == Regime::Rain || N == Regime::Storm))
		{
			const double Boundary = (B + 1) * Weather::BlockS;
			HTS_CHECK_EQ(W.At(Boundary - Weather::WindowS - 60.0).RainMmH, 0.0);
			const double Mid = W.At(Boundary).RainMmH;
			double Late = 0.0;   // the gust pattern moves the rain by up to a factor of two: compare with the mean after the transition
			for (int K = 0; K < 12; ++K) Late += W.At(Boundary + Weather::WindowS + 60.0 + K * 420.0).RainMmH / 12.0;
			HTS_CHECK(Mid > 0.0);
			HTS_CHECK(Late > Mid);
			return;
		}
	}
	HTS_FAIL("no dry-to-rain boundary found in a monsoon season");
}

HTS_TEST(EnvWeather_OverridesForceTheRegime)
{
	Weather W(9);
	Overrides O;
	O.bRegime = true;
	O.Forced = Regime::Storm;
	double Lo = 1e9, Hi = 0.0;
	for (int I = 0; I < 500; ++I)
	{
		const Drivers D = W.At(AbsOf(2026, 12, 3, 0.0) + I * 1700.0, O);
		HTS_REQUIRE(D.Now == Regime::Storm && D.Before == Regime::Storm);
		HTS_REQUIRE(D.RainMmH > 3.0);
		HTS_REQUIRE(D.ThunderPerMin > 0.5);
		HTS_REQUIRE(D.CloudCover > 0.95);
		Lo = std::min(Lo, D.RainMmH);
		Hi = std::max(Hi, D.RainMmH);
	}
	HTS_CHECK(Hi > Lo);
	O.Forced = Regime::Clear;
	for (int I = 0; I < 200; ++I)
	{
		const Drivers D = W.At(AbsOf(2026, 7, 3, 0.0) + I * 3000.0, O);
		HTS_REQUIRE(D.RainMmH == 0.0 && D.ThunderPerMin == 0.0 && D.CloudCover < 0.2);
	}
	O.Forced = Regime::Rain;
	O.Intensity01 = 0.0;
	const double Weak = W.At(AbsOf(2026, 7, 3, 12.0), O).RainMmH;
	O.Intensity01 = 1.0;
	const double Strong = W.At(AbsOf(2026, 7, 3, 12.0), O).RainMmH;
	HTS_CHECK(Strong > 2.0 * Weak);
	O.RainScale = 0.0;
	HTS_CHECK_EQ(W.At(AbsOf(2026, 7, 3, 12.0), O).RainMmH, 0.0);
}

HTS_TEST(EnvWeather_OtherOverrides)
{
	Weather W(9);
	const double T = AbsOf(2026, 11, 5, 9.0);
	const Drivers Base = W.At(T);
	Overrides O;
	O.CloudBias = 0.5;
	O.TempOffsetC = -7.0;
	O.WindScale = 2.0;
	O.FogBias = 0.8;
	const Drivers D = W.At(T, O);
	HTS_CHECK(D.CloudCover >= Base.CloudCover);
	HTS_CHECK_NEAR(D.TempOffsetC - Base.TempOffsetC, -7.0, 1e-9);
	HTS_CHECK_NEAR(D.WindScale, 2.0 * Base.WindScale, 1e-9);
	HTS_CHECK(D.FogDay01 >= 0.8);
	// hostile override numbers stay in range
	Overrides Bad;
	Bad.CloudBias = std::nan("");
	Bad.TempOffsetC = 1e300;
	Bad.WindScale = -5.0;
	Bad.RainScale = std::numeric_limits<double>::infinity();
	Bad.Intensity01 = 7.0;
	Bad.FogBias = -3.0;
	const Drivers E = W.At(T, Bad);
	HTS_CHECK(std::isfinite(E.CloudCover) && E.CloudCover >= 0.0 && E.CloudCover <= 1.0);
	HTS_CHECK(std::isfinite(E.TempOffsetC) && std::fabs(E.TempOffsetC) <= 40.0);
	HTS_CHECK(E.WindScale >= 0.0 && E.WindScale < 10.0);
	HTS_CHECK(std::isfinite(E.RainMmH) && E.RainMmH <= 90.0);
	HTS_CHECK(E.FogDay01 >= 0.0 && E.FogDay01 <= 1.0);
}

HTS_TEST(EnvWeather_FogDaysFollowTheSeason)
{
	auto Share = [](int Month) {
		int Fog = 0, Days = 0;
		for (int Y = 0; Y < 12; ++Y)
			for (int D = 1; D <= DaysInMonth(2026 + Y, Month); ++D)
			{
				++Days;
				if (FogDayStrength(77, Clock::FromDate(2026 + Y, Month, D).Day, ClimateOfMonth(Month)) > 0.0) ++Fog;
			}
		return static_cast<double>(Fog) / Days;
	};
	HTS_CHECK_NEAR(Share(12), ClimateOfMonth(12).FogDayProb, 0.07);
	HTS_CHECK(Share(5) < 0.1);
	HTS_CHECK(Share(12) > 2.5 * Share(4));
	for (int D = 1; D <= 365; ++D)
	{
		const double S = FogDayStrength(1, D, ClimateOfMonth(1));
		HTS_REQUIRE(S == 0.0 || (S >= 0.35 && S <= 1.0));
	}
}

HTS_TEST(EnvWeather_HostileTimesAndSeeds)
{
	const double NaN = std::numeric_limits<double>::quiet_NaN();
	for (uint64_t Seed : { 0ull, 1ull, ~0ull, 0x8000000000000000ull })
	{
		Weather W(Seed);
		for (double T : { NaN, 0.0, -1e9, 1e9, 1e12, -1e12, 1e18, -1e18, std::numeric_limits<double>::infinity(), 4.0e9 })
		{
			const Drivers D = W.At(T);
			HTS_REQUIRE(std::isfinite(D.CloudCover) && std::isfinite(D.RainMmH) && std::isfinite(D.WindScale) && std::isfinite(D.CloudBaseM));
			HTS_REQUIRE(D.CloudCover >= 0.0 && D.CloudCover <= 1.0 && D.RainMmH >= 0.0);
		}
		HTS_CHECK(static_cast<int>(W.RegimeOfBlock(INT64_MIN / 2)) < static_cast<int>(Regime::Count));
		HTS_CHECK(static_cast<int>(W.RegimeOfBlock(INT64_MAX / 2)) < static_cast<int>(Regime::Count));
	}
	HTS_CHECK(std::string(RegimeName(Regime::Storm)) == "Storm");
	HTS_CHECK(std::string(RegimeName(Regime::Count)) == "?");
}

HTS_TEST(EnvWeather_YearRolloverHasNoJump)
{
	Weather W(21);
	const double Mid = AbsOf(2027, 1, 1, 0.0);
	const Drivers A = W.At(Mid - 30.0), B = W.At(Mid + 30.0);
	HTS_CHECK(std::fabs(A.CloudCover - B.CloudCover) < 0.01);
	HTS_CHECK(std::fabs(A.RainMmH - B.RainMmH) < 1.0);
}

HTS_TEST(EnvWeather_WinterRainComesWithItsOwnCold)
{
	Weather W(4);
	Overrides Rain;
	Rain.bRegime = true;
	Rain.Forced = Regime::Rain;
	Overrides Clear = Rain;
	Clear.Forced = Regime::Clear;
	const double Jan = AbsOf(2026, 1, 15, 8.0), Jul = AbsOf(2026, 7, 15, 8.0);
	HTS_CHECK(W.At(Jan, Rain).TempOffsetC < -3.0 && W.At(Jan, Rain).TempOffsetC > -5.0);   // a western disturbance: 3-5 degrees colder
	HTS_CHECK_NEAR(W.At(Jul, Rain).TempOffsetC, 0.0, 0.2);                                  // monsoon rain does not cool the air mass
	HTS_CHECK_EQ(W.At(Jan, Clear).TempOffsetC, 0.0);                                         // a clear winter day is the month's own temperature
}
