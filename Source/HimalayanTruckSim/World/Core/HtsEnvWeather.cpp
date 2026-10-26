#include "World/Core/HtsEnvWeather.h"

#include <algorithm>
#include <cmath>

#include "World/Core/HtsEnvMath.h"

namespace HtsEnv
{
	namespace
	{
		constexpr int N = 7;

		// Per regime: Clear, Fair, Cloudy, Overcast, LightRain, Rain, Storm.
		const double CloudBase[N] = { 0.05, 0.30, 0.62, 0.93, 0.95, 1.00, 1.00 };
		const double CloudJitter[N] = { 0.08, 0.08, 0.08, 0.05, 0.03, 0.03, 0.03 };
		const double Thick[N] = { 0.00, 0.12, 0.40, 0.70, 0.80, 0.93, 1.00 };
		const double CloudBaseHeightM[N] = { 4500.0, 3800.0, 3000.0, 2300.0, 1800.0, 1400.0, 1100.0 };   // cloud base above sea level: rain cloud sits on the hills of Nainital
		const double WindBase[N] = { 0.85, 0.95, 1.00, 1.10, 1.10, 1.40, 2.30 };
		const double PressureAnomaly[N] = { 3.0, 2.0, 0.0, -2.0, -3.0, -5.0, -8.0 };

		/** The numbers of a regime in one block: the regime sets the range, the seed picks the value. */
		struct BlockParams
		{
			Regime R = Regime::Clear;
			double Cloud = 0.0, Thick = 0.0, Base = 4500.0, Rain = 0.0, Thunder = 0.0, Wind = 1.0, Humidity = 0.5, Pressure = 0.0, Cold = 0.0;
		};

		BlockParams ParamsOf(Regime R, uint64_t Seed, int64_t Block, const MonthClimate& C, double ForcedIntensity)
		{
			const int I = static_cast<int>(R);
			auto U = [&](uint64_t K) { return Unit(Hash(Seed, static_cast<uint64_t>(Block), 200 + K)); };
			BlockParams P;
			P.R = R;
			P.Cloud = I >= 4 ? Clamp01(CloudBase[I] - CloudJitter[I] * U(0))   // rain cloud covers the sky: only down from the top
				: Clamp01(CloudBase[I] + CloudJitter[I] * (2.0 * U(0) - 1.0));
			P.Thick = Clamp01(Thick[I] + 0.05 * (2.0 * U(1) - 1.0));
			P.Base = CloudBaseHeightM[I] + 250.0 * (2.0 * U(2) - 1.0);
			const double Strength = ForcedIntensity >= 0.0 ? Clamp01(ForcedIntensity) : U(3);
			const double Boost = 1.0 + 0.5 * Clamp01((C.RainFraction - 0.10) / 0.28);   // a monsoon month rains harder, not only longer
			if (R == Regime::LightRain) P.Rain = (0.3 + 2.2 * Strength) * Boost;
			else if (R == Regime::Rain) P.Rain = (3.0 + 9.0 * Strength) * Boost;
			else if (R == Regime::Storm) P.Rain = (12.0 + 40.0 * Strength) * Boost;
			if (R == Regime::Storm) P.Thunder = 1.0 + 4.0 * U(4);
			else if (R == Regime::Rain) P.Thunder = C.ThunderProb * 2.0 * U(4);
			P.Wind = WindBase[I] * (0.9 + 0.2 * U(5)) * C.WindScale;
			P.Humidity = Clamp01(C.Humidity + 0.35 * (P.Cloud - C.MeanCloud) + (P.Rain > 0.0 ? 0.15 : 0.0));
			P.Pressure = PressureAnomaly[I];
			// a western disturbance brings its own cold: in the winter months rain and snow come with air 3-5 degrees colder than the monthly mean (research 3.4: the snow level falls to where the wet bulb is 0-1 deg C)
			static const double ColdOf[N] = { 0.0, 0.0, 0.0, 0.3, 0.7, 1.0, 1.0 };
			P.Cold = -4.5 * (1.0 - Smooth(17.0, 25.0, C.MaxC)) * ColdOf[I];
			return P;
		}

		double Mix(double A, double B, double T) { return A + (B - A) * T; }
	}

	const char* RegimeName(Regime R)
	{
		static const char* Names[] = { "Clear", "Fair", "Cloudy", "Overcast", "LightRain", "Rain", "Storm" };
		const int I = static_cast<int>(R);
		return I >= 0 && I < N ? Names[I] : "?";
	}

	void Weather::Stationary(const MonthClimate& C, double Hour, double Out[7])
	{
		const double PRain = Clamp(Finite(C.RainFraction, 0.0), 0.0, 0.9);
		const double Heavy = PRain * Clamp01(Finite(C.HeavyShare, 0.3));
		const double StormFrac = Clamp(0.15 + 1.2 * Finite(C.ThunderProb, 0.0), 0.1, 0.7);
		const double Diurnal = 1.0 + 0.8 * std::cos(TwoPi * (Finite(Hour, 12.0) - 16.0) / 24.0);   // mean 1 over the day, peak at 16:00
		const double Storm = std::min(Heavy * StormFrac * Diurnal, Heavy);
		const double Rain = Heavy - Storm;
		const double Light = PRain - Heavy;

		const double Dry = 1.0 - PRain;
		const double Target = Dry > 1e-6 ? Clamp((Finite(C.MeanCloud, 0.4) - PRain * 0.97) / Dry, 0.10, 0.88) : 0.5;
		// the dry regimes share the dry time with weights centred on a cloudiness c; find the c whose mean cloud cover is the month's
		double W[4], Sum = 0.0;
		double Lo = -0.5, Hi = 1.5, Mid = 0.5;
		for (int It = 0; It < 16; ++It)
		{
			Mid = 0.5 * (Lo + Hi);
			double S = 0.0, Cs = 0.0;
			for (int K = 0; K < 4; ++K)
			{
				const double D = CloudBase[K] - Mid;
				const double Wk = std::exp(-D * D / 0.18);
				S += Wk;
				Cs += Wk * CloudBase[K];
			}
			if (Cs / S < Target) Lo = Mid; else Hi = Mid;
		}
		for (int K = 0; K < 4; ++K)
		{
			const double D = CloudBase[K] - Mid;
			W[K] = std::exp(-D * D / 0.18);
			Sum += W[K];
		}
		for (int K = 0; K < 4; ++K) Out[K] = Dry * W[K] / Sum;
		Out[4] = Light;
		Out[5] = Rain;
		Out[6] = Storm;
	}

	void Weather::Reset()
	{
		for (Entry& E : Ring) E = Entry();
	}

	void Weather::StationaryOfBlock(int64_t Block, double Out[7]) const
	{
		const double Abs = Clamp((static_cast<double>(Block) + 0.5) * BlockS, -1e13, 1e13);
		const Clock C = Clock::FromAbsSeconds(Abs);
		Stationary(ClimateOn(C), C.Hour(), Out);
	}

	Regime Weather::Draw(const double P[7], double U) const
	{
		double Acc = 0.0;
		for (int I = 0; I < N; ++I)
		{
			Acc += P[I];
			if (U < Acc) return static_cast<Regime>(I);
		}
		return Regime::Cloudy;
	}

	Regime Weather::Step(Regime From, int64_t Block)
	{
		double Pr[N];
		StationaryOfBlock(Block, Pr);
		const uint64_t B = static_cast<uint64_t>(Block);
		if (Unit(Hash(Seed, B, 101)) >= 0.5) return From;   // lazy chain: half of the blocks keep the weather, so a regime lasts hours
		// Metropolis-Hastings: propose a neighbour on the ladder clear .. storm (a near one far more likely than a far one), accept by the stationary shares.
		const int F = static_cast<int>(From);
		double Adj[N], A[N], AF = 0.0;
		for (int J = 0; J < N; ++J)
		{
			Adj[J] = J == F ? 0.0 : std::exp(-std::abs(J - F) / 1.3);
			AF += Adj[J];
		}
		for (int J = 0; J < N; ++J)
		{
			A[J] = 0.0;
			for (int K = 0; K < N; ++K) A[J] += K == J ? 0.0 : std::exp(-std::abs(K - J) / 1.3);
		}
		double Pick = Unit(Hash(Seed, B, 102)) * AF, Acc = 0.0;
		int To = F;
		for (int J = 0; J < N; ++J)
		{
			Acc += Adj[J];
			if (Adj[J] > 0.0 && Pick < Acc) { To = J; break; }
		}
		if (To == F) return From;
		const double Ratio = Pr[F] > 1e-12 ? (Pr[To] * AF) / (Pr[F] * A[To]) : 1.0;
		return Unit(Hash(Seed, B, 103)) < Ratio ? static_cast<Regime>(To) : From;
	}

	Regime Weather::RegimeOfBlock(int64_t Block)
	{
		auto Slot = [](int64_t B) { return static_cast<size_t>(((B % 8) + 8) % 8); };
		Entry& E = Ring[Slot(Block)];
		if (E.Block == Block) return E.R;
		const Entry& Prev = Ring[Slot(Block - 1)];
		if (Prev.Block == Block - 1)
		{
			E.R = Step(Prev.R, Block);
			E.Block = Block;
			return E.R;
		}
		// not a continuation: run the chain from a state drawn from the climate, far enough back to have forgotten it
		const int64_t Start = Block - BurnIn;
		double P0[N];
		StationaryOfBlock(Start, P0);
		Regime R = Draw(P0, Unit(Hash(Seed, static_cast<uint64_t>(Start), 100)));
		for (int64_t K = Start + 1; K <= Block; ++K)
		{
			R = Step(R, K);
			if (K > Block - 8) { Ring[Slot(K)].Block = K; Ring[Slot(K)].R = R; }
		}
		return R;
	}

	double FogDayStrength(uint64_t Seed, int64_t Day, const MonthClimate& C)
	{
		const uint64_t D = static_cast<uint64_t>(Day);
		if (Unit(Hash(Seed, D, 300)) >= Clamp01(C.FogDayProb)) return 0.0;
		return 0.35 + 0.65 * Unit(Hash(Seed, D, 301));
	}

	Drivers Weather::At(double AbsSeconds, const Overrides& O)
	{
		const double Abs = Clamp(Finite(AbsSeconds, 0.0), -1e13, 1e13);
		const Clock Now = Clock::FromAbsSeconds(Abs);
		const MonthClimate C = ClimateOn(Now);

		const int64_t J0 = static_cast<int64_t>(std::llround(Abs / BlockS));   // the nearest block boundary
		const double F = Smooth(-WindowS, WindowS, Abs - static_cast<double>(J0) * BlockS);
		Regime RBefore, RNow;
		if (O.bRegime)
		{
			RBefore = RNow = static_cast<int>(O.Forced) >= 0 && static_cast<int>(O.Forced) < N ? O.Forced : Regime::Clear;
		}
		else
		{
			RBefore = RegimeOfBlock(J0 - 1);
			RNow = RegimeOfBlock(J0);
		}
		const double Forced = O.bRegime ? Finite(O.Intensity01, -1.0) : -1.0;
		const BlockParams A = ParamsOf(RBefore, Seed, J0 - 1, C, Forced);
		const BlockParams B = ParamsOf(RNow, Seed, J0, C, Forced);

		Drivers D;
		D.Before = RBefore;
		D.Now = RNow;
		D.Blend = F;
		const double CloudBias = Clamp(Finite(O.CloudBias, 0.0), -1.0, 1.0);
		D.CloudCover = Clamp01(Mix(A.Cloud, B.Cloud, F) + CloudBias);
		D.CloudThickness = Clamp01(Mix(A.Thick, B.Thick, F) + 0.5 * CloudBias);
		D.CloudBaseM = Mix(A.Base, B.Base, F);
		// rain: the blended intensity times a smooth gust pattern (storms come in bursts)
		const double Noise = ValueNoise(Seed, 11, Abs, 600.0);
		const Regime Dominant = F >= 0.5 ? RNow : RBefore;
		const double Gust = Dominant == Regime::Storm ? 0.55 + 0.9 * Noise : 0.75 + 0.5 * Noise;
		const double RainScale = Clamp(Finite(O.RainScale, 1.0), 0.0, 5.0);
		D.RainMmH = Clamp(Mix(A.Rain, B.Rain, F) * Gust * RainScale, 0.0, 90.0);
		D.ThunderPerMin = Clamp(Mix(A.Thunder, B.Thunder, F), 0.0, 8.0);
		D.WindScale = Clamp(Mix(A.Wind, B.Wind, F) * Clamp(Finite(O.WindScale, 1.0), 0.0, 5.0), 0.0, 10.0);
		D.Humidity = Clamp01(Mix(A.Humidity, B.Humidity, F));
		D.PressureAnomalyHpa = Mix(A.Pressure, B.Pressure, F);
		D.FogDay01 = std::max(FogDayStrength(Seed, Now.Day, C), Clamp01(Finite(O.FogBias, 0.0)));
		D.TempOffsetC = Clamp(Mix(A.Cold, B.Cold, F) + Clamp(Finite(O.TempOffsetC, 0.0), -40.0, 40.0), -40.0, 40.0);
		return D;
	}
}
