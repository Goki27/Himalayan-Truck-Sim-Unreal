// The shared world state of the Himalayan Truck Sim: time of day and date, the seeded weather (HtsEnvWeather), the state of the road surface by altitude (wetness, puddles, snow, black ice), valley fog and
// mist, wind, temperature, air density, and the events the rest of the game listens to. Plain C++, no Unreal types, deterministic: the same seed and the same start give the same trailer shot.
//
// How it is used (Docs/WEATHER_SYSTEM.md):
//   * the game thread owns one World, calls Advance(realDt) every frame (or StepSim / SeekTo for a trailer), and PopEvents();
//   * every consumer asks for what it needs at ITS place: SampleAt(SiteQuery) gives a small trivially copyable Sample that is pushed by value into the vehicle physics input, the traffic DriverEnv and the audio.
//     The physics thread never reads the World;
//   * the sky actor calls MakeLook() for the camera and drives the sun, moon, clouds, fog, rain and exposure from it.
//
// Surface model (Docs/DECISIONS.md, 2026-10-26): per altitude band of 500 m the wet film W follows dW/dt = kWet R (1 - W) - kDry (1 - R) W (R the rain intensity 0..1, kDry set by sun, heat, wind and
// humidity), solved exactly per step so any step size is stable; puddles, snow depth (degree-day melt) and black ice follow the same pattern. The grip multiplier is the same 35 % wet loss as
// HtsVeh::WetMu, then snow (mu 0.25) and ice (mu 0.10) of the surface table.
#pragma once

#include <cstdint>
#include <type_traits>

#include "Vehicle/Core/HtsVehWind.h"
#include "World/Core/HtsEnvAstro.h"
#include "World/Core/HtsEnvClimate.h"
#include "World/Core/HtsEnvTime.h"
#include "World/Core/HtsEnvWeather.h"

namespace HtsEnv
{
	constexpr int BandCount = 9;                 // altitude bands of the surface state: 0, 500, ... 4,000 m
	constexpr double BandSpacingM = 500.0;
	constexpr double ReferenceAltitudeM = 1000.0;   // the altitude the regional rain intensity refers to
	/** The volumetric fog's scattering direction (Henyey-Greenstein asymmetry, the height fog's VolumetricFogScatteringDistribution): water droplets
	 *  in the visible, 0.83 .. 0.87 for spheres, about 97 % of the light scattered forward of 90 deg (Kokhanovsky, "Optical properties of terrestrial
	 *  clouds", sec. 3.1.4 / 3.2.4). The engine's default 0.2 sends a third back toward a driver behind his own lamps. Haze aerosols scatter less
	 *  forward (not sourced: a risk only where the volumetric fog runs in haze). */
	constexpr double FogDropletPhaseG = 0.85;
	/** The natural night sky on the ground, moonless (31 Oct, TIMELINE #23): clear 0.8 mlux, the US National Park Service Night Skies Program's natural
	 *  reference condition for moonless nights (horizontal illuminance) [S]; overcast about 0.1 mlux (clouds hide the stars and the airglow;
	 *  orders-of-magnitude tables) [S2]. It replaced a design floor of 0.04 lux (50 times the natural sky). A town's glow is not in it. */
	constexpr double NightSkyClearLux = 0.0008;
	constexpr double NightSkyOvercastLux = 0.0001;

	struct Config
	{
		Site Where;
		uint64_t Seed = 1;
		double TimeScale = 1.0;             // game seconds per real second (1 = real time; 60 = a day in 24 minutes)
		double PrevailingWindToDeg = 90.0;  // game axes: 0 = +X (east), 90 = +Y (south)
		double WindRegionScale = 1.0;
	};

	/** The surface of a road or the ground at one altitude. */
	struct Surface
	{
		double Wetness = 0.0;      // 0 dry .. 1 soaked film
		double Puddle = 0.0;       // 0 .. 1 share of the road under standing water
		double SnowM = 0.0;        // snow depth on the road in metres
		double Ice = 0.0;          // 0 .. 1 black ice on a wet, freezing road
	};

	/** Where a consumer is. Altitude is the REAL altitude (game height x the map's vertical scale). */
	struct SiteQuery
	{
		double AltitudeM = 1000.0;
		double ValleyDepth01 = 0.5;     // 0 ridge .. 1 valley floor (cold air and fog collect there)
		double Exposure01 = -1.0;       // 0 sheltered bend .. 1 exposed pass; below 0 = from the altitude
		double XGame = 0.0, YGame = 0.0;   // game metres: gusts travel across the map
		bool bCovered = false;          // inside a tunnel, under a roof: no rain, snow or wind, fog halved
	};

	/** What a vehicle, a driver or an audio voice needs, at one place and instant. Plain numbers, trivially copyable: pushed by value into the physics input, never read through a pointer. */
	struct Sample
	{
		double TempC = 15.0;
		double PressureHpa = 900.0;
		double AirDensityKgM3 = 1.1;
		double Humidity = 0.5;
		double RainMmH = 0.0;               // liquid rain at the place
		double SnowfallMmH = 0.0;           // snow, water equivalent
		double Wetness = 0.0;               // road film 0..1 (feeds HtsVeh::WetMu)
		double Puddle = 0.0;
		double SnowDepthM = 0.0;
		double SnowCover01 = 0.0;           // how much of the road is white (0 .. 1 at 3 cm)
		double Ice01 = 0.0;
		double GripScale = 1.0;             // multiplier of the dry-asphalt friction: 1 dry, about 0.65 soaked, 0.25 snow, 0.1 ice
		double VisibilityM = 25000.0;
		double ExtinctionPerM = 0.0;        // all air extinction (haze + rain + snow + fog + cloud)
		double FogAmount01 = 0.0;           // valley fog, mist and cloud immersion together, 0 clear .. 1 dense
		double WindX = 0.0, WindY = 0.0, WindZ = 0.0;   // m/s, game axes
		double WindSpeedMs = 0.0;
		double Lightning01 = 0.0;           // flash at this instant
		double SunElevDeg = 0.0;
		double Darkness01 = 0.0;            // 0 bright day .. 1 night
		uint8_t bNeedHeadlights = 0;        // dusk, night, fog or heavy rain
		uint8_t bFog = 0;                   // the traffic AI's DriverEnv.bFog: visibility short enough to slow down for
		uint8_t bPrecipitation = 0;
		uint8_t bFreezing = 0;
	};
	static_assert(std::is_trivially_copyable<Sample>::value, "Sample is pushed by value into other threads");

	/** Everything a sky actor needs to look right at the camera. */
	struct Look
	{
		double SunElevDeg = 0.0, SunAzDeg = 0.0, SunLux = 0.0, SunKelvin = 5800.0;     // lux is on a surface facing the sun, after the air and the clouds
		double SunTopLux = 127500.0;        // the same before the air: what the atmosphere sun light of the engine is set to (the sky atmosphere does the air); after the clouds
		double MoonElevDeg = 0.0, MoonAzDeg = 0.0, MoonLux = 0.0, MoonIlluminated = 0.0, MoonPhase = 0.0;
		double GlowLux = 0.0, GlowElevDeg = 62.0, GlowAzDeg = 225.0;   // the natural night sky (NightSkyClearLux clear, NightSkyOvercastLux overcast), from above, fading out through nautical twilight and not added on top of a real moon
		double SkyLux = 0.0;                // light of the sky dome on the ground, after the clouds (overcast light included)
		double SkyDiffuseBoost = 1.0;       // how many times brighter than the engine's own sky (the atmosphere lit by the cut sun light) the sky dome's luminance must be so that the diffuse light rendered equals SkyLux (applied once, to the dome: the real-time SkyLight capture follows it): 1 in a clear sky and at night, 3 .. 12 under thick cloud by day
		double SkyDiffuseTint[3] = { 1.0, 1.0, 1.0 };   // linear RGB multiplier of that dome (Rec.709 luminance 1; the SkyLight capture follows it): 1 in a clear sky and at night, toward 6,750 K (warmer, less blue) under thick cloud by day
		double SceneLux = 0.0;              // all light on a flat horizontal surface: for the exposure
		double StarVisibility01 = 0.0;
		double CloudCover = 0.0, CloudThickness = 0.0, CloudBaseM = 4500.0, CloudSpeedMs = 8.0, CloudDirDeg = 90.0;
		double CloudImmersion01 = 0.0;      // the camera is inside the cloud
		double Rain01 = 0.0, Snow01 = 0.0;  // 0..1 of the Niagara particle rate (rain: 25 mm/h and more is 1)
		double RainMmH = 0.0, SnowfallMmH = 0.0;
		double FogExtinctionPerM = 0.0;     // fog, rain, snow and cloud extinction at the camera without the clear-air haze: for the exponential height fog (the sky atmosphere does the haze)
		double HazeExtinctionPerM = 0.0;    // the clear-air haze of the month: sets the aerial perspective
		double FogAmount01 = 0.0;
		double VisibilityM = 25000.0;
		double Lightning01 = 0.0;
		double Wetness = 0.0, Puddle = 0.0, SnowCover01 = 0.0, Ice01 = 0.0;   // the global material parameters
		double Darkness01 = 0.0;
		double SuggestedEV100 = 14.0;       // exposure for this light, EV100 = log2(lux / 2.5)
		double ExposureMinEV = 12.5, ExposureMaxEV = 15.5;   // the narrow auto-exposure window around it
		double SaturationScale = 1.0;       // overcast, fog and night take colour out of the picture
		double WindSpeedMs = 0.0, WindDirDeg = 90.0;
		double TempC = 15.0;
		uint8_t bHeadlights = 0;
	};

	struct Event
	{
		enum class Kind : uint8_t { RainStart, RainStop, SnowStart, SnowStop, FogForms, FogLifts, Sunrise, Sunset, LightsOn, LightsOff, Lightning, Thunder };
		Kind What = Kind::RainStart;
		double AbsTime = 0.0;     // local absolute seconds when it happens (a thunder is later than its flash)
		double Value = 0.0;       // the intensity, or the distance of a lightning in metres
		double Azimuth = 0.0;     // lightning and thunder: direction in degrees
	};

	/** The named looks of the trailer (Docs/WEATHER_SYSTEM.md). */
	enum class Preset : uint8_t { ClearNoon, GoldenHour, MonsoonDusk, ValleyFogDawn, SnowPass, NightHeadlights, StormInCloud, OvercastWet, StormBelowCloud, Count };   // StormInCloud was StormAfternoon (the old name still resolves); the order is the order of EHtsWeatherPreset after Auto
	const char* PresetName(Preset P);
	/** The preset with this name (any case, spaces and underscores ignored), or Count when there is none. */
	Preset PresetFromName(const char* Name);

	/** The light the traffic drives in (UHtsTrafficSubsystem::SetAmbient, Hts::HeadlightsByLight): 0 night .. 1 day from the light on a flat surface (Look::SceneLux), linear in the logarithm between 3 lux (a moonless night with the stars: 0) and 30,000 lux (a bright day: 1);
	 *  a driver switches his lights on at 0.25-0.45 = 30-190 lux, dusk. NaN and negative are dark (lights on is the safe side), infinity is day. */
	double DaylightFromSceneLux(double SceneLux);

	class World
	{
	public:
		explicit World(const Config& InConfig = Config());

		const Config& GetConfig() const { return Cfg; }
		void SetSeed(uint64_t Seed);
		void SetSite(const Site& Where);
		void SetTimeScale(double Scale);
		const Clock& GetClock() const { return Time; }
		const Overrides& GetOverrides() const { return Over; }
		void SetOverrides(const Overrides& O);
		bool bFreezeTime = false;       // the clock stands still (the sun and the hour): a fixed time of day for a shot. The wet film, puddles and mist still follow the weather of that moment (bFreezeSurfaces holds them)
		bool bFreezeSurfaces = false;   // the clock runs but wet roads, snow and puddles stay as they are

		/** Jump to a time and rebuild the road surfaces from the 36 hours before it (under the current overrides): the same result, bit for bit, whatever came before. */
		void SeekTo(const Clock& At);
		/** The same, but the 36 hours of history run under other overrides until HistoryEndsHoursBefore hours before the target (a clear golden hour on a road that was wet till three hours ago). */
		void SeekWithHistory(const Clock& At, const Overrides& History, double HistoryEndsHoursBefore);
		/** Set a trailer preset: the date, the hour (relative to sunrise or sunset for the golden and blue hours), the overrides and a frozen clock; the surfaces are rebuilt. */
		void ApplyPreset(Preset P);
		/** Puts the wet film and the puddles of every band at the steady state of the weather of this moment (the end state of an endless spell of it); snow and ice keep their depth. */
		void SettleSurfaces();

		/** Advance by real time: game time moves by RealDt x TimeScale unless frozen. Steps of 0.1 s of real time are summed before the state is stepped (10 Hz). A negative, NaN or huge RealDt is cut to 0 .. 1 s. */
		void Advance(double RealDt);
		/** Advance by simulated seconds right now (a trailer frame by frame). Negative and NaN are ignored; large steps are cut into chunks of at most 300 s so the weather keeps its shape. */
		void StepSim(double SimSeconds);

		Drivers CurrentDrivers() const;
		SunState CurrentSun() const { return Sun(Cfg.Where, Time); }
		MoonState CurrentMoon() const { return Moon(Cfg.Where, Time); }
		SunTimes TodaySunTimes() const { return SunTimesOfDay(Cfg.Where, Time.Day); }

		/** The surface state at an altitude (interpolated between the bands). */
		Surface SurfaceAt(double AltitudeM) const;
		Sample SampleAt(const SiteQuery& Q) const;
		Look MakeLook(const SiteQuery& Camera) const;

		/** Valley fog bank of today 0..1 (before the valley depth of a place is applied) and the mist left by recent rain. */
		double ValleyFogBank() const { return FogBank; }
		double MistLevel() const { return Mist; }

		/** Take up to Max events (oldest first); returns how many. The queue holds 64; DroppedEvents counts the ones that did not fit. */
		int PopEvents(Event* Out, int Max);
		int PendingEvents() const { return EventCount; }
		int DroppedEvents() const { return Dropped; }

		/** Lightning at an instant (pure in the seed and the time): 0..1 flash brightness. */
		double LightningAt(double AbsTime) const;

		/** The seconds of the last StepSim chunks, for the frame cost report. */
		uint64_t StepCount() const { return Steps; }

	private:
		static constexpr int QueueSize = 64;
		static constexpr double HistoryS = 36.0 * 3600.0;
		static constexpr double ChunkS = 300.0;

		/** What the clock, the overrides and the weather say right now: recomputed after every step, read by every sample. */
		struct Current
		{
			Drivers D;
			MonthClimate C;
			SunState S;
			MoonState M;
			double AbsTime = 0.0;
			double Hour = 12.0;
		};

		Config Cfg;
		Clock Time;
		Overrides Over;
		mutable Weather Wx;
		HtsVeh::WindField Wind;
		Current Cur;
		Surface Bands[BandCount];
		double Mist = 0.0;        // memory of recent rain, 0..1
		bool bWeatherEdited = false;   // SetOverrides was called since the surfaces were last rebuilt: a frozen clock then lets them follow the weather
		double FogBank = 0.0;
		double Accum = 0.0;       // real seconds not yet stepped
		uint64_t Steps = 0;

		mutable SunTimes CachedTimes;
		mutable int64_t CachedTimesDay = INT64_MIN;
		bool bRaining = false, bSnowing = false, bFogging = false, bLights = false;
		double LastSunElev = 0.0;

		Event Queue[QueueSize];
		int EventHead = 0, EventCount = 0, Dropped = 0;

		void Refresh();
		void InitFlags();
		void Integrate(double SimSeconds, const Overrides& O);
		void Chunk(double Dt, const Overrides& O, bool bEvents, bool bClockStands = false);
		void StepSurfaces(double Dt, double FilmDt, const Drivers& D, const MonthClimate& C, double Hour, double SunTerm);
		void StepStanding(double SimSeconds);
		void Push(const Event& E);
		const SunTimes& TimesOfDay(int64_t Day) const;
		double FogBankAt(const Clock& C, const Drivers& D, const SunTimes& T) const;
		void ScanLightning(double T0, double T1);
		bool StrikeInSlot(int64_t Slot, double& OutTime) const;
		void RebuildSurfaces(const Overrides* History, double HistoryEndsBeforeS);
	};
}
