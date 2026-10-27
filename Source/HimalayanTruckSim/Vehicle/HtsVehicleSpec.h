// HtsVehicleSpec: every tuning number of one truck or trailer, in real units (metres, kg, N, Nm, rpm), as an
// artist-editable data asset. Ported from the Unity TruckSpec / TruckDef / trailer report (D:\HimalayanTruckSim).
// Axes are the vehicle's own: X forward, Y right, Z up, origin on the ground under the vehicle (a trailer's origin is
// on the kingpin in plan view). The C++ factories build the proof-sprint vehicles when no asset is assigned.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "HtsVehicleSpec.generated.h"

/** One axle: two wheel contacts (a dual wheel is one wide contact). */
USTRUCT(BlueprintType)
struct FHtsAxle
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Axle", meta = (Units = "m", ToolTip = "Axle position along the vehicle, metres forward of the origin."))
	float X = 0.f;

	UPROPERTY(EditAnywhere, Category = "Axle", meta = (Units = "m", ToolTip = "Centre line to wheel centre."))
	float HalfTrack = 1.f;

	UPROPERTY(EditAnywhere, Category = "Axle", meta = (Units = "m"))
	float TyreRadius = 0.548f;

	UPROPERTY(EditAnywhere, Category = "Axle", meta = (Units = "m"))
	float TyreWidth = 0.38f;

	UPROPERTY(EditAnywhere, Category = "Axle")
	bool bSteered = false;

	UPROPERTY(EditAnywhere, Category = "Axle", meta = (ToolTip = "Engine torque reaches this axle (the rear tandem of a 6x4)."))
	bool bDriven = false;

	UPROPERTY(EditAnywhere, Category = "Axle", meta = (ToolTip = "The parking (spring) brake acts on this axle."))
	bool bParkingBrake = false;

	UPROPERTY(EditAnywhere, Category = "Axle", meta = (Units = "deg"))
	float MaxSteerDeg = 0.f;

	UPROPERTY(EditAnywhere, Category = "Suspension", meta = (Units = "m", ToolTip = "Total wheel travel; the wheel sits at half travel at rest with any load (springs follow the mass, like air suspension)."))
	float Travel = 0.24f;

	UPROPERTY(EditAnywhere, Category = "Suspension", meta = (ToolTip = "Damping ratio on compression (0 = none, 1 = critical)."))
	float DampingBump = 0.25f;

	UPROPERTY(EditAnywhere, Category = "Suspension", meta = (ToolTip = "Damping ratio on rebound."))
	float DampingRebound = 0.4f;

	UPROPERTY(EditAnywhere, Category = "Suspension", meta = (ToolTip = "Anti-roll bar stiffness as a fraction of one wheel's spring rate."))
	float AntiRoll = 0.6f;
};

UCLASS(BlueprintType)
class HIMALAYANTRUCKSIM_API UHtsVehicleSpec : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "General")
	FText DisplayName;

	UPROPERTY(EditAnywhere, Category = "General", meta = (ToolTip = "False for trailers: no engine, no driver inputs except the brake line."))
	bool bHasEngine = true;

	// ---------------------------------------------------------------- mass
	UPROPERTY(EditAnywhere, Category = "Mass", meta = (ToolTip = "Tonnes."))
	float KerbTonnes = 9.1f;

	UPROPERTY(EditAnywhere, Category = "Mass", meta = (ToolTip = "Tonnes."))
	float MaxCargoTonnes = 20.f;

	UPROPERTY(EditAnywhere, Category = "Mass", meta = (Units = "m", ToolTip = "Centre of gravity height over the road, empty."))
	float CogHeightEmpty = 1.15f;

	UPROPERTY(EditAnywhere, Category = "Mass", meta = (Units = "m", ToolTip = "Centre of gravity height over the road, at max cargo."))
	float CogHeightLoaded = 1.8f;

	UPROPERTY(EditAnywhere, Category = "Mass", meta = (Units = "m", ToolTip = "Centre of gravity along the vehicle, empty."))
	float CogXEmpty = 0.5f;

	UPROPERTY(EditAnywhere, Category = "Mass", meta = (Units = "m", ToolTip = "Centre of gravity along the vehicle, at max cargo."))
	float CogXLoaded = 0.f;

	// ---------------------------------------------------------------- collision (boxes, vehicle space)
	UPROPERTY(EditAnywhere, Category = "Collision", meta = (ToolTip = "Main body box: centre (m)."))
	FVector BodyBoxCentre = FVector(0.f, 0.f, 1.f);

	UPROPERTY(EditAnywhere, Category = "Collision", meta = (ToolTip = "Main body box: full size (m)."))
	FVector BodyBoxSize = FVector(8.f, 2.5f, 1.f);

	UPROPERTY(EditAnywhere, Category = "Collision", meta = (ToolTip = "Optional second box (cab). Zero size = none."))
	FVector CabBoxCentre = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Collision")
	FVector CabBoxSize = FVector::ZeroVector;

	// ---------------------------------------------------------------- axles and tyres
	UPROPERTY(EditAnywhere, Category = "Axles")
	TArray<FHtsAxle> Axles;

	UPROPERTY(EditAnywhere, Category = "Tyres", meta = (ToolTip = "Peak friction coefficient on dry asphalt."))
	float TyreGrip = 0.8f;

	UPROPERTY(EditAnywhere, Category = "Tyres", meta = (ToolTip = "Cornering grip falls as the load per tyre rises: mu x (1 - k (N/N0 - 1)). A truck tyre: 0.043 (TMeasy truck set)."))
	float LoadSensitivity = 0.043f;

	UPROPERTY(EditAnywhere, Category = "Tyres", meta = (ToolTip = "The same for the grip along the wheel (braking, traction): a truck tyre loses it faster with the load, 0.136 (TMeasy truck set)."))
	float LoadSensitivityLong = 0.136f;

	UPROPERTY(EditAnywhere, Category = "Tyres", meta = (ToolTip = "Side force curve stiffness (Pacejka B)."))
	float SlipB = 10.f;

	UPROPERTY(EditAnywhere, Category = "Tyres", meta = (ToolTip = "Side force curve shape (Pacejka C); peak near atan(tan(pi/2C))/B rad."))
	float SlipC = 1.6f;

	UPROPERTY(EditAnywhere, Category = "Tyres", meta = (ToolTip = "Rolling resistance coefficient."))
	float RollingResistance = 0.008f;

	UPROPERTY(EditAnywhere, Category = "Tyres", meta = (ToolTip = "Drag coefficient x frontal area, m2."))
	float DragArea = 8.5f;
	UPROPERTY(EditAnywhere, Category = "Aero", meta = (ClampMin = "0", ToolTip = "Cy x side area in m2 (a flatbed with cab about 16, a 13.6 m box about 46): the crosswind pushes with 0.5 rho x this x v2. 0 = derived from the body and cab boxes (1.2 x their side areas)."))
	float SideDragArea = 0.f;
	UPROPERTY(EditAnywhere, Category = "Tyres", meta = (ClampMin = "0", ToolTip = "Wheel hop: kg of one single wheel with its share of the axle (a truck front wheel 250-350; a dual wheel counts 1.6 x). 0 = massless wheels, the model of today. Above 0 every wheel is a mass on the suspension spring standing on a tyre spring, and the body is the total mass minus the wheels. Slip driveline only. Off in every spec until the producer decides."))
	float UnsprungMassKg = 0.f;

	// ---------------------------------------------------------------- engine (Unity TruckSpec / TruckDef)
	UPROPERTY(EditAnywhere, Category = "Engine")
	float PeakTorqueNm = 2305.f;

	UPROPERTY(EditAnywhere, Category = "Engine")
	float Horsepower = 475.f;

	UPROPERTY(EditAnywhere, Category = "Engine")
	bool bTurbo = true;

	UPROPERTY(EditAnywhere, Category = "Engine") float IdleRpm = 600.f;
	UPROPERTY(EditAnywhere, Category = "Engine") float PeakTorqueRpm = 1200.f;
	UPROPERTY(EditAnywhere, Category = "Engine") float RatedRpm = 1800.f;
	UPROPERTY(EditAnywhere, Category = "Engine") float RedlineRpm = 2100.f;
	UPROPERTY(EditAnywhere, Category = "Engine") float IdleTorqueFraction = 0.72f;
	UPROPERTY(EditAnywhere, Category = "Engine") float FrictionTorqueFraction = 0.12f;
	UPROPERTY(EditAnywhere, Category = "Engine", meta = (Units = "s")) float RevUpTime = 1.5f;
	UPROPERTY(EditAnywhere, Category = "Engine", meta = (Units = "s")) float TurboLag = 0.8f;
	UPROPERTY(EditAnywhere, Category = "Engine", meta = (ToolTip = "Share of the peak torque without boost: a turbo diesel gives 0.35-0.45 (Docs/Research/TRUCK_PHYSICS_REFERENCE.md).")) float TurboOffTorque = 0.4f;

	// ---------------------------------------------------------------- gearbox
	UPROPERTY(EditAnywhere, Category = "Gearbox")
	TArray<float> GearRatios;

	UPROPERTY(EditAnywhere, Category = "Gearbox") float ReverseRatio = 12.08f;
	UPROPERTY(EditAnywhere, Category = "Gearbox") float FinalDrive = 4.1f;
	UPROPERTY(EditAnywhere, Category = "Gearbox", meta = (ToolTip = "A two-speed transfer box: the ratio of its high range (1 = none). Every gear is multiplied by the range in use."))
	float TransferHigh = 1.f;
	UPROPERTY(EditAnywhere, Category = "Gearbox", meta = (ToolTip = "The ratio of the transfer box's low range (0 = no transfer box). It changes only at a standstill: the driver's key, or the automatic for a start the high range cannot pull."))
	float TransferLow = 0.f;
	UPROPERTY(EditAnywhere, Category = "Gearbox") float DrivetrainEfficiency = 0.88f;
	UPROPERTY(EditAnywhere, Category = "Gearbox", meta = (Units = "s")) float ShiftTime = 1.0f;
	UPROPERTY(EditAnywhere, Category = "Gearbox", meta = (Units = "s", ToolTip = "The torque gap of an AUTOMATED shift (an AMT: 0.3-0.6 s); ShiftTime stays the driver's manual shift."))
	float AutoShiftTime = 0.5f;
	UPROPERTY(EditAnywhere, Category = "Gearbox") float UpshiftRpm = 1700.f;
	UPROPERTY(EditAnywhere, Category = "Gearbox") float UpshiftRpmLight = 1350.f;
	UPROPERTY(EditAnywhere, Category = "Gearbox") float DownshiftRpm = 1050.f;
	UPROPERTY(EditAnywhere, Category = "Gearbox") float ClutchEngageRpm = 900.f;
	UPROPERTY(EditAnywhere, Category = "Gearbox") int32 StartGear = 2;
	UPROPERTY(EditAnywhere, Category = "Gearbox", meta = (Units = "km/h")) float GovernorKmh = 80.f;

	// ---------------------------------------------------------------- brakes
	UPROPERTY(EditAnywhere, Category = "Brakes", meta = (ToolTip = "Service brake at full pedal, in g of the LADEN weight (kerb + max cargo): the force of the brake hardware is fixed, so a lighter truck brakes harder until the tyres or ABS decide."))
	float MaxBrakeDecelG = 0.43f;

	UPROPERTY(EditAnywhere, Category = "Brakes", meta = (Units = "s", ToolTip = "Air brakes: time for the chambers to reach the pedal's pressure."))
	float BrakeApplyTime = 0.45f;

	UPROPERTY(EditAnywhere, Category = "Brakes") bool bABS = false;
	UPROPERTY(EditAnywhere, Category = "Brakes", meta = (ToolTip = "Roll stability control of a modern truck: near the rollover threshold the engine is cut and the service brake comes on."))
	bool bStabilityControl = false;
	UPROPERTY(EditAnywhere, Category = "Brakes", meta = (ToolTip = "Yaw stability control (ESC): an oversteering truck gets its outer front wheel braked and the engine cut, an understeering one its inner rear wheels braked. Off by default."))
	bool bYawControl = false;
	UPROPERTY(EditAnywhere, Category = "Brakes", meta = (ClampMin = "0", Units = "g", ToolTip = "The lateral acceleration the control holds, in g. 0 = derived from the half track and the centre of gravity height; a tractor that pulls a trailer needs the number of the loaded trailer (about 0.17)."))
	float RscLatG = 0.f;
	UPROPERTY(EditAnywhere, Category = "Brakes") float ParkingBrakeG = 0.3f;
	UPROPERTY(EditAnywhere, Category = "Brakes", meta = (ClampMin = "0", ClampMax = "1", ToolTip = "Load-sensing valve of an air-brake truck: how far the brake force of an empty truck is cut towards the force that matches its mass (0 = full fixed force, 1 = proportional to the load).")) float BrakeLoadSensing = 0.5f;
	UPROPERTY(EditAnywhere, Category = "Brakes") int32 EngineBrakeLevels = 3;
	UPROPERTY(EditAnywhere, Category = "Brakes") float ExhaustBrakeTorqueFraction = 0.75f;
	UPROPERTY(EditAnywhere, Category = "Brakes", meta = (ClampMin = "0", Units = "Nm", ToolTip = "Torque of a hydraulic or electric retarder on the gearbox output at its reference speed (a modern truck 2500-4000). 0 = none. It comes in with the brake pedal like the exhaust brake and heats the coolant, not the drums."))
	float RetarderMaxNm = 0.f;
	UPROPERTY(EditAnywhere, Category = "Brakes", meta = (ClampMin = "100", Units = "rpm", ToolTip = "Gearbox output speed where the retarder reaches its full torque; below it the torque falls with the square of the speed."))
	float RetarderRefRpm = 1500.f;

	// ---------------------------------------------------------------- driveline (Vehicle/Core: wheel speeds, engine inertia, clutch, differentials, slip-ratio tyres)
	UPROPERTY(EditAnywhere, Category = "Driveline", meta = (ToolTip = "True: the slip model (wheel angular speeds, engine inertia, a clutch with a torque limit, differentials that can be locked, slip-ratio tyres, brake heat, air tank). False: the old demand model, kept as the fallback; the arguments file's driveline = legacy / slip overrides it for a test drive. Trailers always use the old model for now."))
	bool bSlipDriveline = true;

	UPROPERTY(EditAnywhere, Category = "Driveline", meta = (ToolTip = "Hold the service brake while the truck pulls away on a grade until the drive force carries the load (no roll-back while the clutch bites)."))
	bool bHillStartAssist = true;

	UPROPERTY(EditAnywhere, Category = "Driveline", meta = (ToolTip = "Traction control (ASR): cuts the throttle while the driven wheels spin well past the peak of the tyre curve (a spinning wheel is at the lower sliding force)."))
	bool bTractionControl = true;

	UPROPERTY(EditAnywhere, Category = "Driveline", meta = (ToolTip = "kg m2 of engine, flywheel and clutch; 0 = derived from RevUpTime."))
	float EngineInertia = 0.f;

	UPROPERTY(EditAnywhere, Category = "Engine", meta = (Units = "m", ToolTip = "The engine keeps its full power up to this altitude (a turbo diesel without altitude compensation: about 1000 m; a naturally aspirated one: 0)."))
	float AltitudeFullPowerM = 1000.f;
	UPROPERTY(EditAnywhere, Category = "Engine", meta = (ToolTip = "Share of the power lost per 1000 m above that altitude (turbo diesel 0.04-0.10 from data sheets; naturally aspirated about 0.10, the air density of the standard atmosphere)."))
	float AltitudePowerLossPerKm = 0.07f;

	UPROPERTY(EditAnywhere, Category = "Driveline", meta = (ToolTip = "kg m2 per single wheel with its drum; a dual wheel counts double."))
	float WheelInertia = 22.f;

	UPROPERTY(EditAnywhere, Category = "Driveline", meta = (ToolTip = "N m per rad/s of slip when the clutch is locked; 0 = the peak torque."))
	float ClutchStrength = 0.f;

	UPROPERTY(EditAnywhere, Category = "Driveline", meta = (ToolTip = "Clutch torque capacity, times the peak torque."))
	float ClutchCapacity = 1.35f;

	UPROPERTY(EditAnywhere, Category = "Tyres", meta = (ToolTip = "Slip ratio of the peak longitudinal force (Chrono TMeasy truck set)."))
	float TyrePeakSlipLong = 0.11f;

	UPROPERTY(EditAnywhere, Category = "Tyres", meta = (ToolTip = "tan(slip angle) of the peak lateral force."))
	float TyrePeakSlipLat = 0.315f;

	UPROPERTY(EditAnywhere, Category = "Tyres", meta = (ToolTip = "Curve shape; the sliding force is sin(C pi/2) of the peak."))
	float TyreCLong = 1.5f;

	UPROPERTY(EditAnywhere, Category = "Tyres")
	float TyreCLat = 1.5f;

	UPROPERTY(EditAnywhere, Category = "Tyres", meta = (Units = "m", ToolTip = "Lateral relaxation length (0 = none)."))
	float TyreRelaxation = 0.5f;

	UPROPERTY(EditAnywhere, Category = "Tyres", meta = (ToolTip = "m/s, speed under which the slip denominators stop shrinking."))
	float TyreSlipFloor = 1.f;

	// ---------------------------------------------------------------- brake heat and air (Unity BrakeThermalModel / AirBrakeModel)
	UPROPERTY(EditAnywhere, Category = "Brakes", meta = (ToolTip = "kJ per degree for all the brakes of the vehicle together: 39 per brake (FHWA GSRS 1980, the effective heat capacity hAc / K1), 235 for 6 brakes."))
	float BrakeThermalMassKJ = 235.f;

	UPROPERTY(EditAnywhere, Category = "Brakes", meta = (ClampMin = "0.1", ToolTip = "The heat the brakes take in is multiplied by this. The map has 1:10 vertical scale: a descent of 145 m in the game is 1,450 m in reality, so 10 makes the drums heat like the real descent (fade, exhaust brake and gear choice matter, the drums of a laden truck on the Kathgodam - Nainital descent reach 1,580 C at 10 against 217 C at 1). Stays 1 until the descent aids exist (gear advice, temperature warning)."))
	float BrakeHeatScale = 1.f;

	UPROPERTY(EditAnywhere, Category = "Brakes", meta = (ToolTip = "Cooling rate at a standstill, 1/s (FHWA GSRS: 1.23 per hour); it grows as 1 + v / 21.5 m/s."))
	float BrakeCooling = 3.42e-4f;
	UPROPERTY(EditAnywhere, Category = "Brakes") float AmbientTemp = 25.f;
	UPROPERTY(EditAnywhere, Category = "Brakes", meta = (ToolTip = "Lining temperature where the fade starts: no fade up to 260 C in the GSRS effectiveness tests."))
	float FadeStartTemp = 260.f;
	UPROPERTY(EditAnywhere, Category = "Brakes", meta = (ToolTip = "Lining temperature of the full fade (a design value: no primary number found)."))
	float FadeFullTemp = 450.f;
	UPROPERTY(EditAnywhere, Category = "Brakes") float MinBrakeEffectiveness = 0.3f;
	UPROPERTY(EditAnywhere, Category = "Brakes") float AirMaxBar = 8.f;
	UPROPERTY(EditAnywhere, Category = "Brakes") float AirCompressorBarPerSec = 0.15f;
	UPROPERTY(EditAnywhere, Category = "Brakes", meta = (ToolTip = "Bar used by one full application.")) float AirPerApplication = 0.3f;
	UPROPERTY(EditAnywhere, Category = "Brakes", meta = (ToolTip = "Under this pressure the brakes weaken.")) float AirWeakBar = 3.f;

	// ---------------------------------------------------------------- feel (the ride of the Unity truck the producer liked, 2026-10-24; applied over the per-axle numbers above; 0 = use the axle's own number)
	UPROPERTY(EditAnywhere, Category = "Feel", meta = (Units = "m", ClampMin = "0", ToolTip = "Suspension travel of every axle (the Unity truck: 0.28 m, long-travel leaf springs)."))
	float FeelTravel = 0.28f;

	UPROPERTY(EditAnywhere, Category = "Feel", meta = (ClampMin = "0", ToolTip = "Damping ratio in bump (the Unity truck sat at about 0.55 and settled in one bounce)."))
	float FeelDampingBump = 0.45f;

	UPROPERTY(EditAnywhere, Category = "Feel", meta = (ClampMin = "0", ToolTip = "Damping ratio in rebound."))
	float FeelDampingRebound = 0.6f;

	UPROPERTY(EditAnywhere, Category = "Feel", meta = (ClampMin = "0", ToolTip = "Multiplies the anti-roll bars: a truck rolls in a bend (the Unity truck had none)."))
	float FeelAntiRollScale = 0.2f;

	UPROPERTY(EditAnywhere, Category = "Feel", meta = (Units = "s", ClampMin = "0", ToolTip = "Gear change time without drive (the Unity truck: 1.1 s)."))
	float FeelShiftTime = 0.9f;

	// ---------------------------------------------------------------- coupling
	UPROPERTY(EditAnywhere, Category = "Coupling", meta = (ToolTip = "Tractor: fifth wheel plate top (m, vehicle space). Zero = cannot pull a semi-trailer."))
	FVector FifthWheel = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Coupling", meta = (ToolTip = "Tractor: join the trailer pawn (AHtsTruckPawn::Trailer) to the fifth wheel with the ball joint of the physics thread (Core/HtsVehCoupling.h), pass it the brake line and size the springs for its kingpin load. Off in every spec until the producer decides; needs FifthWheel."))
	bool bTrailerJoint = false;

	UPROPERTY(EditAnywhere, Category = "Coupling", meta = (ToolTip = "Trailer: kingpin plate underside (m, vehicle space)."))
	FVector Kingpin = FVector::ZeroVector;

	/** Monal 6x4 Day Cab (Unity artic_monal + CT680 rig report, 2026-10-17). */
	static UHtsVehicleSpec* MakeMonal6x4(UObject* Outer);

	/** KrAZ-250 flatbed with tarp, 6x4 (Unity Kraz250 rig report, the player truck of the first drive). */
	static UHtsVehicleSpec* MakeYak6x4(UObject* Outer);

	/** 13.6 m box semi-trailer, tandem axle (Unity Trailer_Box136 report). */
	static UHtsVehicleSpec* MakeBox136(UObject* Outer);

	/** Wheelbase used for Ackermann: steered axle to the centre of the driven/rear axles (m). */
	float SteerWheelbase() const;
};
