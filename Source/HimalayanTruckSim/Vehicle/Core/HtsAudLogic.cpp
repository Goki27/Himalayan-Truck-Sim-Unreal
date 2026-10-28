#include "Vehicle/Core/HtsAudLogic.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/Core/HtsAudProfiles.h"
#include "Vehicle/Core/HtsVehView.h"
#include "World/Core/HtsEnvAudio.h"

namespace HtsAud
{
	namespace
	{
		constexpr double AudPi = 3.14159265358979323846;
		constexpr double SpeedOfSound = 343.0;

		double AlFin(double V, double Fallback) { return std::isfinite(V) ? V : Fallback; }
		double AlCl(double V, double Lo, double Hi) { return !(V > Lo) ? Lo : (V < Hi ? V : Hi); }
		double AlCl01(double V) { return AlCl(V, 0.0, 1.0); }
		double AlRise(double A, double B, double X)
		{
			if (!(B > A)) return X >= B ? 1.0 : 0.0;
			const double T = AlCl01((X - A) / (B - A));
			return T * T * (3.0 - 2.0 * T);
		}
		/** One-pole approach of Target with time constant Tau (s): frame-rate independent. */
		double AlApproach(double Cur, double Target, double Dt, double Tau) { return Tau <= 0.0 ? Target : Cur + (Target - Cur) * (1.0 - std::exp(-Dt / Tau)); }
		double AlToward(double Cur, double Target, double MaxStep) { return Cur < Target ? std::min(Target, Cur + MaxStep) : std::max(Target, Cur - MaxStep); }
		float AlToF(double V) { return static_cast<float>(V); }
	}

	EngineProfile MakeHeavy6()
	{
		// a 6-cylinder turbo diesel of an Indian 6x4 (5.6-6.7 L hill tippers, 8.9-12 L at the top: VEHICLE_AUDIO_REFERENCE.md section 4): idle 600 (560 measured on a 12 L), governed 2300,
		// 9-speed synchromesh, exhaust flap brake, a tilt cab. The exhaust formants are judgement values for a 4-5 m pipe with one silencer (section 5).
		EngineProfile P;
		P.Cylinders = 6;
		P.IdleRpm = 600.0; P.GovernorRpm = 2300.0;
		P.ExhaustFormantHz[0] = 82.0; P.ExhaustFormantHz[1] = 168.0; P.ExhaustFormantHz[2] = 315.0;
		P.ExhaustFormantGain[0] = 1.0; P.ExhaustFormantGain[1] = 0.75; P.ExhaustFormantGain[2] = 0.4;
		P.ClatterHz = 2200.0; P.Clatter = 0.5;
		P.CabBoomHz = 66.0;
		P.bTurbo = true; P.TurboWhineHz = 3000.0; P.TurboSpoolS = 0.9;
		P.bCompressionBrake = false;
		P.GearTeeth = 31.0; P.TopGear = 9; P.DirectGear = 9;
		P.Reverse = ReverseAlert::Jingle;
		P.Seed = 0x6C1A11E5u;
		return P;
	}

	EngineProfile MakeMedium4()
	{
		// a 4-cylinder 3.8 L class turbo diesel of a medium truck: idle 700, rated 2600, governed 2900, 6-7 speeds; a four's lumpier idle, more clatter, higher formants (a shorter pipe)
		EngineProfile P;
		P.Cylinders = 4;
		P.IdleRpm = 700.0; P.GovernorRpm = 2900.0;
		P.ExhaustFormantHz[0] = 105.0; P.ExhaustFormantHz[1] = 220.0; P.ExhaustFormantHz[2] = 410.0;
		P.ExhaustFormantGain[0] = 1.0; P.ExhaustFormantGain[1] = 0.7; P.ExhaustFormantGain[2] = 0.45;
		P.ClatterHz = 2600.0; P.Clatter = 0.7;
		P.CabBoomHz = 82.0;
		P.bTurbo = true; P.TurboWhineHz = 3700.0; P.TurboSpoolS = 0.6;
		P.GearTeeth = 27.0; P.TopGear = 6; P.DirectGear = 5;
		P.Reverse = ReverseAlert::Beeper;
		P.Seed = 0x4C0FFEE4u;
		return P;
	}

	ViewMix ViewMixOf(int View)
	{
		using namespace HtsVeh;
		const double Side = std::sqrt(Views::SidePos.X * Views::SidePos.X + Views::SidePos.Y * Views::SidePos.Y);
		switch (View)
		{
		case 1: return ViewMix{ true, 0.0 };
		case 3: return ViewMix{ false, Views::ChaseFar.DistanceM };
		case 4: return ViewMix{ false, Views::HoodPos.X };
		case 5: return ViewMix{ false, Side };
		case 6: return ViewMix{ false, Views::Orbit.DistanceM };
		case 7: return ViewMix{ false, Views::CineRadiusM };
		default: return ViewMix{ false, Chase::DistanceM };
		}
	}

	TyreSound TyreSoundOfSurface(int Surface)
	{
		// HtsVeh::Surface: AsphaltDry, AsphaltWet, Concrete, WornAsphalt, Gravel, Dirt, Mud, Snow, Ice, Grass, Ford
		switch (Surface)
		{
		case 1: return TyreSound::Wet;
		case 4: return TyreSound::Gravel;
		case 5: case 7: case 9: return TyreSound::Dirt;
		case 6: case 10: return TyreSound::Mud;
		default: return TyreSound::Asphalt;       // asphalt, concrete, worn asphalt, ice (a hard surface) and anything unknown
		}
	}

	double DopplerFactor(double ListenerTowardsSource, double SourceTowardsListener)
	{
		const double Vl = AlCl(AlFin(ListenerTowardsSource, 0.0), -0.9 * SpeedOfSound, 0.9 * SpeedOfSound);
		const double Vs = AlCl(AlFin(SourceTowardsListener, 0.0), -0.9 * SpeedOfSound, 0.9 * SpeedOfSound);
		return AlCl((SpeedOfSound + Vl) / (SpeedOfSound - Vs), 0.5, 2.0);
	}

	double DistanceGain(double DistanceM, double RefM, double MaxM)
	{
		if (!std::isfinite(DistanceM) || !(MaxM > 0.0) || DistanceM >= MaxM) return 0.0;
		const double Ref = std::max(0.1, AlFin(RefM, 1.0));
		const double D = std::max(0.0, DistanceM);
		const double G = D <= Ref ? 1.0 : Ref / D;
		return G * (1.0 - AlRise(0.8 * MaxM, MaxM, D));
	}

	double AirLowpassHz(double DistanceM)
	{
		// the highs of a sound fall with the distance (ISO 9613-1 air absorption at 8 kHz is about 0.1 dB per m): a corner from 20 kHz at the source to about 4 kHz at 300 m, log-linear
		const double D = AlCl(AlFin(DistanceM, 0.0), 0.0, 2000.0);
		return 20000.0 * std::pow(4000.0 / 20000.0, std::min(1.0, D / 300.0) * (D > 300.0 ? 1.0 + 0.3 * std::log(D / 300.0) : 1.0));
	}

	VehicleAudioLogic::VehicleAudioLogic(const EngineProfile& InP) : P(Sanitise(InP))
	{
		Rng ^= P.Seed;
		if (Rng == 0) Rng = 0x9E3779B9u;
	}

	double VehicleAudioLogic::Rand01()
	{
		Rng ^= Rng << 13; Rng ^= Rng >> 17; Rng ^= Rng << 5;
		return static_cast<double>(Rng) / 4294967296.0;
	}

	void VehicleAudioLogic::Thunder(double DistanceM)
	{
		if (!std::isfinite(DistanceM)) return;
		const double D = std::max(0.0, DistanceM);
		// up to four flashes in flight; a fifth replaces the one that would sound first
		int Slot = 0;
		for (int I = 0; I < 4; ++I) { if (ThunderAt[I] < 0.0) { Slot = I; break; } if (ThunderAt[I] < ThunderAt[Slot]) Slot = I; }
		ThunderAt[Slot] = Clock + HtsEnv::ThunderDelayS(D);
		ThunderDist[Slot] = D;
	}

	const AudioOut& VehicleAudioLogic::Update(const AudioIn& InRaw, double DtRaw)
	{
		O.Events = AudioEvents();
		if (!(DtRaw > 0.0) || !std::isfinite(DtRaw)) return O;
		const double Dt = std::min(DtRaw, 0.25);
		Clock += Dt;

		// ---------------------------------------------------------------- clean the foreign numbers
		AudioIn In = InRaw;
		const bool bHold = std::isfinite(HoldRpm) && HoldRpm > 0.0;
		double Rpm = AlCl(AlFin(In.Rpm, 0.0), 0.0, 3.0 * P.GovernorRpm);
		double Throttle = AlCl01(AlFin(In.Throttle, 0.0));
		if (bHold)
		{
			Rpm = AlCl(HoldRpm, 0.0, 3.0 * P.GovernorRpm);
			Throttle = AlCl01(AlFin(HoldLoad, 0.0));
			In.bIgnition = true; In.bStarter = false; In.bShifting = false; In.bEngineBrake = false;
		}
		const double Speed = std::fabs(AlCl(AlFin(In.SpeedMs, 0.0), -150.0, 150.0));
		const int Gear = std::clamp(In.Gear, -1, 20);
		const double Brake = AlCl01(AlFin(In.Brake, 0.0));
		const double AirMax = AlCl(AlFin(In.AirMaxBar, 8.0), 1.0, 20.0);
		const double Air = AlCl(AlFin(In.AirBar, AirMax), 0.0, 20.0);
		const double AccelZ = AlCl(AlFin(In.AccelZ, 0.0), -200.0, 200.0);
		const double Cargo = AlCl01(AlFin(In.CargoFraction, 0.0));
		const double Retarder = AlCl01(AlFin(In.RetarderLevel, 0.0));
		const double BrakeTemp = AlCl(AlFin(In.BrakeTempC, 25.0), -50.0, 1500.0);
		const int NumWheels = std::clamp(In.NumWheels, 0, MaxWheels);
		const ViewMix View = ViewMixOf(In.View);

		if (bFirst)
		{
			bFirst = false;
			PrevGear = Gear; LastGear = Gear; bPrevParking = In.bParkingBrake; bAirArmed = Air < AirMax - 0.3; PrevBrake = Brake; PrevThrottle = Throttle;
			bPrevStarter = In.bStarter; bPrevIgnition = In.bIgnition;
			bRunning = In.bIgnition && Rpm >= P.CatchRpm;
			RpmS = Rpm;
			InteriorS = View.bInterior ? 1.0 : 0.0;
			DistS = View.DistanceM;
		}

		// ---------------------------------------------------------------- the engine's state
		SinceStarterOn += Dt; SinceShift += Dt; SinceThump += Dt; SinceStall += Dt; CatchT += Dt;
		if (In.bStarter && !bPrevStarter && !bCranking && SinceStarterOn >= 0.26)       // the pinion cannot re-engage faster than about 4 times a second
		{
			bCranking = true; SinceStarterOn = 0.0;
			O.Events.StarterOn = true;
		}
		if (!In.bStarter && bCranking) { bCranking = false; O.Events.StarterOff = true; }
		bPrevStarter = In.bStarter;
		if (!bRunning && In.bIgnition && Rpm >= P.CatchRpm)
		{
			bRunning = true; CatchT = 0.0;
			O.Events.Catch = true;
		}
		else if (bRunning && (!In.bIgnition || Rpm < 0.3 * P.IdleRpm))
		{
			bRunning = false;
			if (SinceStall > 0.5) { O.Events.Stall = true; SinceStall = 0.0; }
		}
		bPrevIgnition = In.bIgnition;

		// rpm: phase-continuous in the synthesiser, so a shift's jump is fine; a light smoothing takes the physics step's jitter and a slew limit any broken frame
		// a running engine's rpm follows the physics closely; a stopped one runs down no faster than its flywheel lets it (about 1 s from the idle: judgement, a heavy diesel coasts
		// down in 0.5-1.5 s), so the sound fades out even when the sim drops the rpm in a frame or two
		RpmS = (bRunning || Rpm >= RpmS) ? AlApproach(AlToward(RpmS, Rpm, 9000.0 * Dt), Rpm, Dt, 0.03) : AlToward(RpmS, Rpm, 700.0 * Dt);
		const double RpmN = AlCl01((RpmS - P.IdleRpm) / (P.GovernorRpm - P.IdleRpm));

		// fuel: the pedal through the governor, the idle governor's small amount near the idle, nothing on the overrun, in a shift's gap or with the engine brake
		double Fuel = 0.0;
		if (bRunning)
		{
			const double IdleFuel = 0.18 * (1.0 - AlRise(P.IdleRpm + 60.0, P.IdleRpm + 250.0, Rpm));
			// what the engine gives: the sim's torque share when it is known (a climb at part pedal still labours), else the pedal
			const double SimLoad = AlFin(In.EngineLoad, -1.0);
			const double Demand = SimLoad >= 0.0 && !bHold ? AlCl01(SimLoad) : Throttle;
			const double Pedal = Demand * (In.bShifting ? 0.0 : 1.0) * (1.0 - AlRise(P.GovernorRpm, P.GovernorRpm + 120.0, Rpm));
			Fuel = std::max(Pedal, IdleFuel);
			if (In.bEngineBrake && Throttle < 0.05) Fuel = 0.0;
		}
		FuelS = AlApproach(FuelS, Fuel, Dt, Fuel > FuelS ? 0.08 : (In.bShifting ? 0.04 : 0.2));      // a shift cuts the torque at once: the break is heard
		FireS = AlApproach(FireS, Fuel > 0.02 ? 1.0 : 0.0, Dt, bRunning ? 0.05 : 0.15);      // at the key-off the pump still delivers a few strokes: the firings thin out over about 0.3 s
		O.Load = AlCl01(FuelS);
		// strain: how hard the engine labours: its load (steeply: a light engine is calm), more when it lugs under its torque band, more on a climb
		{
			const double Lug = 1.0 - AlRise(P.IdleRpm + 150.0, 0.55 * P.GovernorRpm + 0.45 * P.IdleRpm, RpmS);
			const double Climb = AlRise(2.0, 12.0, AlFin(In.GradePct, 0.0));
			const double StrainT = bRunning ? AlCl01(std::pow(FuelS, 1.5) * (0.8 + 0.2 * Lug) + 0.15 * Climb * FuelS) : 0.0;
			if (!(In.bShifting && bUnityStyle)) StrainS = AlApproach(StrainS, StrainT, Dt, In.bShifting ? 0.04 : 0.15);      // the Unity mix: its layers carry the shift's dip (load to pedal x 0.4), the strain holds
		}
		// roughness: the catch, the cranking and the run-down are ragged, a warm idle is a little lumpy, a pulling engine is even
		const double RoughT = !bRunning ? (Rpm > 1.0 ? 0.7 : 0.0) : (CatchT < 1.5 ? 1.0 - CatchT / 1.5 : (RpmN < 0.05 ? 0.12 : 0.05));
		RoughS = AlApproach(RoughS, RoughT, Dt, 0.25);
		const double Turning = AlRise(0.0, 0.3 * P.IdleRpm, RpmS);
		const double EngineLevel = bRunning ? 0.55 + 0.25 * RpmN + 0.2 * FuelS : 0.5 * Turning;
		const double EngineGainT = EngineLevel * AlCl01(SynthMix);

		// engine brake: compression pulses against the flap or the release valve, louder with the rpm
		const double EbT = (In.bEngineBrake && bRunning && Throttle < 0.05) ? 0.3 + 0.7 * AlRise(P.IdleRpm, P.GovernorRpm, RpmS) : 0.0;
		EngBrakeS = AlApproach(EngBrakeS, EbT, Dt, 0.12);

		// turbo: boost follows the fuel with the spool lag, needs the exhaust flow of some rpm; the dump when the pedal comes off at boost
		const double BoostT = (P.bTurbo && bRunning) ? FuelS * (0.35 + 0.65 * AlRise(P.IdleRpm, 0.6 * P.GovernorRpm, RpmS)) : 0.0;
		BoostS = AlApproach(BoostS, BoostT, Dt, BoostT > BoostS ? P.TurboSpoolS : 0.5);
		if (P.bBlowOff && BoostS > 0.6 && PrevThrottle >= 0.3 && Throttle < 0.1 && SinceShift >= 0.0)
		{
			O.Events.BlowOff = true;
			++O.Synth.BlowOffCount;
		}
		PrevThrottle = Throttle;

		// ---------------------------------------------------------------- the gearbox
		// a gear going in clunks: a direct change, a manual shift through neutral (it comes from the last gear that was in), a gear engaged from neutral at a standstill
		if (Gear != PrevGear && Gear != 0 && SinceShift >= 0.12)
		{
			O.Events.Shift = true;
			ShiftFromF = LastGear != Gear ? LastGear : 0; ShiftToF = Gear;
			const bool bManual = !In.bAutoBox;
			O.Events.Clunk = (bManual ? 0.6 : 0.25) * (0.85 + 0.15 * Rand01()) * (0.7 + 0.3 * AlRise(0.0, 8.0, Speed));
			O.Events.ClunkPitch = 0.9 + 0.2 * Rand01();
			SinceShift = 0.0;
		}
		PrevGear = Gear;
		if (Gear != 0) LastGear = Gear;

		// ---------------------------------------------------------------- the event cues (HtsAudCue.h): every event of the sim once, set over the engine bed by the synthesiser
		{
			CueParams& Cq = O.Synth.Cues;
			const double Pedal = AlCl01(AlFin(In.ClutchPedal, 0.0));
			SinceGrind += Dt;
			if (bCueFirst)
			{
				// the counters and the pedal as they are on the first frame: nothing plays for what happened before
				bCueFirst = false;
				PrevStall = In.StallCount; PrevGrind = In.GrindCount;
				bClutchDownArmed = Pedal < 0.8; bClutchUpArmed = Pedal > 0.2;
			}
			// the gear change and the clutch pedal: synthesised cues for the synthesiser's own styles; the Unity mix plays Unity's recorded gear change and no clutch (UnityState)
			if (O.Events.Shift && !bUnityStyle) ++Cq.Count[static_cast<int>(In.bAutoBox ? CueKind::ShiftAuto : CueKind::Shift)];      // the automatic's change is smooth, the driver's clunks
			if (In.StallCount > PrevStall) ++Cq.Count[static_cast<int>(CueKind::Stall)];
			PrevStall = In.StallCount;                   // a falling count is a new sim: taken as it is
			const bool bClash = In.GrindCount > PrevGrind || bGrindPending;
			PrevGrind = In.GrindCount; bGrindPending = false;
			if (bClash && SinceGrind >= 0.1) { ++Cq.Count[static_cast<int>(CueKind::Grind)]; SinceGrind = 0.0; }      // the pawn's Fault and the sim's count of one clash
			// the pedal on its floor stop and back on its top stop (hysteresis: a trembling foot does not repeat them)
			if (Pedal >= 0.92 && bClutchDownArmed && !bUnityStyle) { ++Cq.Count[static_cast<int>(CueKind::ClutchDown)]; bClutchDownArmed = false; }
			if (Pedal < 0.8) bClutchDownArmed = true;
			if (Pedal <= 0.05 && bClutchUpArmed && !bUnityStyle) { ++Cq.Count[static_cast<int>(CueKind::ClutchUp)]; bClutchUpArmed = false; }
			if (Pedal > 0.2) bClutchUpArmed = true;
		}
		// the whine of the loaded gear pair: teeth x the countershaft (at engine speed through the constant mesh); the direct gear loads no pair; reverse's straight-cut idler whines most
		const int Direct = P.DirectGear > 0 ? P.DirectGear : P.TopGear;
		const double WhineT = !bRunning || Gear == 0 || Speed < 0.3 ? 0.0 : (Gear < 0 ? 0.6 : (Gear == Direct ? 0.04 : 0.15 + 0.3 * FuelS + 0.15 * EngBrakeS));
		O.Synth.GearWhineHz = AlToF(RpmS / 60.0 * P.GearTeeth);
		O.Synth.GearWhineGain = AlToF(AlApproach(O.Synth.GearWhineGain, WhineT, Dt, 0.1));
		// the transfer box in low range: its spur pair is loaded and sings at teeth x the gearbox's output shaft (rpm / the gear's ratio); in high range it is quiet (on most boxes a direct dog)
		const double Ratio = AlCl(AlFin(In.GearRatio, 0.0), 0.0, 20.0);
		const double TransferT = P.TransferTeeth > 0.0 && In.bLowRange && bRunning && Gear != 0 && Speed > 0.3 ? 0.25 + 0.4 * FuelS + 0.2 * EngBrakeS : 0.0;
		O.Synth.TransferWhineHz = AlToF(RpmS / (Ratio > 0.3 ? Ratio : 1.0) / 60.0 * P.TransferTeeth);
		O.Synth.TransferWhineGain = AlToF(AlApproach(O.Synth.TransferWhineGain, TransferT, Dt, 0.1));
		O.Synth.RetarderGain = AlToF(AlApproach(O.Synth.RetarderGain, Retarder * AlRise(1.0, 8.0, Speed) * 0.6, Dt, 0.15));
		O.Synth.RetarderHz = AlToF(300.0 + 45.0 * Speed);

		// ---------------------------------------------------------------- the starter
		O.Synth.StarterGain = AlToF(AlApproach(O.Synth.StarterGain, bCranking ? 0.6 : 0.0, Dt, 0.05));
		O.Synth.StarterHz = AlToF(250.0 + 1.2 * RpmS);
		O.StarterLoopGain = AlToF(AlApproach(O.StarterLoopGain, bCranking ? 0.8 : 0.0, Dt, 0.06));

		// ---------------------------------------------------------------- air
		const bool bLetGo = P.bAirBrakes && PrevBrake > 0.4 && Brake < 0.2;     // the chambers exhaust (the Unity mix's release hiss: at a standstill too)
		if (bLetGo && Speed > 0.5)      // hydraulic brakes (cars, bikes) make none of these air sounds
		{
			O.Events.BrakePuff = true;
			O.Events.PuffGain = 0.3 + 0.5 * AlCl01(PrevBrake);
			++O.Synth.AirHissCount; O.Synth.AirHissGain = AlToF(0.25 + 0.35 * PrevBrake); O.Synth.AirHissSeconds = 0.35f;
		}
		PrevBrake = Brake < 0.2 ? Brake : std::max(PrevBrake, Brake);      // the deepest application since the last release decides the puff
		if (P.bAirBrakes && In.bParkingBrake != bPrevParking)
		{
			// pulling the valve dumps the spring chambers (a long hiss), pushing it fills them (a short one)
			if (In.bParkingBrake) { O.Events.ParkingOn = true; ++O.Synth.AirHissCount; O.Synth.AirHissGain = 0.7f; O.Synth.AirHissSeconds = 1.2f; }
			else { O.Events.ParkingOff = true; ++O.Synth.AirHissCount; O.Synth.AirHissGain = 0.35f; O.Synth.AirHissSeconds = 0.4f; }
			// the release cue (the Unity recording) too: the spring chambers' dump is the loud one, the fill a little softer
			++O.Synth.Cues.Count[static_cast<int>(CueKind::Release)];
			O.Synth.Cues.TrimDb[static_cast<int>(CueKind::Release)] = In.bParkingBrake ? 0.f : -1.5f;
		}
		bPrevParking = In.bParkingBrake;
		if (Air < AirMax - 0.3) bAirArmed = true;            // the compressor cut in again
		if (P.bAirBrakes && bAirArmed && Air >= AirMax - 0.02)
		{
			// the governor cuts the compressor out and the dryer purges
			O.Events.CompressorUnload = true;
			++O.Synth.AirHissCount; O.Synth.AirHissGain = 0.6f; O.Synth.AirHissSeconds = 1.0f;
			bAirArmed = false;
			// ETS2's air_cutoff: the release cue 2 dB softer (the synthesiser's own hiss is silent in the Unity mix)
			++O.Synth.Cues.Count[static_cast<int>(CueKind::Release)];
			O.Synth.Cues.TrimDb[static_cast<int>(CueKind::Release)] = -2.f;
		}

		// ---------------------------------------------------------------- tyres
		double Frac[static_cast<int>(TyreSound::Count)] = {};
		double SkidSum = 0.0;
		int Contacts = 0;
		for (int I = 0; I < NumWheels; ++I)
		{
			const WheelIn& W = In.Wheels[I];
			if (!W.bContact) continue;
			const int K = static_cast<int>(W.Sound);
			const TyreSound S = (K >= 0 && K < static_cast<int>(TyreSound::Count)) ? W.Sound : TyreSound::Asphalt;
			Frac[static_cast<int>(S)] += 1.0;
			++Contacts;
			const double Slip = std::max({ AlRise(0.06, 0.25, std::fabs(AlFin(W.SlipAngle, 0.0))), W.bLocked ? 1.0 : 0.0, W.bSpinning ? 0.7 : 0.0 });
			static const double SurfaceSquealFactor[] = { 1.0, 0.5, 0.45, 0.35, 0.25 };       // asphalt squeals, wet hisses, gravel and dirt scrub, mud slurps
			SkidSum += Slip * SurfaceSquealFactor[static_cast<int>(S)];
		}
		const double Rolling = AlRise(0.5, 3.0, Speed) * (0.25 + 0.75 * std::pow(std::min(1.0, Speed / 25.0), 1.3));
		const double Wet = AlCl01(AlFin(In.Wetness, 0.0)), Snow = AlCl01(AlFin(In.SnowCover, 0.0));
		HtsEnv::Sample Wx;
		Wx.Wetness = Wet; Wx.Puddle = AlCl01(AlFin(In.Puddle, 0.0)); Wx.SnowCover01 = Snow;
		double TyreT[static_cast<int>(TyreSound::Count)] = {};
		if (Contacts > 0)
		{
			for (double& Fr : Frac) Fr /= Contacts;
			const double Paved = Frac[static_cast<int>(TyreSound::Asphalt)];
			TyreT[static_cast<int>(TyreSound::Asphalt)] = Paved * (1.0 - 0.5 * Wet) * (1.0 - Snow) * Rolling;
			TyreT[static_cast<int>(TyreSound::Wet)] = std::max(Frac[static_cast<int>(TyreSound::Wet)] * 0.7 * Rolling, Paved * HtsEnv::TyreWetHissGain01(Wx, Speed));
			TyreT[static_cast<int>(TyreSound::Gravel)] = Frac[static_cast<int>(TyreSound::Gravel)] * Rolling + 0.6 * Paved * HtsEnv::TyreSnowCrunchGain01(Wx, Speed);
			TyreT[static_cast<int>(TyreSound::Dirt)] = Frac[static_cast<int>(TyreSound::Dirt)] * Rolling * 0.9;
			TyreT[static_cast<int>(TyreSound::Mud)] = Frac[static_cast<int>(TyreSound::Mud)] * AlRise(0.2, 2.0, Speed) * (0.5 + 0.5 * std::min(1.0, Speed / 10.0));
		}
		for (int K = 0; K < static_cast<int>(TyreSound::Count); ++K)
		{
			TyreS[K] = AlApproach(TyreS[K], AlCl01(TyreT[K]), Dt, 0.15);
			O.Synth.Tyre[K] = AlToF(TyreS[K]);
		}
		O.Synth.TyreHz = AlToF(250.0 + 18.0 * Speed);
		const double SkidT = Contacts > 0 ? (SkidSum / Contacts) * AlRise(0.5, 3.0, Speed) : 0.0;
		SkidS = AlApproach(SkidS, AlCl01(SkidT), Dt, 0.06);
		O.Synth.Skid = AlToF(SkidS);
		O.Synth.SkidHz = AlToF(1100.0 + 300.0 * SkidS + 8.0 * Speed);

		// ---------------------------------------------------------------- the listener: inside the cab or outside at the view's distance
		InteriorS = AlToward(InteriorS, View.bInterior ? 1.0 : 0.0, Dt / HtsVeh::Views::BlendS);
		DistS = AlApproach(DistS, View.DistanceM, Dt, 0.15);
		const double ExtGain = DistanceGain(DistS, 10.0, 600.0);
		O.Synth.Interior = AlToF(InteriorS);
		O.Synth.DistanceGain = AlToF(ExtGain + (1.0 - ExtGain) * InteriorS);
		O.Synth.AirLowpassHz = AlToF(AirLowpassHz(DistS) + (20000.0 - AirLowpassHz(DistS)) * InteriorS);
		O.SampleLowpassHz = AlToF(std::exp(std::log(AirLowpassHz(DistS)) + (std::log(2500.0) - std::log(AirLowpassHz(DistS))) * InteriorS));
		O.SampleGain = AlToF(ExtGain + (0.85 - ExtGain) * InteriorS);

		// ---------------------------------------------------------------- wind, rain, thunder (HtsEnvAudio.h curves of the sky-weather session)
		const double WindT = HtsEnv::WindRoarGain01(AlFin(In.WindMs, 0.0), Speed, false) * (1.0 - 0.65 * InteriorS);
		WindS = AlApproach(WindS, WindT, Dt, 0.2);
		O.Synth.Wind = AlToF(WindS);
		O.Synth.WindHz = AlToF(250.0 + 45.0 * (Speed + 0.25 * AlCl(AlFin(In.WindMs, 0.0), 0.0, 60.0)));
		const double RainT = HtsEnv::RainLoopGain01(AlFin(In.RainMmH, 0.0)) * HtsEnv::RainListenerFactor(InteriorS > 0.5, In.bCovered);
		RainS = AlApproach(RainS, RainT, Dt, 0.3);
		O.Synth.Rain = AlToF(RainS);
		for (int I = 0; I < 4; ++I)
		{
			if (ThunderAt[I] < 0.0 || Clock < ThunderAt[I]) continue;
			++O.Synth.ThunderCount;
			O.Synth.ThunderGain = AlToF(HtsEnv::ThunderGain01(ThunderDist[I]) * (In.bCovered ? 0.3 : 1.0) * (1.0 - 0.4 * InteriorS));
			O.Synth.ThunderLowpassHz = AlToF(HtsEnv::ThunderLowPassHz(ThunderDist[I]));
			ThunderAt[I] = -1.0;
		}

		// ---------------------------------------------------------------- the body: rattle of loose cargo and an empty body on a rough road, creaks of the cab, thumps of the bump stops
		const double A = 0.1 / (0.1 + Dt);                          // high-pass at about 1.6 Hz: the road's jolts, not the grade
		AccelHp = A * (AccelHp + AccelZ - AccelPrev);
		AccelPrev = AccelZ;
		Rough2 = AlApproach(Rough2, AccelHp * AccelHp, Dt, 0.5);
		const double RattleT = std::max(AlRise(0.5, 3.0, std::sqrt(Rough2)) * (1.0 - 0.6 * Cargo) * AlRise(0.3, 2.0, Speed), bUnityStyle ? 0.6 * StrainS : 0.0);      // a labouring engine shakes the cab (the Unity mix: the default)
		RattleS = AlApproach(RattleS, RattleT, Dt, 0.3);
		O.Synth.Rattle = AlToF(RattleS);
		if (std::fabs(AccelHp) > 8.0 && SinceThump >= 0.15)
		{
			O.Events.BodyThump = true;
			O.Events.Thump = AlRise(8.0, 25.0, std::fabs(AccelHp));
			++O.Synth.ThumpCount; O.Synth.ThumpGain = AlToF(0.3 + 0.7 * O.Events.Thump);
			SinceThump = 0.0;
		}
		const double Rates = std::fabs(AlCl(AlFin(In.RollRate, 0.0), -10.0, 10.0)) + std::fabs(AlCl(AlFin(In.PitchRate, 0.0), -10.0, 10.0));
		CreakS = AlApproach(CreakS, 0.5 * AlRise(0.05, 0.4, Rates) * AlRise(0.2, 1.5, Speed + Rates), Dt, 0.15);
		O.Synth.Creak = AlToF(CreakS);
		O.Synth.CreakHz = AlToF(450.0 + 900.0 * std::min(1.0, Rates));

		// ---------------------------------------------------------------- brakes: the drums sing at walking pace under a firm pedal, hotter brakes sing higher
		const double SquealT = AlRise(0.45, 0.85, Brake) * AlRise(0.8, 2.5, Speed) * (1.0 - AlRise(6.0, 12.0, Speed)) * 0.7;
		SquealS = AlApproach(SquealS, SquealT, Dt, 0.08);
		O.SquealGain = AlToF(SquealS);
		O.SquealPitch = AlToF(0.9 + 0.03 * Speed + 0.15 * AlRise(150.0, 450.0, BrakeTemp));
		O.Synth.Squeal = AlToF(0.3 * SquealS);
		O.Synth.SquealHz = AlToF(1700.0 * O.SquealPitch);

		// ---------------------------------------------------------------- reversing alert
		const bool bReverseAlert = bRunning && Gear < 0;
		O.BeeperGain = AlToF(AlApproach(O.BeeperGain, bReverseAlert && P.Reverse == ReverseAlert::Beeper ? 0.5 : 0.0, Dt, 0.05));
		O.Synth.JingleGain = AlToF(AlApproach(O.Synth.JingleGain, bReverseAlert && P.Reverse == ReverseAlert::Jingle ? 0.5 : 0.0, Dt, 0.05));

		// ---------------------------------------------------------------- the indicator relay: 90 flashes a minute (AIS-008 / UN R48: 90 +- 30), a tick when the lamp lights, a tock when it goes out;
		// it sits behind the dashboard, so it is a cab sound (outside it is lost in the engine)
		const bool bBlink = In.Indicator != 0 || In.bHazards;
		auto Click = [&](bool bOn) { ++O.Synth.ClickCount; O.Synth.bClickOn = bOn; O.Events.IndicatorClick = true; };
		if (bBlink && !bBlinkWas) { BlinkT = 0.0; bLampOn = true; Click(true); }
		else if (bBlink)
		{
			BlinkT += Dt;
			constexpr double HalfS = 60.0 / 90.0 / 2.0;
			if (BlinkT >= HalfS) { BlinkT -= HalfS; bLampOn = !bLampOn; Click(bLampOn); }
		}
		else if (bBlinkWas && bLampOn) { bLampOn = false; Click(false); }
		bBlinkWas = bBlink;
		O.Synth.ClickGain = AlToF(0.3 * (0.08 + 0.92 * InteriorS));

		// ---------------------------------------------------------------- the engine numbers for the synthesiser and the recorded loops
		O.Synth.Rpm = AlToF(RpmS);
		O.Synth.Fuel = AlToF(FuelS);
		O.Synth.Fire = AlToF(FireS);
		O.Synth.Rough = AlToF(RoughS);
		O.Synth.EngineGain = AlToF(AlApproach(O.Synth.EngineGain, EngineGainT, Dt, 0.04));
		O.Synth.EngineBrake = AlToF(EngBrakeS);
		O.Synth.Strain = AlToF(StrainS);
		O.Synth.Boost = AlToF(BoostS);
		O.Synth.TurboGain = AlToF(AlCl01(AlFin(TurboVolume, 1.0)));
		O.Synth.Master = AlToF(AlCl(AlFin(MasterVolume, 1.0), 0.0, 2.0));

		// the recordings are texture over the synthesised engine. Every pitch is rpm / the loop's recorded rpm, so its harmonics move exactly with the engine's; a loop sounds right only
		// within about -40 % .. +60 % of that rpm (a recording pitched further sounds like a different machine), so each fades out beyond its window. The rpm loops cross-fade at equal power
		// between their recorded rpms; a loop recorded within 15 % of a lower one is a second take of the same rpm and stays silent. The load loop rides on the fuel.
		double Native[4], Pitch[4];
		for (int I = 0; I < 4; ++I) { Native[I] = AlCl(AlFin(LoopNativeRpm[I], 1000.0), 100.0, 10000.0); Pitch[I] = RpmS / Native[I]; }
		auto Window = [](double Pt) { return AlRise(0.45, 0.55, Pt) * (1.0 - AlRise(1.6, 2.0, Pt)); };
		int Order[3] = { 0, 1, 2 }, Used[3], NUsed = 0;
		std::sort(Order, Order + 3, [&](int A, int B) { return Native[A] < Native[B]; });
		for (int K : Order) if (NUsed == 0 || Native[K] > 1.15 * Native[Used[NUsed - 1]]) Used[NUsed++] = K;
		double W[3] = { 0.0, 0.0, 0.0 };
		if (RpmS <= Native[Used[0]]) W[Used[0]] = 1.0;
		else if (RpmS >= Native[Used[NUsed - 1]]) W[Used[NUsed - 1]] = 1.0;
		else
			for (int K = 0; K + 1 < NUsed; ++K)
			{
				const double Lo = Native[Used[K]], Hi = Native[Used[K + 1]];
				if (RpmS < Lo || RpmS >= Hi) continue;
				const double T = (RpmS - Lo) / (Hi - Lo);
				W[Used[K]] = std::cos(T * AudPi / 2.0); W[Used[K + 1]] = std::sin(T * AudPi / 2.0);
			}
		const double RunFadeT = bRunning ? 1.0 : 0.0;
		RunFade = AlApproach(RunFade, RunFadeT, Dt, bRunning ? 0.4 : 0.25);
		const double Level = AlCl01(RecordedMix) * (0.7 + 0.3 * FuelS) * RunFade;
		O.LoopLevel = AlToF(Level);
		// inside the cross-fade the two neighbours share the work (equal power); the window gates only the ends: the lowest loop below its rpm, the highest above it
		for (int I = 0; I < 3; ++I) { const bool bEnd = (I == Used[0] && Pitch[I] < 1.0) || (I == Used[NUsed - 1] && Pitch[I] > 1.0); O.LoopGain[I] = AlToF(W[I] * (bEnd ? Window(Pitch[I]) : 1.0) * Level); }
		O.LoopGain[3] = AlToF(Level * FuelS * 0.9 * Window(Pitch[3]));
		for (int I = 0; I < 4; ++I) O.LoopPitch[I] = AlToF(AlCl(Pitch[I], 0.25, 4.0));
		O.bEngineRunning = bRunning;

		// ---------------------------------------------------------------- the Unity project's mix (HtsAudUnity.h): its state machine on this frame; the voice plays it when bUnityStyle
		{
			UnityFrameIn U;
			U.Dt = static_cast<float>(Dt); U.Rpm = AlToF(Rpm); U.Throttle = AlToF(Throttle);      // as TruckAudio: in the shift's gap the layers take the load to pedal x 0.4 (not in gear)
			U.EngineLoad = AlToF(Fuel);
			U.bInGear = Gear != 0 && !In.bShifting; U.bRunning = bRunning; U.bStarter = In.bStarter;
			U.bEngineBrake = In.bEngineBrake; U.TurboBoost = AlToF(BoostS); U.bHasTurbo = P.bTurbo;
			U.SpeedKmh = AlToF(Speed * 3.6);
			U.bRoughSurface = TyreS[static_cast<int>(TyreSound::Gravel)] + TyreS[static_cast<int>(TyreSound::Dirt)] > 0.3;
			U.Gear = Gear; U.bShift = O.Events.Shift; U.ShiftFrom = ShiftFromF; U.ShiftTo = ShiftToF;
			U.bBrakeReleased = bLetGo; U.bHorn = bHornPending; bHornPending = false;
			O.Synth.Unity = UnityMix.Update(U);
			O.Synth.Unity.bOn = bUnityStyle;
			// its starter, release and horn are cues (the bus sets them over the bed); the gear change and its puff stay the voice's, at Unity's level against the engine
			const UnityParams& Uo = O.Synth.Unity;
			CueParams& Cq = O.Synth.Cues;
			if (Uo.ReleaseCount != PrevURelease) { ++Cq.Count[static_cast<int>(CueKind::Release)]; Cq.TrimDb[static_cast<int>(CueKind::Release)] = 0.f; }
			if (Uo.HornCount != PrevUHorn) ++Cq.Count[static_cast<int>(CueKind::Horn)];
			PrevURelease = Uo.ReleaseCount; PrevUHorn = Uo.HornCount;
			Cq.Starter = AlToF(AlCl01(Uo.StarterGain / (0.8 * UnitySfx)));
			Cq.bRecorded = bUnityStyle;
		}
		return O;
	}
}
