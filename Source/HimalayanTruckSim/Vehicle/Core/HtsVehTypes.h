// Plain data of the vehicle core: the spec numbers, the driver's input, what the vehicle reports, the body state it is given and the ground it asks for.
// No Unreal types. The Unreal glue (Vehicle/HtsVehicleSim) fills the spec from a UHtsVehicleSpec asset and the body state from the Chaos particle.
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "Vehicle/Core/HtsVehMath.h"

namespace HtsVeh
{
	struct AxleSpec
	{
		double X = 0.0;               // m forward of the vehicle origin
		double HalfTrack = 1.0;       // m, centre line to wheel centre
		double TyreRadius = 0.548;
		double TyreWidth = 0.38;
		bool bSteered = false;
		bool bDriven = false;
		bool bParkingBrake = false;
		double MaxSteerDeg = 0.0;
		double Travel = 0.24;         // m, total wheel travel (the wheel sits at half travel at rest with any load)
		double DampingBump = 0.25;    // ratio of critical, compression
		double DampingRebound = 0.4;
		double AntiRoll = 0.6;        // fraction of one wheel's spring rate
	};

	struct Spec
	{
		bool bHasEngine = true;
		std::vector<AxleSpec> Axles;
		std::vector<double> GearRatios;

		// tyres
		double TyreGrip = 0.8, LoadSensitivity = 0.043, SlipB = 10.0, SlipC = 1.6, RollingResistance = 0.008, DragArea = 8.5;
		double LoadSensitivityLong = 0.136;   // the peak friction ALONG the wheel falls this much per doubling of the load (braking, traction); LoadSensitivity is the one ACROSS it (cornering): TMeasy truck set 0.136 / 0.043
		double RollingSpeedGain = 0.5;    // the rolling resistance grows with the rim speed v by 1 + gain x (v / 25 m/s)^2 (the tyre heats: about +40 % between 0 and 90 km/h)
		double SideDragArea = 0.0;        // m^2, Cy x side area (a flatbed with cab about 16, a 13.6 m box 46): the crosswind pushes the body with 0.5 rho SideDragArea v^2; 0 = no crosswind effect
		double SideAreaHeight = 1.8;      // m, height of the centre of the side area above the ground (the lever of the wind about the roll axis)
		double PneumaticTrail = 0.06;     // m (truck tyre 0.04-0.08: TMeasy truck set and the contact length, TRUCK_PHYSICS_REFERENCE.md; was 0.10), the distance behind the middle of the contact patch where the lateral force of a steered tyre acts at a small slip angle (truck tyres 0.05-0.12 m); it shrinks to nothing at the peak of the slip curve: the steering goes light at the limit
		// ---- wheel hop (an unsprung mass per wheel on a tyre spring; slip driveline only): 0 = the wheel is a massless ray that follows the ground (the old model)
		double UnsprungMassKg = 0.0;      // kg of one single wheel with its share of the axle (a truck front wheel 250-350 kg; a dual wheel counts 1.6 x); the axle hops at about sqrt((kt + ks) / m) / 2 pi = 10-14 Hz
		double TyreStiffnessNpm = 1.1e6;  // N per m of tyre deflection of a single wheel (a truck tyre 0.9-1.3 MN/m; a dual wheel counts 2 x)
		double TyreDampingRatio = 0.06;   // of critical, the damping of the tyre itself
		bool bStabilityControl = false;   // roll stability control of a modern truck: when the lateral acceleration nears the rollover threshold the engine is cut and the service brake comes on, so that the wheels stay down
		bool bYawControl = false;         // yaw stability control (ESC): the yaw rate against the one the steering asks for; an oversteering truck gets its outer front wheel braked and the engine cut, an understeering one its inner rear wheels braked
		double RscLatG = 0.0;             // g, the lateral acceleration the control holds (0 = 0.8 x 0.75 x half track / cog height of the layout; a tractor that pulls a trailer needs the number of the trailer)
		// engine
		double PeakTorqueNm = 2305.0, Horsepower = 475.0;
		bool bTurbo = true;
		double IdleRpm = 600.0, PeakTorqueRpm = 1200.0, RatedRpm = 1800.0, RedlineRpm = 2100.0;
		double IdleTorqueFraction = 0.72, FrictionTorqueFraction = 0.12, RevUpTime = 1.5, TurboLag = 0.8, TurboOffTorque = 0.4;      // TurboOffTorque: a turbo diesel without boost gives 0.35-0.45 of its peak torque (22.6 bar bmep boosted against 7-9 bar unboosted, TRUCK_PHYSICS_REFERENCE.md); the Unity truck had 0.65
		double AltitudeFullPowerM = 1000.0, AltitudePowerLossPerKm = 0.07;      // the power holds to this altitude and falls by this fraction per 1000 m above it (turbo diesel without compensation: data sheets derate 4-10 % per 1000 m)
		// gearbox
		double ReverseRatio = 12.08, FinalDrive = 4.1, DrivetrainEfficiency = 0.88, ShiftTime = 1.0;
		double TransferHigh = 1.0, TransferLow = 0.0;   // a two-speed transfer box: the ratio of its high and its low range (0 low = no transfer box); every gear is multiplied by the range in use
		double UpshiftRpm = 1700.0, UpshiftRpmLight = 1350.0, DownshiftRpm = 1050.0, ClutchEngageRpm = 900.0;
		int32_t StartGear = 2;
		double GovernorKmh = 80.0;
		double AutoShiftTime = 0.5;       // s of the torque gap of an AUTOMATED shift (clutch open, synchronise, gear in; the clutch then closes over 0.35 s): an AMT shifts in 0.3-0.6 s; ShiftTime stays the gap of the driver's manual shift. 0 = ShiftTime
		double LaunchClutchSpeed = 2.5;   // m/s, the automated box pulls away in the tallest gear whose clutch is closed by this road speed (and that pulls the load): longer slip burns the clutch
		// brakes
		double MaxBrakeDecelG = 0.43, BrakeApplyTime = 0.45;
		bool bABS = false;
		double ParkingBrakeG = 0.3;
		double BrakeRefMass = 0.0;        // kg, the laden mass the brake hardware is sized for (MaxBrakeDecelG is the deceleration at that mass; the force is fixed, so an empty truck brakes harder and the tyres decide); 0 = the actual mass (the force follows the load)
		double BrakeLoadSensing = 0.5;    // the load-sensing valve of an air-brake truck cuts the force of an empty truck this far (0..1) of the way down to the force that matches its mass (0 = full fixed force, 1 = proportional to the load)
		int32_t EngineBrakeLevels = 3;
		double ExhaustBrakeTorqueFraction = 0.75;
		double RetarderMaxNm = 0.0;       // N m at the gearbox output of a hydraulic or electric retarder (a modern truck 2500-4000); 0 = none. It brakes the driven wheels without heating the drums
		double RetarderRefRpm = 1500.0;   // rpm of the gearbox output where it reaches its full torque (below it the torque falls with the square of the speed)
		// brake heat (FHWA GSRS, FHWA-RD-79-116 1980 p. 44: the effective heat capacity hAc / K1 = 39 kJ/K per brake, K1 = 1.23 + 0.0256 V(mph) per hour): the brakes of the whole truck hold
		// BrakeThermalMassKJ per degree (6 brakes: 235), shared equally by the axles; BrakeCooling is the cooling rate at a standstill (1.23 / 3600 s), growing as 1 + v / 21.5 m/s.
		// The temperature is the lining's: no fade up to 260 C in the GSRS effectiveness tests (p. B-20); the full fade and its floor are design values (no primary number found)
		double BrakeHeatScale = 1.0;      // the heat the brakes take in is multiplied by this: the game map drops 10 times less height than the real road for the same distance (1:10 vertical), so a game descent heats the drums like the real one at 10
		double BrakeThermalMassKJ = 235.0, BrakeCooling = 3.42e-4, AmbientTemp = 25.0, FadeStartTemp = 260.0, FadeFullTemp = 450.0, MinBrakeEffectiveness = 0.3;
		// air tank (Unity AirBrakeModel)
		double AirMaxBar = 8.0, AirCompressorBarPerSec = 0.15, AirPerApplication = 0.3, AirWeakBar = 3.0;
		// trailer
		V3 Kingpin;                   // non-zero: this is a semi-trailer, the kingpin plate underside in vehicle space
		double SteerWheelbase = 5.0;  // steered axle to the middle of the other axles (Ackermann)
		double DriveRadius = 0.548;   // driven wheel radius (gearing)

		// ---- slip driveline (the Jolt / KinetiForge style model: wheel angular velocities, engine inertia, clutch, differentials, slip-ratio tyres); false = the legacy demand model
		bool bSlipDriveline = false;
		bool bTractionControl = false;    // ASR: cuts the throttle while the driven wheels spin beyond the peak of the tyre curve (a wheel that spins is at the sliding force, below the peak)
		double TcSlipTarget = 1.2, TcMinFuel = 0.2;   // the mean slip of the driven wheels the ASR holds, x the slip of the tyre's peak at this speed (1.2: 99 % of the peak force); TcMinFuel is the fuel left at the deepest cut
		bool bHillStartAssist = false;    // hold the service brake while the truck pulls away on a grade until the drive force carries the load (no roll-back while the clutch bites)
		double EngineInertia = 0.0;       // kg m^2 incl. flywheel and clutch; 0 = derived from RevUpTime
		double WheelInertia = 22.0;       // kg m^2 per single wheel with its brake drum; a dual wheel (tyre width over 0.5 m) counts double
		double ClutchStrength = 0.0;      // N m per rad/s of slip when locked; 0 = the peak torque
		double ClutchCapacity = 1.35;     // clutch torque capacity, times the peak torque
		double TyrePeakSlipLong = 0.11;   // slip ratio of the peak longitudinal force
		double TyrePeakSlipLat = 0.315;   // tan(slip angle) of the peak lateral force (17.5 degrees)
		double TyreCLong = 1.5, TyreCLat = 1.5;  // curve shape (sliding force = sin(C pi/2) of the peak: 0.71)
		double TyreRelaxation = 0.5;      // m, lateral relaxation length (0 = none)
		double TyreSlipFloor = 1.0;       // m/s, speed under which the slip denominators stop shrinking

		// ---- impact guard (a hit must not launch the truck): the wheels are rays, not shapes, so a curb, parapet or rock the wheel ray lands on used to push the truck up through the bump stop
		bool bImpactGuard = true;
		double BumpMargin = 0.10;         // m, a ray surface higher than the top of the travel by more than this is an obstacle (the body shapes meet it), not ground
		double BumpMarginSlow = 0.45;     // m, the margin of a truck that creeps (under 2 m/s): wider than the clearance of the low body shapes, so the springs always reach a truck that rests on them
		double LedgeStep = 0.2;           // m, a surface the margin rule would reject is a ledge only when it is this much higher than the ground the wheel last stood on (else it is the same road under a pitched or rolled body)
		double SpringForceCap = 5.0;     // peak force of one spring, times the static load of the wheel
		double LaunchSpeedCap = 2.0;      // m/s, upward speed along the ground normal while wheels touch the ground; the part above it is pushed back at once
		double TandemBeamTravel = 0.18;   // m: two neighbouring axles that are not steered (a 6x4's rear tandem, a trailer's tandem) share the load of a side through a balance beam (walking beam, trunnion bogie,
		                                  // linked air springs); each wheel may sit this far above or below the beam's pivot before the beam stops (0.36 m between the two wheels). 0 = one spring per axle
		double LockEngageTime = 0.5;      // s, the air cylinder of a differential lock fills (memory: 0.3-1 s)
		double LockSyncRadS = 4.0;        // rad/s, the dog clutch goes in only while the two sides it couples turn within this of each other
		double LockMaxSpeed = 11.0;       // m/s (40 km/h), above it the locks drop out and do not go in (memory: driver handbooks; trucks with a speed interlock)
	};

	/** The unsprung mass of the wheels of one axle (kg per wheel): a dual wheel carries 1.6 x the mass of a single one. 0 without wheel hop. */
	inline double WheelUnsprungKg(const Spec& S, const AxleSpec& A) { return (S.UnsprungMassKg > 0.0 && S.bSlipDriveline) ? S.UnsprungMassKg * (A.TyreWidth > 0.5 ? 1.6 : 1.0) : 0.0; }

	/** The unsprung mass of the whole vehicle (kg). The physics body of a vehicle with wheel hop weighs its total mass minus this: the wheels are their own masses in the model. */
	inline double UnsprungTotalKg(const Spec& S)
	{
		double T = 0.0;
		for (const AxleSpec& A : S.Axles) T += 2.0 * WheelUnsprungKg(S, A);
		return T;
	}

	/** The mass override of a physics hull with welded collision shapes that gives the body TargetKg in total. TotalNowKg / HullNowKg: the body's mass and the hull's override as measured now. */
	inline double HullMassForTotal(double TargetKg, double TotalNowKg, double HullNowKg)
	{
		const double Target = std::isfinite(TargetKg) ? std::max(1.0, TargetKg) : 1.0;
		if (!std::isfinite(TotalNowKg) || !std::isfinite(HullNowKg)) return Target;
		const double Welded = std::max(0.0, TotalNowKg - HullNowKg);           // what the welded shapes add (Unreal: (volume x density)^0.75 each, the hull's override covers only its own shape)
		return std::max({ 1.0, 0.25 * Target, Target - Welded });              // welded shapes heavier than 3/4 of the target: the hull keeps a quarter and the total is over (the caller logs it)
	}

	/** The ride and the gearbox of the Unity truck the producer liked (2026-10-24 "do everything like our Unity project"): long-travel leaf-spring suspension (0.28 m), damping well above the proof-sprint
	 *  numbers (the Unity truck sat at a damping ratio of about 0.55 and settled in one bounce), a body that rolls with the lateral acceleration (anti-roll bars cut to half), a slow gear change.
	 *  Applied over the per-axle numbers of the asset; a value of 0 leaves the asset's own number. The UHtsVehicleSpec property of the same name carries the numbers into the game. */
	struct FeelProfile
	{
		double Travel = 0.28;
		double DampingBump = 0.45, DampingRebound = 0.6;
		double AntiRollScale = 0.2;
		double ShiftTime = 0.9;
	};

	inline void ApplyFeel(Spec& S, const FeelProfile& F)
	{
		for (AxleSpec& A : S.Axles)
		{
			if (F.Travel > 0.0) A.Travel = F.Travel;
			if (F.DampingBump > 0.0) A.DampingBump = F.DampingBump;
			if (F.DampingRebound > 0.0) A.DampingRebound = F.DampingRebound;
			if (F.AntiRollScale > 0.0) A.AntiRoll *= F.AntiRollScale;
		}
		if (F.ShiftTime > 0.0 && S.bHasEngine) S.ShiftTime = F.ShiftTime;
	}

	// the driver's transfer-box request (DriverInput::RangeRequest) and the rule for it: a box without a synchroniser changes range at a stop or a walking pace with the clutch open; a request over
	// ShiftMaxMs is refused (VehicleOut::bRangeRefused, the HUD's STOP TO CHANGE RANGE), it is not kept for later
	namespace TransferRange
	{
		constexpr int32_t None = 0, High = 1, Low = 2, Toggle = 3;
		constexpr double ShiftMaxMs = 0.5;
		constexpr double RefusedHoldS = 0.25;        // the refusal stays on the output this long, so a reader at the frame rate sees a one-step refusal
	}

	// the player's three ways to drive the gearbox (the head for the producer, 2026-10-27; the setting gameplay.gearbox_mode and the HUD's T keep this order). ApplyTransmission puts a mode into the input
	enum class TransmissionMode : int32_t
	{
		Automatic = 0,   // the automatic box: no gear keys, no clutch
		Manual = 1,      // the driver shifts up / down, the clutch is automated (the AMT's shift time, rev-matched, a smooth launch): it never stalls, never grinds
		PureReal = 2,    // the driver's clutch pedal for the start, every shift and moving off: it stalls, grinds, over-revs and heats (HtsVehClutch.h)
	};

	struct DriverInput
	{
		double Throttle = 0.0;        // 0..1
		double Brake = 0.0;           // 0..1 service brake pedal (a trailer gets the tractor's pedal: the brake line)
		double Steer = 0.0;           // -1..1, + = right
		bool bParkingBrake = true;
		bool bAutomatic = true;
		double Clutch = 0.0;          // the clutch pedal of the MANUAL gearbox, 0 = up .. 1 = on the floor (HtsVehClutch.h: the bite at 0.6, free from 0.65); the automatic gearbox ignores it
		bool bClutchPedal = false;    // the driver works the clutch (the player's manual gearbox): the pedal alone couples the engine, a shift needs it, the engine can stall. false = the automated clutch
		                              // (the automatic, the tests' held gears): it closes and opens by itself, the pedal only cuts the drive
		int32_t EngineBrakeLevel = 0; // 0 = off .. spec levels
		bool bAutoEngineBrake = true; // the exhaust brake comes on with the brake pedal
		int32_t ShiftRequest = 0;     // +1 up / -1 down, consumed by the caller after the step
		int32_t ForceGear = INT32_MIN;// tests: put it in this gear now (consumed by the caller)
		int32_t GearRequest = INT32_MIN; // PureReal: the H-shifter's gate (-1 R, 0 N, 1..N), consumed by the caller after the step: out to neutral always goes, into a gear needs the clutch past
		                              // Clutch::FreeFrom (else a clash, GrindCount), reverse only under 1 m/s; the synchroniser takes Clutch::SyncS. Automatic and Manual ignore it
		bool bDiffLock = false;       // locks the left / right differentials of the driven axles (slip driveline)
		bool bInterAxleLock = false;  // locks the differential between the driven axles (slip driveline)
		int32_t RangeRequest = TransferRange::None;  // the driver's transfer-box request (TransferRange: High, Low, Toggle), consumed by the caller after the step; High and Low may be held
		bool bStarter = false;        // the starter motor turns the stopped engine to about half the idle (no fuel yet: the cranking before the engine catches)
		bool bIgnition = true;        // false: the fuel is cut and the idle governor is off, the engine runs down and stops; true again: the starter turns it to idle (slip driveline)
		double AltitudeM = 0.0;       // real altitude above sea level, m: the thin air derates the engine and thins the drag
		double RetarderLevel = 0.0;   // 0..1, the retarder lever (with bAutoEngineBrake it also comes in at full with the brake pedal)
		V3 Wind;                      // the wind over the road, world m/s (a gust on a pass): the relative air speed of the body, with Spec::SideDragArea
	};

	/** Puts a transmission mode into the driver's input (the one place the pawn needs): the automatic box, the automated clutch or the driver's pedal, which is let up outside PureReal. A value
	 *  that is none of the three (a broken setting) is Manual, the player's default. */
	inline void ApplyTransmission(DriverInput& In, TransmissionMode M)
	{
		In.bAutomatic = M == TransmissionMode::Automatic;
		In.bClutchPedal = M == TransmissionMode::PureReal;
		if (!In.bClutchPedal) In.Clutch = 0.0;
	}
	inline TransmissionMode TransmissionOf(const DriverInput& In) { return In.bAutomatic ? TransmissionMode::Automatic : In.bClutchPedal ? TransmissionMode::PureReal : TransmissionMode::Manual; }

	struct WheelOut
	{
		bool bContact = false;
		double Compression = 0.0;     // m, 0 = fully extended
		double SteerRad = 0.0;
		double SpinAngle = 0.0;       // rad, accumulated
		double Load = 0.0;            // N
		double SlipAngle = 0.0;       // rad
		bool bLocked = false;
		bool bSpinning = false;
		int32_t Surface = -1;         // the ground's surface id under the wheel (GroundHit::Surface of its middle trace; the road rumble), -1 off the ground
	};

	struct VehicleOut
	{
		std::vector<WheelOut> Wheels;
		double SpeedMs = 0.0;         // along the body, + = forward
		double EngineRpm = 0.0;
		int32_t Gear = 0;             // -1 R, 0 N, 1..
		bool bShifting = false;
		double DriveN = 0.0, BrakeN = 0.0, ResistN = 0.0;
		double GradePct = 0.0;
		double BrakeApplied = 0.0;
		double BrakeDemand = 0.0;     // the service-brake demand of this step, 0..1 (the pedal that brakes in the gear's direction, or the hill-start hold): what the trailer control valve passes on
		bool bWheelspin = false, bLocked = false, bEngineBrake = false;
		bool bGradeHold = false;      // the automatic holds its gear on a climb: an upshift the engine speed asked for is refused, the next gear would not hold the grade (latched 1 s; the HUD's HOLD)
		bool bKickdown = false;       // the automatic kicked down in the last second (the floor or a lost speed on a climb, the full-pedal kickdown; the HUD's KICKDOWN)
		int32_t GroundedWheels = 0;
		double MassKg = 0.0;
		double SimTime = 0.0;
		double LastDt = 0.0;
		int64_t Steps = 0;
		V3 AngVelLocal;               // rad/s in body axes (x roll, y pitch, z yaw) at the last step
		V3 AccelLocal;                // m/s^2 in body axes at the last step
		V3 AccelLocalSmooth;          // the same, smoothed on every step (0.12 s): what the cab sway and the head read once a frame (D-SMOOTH1)
		double ClutchSlipRpm = 0.0;   // engine rpm minus the rpm the wheels impose (slip driveline)
		double BrakeTempMax = 0.0;    // hottest axle, degrees C
		double BrakeEffectiveness = 1.0;  // of the most faded axle, 1 = cold
		double AirBar = 0.0;
		double WheelOmegaMax = 0.0;   // largest driven wheel angular velocity, rad/s (slip driveline)
		double TractionControl = 1.0; // share of the throttle the traction control lets through (1 = not acting)
		double StabilityIntervention = 0.0; // 0..1, the strongest of the roll and yaw stability controls this step (for the HUD and the tests)
		double EscOver = 0.0, EscUnder = 0.0;
		double SelfAligningNm = 0.0;        // torque of the road on the steering of the steered axles about their kingpins, N m: + = pulls towards a right turn, it opposes the steering (a right turn gives a negative value)
		double DrivenSlip = 0.0;      // mean slip speed of the driven wheels in contact, m/s
		bool bHillHold = false;        // the hill-start hold has the service brake on this step
		double SpringBrakeShare = 0.0; // 0..1, the share of the spring (parking) brake force applied: 1 with the switch on, rising as the air falls from 3.1 to 1.4 bar with it off
		bool bSpringBrakeOn = false;   // the spring brakes hold (share over a half): the switch, or the air ran low
		bool bParkingBrake = false;    // the driver's parking-brake switch
		bool bLowRange = false;        // the transfer box is in low range
		bool bLowRangeAuto = false;    // ... put in by the automatic for a start the high range could not pull (the driver had not asked for low)
		bool bRangeRefused = false;    // a range request was refused in the last TransferRange::RefusedHoldS: the truck rolled
		bool bDiffLockIn = false, bInterAxleLockIn = false;   // the dog clutches of the locks are in (the driver asked, the cylinder filled, the sides turned together, under LockMaxSpeed)
		// the engine and the driver's clutch (slip driveline; HtsVehClutch.h). The counts only grow: a reader compares them with the last value it saw (one event each)
		bool bEngineRunning = false;  // the engine runs on its own fuel (caught, not stalled, the ignition on)
		bool bStalled = false;        // the engine stalled and stays dead until the starter turns it (DriverInput::bStarter) or the ignition goes off
		int32_t StallCount = 0;       // stalls so far (the HUD's ENGINE STALLED, the stall's sound)
		int32_t GrindCount = 0;       // gear changes refused with a clash so far: the clutch not down, reverse while rolling (the grind's sound)
		bool bOverRev = false;        // the engine is over its redline (the fuel is cut; the wheels drive it): the warning
		double EngineDamage = 0.0;    // 0..1, over-speed damage of the engine so far (over Clutch::DamageFraction x the redline)
		double ClutchTempC = 25.0;    // degrees C of the clutch's faces
		bool bClutchSmoke = false;    // the facing is hot enough to smell and smoke (the smoke session's hook, the HUD's warning)
		double ClutchWear = 0.0;      // 0..1, the glaze of an overheated facing: it carries less torque for good
		double ClutchSlipKW = 0.0;    // kW the slipping clutch turns into heat this step (the slip's sound, the launch)
	};

	/** The rigid body the vehicle acts on, in world space, SI. */
	struct BodyState
	{
		V3 Origin;                    // vehicle origin (on the ground under the vehicle at rest)
		V3 Com;                       // centre of mass
		Mat3 R;                       // vehicle axes in world space
		V3 V;                         // velocity of the centre of mass
		V3 W;                         // angular velocity, world, rad/s
		double Mass = 10000.0;
	};

	/** One ground query result along a segment (distance from the segment's start). */
	struct GroundHit
	{
		double Dist = 0.0;
		V3 Point;
		V3 Normal = V3(0, 0, 1);
		double Mu = 1.0;              // friction multiplier of the surface (1 = dry asphalt)
		double RollMul = 1.0;         // rolling resistance multiplier of the surface
		int32_t Surface = 0;
	};

	/** First hit of the segment From -> To; false when nothing is hit. Called from the physics thread: no Unreal object may be touched by it except plain queries. */
	using GroundFn = std::function<bool(const V3& From, const V3& To, GroundHit& Out)>;

	/** Force on the body (world, N) and torque about its centre of mass (world, N m). */
	struct ForceTorque
	{
		V3 Force;
		V3 Torque;
	};
}
