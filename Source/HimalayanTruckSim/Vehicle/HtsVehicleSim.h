// HtsVehicleSim: the Unreal glue of the vehicle core (Vehicle/Core, plain C++): one truck's or trailer's wheels, suspension, tyres and drivetrain, stepped on the
// physics thread every Chaos step (UHtsVehiclePhysicsSubsystem). Real units inside (m, kg, N); Chaos units (cm) only here, at the body handle and the traces.
// The model itself lives in HtsVeh::Vehicle and is tested without Unreal (Tests/VehicleCore); this class copies the spec, reads the Chaos body, asks the world for the
// ground, applies the force and torque that come back.
// Threads: the game thread writes FHtsDriverInput and reads FHtsVehicleOutput through a lock; everything else is physics-thread state. No UObject is touched on the physics
// thread: the ignored actors are plain ids taken on the game thread, the spec is copied once.
#pragma once

#include "CoreMinimal.h"
#include "PhysicsProxy/SingleParticlePhysicsProxyFwd.h"
#include "Vehicle/HtsVehicleSpec.h"
#include "Vehicle/Core/HtsVehVehicle.h"
#include "Vehicle/Core/HtsVehCoupling.h"
#include "Vehicle/Core/HtsVehGrip.h"

class UWorld;
class AActor;
class UPhysicalMaterial;

struct FHtsDriverInput
{
	float Throttle = 0.f;          // 0..1
	float Brake = 0.f;             // 0..1 service brake pedal (a trailer gets the tractor's pedal: the brake line)
	float Steer = 0.f;             // -1..1, + = right
	bool bParkingBrake = true;
	bool bAutomatic = true;
	float Clutch = 0.f;            // the clutch pedal of the manual gearbox, 0 = up .. 1 = on the floor (the pawn: HtsVeh::Clutch::Pedal from Left Shift / left bumper, or a pad's analogue axis)
	bool bClutchPedal = false;     // the driver works the clutch (the player's manual gearbox): the pedal alone couples the engine, shifts need it, the engine can stall; false = the automated clutch
	int32 EngineBrakeLevel = 0;    // 0 = off .. spec levels
	bool bAutoEngineBrake = true;  // the exhaust brake comes on with the brake pedal (ETS2 option)
	int32 ShiftRequest = 0;        // +1 up / -1 down, consumed once by the physics thread
	int32 ForceGear = INT32_MIN;   // tests: put it in this gear now
	int32 GearRequest = INT32_MIN; // Pure real: the H-shifter's gate (-1 R, 0 N, 1..N), consumed once by the physics thread (HtsVeh::DriverInput::GearRequest)
	bool bDiffLock = false;        // locks the left / right differentials of the driven axles (slip driveline)
	bool bInterAxleLock = false;   // locks the differential between the driven axles (slip driveline)
	int32 RangeRequest = 0;        // the driver's transfer-box request, HtsVeh::TransferRange: 1 high, 2 low, 3 toggle; consumed once by the physics thread; taken under 0.5 m/s, else refused (bRangeRefused)
	bool bIgnition = true;         // false: the engine runs down and stops (slip driveline); true: the fuel is on and the idle governor holds the engine
	float AltitudeM = 0.f;         // real altitude above sea level (game height x the vertical scale of the map): the thin air derates the engine
	FVector Wind = FVector::ZeroVector;   // the wind over the road, world m/s (the weather sets it): the relative air speed of the body, the crosswind
	bool bStarter = false;         // the starter motor cranks the stopped engine (no fuel yet)
	HtsVeh::GripEnv Grip;          // the weather on the road under the truck (UHtsWorldStateSubsystem::GripAt, sampled on the game thread): the wheels' grip = the surface under each wheel x this (Core/HtsVehGrip.h)
};

struct FHtsWheelOutput
{
	bool bContact = false;
	float Compression = 0.f;       // m, 0 = fully extended
	float SteerRad = 0.f;
	float SpinAngle = 0.f;         // rad, accumulated
	float Load = 0.f;              // N
	float SlipAngle = 0.f;         // rad
	bool bLocked = false;
	bool bSpinning = false;
	int32 Surface = -1;            // the ground's surface id under the wheel (HtsVeh::Surface), -1 off the ground (the road rumble)
};

struct FHtsVehicleOutput
{
	TArray<FHtsWheelOutput> Wheels;
	float SpeedMs = 0.f;           // along the body, + = forward
	float EngineRpm = 0.f;
	int32 Gear = 0;                // -1 R, 0 N, 1..
	bool bShifting = false;
	float DriveN = 0.f, BrakeN = 0.f, ResistN = 0.f;
	float GradePct = 0.f;
	float BrakeApplied = 0.f;
	float BrakeDemand = 0.f;       // the service-brake demand (the pedal that brakes in the gear's direction, or the hill hold): what the trailer's brake line carries
	bool bWheelspin = false, bLocked = false, bEngineBrake = false;
	bool bGradeHold = false;       // the automatic holds its gear on a climb (HtsVeh::VehicleOut::bGradeHold, latched 1 s): the HUD's HOLD
	bool bKickdown = false;        // the automatic kicked down in the last second: the HUD's KICKDOWN
	int32 GroundedWheels = 0;
	float MassKg = 0.f;
	float SelfAligningNm = 0.f;    // torque of the road on the steered axles about their kingpins, N m (+ = towards a right turn): the pull that brings the wheel back
	double SimTime = 0.0;
	float LastDt = 0.f;
	float StepMs = 0.f;                          // physics-thread time of one sim step (moving average), ms: the 18 wheel traces and the core
	int64 Steps = 0;
	FVector AngVelLocal = FVector::ZeroVector;   // rad/s in body axes (x roll, y pitch, z yaw) at the last step
	FVector AccelLocal = FVector::ZeroVector;    // m/s^2 in body axes at the last step
	FVector AccelLocalSmooth = FVector::ZeroVector;   // the same, smoothed on every step (0.12 s): the cab sway and the head read it once a frame (D-SMOOTH1)
	float ClutchSlipRpm = 0.f;                   // engine rpm minus the rpm the wheels impose (slip driveline)
	float BrakeTempMax = 0.f;                    // hottest axle, degrees C
	float BrakeEffectiveness = 1.f;              // of the most faded axle, 1 = cold
	float AirBar = 0.f;
	float SpringBrakeShare = 0.f;  // 0..1, the share of the spring (parking) brake force applied: 1 with the switch on, rising as the air falls from 3.1 to 1.4 bar with it off
	bool bSpringBrakeOn = false;   // the spring brakes hold: the switch, or the air ran low (the HUD's SPRING BRAKES ON)
	bool bParkingBrake = false;    // the driver's parking-brake switch as the core saw it
	bool bLowRange = false;        // the transfer box is in low range (the HUD's L)
	bool bLowRangeAuto = false;    // ... put in by the automatic for a start the high range could not pull (the HUD's LOW RANGE)
	bool bRangeRefused = false;    // a range request was refused in the last 0.25 s: the truck rolled (the HUD's STOP TO CHANGE RANGE)
	bool bDiffLockIn = false;      // the dog clutch of the cross-axle locks is in (asked for, the cylinder filled, the sides turned together, under the lock's top speed): the lamp
	bool bInterAxleLockIn = false; // the same for the lock between the driven axles
	// the engine and the driver's clutch (HtsVeh::VehicleOut; the counts only grow: a reader compares them with the last value it saw)
	bool bEngineRunning = false;   // the engine runs on its own fuel
	bool bStalled = false;         // stalled: dead until the starter turns it or the key goes off (the HUD's ENGINE STALLED)
	int32 StallCount = 0;          // stalls so far (the pawn turns the key off on a new one; the stall's sound)
	int32 GrindCount = 0;          // gear changes refused with a clash so far (the grind's sound)
	bool bOverRev = false;         // over the redline, the wheels drive the engine (the warning)
	float EngineDamage = 0.f;      // 0..1, over-speed damage so far
	float ClutchTempC = 25.f;      // degrees C of the clutch's faces
	bool bClutchSmoke = false;     // hot enough to smell and smoke (the smoke session's hook, the HUD's warning)
	float ClutchWear = 0.f;        // 0..1, the glaze of an overheated facing
	float ClutchSlipKW = 0.f;      // kW the slipping clutch turns into heat (the slip's sound)
	float TractionControl = 1.f;                 // share of the throttle the traction control lets through (1 = not acting)
	bool bSlipDriveline = false;                 // which model is running
};

class HIMALAYANTRUCKSIM_API FHtsVehicleSim
{
public:
	/** DrivelineMode: -1 = what the spec says, 0 = the old demand model, 1 = the slip model (a vehicle without an engine always runs the old one). */
	explicit FHtsVehicleSim(const UHtsVehicleSpec& InSpec, int32 DrivelineMode = -1);

	/** The spec asset as plain numbers for the core. */
	static HtsVeh::Spec ToCoreSpec(const UHtsVehicleSpec& Spec, int32 DrivelineMode = -1);

	// ---------------------------------------------------------------- game thread
	void SetProxy(Chaos::FSingleParticlePhysicsProxy* InProxy) { Proxy = InProxy; }
	/** Actors the wheel traces ignore (their ids are taken here, on the game thread). */
	void SetIgnoredActors(const TArray<const AActor*>& Actors);
	/** Mass the springs are sized for (kg) and the centre of gravity (m, vehicle space). */
	void SetMassLayout(float MassKg, const FVector& CogLocal);
	/** Extra static load on this vehicle (a trailer's kingpin on the fifth wheel), N at a vehicle-space x (m). */
	void SetExternalLoad(float Newtons, float XLocal);
	/** The trailer this tractor pulls (off until called): after every step the physics thread joins the two Chaos bodies at the fifth wheel (FifthLocal, this vehicle's space, m) and the trailer's kingpin
	 *  (KingpinLocal, the trailer's space, m) with the ball joint of Core/HtsVehCoupling.h, in the order the tests run it (Test_Coupling.cpp). Only a weak reference is kept. */
	void SetTrailer(const TSharedPtr<FHtsVehicleSim, ESPMode::ThreadSafe>& InTrailer, const FVector& FifthLocal, const FVector& KingpinLocal);
	void ClearTrailer();
	void PushInput(const FHtsDriverInput& In);
	/** Which physical materials mean which surface of the grip table: the loaded PM_HTS_<Kind> materials (and any material whose name says its kind, Core/HtsVehGrip.h SurfaceOfMaterialName), read by pointer on the
	 *  physics thread without touching the objects. Game thread, every second or two and after a level load; a wheel hit on any other material is dry asphalt. Returns how many materials were registered. */
	static int32 RefreshSurfaceMap();
	/** The surface the wheel traces see for a physical material right now (the table of RefreshSurfaceMap; dry asphalt when unknown). Safe from any thread; the pointer is only compared. */
	static HtsVeh::Surface SurfaceOfPhysMaterial(const UPhysicalMaterial* Material);
	/** The body was put somewhere else (recovery, reset upright): the wheels forget where they were anchored. */
	void RequestTeleport(float SpeedMs = 0.f);       // SpeedMs: the vehicle was thrown onto the road at this speed (a test hook): the wheels turn with it
	FHtsVehicleOutput ReadOutput() const;

	int32 NumWheels() const { return NumWheelsCached; }
	bool UsesSlipDriveline() const { return bSlip; }
	/** The mass of all wheels together when wheel hop is on (the body of the truck is its total mass minus this), else 0. */
	float UnsprungTotalKg() const { return static_cast<float>(HtsVeh::UnsprungTotalKg(Core.GetSpec())); }
	/** Hub at rest (half travel), vehicle space, m. */
	FVector HubRestLocal(int32 Wheel) const;
	float WheelRadius(int32 Wheel) const;
	/** Suspension travel of the wheel's axle as the sim uses it (the asset's number with the feel profile over it), m. */
	float TravelOf(int32 Wheel) const { const auto& Ax = Core.GetSpec().Axles; return Ax.empty() ? 0.f : static_cast<float>(Ax[FMath::Min<int32>(Wheel / 2, static_cast<int32>(Ax.size()) - 1)].Travel); }

	// ---------------------------------------------------------------- physics thread
	void Step_PT(UWorld* World, float Dt);
	/** After every sim has stepped (the same physics step): the joint with the trailer, if there is one. */
	void Couple_PT(float Dt);

	/** Full-throttle torque (Nm) at an rpm. */
	float MaxTorque(float Rpm) const { return static_cast<float>(Core.MaxTorque(Rpm)); }
	float Ratio(int32 Gear) const { return static_cast<float>(Core.Ratio(Gear)); }

private:
	HtsVeh::Vehicle Core;
	int32 NumWheelsCached = 0;
	Chaos::FSingleParticlePhysicsProxy* Proxy = nullptr;

	mutable FCriticalSection Lock;
	FHtsDriverInput Input;
	FHtsVehicleOutput Output;
	TArray<uint32> IgnoredIds;

	// mass layout (set from the game thread, applied by the physics thread under Lock)
	bool bLayoutDirty = false;
	double LayoutMass = 10000.0;
	FVector LayoutCog = FVector(0, 0, 1);
	bool bExternalDirty = false;
	double ExternalLoadN = 0.0, ExternalLoadX = 0.0;
	TWeakPtr<FHtsVehicleSim, ESPMode::ThreadSafe> TrailerSim;      // under Lock
	HtsVeh::V3 JointFifth, JointKingpin;                           // under Lock

	/** The last Step_PT as the joint needs it (physics thread only): the body before the step, and the force and torque of the vehicle. */
	struct FStepCache
	{
		bool bValid = false;
		HtsVeh::JointBody Body;
		HtsVeh::V3 Origin;
		HtsVeh::Mat3 Axes;
		HtsVeh::V3 Force, Torque;
	};
	FStepCache Cache;

	bool bTeleportPending = false;
	float TeleportSpeed = 0.f;
	float StepMsAvg = 0.f;
	bool bSlip = false;
};
