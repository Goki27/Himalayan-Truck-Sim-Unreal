// HtsVehicleSim: one truck's or trailer's wheels, suspension, tyres and drivetrain, stepped on the physics thread every
// Chaos step (UHtsVehiclePhysicsSubsystem). Real units inside (m, kg, N); Chaos units (cm) only at the body handle.
// Same split as the Unity game (RVP: suspension + side grip; TruckController: drivetrain), but forces only - no
// acceleration-mode lever-arm terms (the Unity trailer bug, BENCHMARKS 2b).
// Threads: the game thread writes FHtsDriverInput and reads FHtsVehicleOutput through a lock; everything else is
// physics-thread state.
#pragma once

#include "CoreMinimal.h"
#include "PhysicsProxy/SingleParticlePhysicsProxyFwd.h"
#include "Vehicle/HtsVehicleSpec.h"

class UWorld;
class AActor;

struct FHtsDriverInput
{
	float Throttle = 0.f;          // 0..1
	float Brake = 0.f;             // 0..1 service brake pedal (a trailer gets the tractor's pedal: the brake line)
	float Steer = 0.f;             // -1..1, + = right
	bool bParkingBrake = true;
	bool bAutomatic = true;
	int32 EngineBrakeLevel = 0;    // 0 = off .. spec levels
	bool bAutoEngineBrake = true;  // the exhaust brake comes on with the brake pedal (ETS2 option)
	int32 ShiftRequest = 0;        // +1 up / -1 down, consumed once by the physics thread
	int32 ForceGear = INT32_MIN;   // tests: put it in this gear now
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
	bool bWheelspin = false, bLocked = false, bEngineBrake = false;
	int32 GroundedWheels = 0;
	float MassKg = 0.f;
	double SimTime = 0.0;
	float LastDt = 0.f;
	int64 Steps = 0;
	FVector AngVelLocal = FVector::ZeroVector;   // rad/s in body axes (x roll, y pitch, z yaw) at the last step
	FVector AccelLocal = FVector::ZeroVector;    // m/s^2 in body axes at the last step
};

/** The spec numbers the physics thread needs, copied once (the UObject is never touched off the game thread). */
struct FHtsSpecCopy
{
	bool bHasEngine = true;
	float TyreGrip = 0.8f, LoadSensitivity = 0.1f, SlipB = 10.f, SlipC = 1.6f, RollingResistance = 0.008f, DragArea = 8.5f;
	float PeakTorqueNm = 2305.f, Horsepower = 475.f; bool bTurbo = true;
	float IdleRpm = 600.f, PeakTorqueRpm = 1200.f, RatedRpm = 1800.f, RedlineRpm = 2100.f;
	float IdleTorqueFraction = 0.72f, FrictionTorqueFraction = 0.12f, RevUpTime = 1.5f, TurboLag = 0.8f, TurboOffTorque = 0.65f;
	TArray<float> GearRatios;
	float ReverseRatio = 12.08f, FinalDrive = 4.1f, DrivetrainEfficiency = 0.88f, ShiftTime = 1.f;
	float UpshiftRpm = 1700.f, UpshiftRpmLight = 1350.f, DownshiftRpm = 1050.f, ClutchEngageRpm = 900.f;
	int32 StartGear = 2; float GovernorKmh = 80.f;
	float MaxBrakeDecelG = 0.43f, BrakeApplyTime = 0.45f; bool bABS = false; float ParkingBrakeG = 0.3f;
	int32 EngineBrakeLevels = 3; float ExhaustBrakeTorqueFraction = 0.75f;
	FVector Kingpin = FVector::ZeroVector;
	float SteerWheelbase = 5.f;
	float DriveRadius = 0.548f;    // driven wheel radius (gearing)
};

class HIMALAYANTRUCKSIM_API FHtsVehicleSim
{
public:
	explicit FHtsVehicleSim(const UHtsVehicleSpec& InSpec);

	// ---------------------------------------------------------------- game thread
	void SetProxy(Chaos::FSingleParticlePhysicsProxy* InProxy) { Proxy = InProxy; }
	void SetIgnoredActors(const TArray<const AActor*>& Actors);
	/** Mass the springs are sized for (kg) and the centre of gravity (m, vehicle space). */
	void SetMassLayout(float MassKg, const FVector& CogLocal);
	/** Extra static load on this vehicle (a trailer's kingpin on the fifth wheel), N at a vehicle-space x (m). */
	void SetExternalLoad(float Newtons, float XLocal);
	void PushInput(const FHtsDriverInput& In);
	FHtsVehicleOutput ReadOutput() const;
	const FHtsSpecCopy& Spec() const { return S; }

	int32 NumWheels() const { return Wheels.Num(); }
	/** Hub at rest (half travel), vehicle space, m. */
	FVector HubRestLocal(int32 Wheel) const;
	float WheelRadius(int32 Wheel) const;

	// ---------------------------------------------------------------- physics thread
	void Step_PT(UWorld* World, float Dt);

	/** Full-throttle torque (Nm) at an rpm (Unity TruckController.MaxTorque). */
	float MaxTorque(float Rpm) const;
	float Ratio(int32 Gear) const;

private:
	struct FWheel
	{
		int32 Axle = 0;
		float Side = 1.f;           // -1 left, +1 right
		float Compression = 0.f;
		bool bContact = false;
		bool bAnchor = false;
		FVector Anchor = FVector::ZeroVector;   // m, world: where the tyre's contact patch sticks at low speed
		float SpinAngle = 0.f;
		float SteerRad = 0.f;
		float Load = 0.f;
		float SlipAngle = 0.f;
		bool bLocked = false, bSpinning = false;
		// per-step scratch
		FVector Point = FVector::ZeroVector, Normal = FVector::UpVector;
		float StaticLoad = 0.f;
	};

	void ComputeStaticLoads();
	void BeginShift(int32 To, float SpeedMs);
	void AutoShift(float Fuel, float Rpm, bool bEngaged, float ResistN, float MassKg, float SpeedMs, float BrakePedal);
	float PullAt(int32 G, float Rpm) const;

	TArray<FHtsAxle> Axles;
	FHtsSpecCopy S;
	TArray<FWheel> Wheels;
	Chaos::FSingleParticlePhysicsProxy* Proxy = nullptr;

	mutable FCriticalSection Lock;
	FHtsDriverInput Input;
	FHtsVehicleOutput Output;
	TArray<const AActor*> Ignored;

	// mass layout (set from the game thread, read on the physics thread under Lock)
	float LayoutMass = 10000.f;
	FVector LayoutCog = FVector(0, 0, 1);
	float ExternalLoadN = 0.f, ExternalLoadX = 0.f;
	bool bLoadsDirty = true;

	// drivetrain state (physics thread)
	int32 Gear = 2;
	float ShiftTimer = 0.f, SinceShift = 10.f;
	float EngineRpm = 600.f;
	float TurboBoost = 0.f;
	float BrakeApplied = 0.f;
	float FuelSmooth = 0.f, ResistSmooth = 0.f, AccelAvg = 0.f, LastSpeed = 0.f;
	float StopTimer = 0.f;
	double SimTime = 0.0;
	int64 Steps = 0;
	FVector LastVel = FVector::ZeroVector;
};
