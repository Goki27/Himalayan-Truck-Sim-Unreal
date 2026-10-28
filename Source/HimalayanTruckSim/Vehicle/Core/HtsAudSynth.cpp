#include "Vehicle/Core/HtsAudSynth.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/Core/HtsAudProfiles.h"

namespace HtsAud
{
	namespace
	{
		constexpr float SynPi = 3.14159265f;
		constexpr double SynTwoPi = 6.283185307179586;

		float SynCf(float V, float Lo, float Hi, float Fallback) { return std::isfinite(V) ? (V < Lo ? Lo : (V > Hi ? Hi : V)) : Fallback; }
		float SynSafeRate(float Fs) { return std::isfinite(Fs) ? std::clamp(Fs, 8000.f, 192000.f) : 48000.f; }

		/** The recorded firings against the synthesised path (the grain banks are normalised to rms 0.1). */
		constexpr float SynGrainLevel = 1.68f;      // a pull matches the synthesised engine's level (A/B 2026-10-27: 1500 rpm full load -25.5 LUFS at 1.0, the old engine -21.4)
		/** The make-up of the whole mix (+6 dB, 2026-10-27): the truck outside at idle about -26 LUFS and at full load about -14 (the main chat's targets; the old mix sat 6-7 dB under). */
		constexpr float SynOutputGain = 2.0f;
		/** The Unity mix at its own levels: its AudioSource volumes were the output (the make-up above would double them). */
		constexpr float SynUnityLevel = 1.f / SynOutputGain;
		/** The Unity bed 3 dB down (2026-10-28): with the load louder, the truck at idle about -26 LUFS and on a full-load climb about -14 (the main chat's targets), and the cues keep their 6-10 dB under the limiter. */
		constexpr float SynUnityTrim = 0.708f;
		constexpr float SynStrainKnock = 1.5f, SynStrainIntake = 2.0f, SynJakeBark = 2.5f, SynHarshCab = 1.5f;    // the strain layer over the Unity engine at full strain (Test_AudLoad: a loaded engine harsher)

		/** Every number of a params block made safe: non-finite numbers fall back to silence, gains to 0..1.5, frequencies to the audible band. */
		SynthParams SynClean(const SynthParams& R)
		{
			SynthParams T = R;
			T.Rpm = SynCf(R.Rpm, 0.f, 12000.f, 0.f);
			T.Fire = SynCf(R.Fire, 0.f, 1.f, 0.f); T.Fuel = SynCf(R.Fuel, 0.f, 1.f, 0.f); T.Rough = SynCf(R.Rough, 0.f, 1.f, 0.f);
			T.EngineGain = SynCf(R.EngineGain, 0.f, 1.5f, 0.f); T.EngineBrake = SynCf(R.EngineBrake, 0.f, 1.f, 0.f); T.Boost = SynCf(R.Boost, 0.f, 1.f, 0.f); T.TurboGain = SynCf(R.TurboGain, 0.f, 1.5f, 0.f);
			T.Strain = SynCf(R.Strain, 0.f, 1.f, 0.f);
			T.GearWhineHz = SynCf(R.GearWhineHz, 20.f, 8000.f, 500.f); T.GearWhineGain = SynCf(R.GearWhineGain, 0.f, 1.5f, 0.f);
			T.TransferWhineHz = SynCf(R.TransferWhineHz, 20.f, 8000.f, 300.f); T.TransferWhineGain = SynCf(R.TransferWhineGain, 0.f, 1.5f, 0.f);
			T.RetarderHz = SynCf(R.RetarderHz, 20.f, 8000.f, 400.f); T.RetarderGain = SynCf(R.RetarderGain, 0.f, 1.5f, 0.f);
			T.StarterGain = SynCf(R.StarterGain, 0.f, 1.5f, 0.f); T.StarterHz = SynCf(R.StarterHz, 20.f, 4000.f, 300.f);
			for (int I = 0; I < static_cast<int>(TyreSound::Count); ++I) T.Tyre[I] = SynCf(R.Tyre[I], 0.f, 1.5f, 0.f);
			T.TyreHz = SynCf(R.TyreHz, 50.f, 4000.f, 400.f);
			T.Skid = SynCf(R.Skid, 0.f, 1.5f, 0.f); T.SkidHz = SynCf(R.SkidHz, 200.f, 6000.f, 1200.f);
			T.Wind = SynCf(R.Wind, 0.f, 1.5f, 0.f); T.WindHz = SynCf(R.WindHz, 50.f, 8000.f, 300.f);
			T.Rain = SynCf(R.Rain, 0.f, 1.5f, 0.f); T.Rattle = SynCf(R.Rattle, 0.f, 1.5f, 0.f);
			T.Creak = SynCf(R.Creak, 0.f, 1.5f, 0.f); T.CreakHz = SynCf(R.CreakHz, 100.f, 4000.f, 600.f);
			T.Squeal = SynCf(R.Squeal, 0.f, 1.5f, 0.f); T.SquealHz = SynCf(R.SquealHz, 200.f, 8000.f, 1800.f);
			T.Interior = SynCf(R.Interior, 0.f, 1.f, 0.f); T.DistanceGain = SynCf(R.DistanceGain, 0.f, 1.f, 0.f);
			T.AirLowpassHz = SynCf(R.AirLowpassHz, 200.f, 20000.f, 20000.f);
			T.Master = SynCf(R.Master, 0.f, 2.f, 0.f);
			T.JingleGain = SynCf(R.JingleGain, 0.f, 1.5f, 0.f);
			T.ClickGain = SynCf(R.ClickGain, 0.f, 1.f, 0.f);
			T.AirHissGain = SynCf(R.AirHissGain, 0.f, 1.5f, 0.f); T.AirHissSeconds = SynCf(R.AirHissSeconds, 0.05f, 5.f, 0.3f);
			T.ThumpGain = SynCf(R.ThumpGain, 0.f, 1.5f, 0.f);
			T.ThunderGain = SynCf(R.ThunderGain, 0.f, 1.5f, 0.f); T.ThunderLowpassHz = SynCf(R.ThunderLowpassHz, 60.f, 20000.f, 1000.f);
			return T;
		}

		/** The reversing tune: our own eight notes (no film song, no brand jingle), 0.2 s each, then a rest; 0 = rest. */
		constexpr float JingleNotes[8] = { 659.26f, 783.99f, 880.00f, 783.99f, 659.26f, 587.33f, 523.25f, 587.33f };
		constexpr double JingleNoteS = 0.2, JinglePeriodS = 8 * 0.2 + 0.6;
	}

	void Svf::Set(float Hz, float Q, float SampleRate)
	{
		const float Fc = std::clamp(Hz, 10.f, 0.45f * SampleRate);
		G = std::tan(SynPi * Fc / SampleRate);
		K = 1.f / std::max(Q, 0.05f);
		A1 = 1.f / (1.f + G * (G + K));
		A2 = G * A1;
		A3 = G * A2;
	}

	void Svf::Process(float X, float& Lp, float& Bp, float& Hp)
	{
		const float V3 = X - Ic2;
		const float V1 = A1 * Ic1 + A2 * V3;
		const float V2 = Ic2 + A2 * Ic1 + A3 * V3;
		Ic1 = 2.f * V1 - Ic1;
		Ic2 = 2.f * V2 - Ic2;
		Lp = V2; Bp = V1; Hp = X - K * V1 - V2;
	}

	VehicleSynth::VehicleSynth(const EngineProfile& Profile, float InSampleRate, bool bInLight, std::shared_ptr<const GrainSet> Grains, std::shared_ptr<const UnityRecordings> Unity,
		std::shared_ptr<const CueBank> Cues)
		: P(Sanitise(Profile)), GrainSrc(bInLight ? nullptr : std::move(Grains)), Grain(GrainSrc, SynSafeRate(InSampleRate), P.Seed ^ 0x6A09E667u),
		  UnitySrc(bInLight ? nullptr : std::move(Unity)), UVoice(UnitySrc, SynSafeRate(InSampleRate), P.Seed ^ 0x3C6EF372u), UNoise(SynSafeRate(InSampleRate), P.Cylinders),
		  CueSrc(bInLight ? nullptr : (Cues ? std::move(Cues) : MakeCueBank(SynSafeRate(InSampleRate), UnitySrc))), Cue(CueSrc, SynSafeRate(InSampleRate)),
		  Fs(SynSafeRate(InSampleRate)), bLight(bInLight)
	{
		RngState = P.Seed ? P.Seed : 0x1234567u;
		for (float& L : CylLag) L = 0.08f * Rand01();
		const float Spread = static_cast<float>(P.CylinderSpread);
		for (float& T : CylTrim) T = 1.f + Spread * (2.f * Rand01() - 1.f);         // the engine's personality: no two cylinders push alike (+-15 %: the half orders sit about 20 dB under the firing order, the lumpy idle)
		for (int K = 0; K < P.Cylinders; ++K) SlotCyl[K] = FiringCylinder(P, K) - 1;
		BankDelaySamples = static_cast<float>(P.BankDelayMs * 0.001 * Fs);
		RngState ^= 0xA5A5A5A5u;
		if (!RngState) RngState = 1u;
		for (int I = 0; I < 3; ++I) Formant[I].Set(static_cast<float>(P.ExhaustFormantHz[I]), 2.5f + 0.5f * I, Fs);
		Body.Set(55.f, 1.2f, Fs);
		CabBoom.Set(static_cast<float>(P.CabBoomHz), 3.f, Fs);
		ClatterBp.Set(static_cast<float>(P.ClatterHz), 1.4f, Fs);
		BrakeBp.Set(P.bCompressionBrake ? 2200.f : 650.f, P.bCompressionBrake ? 0.9f : 1.2f, Fs);
		HissHp.Set(1800.f, 0.7f, Fs); HissBp.Set(4500.f, 0.6f, Fs); BlowBp.Set(2400.f, 0.8f, Fs); ThumpLp.Set(180.f, 0.7f, Fs);
		GravelBp.Set(1600.f, 1.1f, Fs); MudLp.Set(170.f, 0.7f, Fs); RainBp.Set(3500.f, 0.8f, Fs); RainLow.Set(260.f, 1.5f, Fs);
		RattleBp.Set(1400.f, 2.f, Fs); RattleRing.Set(2800.f, 18.f, Fs);
		for (int C = 0; C < 2; ++C) { WetHp[C].Set(2500.f, 0.7f, Fs); DirtLp[C].Set(350.f, 0.7f, Fs); }
	}

	float VehicleSynth::Rand01()
	{
		RngState ^= RngState << 13; RngState ^= RngState >> 17; RngState ^= RngState << 5;
		return static_cast<float>(RngState >> 8) * (1.f / 16777216.f);
	}

	float VehicleSynth::Noise() { return 2.f * Rand01() - 1.f; }

	void VehicleSynth::Render(float* Out, int Frames, const SynthParams& Raw)
	{
		if (!Out || Frames <= 0) return;
		const SynthParams T = SynClean(Raw);
		for (int Done = 0; Done < Frames; )
		{
			const int N = std::min(Block, Frames - Done);
			RenderBlock(Out + 2 * Done, N, T);
			Done += N;
		}
	}

	void VehicleSynth::RenderBlock(float* Out, int N, const SynthParams& T)
	{
		// ---------------------------------------------------------------- targets of this block
		if (bFirstBlock) { RpmCur = T.Rpm; bFirstBlock = false; }
		const float RpmInc = (T.Rpm - RpmCur) / static_cast<float>(N);
		RGain.To(T.EngineGain, N); RFuel.To(T.Fuel, N); RFire.To(T.Fire, N); RRough.To(T.Rough, N); RBrake.To(T.EngineBrake, N); RBoost.To(T.Boost * T.TurboGain, N);
		RWhineG.To(T.GearWhineGain, N); RTransG.To(T.TransferWhineGain, N); RRetG.To(T.RetarderGain, N); RStartG.To(T.StarterGain, N);
		for (int I = 0; I < static_cast<int>(TyreSound::Count); ++I) RTyre[I].To(T.Tyre[I], N);
		RSkid.To(T.Skid, N); RWind.To(T.Wind, N); RRain.To(T.Rain, N); RRattle.To(T.Rattle, N); RCreak.To(T.Creak, N); RSqueal.To(T.Squeal, N);
		RInterior.To(T.Interior, N); RDist.To(T.DistanceGain, N); RMaster.To(T.Master, N); RJingle.To(T.JingleGain, N); RStrain.To(T.Strain, N);

		// one-shots whose counters moved
		if (T.AirHissCount != SeenHiss) { SeenHiss = T.AirHissCount; HissLevel = T.AirHissGain; HissAttack = 0.f; HissEnv = 1.f; HissDecay = std::exp(-1.f / (0.4f * T.AirHissSeconds * Fs)); }
		if (T.ThumpCount != SeenThump) { SeenThump = T.ThumpCount; ThumpEnv = std::max(ThumpEnv, T.ThumpGain); ThumpPh = 0.f; }
		if (T.BlowOffCount != SeenBlow) { SeenBlow = T.BlowOffCount; BlowEnv = 1.f; }
		if (T.ThunderCount != SeenThunder) { SeenThunder = T.ThunderCount; ThunderEnv = std::max(ThunderEnv, T.ThunderGain); ThunderDecay = std::exp(-1.f / (3.f * Fs)); ThunderLp.Set(std::min(T.ThunderLowpassHz, 1500.f), 0.6f, Fs); }
		if (T.ClickCount != SeenClick) { SeenClick = T.ClickCount; RelayEnv = T.ClickGain; RelayDecay = std::exp(-1.f / (0.004f * Fs)); RelayBp.Set(T.bClickOn ? 2800.f : 1900.f, 1.5f, Fs); }

		// filter corners of this block
		const float FuelB = T.Fuel, EbB = T.EngineBrake;
		const float PulseFc = 180.f + 900.f * FuelB + 500.f * EbB;
		const float PulseA = 1.f - std::exp(-2.f * SynPi * PulseFc / Fs);
		const float PulseNorm = std::sqrt((1.f - std::exp(-2.f * SynPi * 400.f / Fs)) / PulseA);      // the brightness changes the colour, not the level
		const float RpmB = T.Rpm;
		const float RpmFrac = std::min(1.f, RpmB / static_cast<float>(std::max(1.0, P.GovernorRpm)));
		ExtLp.Set(2000.f + 3000.f * FuelB + 1500.f * EbB, 0.7f, Fs);
		IntakeBp.Set(300.f + 0.35f * RpmB, 0.8f, Fs);
		const float ClatterDecay = std::exp(-1.f / (0.0035f * Fs));
		const float BarkDecay = std::exp(-1.f / ((P.bCompressionBrake ? 0.0025f : 0.006f) * Fs));
		const float BarkGain = P.bCompressionBrake ? 1.6f : 1.0f;
		const float IntakeG = 0.05f * std::pow(RpmFrac, 1.5f) * (0.4f + 0.6f * FuelB) + 0.04f * T.Boost;
		const float TurboHz = static_cast<float>(P.TurboWhineHz) * (0.3f + 0.7f * T.Boost);
		const float CabRes = static_cast<float>(P.CabResonanceGain);
		const float Dph = 1.f / Fs;
		if (!bLight)
		{
			CabLp.Set(1800.f, 0.7f, Fs); CabLp2.Set(1800.f, 0.7f, Fs);
			AirLp.Set(T.AirLowpassHz, 0.7f, Fs); AirLpR.Set(T.AirLowpassHz, 0.7f, Fs);
			for (int C = 0; C < 2; ++C) { TyreBp[C].Set(T.TyreHz, 1.0f, Fs); WindLp[C].Set(T.WindHz, 0.5f, Fs); }
			SkidBp.Set(T.SkidHz * (1.f + 0.03f * Noise()), 10.f, Fs);
			CreakBp.Set(T.CreakHz * (1.f + 0.05f * Noise()), 25.f, Fs);
			MudAmCount += static_cast<float>(N);
			if (MudAmCount > 0.2f * Fs) { MudAmCount = 0.f; MudAmT = Rand01(); }
		}
		else { AirLp.Set(T.AirLowpassHz, 0.7f, Fs); TyreBp[0].Set(T.TyreHz, 1.0f, Fs); }
		// an air-cooled engine's axial fan: its blade-pass tone at blades x fan rpm, with the rush of air around it, rising with the square of the speed
		const float FanHz = static_cast<float>(std::min(0.45 * Fs, P.FanBlades * P.FanRatio * RpmB / 60.0));
		const float FanG = P.FanBlades > 0.0 ? 0.03f * (0.15f + 0.85f * RpmFrac * RpmFrac) : 0.f;
		if (FanG > 0.f) FanBp.Set(std::max(40.f, FanHz), 3.f, Fs);
		const float MudSlew = 1.f - std::exp(-1.f / (0.08f * Fs));
		const float RainRate = (400.f + 3000.f * T.Rain) / Fs, RattleRate = (6.f + 40.f * T.Rattle) / Fs, GravelRate = (200.f + 1200.f * std::max(T.Tyre[2], T.Tyre[3])) / Fs;
		const float DropDecay = std::exp(-1.f / (0.0004f * Fs)), ClickDecay = std::exp(-1.f / (0.002f * Fs)), GravelDecay = std::exp(-1.f / (0.0012f * Fs));
		const float ThumpDecay = std::exp(-1.f / (0.09f * Fs)), BlowDecay = std::exp(-1.f / (0.3f * Fs));
		const bool bJingle = T.JingleGain > 1e-4f || RJingle.Cur > 1e-4f;
		if (!bJingle) JingleT = 0.0;
		const float EngScale = 1.0f;
		// the Unity project's mix (HtsAudUnity.h): its recordings and procedural layers replace the synthesiser's engine, turbo, whines, starter, air, body, asphalt roar and wind; the
		// surfaces off the tarmac, the skid, the bumps, the weather and the relay stay
		const bool bUnity = !bLight && T.Unity.bOn && UVoice.Usable();
		if (bUnity)
		{
			// the starter, the release and the horn are the cue bus's (set over the engine bed): the voice keeps the engine layers, the catch, the stop, the beeper and, as Unity played them
			// against its engine, the gear change and its air puff (the producer liked Unity's gear change; the bus's louder cues were "very bad")
			UnityParams Uq = T.Unity;
			if (CueSrc && CueSrc->Starter[0].Usable()) Uq.StarterGain = 0.f;
			Uq.ReleaseCount = Uq.HornCount = 0;
			UVoice.Begin(Uq, N);
			UNoise.Begin(T.Unity, T.Rpm);
		}
		Cue.Begin(T.Cues, N, T.Interior, T.DistanceGain);
		const float Own = bUnity ? 0.f : 1.f;
		float BlockPeak = 0.f;

		for (int I = 0; I < N; ++I)
		{
			RpmCur += RpmInc;
			const float Duck = Cue.Duck();          // a shift ducks the engine 3 dB for 0.3 s: the clunk reads
			const float Gain = RGain.Next() * Duck, Fuel = RFuel.Next(), Fire = RFire.Next(), Rough = RRough.Next(), Eb = RBrake.Next(), Boost = RBoost.Next();
			const float WhineG = RWhineG.Next(), TransG = RTransG.Next(), RetG = RRetG.Next(), StartG = RStartG.Next();
			float Ty[static_cast<int>(TyreSound::Count)];
			for (int K = 0; K < static_cast<int>(TyreSound::Count); ++K) Ty[K] = RTyre[K].Next();
			const float Skid = RSkid.Next(), Wind = RWind.Next(), Rain = RRain.Next(), Rattle = RRattle.Next(), Creak = RCreak.Next(), Squeal = RSqueal.Next();
			const float Interior = RInterior.Next(), Dist = RDist.Next(), Master = RMaster.Next(), Jingle = RJingle.Next(), Strain = RStrain.Next();

			// ---------------------------------------------------------------- the firing: one impulse per cylinder at its crank angle, at its exact sub-sample time
			const double Cyl = static_cast<double>(P.Cylinders);
			const double PrevPos = Phase * Cyl;
			Phase += static_cast<double>(RpmCur) / 120.0 / Fs;
			const double Pos = Phase * Cyl;
			float Impulse = ImpulseCarry;
			ImpulseCarry = 0.f;
			if (std::floor(Pos) > std::floor(PrevPos))
			{
				const double B = std::floor(Pos);
				const float After = static_cast<float>((Pos - B) / std::max(1e-12, Pos - PrevPos));      // how far into this sample the firing lies behind us
				const int K = SlotCyl[static_cast<int>(B) % P.Cylinders];      // the cylinder of this slot of the firing order
				const int Bk = P.Bank[K];
				const float Trim = CylTrim[K];
				const float BankG = static_cast<float>(P.BankGain[Bk]);
				const float Jit = 1.f + (2.f * Rand01() - 1.f) * (0.03f + 0.25f * Rough);
				const float FireP = Fire * (1.f - 0.3f * Rough);
				const bool bFired = FireP > 0.f && Rand01() < FireP;
				float A, Knock;
				if (bFired) { A = (0.35f + 0.65f * Fuel) * Trim * Jit; Knock = static_cast<float>(P.Clatter) * (0.75f - 0.35f * Fuel + 0.4f * Rough) * Trim * Jit; }
				else { A = 0.13f * (1.f + 4.5f * Eb) * Trim * Jit; Knock = 0.f; }         // no fuel: the compression pulse; against the exhaust flap it is a loud back-pressure bark (players: "a weak engine brake" is the most heard complaint)
				// the pulse reaches the pipe its cylinder's lag later, bank 1's through the longer downpipe later still and weaker (a V8's two banks: the burble); the knock is the block's, no bank.
				// Every pulse is delayed by one sample and split over two (linear fractional delay)
				const float Lag = CylLag[K] * static_cast<float>(1.0 / std::max(1e-9, Pos - PrevPos)) + (Bk ? BankDelaySamples : 0.f);
				// with recordings, a running engine's firing is a recorded grain at the same instant and strength: the fuelled bang (its load picks the on-load recording), on the overrun
				// the softer breath of the compression against the flap. The cranking and the last of a run-down stay synthesised pulses; between 55 and 85 % of the idle the two cross over
				const float GrainRun = Grain.Usable() ? std::clamp((RpmCur - 0.55f * static_cast<float>(P.IdleRpm)) / (0.3f * static_cast<float>(P.IdleRpm)), 0.f, 1.f) : 0.f;
				if (GrainRun > 0.f)
				{
					const float Ga = bFired ? (0.6f + 0.4f * Fuel) * Trim * Jit : 0.22f * (1.f + 1.5f * Eb) * Trim;      // idle to full load about 12 dB with the engine level
					Grain.Fire(Lag + 1.f - After, static_cast<double>(RpmCur) / 60.0 * Cyl / 2.0, bFired ? Fuel : 0.f, Ga * BankG * GrainRun);
					A *= 1.f - GrainRun;
					Knock *= 1.f - 0.65f * GrainRun;          // the recording knocks by itself: the synthesised clatter stays as the valve train's tick
				}
				const FPulse New{ Lag + 1.f - After, A * BankG, Knock, Eb * Trim * BankG };
				LastCyl = K + 1;
				if (NumPulses < 16) Pulses[NumPulses++] = New;
				else { Impulse += New.A; ClatterEnv = std::max(ClatterEnv, Knock); BarkEnv = std::max(BarkEnv, New.Bark); }      // never at a sane rpm
				++Firings;
			}
			if (Phase >= 1.0) Phase -= 1.0;
			for (int Q = 0; Q < NumPulses; )
			{
				FPulse& Pp = Pulses[Q];
				if (Pp.Remaining < 1.f)
				{
					Impulse += Pp.A * (1.f - Pp.Remaining);
					ImpulseCarry += Pp.A * Pp.Remaining;
					ClatterEnv = std::max(ClatterEnv, Pp.Knock);
					BarkEnv = std::max(BarkEnv, Pp.Bark);
					Pulses[Q] = Pulses[--NumPulses];
					continue;
				}
				Pp.Remaining -= 1.f;
				++Q;
			}

			// the pressure pulse: two one-pole low-passes (the combustion's rise and fall), DC removed
			PulseLp1 += PulseA * (Impulse * PulseNorm * 40.f - PulseLp1);
			PulseLp2 += PulseA * (PulseLp1 - PulseLp2);
			const float Dc = PulseLp2 - DcZ + 0.9974f * DcOut;
			DcZ = PulseLp2; DcOut = Dc;
			const float Pulse = Dc;
			const float Gs = Grain.Next() * SynGrainLevel;      // the recorded firings (0 without grains)
			// the exhaust: the pulse through the fixed resonances of the pipe and the silencer
			float Ext = 0.45f * Pulse;
			for (int F = 0; F < 3; ++F) Ext += static_cast<float>(P.ExhaustFormantGain[F]) * Formant[F].K * Formant[F].Bandpass(Pulse);
			float Clat = 0.f, Bark = 0.f, Intake = 0.f;
			if (!bLight)      // a traffic voice is the pulses through the exhaust only: at 20-180 m the knock, the intake and the body are below the road's own noise
			{
				Ext = ExtLp.Lowpass(Ext + 0.5f * Body.K * Body.Bandpass(Pulse)) + Gs;      // a recording has its own brightness: no low-pass on it
				ClatterEnv *= ClatterDecay;
				BarkEnv *= BarkDecay;
				Clat = ClatterBp.K * ClatterBp.Bandpass(Noise() * ClatterEnv);
				Bark = BrakeBp.K * BrakeBp.Bandpass(Noise() * BarkEnv) * BarkGain;
				Intake = IntakeBp.K * IntakeBp.Bandpass(Noise()) * IntakeG;
			}
			float Fan = 0.f;
			if (FanG > 0.f)
			{
				FanPh += FanHz * Dph; if (FanPh >= 1.0) FanPh -= 1.0;
				const float Ph = static_cast<float>(SynTwoPi * FanPh);
				Fan = (std::sin(Ph) + 0.3f * std::sin(2.f * Ph) + 6.f * FanBp.K * FanBp.Bandpass(Noise())) * FanG;
			}
			const float EngExt = (Ext + 0.5f * Clat + 0.6f * Bark + Intake + Fan) * Gain * EngScale * Own;
			// the air system's hiss (brake puff, parking valve, dryer purge): a traffic bus's too
			float Hiss = 0.f;
			if (HissLevel > 1e-5f)
			{
				HissAttack = std::min(1.f, HissAttack + 1.f / (0.008f * Fs));
				const float Level = HissLevel * HissAttack * HissEnv;
				HissEnv *= HissDecay;
				Hiss = HissBp.K * HissBp.Bandpass(HissHp.Highpass(Noise())) * Level * 0.35f;
				if (HissEnv < 1e-4f) HissLevel = 0.f;
			}

			// turbo whistle, gear whine, retarder, starter (each only while it sounds)
			float Turbo = 0.f, Whine = 0.f, Ret = 0.f, Start = 0.f;
			if (Boost > 1e-5f)
			{
				TurboPh += TurboHz * Dph; if (TurboPh >= 1.0) TurboPh -= 1.0;
				Turbo = std::sin(static_cast<float>(SynTwoPi * TurboPh)) * 0.05f * Boost * std::sqrt(Boost);
			}
			if (WhineG > 1e-5f)
			{
				WhinePh += T.GearWhineHz * Dph; if (WhinePh >= 1.0) WhinePh -= 1.0;
				const float Ph = static_cast<float>(SynTwoPi * WhinePh);
				Whine = (std::sin(Ph) + 0.35f * std::sin(2.f * Ph)) * 0.035f * WhineG;
			}
			if (TransG > 1e-5f)
			{
				// the transfer box's low-range pair: a straight-cut spur gear, rougher than the gearbox (more of its second and third harmonic), into the same whine path
				TransPh += T.TransferWhineHz * Dph; if (TransPh >= 1.0) TransPh -= 1.0;
				const float Ph = static_cast<float>(SynTwoPi * TransPh);
				Whine += (std::sin(Ph) + 0.5f * std::sin(2.f * Ph) + 0.2f * std::sin(3.f * Ph)) * 0.04f * TransG;
			}
			if (RetG > 1e-5f)
			{
				RetPh += T.RetarderHz * Dph; if (RetPh >= 1.0) RetPh -= 1.0;
				const float Ph = static_cast<float>(SynTwoPi * RetPh);
				Ret = (std::sin(Ph) + 0.4f * std::sin(2.f * Ph)) * 0.04f * RetG;
			}
			if (StartG > 1e-5f)
			{
				StartPh += T.StarterHz * Dph; if (StartPh >= 1.0) StartPh -= 1.0;
				const float Ph = static_cast<float>(SynTwoPi * StartPh);
				Start = (std::sin(Ph) + 0.5f * std::sin(2.f * Ph) + 0.25f * std::sin(3.f * Ph)) * 0.05f * StartG;
			}

			Turbo *= Own; Start *= Own; Hiss *= Own;      // the gear whine and the retarder sound in the Unity mix too (it had none: a loaded gear pair sings)
			float UEng = 0.f, UFx = 0.f, UNz = 0.f, UHarsh = 0.f, UBark = 0.f;
			if (bUnity)
			{
				UVoice.Next(UEng, UFx); UNz = UNoise.Next();
				// the load (the producer: "a car cruising" on a climb): a labouring engine is louder (up to +4.4 dB over the recordings' own layers) and harsh: the injection knock
				// and the intake's roar of every firing (the synthesiser's own, otherwise silent in this mix) come in with the strain
				UHarsh = (SynStrainKnock * Clat + SynStrainIntake * Intake) * Strain * Gain;
				UBark = SynJakeBark * Bark * Gain;      // and the engine brake's bark per firing
				UEng = (UEng * SynUnityLevel * Duck * (1.f + 0.65f * Strain) + UHarsh + UBark) * SynUnityTrim;
				UFx *= SynUnityLevel * SynUnityTrim * (1.f + 0.65f * Strain); UNz *= SynUnityLevel * SynUnityTrim;      // the one-shots keep Unity's level against the engine, lift included
			}
			float L, R;
			if (bLight)
			{
				// a traffic voice: its engine, its tyres' roar (the louder part of a car passing at speed) and its air
				const float TyreRoar = Ty[0] > 1e-5f ? TyreBp[0].K * TyreBp[0].Bandpass(Noise()) * 0.22f * Ty[0] : 0.f;
				L = R = AirLp.Lowpass(EngExt + Turbo * 0.5f + 0.6f * Whine + TyreRoar + Hiss) * Dist;      // the whine: a scooter's CVT
			}
			else
			{
				// ---------------------------------------------------------------- the bed: tyres, wind, rain, body, air, one-shots
				const float Nl = Noise(), Nr = Noise();
				float BedL = 0.f, BedR = 0.f, Mono = 0.f;
				if (Ty[0] * Own > 1e-5f) { BedL += TyreBp[0].K * TyreBp[0].Bandpass(Nl) * 0.22f * Ty[0]; BedR += TyreBp[1].K * TyreBp[1].Bandpass(Nr) * 0.22f * Ty[0]; }
				if (Ty[1] > 1e-5f) { BedL += WetHp[0].Highpass(Nr) * 0.16f * Ty[1]; BedR += WetHp[1].Highpass(Nl) * 0.16f * Ty[1]; }
				const float Grit = std::max(Ty[2], Ty[3]);
				if (Grit > 1e-5f)
				{
					if (Rand01() < GravelRate) GravelEnv = std::max(GravelEnv, 0.4f + 0.6f * Rand01());
					GravelEnv *= GravelDecay;
					const float Click = GravelBp.K * GravelBp.Bandpass(Noise() * GravelEnv);
					Mono += Click * (0.3f * Ty[2] + 0.1f * Ty[3]);
					BedL += DirtLp[0].Lowpass(Nl) * (0.12f * Ty[2] + 0.35f * Ty[3]);
					BedR += DirtLp[1].Lowpass(Nr) * (0.12f * Ty[2] + 0.35f * Ty[3]);
				}
				if (Ty[4] > 1e-5f)
				{
					MudAm += (MudAmT - MudAm) * MudSlew;
					Mono += MudLp.Lowpass(Nl) * (0.3f + 0.7f * MudAm) * 0.45f * Ty[4];
				}
				if (Skid > 1e-5f) Mono += SkidBp.K * SkidBp.Bandpass(Noise()) * 0.6f * Skid;
				if (Wind * Own > 1e-5f) { BedL += WindLp[0].Lowpass(Nr) * 0.25f * Wind; BedR += WindLp[1].Lowpass(Nl) * 0.25f * Wind; }
				float RainLowOut = 0.f;
				if (Rain > 1e-5f)
				{
					if (Rand01() < RainRate) RainEnv = std::max(RainEnv, 0.3f + 0.7f * Rand01());
					RainEnv *= DropDecay;
					const float Drop = Noise() * RainEnv;
					Mono += RainBp.K * RainBp.Bandpass(Drop) * 0.35f * Rain;
					RainLowOut = RainLow.K * RainLow.Bandpass(Drop) * 0.6f * Rain;      // the cab roof drums
				}
				if (Rattle > 1e-5f)
				{
					if (Rand01() < RattleRate) RattleEnv = std::max(RattleEnv, 0.5f + 0.5f * Rand01());
					RattleEnv *= ClickDecay;
					const float C = Noise() * RattleEnv;
					Mono += (RattleBp.K * RattleBp.Bandpass(C) + 0.6f * RattleRing.K * RattleRing.Bandpass(C)) * 0.3f * std::min(1.f, 2.f * Rattle);
				}
				if (Creak * Own > 1e-5f) Mono += CreakBp.K * CreakBp.Bandpass(Noise()) * 0.5f * Creak;
				if (Squeal * Own > 1e-5f)
				{
					LfoPh += 5.5 * Dph; if (LfoPh >= 1.0) LfoPh -= 1.0;
					SquealPh += T.SquealHz * (1.f + 0.015f * std::sin(static_cast<float>(SynTwoPi * LfoPh))) * Dph;
					if (SquealPh >= 1.0) SquealPh -= 1.0;
					const float Ph = static_cast<float>(SynTwoPi * SquealPh);
					Mono += (std::sin(Ph) + 0.3f * std::sin(2.f * Ph)) * 0.06f * Squeal;
				}
				Mono += Hiss;
				if (ThumpEnv > 1e-5f)
				{
					ThumpPh += 62.f * Dph; if (ThumpPh >= 1.f) ThumpPh -= 1.f;
					Mono += (std::sin(2.f * SynPi * ThumpPh) + 0.4f * ThumpLp.Lowpass(Noise())) * ThumpEnv * 0.5f;
					ThumpEnv *= ThumpDecay;
				}
				if (BlowEnv * Own > 1e-5f) { Mono += BlowBp.K * BlowBp.Bandpass(Noise()) * BlowEnv * 0.15f; BlowEnv *= BlowDecay; }
				if (ThunderEnv > 1e-5f) { Mono += ThunderLp.Lowpass(Noise()) * ThunderEnv * 0.7f; ThunderEnv *= ThunderDecay; }
				if (bJingle && !bUnity)
				{
					const double Tt = std::fmod(JingleT, JinglePeriodS);
					const int Note = static_cast<int>(Tt / JingleNoteS);
					if (Note < 8)
					{
						const double InNote = Tt - Note * JingleNoteS;
						JinglePh += JingleNotes[Note] * Dph; if (JinglePh >= 1.0) JinglePh -= 1.0;
						const float Env = static_cast<float>(std::min(1.0, InNote / 0.005) * std::exp(-InNote / 0.12));
						const float Ph = static_cast<float>(SynTwoPi * JinglePh);
						Mono += (std::sin(Ph) + 0.3f * std::sin(3.f * Ph)) * Env * 0.12f * Jingle;
					}
				}
				JingleT += Dph;

				// ---------------------------------------------------------------- outside: the exhaust, the bed, the air's low-pass; inside: the cab's low-pass and its drone
				const float ExtCommon = EngExt + Turbo + 0.6f * Whine + Ret + Start + Mono + 0.3f * RainLowOut + UEng + UFx + UNz;
				const float ExtL = AirLp.Lowpass(ExtCommon + BedL) * Dist;
				const float ExtR = AirLpR.Lowpass(ExtCommon + BedR) * Dist;
				const float EngBody = (Pulse + Gs) * Gain * EngScale * Own + UEng;
				const float EngInt = 0.9f * EngBody + 1.5f * CabRes * CabBoom.K * CabBoom.Bandpass(EngBody) + (0.12f * Clat + 0.3f * Bark + 0.5f * Intake) * Gain * EngScale * Own;
				const float Cab = CabLp2.Lowpass(CabLp.Lowpass(EngInt + 0.25f * (BedL + BedR) + 0.5f * (Mono + UNz)));
				const float In = 0.6f * Cab + 0.15f * Turbo + Whine + 0.8f * Start + 0.5f * Ret + RainLowOut + 0.8f * UFx + (SynHarshCab * UHarsh + 0.3f * UBark) * SynUnityTrim;      // the cab shuts most of the whistle out; the knock and the bark come through the firewall
				L = ExtL + (In - ExtL) * Interior;
				R = ExtR + (In - ExtR) * Interior;
			}
			if (RelayEnv > 1e-5f)
			{
				// the indicator relay: a 4 ms click through the dashboard (its level already says inside or outside)
				const float C = RelayBp.K * RelayBp.Bandpass(Noise() * RelayEnv) * 3.f;
				RelayEnv *= RelayDecay;
				L += C; R += C;
			}
			// the event cues: measured against this bed (before the player's volume), added over it
			L *= SynOutputGain; R *= SynOutputGain;
			const float Cu = Cue.Next(L, R), Rm = Cue.Room();
			L = (L * Rm + Cu) * Master; R = (R * Rm + Cu) * Master;

			// a peak limiter (instant attack, 150 ms release): nothing ever leaves above 0.9
			const float A = std::max(std::fabs(L), std::fabs(R));
			BlockPeak = std::max(BlockPeak, A);
			LimEnv = A > LimEnv ? A : LimEnv * 0.99986f + A * 0.00014f;
			if (LimEnv > 0.9f) { const float G = 0.9f / LimEnv; L *= G; R *= G; if (G < 0.89f) ++Limited; }      // counted when it takes more than 1 dB
			if (!std::isfinite(L) || !std::isfinite(R))
			{
				// a filter blew up (it must not; a foreign number got through): silence and a clean restart
				*this = VehicleSynth(P, Fs, bLight, GrainSrc, UnitySrc, CueSrc);
				L = R = 0.f;
			}
			Out[2 * I] = std::clamp(L, -1.f, 1.f);
			Out[2 * I + 1] = std::clamp(R, -1.f, 1.f);
		}
		Peak = BlockPeak;
	}
}
