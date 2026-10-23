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
#include "Vehicle/Core/HtsVehControls.h"
#include "HtsTruckPawn.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class USceneComponent;
class USpringArmComponent;
class UCameraComponent;
class UHtsVehicleSpec;
class UHtsVehicleDef;
class UHtsVehicleAudio;

UCLASS()
class HIMALAYANTRUCKSIM_API AHtsTruckPawn : public APawn
{
	GENERATED_BODY()

public:
	AHtsTruckPawn();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float Dt) override;

	/** The vehicle (art, cameras, spec); empty: the catalogue entry named by the arguments file's "vehicle" (default heavy_kraz250). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Truck")
	TSoftObjectPtr<UHtsVehicleDef> Def;

	UPROPERTY(Transient)
	TObjectPtr<UHtsVehicleDef> LoadedDef;

	/** The tuning numbers; empty: the spec of the def (or, without a def, the Kraz250 spec of the C++ factory). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Truck")
	TObjectPtr<UHtsVehicleSpec> Spec;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Truck", meta = (ClampMin = "0", Units = "t"))
	float CargoTonnes = 0.f;

	UPROPERTY(VisibleAnywhere, Category = "Truck")
	TObjectPtr<UBoxComponent> Hull;           // root, simulating

	UPROPERTY(VisibleAnywhere, Category = "Truck")
	TObjectPtr<UBoxComponent> HullBody;       // welded collision: frame and bed

	UPROPERTY(VisibleAnywhere, Category = "Truck")
	TObjectPtr<UBoxComponent> HullCab;        // welded collision: cab and bonnet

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

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<USpringArmComponent> Arm;

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<UCameraComponent> ChaseCam;

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<UCameraComponent> CockpitCam;

	/** Latest sim output (for the HUD). */
	const FHtsVehicleOutput& GetOutput() const { return LastOutput; }
	bool IsParkingBrakeOn() const { return Input.bParkingBrake; }
	bool IsAutomatic() const { return Input.bAutomatic; }
	bool IsWaitingForGround() const { return !bGroundReady; }
	bool IsPaused() const { return bPaused; }
	bool IsUsingGamepad() const { return bUsingPad; }

	/** Stands the truck upright on the spot (Backspace / gamepad Y). */
	void ResetUpright();

private:
	void BuildFromDef(FName VehicleId);
	void SetupSim();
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
	void SetCamera(bool bCockpit);
	void LogTest(const TCHAR* Tag);

	TSharedPtr<FHtsVehicleSim, ESPMode::ThreadSafe> Sim;
	FHtsDriverInput Input;
	FHtsVehicleOutput LastOutput;
	float SteerSmooth = 0.f;
	static constexpr int32 NumActions = static_cast<int32>(HtsVeh::Action::Count);
	TArray<FKey> ActionKeys[NumActions];
	FKey ActionPad[NumActions];
	float LookYaw = 0.f, LookPitch = 0.f, LookIdle = 99.f, LookBackBlend = 0.f;   // free look: degrees, seconds since the last look input, 0..1 while the look-back key is held
	bool bPaused = false;
	bool bUsingPad = false;
	bool bInputModeSet = false;
	int32 DrivelineMode = -1;                  // the arguments file's "driveline": "legacy" = 0, "slip" = 1, absent = what the spec says
	bool bLockAid = true;                      // locks the differentials while a driven wheel spins at crawl speed with the pedal down
	float LockAidT = 0.f;
	HtsVeh::Autopilot Pilot;                   // the route driver of the core (the same one the offline lane drive-through uses)
	bool bCockpitView = false;
	bool bReverseMode = false;
	bool bGroundReady = false;                 // the physics body is dormant until the ground under the truck has streamed in
	float WaitedForGround = 0.f;

	// hands-free test drive (Data/Generated/ue_drive_args.json: "script": [[t, throttle, brake, steer], ...], "log": "<file>")
	bool bScript = false;
	TArray<FVector4> Script;
	FString LogFile;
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
	int32 AnomalyCount = 0;
	TMap<FName, double> AnomalyLast;
	TMap<FName, int32> AnomalyKinds;
};
