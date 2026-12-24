// The rain and storm sound of the player's truck from RECORDINGS (the producer's Pixabay set, Data/AudioWeather/): exterior rain at three intensities, rain drumming on the cab roof and on the
// windscreen, the wipers, the cargo tarpaulin, leaves, puddles, gutter runoff, a mountain stream, tyre spray, splashes, wet pass-bys of traffic and thunder (close crack, distant rumble).
// The numbers come from measurements where there are any (RainPhys below: WMO intensity classes, rain kinetic energy, the speed of sound, ISO 9613 air absorption, FMVSS 104 wiper rates,
// drop terminal speed, the mass law); the rest are design values listed in Docs/Research/RAIN_AUDIO_REFERENCE.md with their risk. Without the recordings the vehicle synthesiser's own
// rain and thunder play as before (HtsAudLogic, HtsEnvAudio.h). Plain C++: RainLogic on the game thread, RainVoice on the audio thread (no allocation, no locks). Tests: Test_AudRain.cpp.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace HtsAud
{
	namespace RainPhys
	{
		/** WMO-No. 8 (CIMO Guide) rain intensity classes for present-weather reports: light < 2.5 mm/h, moderate 2.5-10, heavy 10-50, violent > 50. */
		constexpr double LightMaxMmH = 2.5, ModerateMaxMmH = 10.0, HeavyMaxMmH = 50.0;
		enum class RainClass : int { None = 0, Light, Moderate, Heavy, Violent };
		RainClass ClassOf(double MmH);

		/** Kinetic energy of rain per mm of rain, MJ / (ha mm): e = 0.29 (1 - 0.72 exp(-0.05 i)) (Brown & Foster 1987, the RUSLE equation, Renard et al. 1997 USDA Handbook 703). */
		double UnitEnergyMJ(double MmH);
		/** The drops' energy flux R e(R) in dB against RefMmH: the sound power of rain on a surface follows the energy of the drops hitting it (design assumption, see the reference).
		 *  -120 for no rain; capped at +6 dB (a 400 mm/h cloudburst must not drown the mix: design value). */
		double EnergyFluxDb(double MmH, double RefMmH);

		/** Speed of sound in dry air, m/s: 331.3 sqrt(1 + T / 273.15) (ISO 9613-1 / any acoustics text). */
		double SoundSpeedMs(double TempC);
		/** Air absorption, dB / km, at 20 C and 70 % relative humidity: ISO 9613-2 table 2 octave bands 63 Hz .. 8 kHz, log-log between them. */
		double AirAbsorptionDbPerKm(double Hz);
		/** Thunder level against a recording made RefDistM away: spherical spreading, -20 log10(D / RefDistM) dB, at most +6 dB (design cap). */
		double ThunderSpreadDb(double DistanceM, double RefDistM);
		/** The low-pass corner for the extra air between RefDistM and DistanceM: the frequency whose absorption over that extra distance reaches 6 dB (none nearer than RefDistM). */
		double ThunderCornerHz(double DistanceM, double RefDistM);
		/** A crack is heard while the 4 kHz band has lost less than 30 dB to the air (22.9 dB/km, ISO 9613-2): nearer than about 1.3 km. Farther: the rumble only. */
		constexpr double CrackMaxM = 1300.0;

		/** Drop terminal speed used for the windscreen: 6.49 m/s, a 2 mm drop (Gunn & Kinzer 1949; Marshall-Palmer median drops are 1-2.5 mm in 1-50 mm/h). */
		constexpr double DropSpeedMs = 6.49;
		/** Sound power of rain on the windscreen against the cab roof: impacts per second (the screen sweeps the rain at the truck's speed, the roof catches the fall) times the energy per
		 *  impact (relative speed squared). Standing still the screen gets only its tilt share (sin 20 deg: design). At most +12 dB (design cap). */
		double WindscreenPowerRatio(double SpeedMs);

		/** Field-incidence mass law, dB: 20 log10(m f) - 47 (m in kg/m2): the upper bound of what a cab panel keeps out. */
		double MassLawTlDb(double SurfaceKgM2, double Hz);

		/** Wiper modes. Auto = a rain sensor: intermittent in light rain, low in moderate, high in heavy and violent rain (the WMO classes). */
		enum class WiperMode : int { Off = 0, Auto, Intermittent, Low, High };
		/** FMVSS 104 S4.1.1: at least two speeds, one of at least 45 cycles/min, the lower at least 20 and at least 15 below the highest. Low 40 (the recording runs at 39.7), high 60;
		 *  intermittent: one cycle every 6 s (design value). 0 when off or Auto finds no rain. */
		double WiperCyclesPerMin(WiperMode Mode, double RainMmH);
		/** The wiper recording's own rate: a stroke pair every 1.51 s. */
		constexpr double WiperRecordedCpm = 60.0 / 1.51;

		/** Closest approach of a car moving at RelVel (m/s) from RelPos (m), both relative to the listener: the time (s, negative when it is moving away) and the miss distance (m). */
		double TimeToClosestS(double X, double Y, double Vx, double Vy);
		double MissDistanceM(double X, double Y, double Vx, double Vy);

		/** The three exterior rain loops' amplitudes at MmH: equal power (the squares add to 1) in log rain between the class middles (light 0.7, steady 5, downpour 25 mm/h). */
		struct Weights3 { double Light = 0.0, Steady = 0.0, Downpour = 0.0; };
		Weights3 IntensityWeights(double MmH);

		/** Rain on the leaves around: each tree is an incoherent source, so the powers add and each falls with spherical spreading, (FoliageRefM / d)^2; a dozen trees at 20 m
		 *  is the full patter of the recording (design value). Nearer than 5 m counts as 5 m (under the crown), beyond FoliageMaxM nothing (lost in the rain bed). */
		constexpr double FoliageRefM = 20.0, FoliageFullTrees = 12.0, FoliageMaxM = 150.0;
		/** One tree's share of the full patter at DistanceM. */
		double FoliageTreePower(double DistanceM);
		/** The leaves voice's input 0..1 from the trees' summed shares. */
		double Foliage01(double PowerSum);

		/** A river is heard as one source at its nearest point to the listener (the closest-point emitter of BeamNG's audio ribbon and Audiokinetic's spline emitter). It is a line of incoherent
		 *  sources, so the level falls 3 dB per doubling of the distance beyond StreamFullM; from StreamFadeM it fades out, silent at StreamGoneM (design values). */
		constexpr double StreamFullM = 10.0, StreamFadeM = 50.0, StreamGoneM = 80.0;
		/** The amplitude 0..1 at DistanceM from the river's middle line. */
		double StreamGain(double DistanceM);
		/** -1 left .. 1 right for the nearest point at AzimuthRelDeg (0 ahead, 90 right): at most StreamMaxPan (a wide source, never in one ear), 0 on top of the water. */
		constexpr double StreamMaxPan = 0.6;
		double StreamPan(double DistanceM, double AzimuthRelDeg);
	}

	/** The recordings, in the order of RainClipFile. Loops first. */
	enum class RainClip : int
	{
		ExtLight = 0, ExtSteady, ExtDownpour, CabRoof, Windscreen, Tarp, LeavesLight, LeavesHeavy, Puddles, Gutter, Stream, Spray,
		Wiper1, Wiper2, Wiper3, Splash, Pass1, Pass2, Pass3, Crack1, Crack2, Crack3, Rumble1, Rumble2, Rumble3, Count
	};
	constexpr int RainLoopCount = static_cast<int>(RainClip::Spray) + 1;
	constexpr int RainClipCount = static_cast<int>(RainClip::Count);

	/** File name under Data/AudioWeather/. */
	const char* RainClipFile(RainClip C);
	/** The file's integrated loudness (EBU R128, LUFS) as prepared (assets/audio_rain/prepared/levels.txt); the test Rain_Data checks it against the files. */
	float RainClipLufs(RainClip C);

	/** One recording in memory: 16-bit samples, mono or stereo interleaved, its rate, and where its loudest 50 ms sits (a pass-by's closest moment, a thunder's crack). */
	struct RainClipData
	{
		std::vector<int16_t> Pcm;
		int Channels = 0;
		float SampleRate = 0.f;
		float PeakS = 0.f;
		float PeakLevel = 0.f;               // the largest sample, 0..1
		size_t Frames() const { return Channels > 0 ? Pcm.size() / static_cast<size_t>(Channels) : 0; }
		bool Usable() const { return SampleRate > 0.f && (Channels == 1 || Channels == 2) && Frames() > 64; }
	};

	/** Parses a 16-bit PCM WAV (1 or 2 channels) from memory. False with Why for anything else (another format, a truncated or broken file). */
	bool ParseRainWav(const uint8_t* Bytes, size_t Size, RainClipData& Out, std::string& Why);

	struct RainBank
	{
		RainClipData Clip[RainClipCount];
		/** The three exterior loops are there: the recorded rain can play (the rest only leave their voice silent). */
		bool Usable() const;
	};

	/** Reads one file of Data/AudioWeather by name; the game passes Unreal's file system (inside the .pak), the tests the disk. */
	using RainFileReader = std::function<bool(const std::string& File, std::vector<uint8_t>& Bytes)>;
	/** Reads every clip. False with Why when an exterior loop is missing or refused; a missing other clip leaves its voice silent and is named in Why. */
	bool LoadRainBank(const RainFileReader& Read, std::shared_ptr<RainBank>& Out, std::string& Why);

	/** A traffic vehicle near the listener: position and velocity relative to the listener, in the listener's frame (X ahead, Y right), metres and m/s. */
	struct RainCar
	{
		int Id = -1;
		double X = 0.0, Y = 0.0, Vx = 0.0, Vy = 0.0;
	};

	/** One frame of the world around the listener. */
	struct RainIn
	{
		double Dt = 0.0;
		double RainMmH = 0.0, Wetness = 0.0, Puddle = 0.0, TempC = 15.0;
		double SpeedMs = 0.0;                 // the player's truck
		double Interior01 = 0.0;              // 1 = the cab view (the vehicle logic's smoothed blend)
		bool bCovered = false;                // a tunnel or a roof over the truck
		bool bTarp = false;                   // a tarpaulin over the load
		double Foliage01 = 0.0, Village01 = 0.0;   // how close trees and buildings (gutters) are, 0..1
		double StreamM = 1e9, StreamAzDeg = 0.0;   // the nearest point of a river from the camera: metres, degrees (0 ahead, 90 right)
		RainPhys::WiperMode Wipers = RainPhys::WiperMode::Auto;
	};

	/** A one-shot for the voice: which clip, its level, pan (-1 left .. 1 right), its own low-pass, playback rate, whether it is a cab sound (not muffled by the cab). */
	struct RainShot
	{
		uint32_t Serial = 0;                  // 0 = empty slot
		int Clip = -1;
		float Gain = 0.f, Pan = 0.f, LowpassHz = 20000.f, Rate = 1.f;
		bool bInterior = false;
	};
	constexpr int RainShotRing = 8;

	/** What the voice plays next: the loops' gains (file loudness folded in), the cab muffling of everything outside, and the last few one-shots (by serial, so none is lost between blocks). */
	struct RainParams
	{
		float Loop[RainLoopCount] = {};
		float ExtLowpassHz = 20000.f;
		float StreamPan = 0.f;               // -1 left .. 1 right
		float Master = 1.f;
		RainShot Shots[RainShotRing];
		uint32_t LastSerial = 0;
	};

	/** The game-thread half: targets of every loop, the wipers' cycle, splashes, pass-bys and thunder timing. */
	class RainLogic
	{
	public:
		explicit RainLogic(std::shared_ptr<const RainBank> Bank = nullptr, uint32_t Seed = 1u);
		/** One frame. Dt <= 0 or not finite (paused) changes nothing. Cars: the traffic near the listener this frame (may be empty). */
		const RainParams& Update(const RainIn& In, const std::vector<RainCar>& Cars = {});
		/** A lightning flash DistanceM away at AzimuthRelDeg (0 ahead, 90 right): its thunder arrives after DistanceM / c. At most 6 pending; a seventh replaces the farthest. */
		void Thunder(double DistanceM, double AzimuthRelDeg = 0.0);
		const RainParams& Out() const { return O; }
		double Clock() const { return Time; }
		int PendingThunders() const;
		/** Counters for the tests and the log. */
		int WiperCycles() const { return NumWipes; }
		int Splashes() const { return NumSplashes; }
		int PassBys() const { return NumPasses; }

	private:
		void Shoot(RainClip C, float Gain, float Pan, float LowpassHz, float Rate, bool bInterior);
		uint32_t Rand();
		double Rand01();
		float ClipPeakS(RainClip C) const;

		std::shared_ptr<const RainBank> Bank;
		RainParams O;
		uint32_t Rng = 1u;
		double Time = 0.0;
		double LoopS[RainLoopCount] = {};
		double ExtMuffleS = 0.0, RunoffMmH = 0.0, StreamPanS = 0.0;
		double WiperPhase = 1.0;              // 0..1 through a cycle; >= 1 parked
		double WiperIdle = 0.0;
		double SplashDue = 0.0;
		struct PendingThunder { double At = -1.0, DistanceM = 0.0, Az = 0.0; };
		PendingThunder Pend[6];
		struct PassMemo { int Id = -1; double Until = 0.0; };
		PassMemo Passed[32];
		int NumWipes = 0, NumSplashes = 0, NumPasses = 0;
		double TempC = 15.0;
	};

	/** The audio-thread half: the loops (each from its own random start, read with linear interpolation at any device rate), the one-shots, the cab's low-pass on everything outside. */
	class RainVoice
	{
	public:
		RainVoice(std::shared_ptr<const RainBank> Bank, float SampleRate, uint32_t Seed = 1u);
		bool Usable() const { return Bank && Bank->Usable(); }
		/** Interleaved stereo; the gains ramp over the block. */
		void Render(float* OutStereo, int Frames, const RainParams& P);
		float LastPeak() const { return Peak; }
		int ActiveShots() const;

	private:
		struct Svf { float Ic1 = 0.f, Ic2 = 0.f; float Run(float X, const float* A); };
		struct Shot { int Clip = -1; double Pos = 0.0; float Gain = 0.f, PanL = 1.f, PanR = 1.f, Step = 1.f, Wet = 0.f; float A[3] = { 1.f, 0.f, 0.f }; bool bInterior = false; Svf Lp[2]; };
		float Sample(const RainClipData& C, double Pos, int Ch) const;

		std::shared_ptr<const RainBank> Bank;
		float Fs = 48000.f;
		double LoopPos[RainLoopCount] = {};
		float LoopG[RainLoopCount] = {};
		float ExtHz = 20000.f, Master = 1.f, Limit = 1.f, StreamPanG[2] = { 1.f, 1.f };
		Svf ExtLp[2];
		Shot Shots[RainShotRing];
		uint32_t SeenSerial = 0;
		float Peak = 0.f;
	};
}
