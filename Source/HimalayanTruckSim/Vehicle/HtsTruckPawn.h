// AHtsTruckPawn: a drivable truck. The physics body is a simulating Chaos body (welded collision boxes) that FHtsVehicleSim steps every
// physics substep (wheels = traces, springs, tyres, drivetrain); this actor only creates the body, feeds the driver input and shows the
// result (body mesh, six wheels that follow the sim, two cameras, a small HUD).
// Vehicle space = actor space: X forward, Y right, Z up, origin on the ground under the truck at rest (the sim's convention).
// The art comes from a UHtsVehicleDef (Unity-export trucks are modelled facing +Y with the left side at +X: the def's ArtYawDeg turns the visual root by -90 degrees).
// Input is polled from the player controller (keyboard / gamepad), no input assets are needed. Test drives without hands: Data/Generated/ue_drive_args.json.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "Vehicle/HtsVehicleSim.h"
#include "Vehicle/Core/HtsVehAutopilot.h"
#include "Vehicle/Core/HtsVehCockpit.h"
#include "Vehicle/Core/HtsVehClutch.h"
#include "Vehicle/Core/HtsVehIgnition.h"
#include "Vehicle/Core/HtsVehMirrors.h"
#include "Vehicle/Core/HtsVehControls.h"
#include "Vehicle/Core/HtsVehFeel.h"
#include "Vehicle/Core/HtsVehSignals.h"
#include "Vehicle/Core/HtsVehAlerts.h"
#include "Vehicle/Core/HtsVehView.h"
#include "CollisionQueryParams.h"
#include "Vehicle/Core/HtsVehWind.h"
#include "Input/Core/HtsInpFfb.h"
#include "HtsLamps.h"
#include "HtsTruckPawn.generated.h"

class UBoxComponent;
class UPhysicalMaterial;
class UStaticMeshComponent;
class USceneComponent;
class USpringArmComponent;
class UCameraComponent;
class USceneCaptureComponent2D;
class UPointLightComponent;
class UTextureRenderTarget2D;
class UHtsVehicleSpec;
class UHtsVehicleDef;
class UHtsVehicleAudio;
class UHtsExhaustSmoke;
class UHtsVehicleLampsComponent;

/** A warning of the cab the audio side may sound (HtsVeh::Air::BuzzerEvent while the air is low): the event name and whether it starts or stops. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FHtsDriverAlertSignature, FName, EventName, bool, bOn);

UCLASS()
class HIMALAYANTRUCKSIM_API AHtsTruckPawn : public APawn
{
	GENERATED_BODY()

public:
	AHtsTruckPawn();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float Dt) override;

	/** The vehicle (art, cameras, spec); empty: the catalogue entry named by the arguments file's "vehicle" (default heavy_tahr). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Truck")
	TSoftObjectPtr<UHtsVehicleDef> Def;

	UPROPERTY(Transient)
	TObjectPtr<UHtsVehicleDef> LoadedDef;

	/** The tuning numbers; empty: the spec of the def (or, without a def, the Kraz250 spec of the C++ factory). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Truck")
	TObjectPtr<UHtsVehicleSpec> Spec;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Truck", meta = (ClampMin = "0", Units = "t"))
	float CargoTonnes = 0.f;

	/** Real altitude of the truck in metres: its game height times the LOADED MAP's vertical scale (UHtsWorldStateSubsystem::GetAltitudeScale, World/Core/HtsWorldScale.h): the
	 *  one source for the thin-air power loss, the wind and the weather. No factor of its own (30 Oct 2026: a 10 left over from Kumaon made the 1:1 corridor's 1,600 m route 16,000 m). */
	double RealAltitudeM() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Truck", meta = (ToolTip = "The wind over the road in world m/s (the weather sets it; a gale on a pass is 25 m/s): it pushes the truck sideways through its side drag area and changes the drag."))
	FVector WindMs = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Truck|Wind", meta = (ToolTip = "True: the wind comes from the deterministic Himalayan wind model (altitude, exposure, gusts that travel with the wind, seed; Core/HtsVehWind.h) instead of WindMs. False (default) = the old behaviour: WindMs, calm unless something sets it."))
	bool bWindModel = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Truck|Wind", meta = (EditCondition = "bWindModel"))
	int32 WindSeed = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Truck|Wind", meta = (EditCondition = "bWindModel", ClampMin = "0", ToolTip = "Times the mean wind: 1 = Uttarakhand, about 1.4 for the Ladakh plateau, more for a storm."))
	float WindRegionScale = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Truck|Wind", meta = (EditCondition = "bWindModel", Units = "deg", ToolTip = "The direction the wind blows towards, in game axes: 0 = +X (east), 90 = +Y (south)."))
	float WindToDeg = 90.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Truck|Wind", meta = (EditCondition = "bWindModel", ToolTip = "0 sheltered bend .. 1 exposed ridge or pass; -1 = from the altitude alone."))
	float WindExposure = -1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Truck|Coupling", meta = (ToolTip = "The trailer this truck pulls: a second truck pawn whose spec has a kingpin. Used only when this truck's spec has bTrailerJoint on (off in every spec): then the physics thread joins the two bodies at the fifth wheel, the trailer gets this truck's brake line and no input of its own. Whoever spawns the trailer sets this and puts its kingpin on the fifth wheel (a trailer put down away from the plate is pulled in at 2 m/s)."))
	TObjectPtr<AHtsTruckPawn> Trailer;

	UPROPERTY(VisibleAnywhere, Category = "Truck")
	TObjectPtr<UBoxComponent> Hull;           // root, simulating

	UPROPERTY(VisibleAnywhere, Category = "Truck")
	TObjectPtr<UBoxComponent> HullBody;       // welded collision: frame and bed

	UPROPERTY(VisibleAnywhere, Category = "Truck")
	TObjectPtr<UBoxComponent> HullCab;        // welded collision: cab and bonnet

	/** Welded low shapes (bumper front and rear, a skirt along each side, 0.40 .. 0.95 m over the road): the wheels are rays, so these meet a parapet or rock that passes under the body boxes. */
	UPROPERTY(VisibleAnywhere, Category = "Truck")
	TObjectPtr<UBoxComponent> LowFront;

	UPROPERTY(VisibleAnywhere, Category = "Truck")
	TObjectPtr<UBoxComponent> LowRear;

	UPROPERTY(VisibleAnywhere, Category = "Truck")
	TObjectPtr<UBoxComponent> LowSideL;

	UPROPERTY(VisibleAnywhere, Category = "Truck")
	TObjectPtr<UBoxComponent> LowSideR;

	UPROPERTY(Transient)
	TObjectPtr<UPhysicalMaterial> HitMaterial;   // restitution 0, minimum combine: a contact slows the truck, it does not bounce it

	/** The body and cab sway: the art hangs below this (a spring-damper on the longitudinal and lateral acceleration, about the roll centre 0.6 m up); the wheels stay on the hull. */
	UPROPERTY(VisibleAnywhere, Category = "Truck")
	TObjectPtr<USceneComponent> SwayRoot;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> SteeringWheelMesh;   // turns with the road wheels (450 degrees at full lock)

	UPROPERTY(VisibleAnywhere, Category = "Truck")
	TObjectPtr<USceneComponent> VisualRoot;

	UPROPERTY(VisibleAnywhere, Category = "Truck")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere, Category = "Truck")
	TArray<TObjectPtr<USceneComponent>> HubPivots;

	UPROPERTY(VisibleAnywhere, Category = "Truck")
	TArray<TObjectPtr<UStaticMeshComponent>> WheelMeshes;

	UPROPERTY(VisibleAnywhere, Category = "Audio")
	TObjectPtr<UHtsVehicleAudio> Audio;

	/** The exhaust smoke (Docs/DRIVING.md "Exhaust smoke"): the smoke core + the Niagara system at the vehicle's pipe. */
	UPROPERTY(VisibleAnywhere, Category = "Smoke")
	TObjectPtr<UHtsExhaustSmoke> Smoke;

	/** The lamps at the model's lenses (HtsLamps.h: UN R48 / R112 / R7 / R6): the dipped beam by the sky's light or the F switch, the main beam on K, stop lamps, indicators. */
	UPROPERTY(VisibleAnywhere, Category = "Lamps")
	TObjectPtr<UHtsVehicleLampsComponent> Lamps;
	const Hts::LampState& GetLampState() const { return LampMemory; }

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<USpringArmComponent> Arm;

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<UCameraComponent> ChaseCam;

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<UCameraComponent> CockpitCam;

	/** Latest sim output (for the HUD). */
	const FHtsVehicleOutput& GetOutput() const { return LastOutput; }
	/** Start ready to drive (the front end calls it when Free driving or Start job begins and the setting "Start with the engine running" is on, which is the default): the engine cranks for 0.8 s (or runs at
	 *  once with bCrank false), the parking brake is off, the gearbox is automatic in first, no "ENGINE OFF" / "HANDBRAKE ON" prompt. Not called by the scripted test drives: they keep the engine-off start. */
	UFUNCTION(BlueprintCallable, Category = "Hts")
	void StartReadyToDrive(bool bCrank = true);
	/** The transmission mode (HtsVeh::Ignition::Mode): 0 Automatic, 1 Manual (the default), 2 Pure real (the clutch Q). The settings page (gameplay.gearbox_mode) calls it at the start and when it changes; T cycles it in the game. */
	UFUNCTION(BlueprintCallable, Category = "Hts")
	void SetGearboxModeIndex(int32 Index) { ApplyGearboxMode(HtsVeh::Ignition::ModeFromIndex(Index)); }
	HtsVeh::Ignition::Mode GetGearboxMode() const { return GearMode; }
	void ApplyGearboxMode(HtsVeh::Ignition::Mode M);
	// ---- cab mirrors (Core/HtsVehMirrors.h): a scene capture at each mirror of the model, rendered at 20 Hz while the mirror is on screen in the cab view; the HUD draws the render target over the glass, flipped.
	// The switch is the console variable hts.Mirrors (1 = on, the default); the settings page sets it with SetMirrorsEnabled.
	static void SetMirrorsEnabled(bool bOn);
	static bool MirrorsEnabled();
	int32 GetMirrorCount() const { return 2; }
	UStaticMeshComponent* GetMirrorMesh(int32 I) const { return I >= 0 && I < 2 ? MirrorMesh[I].Get() : nullptr; }
	UTextureRenderTarget2D* GetMirrorTarget(int32 I) const { return I >= 0 && I < 2 ? MirrorRT[I].Get() : nullptr; }
	bool MirrorHasImage(int32 I) const { return I >= 0 && I < 2 && bMirrorImage[I]; }
	void SetMirrorTile(int32 I, bool bOnScreen) { if (I >= 0 && I < 2) bMirrorTile[I] = bOnScreen; }   // the HUD says which mirror it could draw this frame
	bool MirrorsWanted() const { return MirrorsEnabled() && (ViewIndex == 1 || ViewIndex == 4); }
	/** The engine start (HtsVeh::Ignition): what the HUD should say (hold the key, press the clutch, did not catch), how far the hold to stop is (0..1), the clutch, and seconds left of the "press the clutch to shift" message. */
	HtsVeh::Ignition::Hint GetIgnitionHint() const { return IgnitionHint; }
	float GetStopProgress() const { return StopProgressShown; }
	bool IsClutchDown() const { return bClutchDown; }
	/** The clutch pedal 0 up .. 1 on the floor as the sim gets it (Pure real; 0 in the other modes): the pedal's sounds. */
	float GetClutchPedal() const { return Input.Clutch; }
	float GetGrindMessageSeconds() const { return GrindMessageT; }
	float GetGearboxToastSeconds() const { return GearboxToastT; }
	bool IsParkingBrakeOn() const { return Input.bParkingBrake; }
	bool IsAutomatic() const { return Input.bAutomatic; }
	bool IsWaitingForGround() const { return !bGroundReady; }
	bool IsPaused() const { return bPaused; }
	bool IsUsingGamepad() const { return bUsingPad; }
	/** The numbered camera view (1 .. 7, HtsVeh::ViewCount) and the seconds since it last changed (negative = never): the HUD shows a label for 2 s and hides itself in the cinematic view. */
	int32 GetViewIndex() const { return ViewIndex; }
	float GetViewAge() const { return ViewAge; }
	/** The air-brake warnings (LOW AIR from the tank pressure, SPRING BRAKES from the sim's spring-brake outputs) of the HUD. */
	const HtsVeh::AirAlert::Out& GetAirAlert() const { return AirAlertOut; }
	float GetAirBar() const { return LastOutput.AirBar; }

	/** Broadcast when a warning that has a sound starts or stops (the buzzer of low air); the audio session binds it, no sound file is played yet. */
	UPROPERTY(BlueprintAssignable, Category = "Alerts")
	FHtsDriverAlertSignature OnDriverAlert;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	bool IsEngineRunning() const { return Engine.Ignition(); }
	bool IsEngineCranking() const { return Engine.Starter(); }

	/** Stands the truck upright on the spot (Backspace / gamepad Y). */
	void ResetUpright();

private:
	/** The engine is OFF when the level starts; E cranks it (the starter, 1.5 s), then it idles; E again stops it. Test drives (script / route) start with the engine running. */
	HtsVeh::EngineStarter Engine;                              // the state machine is plain C++ (Core/HtsVehFeel.h), tested
	HtsVeh::ResetAgain ResetSpot;                              // where Backspace was pressed last
	HtsVeh::SignalState Signals;                               // what the player says to the other road users (Core/HtsVehSignals.h, tested)
	int32 FlashesSeen = 0;                                     // the flash counter at the last tick (the traffic gets the flash as an edge)
	Hts::LampState LampMemory;                                 // which lamps burn, and the automatic beam's memory (Hts::StepPlayerLamps)
	HtsVeh::WindField WindModel;                               // the wind model (Core/HtsVehWind.h), built from the Wind properties in SetupSim

public:
	/** The snapshot of the horn, flashes, lights, indicators and hazards; the game mode hands it to the traffic once per tick. */
	const HtsVeh::PlayerSignals& GetSignals() const { return Signals.Get(); }
	const UHtsVehicleSpec* GetSpec() const { return Spec; }          // the loaded vehicle's numbers (the HUD scales its gauges to its engine)
	float GetCargoTonnes() const { return CargoTonnes; }
	/** Loads or unloads a running truck (a job's goods): mass and centre of mass follow, capped at what the body carries. */
	void SetCargoTonnes(float Tonnes);
	bool IsExhaustBrakeOn() const { return Input.EngineBrakeLevel > 0; }
	bool IsMiniMapKeyDown() const { return bMapKeyDown; }              // the mini map key (Tab) is down: the HUD turns a tap into show / hide and a hold into the big map
#if !UE_BUILD_SHIPPING
	void AppendTestLog(const FString& Line);                           // a line into the log file of a test drive (the HUD's MINIMAP timing)
	/** The developer's jump menu (UI/HtsDevSpotMenu.cpp): puts the truck on the road at (x, y) game metres facing yaw, pitched with the road, ready to drive. Where the ground there has not streamed in yet
	 *  the truck is held over the spot, without gravity, until it has (DevJumpWaitS at most, then it goes back where it was). False with the reason when it cannot jump now. */
	bool DevJumpTo(double XM, double YM, float YawDeg, FString& OutWhy);
	bool IsDevJumpPending() const { return bDevJumpPending; }
	/** The log line "COCKPIT sight" (D-COCK1, console hts.CabSight [x y z]): how far below the horizontal the eye (cab space, metres) sees past the opaque cab at each yaw, the near road on flat ground and
	 *  the road's share of the picture (HtsVeh::ClearDepressionDeg); glass sections are left out. */
	void LogCabSight(const FString& Tag, const HtsVeh::Vec3& EyeM);
	FVector GetCockpitEyeRestM() const;                                // the cab view's eye at rest (cab space, metres)
	/** The developer truck switch (F9): the next drivable truck of the catalogue, spawned at this spot and possessed; this pawn is destroyed. */
	void DevSwitchTruck(APlayerController* PC);
#endif

private:
	void ToggleEngine();
	void UpdateEngine(float Dt);
	void UpdateTrailer();                                      // joins the trailer (bTrailerJoint) on the first tick it can, and gives it the brake line every tick
	bool bTowed = false;                                       // set by the tractor that pulls this truck: it reads no input of its own (the brake line comes from the tractor)
	bool bTrailerCoupled = false;

	// the feel layer: body / cab sway, the eye that rides with the cab, the steering wheel, a steering that answers like a heavy truck's (the Unity numbers, see Docs/DRIVING.md)
	void UpdateFeel(float Dt);
	static constexpr float SwayPivotZ = 60.f;                  // cm, the roll centre of the sway
	static constexpr float SwayRollGain = 0.55f;               // degrees per m/s2 of lateral acceleration
	static constexpr float SwayPitchGain = 0.8f;               // degrees per m/s2 of longitudinal acceleration
	static constexpr float SwayLimit = 4.f;                    // degrees
	FVector SwayAcc = FVector::ZeroVector;
	float SwayRoll = 0.f, SwayRollV = 0.f, SwayPitch = 0.f, SwayPitchV = 0.f;
	HtsVeh::SteeringFeel SteerFeel;                            // the keys and the stick to the steering input (Core/HtsVehFeel.h, tested)
	HtsVeh::BrakePedalFeel BrakeFeel;                          // the brake key to the service-brake pedal (Core/HtsVehFeel.h, Test_BrakeFeel.cpp)
	float SteerLagged = 0.f;
	float PerfFeelMs = 0.f, PerfAudioMs = 0.f, PerfLogT = 0.f;
	float SmokeWarmArg = -1.f;                 // drive arguments "smoke_warm": coolant C the engine starts at (below 0: cold, the air's temperature)
	FVector SmokeAirArg = FVector(NAN, 0, 0);  // "smoke_air": [temperature C, humidity 0..1] of the air for the smoke (X NaN: the world state)
	bool bEyeInit = false;
	FVector EyeRest = FVector::ZeroVector;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> MirrorMesh[2];     // Mirror_L, Mirror_R of the model (parts)
	UPROPERTY(Transient) TObjectPtr<USceneCaptureComponent2D> MirrorCap[2];
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> MirrorRT[2];
	HtsVeh::Mirrors::Scheduler MirrorSched;
	bool bMirrorTile[2] = { false, false }, bMirrorImage[2] = { false, false };
	double MirrorMsSum = 0.0; int32 MirrorFrames = 0, MirrorRenders = 0;      // the cost of the captures on the game thread (the MIRRORS log line)
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> CabLight;      // a faint fill light inside the cab, on only in the cab view (CabLightCandela, console variable hts.CabLight)
	void CreateCabLight();
	void UpdateCabLight();
	void CreateMirrors();
	void UpdateMirrors(float Dt);
	HtsVeh::HeadLift HeadLiftState;                          // the cab view's head: lift when looking down, bob with the body (Core/HtsVehCockpit.h)
	HtsVeh::HeadBob HeadBobState;
	HtsVeh::Ignition::Sequence IgnitionSeq;
	HtsVeh::Ignition::Mode GearMode = HtsVeh::Ignition::Mode::Manual;
	int32 GearSettingSeen = -1;                                 // the last value of the setting gameplay.gearbox_mode that the pawn applied (-1: none yet)
	bool bGearboxScripted = false;                              // a scripted drive or the "automatic" argument owns the gearbox: the setting is not applied
	void SyncGearboxSetting();
	HtsVeh::Ignition::Hint IgnitionHint = HtsVeh::Ignition::Hint::HoldToStart;
	float StopProgressShown = 0.f, GrindMessageT = 0.f, GearboxToastT = 0.f;
	bool bIgnitionKeyDown = false, bClutchDown = false;
	HtsVeh::Clutch::Pedal ClutchPedal;                      // Pure real: the clutch key as the driver's foot on the pedal (Core/HtsVehClutch.h)
	HtsInp::RoughnessEstimator FfbRoughness;                 // the wheel loads' variance for the force feedback (Input/Core/HtsInpFfb.h)
	int32 StallsSeen = 0;                                    // the sim's stall count the engine start has already answered
	int32 GrindsSeen = 0;                                    // the sim's clash count the HUD message has already answered
	bool bStalledPrompt = false;                             // the engine stalled and has not been started again: the prompt says so
	// the needles of the cab's own gauges (the Gauge_* parts of the model), turned from the sim by Data/Vehicles/cab_gauges.json (Docs/TRUCK_GAUGES.md: pivot and axis in vehicle space, min / max / sweep per needle; nothing moves while the file or a model in it is missing)
	struct FCabNeedle { TWeakObjectPtr<UStaticMeshComponent> Comp; FVector Pivot = FVector::ZeroVector, Axis = FVector::ForwardVector; float Min = 0.f, Max = 1.f, SweepDeg = 0.f, Shown = 0.f; HtsVeh::GaugeSource Source = HtsVeh::GaugeSource::None; };
	TArray<FCabNeedle> CabNeedles;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UStaticMeshComponent>> PartMeshes;
	void LoadCabNeedles();
	HtsVeh::DriverSide ReadDriverSide() const;
	HtsVeh::DriverSide DriverSideNow = HtsVeh::DriverSide::Left;       // the side of the cab the driver sits on: the eye of the cab view
	void UpdateCabNeedles(float Dt);
	HtsVeh::WheelFollower WheelFollower;                        // the steering wheel as the driver sees it (rate limited, unwrapped)
	float WheelVisualRad = 0.f;
	HtsVeh::LookAhead LookAheadState;                           // the cab view looks into turns
	bool bLookIntoTurns = true;                                  // the setting "Look into turns" (D-COCK1: on by default, toward the bend's tangent point)
	double LookWheelbaseM = HtsVeh::Cockpit::LookWheelbaseM;     // steered axle to the middle of the rear axles, from the spec: the path curvature of the look into turns
#if !UE_BUILD_SHIPPING
	std::vector<HtsVeh::CabTri> CabTris;                         // the opaque body triangles in cab space (metres), read once for LogCabSight
#endif
	HtsVeh::Lift HeadLiftNow;
	HtsVeh::Vec3 HeadBobNow;
	FString SteerNote;                                          // how the steering wheel axis was found, for the shot log lines
	FString CockpitEyeNote;                                     // how the eye was found (authored / derived), for the shot log lines
	bool bSteerWheelOk = false;
	FVector SteerPivot = FVector::ZeroVector, SteerAxis = FVector::ForwardVector;
	float SteerRadius = 20.f;
	double SteeringWheelRimY() const;

	void BuildFromDef(FName VehicleId);
	void AddLowShapes(const UHtsVehicleSpec& S);
	void SetupSim();
	void ApplyMass();
	bool FindGround(FVector& OutCm) const;
	void ReadDriverInput(float Dt);
	void ApplyLockAid(float Dt);
	// controls: every key comes from the table in Vehicle/Core/HtsVehControls.h (FKey lists built once)
	void BuildControlKeys();
	bool ActionDown(const APlayerController* PC, HtsVeh::Action A) const;
	bool ActionPressed(const APlayerController* PC, HtsVeh::Action A) const;
	float ActionValue(const APlayerController* PC, HtsVeh::Action A) const;
	void UpdateLook(APlayerController* PC, float Dt);
	void SetPaused(APlayerController* PC, bool bOn);
	void HandlePauseKeys(APlayerController* PC);
	void TakeShot(const TCHAR* Tag);                            // HighResShot of the game viewport (Saved/Screenshots), logged with the truck's state; at most 16 per run
	void BuildPilot();
	void RunTestScript(float Dt);
	void UpdateWheels();
	void SetView(int32 View);                                   // blends in over HtsVeh::Views::BlendS from wherever the camera is now
	void ApplyViewArm(int32 View);                              // the spring arm of the chase views 2, 3 and 6
	void UpdateAirAlert(float Dt);                              // LOW AIR / SPRING BRAKES ON from the tank pressure, the buzzer event
	HtsVeh::AirAlert AirAlertState;
	HtsVeh::AirAlert::Out AirAlertOut;
	bool ComputeViewPose(int32 View, FVector& OutLoc, FQuat& OutRot, float& OutFov) const;
	int32 ViewIndex = HtsVeh::DefaultView;
	float ViewAge = -1.f, ViewBlendT = 99.f, CineT = 0.f;
	bool bHaveCamPose = false;
	bool bMapKeyDown = false;
	void GuardCamera(FVector& Loc, float Dt, bool bNewFrame);   // the camera never in the ground or through a wall: one wall sweep + one ground trace a frame, smoothed (HtsVeh::CamGuard, Core/HtsVehView.h)
	HtsVeh::HoldFollower CamPullHold{ 30.0 };
	HtsVeh::CameraFloorState CamFloorHold;
	FCollisionQueryParams CamTraceParams;
	TWeakObjectPtr<AHtsTruckPawn> CamIgnoredTrailer;             // the trailer is ignored by the camera traces like the truck
	float CamPullShownM = 0.f, CamLiftShownM = 0.f, CamLiftMaxM = 0.f, CamPullMaxM = 0.f, CamLiftLogged = 0.f, CamPullLogged = 0.f;
	FName CamWallActor, CamWallComp;                            // what the wall sweep last pulled the camera in for (the CAMGROUND log line)
	HtsVeh::HoldFollower CamRaiseHold{ 85.0 };                  // the wall response's extra pitch (degrees), smoothed like the pull-in
	HtsVeh::WallFallback CamFallback;                           // 0 chase .. 1 cab view while a wall blocks every chase camera
	float CamRaiseShownDeg = 0.f, CamFallbackShown = 0.f, CamMinLenM = 0.f;
	bool bCamBlockedLogged = false;
	FString CamWallNote;                                        // the last wall hit: point, normal, distance (the CAMGROUND log line)
	double VehicleExtentX(double& OutMinXM, double& OutMaxXM) const;   // the vehicle's bounds along its own X (m, from its origin): body, cab, a trailer
#if !UE_BUILD_SHIPPING
	void LogCamGround(const TCHAR* Tag);                        // "CAMGROUND clamp max X m" into the test log
#endif
	FVector LastCamLoc = FVector::ZeroVector, BlendFromLoc = FVector::ZeroVector;
	FQuat LastCamRot = FQuat::Identity, BlendFromRot = FQuat::Identity;
	float LastCamFov = 72.f, BlendFromFov = 72.f;
	uint64 LastCalcFrame = 0;
	void LogTest(const TCHAR* Tag);

	TSharedPtr<FHtsVehicleSim, ESPMode::ThreadSafe> Sim;
	FHtsDriverInput Input;
	float GripPullT = 0.f, SurfaceMapT = 0.f;                 // seconds to the next weather sample for the grip and the next refresh of the physical-material table
	FHtsVehicleOutput LastOutput;
	float SteerSmooth = 0.f;
	static constexpr int32 NumActions = static_cast<int32>(HtsVeh::Action::Count);
	TArray<FKey> ActionKeys[NumActions];
	FKey ActionPad[NumActions];
	const char* ActionPadCtx[NumActions] = {};                  // the gearbox context of a pad key ("auto" / "manual" / nullptr), from the control table
	float ChasePullBackShownM = 0.f;                                          // the chase arm slides back with speed (HtsVeh::ChaseSpeedPullBackM), smoothed; applied as the arm's socket offset
	float ChasePitchDeg = static_cast<float>(HtsVeh::Chase::PitchDeg);      // the chase arm points this far down
	float ChaseYawOffsetDeg = 0.f;                                          // 31 Oct: a cam_shots row's yaw offset (the arm turned about the truck); 0 in play
	float LookYaw = 0.f, LookPitch = 0.f, LookIdle = 99.f, LookBackBlend = 0.f;   // free look: degrees, seconds since the last look input, 0..1 while the look-back key is held
	HtsVeh::LookSmoother LookYawShown, LookPitchShown;           // the look as drawn: follows LookYaw / LookPitch (the raw target) at 6 per second
	bool bPaused = false;
	bool bUsingPad = false;
	bool bInputModeSet = false;
	int32 DrivelineMode = -1;                  // the arguments file's "driveline": "legacy" = 0, "slip" = 1, absent = what the spec says
	bool bLockAid = true;                      // locks the differentials while a driven wheel spins at crawl speed with the pedal down
	HtsVeh::LockAid LockAidState;              // the core's lock aid rule
	HtsVeh::Autopilot Pilot;                   // the route driver of the core (the same one the offline lane drive-through uses)
	bool bPilotHeld = false;                   // it stands for traffic in its path (one log line when that changes)
	bool bCockpitView = false;
	bool bReverseMode = false;
	bool bGroundReady = false;                 // the physics body is dormant until the ground under the truck has streamed in
	float WaitedForGround = 0.f;

	// hands-free test drive (Data/Generated/ue_drive_args.json: "script": [[t, throttle, brake, steer], ...], "log": "<file>")
	bool bScript = false;
	TArray<FVector4> Script;
	FString LogFile;

#if !UE_BUILD_SHIPPING
	// key test (Data/Generated/ue_drive_args.json: "keys": [[seconds, "KeyName", 1 = down / 0 = up], ...], "log": "<file>"): the keys are injected into the player controller like real ones
	// (FKey names of Vehicle/Core/HtsVehControls.h, gamepad keys too) and the state of the truck is logged every 0.25 s (KEYSTATE lines); the times run from the moment the ground is ready, also while paused
	struct FKeyEvent { double T = 0.0; FKey Key; bool bDown = false; FString Name; };
	TArray<FKeyEvent> KeyScript;
	int32 NextKey = 0;
	double KeyTime = 0.0, LastKeyLog = -1.0;
	FString LastKeyName;
	bool bConventionLogged = false;
	// camera test ("cam_shots": [[seconds, arm length m, pivot height m, pitch degrees], ...] with "keys"): the chase camera is set to each row, and one second later (the arm lags) a picture is saved
	struct FCamShot { double T = 0.0; float DistM = 0.f, HeightM = 0.f, PitchDeg = 0.f; bool bHide = false; float YawOffsetDeg = 0.f; };      // 31 Oct: hide = the truck (and trailer) hidden for the picture; yaw offset = the arm turned about the truck (a side view)
	TArray<FCamShot> CamShots;
	TArray<FVector> LookShots;                                  // test hook "look_shots": [[seconds, yaw, pitch], ...] turns the driver's head (cab view pictures looking down at the dash)
	int32 NextLookShot = 0;
	int32 NextCamShot = 0;
	double CamShotDue = -1.0;
	void RunKeyScript(float RealDt);
	void LogKeyState(const TCHAR* Tag);

	// hit test (Data/Generated/ue_drive_args.json: "obstacles": [[x, y, depth, width, height, yawDeg], ...] in game metres, together with a "route" or "script" drive): static blocks (a rock, a parapet, a parked car, a wall)
	// appear where the ground under them has streamed in; while the truck is within 15 m of one, an IMPACT line (speed, upward speed, pitch, roll, wheels on the ground) is logged every 0.1 s
	struct FTestObstacle { FVector2D PosM; FVector SizeM; float YawDeg = 0.f; };
	TArray<FTestObstacle> PendingObstacles;
	TArray<FVector2D> SpawnedObstaclesM;
	float ObstacleCheckT = 0.f, ImpactLogT = 0.f, WheelRayLogT = 0.f;
	float WheelLogT = 0.f, WheelLogEveryS = 0.f;               // "wheel_log_s": a WHEELS line this often (s): every wheel's ground (contact height, what it stands on); 0 = off (the bridge drive proof, 31 Oct)
	float StartSpeedMs = 0.f;                                  // "start_speed": the truck is thrown onto the road at this speed (m/s) when the ground is ready
	void UpdateTestObstacles(float Dt);
	// the developer's jump (DevJumpTo): the spot (cm, yaw), how long the truck has waited over it for the ground, where it came from (put back after the wait)
	bool DevSetDownAt(const FVector2D& XYCm, float YawDeg);
	void UpdateDevJump(float Dt);
	bool bDevJumpPending = false;
	FVector2D DevJumpXY = FVector2D::ZeroVector;
	float DevJumpYaw = 0.f, DevJumpWaited = 0.f;
	FTransform DevJumpFrom;
#endif
	double ScriptTime = 0.0, LastLog = -10.0;
	bool bScriptDone = false;
	TArray<float> ShotTimes;                   // "shots": [seconds, ...]: the game viewport is saved as a picture at these script times (Saved/Screenshots)
	int32 NextShot = 0;
	int32 ShotsTaken = 0;

	// drive-through QA (Data/Generated/ue_drive_args.json: "route": [[x, y], ...] in game metres, "route_speed": m/s, "log": file): a pure-pursuit driver follows the route and logs what a driver would feel
	// (jolts, wheels in the air, stuck, off the road, a fall through the ground); the truck is put back on the route after a stuck / off-road / fall so the run goes on
	void RunRoute(float Dt);
	void NoteAnomaly(const TCHAR* Kind, float Value);
	void LogContacts(const TCHAR* Why);                         // what the body of the truck overlaps (names of the actors and components): why it stands
	void PutOnRoute(float S);
	bool RoutePointAt(float S, FVector2D& OutP, FVector2D& OutDir) const;
	bool bRoute = false;
	bool bRouteDone = false;
	TArray<FVector2D> Route;                   // cm
	TArray<float> RouteS;                      // arclength of every route point, cm
	float RouteSpeedMs = 9.f;
	float RouteMaxSeconds = 1800.f;
	int32 RouteIdx = 0;
	float RouteProgressCm = 0.f;
	float RouteLateralCm = 0.f;
	float PrevVz = 0.f, AirT = 0.f, StuckT = 0.f, OffT = 0.f, FallT = 0.f, LastTrack = -10.f;
	double RecoverUntil = -1.0;                 // the route log ignores the 2.5 s after a put-back (the set-down is not a jolt of the road)
	int32 AnomalyCount = 0;
	TMap<FName, double> AnomalyLast;
	TMap<FName, int32> AnomalyKinds;
};
