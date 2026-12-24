#include "Vehicle/Core/HtsAudRain.h"

#include <algorithm>
#include <cmath>

namespace HtsAud
{
	namespace
	{
		constexpr double RnPi = 3.14159265358979323846;

		double RnFin(double V, double Fallback) { return std::isfinite(V) ? V : Fallback; }
		double RnCl(double V, double Lo, double Hi) { return V < Lo ? Lo : (V > Hi ? Hi : V); }
		double RnCl01(double V) { return RnCl(RnFin(V, 0.0), 0.0, 1.0); }
		double RnSmooth(double A, double B, double X) { const double T = RnCl01((X - A) / (B - A)); return T * T * (3.0 - 2.0 * T); }
		double RnFromDb(double Db) { return std::pow(10.0, Db / 20.0); }

		// ---- design values (Docs/Research/RAIN_AUDIO_REFERENCE.md lists each with its risk): the loudness at the listener, LUFS, of each voice at the reference rain of 50 mm/h
		constexpr double RnRefMmH = 50.0;
		constexpr double RnBedLufs = -24.0;          // the exterior rain bed in a downpour
		constexpr double RnRoofLufs = -21.0;         // the cab roof drumming, heard in the cab
		constexpr double RnScreenLufs = -31.0;       // the windscreen at the roof's share of the rain (then x WindscreenPowerRatio); 4 dB under the roof: the air over the cab deflects drops
		constexpr double RnTarpLufs = -27.0, RnLeavesLufs = -27.0, RnPuddlesLufs = -30.0, RnGutterLufs = -30.0;
		constexpr double RnStreamLufs = -38.0;       // a calm river within 10 m, 12 dB under the idling truck; +3 dB when the ground is soaked (monsoon flow). Was -28: the producer heard it "very loud" (24 Dec)
		constexpr double RnSprayLufs = -26.0;        // tyre spray at 15 m/s on a flooded road
		constexpr double RnSprayExponent = 35.0;     // tyre/road noise rises 30-40 log10(v) (Sandberg & Ejsmont 2002, Tyre/Road Noise Reference Book)
		constexpr double RnSplashLufs = -28.0;       // one wheel through a puddle at 10 m/s
		constexpr double RnSplashPerM = 0.04;        // puddle hits per metre of fully puddled road
		constexpr double RnWiperLufs = -24.0;
		constexpr double RnPassLufs = -24.0;         // a wet pass-by at 4 m and 25 m/s closing speed
		constexpr double RnCrackLufs = -22.0, RnCrackRefM = 1000.0;      // the crack recordings taken as 1 km away
		constexpr double RnRumbleLufs = -26.0, RnRumbleRefM = 3000.0;    // the rumbles as 3 km away
		constexpr double RnCabInsulationDb = 18.0;   // outside -> inside the cab; the mass law gives 35 dB for 5 mm glass at 1 kHz, the seals and gaps of an old cab leak (design)
		constexpr double RnCabLowpassHz = 1200.0;
		constexpr double RnRoofOutsideDb = -16.0;    // the cab's roof and screen heard from the chase camera
		constexpr double RnCoveredDb = -20.0;        // a tunnel or a roof: the rain outside far away
		constexpr double RnTauS = 0.5;               // level changes of the loops
		constexpr double RnPanTauS = 0.15;           // the river's side follows a turning head; a jump of the nearest point (a river bend) glides
		constexpr double RnShotPeak = 0.89;          // a one-shot's largest sample stays under -1 dBFS

		double RnApproach(double Cur, double Target, double Dt, double Tau) { return Target + (Cur - Target) * std::exp(-Dt / Tau); }

		/** ISO 9613-2 table 2, 20 C, 70 % RH: octave bands 63 Hz .. 8 kHz, dB/km. */
		constexpr double RnIsoHz[8] = { 63, 125, 250, 500, 1000, 2000, 4000, 8000 };
		constexpr double RnIsoDbKm[8] = { 0.1, 0.3, 1.1, 2.8, 5.0, 9.0, 22.9, 76.6 };

		void RnSvfCoef(float Hz, float Fs, float* A)
		{
			const double G = std::tan(RnPi * RnCl(Hz, 20.0, 0.45 * Fs) / Fs), K = 1.41421356;
			A[0] = float(1.0 / (1.0 + G * (G + K)));
			A[1] = float(G * A[0]);
			A[2] = float(G * A[1]);
		}

		/** 0 below 18 kHz .. 1 at 20 kHz: how much of the dry signal passes around a low-pass (a 20 kHz two-pole at 48 kHz would dull the top octave of rain). */
		float RnDryShare(float Hz) { return float(RnCl01((Hz - 18000.0) / 2000.0)); }
	}

	namespace RainPhys
	{
		RainClass ClassOf(double MmH)
		{
			const double R = RnFin(MmH, 0.0);
			if (R <= 0.0) return RainClass::None;
			if (R < LightMaxMmH) return RainClass::Light;
			if (R < ModerateMaxMmH) return RainClass::Moderate;
			if (R <= HeavyMaxMmH) return RainClass::Heavy;
			return RainClass::Violent;
		}

		double UnitEnergyMJ(double MmH) { return 0.29 * (1.0 - 0.72 * std::exp(-0.05 * RnCl(RnFin(MmH, 0.0), 0.0, 1000.0))); }

		double EnergyFluxDb(double MmH, double RefMmH)
		{
			const double R = RnCl(RnFin(MmH, 0.0), 0.0, 1000.0), Ref = std::max(1e-3, RnFin(RefMmH, 50.0));
			if (R <= 0.0) return -120.0;
			return std::max(-120.0, std::min(6.0, 10.0 * std::log10(R * UnitEnergyMJ(R) / (Ref * UnitEnergyMJ(Ref)))));
		}

		double SoundSpeedMs(double TempC) { return 331.3 * std::sqrt(1.0 + RnCl(RnFin(TempC, 15.0), -60.0, 60.0) / 273.15); }

		double AirAbsorptionDbPerKm(double Hz)
		{
			const double F = RnCl(RnFin(Hz, 1000.0), 1.0, 40000.0);
			int I = 0;
			if (F <= RnIsoHz[0]) I = 0;
			else if (F >= RnIsoHz[7]) I = 6;
			else while (I < 6 && F > RnIsoHz[I + 1]) ++I;
			const double S = std::log(RnIsoDbKm[I + 1] / RnIsoDbKm[I]) / std::log(RnIsoHz[I + 1] / RnIsoHz[I]);
			return RnIsoDbKm[I] * std::pow(F / RnIsoHz[I], S);
		}

		double ThunderSpreadDb(double DistanceM, double RefDistM)
		{
			const double D = RnCl(RnFin(DistanceM, RefDistM), 1.0, 1e6), Ref = std::max(1.0, RnFin(RefDistM, 1000.0));
			return std::min(6.0, -20.0 * std::log10(D / Ref));
		}

		double ThunderCornerHz(double DistanceM, double RefDistM)
		{
			const double ExtraKm = (RnCl(RnFin(DistanceM, RefDistM), 0.0, 1e6) - RnFin(RefDistM, 1000.0)) / 1000.0;
			if (!(ExtraKm > 0.0)) return 20000.0;
			const double Want = 6.0 / ExtraKm;                                     // dB/km that loses 6 dB over the extra air
			double Lo = 20.0, Hi = 20000.0;
			if (AirAbsorptionDbPerKm(Hi) <= Want) return Hi;
			if (AirAbsorptionDbPerKm(Lo) >= Want) return Lo;
			for (int I = 0; I < 60; ++I) { const double M = std::sqrt(Lo * Hi); (AirAbsorptionDbPerKm(M) < Want ? Lo : Hi) = M; }
			return std::sqrt(Lo * Hi);
		}

		double WindscreenPowerRatio(double SpeedMs)
		{
			const double V = std::fabs(RnCl(RnFin(SpeedMs, 0.0), -100.0, 100.0));
			const double Impacts = std::max(std::sin(20.0 * RnPi / 180.0), V / DropSpeedMs);           // per area, against the roof
			const double Energy = (V * V + DropSpeedMs * DropSpeedMs) / (DropSpeedMs * DropSpeedMs);    // per impact, against the roof
			return std::min(RnFromDb(24.0), Impacts * Energy);                                          // +12 dB in power = 10^(24/20)
		}

		double MassLawTlDb(double SurfaceKgM2, double Hz) { return 20.0 * std::log10(std::max(1e-6, RnFin(SurfaceKgM2, 0.0)) * std::max(1e-6, RnFin(Hz, 0.0))) - 47.0; }

		double WiperCyclesPerMin(WiperMode Mode, double RainMmH)
		{
			constexpr double Intermittent = 10.0, Low = 40.0, High = 60.0;
			switch (Mode)
			{
			case WiperMode::Intermittent: return Intermittent;
			case WiperMode::Low: return Low;
			case WiperMode::High: return High;
			case WiperMode::Auto:
				switch (ClassOf(RainMmH))
				{
				case RainClass::None: return 0.0;
				case RainClass::Light: return Intermittent;
				case RainClass::Moderate: return Low;
				default: return High;
				}
			default: return 0.0;
			}
		}

		double TimeToClosestS(double X, double Y, double Vx, double Vy)
		{
			const double V2 = Vx * Vx + Vy * Vy;
			if (!std::isfinite(X + Y + V2) || V2 < 1e-9) return -1.0;
			return -(X * Vx + Y * Vy) / V2;
		}

		double MissDistanceM(double X, double Y, double Vx, double Vy)
		{
			if (!std::isfinite(X + Y)) return 1e9;
			const double T = std::max(0.0, TimeToClosestS(X, Y, Vx, Vy));
			return std::hypot(X + Vx * T, Y + Vy * T);
		}

		Weights3 IntensityWeights(double MmH)
		{
			Weights3 W;
			const double R = RnFin(MmH, 0.0);
			if (R <= 0.0) return W;
			const double X = std::log(R), L = std::log(0.7), S = std::log(5.0), D = std::log(25.0);
			if (X <= L) W.Light = 1.0;
			else if (X < S) { const double A = 0.5 * RnPi * (X - L) / (S - L); W.Light = std::cos(A); W.Steady = std::sin(A); }
			else if (X < D) { const double A = 0.5 * RnPi * (X - S) / (D - S); W.Steady = std::cos(A); W.Downpour = std::sin(A); }
			else W.Downpour = 1.0;
			return W;
		}

		double FoliageTreePower(double DistanceM)
		{
			if (std::isnan(DistanceM)) return 0.0;
			const double D = DistanceM > 5.0 ? DistanceM : 5.0;          // a negative distance is a bad input: under the crown
			if (D > FoliageMaxM) return 0.0;
			return (FoliageRefM / D) * (FoliageRefM / D) / FoliageFullTrees;
		}

		double Foliage01(double PowerSum) { return RnCl01(PowerSum); }

		double StreamGain(double DistanceM)
		{
			if (std::isnan(DistanceM)) return 0.0;
			const double D = std::max(StreamFullM, DistanceM);            // a negative distance is a bad input: at the water
			return std::sqrt(StreamFullM / D) * (1.0 - RnSmooth(StreamFadeM, StreamGoneM, D));
		}

		double StreamPan(double DistanceM, double AzimuthRelDeg)
		{
			return StreamMaxPan * RnCl01(DistanceM / (2.0 * StreamFullM)) * std::sin(RnFin(AzimuthRelDeg, 0.0) * RnPi / 180.0);
		}
	}

	const char* RainClipFile(RainClip C)
	{
		static const char* const Files[RainClipCount] = {
			"rain_ext_light.wav", "rain_ext_steady.wav", "rain_ext_downpour.wav", "rain_cab_roof.wav", "rain_windscreen.wav", "rain_tarp.wav", "rain_leaves_light.wav",
			"rain_leaves_heavy.wav", "rain_puddles.wav", "rain_gutter.wav", "stream.wav", "wet_spray.wav", "wiper_1.wav", "wiper_2.wav", "wiper_3.wav", "puddle_splash.wav",
			"wet_pass_1.wav", "wet_pass_2.wav", "wet_pass_3.wav", "thunder_crack_1.wav", "thunder_crack_2.wav", "thunder_crack_3.wav", "thunder_rumble_1.wav", "thunder_rumble_2.wav",
			"thunder_rumble_3.wav" };
		const int I = static_cast<int>(C);
		return I >= 0 && I < RainClipCount ? Files[I] : nullptr;
	}

	float RainClipLufs(RainClip C)
	{
		// assets/audio_rain/prepared/levels.txt (ffmpeg ebur128): the quiet sparse-drop files hit the -1 dBTP ceiling before -23 LUFS
		static const float Lufs[RainClipCount] = { -25.0f, -26.0f, -23.0f, -23.0f, -26.3f, -24.7f, -27.3f, -23.0f, -29.1f, -28.8f, -23.0f, -23.0f,
			-23.0f, -23.0f, -23.0f, -23.0f, -23.0f, -23.0f, -23.0f, -22.9f, -23.0f, -27.2f, -23.0f, -23.0f, -23.0f };
		const int I = static_cast<int>(C);
		return I >= 0 && I < RainClipCount ? Lufs[I] : -23.0f;
	}

	bool ParseRainWav(const uint8_t* B, size_t Size, RainClipData& Out, std::string& Why)
	{
		Out = RainClipData();
		if (!B || Size < 12 || std::string(B, B + 4) != "RIFF" || std::string(B + 8, B + 12) != "WAVE") { Why = "not a RIFF WAVE file"; return false; }
		auto U32 = [B](size_t I) { return uint32_t(B[I]) | uint32_t(B[I + 1]) << 8 | uint32_t(B[I + 2]) << 16 | uint32_t(B[I + 3]) << 24; };
		auto U16 = [B](size_t I) { return uint32_t(B[I]) | uint32_t(B[I + 1]) << 8; };
		int Format = 0, Channels = 0, Bits = 0;
		uint32_t Rate = 0;
		for (size_t P = 12; P + 8 <= Size;)
		{
			const std::string Id(B + P, B + P + 4);
			const size_t ChunkSize = U32(P + 4), Body = P + 8;
			if (Id == "fmt " && ChunkSize >= 16 && Body + 16 <= Size)
			{
				Format = int(U16(Body)); Channels = int(U16(Body + 2)); Rate = U32(Body + 4); Bits = int(U16(Body + 14));
			}
			else if (Id == "data")
			{
				if (Format != 1 || Bits != 16 || (Channels != 1 && Channels != 2) || Rate < 8000 || Rate > 192000) { Why = "not 16-bit PCM mono or stereo"; return false; }
				const size_t Avail = std::min<size_t>(ChunkSize, Size - Body);                // a truncated file keeps what is there
				const size_t Frames = Avail / (2u * size_t(Channels));
				if (Frames <= 64) { Why = "no audio in it"; return false; }
				Out.Pcm.resize(Frames * size_t(Channels));
				for (size_t I = 0; I < Out.Pcm.size(); ++I) Out.Pcm[I] = int16_t(U16(Body + 2 * I));
				Out.Channels = Channels;
				Out.SampleRate = float(Rate);
				// the loudest 50 ms (10 ms steps) and the largest sample
				const size_t Win = std::max<size_t>(1, Rate / 20), Hop = std::max<size_t>(1, Rate / 100);
				double Best = -1.0;
				int Peak = 0;
				for (int16_t S : Out.Pcm) Peak = std::max(Peak, std::abs(int(S)));
				Out.PeakLevel = float(Peak) / 32768.f;
				for (size_t S = 0; S + Win <= Frames; S += Hop)
				{
					double E = 0.0;
					for (size_t F = S; F < S + Win; ++F) for (int K = 0; K < Channels; ++K) { const double V = Out.Pcm[F * size_t(Channels) + size_t(K)]; E += V * V; }
					if (E > Best) { Best = E; Out.PeakS = float((double(S) + 0.5 * double(Win)) / Rate); }
				}
				return true;
			}
			P = Body + ChunkSize + (ChunkSize & 1u);
		}
		Why = "no data chunk";
		return false;
	}

	bool RainBank::Usable() const
	{
		return Clip[int(RainClip::ExtLight)].Usable() && Clip[int(RainClip::ExtSteady)].Usable() && Clip[int(RainClip::ExtDownpour)].Usable();
	}

	bool LoadRainBank(const RainFileReader& Read, std::shared_ptr<RainBank>& Out, std::string& Why)
	{
		Why.clear();
		if (!Read) { Why = "no file reader"; return false; }
		auto Bank = std::make_shared<RainBank>();
		std::vector<uint8_t> Bytes;
		for (int I = 0; I < RainClipCount; ++I)
		{
			const char* File = RainClipFile(RainClip(I));
			std::string Err;
			Bytes.clear();
			if (!Read(File, Bytes)) Err = "missing";
			else if (!ParseRainWav(Bytes.data(), Bytes.size(), Bank->Clip[I], Err)) Bank->Clip[I] = RainClipData();
			if (!Err.empty()) Why += (Why.empty() ? "" : ", ") + std::string(File) + " (" + Err + ")";
		}
		Out = Bank;
		return Bank->Usable();
	}

	// ============================================================================================ logic

	RainLogic::RainLogic(std::shared_ptr<const RainBank> InBank, uint32_t Seed) : Bank(std::move(InBank)), Rng(Seed ? Seed : 1u)
	{
		SplashDue = -std::log(1.0 - 0.5) / RnSplashPerM;
	}

	uint32_t RainLogic::Rand() { Rng ^= Rng << 13; Rng ^= Rng >> 17; Rng ^= Rng << 5; return Rng; }
	double RainLogic::Rand01() { return (Rand() >> 8) * (1.0 / 16777216.0); }

	float RainLogic::ClipPeakS(RainClip C) const
	{
		return Bank && Bank->Clip[int(C)].Usable() ? Bank->Clip[int(C)].PeakS : 0.f;
	}

	void RainLogic::Shoot(RainClip C, float Gain, float Pan, float LowpassHz, float Rate, bool bInterior)
	{
		if (Bank && Bank->Clip[int(C)].Usable() && Bank->Clip[int(C)].PeakLevel > 0.f) Gain = std::min(Gain, float(RnShotPeak) / Bank->Clip[int(C)].PeakLevel);
		++O.LastSerial;
		if (O.LastSerial == 0) O.LastSerial = 1;                               // 0 marks an empty slot
		RainShot& S = O.Shots[(O.LastSerial - 1) % RainShotRing];
		S = RainShot{ O.LastSerial, int(C), Gain, float(RnCl(Pan, -1.0, 1.0)), LowpassHz, Rate, bInterior };
	}

	void RainLogic::Thunder(double DistanceM, double AzimuthRelDeg)
	{
		if (!std::isfinite(DistanceM) || DistanceM < 0.0) return;
		const double At = Time + DistanceM / RainPhys::SoundSpeedMs(TempC);
		int Slot = -1, Far = 0;
		for (int I = 0; I < 6; ++I)
		{
			if (Pend[I].At < 0.0) { Slot = I; break; }
			if (Pend[I].DistanceM > Pend[Far].DistanceM) Far = I;
		}
		if (Slot < 0)
		{
			if (DistanceM >= Pend[Far].DistanceM) return;                      // a storm of flashes: the nearest six are heard
			Slot = Far;
		}
		Pend[Slot] = PendingThunder{ At, DistanceM, RnFin(AzimuthRelDeg, 0.0) };
	}

	int RainLogic::PendingThunders() const
	{
		int N = 0;
		for (const PendingThunder& P : Pend) N += P.At >= 0.0 ? 1 : 0;
		return N;
	}

	const RainParams& RainLogic::Update(const RainIn& In, const std::vector<RainCar>& Cars)
	{
		if (!(In.Dt > 0.0) || !std::isfinite(In.Dt)) return O;                  // paused
		const double Dt = std::min(In.Dt, 0.25);
		Time += Dt;
		using namespace RainPhys;
		const double R = RnCl(RnFin(In.RainMmH, 0.0), 0.0, 400.0), Wet = RnCl01(In.Wetness), Pud = RnCl01(In.Puddle);
		const double Speed = std::fabs(RnCl(RnFin(In.SpeedMs, 0.0), -60.0, 60.0)), Inside = RnCl01(In.Interior01);
		const double Fol = RnCl01(In.Foliage01), Vil = RnCl01(In.Village01), Str = StreamGain(In.StreamM);
		TempC = RnCl(RnFin(In.TempC, 15.0), -60.0, 60.0);
		const bool bCov = In.bCovered;

		// ------------------------------------------------ loops
		auto Level = [](double Lufs, RainClip C) { return RnFromDb(Lufs - RainClipLufs(C)); };
		const double Flux = EnergyFluxDb(R, RnRefMmH);
		const Weights3 W = IntensityWeights(R);
		const double ExtG = RnFromDb(-RnCabInsulationDb * Inside);                // what the cab lets through of the outside
		const double CabG = Inside + (1.0 - Inside) * RnFromDb(RnRoofOutsideDb);   // the cab's own surfaces
		const double Open = bCov ? RnFromDb(RnCoveredDb) : 1.0;
		const bool bRain = R > 0.0;
		double T[RainLoopCount] = {};
		if (bRain)
		{
			const double Bed = RnBedLufs + Flux;
			T[int(RainClip::ExtLight)] = W.Light * Level(Bed, RainClip::ExtLight) * ExtG * Open;
			T[int(RainClip::ExtSteady)] = W.Steady * Level(Bed, RainClip::ExtSteady) * ExtG * Open;
			T[int(RainClip::ExtDownpour)] = W.Downpour * Level(Bed, RainClip::ExtDownpour) * ExtG * Open;
			if (!bCov)
			{
				T[int(RainClip::CabRoof)] = Level(RnRoofLufs + Flux, RainClip::CabRoof) * CabG;
				T[int(RainClip::Windscreen)] = Level(RnScreenLufs + Flux + 10.0 * std::log10(WindscreenPowerRatio(Speed)), RainClip::Windscreen) * CabG;
				if (In.bTarp) T[int(RainClip::Tarp)] = Level(RnTarpLufs + Flux, RainClip::Tarp) * ExtG;
				if (Fol > 0.0)
				{
					T[int(RainClip::LeavesLight)] = Fol * W.Light * Level(RnLeavesLufs + Flux, RainClip::LeavesLight) * ExtG;
					T[int(RainClip::LeavesHeavy)] = Fol * std::sqrt(W.Steady * W.Steady + W.Downpour * W.Downpour) * Level(RnLeavesLufs + Flux, RainClip::LeavesHeavy) * ExtG;
				}
				if (Pud > 0.0) T[int(RainClip::Puddles)] = Pud * Level(RnPuddlesLufs + Flux, RainClip::Puddles) * ExtG;
			}
		}
		// the gutters run on after the rain: the roof drains (rise 5 s, fall 30 s: design)
		RunoffMmH = RnApproach(RunoffMmH, R, Dt, R > RunoffMmH ? 5.0 : 30.0);
		if (R <= 0.0 && RunoffMmH < 0.01) RunoffMmH = 0.0;
		if (Vil > 0.0 && RunoffMmH > 0.0) T[int(RainClip::Gutter)] = Vil * Level(RnGutterLufs + EnergyFluxDb(RunoffMmH, RnRefMmH), RainClip::Gutter) * ExtG;
		if (Str > 0.0) T[int(RainClip::Stream)] = Str * Level(RnStreamLufs + 3.0 * Wet, RainClip::Stream) * ExtG;
		if (Pud > 0.0 && Speed > 3.0)
			T[int(RainClip::Spray)] = Pud * RnSmooth(3.0, 8.0, Speed) * Level(RnSprayLufs + RnSprayExponent * std::log10(Speed / 15.0), RainClip::Spray) * ExtG;
		for (int I = 0; I < RainLoopCount; ++I)
		{
			LoopS[I] = RnApproach(LoopS[I], RnCl(T[I], 0.0, 8.0), Dt, RnTauS);
			if (T[I] <= 0.0 && LoopS[I] < 1e-5) LoopS[I] = 0.0;
			O.Loop[I] = float(LoopS[I]);
		}
		StreamPanS = RnApproach(StreamPanS, StreamPan(In.StreamM, In.StreamAzDeg), Dt, RnPanTauS);
		O.StreamPan = float(StreamPanS);
		O.ExtLowpassHz = float(std::exp(std::log(20000.0) + (std::log(RnCabLowpassHz) - std::log(20000.0)) * Inside));
		O.Master = 1.f;

		// ------------------------------------------------ wipers: one recorded stroke pair per cycle at the mode's rate
		const double Cpm = WiperCyclesPerMin(In.Wipers, R);
		if (WiperPhase < 1.0) WiperPhase += Dt * WiperIdle;
		if (WiperPhase >= 1.0 && Cpm > 0.0)
		{
			WiperPhase -= std::floor(WiperPhase);
			WiperIdle = Cpm / 60.0;                                              // cycles per second
			const double SweepCpm = std::max(Cpm, WiperCyclesPerMin(WiperMode::Low, 0.0));   // intermittent: a low-speed sweep, then the dwell
			const RainClip C = RainClip(int(RainClip::Wiper1) + int(Rand() % 3u));
			Shoot(C, float(Level(RnWiperLufs, C) * CabG), 0.f, 20000.f, float(SweepCpm / WiperRecordedCpm), true);
			++NumWipes;
		}
		else if (WiperPhase >= 1.0) WiperPhase = 1.0;

		// ------------------------------------------------ splashes: puddle hits along the road travelled
		if (Pud > 0.0 && Speed > 2.0 && !bCov)
		{
			SplashDue -= Speed * Dt * Pud;
			while (SplashDue <= 0.0)
			{
				SplashDue += -std::log(1.0 - std::min(0.999999, Rand01())) / RnSplashPerM;
				const double Db = 20.0 * std::log10(RnCl(Speed / 10.0, 0.3, 3.0));
				Shoot(RainClip::Splash, float(Level(RnSplashLufs + Db, RainClip::Splash) * ExtG), float(Rand01() - 0.5), 20000.f, float(0.9 + 0.2 * Rand01()), false);
				++NumSplashes;
			}
		}

		// ------------------------------------------------ wet pass-bys: the clip's loud moment lands on the closest approach
		if (Wet > 0.2)
			for (const RainCar& Car : Cars)
			{
				if (!std::isfinite(Car.X + Car.Y + Car.Vx + Car.Vy)) continue;
				const double Rel = std::hypot(Car.Vx, Car.Vy);
				if (Rel < 8.0 || Rel > 120.0) continue;
				const double Tca = TimeToClosestS(Car.X, Car.Y, Car.Vx, Car.Vy), Miss = MissDistanceM(Car.X, Car.Y, Car.Vx, Car.Vy);
				if (Tca <= 0.0 || Miss > 12.0) continue;
				const RainClip C = RainClip(int(RainClip::Pass1) + int((uint32_t(Car.Id) * 2654435761u >> 16) % 3u));
				if (Tca > ClipPeakS(C)) continue;
				bool bSeen = false;
				int Free = 0;
				for (int I = 0; I < 32; ++I)
				{
					if (Passed[I].Id == Car.Id && Passed[I].Until > Time) bSeen = true;
					if (Passed[I].Until < Passed[Free].Until) Free = I;
				}
				if (bSeen) continue;
				Passed[Free] = PassMemo{ Car.Id, Time + Tca + 15.0 };
				const double Db = RnCl(-20.0 * std::log10(std::max(1.0, Miss) / 4.0), -20.0, 3.0) + RnCl(RnSprayExponent * std::log10(Rel / 25.0), -10.0, 6.0);
				const double SideY = Car.Y + Car.Vy * Tca;
				Shoot(C, float(Wet * Level(RnPassLufs + Db, C) * ExtG * Open), float(SideY < 0.0 ? -0.6 : 0.6), 20000.f, 1.f, false);
				++NumPasses;
			}

		// ------------------------------------------------ thunder due now
		for (PendingThunder& P : Pend)
		{
			if (P.At < 0.0 || Time < P.At) continue;
			const bool bCrack = P.DistanceM < CrackMaxM;
			const RainClip C = RainClip(int(bCrack ? RainClip::Crack1 : RainClip::Rumble1) + int(Rand() % 3u));
			const double Ref = bCrack ? RnCrackRefM : RnRumbleRefM;
			const double Lufs = (bCrack ? RnCrackLufs : RnRumbleLufs) + ThunderSpreadDb(P.DistanceM, Ref);
			const double G = Level(Lufs, C) * ExtG * (bCov ? 0.3 : 1.0);
			Shoot(C, float(G), float(0.8 * std::sin(P.Az * RnPi / 180.0)), float(ThunderCornerHz(P.DistanceM, Ref)), 1.f, false);
			P.At = -1.0;
		}
		return O;
	}

	// ============================================================================================ voice

	float RainVoice::Svf::Run(float X, const float* A)
	{
		const float V3 = X - Ic2;
		const float V1 = A[0] * Ic1 + A[1] * V3;
		const float V2 = Ic2 + A[1] * Ic1 + A[2] * V3;
		Ic1 = 2.f * V1 - Ic1;
		Ic2 = 2.f * V2 - Ic2;
		if (std::fabs(Ic1) < 1e-15f) Ic1 = 0.f;                                  // no denormals in the silence
		if (std::fabs(Ic2) < 1e-15f) Ic2 = 0.f;
		return V2;
	}

	RainVoice::RainVoice(std::shared_ptr<const RainBank> InBank, float SampleRate, uint32_t Seed) : Bank(std::move(InBank)), Fs(SampleRate > 1000.f ? SampleRate : 48000.f)
	{
		uint32_t R = Seed ? Seed : 1u;
		for (int I = 0; I < RainLoopCount; ++I)
		{
			R ^= R << 13; R ^= R >> 17; R ^= R << 5;
			const size_t N = Bank ? Bank->Clip[I].Frames() : 0;
			LoopPos[I] = N ? double(R % N) : 0.0;                              // every loop from its own place: no two start in step
		}
	}

	int RainVoice::ActiveShots() const
	{
		int N = 0;
		for (const Shot& S : Shots) N += S.Clip >= 0 ? 1 : 0;
		return N;
	}

	float RainVoice::Sample(const RainClipData& C, double Pos, int Ch) const
	{
		const size_t N = C.Frames();
		const size_t I0 = size_t(Pos) % N, I1 = (I0 + 1) % N;
		const float Fr = float(Pos - std::floor(Pos));
		const int K = C.Channels == 2 ? Ch : 0;
		const float A = C.Pcm[I0 * size_t(C.Channels) + size_t(K)], B = C.Pcm[I1 * size_t(C.Channels) + size_t(K)];
		return (A + (B - A) * Fr) * (1.f / 32768.f) * (C.Channels == 1 ? 0.70710678f : 1.f);   // a mono file on both sides: its loudness as measured
	}

	void RainVoice::Render(float* Out, int Frames, const RainParams& P)
	{
		if (!Out || Frames <= 0) return;
		std::fill(Out, Out + size_t(Frames) * 2, 0.f);
		if (!Bank) return;

		// new one-shots: every ring slot with a serial newer than the last seen (at most the ring's eight)
		const uint32_t Last = P.LastSerial;
		for (int Pass = 0; Pass < RainShotRing && Last != SeenSerial; ++Pass)
		{
			int Next = -1;
			for (int I = 0; I < RainShotRing; ++I)
				if (P.Shots[I].Serial > SeenSerial && P.Shots[I].Serial <= Last && (Next < 0 || P.Shots[I].Serial < P.Shots[Next].Serial)) Next = I;
			if (Next < 0) break;
			const RainShot& Rs = P.Shots[Next];
			SeenSerial = Rs.Serial;
			if (Rs.Clip < 0 || Rs.Clip >= RainClipCount || !Bank->Clip[Rs.Clip].Usable() || !std::isfinite(Rs.Gain) || !std::isfinite(Rs.Rate)) continue;
			int Slot = 0;
			for (int I = 0; I < RainShotRing; ++I)
			{
				if (Shots[I].Clip < 0) { Slot = I; break; }
				if (Shots[I].Pos > Shots[Slot].Pos) Slot = I;                      // all busy: the one furthest along gives way
			}
			Shot& S = Shots[Slot];
			S = Shot();
			S.Clip = Rs.Clip;
			S.Gain = float(RnCl(Rs.Gain, 0.0, 16.0));
			const float Pan = float(RnCl(RnFin(Rs.Pan, 0.0), -1.0, 1.0));
			S.PanL = float(std::sqrt(2.0) * std::cos((Pan + 1.0) * RnPi / 4.0));
			S.PanR = float(std::sqrt(2.0) * std::sin((Pan + 1.0) * RnPi / 4.0));
			S.Step = float(RnCl(Rs.Rate, 0.25, 4.0) * Bank->Clip[Rs.Clip].SampleRate / Fs);
			const float Hz = float(RnCl(RnFin(Rs.LowpassHz, 20000.0), 20.0, 20000.0));
			S.Wet = 1.f - RnDryShare(Hz);
			RnSvfCoef(Hz, Fs, S.A);
			S.bInterior = Rs.bInterior;
		}
		SeenSerial = Last;

		// loop gains ramp over the block
		float Dg[RainLoopCount], Step[RainLoopCount];
		const float InvN = 1.f / float(Frames);
		for (int I = 0; I < RainLoopCount; ++I)
		{
			const float T = std::isfinite(P.Loop[I]) ? float(RnCl(P.Loop[I], 0.0, 8.0)) : 0.f;
			Dg[I] = Bank->Clip[I].Usable() ? (T - LoopG[I]) * InvN : -LoopG[I] * InvN;
			Step[I] = Bank->Clip[I].Usable() ? Bank->Clip[I].SampleRate / Fs : 0.f;
		}
		const float MasterT = std::isfinite(P.Master) ? float(RnCl(P.Master, 0.0, 4.0)) : 0.f, Dm = (MasterT - Master) * InvN;
		const double StreamA = (RnCl(RnFin(P.StreamPan, 0.0), -1.0, 1.0) + 1.0) * RnPi / 4.0;      // equal power, as the one-shots
		const float DPan[2] = { (float(std::sqrt(2.0) * std::cos(StreamA)) - StreamPanG[0]) * InvN, (float(std::sqrt(2.0) * std::sin(StreamA)) - StreamPanG[1]) * InvN };
		ExtHz = std::isfinite(P.ExtLowpassHz) ? float(RnCl(P.ExtLowpassHz, 20.0, 20000.0)) : 20000.f;
		float ExtA[3];
		RnSvfCoef(ExtHz, Fs, ExtA);
		const float ExtWet = 1.f - RnDryShare(ExtHz);
		const float Release = std::exp(-1.f / (0.2f * Fs));
		float Pk = 0.f;

		for (int F = 0; F < Frames; ++F)
		{
			float ExtL = 0.f, ExtR = 0.f, CabL = 0.f, CabR = 0.f;
			StreamPanG[0] += DPan[0]; StreamPanG[1] += DPan[1];
			for (int I = 0; I < RainLoopCount; ++I)
			{
				LoopG[I] += Dg[I];
				if (LoopG[I] <= 1e-7f && Dg[I] <= 0.f) { LoopG[I] = std::max(0.f, LoopG[I]); continue; }
				const RainClipData& C = Bank->Clip[I];
				float L = Sample(C, LoopPos[I], 0) * LoopG[I], R = Sample(C, LoopPos[I], 1) * LoopG[I];
				if (I == int(RainClip::Stream)) { L *= StreamPanG[0]; R *= StreamPanG[1]; }
				LoopPos[I] += Step[I];
				if (LoopPos[I] >= double(C.Frames())) LoopPos[I] -= double(C.Frames());
				if (I == int(RainClip::CabRoof) || I == int(RainClip::Windscreen)) { CabL += L; CabR += R; }
				else { ExtL += L; ExtR += R; }
			}
			for (Shot& S : Shots)
			{
				if (S.Clip < 0) continue;
				const RainClipData& C = Bank->Clip[S.Clip];
				if (S.Pos >= double(C.Frames() - 1)) { S.Clip = -1; continue; }
				float L = Sample(C, S.Pos, 0), R = Sample(C, S.Pos, 1);
				if (S.Wet > 0.f) { L += S.Wet * (S.Lp[0].Run(L, S.A) - L); R += S.Wet * (S.Lp[1].Run(R, S.A) - R); }
				L *= S.Gain * S.PanL; R *= S.Gain * S.PanR;
				S.Pos += S.Step;
				if (S.bInterior) { CabL += L; CabR += R; } else { ExtL += L; ExtR += R; }
			}
			const float FL = ExtLp[0].Run(ExtL, ExtA), FR = ExtLp[1].Run(ExtR, ExtA);
			ExtL += ExtWet * (FL - ExtL); ExtR += ExtWet * (FR - ExtR);
			Master += Dm;
			float L = (ExtL + CabL) * Master, R = (ExtR + CabR) * Master;
			// a safety limiter at -1 dBFS: instant attack, 0.2 s release (a near crack over a cloudburst)
			const float A = std::max(std::fabs(L), std::fabs(R));
			if (A * Limit > 0.89f) Limit = 0.89f / A;
			L *= Limit; R *= Limit;
			Limit = 1.f - (1.f - Limit) * Release;
			Out[2 * F] = L; Out[2 * F + 1] = R;
			Pk = std::max(Pk, std::max(std::fabs(L), std::fabs(R)));
		}
		Peak = Pk;
	}
}
