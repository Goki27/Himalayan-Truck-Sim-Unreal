#include "World/Core/HtsEnvState.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

#include "World/Core/HtsEnvMath.h"

namespace HtsEnv
{
	namespace
	{
		constexpr double SpeedOfSound = 343.0;
		constexpr double SnowIntensityFactor = 0.35;   // cold air holds less water: the same weather gives about a third of the water equivalent as snow
		constexpr double KWetPerS = 1.0 / 90.0;        // a road under steady rain is soaked within minutes
		constexpr double KDryBasePerS = 1.0 / 2400.0;  // a damp road in plain conditions loses most of its film in 40 minutes (x the dryness factor)
		constexpr double NightWindowBelowEV = 3.0;     // EV the auto-exposure window reaches below the lit-road centre when the lights are on (DESIGN VALUE, 3.0 since 30 Oct: at 5 white started at 0.075 cd/m2 and every lit surface clipped, at 1 the cab and road were black: sheets/exposure_floor_ladder.png; see Test_EnvState)

		double Hypot2(double X, double Y) { return std::sqrt(X * X + Y * Y); }

		HtsVeh::WindParams MakeWindParams(const Config& C)
		{
			HtsVeh::WindParams P;
			P.Seed = static_cast<uint32_t>(Mix64(C.Seed) >> 32) | 1u;
			P.RegionScale = Clamp(Finite(C.WindRegionScale, 1.0), 0.0, 5.0);
			P.PrevailingToDeg = Finite(C.PrevailingWindToDeg, 90.0);
			return P;
		}

		Config Sanitised(Config C)
		{
			C.TimeScale = Clamp(Finite(C.TimeScale, 1.0), 0.0, 100000.0);
			C.Where.LatDeg = Finite(C.Where.LatDeg, 29.597);
			C.Where.LonDeg = Finite(C.Where.LonDeg, 79.659);
			C.Where.UtcOffsetH = Finite(C.Where.UtcOffsetH, 5.5);
			return C;
		}

		/** Lower case letters and digits only: "Golden hour", "golden_hour" and "GoldenHour" are one name. */
		void Normalise(const char* In, char* Out, size_t Cap)
		{
			size_t N = 0;
			for (; In && *In && N + 1 < Cap; ++In)
				if (std::isalnum(static_cast<unsigned char>(*In))) Out[N++] = static_cast<char>(std::tolower(static_cast<unsigned char>(*In)));
			Out[N] = 0;
		}

		/** The height of the cloud base above sea level at a place of altitude Alt: the regime's, or the place's own plus the override's height above ground (a storm that rains below its cloud). */
		double EffectiveCloudBaseM(const Drivers& D, const Overrides& O, double Alt)
		{
			const double A = Finite(O.CloudBaseAboveGroundM, 0.0);
			return (A > 0.0 && A < 20000.0) ? Alt + A : D.CloudBaseM;
		}

		const char* const PresetNames[] = { "ClearNoon", "GoldenHour", "MonsoonDusk", "ValleyFogDawn", "SnowPass", "NightHeadlights", "StormInCloud", "OvercastWet", "StormBelowCloud" };

		Overrides ForcedRegime(Regime R, double Intensity = -1.0)
		{
			Overrides O;
			O.bRegime = true;
			O.Forced = R;
			O.Intensity01 = Intensity;
			return O;
		}
	}

	const char* PresetName(Preset P)
	{
		const int I = static_cast<int>(P);
		return I >= 0 && I < static_cast<int>(Preset::Count) ? PresetNames[I] : "?";
	}

	Preset PresetFromName(const char* Name)
	{
		char A[64];
		Normalise(Name, A, sizeof(A));
		if (!A[0]) return Preset::Count;
		if (std::strcmp(A, "stormafternoon") == 0) return Preset::StormInCloud;   // the old name
		for (int I = 0; I < static_cast<int>(Preset::Count); ++I)
		{
			char B[64];
			Normalise(PresetNames[I], B, sizeof(B));
			if (std::strcmp(A, B) == 0) return static_cast<Preset>(I);
		}
		return Preset::Count;
	}

	World::World(const Config& InConfig)
		: Cfg(Sanitised(InConfig)), Wx(InConfig.Seed), Wind(MakeWindParams(Sanitised(InConfig)))
	{
		SeekTo(Time);
	}

	void World::SetSeed(uint64_t Seed)
	{
		Cfg.Seed = Seed;
		Wx.SetSeed(Seed);
		Wind = HtsVeh::WindField(MakeWindParams(Cfg));
		SeekTo(Time);
	}

	void World::SetSite(const Site& Where)
	{
		Cfg.Where = Where;
		Cfg.Where.LatDeg = Finite(Where.LatDeg, 29.597);
		Cfg.Where.LonDeg = Finite(Where.LonDeg, 79.659);
		Cfg.Where.UtcOffsetH = Finite(Where.UtcOffsetH, 5.5);
		Refresh();
	}

	void World::SetTimeScale(double Scale) { Cfg.TimeScale = Clamp(Finite(Scale, 1.0), 0.0, 100000.0); }

	void World::SetOverrides(const Overrides& O)
	{
		Over = O;
		bWeatherEdited = true;
		Refresh();
	}

	const SunTimes& World::TimesOfDay(int64_t Day) const
	{
		if (CachedTimesDay != Day)
		{
			CachedTimes = SunTimesOfDay(Cfg.Where, Day);
			CachedTimesDay = Day;
		}
		return CachedTimes;
	}

	void World::Refresh()
	{
		Cur.AbsTime = Time.AbsSeconds();
		Cur.Hour = Time.Hour();
		Cur.C = ClimateOn(Time);
		Cur.D = Wx.At(Cur.AbsTime, Over);
		Cur.S = Sun(Cfg.Where, Time);
		Cur.M = Moon(Cfg.Where, Time);
		FogBank = FogBankAt(Time, Cur.D, TimesOfDay(Time.Day));
	}

	void World::InitFlags()
	{
		bRaining = Cur.D.RainMmH >= 0.5;
		bSnowing = SurfaceAt(2000.0).SnowM > 0.0 && false;
		bFogging = FogBank > 0.3;
		bLights = Cur.S.ElevDeg < 3.0;
		LastSunElev = Cur.S.ElevDeg;
		bSnowing = false;
	}

	Drivers World::CurrentDrivers() const { return Cur.D; }

	// ---- the valley fog bank -------------------------------------------------------------------------------------------------------------------

	double World::FogBankAt(const Clock& C, const Drivers& D, const SunTimes& T) const
	{
		if (!T.bRises || D.FogDay01 <= 0.0) return 0.0;
		const double H = C.Hour();
		const double Strength = D.FogDay01;
		const double Form = Smooth(T.RiseH - 3.5, T.RiseH - 1.0, H);                       // radiation fog forms in the last hours of the night
		const double LiftAt = T.RiseH + 1.0 + 2.5 * Strength + 1.5 * D.CloudCover;          // a thick bank under cloud stays longest
		const double Lift = 1.0 - Smooth(LiftAt, LiftAt + 1.5, H);
		const double Calm = 1.0 - Smooth(1.4, 2.4, D.WindScale);                            // wind stirs it away
		const double Dry = 1.0 - 0.6 * Clamp01(D.RainMmH / 2.0);                            // heavy rain washes it out; drizzle keeps it
		return Clamp01(Strength * Form * Lift * Calm * Dry);
	}

	// ---- stepping --------------------------------------------------------------------------------------------------------------------------------

	void World::Advance(double RealDt)
	{
		if (!(RealDt > 0.0)) return;
		Accum += std::min(RealDt, 1.0);
		while (Accum >= 0.1)
		{
			Accum -= 0.1;
			if (!bFreezeTime) StepSim(0.1 * Cfg.TimeScale);
			else if (bWeatherEdited) StepStanding(0.1 * Cfg.TimeScale);   // a frozen clock holds the sun and the hour; once the weather was changed the film and puddles follow it (a preset shot that nobody touched stays as composed)
		}
	}

	void World::StepStanding(double SimSeconds)
	{
		if (!(SimSeconds > 0.0)) return;
		double Left = std::min(SimSeconds, MaxAdvanceS);
		while (Left > 1e-9)
		{
			const double Dt = std::min(Left, ChunkS);
			Chunk(Dt, Over, false, true);
			Left -= Dt;
		}
	}

	void World::StepSim(double SimSeconds)
	{
		if (!(SimSeconds > 0.0)) return;
		const double S = std::min(SimSeconds, MaxAdvanceS);
		if (S > 2.0 * 86400.0)
		{
			// a jump of days: the surfaces keep only their last 36 hours, so rebuild instead of stepping
			Time.Advance(S);
			RebuildSurfaces(nullptr, 0.0);
			return;
		}
		Integrate(S, Over);
	}

	void World::Integrate(double Sim, const Overrides& O)
	{
		double Left = Sim;
		while (Left > 1e-9)
		{
			const double Dt = std::min(Left, ChunkS);
			Chunk(Dt, O, true);
			Left -= Dt;
		}
	}

	/** The surfaces of every altitude band for Dt simulated seconds under the drivers D (the wet film and the puddles relax toward their steady state over FilmDt, which is Dt in a step and "forever" in SettleSurfaces). */
	void World::StepSurfaces(double Dt, double FilmDt, const Drivers& D, const MonthClimate& C, double Hour, double SunTerm)
	{
		const double OrographicRef = OrographicRainFactor(ReferenceAltitudeM);
		for (int B = 0; B < BandCount; ++B)
		{
			const double Alt = B * BandSpacingM;
			const double Rain01 = Clamp01(D.RainMmH / 10.0);
			const double T = TemperatureC(C, Hour, Alt, D.CloudCover, Rain01, 0.3) + D.TempOffsetC;
			const double Rate = D.RainMmH * OrographicRainFactor(Alt) / OrographicRef;
			const double SnowFrac = SnowFraction(T);
			const double Liquid = Rate * (1.0 - SnowFrac);
			const double Snowfall = Rate * SnowFrac * SnowIntensityFactor;
			const double WindMs = Wind.MeanSpeed(Alt) * D.WindScale;
			const double Dryness = (0.15 + 1.4 * SunTerm) * Clamp(std::exp(0.06 * (T - 15.0)), 0.1, 3.0) * Clamp(0.7 + 0.15 * WindMs, 0.7, 2.0) * (1.0 - 0.6 * D.Humidity * D.Humidity);
			Surface& Sf = Bands[B];

			// wet film: dW/dt = kWet R (1 - W) - kDry (1 - R) W, exact for a constant R over the step
			const double R = 1.0 - std::exp(-Liquid / 1.5);
			const double KDry = KDryBasePerS * Dryness;
			const double K = KWetPerS * R + KDry * (1.0 - R);
			if (K > 1e-12)
			{
				const double Weq = KWetPerS * R / K;
				Sf.Wetness = Clamp01(Weq + (Sf.Wetness - Weq) * std::exp(-K * FilmDt));
			}
			// puddles: only heavy rain fills them, and they outlast the film
			const double Rh = Clamp01((Liquid - 5.0) / 15.0);
			const double KP = Rh / 900.0;
			const double KD = (1.0 - Rh) * Clamp(std::sqrt(Dryness), 0.3, 1.7) / 18000.0;
			if (KP + KD > 1e-12)
			{
				const double Peq = KP / (KP + KD);
				Sf.Puddle = Clamp01(Peq + (Sf.Puddle - Peq) * std::exp(-(KP + KD) * FilmDt));
			}
			// snow: water equivalent x 10 as depth; a warm road holds less of it; degree-day melt helped by the sun
			const double Deposit = Snowfall * 0.01 / 3600.0 * Clamp01(0.4 - 0.2 * T);
			const double Melt = std::max(0.0, T + 3.0 * SunTerm) * 4.6e-7;
			Sf.SnowM = Clamp(Sf.SnowM + (Deposit - Melt) * Dt, 0.0, 2.0);
			// black ice: a wet road below freezing, faster to form than to thaw
			const double IceTarget = Sf.Wetness * (1.0 - Smooth(-1.5, 0.5, T)) * (Sf.SnowM < 0.01 ? 1.0 : 0.3);
			const double Tau = IceTarget > Sf.Ice ? 1200.0 : 900.0;
			Sf.Ice = Clamp01(Sf.Ice + (IceTarget - Sf.Ice) * (1.0 - std::exp(-Dt / Tau)));
		}
	}

	void World::SettleSurfaces()
	{
		// "it has been like this for a while": the steady state of the film model under the weather of this moment (snow and ice keep their depth: they take hours to build)
		const Clock Now = Time;
		const Drivers D = Wx.At(Now.AbsSeconds(), Over);
		const SunState S = Sun(Cfg.Where, Now);
		const double SunTerm = Clamp01(std::sin(Rad(S.ElevDeg))) * (1.0 - 0.75 * D.CloudCover);
		StepSurfaces(0.0, 1e12, D, ClimateOn(Now), Now.Hour(), SunTerm);
		Refresh();
	}

	void World::Chunk(double Dt, const Overrides& O, bool bEvents, bool bClockStands)
	{
		const double T0 = Time.AbsSeconds();
		const double Mid = bClockStands ? T0 : T0 + 0.5 * Dt;   // a standing clock: the surfaces relax under the weather of this very moment
		const Clock MidClock = Clock::FromAbsSeconds(Mid);
		const MonthClimate C = ClimateOn(MidClock);
		const Drivers D = Wx.At(Mid, O);
		const SunState S = Sun(Cfg.Where, MidClock);
		const double Hour = MidClock.Hour();
		const double SunTerm = Clamp01(std::sin(Rad(S.ElevDeg))) * (1.0 - 0.75 * D.CloudCover);

		const double OrographicRef = OrographicRainFactor(ReferenceAltitudeM);
		if (!bFreezeSurfaces) StepSurfaces(Dt, Dt, D, C, Hour, SunTerm);
		// mist: the memory of recent rain, quick to build, slow to thin out
		{
			const double Target = Clamp01(D.RainMmH);
			const double Tau = Target > Mist ? 600.0 : 9000.0;
			Mist = Clamp01(Mist + (Target - Mist) * (1.0 - std::exp(-Dt / Tau)));
		}
		if (bClockStands) { Refresh(); return; }

		const double EBefore = LastSunElev;
		Time.Advance(Dt);
		++Steps;
		Refresh();

		if (!bEvents) return;
		const double T1 = Time.AbsSeconds();
		const double ENow = Cur.S.ElevDeg;
		auto Emit = [&](Event::Kind K, double At, double Value) {
			Event E;
			E.What = K;
			E.AbsTime = At;
			E.Value = Value;
			Push(E);
		};
		// sunrise and sunset at the instant the disc crosses the horizon (-0.833 deg, refraction and radius)
		const double Edge = -0.833;
		if ((EBefore < Edge) != (ENow < Edge))
		{
			const double F = Clamp01((Edge - EBefore) / (ENow - EBefore));
			Emit(ENow >= Edge ? Event::Kind::Sunrise : Event::Kind::Sunset, T0 + F * (T1 - T0), ENow);
		}
		LastSunElev = ENow;
		const bool bLightsNow = ENow < 3.0 ? true : (ENow > 5.0 ? false : bLights);
		if (bLightsNow != bLights) { bLights = bLightsNow; Emit(bLights ? Event::Kind::LightsOn : Event::Kind::LightsOff, T1, ENow); }
		const bool bRainNow = Cur.D.RainMmH >= 0.5 ? true : (Cur.D.RainMmH < 0.2 ? false : bRaining);
		if (bRainNow != bRaining) { bRaining = bRainNow; Emit(bRaining ? Event::Kind::RainStart : Event::Kind::RainStop, T1, Cur.D.RainMmH); }
		const double Snow2000 = Cur.D.RainMmH * OrographicRainFactor(2000.0) / OrographicRef * SnowFraction(TemperatureC(Cur.C, Cur.Hour, 2000.0, Cur.D.CloudCover, 0.0, 0.3) + Cur.D.TempOffsetC);
		const bool bSnowNow = Snow2000 >= 0.3 ? true : (Snow2000 < 0.1 ? false : bSnowing);
		if (bSnowNow != bSnowing) { bSnowing = bSnowNow; Emit(bSnowing ? Event::Kind::SnowStart : Event::Kind::SnowStop, T1, Snow2000); }
		const bool bFogNow = FogBank > 0.3 ? true : (FogBank < 0.15 ? false : bFogging);
		if (bFogNow != bFogging) { bFogging = bFogNow; Emit(bFogging ? Event::Kind::FogForms : Event::Kind::FogLifts, T1, FogBank); }
		ScanLightning(T0, T1);
	}

	// ---- lightning -------------------------------------------------------------------------------------------------------------------------------

	bool World::StrikeInSlot(int64_t Slot, double& OutTime) const
	{
		const double Rate = Wx.At(static_cast<double>(Slot) + 0.5, Over).ThunderPerMin;
		if (Rate <= 0.0) return false;
		const uint64_t K = static_cast<uint64_t>(Slot);
		if (Unit(Hash(Cfg.Seed, K, 400)) >= Rate / 60.0) return false;
		OutTime = static_cast<double>(Slot) + Unit(Hash(Cfg.Seed, K, 401));
		return true;
	}

	double World::LightningAt(double AbsTime) const
	{
		const double T = Clamp(Finite(AbsTime, 0.0), -1e13, 1e13);
		const int64_t K = static_cast<int64_t>(std::floor(T));
		double Best = 0.0;
		for (int64_t Slot = K - 1; Slot <= K; ++Slot)
		{
			double Ts;
			if (!StrikeInSlot(Slot, Ts)) continue;
			const double Tau = T - Ts;
			if (Tau < 0.0 || Tau > 2.0) continue;
			double F = Tau < 0.08 ? 1.0 : std::exp(-(Tau - 0.08) / 0.12);      // the stroke, a plateau and a fall
			const double Tau2 = Tau - 0.22;                                      // the return stroke
			if (Tau2 >= 0.0) F = std::max(F, 0.75 * (Tau2 < 0.06 ? 1.0 : std::exp(-(Tau2 - 0.06) / 0.10)));
			Best = std::max(Best, F);
		}
		return Best < 0.01 ? 0.0 : Clamp01(Best);
	}

	void World::ScanLightning(double T0, double T1)
	{
		if (Cur.D.ThunderPerMin <= 0.0 && Wx.At(0.5 * (T0 + T1), Over).ThunderPerMin <= 0.0) return;
		const int64_t First = static_cast<int64_t>(std::floor(T0)), Last = static_cast<int64_t>(std::floor(T1));
		if (Last - First > 600) return;
		for (int64_t Slot = First; Slot <= Last; ++Slot)
		{
			double Ts;
			if (!StrikeInSlot(Slot, Ts) || !(Ts > T0 && Ts <= T1)) continue;
			const uint64_t K = static_cast<uint64_t>(Slot);
			Event Flash;
			Flash.What = Event::Kind::Lightning;
			Flash.AbsTime = Ts;
			Flash.Value = 400.0 + 7600.0 * Unit(Hash(Cfg.Seed, K, 402));
			Flash.Azimuth = 360.0 * Unit(Hash(Cfg.Seed, K, 403));
			Push(Flash);
			Event Thunder = Flash;
			Thunder.What = Event::Kind::Thunder;
			Thunder.AbsTime = Ts + Flash.Value / SpeedOfSound;   // sound is slow: the consumer waits for the clock to reach this
			Push(Thunder);
		}
	}

	// ---- events ----------------------------------------------------------------------------------------------------------------------------------

	void World::Push(const Event& E)
	{
		if (EventCount >= QueueSize) { ++Dropped; return; }
		Queue[(EventHead + EventCount) % QueueSize] = E;
		++EventCount;
	}

	int World::PopEvents(Event* Out, int Max)
	{
		if (!Out || Max <= 0) return 0;
		const int N = std::min(Max, EventCount);
		for (int I = 0; I < N; ++I) Out[I] = Queue[(EventHead + I) % QueueSize];
		EventHead = (EventHead + N) % QueueSize;
		EventCount -= N;
		return N;
	}

	// ---- seeking ---------------------------------------------------------------------------------------------------------------------------------

	void World::RebuildSurfaces(const Overrides* History, double EndsBeforeS)
	{
		const double Target = Time.AbsSeconds();
		for (Surface& S : Bands) S = Surface();
		Mist = 0.0;
		Accum = 0.0;
		double Start = std::floor((Target - HistoryS) / ChunkS) * ChunkS;
		Time = Clock::FromAbsSeconds(Start);
		const double HistoryUntil = Target - EndsBeforeS;
		const bool bSavedFreeze = bFreezeSurfaces;
		bFreezeSurfaces = false;
		for (int Guard = 0; Guard < 2000 && Time.AbsSeconds() < Target - 1e-9; ++Guard)
		{
			const double Now = Time.AbsSeconds();
			const double Dt = std::min(ChunkS, Target - Now);
			const Overrides& O = (History && Now + Dt <= HistoryUntil + 1e-9) ? *History : Over;
			Chunk(Dt, O, false);
		}
		bFreezeSurfaces = bSavedFreeze;
		Time = Clock::FromAbsSeconds(Target);
		Refresh();
		InitFlags();
		EventCount = 0;
		bWeatherEdited = false;   // the surfaces were just built for this weather
		EventHead = 0;
	}

	void World::SeekTo(const Clock& At)
	{
		Time = At;
		RebuildSurfaces(nullptr, 0.0);
	}

	void World::SeekWithHistory(const Clock& At, const Overrides& History, double HistoryEndsHoursBefore)
	{
		Time = At;
		RebuildSurfaces(&History, Clamp(Finite(HistoryEndsHoursBefore, 0.0), 0.0, 36.0) * 3600.0);
	}

	void World::ApplyPreset(Preset P)
	{
		const int I = static_cast<int>(P);
		if (I < 0 || I >= static_cast<int>(Preset::Count)) return;
		int Year = 2026, Month = 10, Day = 14;
		double Hour = 12.0, SunOffsetH = 0.0;
		enum class Anchor { Clock, Rise, Set } At = Anchor::Clock;
		Overrides Now, History;
		bool bHistory = false;
		double EndsBefore = 0.0;
		switch (P)
		{
		case Preset::ClearNoon:
			Month = 10; Day = 14; Hour = 12.0;
			Now = ForcedRegime(Regime::Clear);
			break;
		case Preset::GoldenHour:
			Month = 10; Day = 20; At = Anchor::Set; SunOffsetH = -0.55;
			Now = ForcedRegime(Regime::Fair);
			History = ForcedRegime(Regime::Rain, 0.6);   // it rained in the afternoon; the road is still drying and shines in the low sun
			bHistory = true; EndsBefore = 1.5;
			break;
		case Preset::MonsoonDusk:
			Month = 7; Day = 22; At = Anchor::Set; SunOffsetH = 0.2;
			Now = ForcedRegime(Regime::Rain, 0.8);
			break;
		case Preset::ValleyFogDawn:
			Month = 12; Day = 10; At = Anchor::Rise; SunOffsetH = 0.15;
			Now = ForcedRegime(Regime::Fair);
			Now.FogBias = 0.6;                                // a bank of 0.6: about 190 m of sight in its heart (1.0 is a wall of 40 m)
			break;
		case Preset::SnowPass:
			Month = 1; Day = 18; Hour = 10.0;
			Now = ForcedRegime(Regime::LightRain, 1.0);        // falls as snow where it is cold: from about 1,000 m up on the hero road, rain below
			Now.TempOffsetC = -5.5;                            // on top of the 4.5 degrees a winter disturbance brings by itself
			History = ForcedRegime(Regime::LightRain, 0.5);    // a day and a half of light snow made the cover
			History.TempOffsetC = -2.0;                  // milder through the nights before, so the plain stays free of snow
			bHistory = true; EndsBefore = 0.0;
			break;
		case Preset::NightHeadlights:
			Month = 11; Day = 9; Hour = 22.5;                 // 4 hours before the new moon of November 2026
			Now = ForcedRegime(Regime::Clear);
			History = ForcedRegime(Regime::Rain, 0.5);
			bHistory = true; EndsBefore = 6.0;
			break;
		case Preset::StormInCloud:
			Month = 7; Day = 18; Hour = 16.33;
			Now = ForcedRegime(Regime::Storm, 0.7);
			break;
		case Preset::OvercastWet:
			Month = 8; Day = 25; Hour = 10.5;
			Now = ForcedRegime(Regime::Overcast);
			History = ForcedRegime(Regime::Rain, 0.5);
			bHistory = true; EndsBefore = 1.0;
			break;
		case Preset::StormBelowCloud:
			// the same storm as StormInCloud, but a convective storm over the valley: its base 1,000 m above the road (monsoon cloud bases are 500 .. 1,000 m above ground in lidar at Pune, under 2 km in aircraft data; nothing specific to Kumaon: class E)
			Month = 7; Day = 18; Hour = 16.33;
			Now = ForcedRegime(Regime::Storm, 0.7);
			Now.CloudBaseAboveGroundM = 1000.0;
			break;
		default: break;
		}
		Clock C = Clock::FromDate(Year, Month, Day, Hour);
		if (At != Anchor::Clock)
		{
			const SunTimes T = SunTimesOfDay(Cfg.Where, C.Day);
			C.SetHour((At == Anchor::Rise ? T.RiseH : T.SetH) + SunOffsetH);
		}
		Over = Now;
		bFreezeTime = true;
		bFreezeSurfaces = false;
		if (bHistory) SeekWithHistory(C, History, EndsBefore);
		else SeekTo(C);
		// a preset that rains says "it has been raining like this for a while": the road is at the steady state of the film model for that rain (one model: the same function as the steps)
		if (!bHistory && Cur.D.RainMmH >= 0.5) SettleSurfaces();
	}

	// ---- sampling --------------------------------------------------------------------------------------------------------------------------------

	Surface World::SurfaceAt(double AltitudeM) const
	{
		const double X = Clamp(Finite(AltitudeM, ReferenceAltitudeM) / BandSpacingM, 0.0, BandCount - 1.0);
		const int I = std::min(static_cast<int>(X), BandCount - 2);
		const double T = X - I;
		const Surface& A = Bands[I];
		const Surface& B = Bands[I + 1];
		Surface R;
		R.Wetness = Lerp(A.Wetness, B.Wetness, T);
		R.Puddle = Lerp(A.Puddle, B.Puddle, T);
		R.SnowM = Lerp(A.SnowM, B.SnowM, T);
		R.Ice = Lerp(A.Ice, B.Ice, T);
		return R;
	}

	namespace
	{
		/** Share of the road that is white under a snow depth: 3 cm cover it. */
		double SnowCover(double DepthM) { return Smooth(0.0, 0.03, DepthM); }

		/** The grip of a road: the wet film costs 35 % like HtsVeh::WetMu, standing water a little more, snow brings it to 0.25 and black ice to 0.10 of the dry asphalt value. */
		double GripOf(const Surface& S)
		{
			double Mu = (1.0 - 0.35 * Clamp01(S.Wetness)) * (1.0 - 0.15 * Clamp01(S.Puddle) * Clamp01(S.Wetness));
			const double Cover = SnowCover(S.SnowM);
			Mu = Lerp(Mu, 0.25, Cover);
			Mu = Lerp(Mu, 0.10, Clamp01(S.Ice) * (1.0 - Cover));
			return Clamp(Mu, 0.05, 1.0);
		}
	}

	Sample World::SampleAt(const SiteQuery& Q) const
	{
		Sample S;
		std::memset(&S, 0, sizeof(S));   // no stray bytes in the padding: two equal samples compare equal
		const Drivers& D = Cur.D;
		const double Alt = Clamp(Finite(Q.AltitudeM, ReferenceAltitudeM), -500.0, 9000.0);
		const double Valley = Clamp01(Finite(Q.ValleyDepth01, 0.5));
		const bool bCovered = Q.bCovered;

		// air
		const double Rain01 = Clamp01(D.RainMmH / 10.0);
		S.TempC = TemperatureC(Cur.C, Cur.Hour, Alt, D.CloudCover, Rain01, Valley) + D.TempOffsetC;
		S.PressureHpa = PressureHpa(Alt, D.PressureAnomalyHpa);

		// precipitation
		const double Rate = D.RainMmH * OrographicRainFactor(Alt) / OrographicRainFactor(ReferenceAltitudeM);
		const double SnowFrac = SnowFraction(S.TempC);
		if (!bCovered)
		{
			S.RainMmH = Rate * (1.0 - SnowFrac);
			S.SnowfallMmH = Rate * SnowFrac * SnowIntensityFactor;
		}

		// the road
		Surface Sf = SurfaceAt(Alt);
		if (bCovered)
		{
			Sf.Wetness *= 0.5;
			Sf.Puddle *= 0.5;
			Sf.SnowM = 0.0;
			Sf.Ice *= 0.5;
		}
		S.Wetness = Sf.Wetness;
		S.Puddle = Sf.Puddle;
		S.SnowDepthM = Sf.SnowM;
		S.SnowCover01 = SnowCover(Sf.SnowM);
		S.Ice01 = Sf.Ice;
		S.GripScale = GripOf(Sf);

		// fog: valley bank, mist after rain, and the cloud itself on the hills
		const double Cover = Clamp01((D.CloudCover - 0.5) * 2.0);
		const double CloudBase = EffectiveCloudBaseM(D, Over, Alt);
		const double InCloud = Cover * Smooth(CloudBase - 50.0, CloudBase + 300.0, Alt) * (1.0 - Smooth(CloudBase + 1300.0, CloudBase + 2000.0, Alt));
		const double ValleyFog = FogBank * Smooth(0.35, 0.8, Valley) * (1.0 - Smooth(2200.0, 3200.0, Alt));
		const double MistAmt = 0.5 * Mist * (1.0 - Clamp01(D.RainMmH / 3.0)) * Smooth(0.6, 0.9, D.Humidity) * (0.3 + 0.7 * Valley);
		double Fog = 1.0 - (1.0 - ValleyFog) * (1.0 - MistAmt) * (1.0 - InCloud);
		if (bCovered) Fog *= 0.5;
		S.FogAmount01 = Clamp01(Fog);
		S.Humidity = Clamp01(D.Humidity + 0.3 * S.FogAmount01);
		S.AirDensityKgM3 = AirDensityKgM3(S.TempC, S.PressureHpa, S.Humidity);

		// sight
		const double VisFog = 2000.0 * std::pow(0.02, S.FogAmount01);            // 2 km at the edge of a bank, 40 m in its heart
		const double Beta = ExtinctionFromVisibility(Cur.C.HazeVisibilityKm * 1000.0) + std::max(0.0, ExtinctionFromVisibility(VisFog) - ExtinctionFromVisibility(2000.0))
			+ RainExtinction(S.RainMmH) + SnowExtinction(S.SnowfallMmH);
		S.ExtinctionPerM = Beta;
		S.VisibilityM = VisibilityFromExtinction(Beta);

		// wind
		const HtsVeh::V3 W = Wind.WindAt(Q.XGame, Q.YGame, Alt, Q.Exposure01, Cur.AbsTime) * (D.WindScale * (bCovered ? 0.2 : 1.0));
		S.WindX = W.X;
		S.WindY = W.Y;
		S.WindZ = 0.0;
		S.WindSpeedMs = Hypot2(W.X, W.Y);
		if (S.WindSpeedMs > 45.0)
		{
			const double K = 45.0 / S.WindSpeedMs;
			S.WindX *= K;
			S.WindY *= K;
			S.WindSpeedMs = 45.0;
		}

		// light
		S.SunElevDeg = Cur.S.ElevDeg;
		const double Atten = Clamp01(D.CloudCover * (0.6 + 0.6 * D.CloudThickness));
		S.Darkness01 = Clamp01(1.0 - Smooth(-10.0, 6.0, Cur.S.ElevDeg) + 0.25 * Atten * D.CloudThickness * Smooth(-10.0, 6.0, Cur.S.ElevDeg));
		if (!bCovered && D.ThunderPerMin > 0.0) S.Lightning01 = LightningAt(Cur.AbsTime);

		S.bNeedHeadlights = (Cur.S.ElevDeg < 3.0 || S.Darkness01 > 0.35 || S.VisibilityM < 500.0 || S.RainMmH > 8.0) ? 1 : 0;
		S.bFog = S.VisibilityM < 600.0 ? 1 : 0;
		S.bPrecipitation = (S.RainMmH + S.SnowfallMmH) > 0.05 ? 1 : 0;
		S.bFreezing = S.TempC < 0.0 ? 1 : 0;
		return S;
	}

	Look World::MakeLook(const SiteQuery& Camera) const
	{
		const Sample S = SampleAt(Camera);
		const Drivers& D = Cur.D;
		Look L;
		std::memset(&L, 0, sizeof(L));
		const double Alt = Clamp(Finite(Camera.AltitudeM, ReferenceAltitudeM), -500.0, 9000.0);

		const double SinSun = std::max(0.0, std::sin(Rad(Cur.S.ElevDeg)));
		const double Atten = Clamp01(D.CloudCover * (0.6 + 0.6 * D.CloudThickness));
		const double ClearSky = SkyLux(Cur.S.ElevDeg);
		const double FullSun = SunDirectLux(Cur.S.ElevDeg);
		const double OvercastSky = 0.25 * (FullSun * SinSun + ClearSky) * (1.0 - 0.55 * D.CloudThickness);
		L.SunElevDeg = Cur.S.ElevDeg;
		L.SunAzDeg = Cur.S.AzDeg;
		L.SunLux = FullSun * (1.0 - 0.97 * Atten) * (1.0 - 0.5 * S.FogAmount01);
		L.SunKelvin = SunColourKelvin(Cur.S.ElevDeg);
		L.SunTopLux = 127500.0 * (1.0 - 0.97 * Atten) * (1.0 - 0.5 * S.FogAmount01);
		L.SkyLux = Lerp(ClearSky, OvercastSky, Atten) * (1.0 - 0.4 * S.FogAmount01);

		L.MoonElevDeg = Cur.M.ElevDeg;
		L.MoonAzDeg = Cur.M.AzDeg;
		L.MoonIlluminated = Cur.M.Illuminated;
		L.MoonPhase = Cur.M.Phase;
		L.MoonLux = MoonDirectLux(Cur.M) * (1.0 - 0.8 * Atten);
		const double SinMoon = std::max(0.0, std::sin(Rad(Cur.M.ElevDeg)));
		// the natural night sky (NightSkyClearLux under a clear sky, NightSkyOvercastLux under full cloud; 31 Oct, was a design floor of 0.04 lux): full with the sun below -14 deg,
		// gone at -6 deg, and only what the moon does not already give
		const double NightSky = NightSkyClearLux + (NightSkyOvercastLux - NightSkyClearLux) * Atten;
		L.GlowLux = (1.0 - Smooth(-14.0, -6.0, Cur.S.ElevDeg)) * Clamp(NightSky - L.MoonLux * SinMoon, 0.0, NightSky);
		L.GlowElevDeg = 62.0;   // from above and a little aside: the ground and the road are lit, the walls less
		L.GlowAzDeg = 225.0;
		L.SceneLux = L.SunLux * SinSun + L.SkyLux + L.MoonLux * SinMoon;
		// the engine's sky capture sees the atmosphere lit by the sun light cut to SunTopLux, so it gives about ClearSky x that share: the diffuse light of a clouded day (SkyLux) needs the SkyLight and the sky dome scaled up to it
		L.SkyDiffuseBoost = (SinSun > 0.05 && ClearSky > 500.0) ? Clamp(L.SkyLux / std::max(ClearSky * L.SunTopLux / 127500.0, 1.0), 1.0, 12.0) : 1.0;
		// its colour: the engine's sky is the clear atmosphere (taken as 15,000 K; a clear blue sky is 12,000 .. 27,000 K, class E), an overcast one is about 6,750 K (uniform overcast 7,000 K, overcast daylight 6,500 K:
		// colour temperature tables). OvercastTint = linear sRGB of the Planckian 6,750 K / of 15,000 K, scaled to luminance 1; the cloud's attenuation says how far toward it
		{
			static const double OvercastTint[3] = { 1.253, 0.964, 0.605 };
			const double W = (SinSun > 0.05 && ClearSky > 500.0) ? Atten : 0.0;
			for (int K = 0; K < 3; ++K) L.SkyDiffuseTint[K] = 1.0 + (OvercastTint[K] - 1.0) * W;
		}

		const double MoonGlare = 0.6 * Cur.M.Illuminated * (Cur.M.ElevDeg > 0.0 ? 1.0 : 0.0);
		L.StarVisibility01 = Clamp01((1.0 - Smooth(-18.0, -8.0, Cur.S.ElevDeg)) * (1.0 - 0.9 * D.CloudCover) * (1.0 - MoonGlare) * (1.0 - S.FogAmount01));

		L.CloudCover = D.CloudCover;
		L.CloudThickness = D.CloudThickness;
		const double CloudBase = EffectiveCloudBaseM(D, Over, Alt);
		L.CloudBaseM = CloudBase;
		L.CloudSpeedMs = 4.0 + 6.0 * D.WindScale;
		L.CloudDirDeg = Finite(Cfg.PrevailingWindToDeg, 90.0);
		L.CloudImmersion01 = Clamp01(Clamp01((D.CloudCover - 0.5) * 2.0) * Smooth(CloudBase - 50.0, CloudBase + 300.0, Alt) * (1.0 - Smooth(CloudBase + 1300.0, CloudBase + 2000.0, Alt)));

		L.RainMmH = S.RainMmH;
		L.SnowfallMmH = S.SnowfallMmH;
		L.Rain01 = Clamp01(S.RainMmH / 25.0);
		L.Snow01 = Clamp01(S.SnowfallMmH / 2.5);
		L.HazeExtinctionPerM = ExtinctionFromVisibility(Cur.C.HazeVisibilityKm * 1000.0);
		L.FogExtinctionPerM = std::max(0.0, S.ExtinctionPerM - L.HazeExtinctionPerM);
		L.FogAmount01 = S.FogAmount01;
		L.VisibilityM = S.VisibilityM;
		L.Lightning01 = S.Lightning01;
		L.Wetness = S.Wetness;
		L.Puddle = S.Puddle;
		L.SnowCover01 = S.SnowCover01;
		L.Ice01 = S.Ice01;
		L.Darkness01 = S.Darkness01;
		L.SuggestedEV100 = Clamp(std::log2(std::max(L.SceneLux, 1e-9) / 2.5), -9.0, 17.0);
		if (S.bNeedHeadlights) L.SuggestedEV100 = std::max(L.SuggestedEV100, 1.0);   // lights on: exposed for the road a dipped beam lights (25 lux on dark asphalt = 0.8 cd/m2 = EV100 1), never for the starlight: at -9 a beam is a white blob and the rest black
		// the auto exposure window: +-1.5 EV by day; with the lights on it reaches 10 EV down to the dark, so the eye adapts to a night with nothing lit (trees, spill, sky glow) and settles on a lit road when there is one (a window of -1..3 crushed the whole night to black)
		L.ExposureMinEV = Clamp(L.SuggestedEV100 - (S.bNeedHeadlights ? NightWindowBelowEV : 1.5), -9.0, 17.0);
		L.ExposureMaxEV = Clamp(L.SuggestedEV100 + 1.5, -9.0, 17.0);
		L.SaturationScale = Clamp(1.0 - 0.35 * Atten - 0.4 * S.FogAmount01 - 0.3 * S.Darkness01, 0.3, 1.0);
		L.WindSpeedMs = S.WindSpeedMs;
		L.WindDirDeg = Finite(Cfg.PrevailingWindToDeg, 90.0);
		L.TempC = S.TempC;
		L.bHeadlights = S.bNeedHeadlights;
		return L;
	}
}

namespace HtsEnv
{
	double DaylightFromSceneLux(double SceneLux)
	{
		constexpr double Night = 3.0, Day = 30000.0;
		if (!(SceneLux > Night)) return 0.0;   // NaN, negative, zero and the night itself
		if (SceneLux >= Day) return 1.0;
		return std::log10(SceneLux / Night) / std::log10(Day / Night);
	}
}
