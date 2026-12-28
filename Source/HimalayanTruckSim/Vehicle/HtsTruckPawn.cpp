#include "Vehicle/HtsTruckPawn.h"
#include "HtsTrafficSubsystem.h"
#include "Toll/HtsTollBarrierActor.h"
#include "Toll/HtsTollSubsystem.h"

#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "CollisionQueryParams.h"
#include "Engine/CollisionProfile.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "InputKeyEventArgs.h"
#include "Misc/App.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/FileManager.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Vehicle/HtsVehiclePhysicsSubsystem.h"
#include "Vehicle/Core/HtsVehView.h"
#include "Vehicle/Core/HtsVehCockpit.h"
#include "Vehicle/Core/HtsVehMirrors.h"
#include "Jobs/HtsEconomySubsystem.h"
#include "UI/HtsUiSubsystem.h"
#include "Input/HtsInputDevices.h"
#include "World/HtsWorldStateSubsystem.h"
#include "World/Core/HtsWorldScale.h"
#include "Vehicle/HtsGripSample.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/PointLightComponent.h"
#include "StaticMeshResources.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "Engine/Engine.h"

#if !UE_BUILD_SHIPPING
namespace { FName GHtsDevVehicleOverride; }        // the developer truck switch (F9): the truck the next spawned player pawn builds
#endif
#include "Engine/TextureRenderTarget2D.h"
#include "Vehicle/HtsVehicleAudio.h"
#include "Vehicle/HtsExhaustSmoke.h"
#include "HtsVehicleLampsComponent.h"
#include "Vehicle/HtsVehicleDef.h"
#include "Vehicle/HtsVehicleSpec.h"
#include "World/HtsCareerGameMode.h"

namespace
{
	constexpr float RadToDeg = 57.2957795f;
	namespace Chase = HtsVeh::Chase;
	namespace Views = HtsVeh::Views;
	using HtsVeh::ViewCount;
	using HtsVeh::DefaultView;
	using HtsVeh::BlendWeight;
	const TCHAR* DefaultVehicleId = TEXT("heavy_tahr");         // the player's first truck (D-TRUCK1); the KrAZ-class heavy_yak is the Army lorry
}

AHtsTruckPawn::AHtsTruckPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	PrimaryActorTick.bTickEvenWhenPaused = true;          // the pause menu reads its keys while the game is paused

	// the body: a tiny simulating box at the origin (the actor origin = the vehicle origin on the ground), the real collision boxes are welded to it
	Hull = CreateDefaultSubobject<UBoxComponent>(TEXT("Hull"));
	Hull->SetBoxExtent(FVector(4.f, 4.f, 4.f));
	Hull->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	Hull->SetCollisionResponseToAllChannels(ECR_Ignore);     // the root box only carries the body: it sits on the ground and must not touch it (it dragged the whole truck)
	Hull->SetSimulatePhysics(false);               // switched on in SetupSim, when the ground under the truck exists
	Hull->SetEnableGravity(true);
	Hull->SetLinearDamping(0.f);
	Hull->SetAngularDamping(0.4f);                  // a heavy truck does not spin freely: a hit rotates it, the suspension and this settle it
	Hull->SetNotifyRigidBodyCollision(true);
	Hull->BodyInstance.SetMaxDepenetrationVelocity(150.f);      // cm/s: a body that overlaps a wall is eased out at 1.5 m/s, never thrown out of it (set again in SetupSim, on the live body)
	RootComponent = Hull;

	HullBody = CreateDefaultSubobject<UBoxComponent>(TEXT("HullBody"));
	HullBody->SetupAttachment(Hull);
	HullBody->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	HullBody->BodyInstance.bAutoWeld = true;
	HullBody->SetBoxExtent(FVector(330.f, 125.f, 55.f));
	HullBody->SetRelativeLocation(FVector(-185.f, 0.f, 155.f));

	HullCab = CreateDefaultSubobject<UBoxComponent>(TEXT("HullCab"));
	HullCab->SetupAttachment(Hull);
	HullCab->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	HullCab->BodyInstance.bAutoWeld = true;
	HullCab->SetBoxExtent(FVector(155.f, 120.f, 100.f));
	HullCab->SetRelativeLocation(FVector(275.f, 0.f, 200.f));

	// the low shapes (bumpers and side skirts), sized from the spec in BuildFromDef
	auto MakeLow = [this](const TCHAR* Name) -> UBoxComponent*
	{
		UBoxComponent* B = CreateDefaultSubobject<UBoxComponent>(Name);
		B->SetupAttachment(Hull);
		B->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
		B->BodyInstance.bAutoWeld = true;
		B->SetBoxExtent(FVector(10.f, 10.f, 10.f));
		return B;
	};
	LowFront = MakeLow(TEXT("LowFront"));
	LowRear = MakeLow(TEXT("LowRear"));
	LowSideL = MakeLow(TEXT("LowSideL"));
	LowSideR = MakeLow(TEXT("LowSideR"));

	// the art (body, wheels, parts) is built from the vehicle def in BeginPlay; VisualRoot carries the def's art yaw (the Unity-export meshes face +Y: -90)
	SwayRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SwayRoot"));
	SwayRoot->SetupAttachment(Hull);
	SwayRoot->SetRelativeLocation(FVector(0.f, 0.f, SwayPivotZ));
	VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VisualRoot"));
	VisualRoot->SetupAttachment(SwayRoot);
	VisualRoot->SetRelativeLocation(FVector(0.f, 0.f, -SwayPivotZ));
	VisualRoot->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));

	// cameras: a chase camera on a spring arm (follows the heading, not the pitch or roll of the body) and the driver's eye (Loc_CamEye of the rig report: 2.05 m ahead, 0.55 m left, 2.45 m up)
	Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("Arm"));
	Arm->SetupAttachment(Hull);
	Arm->SetRelativeLocation(FVector(0.f, 0.f, static_cast<float>(HtsVeh::Chase::PivotHeightM * 100.0)));
	Arm->SetRelativeRotation(FRotator(-ChasePitchDeg, 0.f, 0.f));
	Arm->TargetArmLength = static_cast<float>(HtsVeh::Chase::DistanceM * 100.0);
	Arm->bDoCollisionTest = false;
	Arm->bInheritPitch = false;
	Arm->bInheritRoll = false;
	Arm->bInheritYaw = true;
	Arm->bEnableCameraRotationLag = true;
	Arm->CameraRotationLagSpeed = 10.f;                    // the view trails the truck's heading by about 0.1 s (was 5 = 0.2 s, producer 2026-10-30: "the response is very late"); design value
	Arm->bEnableCameraLag = true;
	Arm->CameraLagSpeed = 12.f;
	ChaseCam = CreateDefaultSubobject<UCameraComponent>(TEXT("ChaseCam"));
	ChaseCam->SetupAttachment(Arm, USpringArmComponent::SocketName);
	ChaseCam->FieldOfView = static_cast<float>(HtsVeh::Chase::FovDeg);
	CockpitCam = CreateDefaultSubobject<UCameraComponent>(TEXT("CockpitCam"));
	CockpitCam->SetupAttachment(Hull);
	CockpitCam->SetRelativeLocation(FVector(205.f, -55.f, 245.f));
	CockpitCam->FieldOfView = static_cast<float>(HtsVeh::Cockpit::FovDeg);
	CockpitCam->SetAutoActivate(false);
	AutoPossessPlayer = EAutoReceiveInput::Disabled;
	Audio = CreateDefaultSubobject<UHtsVehicleAudio>(TEXT("Audio"));
	Smoke = CreateDefaultSubobject<UHtsExhaustSmoke>(TEXT("Smoke"));

	Input.bParkingBrake = true;
	Input.bIgnition = false;                       // the engine is off when the level starts: the driver holds E (with the clutch)
	Input.bAutomatic = false;                      // the player starts with the MANUAL gearbox (producer 2026-10-27); T switches; scripted drives and the "automatic" argument keep the automatic one
}

void AHtsTruckPawn::BeginPlay()
{
	Super::BeginPlay();
	BuildControlKeys();
	CamTraceParams = FCollisionQueryParams(SCENE_QUERY_STAT(HtsCamGuard), false, this);

	FString VehicleId = DefaultVehicleId;
#if !UE_BUILD_SHIPPING
	// the arguments file (hands-free test drive, vehicle choice): a Shipping build never reads it (Docs/SECURITY_POLICY.md, guarded by Tests/VehicleCore/Test_ShipGate.cpp)
	const FString ArgFile = FPaths::ProjectDir() / TEXT("Data/Generated/ue_drive_args.json");
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (FFileHelper::LoadFileToString(Text, *ArgFile))
	{
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root)) Root.Reset();
	}
	if (Root.IsValid()) Root->TryGetStringField(TEXT("vehicle"), VehicleId);
	if (!GHtsDevVehicleOverride.IsNone()) VehicleId = GHtsDevVehicleOverride.ToString();      // the developer truck switch (F9) chose this one
	FString DrivelineArg;
	if (Root.IsValid() && Root->TryGetStringField(TEXT("driveline"), DrivelineArg))
		DrivelineMode = DrivelineArg.Equals(TEXT("legacy"), ESearchCase::IgnoreCase) ? 0 : (DrivelineArg.Equals(TEXT("slip"), ESearchCase::IgnoreCase) ? 1 : -1);
#endif
	BuildFromDef(FName(*VehicleId));

#if !UE_BUILD_SHIPPING
	{
		if (Root.IsValid())
		{
			const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
			if (Root->TryGetArrayField(TEXT("script"), Rows))
			{
				for (const TSharedPtr<FJsonValue>& R : *Rows)
				{
					const TArray<TSharedPtr<FJsonValue>>& A = R->AsArray();
					if (A.Num() >= 4) Script.Add(FVector4(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber(), A[3]->AsNumber()));
				}
				Script.Sort([](const FVector4& A, const FVector4& B) { return A.X < B.X; });
				Root->TryGetStringField(TEXT("log"), LogFile);
				bScript = Script.Num() > 0;
				if (bScript) { Input.bParkingBrake = false; Engine.S = HtsVeh::EngineStarter::State::Running; LogTest(TEXT("START")); }
			}
			const TArray<TSharedPtr<FJsonValue>>* Shots = nullptr;
			if (Root->TryGetArrayField(TEXT("shots"), Shots)) { for (const TSharedPtr<FJsonValue>& V : *Shots) ShotTimes.Add(static_cast<float>(V->AsNumber())); ShotTimes.Sort(); }
			const TArray<TSharedPtr<FJsonValue>>* KeyRows = nullptr;
			if (Root->TryGetArrayField(TEXT("keys"), KeyRows))
			{
				for (const TSharedPtr<FJsonValue>& R : *KeyRows)
				{
					const TArray<TSharedPtr<FJsonValue>>& A = R->AsArray();
					if (A.Num() < 3) continue;
					FKeyEvent E;
					E.T = A[0]->AsNumber(); E.Name = A[1]->AsString(); E.Key = FKey(FName(*E.Name)); E.bDown = A[2]->AsNumber() > 0.5;
					if (E.Key.IsValid()) KeyScript.Add(E); else UE_LOG(LogTemp, Warning, TEXT("HtsTruck key test: '%s' is not a key name"), *E.Name);
				}
				KeyScript.StableSort([](const FKeyEvent& A, const FKeyEvent& B) { return A.T < B.T; });
				Root->TryGetStringField(TEXT("log"), LogFile);
			}
			const TArray<TSharedPtr<FJsonValue>>* CamRows = nullptr;
			if (Root->TryGetArrayField(TEXT("cam_shots"), CamRows))
			{
				for (const TSharedPtr<FJsonValue>& R : *CamRows)
				{
					const TArray<TSharedPtr<FJsonValue>>& A = R->AsArray();
					if (A.Num() < 4) continue;
					FCamShot C;
					C.T = A[0]->AsNumber(); C.DistM = static_cast<float>(A[1]->AsNumber()); C.HeightM = static_cast<float>(A[2]->AsNumber()); C.PitchDeg = static_cast<float>(A[3]->AsNumber());
					if (A.Num() > 4) C.bHide = A[4]->AsNumber() > 0.5; if (A.Num() > 5) C.YawOffsetDeg = static_cast<float>(A[5]->AsNumber());      // 31 Oct: the tour's hide and yaw offset values
					CamShots.Add(C);
				}
				CamShots.StableSort([](const FCamShot& A, const FCamShot& B) { return A.T < B.T; });
			}
			const TArray<TSharedPtr<FJsonValue>>* LookRows = nullptr;
			if (Root->TryGetArrayField(TEXT("look_shots"), LookRows))
			{
				for (const TSharedPtr<FJsonValue>& R : *LookRows)
				{
					const TArray<TSharedPtr<FJsonValue>>& A = R->AsArray();
					if (A.Num() < 3) continue;
					LookShots.Add(FVector(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber()));        // seconds, yaw, pitch (degrees; negative pitch = down)
				}
				LookShots.StableSort([](const FVector& A, const FVector& B) { return A.X < B.X; });
			}
			double StartSpeedArg = 0.0;
			if (Root->TryGetNumberField(TEXT("start_speed"), StartSpeedArg)) StartSpeedMs = static_cast<float>(FMath::Clamp(StartSpeedArg, 0.0, 40.0));        // m/s along the heading, a hit test at 60 km/h = 16.7
			double SmokeArg = 0.0;
			if (Root->TryGetNumberField(TEXT("smoke_warm"), SmokeArg)) SmokeWarmArg = static_cast<float>(SmokeArg);                  // coolant C at the start (the engine of a shot is warm: 85)
			const TArray<TSharedPtr<FJsonValue>>* SmokeAir = nullptr;
			if (Root->TryGetArrayField(TEXT("smoke_air"), SmokeAir) && SmokeAir->Num() >= 2) SmokeAirArg = FVector((*SmokeAir)[0]->AsNumber(), (*SmokeAir)[1]->AsNumber(), 0.0);   // [temperature C, humidity 0..1]
			const TArray<TSharedPtr<FJsonValue>>* ObsRows = nullptr;
			if (Root->TryGetArrayField(TEXT("obstacles"), ObsRows))
			{
				for (const TSharedPtr<FJsonValue>& R : *ObsRows)
				{
					const TArray<TSharedPtr<FJsonValue>>& A = R->AsArray();
					if (A.Num() < 6) continue;
					FTestObstacle O;
					O.PosM = FVector2D(A[0]->AsNumber(), A[1]->AsNumber());
					O.SizeM = FVector(A[2]->AsNumber(), A[3]->AsNumber(), A[4]->AsNumber());
					O.YawDeg = static_cast<float>(A[5]->AsNumber());
					PendingObstacles.Add(O);
				}
			}
			const TArray<TSharedPtr<FJsonValue>>* RoutePts = nullptr;
			if (Root->TryGetArrayField(TEXT("route"), RoutePts) && RoutePts->Num() >= 2)
			{
				for (const TSharedPtr<FJsonValue>& Pt : *RoutePts)
				{
					const TArray<TSharedPtr<FJsonValue>>& A = Pt->AsArray();
					if (A.Num() >= 2) Route.Add(FVector2D(A[0]->AsNumber() * 100.0, A[1]->AsNumber() * 100.0));
				}
				double Num = 0.0;
				if (Root->TryGetNumberField(TEXT("route_speed"), Num)) RouteSpeedMs = static_cast<float>(Num);
				if (Root->TryGetNumberField(TEXT("route_max_s"), Num)) RouteMaxSeconds = static_cast<float>(Num);
				if (Root->TryGetNumberField(TEXT("wheel_log_s"), Num) && FMath::IsFinite(Num) && Num > 0.0) WheelLogEveryS = static_cast<float>(FMath::Max(Num, 0.02));   // at most 50 lines a second
				Root->TryGetStringField(TEXT("log"), LogFile);
				RouteS.SetNum(Route.Num());
				for (int32 i = 0; i < Route.Num(); ++i) RouteS[i] = i ? RouteS[i - 1] + static_cast<float>(FVector2D::Distance(Route[i], Route[i - 1])) : 0.f;
				bRoute = Route.Num() >= 2 && RouteS.Last() > 1000.f;
				if (bRoute) { Input.bParkingBrake = false; Engine.S = HtsVeh::EngineStarter::State::Running; BuildPilot(); LogTest(TEXT("ROUTE START")); }
			}
			bool bAutoArg = false;
			Root->TryGetBoolField(TEXT("automatic"), bAutoArg);                                  // "automatic": true in the drive arguments: a key test without the clutch dance
			if (bScript || bRoute || bAutoArg) { ApplyGearboxMode(HtsVeh::Ignition::Mode::Automatic); bGearboxScripted = true; }                          // the scripted drives and the route autopilot drive the automatic gearbox
			bool bMirrorsArg = true;
			if (Root->TryGetBoolField(TEXT("mirrors"), bMirrorsArg)) SetMirrorsEnabled(bMirrorsArg);       // "mirrors": false / true: the live mirrors off / on for a before-after film (hts.Mirrors)
			FString GearboxArg;
			if (!bScript && !bRoute && Root->TryGetStringField(TEXT("gearbox"), GearboxArg))   // "gearbox": "auto" | "manual" | "pure": a key test in a known mode, whatever the saved setting says
			{
				ApplyGearboxMode(HtsVeh::Ignition::ModeFromIndex(GearboxArg == TEXT("auto") ? 0 : (GearboxArg == TEXT("pure") ? 2 : 1)));
				bGearboxScripted = true;
			}
		}
	}
#endif
}

void AHtsTruckPawn::ApplyGearboxMode(HtsVeh::Ignition::Mode M)
{
	GearMode = M;
	Input.bAutomatic = M == HtsVeh::Ignition::Mode::Automatic;           // Manual and Pure real: the driver picks the gear; the clutch pedal reaches the sim in Pure real only (ReadDriverInput)
	Input.bClutchPedal = M == HtsVeh::Ignition::Mode::PureReal;          // Pure real: the driver's own clutch (the engine can stall); the other modes have an automated clutch
	if (!Input.bClutchPedal) Input.Clutch = 0.f;
}

void AHtsTruckPawn::SyncGearboxSetting()
{
	// the setting gameplay.gearbox_mode (default manual) decides the transmission mode of the player; a change on the settings page reaches the pawn here. Scripted drives keep the automatic box.
	const UHtsUiSubsystem* Ui = UHtsUiSubsystem::Get(this);
	if (!Ui || !Ui->IsReady()) return;
	// the cab camera: the field of view (60-110, default 89) and the look into turns (default on) of Settings > Gameplay
	const HtsUi::Settings& Gs = Ui->GetSettings();
	if (CockpitCam) CockpitCam->FieldOfView = static_cast<float>(HtsVeh::ClampFovDeg(Gs.Gameplay.CabFovDeg));
	bLookIntoTurns = Gs.Gameplay.bLookIntoTurns;
	if (bGearboxScripted) return;
	const int32 Idx = static_cast<int32>(Ui->GetSettings().Gameplay.Gearbox);
	if (Idx == GearSettingSeen) return;
	GearSettingSeen = Idx;
	ApplyGearboxMode(HtsVeh::Ignition::ModeFromIndex(Idx));
}

void AHtsTruckPawn::StartReadyToDrive(bool bCrank)
{
	const HtsVeh::ReadyStart R = HtsVeh::ReadyToDriveState(bCrank);
	Engine.CrankSeconds = HtsVeh::ReadyStart::CrankSeconds;
	Engine.S = R.Engine == HtsVeh::EngineView::Cranking ? HtsVeh::EngineStarter::State::Cranking : HtsVeh::EngineStarter::State::Running;
	Engine.T = 0.0;
	Input.bParkingBrake = R.bParkingBrake;
	ApplyGearboxMode(GearMode);                          // the gearbox mode stays the driver choice
	bReverseMode = R.bReverse;
	Input.ForceGear = FMath::Max(1, Spec ? Spec->StartGear : 2);                       // first gear, as when R toggles back to forward
}

void AHtsTruckPawn::BuildFromDef(FName VehicleId)
{
	// the def: the property when set, else the catalogue entry of the id (the arguments file's "vehicle"); without a catalogue the first KrAZ spec of the C++ factory drives with no art
	LoadedDef = Def.IsNull() ? nullptr : Def.LoadSynchronous();
	if (!LoadedDef)
	{
		if (const UHtsVehicleCatalogue* Cat = UHtsVehicleCatalogue::Get()) LoadedDef = Cat->Find(VehicleId);
		if (!LoadedDef) UE_LOG(LogTemp, Warning, TEXT("HtsTruck: no vehicle def '%s' (catalogue %s): driving the factory Yak spec without art"), *VehicleId.ToString(), UHtsVehicleCatalogue::Get() ? TEXT("loaded") : TEXT("MISSING"));
	}
	if (!Spec && LoadedDef) Spec = LoadedDef->LoadSpec();
	if (!Spec) Spec = UHtsVehicleSpec::MakeYak6x4(this);

	const UHtsVehicleSpec& S = *Spec;
	if (S.Axles.Num() >= 2)
	{
		double Rear = 0.0;
		for (int32 i = 1; i < S.Axles.Num(); ++i) Rear += S.Axles[i].X;
		const double Wb = S.Axles[0].X - Rear / (S.Axles.Num() - 1);
		if (Wb > 1.0 && Wb < 15.0) LookWheelbaseM = Wb;
	}
	HullBody->SetRelativeLocation(S.BodyBoxCentre * 100.0);
	HullBody->SetBoxExtent(S.BodyBoxSize * 50.0);
	if (S.CabBoxSize.IsNearlyZero()) HullCab->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	else { HullCab->SetRelativeLocation(S.CabBoxCentre * 100.0); HullCab->SetBoxExtent(S.CabBoxSize * 50.0); }
	AddLowShapes(S);
	if (!LoadedDef) return;

	// cameras
	Arm->SetRelativeLocation(FVector(0.f, 0.f, LoadedDef->ChasePivotHeight * 100.f));
	Arm->TargetArmLength = LoadedDef->ChaseDistance * 100.f;
	DriverSideNow = ReadDriverSide();
	{
		const HtsVeh::Vec3 E = HtsVeh::EyeOnSide(HtsVeh::Vec3{ LoadedDef->CameraEye.X, LoadedDef->CameraEye.Y, LoadedDef->CameraEye.Z }, DriverSideNow);          // the driver's side of the cab (Data/Vehicles/cab_side.json)
		CockpitCam->SetRelativeLocation(FVector(E.X, E.Y, E.Z) * 100.0);
	}

	// art: the body and the parts at the model origin, the wheels on pivots at the hubs (pivot at the rest hub; the mesh is pulled back by the hub so that the model stays assembled)
	VisualRoot->SetRelativeRotation(FRotator(0.f, LoadedDef->ArtYawDeg, 0.f));
	VisualRoot->SetRelativeLocation(LoadedDef->ArtOffset * 100.0 - FVector(0.0, 0.0, SwayPivotZ));
	auto MakeMesh = [this](USceneComponent* Parent, const TSoftObjectPtr<UStaticMesh>& Soft, const FName Name) -> UStaticMeshComponent*
	{
		UStaticMesh* Mesh = Soft.IsNull() ? nullptr : Soft.LoadSynchronous();
		if (!Mesh) return nullptr;
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, Name);
		C->SetStaticMesh(Mesh);
		C->SetupAttachment(Parent);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->SetCastShadow(true);
		C->RegisterComponent();
		return C;
	};
	BodyMesh = MakeMesh(VisualRoot, LoadedDef->Body, TEXT("BodyMesh"));
	for (const FHtsVehiclePart& P : LoadedDef->Parts)
	{
		UStaticMeshComponent* C = MakeMesh(VisualRoot, P.Mesh, P.Name);
		if (C) PartMeshes.Add(P.Name, C);
		if (C && P.Name == FName(TEXT("Steering_Wheel"))) SteeringWheelMesh = C;
		else if (C && P.Name == FName(TEXT("Mirror_L"))) MirrorMesh[0] = C;
		else if (C && P.Name == FName(TEXT("Mirror_R"))) MirrorMesh[1] = C;
	}
	// the lamps at this model's lenses (Hts::PlayerLampLayout, measured from the meshes); a vehicle with no layout drives dark
	Hts::LampLayout LampAt;
	if (BodyMesh && Hts::PlayerLampLayout(TCHAR_TO_UTF8(*LoadedDef->VehicleId.ToString()), LampAt))
	{
		Lamps = NewObject<UHtsVehicleLampsComponent>(this, TEXT("Lamps"));
		Lamps->Setup(BodyMesh, LampAt);
	}
	else UE_LOG(LogTemp, Warning, TEXT("HtsTruck: no lamp layout for %s: it drives without lamps (add it to Hts::PlayerLampLayout)"), *LoadedDef->VehicleId.ToString());
	if (SteeringWheelMesh && SteeringWheelMesh->GetStaticMesh())
	{
		// the wheel turns about its centre (the bounds) on its axle (the thinnest side of the disc, pointing forward); the mesh pivot is the model origin, so the rotation carries the pivot
		const FBoxSphereBounds B = SteeringWheelMesh->GetStaticMesh()->GetBounds();
		SteerPivot = B.Origin;
		int32 Min = 0;
		if (B.BoxExtent.Y < B.BoxExtent[Min]) Min = 1;
		if (B.BoxExtent.Z < B.BoxExtent[Min]) Min = 2;
		FVector Axis = FVector::ZeroVector;
		Axis[Min] = 1.0;
		const FVector FwdMesh = FRotator(0.f, LoadedDef->ArtYawDeg, 0.f).UnrotateVector(FVector::ForwardVector);
		if (FVector::DotProduct(Axis, FwdMesh) < 0.0) Axis = -Axis;
		SteerAxis = Axis;
		// the true column axis and hub from the vertices (HtsVeh::FitDisc): the cab's wheel is tilted, the thinnest side of the bounding box is not its column and the wheel swung. The vertex data is on the CPU
		// in the editor; a cooked build without CPU access keeps the box (to be baked into the data of the model before shipping)
		FString FitNote = TEXT("box (no vertex data)");
		if (const FStaticMeshRenderData* RD = SteeringWheelMesh->GetStaticMesh()->GetRenderData())
			if (RD->LODResources.Num() > 0)
			{
				const FPositionVertexBuffer& PB = RD->LODResources[0].VertexBuffers.PositionVertexBuffer;
				const uint32 NV = PB.GetNumVertices();
				std::vector<HtsVeh::Vec3> Pts;
				if (NV >= 8 && PB.GetVertexData() != nullptr)
				{
					const uint32 Step = FMath::Max<uint32>(1, NV / 6000);
					for (uint32 V = 0; V < NV; V += Step) { const FVector3f Q = PB.VertexPosition(V); Pts.push_back(HtsVeh::Vec3{ Q.X, Q.Y, Q.Z }); }
				}
				const HtsVeh::DiscFit Fit = HtsVeh::FitDisc(Pts);
				if (Fit.bOk)
				{
					FVector N(Fit.Normal.X, Fit.Normal.Y, Fit.Normal.Z);
					if (FVector::DotProduct(N, FwdMesh) < 0.0) N = -N;
					SteerAxis = N.GetSafeNormal();
					SteerPivot = FVector(Fit.Centre.X, Fit.Centre.Y, Fit.Centre.Z);
					FitNote = FString::Printf(TEXT("fitted from %d vertices"), static_cast<int32>(Pts.size()));
				}
				else FitNote = FString::Printf(TEXT("box (%d vertices, no disc found)"), static_cast<int32>(Pts.size()));
			}
#if !UE_BUILD_SHIPPING
		UE_LOG(LogTemp, Log, TEXT("HtsTruck: STEERWHEEL axis (%.3f %.3f %.3f) hub (%.1f %.1f %.1f) cm in the mesh, %s; box axis (%.0f %.0f %.0f)"), SteerAxis.X, SteerAxis.Y, SteerAxis.Z, SteerPivot.X, SteerPivot.Y, SteerPivot.Z, *FitNote, Axis.X, Axis.Y, Axis.Z);
		SteerNote = FString::Printf(TEXT("steering wheel axis (%.3f %.3f %.3f) hub (%.1f %.1f %.1f) cm, %s"), SteerAxis.X, SteerAxis.Y, SteerAxis.Z, SteerPivot.X, SteerPivot.Y, SteerPivot.Z, *FitNote);
#endif
	{
		double R = 0.0; for (int32 k = 0; k < 3; ++k) if (k != Min) R = FMath::Max(R, B.BoxExtent[k]);
		SteerRadius = static_cast<float>(R);
	}
		bSteerWheelOk = true;

		// the driver's eye from the wheel (a seated head behind and above the hub, on the wheel's side: a right-hand-drive cab gets its eye on the right): used when it lies within 1.5 m of the authored eye
		const FTransform HullT = Hull->GetComponentTransform();
		const FTransform WheelT = SteeringWheelMesh->GetComponentTransform();
		const FVector WheelM = HullT.InverseTransformPosition(WheelT.TransformPosition(SteerPivot)) * 0.01;
		const FVector AxisV = HullT.GetRotation().Inverse().RotateVector(WheelT.GetRotation().RotateVector(SteerAxis));
		const HtsVeh::Vec3 Eye = HtsVeh::EyeFromWheel(HtsVeh::Vec3{ WheelM.X, WheelM.Y, WheelM.Z }, HtsVeh::Vec3{ AxisV.X, AxisV.Y, AxisV.Z });
		const bool bUse = HtsVeh::EyeIsPlausible(Eye, HtsVeh::Vec3{ LoadedDef->CameraEye.X, LoadedDef->CameraEye.Y, LoadedDef->CameraEye.Z });
		if (bUse) { const HtsVeh::Vec3 Side = HtsVeh::EyeOnSide(Eye, DriverSideNow); CockpitCam->SetRelativeLocation(FVector(Side.X, Side.Y, Side.Z) * 100.0); }
#if !UE_BUILD_SHIPPING
		UE_LOG(LogTemp, Log, TEXT("HtsTruck: COCKPIT eye authored (%.2f %.2f %.2f) wheel (%.2f %.2f %.2f) axis (%.2f %.2f %.2f) derived (%.2f %.2f %.2f) %s"), LoadedDef->CameraEye.X, LoadedDef->CameraEye.Y, LoadedDef->CameraEye.Z,
			WheelM.X, WheelM.Y, WheelM.Z, AxisV.X, AxisV.Y, AxisV.Z, Eye.X, Eye.Y, Eye.Z, bUse ? TEXT("USED") : TEXT("kept the authored eye"));
		CockpitEyeNote = FString::Printf(TEXT("wheel (%.2f %.2f %.2f) m, authored eye (%.2f %.2f %.2f) m, derived eye (%.2f %.2f %.2f) m %s"), WheelM.X, WheelM.Y, WheelM.Z, LoadedDef->CameraEye.X, LoadedDef->CameraEye.Y, LoadedDef->CameraEye.Z, Eye.X, Eye.Y, Eye.Z, bUse ? TEXT("USED") : TEXT("not used"));
		const FVector EyeNow = CockpitCam->GetRelativeLocation() * 0.01;
		LogCabSight(TEXT("spawn"), HtsVeh::Vec3{ EyeNow.X, EyeNow.Y, EyeNow.Z });
#endif
	}
	const int32 NumWheels = LoadedDef->Wheels.Num();
	for (int32 i = 0; i < NumWheels; ++i)
	{
		USceneComponent* Pivot = NewObject<USceneComponent>(this, *FString::Printf(TEXT("HubPivot%d"), i));
		Pivot->SetupAttachment(Hull);
		Pivot->RegisterComponent();
		HubPivots.Add(Pivot);
		const FVector Rest = i / 2 < S.Axles.Num() ? FVector(S.Axles[i / 2].X, (i % 2 ? 1.f : -1.f) * S.Axles[i / 2].HalfTrack, S.Axles[i / 2].TyreRadius) : FVector::ZeroVector;
		Pivot->SetRelativeLocation(Rest * 100.0);
		if (UStaticMeshComponent* W = MakeMesh(Pivot, LoadedDef->Wheels[i].Mesh, *FString::Printf(TEXT("Wheel%d"), i)))
		{
			W->SetRelativeRotation(FRotator(0.f, LoadedDef->ArtYawDeg, 0.f));
			W->SetRelativeLocation((LoadedDef->ArtOffset - Rest) * 100.0);
			WheelMeshes.Add(W);
		}
	}
	CreateMirrors();
	CreateCabLight();
	LoadCabNeedles();
}

HtsVeh::DriverSide AHtsTruckPawn::ReadDriverSide() const
{
	// the side of the driver: the data file; left (the side of the models in the build) when it is missing or says nothing usable
	FString Text;
	TSharedPtr<FJsonObject> Root;
	FString Name;
	if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectDir() / TEXT("Data/Vehicles/cab_side.json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid()) Root->TryGetStringField(TEXT("side"), Name);
	return HtsVeh::DriverSideFromName(TCHAR_TO_UTF8(*Name), HtsVeh::DriverSide::Left);
}

void AHtsTruckPawn::LoadCabNeedles()
{
	CabNeedles.Reset();
	if (!LoadedDef) return;
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectDir() / TEXT("Data/Vehicles/cab_gauges.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) return;
	// the model = the folder of the body mesh (/Game/HimalayanTruckSim/Vehicles/<model>/Body)
	FString Left, Right;
	LoadedDef->Body.ToSoftObjectPath().ToString().Split(TEXT("/"), &Left, &Right, ESearchCase::CaseSensitive, ESearchDir::FromEnd);
	FString Model, Rest;
	if (!Left.Split(TEXT("/"), &Rest, &Model, ESearchCase::CaseSensitive, ESearchDir::FromEnd)) return;
	const TArray<TSharedPtr<FJsonValue>>* Models = nullptr;
	if (!Root->TryGetArrayField(TEXT("models"), Models)) return;
	auto Vec3 = [](const TSharedPtr<FJsonObject>& O, const TCHAR* Field, FVector& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!O->TryGetArrayField(Field, A) || A->Num() < 3) return false;
		Out = FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
		return true;
	};
	for (const TSharedPtr<FJsonValue>& M : *Models)
	{
		const TSharedPtr<FJsonObject>* MO = nullptr;
		FString Name;
		const TArray<TSharedPtr<FJsonValue>>* Needles = nullptr;
		if (!M.IsValid() || !M->TryGetObject(MO) || !(*MO)->TryGetStringField(TEXT("folder"), Name) || Name != Model || !(*MO)->TryGetArrayField(TEXT("needles"), Needles)) continue;
		for (const TSharedPtr<FJsonValue>& V : *Needles)
		{
			const TSharedPtr<FJsonObject>* NO = nullptr;
			FString Part, Source;
			FCabNeedle N;
			if (!V.IsValid() || !V->TryGetObject(NO) || !(*NO)->TryGetStringField(TEXT("part"), Part) || !(*NO)->TryGetStringField(TEXT("source"), Source)) continue;
			N.Source = HtsVeh::GaugeSourceFromName(TCHAR_TO_UTF8(*Source));
			TObjectPtr<UStaticMeshComponent>* CompP = PartMeshes.Find(FName(*Part));
			UStaticMeshComponent* Comp = CompP ? CompP->Get() : nullptr;
			double Mn = 0.0, Mx = 0.0, Sw = 0.0;
			if (N.Source == HtsVeh::GaugeSource::None || !Comp || !VisualRoot || !Vec3(*NO, TEXT("pivot"), N.Pivot) || !Vec3(*NO, TEXT("axis"), N.Axis) || N.Axis.IsNearlyZero()) continue;
			(*NO)->TryGetNumberField(TEXT("min"), Mn); (*NO)->TryGetNumberField(TEXT("max"), Mx); (*NO)->TryGetNumberField(TEXT("sweep_deg"), Sw);
			// pivot and axis come in vehicle space (m): into the space of the part (the mesh as imported, under the visual root), where its rotation about the pivot is set
			const FTransform HullT = Hull->GetComponentTransform(), RootT = VisualRoot->GetComponentTransform();
			N.Pivot = RootT.InverseTransformPosition(HullT.TransformPosition(N.Pivot * 100.0));
			N.Axis = RootT.GetRotation().Inverse().RotateVector(HullT.GetRotation().RotateVector(N.Axis.GetSafeNormal()));
			N.Comp = Comp; N.Axis = N.Axis.GetSafeNormal();
			N.Min = static_cast<float>(Mn); N.Max = static_cast<float>(Mx); N.SweepDeg = static_cast<float>(Sw);
			CabNeedles.Add(N);
		}
	}
#if !UE_BUILD_SHIPPING
	UE_LOG(LogTemp, Log, TEXT("HtsTruck: %d cab gauge needles for model '%s'"), CabNeedles.Num(), *Model);
#endif
}

namespace
{
	TAutoConsoleVariable<float> CVarHtsCabLight(TEXT("hts.CabLight"), static_cast<float>(HtsVeh::Cockpit::CabLightDefaultCd), TEXT("Intensity (candela) of the faint fill light inside the cab in the cab view, so the dash is readable in shade; 0 = off."), ECVF_Default);
}

double AHtsTruckPawn::RealAltitudeM() const
{
	const UHtsWorldStateSubsystem* WS = UHtsWorldStateSubsystem::Get(this);
	return Hull ? HtsEnv::RealAltitudeM(Hull->GetComponentLocation().Z, WS ? static_cast<double>(WS->GetAltitudeScale()) : 1.0) : 0.0;
}

void AHtsTruckPawn::CreateCabLight()
{
	if (!Hull || !CockpitCam || CabLight) return;
	UPointLightComponent* L = NewObject<UPointLightComponent>(this, TEXT("CabLight"));
	L->SetupAttachment(Hull);
	L->SetMobility(EComponentMobility::Movable);
	L->SetRelativeLocation(CockpitCam->GetRelativeLocation() + FVector(-15.0, 0.0, 15.0));         // a little behind and above the eye: it lights what the driver sees
	L->IntensityUnits = ELightUnits::Candelas;
	L->SetCastShadows(false);                                                                       // no shadow: a cheap fill
	L->SetAttenuationRadius(280.f);
	L->SetSourceRadius(12.f);
	L->SetLightColor(FLinearColor(1.0f, 0.96f, 0.88f));
	L->SetIntensity(0.f);
	L->SetVisibility(false);
	L->RegisterComponent();
	CabLight = L;
}

void AHtsTruckPawn::UpdateCabLight()
{
	if (!CabLight) return;
	// the light fades out with the daylight (the night exposure would turn the cab white); without a world state the hour is unknown: no light
	const UHtsWorldStateSubsystem* WS = UHtsWorldStateSubsystem::Get(this);
	const double Day = HtsVeh::CabLightDayFactor(WS ? static_cast<double>(WS->GetTimeOfDayHours()) : std::nan(""));
	const float I = static_cast<float>(HtsVeh::CabLightCandela(ViewIndex, CVarHtsCabLight.GetValueOnGameThread(), Day));
	CabLight->SetVisibility(I > 0.f);
	CabLight->SetIntensity(I);
}

void AHtsTruckPawn::UpdateCabNeedles(float Dt)
{
	if (CabNeedles.IsEmpty() || Dt <= 0.f) return;
	const UHtsEconomySubsystem* Eco = UHtsEconomySubsystem::Get(this);
	const float A = 1.f - FMath::Exp(-Dt / 0.1f);
	for (FCabNeedle& N : CabNeedles)
	{
		UStaticMeshComponent* C = N.Comp.Get();
		if (!C) continue;
		double Value = 0.0;
		switch (N.Source)
		{
		case HtsVeh::GaugeSource::Speed: Value = FMath::Abs(LastOutput.SpeedMs) * 3.6; break;
		case HtsVeh::GaugeSource::Rpm: Value = LastOutput.EngineRpm; break;
		case HtsVeh::GaugeSource::Air: Value = LastOutput.AirBar; break;
		case HtsVeh::GaugeSource::Fuel: Value = Eco && Eco->TankCapacity() > 0.0 ? Eco->TankLitres() / Eco->TankCapacity() : 0.0; break;
		default: break;                                                         // coolant, oil, volts: the sim has no value yet, the needle rests
		}
		const float Target = static_cast<float>(HtsVeh::NeedleAngleDeg(Value, N.Min, N.Max, N.SweepDeg));
		N.Shown += (Target - N.Shown) * A;
		const FQuat Q(N.Axis, FMath::DegreesToRadians(N.Shown));
		C->SetRelativeLocationAndRotation(N.Pivot - Q.RotateVector(N.Pivot), Q);
	}
}

namespace
{
	TAutoConsoleVariable<int32> CVarHtsMirrors(TEXT("hts.Mirrors"), 1, TEXT("Cab mirrors with live reflections in the cab view: 1 on (default), 0 off (the settings page)."), ECVF_Default);
}

void AHtsTruckPawn::SetMirrorsEnabled(bool bOn) { CVarHtsMirrors->Set(bOn ? 1 : 0); }
bool AHtsTruckPawn::MirrorsEnabled() { return CVarHtsMirrors.GetValueOnGameThread() != 0; }

void AHtsTruckPawn::CreateMirrors()
{
	namespace Mi = HtsVeh::Mirrors;
	if (!Hull) return;
	for (int32 I = 0; I < 2; ++I)
	{
		UStaticMeshComponent* M = MirrorMesh[I];
		if (!M || !M->GetStaticMesh() || MirrorCap[I]) continue;
		UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>(this);
		RT->RenderTargetFormat = RTF_RGBA8;
		RT->bAutoGenerateMips = false;
		RT->InitAutoFormat(Mi::Width, Mi::Height);
		RT->UpdateResourceImmediate(true);
		USceneCaptureComponent2D* Cap = NewObject<USceneCaptureComponent2D>(this, *FString::Printf(TEXT("MirrorCapture%d"), I));
		Cap->SetupAttachment(Hull);
		Cap->SetRelativeLocation(Hull->GetComponentTransform().InverseTransformPosition(M->Bounds.Origin) + FVector(0.0, Mi::CaptureOffsetY(I == 0) * 100.0, 0.0));        // outward of the housing: the truck's own side stays out of the picture (Test_Mirrors)
		Cap->SetRelativeRotation(FRotator(static_cast<float>(Mi::CapturePitchDeg), static_cast<float>(Mi::LookYawDeg(I == 0)), 0.f));
		Cap->TextureTarget = RT;
		Cap->CaptureSource = SCS_FinalColorLDR;
		Cap->FOVAngle = static_cast<float>(Mi::FovDeg);
		Cap->bCaptureEveryFrame = false;                          // the pawn renders it at 20 Hz while it is on screen (UpdateMirrors)
		Cap->bCaptureOnMovement = false;
		Cap->bAlwaysPersistRenderingState = true;                 // the exposure and the temporal state stay between the renders
		Cap->MaxViewDistanceOverride = 25000.f;                   // a mirror shows what is near: 250 m
		Cap->LODDistanceFactor = 2.f;                             // coarser levels of detail than the main view
		Cap->ShowFlags.SetMotionBlur(false);
		Cap->ShowFlags.SetBloom(false);
		Cap->ShowFlags.SetDepthOfField(false);
		Cap->ShowFlags.SetAmbientOcclusion(false);
		Cap->ShowFlags.SetScreenSpaceReflections(false);
		Cap->HideComponent(M);                                    // the capture camera sits in the housing
		Cap->RegisterComponent();
		MirrorCap[I] = Cap;
		MirrorRT[I] = RT;
	}
}

void AHtsTruckPawn::UpdateMirrors(float Dt)
{
	if (!MirrorCap[0] && !MirrorCap[1]) return;
	const bool bWanted = MirrorsWanted();
	const bool Vis[2] = { bWanted && bMirrorTile[0] && MirrorCap[0] != nullptr, bWanted && bMirrorTile[1] && MirrorCap[1] != nullptr };
	const int32 K = MirrorSched.Next(Dt, Vis, 2);
	if (K >= 0)
	{
		const double T0 = FPlatformTime::Seconds();
		MirrorCap[K]->CaptureScene();
		MirrorMsSum += (FPlatformTime::Seconds() - T0) * 1000.0;
		bMirrorImage[K] = true;
		++MirrorRenders;
	}
	++MirrorFrames;
	bMirrorTile[0] = bMirrorTile[1] = false;                      // the HUD sets them again every frame it draws (not in a menu, not in the cinematic view)
#if !UE_BUILD_SHIPPING
	if (MirrorFrames >= 600 && MirrorRenders > 0)
	{
		AppendTestLog(FString::Printf(TEXT("MIRRORS %d renders in %d frames, %.3f ms a frame (game thread), %.3f ms a render"), MirrorRenders, MirrorFrames, MirrorMsSum / MirrorFrames, MirrorMsSum / MirrorRenders));
		MirrorMsSum = 0.0; MirrorFrames = 0; MirrorRenders = 0;
	}
#endif
}

void AHtsTruckPawn::AddLowShapes(const UHtsVehicleSpec& S)
{
	// The wheels are rays, not shapes, and the body boxes start about 0.95 m over the road: a parapet, rock or bumper-high wall of 0.4 .. 0.95 m used to pass under the body and
	// met only the wheel rays, which pushed the truck up (it flew). Low shapes (bumper, rear bumper, a skirt along each side, z 0.40 .. 0.95 m) meet such an obstacle with the body;
	// curbs under 0.4 m still go under them and are the suspension's business. A material without bounce (and minimum restitution) makes every contact a slow-down, not a rebound.
	if (!HitMaterial)
	{
		HitMaterial = NewObject<UPhysicalMaterial>(this, TEXT("HitMaterial"));
		HitMaterial->Restitution = 0.f;
		HitMaterial->bOverrideRestitutionCombineMode = true;
		HitMaterial->RestitutionCombineMode = EFrictionCombineMode::Min;
		HitMaterial->Friction = 0.3f;
		HitMaterial->StaticFriction = 0.4f;
		HitMaterial->bOverrideFrictionCombineMode = true;
		HitMaterial->FrictionCombineMode = EFrictionCombineMode::Min;
	}
	HullBody->SetPhysMaterialOverride(HitMaterial);
	HullCab->SetPhysMaterialOverride(HitMaterial);
	for (UBoxComponent* B : { LowFront.Get(), LowRear.Get(), LowSideL.Get(), LowSideR.Get() }) B->SetPhysMaterialOverride(HitMaterial);
	if (S.Axles.Num() == 0) return;
	float XFront = -1e9f, XRear = 1e9f, HalfW = 0.f;
	for (const FHtsAxle& A : S.Axles) { XFront = FMath::Max(XFront, A.X); XRear = FMath::Min(XRear, A.X); HalfW = FMath::Max(HalfW, A.HalfTrack + 0.5f * A.TyreWidth); }
	const float CabFront = S.CabBoxSize.IsNearlyZero() ? XFront + 1.f : static_cast<float>(S.CabBoxCentre.X + 0.5 * S.CabBoxSize.X);
	const float BodyRear = static_cast<float>(S.BodyBoxCentre.X - 0.5 * S.BodyBoxSize.X);
	constexpr float Z0 = 0.40f, Z1 = 0.95f;                 // m over the road
	const float Zc = 0.5f * (Z0 + Z1), Zh = 0.5f * (Z1 - Z0);
	auto Set = [](UBoxComponent* B, const FVector& CentreM, const FVector& HalfM)
	{
		B->SetBoxExtent(HalfM * 100.0);
		B->SetRelativeLocation(CentreM * 100.0);
	};
	Set(LowFront, FVector(CabFront - 0.2f, 0.f, Zc), FVector(0.2f, HalfW, Zh));
	Set(LowRear, FVector(BodyRear + 0.2f, 0.f, Zc), FVector(0.2f, HalfW, Zh));
	const float SideX0 = BodyRear + 0.4f, SideX1 = CabFront - 0.4f;
	if (SideX1 > SideX0)
	{
		Set(LowSideL, FVector(0.5f * (SideX0 + SideX1), -(HalfW - 0.10f), Zc), FVector(0.5f * (SideX1 - SideX0), 0.10f, Zh));
		Set(LowSideR, FVector(0.5f * (SideX0 + SideX1), HalfW - 0.10f, Zc), FVector(0.5f * (SideX1 - SideX0), 0.10f, Zh));
	}
	else for (UBoxComponent* B : { LowSideL.Get(), LowSideR.Get() }) B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AHtsTruckPawn::SetCargoTonnes(float Tonnes)
{
	if (!Spec || !FMath::IsFinite(Tonnes)) return;
	const float New = FMath::Clamp(Tonnes, 0.f, Spec->MaxCargoTonnes);
	if (FMath::IsNearlyEqual(New, CargoTonnes, 0.01f)) return;
	CargoTonnes = New;
	if (!Sim.IsValid()) return;
	ApplyMass();
	UE_LOG(LogTemp, Log, TEXT("HtsTruck: cargo %.1f t"), CargoTonnes);
}

void AHtsTruckPawn::ApplyMass()
{
	const UHtsVehicleSpec& S = *Spec;
	const float CargoShare = S.MaxCargoTonnes > 0.f ? FMath::Clamp(CargoTonnes / S.MaxCargoTonnes, 0.f, 1.f) : 0.f;
	const float MassKg = (S.KerbTonnes + FMath::Min(CargoTonnes, S.MaxCargoTonnes)) * 1000.f;
	const FVector Cog(FMath::Lerp(S.CogXEmpty, S.CogXLoaded, CargoShare), 0.f, FMath::Lerp(S.CogHeightEmpty, S.CogHeightLoaded, CargoShare));
	// the body: the truck less the unsprung wheels (wheel hop: they are their own masses in the core; 0 unsprung = the whole truck). The collision boxes welded to the hull (body, cab, the low boxes)
	// add their own mass on top of the hull's override, (volume x density)^0.75 each: 4.2 t on the Yak (the editor drive of 2026-10-26 carried 167 kN on its wheels standing on the flat, 17.0 t
	// for a 12.7 t truck). The hull's override is what the boxes leave (HtsVeh::HullMassForTotal, Test_StopStart.cpp); the boxes keep their share, it spreads the inertia over the body
	const float BodyKg = MassKg - Sim->UnsprungTotalKg();
	Hull->SetMassOverrideInKg(NAME_None, BodyKg, true);
	if (const FBodyInstance* B0 = Hull->GetBodyInstance()) Hull->SetMassOverrideInKg(NAME_None, static_cast<float>(HtsVeh::HullMassForTotal(BodyKg, B0->GetBodyMass(), BodyKg)), true);
	if (FBodyInstance* BI = Hull->GetBodyInstance())
	{
		// the centre of mass where the spec has it (the welded boxes would put it somewhere between them)
		const FVector Current = GetActorTransform().InverseTransformPosition(BI->GetCOMPosition());
		BI->COMNudge += (Cog * 100.0 - Current);
		BI->UpdateMassProperties();
	}
	Sim->SetMassLayout(MassKg, Cog);
}

void AHtsTruckPawn::SetupSim()
{
	const UHtsVehicleSpec& S = *Spec;
	const float CargoShare = S.MaxCargoTonnes > 0.f ? FMath::Clamp(CargoTonnes / S.MaxCargoTonnes, 0.f, 1.f) : 0.f;
	const float MassKg = (S.KerbTonnes + FMath::Min(CargoTonnes, S.MaxCargoTonnes)) * 1000.f;
	const FVector Cog(FMath::Lerp(S.CogXEmpty, S.CogXLoaded, CargoShare), 0.f, FMath::Lerp(S.CogHeightEmpty, S.CogHeightLoaded, CargoShare));
	Sim = MakeShared<FHtsVehicleSim, ESPMode::ThreadSafe>(S, DrivelineMode);
	Hull->SetSimulatePhysics(true);
	Hull->SetPhysicsMaxAngularVelocityInDegrees(120.f);        // a hit can roll the truck at most this fast
	FBodyInstance* BI = Hull->GetBodyInstance();
	if (BI)
	{
		BI->SetMaxDepenetrationVelocity(150.f);
	}

	if (Audio) Audio->Setup(S);
	if (Smoke)
	{
		Smoke->Setup(LoadedDef ? LoadedDef->VehicleId : FName(TEXT("heavy_yak")), S, SwayRoot, FVector(0.f, 0.f, -SwayPivotZ));
#if !UE_BUILD_SHIPPING
		if (SmokeWarmArg >= 0.f) Smoke->SetEngineTemperature(SmokeWarmArg);
		if (FMath::IsFinite(SmokeAirArg.X)) Smoke->DebugAmbient(static_cast<float>(SmokeAirArg.X), static_cast<float>(SmokeAirArg.Y), static_cast<float>(RealAltitudeM()));
#endif
	}
	Sim->SetIgnoredActors({ this });
	ApplyMass();
	{ HtsVeh::WindParams WP; WP.Seed = static_cast<uint32_t>(WindSeed); WP.RegionScale = WindRegionScale; WP.PrevailingToDeg = WindToDeg; WindModel = HtsVeh::WindField(WP); }       // the wind model of this truck (used when bWindModel)
	if (BI) Sim->SetProxy(BI->GetPhysicsActor());
	if (UHtsVehiclePhysicsSubsystem* Sub = GetWorld()->GetSubsystem<UHtsVehiclePhysicsSubsystem>()) Sub->Register(Sim);
	UE_LOG(LogTemp, Log, TEXT("HtsTruck: %s, %.1f t, %d wheels, centre of mass (%.2f, %.2f, %.2f) m, body %s (%.2f t measured on the physics body), driveline %s"), *S.DisplayName.ToString(), MassKg * 0.001f, Sim->NumWheels(), Cog.X, Cog.Y, Cog.Z,
		BI && BI->GetPhysicsActor() ? TEXT("simulating") : TEXT("NOT simulating"), BI ? BI->GetBodyMass() * 0.001f : 0.f, Sim->UsesSlipDriveline() ? TEXT("slip") : TEXT("legacy"));
}

void AHtsTruckPawn::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Sim.IsValid() && GetWorld())
	{
		if (UHtsVehiclePhysicsSubsystem* Sub = GetWorld()->GetSubsystem<UHtsVehiclePhysicsSubsystem>()) Sub->Unregister(Sim);
	}
	if (bTrailerCoupled && Sim.IsValid()) Sim->ClearTrailer();
	Sim.Reset();
	Super::EndPlay(Reason);
}

bool AHtsTruckPawn::FindGround(FVector& OutCm) const
{
	if (!GetWorld()) return false;
	const FVector P = GetActorLocation();
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HtsTruckGround), false);
	Q.AddIgnoredActor(this);
	if (!GetWorld()->LineTraceSingleByChannel(Hit, FVector(P.X, P.Y, 600000.0), FVector(P.X, P.Y, -80000.0), ECC_Visibility, Q)) return false;
	OutCm = Hit.ImpactPoint;
	return true;
}

void AHtsTruckPawn::ApplyViewArm(int32 View)
{
	// the spring arm serves the near chase (2), far chase (3) and orbit (6) views; the numbers come from the vehicle def, which defaults to Vehicle/Core/HtsVehView.h
	FVector A(Chase::DistanceM, Chase::PivotHeightM, Chase::PitchDeg);       // arm length, pivot height, pitch down
	float PivotX = 0.f, Fov = static_cast<float>(Chase::FovDeg);
	if (View == 2)
	{
		if (LoadedDef) A = FVector(LoadedDef->ChaseDistance, LoadedDef->ChasePivotHeight, Chase::PitchDeg);
	}
	else if (View == 3)
	{
		A = LoadedDef ? LoadedDef->ChaseFarArm : FVector(Views::ChaseFar.DistanceM, Views::ChaseFar.PivotHeightM, Views::ChaseFar.PitchDeg);
		Fov = static_cast<float>(Views::ChaseFar.FovDeg);
	}
	else if (View == 6)
	{
		A = LoadedDef ? LoadedDef->OrbitArm : FVector(Views::Orbit.DistanceM, Views::Orbit.PivotHeightM, Views::Orbit.PitchDeg);
		PivotX = LoadedDef ? LoadedDef->OrbitPivotX : static_cast<float>(Views::Orbit.PivotX);
		Fov = static_cast<float>(Views::Orbit.FovDeg);
	}
	else return;
	Arm->SetRelativeLocation(FVector(PivotX * 100.f, 0.f, A.Y * 100.f));
	Arm->TargetArmLength = static_cast<float>(A.X * 100.0);
	ChasePitchDeg = static_cast<float>(A.Z);
	ChaseCam->SetFieldOfView(Fov);
}

void AHtsTruckPawn::SetView(int32 View)
{
	View = View >= 1 && View <= ViewCount ? View : DefaultView;
	if (View == ViewIndex) { if (View == 1) { LookYaw = 0.f; LookPitch = 0.f; } return; }          // the cab view key again: look straight ahead (the look stays otherwise)
	const int32 PrevView = ViewIndex;
	ViewIndex = View;
	bCockpitView = View == 1;
	ViewAge = 0.f;
	CineT = 0.f;
	LookYaw = 0.f; LookPitch = 0.f; LookIdle = 99.f;
	LookYawShown.Snap(0.0); LookPitchShown.Snap(0.0);                          // a new view starts straight ahead, not swinging from the old one
	ApplyViewArm(View);
	if (bHaveCamPose && HtsVeh::BlendBetweenViews(PrevView, View)) { BlendFromLoc = LastCamLoc; BlendFromRot = LastCamRot; BlendFromFov = LastCamFov; ViewBlendT = 0.f; }      // a blend of 0.3 s from where the picture is now; into or out of the cab and bumper cameras a cut (the path would cross the roof)
	else ViewBlendT = 99.f;
}

bool AHtsTruckPawn::ComputeViewPose(int32 View, FVector& OutLoc, FQuat& OutRot, float& OutFov) const
{
	if (!Hull || !ChaseCam || !CockpitCam) return false;
	const FQuat LookQ(FRotator(static_cast<float>(LookPitchShown.Value()), FRotator::NormalizeAxis(static_cast<float>(LookYawShown.Value()) + 180.f * LookBackBlend), 0.f));
	switch (View)
	{
	case 1:
		OutLoc = CockpitCam->GetComponentLocation(); OutRot = CockpitCam->GetComponentQuat(); OutFov = CockpitCam->FieldOfView;
		return true;
	case 2: case 3: case 6:
		OutLoc = ChaseCam->GetComponentLocation(); OutRot = ChaseCam->GetComponentQuat(); OutFov = ChaseCam->FieldOfView;
		return true;
	case 4: case 5:
	{
		// a camera fixed to the body (vehicle space, m); the free look turns it in place
		const FTransform T = Hull->GetComponentTransform();
		FVector Pos = LoadedDef ? LoadedDef->FrontLowPos : FVector(Views::HoodPos.X, Views::HoodPos.Y, Views::HoodPos.Z);
		FQuat Base = FQuat::Identity;
		OutFov = static_cast<float>(Views::HoodFovDeg);
		if (View == 5)
		{
			Pos = LoadedDef ? LoadedDef->SideViewPos : FVector(Views::SidePos.X, Views::SidePos.Y, Views::SidePos.Z);
			const FVector Target = LoadedDef ? LoadedDef->SideViewTarget : FVector(Views::SideTarget.X, Views::SideTarget.Y, Views::SideTarget.Z);
			Base = FRotationMatrix::MakeFromX(Target - Pos).ToQuat();
			OutFov = static_cast<float>(Views::SideFovDeg);
		}
		OutLoc = T.TransformPosition(Pos * 100.0);
		OutRot = T.GetRotation() * Base * LookQ;
		return true;
	}
	case 7:
	{
		// a slow circle round the middle of the truck in its heading frame (no pitch or roll of the body), always looking at it
		const FVector Target = LoadedDef ? LoadedDef->CinematicTarget : FVector(Views::CineTarget.X, Views::CineTarget.Y, Views::CineTarget.Z);
		const float Radius = LoadedDef ? LoadedDef->CinematicRadius : static_cast<float>(Views::CineRadiusM);
		const FQuat YawQ(FVector::UpVector, FMath::DegreesToRadians(GetActorRotation().Yaw));
		const HtsVeh::Vec3 Off = HtsVeh::CinematicOffset(CineT);
		const double Scale = Radius / Views::CineRadiusM;
		const FVector Centre = GetActorLocation() + YawQ.RotateVector(Target * 100.0);
		OutLoc = Centre + YawQ.RotateVector(FVector(Off.X * Scale, Off.Y * Scale, Off.Z) * 100.0);
		OutRot = FRotationMatrix::MakeFromX(Centre - OutLoc).ToQuat();
		OutFov = static_cast<float>(Views::CineFovDeg);
		return true;
	}
	default:
		return false;
	}
}

void AHtsTruckPawn::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);                      // the post process and the aspect settings of the active camera
	const bool bNewFrame = GFrameCounter != LastCalcFrame;
	if (bNewFrame)
	{
		LastCalcFrame = GFrameCounter;
		if (ViewAge >= 0.f) ViewAge += DeltaTime;
		ViewBlendT += DeltaTime;
		if (ViewIndex == 7) CineT += DeltaTime;
	}
	FVector Loc; FQuat Rot; float Fov;
	if (!ComputeViewPose(ViewIndex, Loc, Rot, Fov)) return;
	if (ViewBlendT < Views::BlendS)
	{
		const float W = static_cast<float>(BlendWeight(ViewBlendT));
		Loc = FMath::Lerp(BlendFromLoc, Loc, W);
		Rot = FQuat::Slerp(BlendFromRot, Rot, W);
		Fov = FMath::Lerp(BlendFromFov, Fov, W);
	}
	GuardCamera(Loc, DeltaTime, bNewFrame);                      // after the blend: every view, one place
	if (CamFallbackShown > 0.001f && HtsVeh::ViewSweeps(ViewIndex))       // a wall blocks every chase camera: the cab view, blended in and out (CamGuard::WallFallback)
	{
		FVector CabLoc; FQuat CabRot; float CabFov;
		if (ComputeViewPose(1, CabLoc, CabRot, CabFov))
		{
			const float S = static_cast<float>(BlendWeight(CamFallbackShown));
			Loc = FMath::Lerp(Loc, CabLoc, S); Rot = FQuat::Slerp(Rot, CabRot, S); Fov = FMath::Lerp(Fov, CabFov, S);
		}
	}
	bHaveCamPose = true;
	LastCamLoc = Loc; LastCamRot = Rot; LastCamFov = Fov;
	OutResult.Location = Loc;
	OutResult.Rotation = Rot.Rotator();
	OutResult.FOV = Fov;
}

void AHtsTruckPawn::GuardCamera(FVector& Loc, float Dt, bool bNewFrame)
{
	UWorld* World = GetWorld();
	if (!World || !Arm) return;
	namespace CG = HtsVeh::CamGuard;
	if (Trailer.Get() != CamIgnoredTrailer.Get())
	{
		CamTraceParams.ClearIgnoredActors();
		CamTraceParams.AddIgnoredActor(this);                    // every component of the truck (body, cargo boxes, welded collision shapes, wheels) belongs to this one actor
		if (Trailer) CamTraceParams.AddIgnoredActor(Trailer);
		CamIgnoredTrailer = Trailer;
	}
	const bool bArm = ViewIndex == 2 || ViewIndex == 3 || ViewIndex == 6;
	const FVector Pivot = bArm ? Arm->GetComponentLocation() : GetActorLocation() + FVector(0.0, 0.0, 160.0);
	if (bNewFrame)
	{
		// 1. the floor, FIRST: the ground under the nominal camera (a line from just above the camera down: the true ground, also under a bridge; when that finds nothing or something far below, the camera
		//    is inside the ground: a second line from 6 m above it, accepted only when it is no higher than a 35 % climb over the truck). The camera is lifted to ground + clearance.
		bool bKnown = false;
		double GroundZm = 0.0;
		FHitResult H;
		if (World->LineTraceSingleByChannel(H, FVector(Loc.X, Loc.Y, Loc.Z + 100.0), FVector(Loc.X, Loc.Y, Loc.Z - 100000.0), ECC_Visibility, CamTraceParams)) { GroundZm = H.ImpactPoint.Z * 0.01; bKnown = true; }
		if (!bKnown || GroundZm < Loc.Z * 0.01 - 4.0)
		{
			FHitResult H2;
			if (World->LineTraceSingleByChannel(H2, FVector(Loc.X, Loc.Y, Loc.Z + 600.0), FVector(Loc.X, Loc.Y, Loc.Z - 100000.0), ECC_Visibility, CamTraceParams))
			{
				const double Z2 = H2.ImpactPoint.Z * 0.01;
				if (Z2 <= GetActorLocation().Z * 0.01 + 7.5 && (!bKnown || Z2 > GroundZm)) { GroundZm = Z2; bKnown = true; }
			}
		}
		CamLiftShownM = static_cast<float>(CamFloorHold.Lifted(Loc.Z * 0.01, GroundZm, bKnown, ViewIndex, Dt));
		if (CamShots.Num() > 0 && bKnown) CamLiftShownM = FMath::Max(CamLiftShownM, static_cast<float>(GroundZm + 1.5 - Loc.Z * 0.01));      // 31 Oct (head): TOUR SHOTS ONLY: the camera at least 1.5 m above the ground (the grass hid the eye-height pictures); the player's chase cam keeps its own clamp
		CamLiftMaxM = FMath::Max(CamLiftMaxM, CamLiftShownM);

		// 2. the wall response to the LIFTED camera (the road behind a descending truck is above the line to the unlifted camera: that was a "wall"): sphere sweeps from the pivot, as a ladder (HtsVeh::ResolveWall):
		//    pull in to a margin before the wall, never nearer than half the vehicle's length + 1.5 m (QA 2026-10-27: 3 m from the middle of a 12 m truck is inside its cargo box); a wall that is nearer: the
		//    camera rises (25 and 50 degrees more pitch, 25 m high at most); nothing helps: the cab view for as long as it lasts (CalcCamera blends). Only a steep surface or an overhang is a wall
		//    (IsWallNormal), not a pole (IsThinHit), not an underside the line passes under (IsOverheadSkim); a hit within a metre of the pivot is the vehicle's own body. The cockpit and the bumper camera are exempt.
		HtsVeh::WallResult Wall;
		if (HtsVeh::ViewSweeps(ViewIndex))
		{
			const FVector Lifted = Loc + FVector(0.0, 0.0, CamLiftShownM * 100.0);
			const FVector Dir = (Lifted - Pivot);
			const double DistM = Dir.Size() * 0.01;
			if (DistM > 0.01)
			{
				const double ArmM = bArm ? Arm->TargetArmLength * 0.01 : 0.0;
				const double FullM = ArmM > 0.0 ? FMath::Min(DistM, ArmM) : DistM;            // a camera that lags beyond the arm counts as hanging at the arm
				double MinX = 0.0, MaxX = 0.0;
				VehicleExtentX(MinX, MaxX);
				CamMinLenM = static_cast<float>(HtsVeh::MinChaseDistM(MinX, MaxX, FullM));
				const double HLen = FMath::Sqrt(Dir.X * Dir.X + Dir.Y * Dir.Y);
				const FVector HDir = HLen > 1.0 ? FVector(Dir.X / HLen, Dir.Y / HLen, 0.0) : GetActorForwardVector().GetSafeNormal2D() * -1.0;
				const double BaseElev = FMath::RadiansToDegrees(FMath::Atan2(Dir.Z, FMath::Max(HLen, 1.0)));
				const FCollisionShape Ball = FCollisionShape::MakeSphere(static_cast<float>(CG::SweepRadiusM * 100.0));
				// the world (visibility) and the traffic (its shells block the vehicle channel, not visibility: a camera swung into a car or a bus sat inside it): the nearer hit counts
				auto SweepBoth = [&](FHitResult& Out, const FVector& From, const FVector& To) -> bool
				{
					FHitResult HV;
					const bool bA = World->SweepSingleByChannel(Out, From, To, FQuat::Identity, ECC_Visibility, Ball, CamTraceParams);
					const bool bB = World->SweepSingleByChannel(HV, From, To, FQuat::Identity, ECC_Vehicle, Ball, CamTraceParams);
					if (bB && (!bA || HV.Distance < Out.Distance)) { Out = HV; return true; }
					return bA;
				};
				// the distance of a wall on the line from the pivot at this pitch and length (m), -1 when there is none or the thing is no wall
				auto SweepWall = [&](double ElevDeg, double LenM) -> double
				{
					const double E = FMath::DegreesToRadians(ElevDeg);
					const FVector D = HDir * FMath::Cos(E) + FVector(0.0, 0.0, FMath::Sin(E));
					FHitResult Hit;
					if (!SweepBoth(Hit, Pivot, Pivot + D * (LenM * 100.0)) || Hit.bStartPenetrating || !HtsVeh::IsWallNormal(Hit.ImpactNormal.Z)) return -1.0;
					const double HitM = Hit.Distance * 0.01;
					const double LineZ = Pivot.Z + D.Z * Hit.Distance;
					if (HtsVeh::IsOverheadSkim(Hit.ImpactPoint.Z, LineZ, Hit.ImpactNormal.Z)) return -1.0;
					if (HitM > CG::OwnBodyM)
					{
						// a pole: two more sweeps a little to the left and right of the first find nothing near this distance
						const FVector Side = FVector::CrossProduct(D, FVector::UpVector).GetSafeNormal() * (CG::ThinProbeM * 100.0);
						double Probe[2] = { -1.0, -1.0 };
						for (int32 S = 0; S < 2; ++S)
						{
							FHitResult H2;
							const FVector Off = S == 0 ? Side : -Side;
							if (SweepBoth(H2, Pivot + Off, Pivot + Off + D * (LenM * 100.0)) && !H2.bStartPenetrating && HtsVeh::IsWallNormal(H2.ImpactNormal.Z)) Probe[S] = H2.Distance * 0.01;
						}
						if (HtsVeh::IsThinHit(HitM, Probe[0], Probe[1])) return -1.0;
					}
#if !UE_BUILD_SHIPPING
					CamWallActor = Hit.GetActor() ? Hit.GetActor()->GetFName() : NAME_None;
					CamWallComp = Hit.GetComponent() ? Hit.GetComponent()->GetFName() : NAME_None;
					CamWallNote = FString::Printf(TEXT("hit %.1f m at pitch %.0f point (%.1f %.1f %.1f) normal z %.2f"), HitM, ElevDeg, Hit.ImpactPoint.X * 0.01, Hit.ImpactPoint.Y * 0.01, Hit.ImpactPoint.Z * 0.01, Hit.ImpactNormal.Z);
#endif
					return HitM;
				};
				Wall = HtsVeh::ResolveWall(FullM, CamMinLenM, BaseElev, SweepWall);
				Wall.PullM = FMath::Min(Wall.PullM, FMath::Max(FullM - CamMinLenM, 0.0));        // never above the arm, never under the minimum
			}
		}
		CamPullShownM = static_cast<float>(CamPullHold.Update(Wall.PullM, Dt));
		CamRaiseShownDeg = static_cast<float>(CamRaiseHold.Update(Wall.RaiseDeg, Dt));
		CamFallbackShown = static_cast<float>(CamFallback.Update(Wall.bBlocked, Dt));
		CamPullMaxM = FMath::Max(CamPullMaxM, CamPullShownM);
#if !UE_BUILD_SHIPPING
		if (CamLiftMaxM > CamLiftLogged + 0.25f) { CamLiftLogged = CamLiftMaxM; LogCamGround(TEXT("CAMGROUND")); }
		if (CamPullShownM > CamPullLogged + 1.0f) { CamPullLogged = CamPullShownM; LogCamGround(TEXT("CAMGROUND pull")); }
		if (Wall.bBlocked != bCamBlockedLogged) { bCamBlockedLogged = Wall.bBlocked; LogCamGround(Wall.bBlocked ? TEXT("CAMGROUND blocked, cab view") : TEXT("CAMGROUND unblocked")); }
#endif
	}
	Loc.Z += CamLiftShownM * 100.f;
	if (CamPullShownM > 0.001f || CamRaiseShownDeg > 0.01f)
	{
		const double ArmCapM = bArm ? Arm->TargetArmLength * 0.01 : 0.0;
		const HtsVeh::Vec3 P = HtsVeh::WallPosition(HtsVeh::Vec3{ Pivot.X * 0.01, Pivot.Y * 0.01, Pivot.Z * 0.01 }, HtsVeh::Vec3{ Loc.X * 0.01, Loc.Y * 0.01, Loc.Z * 0.01 }, CamPullShownM, CamRaiseShownDeg, ArmCapM);
		Loc = FVector(P.X * 100.0, P.Y * 100.0, P.Z * 100.0);
	}
}

double AHtsTruckPawn::VehicleExtentX(double& OutMinXM, double& OutMaxXM) const
{
	OutMinXM = -1.0; OutMaxXM = 1.0;
	if (Spec)
	{
		const UHtsVehicleSpec& S = *Spec;
		OutMinXM = S.BodyBoxCentre.X - S.BodyBoxSize.X * 0.5; OutMaxXM = S.BodyBoxCentre.X + S.BodyBoxSize.X * 0.5;
		if (!S.CabBoxSize.IsNearlyZero())
		{
			OutMinXM = FMath::Min(OutMinXM, S.CabBoxCentre.X - S.CabBoxSize.X * 0.5);
			OutMaxXM = FMath::Max(OutMaxXM, S.CabBoxCentre.X + S.CabBoxSize.X * 0.5);
		}
	}
	if (Trailer)
	{
		// the trailer's colliding bounds (a world box): its corners in this vehicle's frame
		FVector O, E;
		Trailer->GetActorBounds(true, O, E);
		const FTransform T = GetActorTransform();
		for (int32 I = 0; I < 8; ++I)
		{
			const FVector C = O + FVector((I & 1) ? E.X : -E.X, (I & 2) ? E.Y : -E.Y, (I & 4) ? E.Z : -E.Z);
			const double X = T.InverseTransformPosition(C).X * 0.01;
			OutMinXM = FMath::Min(OutMinXM, X); OutMaxXM = FMath::Max(OutMaxXM, X);
		}
	}
	return FMath::Max(-OutMinXM, OutMaxXM);
}

#if !UE_BUILD_SHIPPING
void AHtsTruckPawn::LogCamGround(const TCHAR* Tag)
{
	const FString Line = FString::Printf(TEXT("%s clamp max %.2f m (now %.2f m) pull-in max %.2f m (now %.2f m) raise %.0f deg cab %.2f min dist %.1f m arm %.1f m view %d wall %s / %s %s"), Tag, CamLiftMaxM, CamLiftShownM, CamPullMaxM, CamPullShownM,
		CamRaiseShownDeg, CamFallbackShown, CamMinLenM, Arm ? Arm->TargetArmLength * 0.01f : 0.f, ViewIndex, *CamWallActor.ToString(), *CamWallComp.ToString(), *CamWallNote);
	UE_LOG(LogTemp, Log, TEXT("HtsTruck: %s"), *Line);
	if (!LogFile.IsEmpty()) FFileHelper::SaveStringToFile(Line + LINE_TERMINATOR, *LogFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}
#endif

void AHtsTruckPawn::ResetUpright()
{
	// Backspace stands the truck upright. A truck that is off the road is put back on the nearest road (the producer, 16 Nov 2026: after going over
	// the edge it stood upright in the field); one the traffic still sees on a road stands up where it is, and a coupled trailer keeps that too
	// (teleporting the tractor alone would leave it behind). The traffic's locator finds the road under a point that is far below it, so this
	// needs no ground trace and is safe in a shipping build.
	FVector At = GetActorLocation();
	float YawDeg = GetActorRotation().Yaw;
	float PitchDeg = 0.f;
	bool bRecovered = false;
	const bool bAgain = ResetSpot.Press(At.X * 0.01, At.Y * 0.01);        // the first press did not free it: to the road, also from a road's edge (28 Dec 2026)
	if (const UHtsTrafficSubsystem* Traffic = GetWorld() ? GetWorld()->GetSubsystem<UHtsTrafficSubsystem>() : nullptr)
	{
		FVector RoadCm;
		float RoadYaw = 0.f, RoadPitch = 0.f;
		if (!Trailer && !bTrailerCoupled && (bAgain || !Traffic->HasPlayerBody()) && Traffic->NearestRoadPose(At, GetActorForwardVector(), 100.0, RoadCm, RoadYaw, RoadPitch))
		{
			At = RoadCm;
			YawDeg = RoadYaw;
			PitchDeg = RoadPitch;
			bRecovered = true;
		}
	}
	SetActorLocationAndRotation(At + FVector(0.f, 0.f, 60.f), FRotator(PitchDeg, YawDeg, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	Hull->SetPhysicsLinearVelocity(FVector::ZeroVector);
	Hull->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	if (Sim.IsValid()) Sim->RequestTeleport();
	if (bRecovered) UE_LOG(LogTemp, Log, TEXT("HtsTruck: Backspace put the truck back on the nearest road at %.1f %.1f m, yaw %.0f, pitch %.1f"), At.X * 0.01, At.Y * 0.01, YawDeg, PitchDeg);
}

#if !UE_BUILD_SHIPPING
namespace
{
	constexpr float DevJumpWaitS = 30.f;       // the longest wait over a spot whose ground has not streamed in (the level's own start waits about 20 s in the tour runs)
	constexpr float DevJumpDropCm = 90.f;      // set down a little over the road, as the game mode's spawn: the truck settles on its springs
}

bool AHtsTruckPawn::DevJumpTo(double XM, double YM, float YawDeg, FString& OutWhy)
{
	if (!FMath::IsFinite(XM) || !FMath::IsFinite(YM) || !FMath::IsFinite(YawDeg)) { OutWhy = TEXT("the spot is not a number"); return false; }
	if (!bGroundReady || !Sim.IsValid()) { OutWhy = TEXT("the truck is still waiting for the ground of its start"); return false; }
	if (bTowed) { OutWhy = TEXT("this truck is a towed trailer"); return false; }
	if (Trailer || bTrailerCoupled) { OutWhy = TEXT("a trailer is coupled: it would be left behind"); return false; }
	if (!bDevJumpPending) DevJumpFrom = GetActorTransform();     // a second pick while waiting keeps the first place to go back to
	DevJumpXY = FVector2D(XM * 100.0, YM * 100.0);
	DevJumpYaw = YawDeg;
	DevJumpWaited = 0.f;
	if (DevSetDownAt(DevJumpXY, DevJumpYaw)) { bDevJumpPending = false; return true; }
	// the ground there is not loaded: hold the truck over the spot at its present height (the level streams in around the player) without gravity until a trace finds the road
	bDevJumpPending = true;
	Hull->SetEnableGravity(false);
	UpdateDevJump(0.f);
	AppendTestLog(FString::Printf(TEXT("DEVJUMP waiting for the ground at %.1f %.1f m"), XM, YM));
	return true;
}

bool AHtsTruckPawn::DevSetDownAt(const FVector2D& XYCm, float YawDeg)
{
	// the road under the middle, the front and the rear axle (as PutOnRoute does): the truck is set down pitched with the road, not level (on a 15 % grade the nose sat in the road)
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HtsTruckDevJump), false);
	Q.AddIgnoredActor(this);
	const FVector2D D(FMath::Cos(FMath::DegreesToRadians(YawDeg)), FMath::Sin(FMath::DegreesToRadians(YawDeg)));
	FHitResult H;
	if (!GetWorld() || !GetWorld()->LineTraceSingleByChannel(H, FVector(XYCm.X, XYCm.Y, 600000.0), FVector(XYCm.X, XYCm.Y, -80000.0), ECC_Visibility, Q)) return false;
	const float Z = static_cast<float>(H.ImpactPoint.Z);
	auto GroundZ = [&](const FVector2D& At) { FHitResult G; return GetWorld()->LineTraceSingleByChannel(G, FVector(At.X, At.Y, 600000.0), FVector(At.X, At.Y, -80000.0), ECC_Visibility, Q) ? static_cast<float>(G.ImpactPoint.Z) : Z; };
	const float Zf = GroundZ(XYCm + D * 340.f), Zr = GroundZ(XYCm - D * 300.f);
	const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(Zf - Zr, 640.f));
	SetActorLocationAndRotation(FVector(XYCm.X, XYCm.Y, FMath::Max(Z, 0.5f * (Zf + Zr)) + DevJumpDropCm), FRotator(Pitch, YawDeg, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	Hull->SetEnableGravity(true);
	Hull->SetPhysicsLinearVelocity(FVector::ZeroVector);
	Hull->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	if (Sim.IsValid()) Sim->RequestTeleport();
	SteerFeel.Reset(); BrakeFeel.Reset(); SteerSmooth = 0.f;
	AppendTestLog(FString::Printf(TEXT("DEVJUMP set down at %.1f %.1f m, ground %.1f m, yaw %.1f, pitch %.1f deg"), XYCm.X * 0.01, XYCm.Y * 0.01, Z * 0.01f, YawDeg, Pitch));
	return true;
}

void AHtsTruckPawn::UpdateDevJump(float Dt)
{
	DevJumpWaited += Dt;
	if (DevSetDownAt(DevJumpXY, DevJumpYaw)) { bDevJumpPending = false; return; }
	if (DevJumpWaited > DevJumpWaitS)
	{
		// the ground never came: back to where the truck was, so the drive goes on
		bDevJumpPending = false;
		SetActorTransform(DevJumpFrom, false, nullptr, ETeleportType::TeleportPhysics);
		Hull->SetEnableGravity(true);
		Hull->SetPhysicsLinearVelocity(FVector::ZeroVector);
		Hull->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
		if (Sim.IsValid()) Sim->RequestTeleport();
		AppendTestLog(FString::Printf(TEXT("DEVJUMP no ground at %.1f %.1f m after %.0f s: the truck is back where it was"), DevJumpXY.X * 0.01, DevJumpXY.Y * 0.01, DevJumpWaited));
		return;
	}
	SetActorLocationAndRotation(FVector(DevJumpXY.X, DevJumpXY.Y, DevJumpFrom.GetLocation().Z), FRotator(0.f, DevJumpYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	Hull->SetPhysicsLinearVelocity(FVector::ZeroVector);
	Hull->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
}

FVector AHtsTruckPawn::GetCockpitEyeRestM() const
{
	return (bEyeInit ? EyeRest : (CockpitCam ? CockpitCam->GetRelativeLocation() : FVector::ZeroVector)) * 0.01;
}

void AHtsTruckPawn::LogCabSight(const FString& Tag, const HtsVeh::Vec3& EyeM)
{
	if (CabTris.empty() && BodyMesh && BodyMesh->GetStaticMesh())
		if (const FStaticMeshRenderData* RD = BodyMesh->GetStaticMesh()->GetRenderData())
			if (RD->LODResources.Num() > 0)
			{
				// the opaque triangles of LOD 0 in cab (hull) space, metres; the glass sections (material or slot name with "Glass") are seen through. CPU data exists in the editor binary only
				const FStaticMeshLODResources& Lod = RD->LODResources[0];
				const FPositionVertexBuffer& PB = Lod.VertexBuffers.PositionVertexBuffer;
				TArray<uint32> Idx;
				Lod.IndexBuffer.GetCopy(Idx);
				const FTransform ToHull = BodyMesh->GetComponentTransform().GetRelativeTransform(Hull->GetComponentTransform());
				const TArray<FStaticMaterial>& Slots = BodyMesh->GetStaticMesh()->GetStaticMaterials();
				if (PB.GetVertexData() != nullptr)
					for (const FStaticMeshSection& Sec : Lod.Sections)
					{
						const UMaterialInterface* M = BodyMesh->GetMaterial(Sec.MaterialIndex);
						const FString Slot = Slots.IsValidIndex(Sec.MaterialIndex) ? Slots[Sec.MaterialIndex].MaterialSlotName.ToString() : FString();
						if (Slot.Contains(TEXT("Glass")) || (M && M->GetName().Contains(TEXT("Glass")))) continue;
						for (uint32 T = 0; T < Sec.NumTriangles; ++T)
						{
							HtsVeh::Vec3 P[3];
							bool bOk = true;
							for (int32 K = 0; K < 3; ++K)
							{
								const uint32 I = Sec.FirstIndex + 3 * T + K;
								if (!Idx.IsValidIndex(static_cast<int32>(I)) || Idx[I] >= PB.GetNumVertices()) { bOk = false; break; }
								const FVector Q = ToHull.TransformPosition(FVector(PB.VertexPosition(Idx[I]))) * 0.01;
								P[K] = HtsVeh::Vec3{ Q.X, Q.Y, Q.Z };
							}
							if (bOk) CabTris.push_back(HtsVeh::CabTri{ P[0], P[1], P[2] });
						}
					}
			}
	if (CabTris.empty()) { AppendTestLog(FString::Printf(TEXT("COCKPIT sight %s: no body triangles on the CPU (cooked build?)"), *Tag)); return; }
	double Front = -1e9;
	for (const HtsVeh::CabTri& T : CabTris) Front = FMath::Max(Front, FMath::Max(T.A.X, FMath::Max(T.B.X, T.C.X)));
	const double Fov = CockpitCam ? static_cast<double>(CockpitCam->FieldOfView) : HtsVeh::Cockpit::FovDeg;
	const double Ahead = HtsVeh::ClearDepressionDeg(CabTris, EyeM, 0.0);
	const double Near = HtsVeh::NearRoadM(EyeM.Z, Ahead);
	FString Fan;
	for (int32 Yaw = -70; Yaw <= 70; Yaw += 5) Fan += FString::Printf(TEXT(" %d:%.1f"), Yaw, HtsVeh::ClearDepressionDeg(CabTris, EyeM, Yaw));
	AppendTestLog(FString::Printf(TEXT("COCKPIT sight %s: eye (%.2f %.2f %.2f) m in the cab (height over the hull's ground), body front %.2f m, %d opaque triangles; ahead clear to %.1f deg down, near road %.1f m from the eye = %.1f m past the front; road share of the picture %.2f at pitch %.1f fov %.0f (16:9); clear deg down by yaw (right +, nan = blocked at the horizontal):%s"),
		*Tag, EyeM.X, EyeM.Y, EyeM.Z, Front, static_cast<int32>(CabTris.size()), Ahead, Near, Near - (Front - EyeM.X), HtsVeh::RoadShareOfHeight(Ahead, HtsVeh::Cockpit::DefaultPitchDeg, Fov, 16.0 / 9.0), HtsVeh::Cockpit::DefaultPitchDeg, Fov, *Fan));
}

void AHtsTruckPawn::DevSwitchTruck(APlayerController* PC)
{
	// the next drivable truck of the catalogue, spawned where this one stands (half a metre up), possessed, this one removed; its name on the screen for a moment
	UHtsVehicleCatalogue* Cat = UHtsVehicleCatalogue::Get();
	if (!PC || !Cat || !GetWorld()) return;
	std::vector<std::string> Ids;
	TMap<FString, FString> Names;
	for (const TSoftObjectPtr<UHtsVehicleDef>& Soft : Cat->Vehicles)
		if (const UHtsVehicleDef* D = Soft.LoadSynchronous())
			if (D->bDrivable) { Ids.push_back(TCHAR_TO_UTF8(*D->VehicleId.ToString())); Names.Add(D->VehicleId.ToString(), D->DisplayName.ToString()); }
	const FString Now = LoadedDef ? LoadedDef->VehicleId.ToString() : FString();
	const FString Next = UTF8_TO_TCHAR(HtsVeh::NextTruckId(Ids, TCHAR_TO_UTF8(*Now)).c_str());
	if (Next.IsEmpty() || Next == Now) return;
	GHtsDevVehicleOverride = FName(*Next);
	const FTransform At(FRotator(0.f, GetActorRotation().Yaw, 0.f), GetActorLocation() + FVector(0.0, 0.0, 50.0));
	UWorld* World = GetWorld();
	PC->UnPossess();
	Destroy();
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AHtsTruckPawn* NewTruck = World->SpawnActor<AHtsTruckPawn>(GetClass(), At, P);
	if (!NewTruck) { UE_LOG(LogTemp, Warning, TEXT("HtsTruck: DEVTRUCK could not spawn %s"), *Next); return; }
	PC->Possess(NewTruck);
	NewTruck->SetView(1);
	const FString* Name = Names.Find(Next);
	UE_LOG(LogTemp, Log, TEXT("HtsTruck: DEVTRUCK %s -> %s (%s)"), *Now, *Next, Name ? **Name : TEXT(""));
	if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Yellow, FString::Printf(TEXT("Truck: %s  (%s)  F9 = next"), Name ? **Name : *Next, *Next));
}

namespace
{
	FAutoConsoleCommandWithWorldAndArgs GHtsCabSight(TEXT("hts.CabSight"), TEXT("hts.CabSight [x y z]: log the cab view's sight line past the bonnet / dash / pillars (COCKPIT sight) for the eye in use, or for the eye at x y z metres in the cab"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) {
			if (!World) return;
			for (TActorIterator<AHtsTruckPawn> It(World); It; ++It)
			{
				const FVector Now = It->GetCockpitEyeRestM();
				const HtsVeh::Vec3 E = Args.Num() >= 3 ? HtsVeh::Vec3{ FCString::Atod(*Args[0]), FCString::Atod(*Args[1]), FCString::Atod(*Args[2]) } : HtsVeh::Vec3{ Now.X, Now.Y, Now.Z };
				It->LogCabSight(Args.Num() >= 3 ? TEXT("console") : TEXT("in use"), E);
			}
		}));
}
#endif

void AHtsTruckPawn::ApplyLockAid(float Dt)
{
	// the driver's lock aid, the core's rule (HtsVeh::LockAid, Test_Locks.cpp; the route drive's autopilot uses the same): both locks asked for while a driven wheel spins, or a wheel hangs with the
	// engine revving, at crawl speed with the pedal down; out above 5 m/s. The core then puts the dog clutches in as a truck does (0.5 s, the sides turning together, under 40 km/h)
	const bool bAsk = LockAidState.Update(Dt, LastOutput.SpeedMs, Input.Throttle, LastOutput.bWheelspin, LastOutput.GroundedWheels, LastOutput.Wheels.Num(), LastOutput.EngineRpm);
	Input.bDiffLock = Input.bInterAxleLock = bLockAid && bAsk;
}

void AHtsTruckPawn::BuildPilot()
{
	HtsVeh::AutopilotParams AP;
	AP.RouteSpeed = RouteSpeedMs;
	AP.Wheelbase = Spec->SteerWheelbase();
	for (const FHtsAxle& Ax : Spec->Axles) { if (Ax.bSteered && Ax.MaxSteerDeg > 1.f) { AP.MaxSteerRad = FMath::DegreesToRadians(Ax.MaxSteerDeg); AP.FrontAxleM = Ax.X; break; } }
	// the route is the road's centre line: the truck keeps left in its lane (half a 3.5 m lane), and its footprint (the colliding parts, as the traffic sees the truck) is what must
	// clear the traffic standing or moving in its path
	AP.LaneOffsetM = 1.75;
	const FBox Local = CalculateComponentsBoundingBoxInLocalSpace(false);
	if (Local.IsValid && !Local.ContainsNaN())
	{
		AP.FrontM = FMath::Max(Local.Max.X * 0.01, 0.5);
		AP.RearM = FMath::Max(-Local.Min.X * 0.01, 0.5);
		AP.HalfWidthM = FMath::Max(FMath::Max(FMath::Abs(Local.Min.Y), FMath::Abs(Local.Max.Y)) * 0.01, 0.5);
	}
	std::vector<HtsVeh::V2> Pts;
	Pts.reserve(Route.Num());
	for (const FVector2D& P : Route) Pts.push_back(HtsVeh::V2{ P.X * 0.01, P.Y * 0.01 });
	Pilot.Start(Pts, std::vector<double>(Pts.size(), RouteSpeedMs), AP);
}

void AHtsTruckPawn::BuildControlKeys()
{
	for (const HtsVeh::Binding& B : HtsVeh::Bindings())
	{
		const int32 I = static_cast<int32>(B.Id);
		if (B.Key1) ActionKeys[I].Add(FKey(FName(B.Key1)));
		if (B.Key2) ActionKeys[I].Add(FKey(FName(B.Key2)));
		if (B.Pad) ActionPad[I] = FKey(FName(B.Pad));
		ActionPadCtx[I] = B.PadContext;
	}
}

bool AHtsTruckPawn::ActionDown(const APlayerController* PC, HtsVeh::Action A) const
{
	const int32 I = static_cast<int32>(A);
	for (const FKey& K : ActionKeys[I]) if (PC->IsInputKeyDown(K)) return true;
	return ActionPad[I].IsValid() && HtsVeh::PadContextLive(ActionPadCtx[I], Input.bAutomatic) && PC->GetInputAnalogKeyState(ActionPad[I]) > 0.5f;
}

bool AHtsTruckPawn::ActionPressed(const APlayerController* PC, HtsVeh::Action A) const
{
	const int32 I = static_cast<int32>(A);
	for (const FKey& K : ActionKeys[I]) if (PC->WasInputKeyJustPressed(K)) return true;
	return ActionPad[I].IsValid() && HtsVeh::PadContextLive(ActionPadCtx[I], Input.bAutomatic) && PC->WasInputKeyJustPressed(ActionPad[I]);
}

float AHtsTruckPawn::ActionValue(const APlayerController* PC, HtsVeh::Action A) const
{
	const int32 I = static_cast<int32>(A);
	float V = 0.f;
	for (const FKey& K : ActionKeys[I]) V = FMath::Max(V, PC->GetInputAnalogKeyState(K));
	if (ActionPad[I].IsValid() && HtsVeh::PadContextLive(ActionPadCtx[I], Input.bAutomatic)) V = FMath::Max(V, PC->GetInputAnalogKeyState(ActionPad[I]));
	return V;
}

void AHtsTruckPawn::SetPaused(APlayerController* PC, bool bOn)
{
	bPaused = bOn;
	UGameplayStatics::SetGamePaused(this, bOn);
	if (Audio) Audio->SetPaused(bOn);
	if (!PC) return;
	PC->bShowMouseCursor = bOn;
	if (bOn) PC->SetInputMode(FInputModeGameAndUI()); else PC->SetInputMode(FInputModeGameOnly());
}

void AHtsTruckPawn::HandlePauseKeys(APlayerController* PC)
{
	using HtsVeh::Action;
	if (ActionPressed(PC, Action::PauseResume)) SetPaused(PC, false);
	else if (ActionPressed(PC, Action::PauseRestart)) { SetPaused(PC, false); PC->ConsoleCommand(TEXT("RestartLevel")); }
	else if (ActionPressed(PC, Action::PauseQuit))
	{
		SetPaused(PC, false);
		if (AHtsCareerPlayerController* Career = Cast<AHtsCareerPlayerController>(PC)) Career->ToggleWorldMap();       // the career: back to the world map
		else UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
	}
}

void AHtsTruckPawn::UpdateLook(APlayerController* PC, float Dt)
{
	// free look: the mouse and the right stick turn the view (in the cab the driver's head, in the chase view an orbit round the truck); it swings back after 3 s without input
	float Dx = 0.f, Dy = 0.f;
	PC->GetInputMouseDelta(Dx, Dy);
	const float StickX = PC->GetInputAnalogKeyState(ActionPad[static_cast<int32>(HtsVeh::Action::Look)]);
	const float StickY = PC->GetInputAnalogKeyState(EKeys::Gamepad_RightY);
	const float DYaw = Dx * 0.15f + StickX * 140.f * Dt;
	const float DPitch = Dy * 0.15f + StickY * 100.f * Dt;
	const bool bBack = ActionDown(PC, HtsVeh::Action::LookBack);
	if (FMath::Abs(DYaw) + FMath::Abs(DPitch) > 0.01f || bBack) LookIdle = 0.f; else LookIdle += Dt;
	LookYaw += DYaw;
	LookPitch += DPitch;
	if (HtsVeh::LookSwingsBack(ViewIndex) && LookIdle > static_cast<float>(HtsVeh::Cockpit::ChaseLookReturnDelayS))          // the cab look stays where the player put it (ETS2; 1 again looks ahead)
	{
		LookYaw = FMath::FInterpConstantTo(LookYaw, 0.f, Dt, 120.f);
		LookPitch = FMath::FInterpConstantTo(LookPitch, 0.f, Dt, 90.f);
	}
	const bool bOnArm = ViewIndex == 2 || ViewIndex == 3 || ViewIndex == 6;                              // the chase and orbit views turn about the truck; the cab, bumper and roadside cameras turn in place
	const float YawLimit = bOnArm ? 180.f : 110.f;
	LookYaw = FMath::Clamp(LookYaw, -YawLimit, YawLimit);
	LookPitch = FMath::Clamp(LookPitch, bOnArm ? -45.f : -35.f, bOnArm ? 25.f : 30.f);
	if (ViewIndex == 7) { LookYaw = 0.f; LookPitch = 0.f; }                                              // the cinematic view flies by itself
	// the picture follows the raw look at 6 per second (HtsVeh::LookSmoother: Unity's eye Slerp, a time constant of 0.17 s); LookYaw / LookPitch stay the raw target
	LookYawShown.Update(LookYaw, Dt); LookPitchShown.Update(LookPitch, Dt);
	const float ShownYaw = static_cast<float>(LookYawShown.Value()), ShownPitch = static_cast<float>(LookPitchShown.Value());
	LookBackBlend = FMath::FInterpConstantTo(LookBackBlend, bBack ? 1.f : 0.f, Dt, 4.f);
	const float Yaw = FRotator::NormalizeAxis(ShownYaw + 180.f * LookBackBlend);
	const double RoadWheelDeg = LastOutput.Wheels.Num() > 0 ? FMath::RadiansToDegrees(static_cast<double>(LastOutput.Wheels[0].SteerRad)) : 0.0;
	const HtsVeh::LookOffset Ahead = LookAheadState.Update(RoadWheelDeg, static_cast<double>(LastOutput.GradePct), Dt, bLookIntoTurns && ViewIndex == 1 && LastOutput.SpeedMs > -0.3f, LookWheelbaseM);       // D-COCK1: the head yaws toward the bend's tangent point (not when reversing), a little down on a descent
	if (ViewIndex == 1) CockpitCam->SetRelativeRotation(FRotator(ShownPitch + static_cast<float>(HtsVeh::Cockpit::DefaultPitchDeg + Ahead.PitchDeg) + SwayPitch, Yaw + static_cast<float>(Ahead.YawDeg), SwayRoll + static_cast<float>(HeadBobState.LeanDeg())));          // the head rides with the cab and tilts into the bend
	else if (bOnArm) Arm->SetRelativeRotation(FRotator(-ChasePitchDeg + ShownPitch, Yaw + ChaseYawOffsetDeg, 0.f));      // 31 Oct: + the tour shot's yaw offset (0 in play)
	// the near and far chase views slide back with speed (ETS2-gap study 2026-12-06; the other views stay put); the socket offset is along the arm, so the wall guard and the arm length are untouched
	const bool bChase = ViewIndex == 2 || ViewIndex == 3;
	ChasePullBackShownM = static_cast<float>(HtsVeh::ExpSmooth(ChasePullBackShownM, bChase ? HtsVeh::ChaseSpeedPullBackM(LastOutput.SpeedMs) : 0.0, HtsVeh::Chase::PullBackRate, Dt));
	Arm->SocketOffset = FVector(-ChasePullBackShownM * 100.f, 0.f, 0.f);
}

void AHtsTruckPawn::ReadDriverInput(float Dt)
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;
	using HtsVeh::Action;
	if (!bInputModeSet) { bInputModeSet = true; PC->SetInputMode(FInputModeGameOnly()); PC->bShowMouseCursor = false; }

	// which device the driver uses: a key down = the keyboard, a stick or button moved = the gamepad (the help line follows)
	{
		bool bKey = false, bPad = false;
		for (int32 I = 0; I < NumActions && !bKey; ++I)
			for (const FKey& K : ActionKeys[I]) if (PC->IsInputKeyDown(K)) { bKey = true; break; }
		if (!bKey)
			for (int32 I = 0; I < NumActions; ++I)
				if (ActionPad[I].IsValid() && FMath::Abs(PC->GetInputAnalogKeyState(ActionPad[I])) > 0.3f) { bPad = true; break; }
		if (bKey) bUsingPad = false; else if (bPad) bUsingPad = true;
	}
	if (ActionPressed(PC, Action::Pause)) { SetPaused(PC, true); return; }

	const float Speed = LastOutput.SpeedMs;
	const float KeyThrottle = FMath::Clamp(ActionValue(PC, Action::Throttle), 0.f, 1.f);
	// the brake key is the driver's foot: fast down, easing onto the full pedal, off at once (HtsVeh::BrakePedalFeel, Test_BrakeFeel.cpp); the pad's trigger is the position itself
	const float KeyBrake = static_cast<float>(BrakeFeel.Update(Dt, FMath::Clamp(ActionValue(PC, Action::Brake), 0.f, 1.f), bUsingPad));
	float Axis = 0.f;
	for (const FKey& K : ActionKeys[static_cast<int32>(Action::SteerRight)]) if (PC->IsInputKeyDown(K)) Axis += 1.f;
	for (const FKey& K : ActionKeys[static_cast<int32>(Action::SteerLeft)]) if (PC->IsInputKeyDown(K)) Axis -= 1.f;
	Axis = FMath::Clamp(Axis, -1.f, 1.f);
	if (FMath::Abs(Axis) < 0.01f) Axis = PC->GetInputAnalogKeyState(ActionPad[static_cast<int32>(Action::SteerRight)]);      // the stick steers both ways
	// wheels, pedals and the H-shifter (Input/HtsInputDevices.h, the input session): merged with the keys (the larger pedal, a held steering key wins over the wheel); the same call feeds the force feedback
	HtsInp::DriveFrame Dev;
	if (UHtsInputDevices* Devices = UHtsInputDevices::Get(this))
	{
		HtsInp::VehicleFeedback Fb;
		Fb.CurrentGear = LastOutput.Gear; Fb.SpeedMs = Speed; Fb.bShifting = LastOutput.bShifting;
		Fb.bClutchRequired = GearMode == HtsVeh::Ignition::Mode::PureReal; Fb.bClutchDown = bClutchDown;
		HtsInp::FfbInput Ffb;
		Ffb.SpeedMs = Speed; Ffb.SelfAligningNm = LastOutput.SelfAligningNm; Ffb.EngineRpm = LastOutput.EngineRpm; Ffb.bEngineRunning = Engine.Ignition(); Ffb.bPaused = false;
		double Loads[HtsInp::RoughnessEstimator::MaxWheels];
		int32 NumLoads = 0;
		for (const FHtsWheelOutput& W : LastOutput.Wheels)
		{
			if (W.bLocked) Ffb.bBrakeLock = true;
			if (NumLoads < HtsInp::RoughnessEstimator::MaxWheels) Loads[NumLoads++] = W.Load;
		}
		Ffb.RoadRoughness = FfbRoughness.Update(Dt, Loads, NumLoads);
		const UHtsUiSubsystem* UiSet = UHtsUiSubsystem::Get(this);
		Dev = Devices->Update(Dt, PC, Fb, Ffb, UiSet && UiSet->IsReady() ? UiSet->GetSettings().Controls.bVibration : true);
	}
	const HtsInp::Merged Mrg = HtsInp::Merge(Dev, KeyThrottle, KeyBrake, 0.0, Axis);
	const float Throttle = static_cast<float>(Mrg.Throttle), Brake = static_cast<float>(Mrg.Brake);
	// at speed the lock comes in: the angle that keeps the bend under 0.4 g (full lock up to about 5 m/s, 2 degrees of the road wheels at 80 km/h): a held key at 80 km/h used to tip a laden truck over
	float MaxSteerDeg = 36.f;
	for (const FHtsAxle& Ax : Spec->Axles) { if (Ax.bSteered) { MaxSteerDeg = Ax.MaxSteerDeg; break; } }
	// the steering the keys and the stick give (HtsVeh::SteeringFeel, tested): the lock the speed allows, the key ramp of a heavy truck, the 0.2 s lag of the road wheels, and a return to centre that the self-aligning torque of the front tyres and the speed make quicker
	if (Mrg.bSteerAbsolute)
	{
		// a wheel: its angle is the steering (no key ramp, no extra speed lock)
		// the sim's steering is a share of the lock (-1..1), like the wheel's: 1:1 (it was multiplied by the lock in radians, so a wheel at its stop gave 77 % of the Tahr's lock); the keys take over from
		// the wheel's angle (SteeringFeel::Hold)
		SteerLagged = static_cast<float>(Mrg.Steer);
		SteerSmooth = static_cast<float>(Mrg.Steer);
		SteerFeel.Hold(Mrg.Steer);
	}
	else
	{
		SteerLagged = static_cast<float>(SteerFeel.Update(Dt, Mrg.Steer, bUsingPad, Speed, LastOutput.SelfAligningNm, Spec->SteerWheelbase(), FMath::DegreesToRadians(MaxSteerDeg)));
		SteerSmooth = static_cast<float>(SteerFeel.SmoothValue());
	}

	Input.Throttle = Throttle;
	Input.Brake = Brake;
	Input.Steer = SteerLagged;
	ApplyLockAid(Dt);
	if (ActionDown(PC, Action::DiffLock)) Input.bDiffLock = Input.bInterAxleLock = true;                 // held: the locks stay in
	if (Throttle > 0.05f && Engine.Ignition()) Input.bParkingBrake = false;                  // W releases the parking brake only with the engine running: a touch of W must not roll a parked truck away
	if (ActionPressed(PC, Action::ParkingBrake)) Input.bParkingBrake = !Input.bParkingBrake;
	if (ActionPressed(PC, Action::ReverseToggle) && FMath::Abs(Speed) < 1.5f && HtsVeh::Ignition::ReverseToggleOk(GearMode, bClutchDown))
	{
		bReverseMode = !bReverseMode;
		Input.ForceGear = bReverseMode ? -1 : FMath::Max(1, Spec ? Spec->StartGear : 2);
	}
	else if (ActionPressed(PC, Action::ReverseToggle) && FMath::Abs(Speed) < 1.5f) GrindMessageT = 2.f;               // Pure real without the clutch: refused, the HUD asks for it
	if (ActionPressed(PC, Action::GearboxMode))                                                              // T: Automatic -> Manual -> Pure real; the HUD says which
	{
		GearboxToastT = 2.5f;
		UHtsUiSubsystem* Ui = UHtsUiSubsystem::Get(this);
		if (Ui && Ui->IsReady() && !bGearboxScripted)
		{
			// the setting is the one truth (Settings > Gameplay shows the same): T edits it, SyncGearboxSetting applies it
			HtsUi::Settings& St = Ui->EditSettings();
			St.Gameplay.Gearbox = HtsUi::NextGearboxMode(St.Gameplay.Gearbox);
			Ui->SettingsEdited(EHtsUiSettingsPart::Gameplay);
			GearSettingSeen = static_cast<int32>(St.Gameplay.Gearbox);
			ApplyGearboxMode(HtsVeh::Ignition::ModeFromIndex(GearSettingSeen));
		}
		else ApplyGearboxMode(HtsVeh::Ignition::NextMode(GearMode));
	}
	if (ActionPressed(PC, Action::Horn) && Audio) Audio->Horn();
	{
		// the signals to the other road users (the traffic reads them): the horn and the flash are counted, the lamps need no model part to be seen by the traffic
		HtsVeh::SignalKeys SK;
		SK.bHornDown = ActionDown(PC, Action::Horn); SK.bHighBeamDown = ActionDown(PC, Action::HighBeam); SK.bHeadlightsPressed = ActionPressed(PC, Action::Headlights);
		SK.bIndicatorLeftPressed = ActionPressed(PC, Action::IndicatorLeft); SK.bIndicatorRightPressed = ActionPressed(PC, Action::IndicatorRight); SK.bHazardsPressed = ActionPressed(PC, Action::Hazards);
		Signals.Update(SK, Dt, GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0, Engine.Ignition());
		// the traffic reacts to the horn, the flash and the hazards of the player (UHtsTrafficSubsystem::SetPlayerSignals; the flash is an edge: the tick on which the counter grew)
		if (UWorld* TrafficWorld = GetWorld())
			if (UHtsTrafficSubsystem* Traffic = TrafficWorld->GetSubsystem<UHtsTrafficSubsystem>())
			{
				const HtsVeh::PlayerSignals& Sg = Signals.Get();
				Traffic->SetPlayerSignals(Sg.HornHeldSeconds > 0.0, Sg.Flashes > FlashesSeen, Sg.bHazards);
				FlashesSeen = Sg.Flashes;
			}
	}
	bIgnitionKeyDown = ActionDown(PC, Action::Ignition);                                                     // the engine start is a HOLD (UpdateEngine runs HtsVeh::Ignition::Sequence)
	bClutchDown = ActionDown(PC, Action::Clutch);                                                            // left shift / the pad left bumper (manual gearbox)
	// Pure real only: the key is the driver's foot on the pedal (HtsVeh::Clutch::Pedal: down in 0.2 s, up in 0.3 s after a tap, through the bite slowly after a hold); the other modes have an automated clutch
	Input.Clutch = GearMode == HtsVeh::Ignition::Mode::PureReal ? static_cast<float>(HtsInp::Merge(Dev, 0.0, 0.0, ClutchPedal.Step(bClutchDown, -1.0, Dt), 0.0).Clutch) : 0.f;       // the key's foot or a device pedal, the larger
	if (GearMode == HtsVeh::Ignition::Mode::PureReal && Dev.GearRequest != INT_MIN) Input.GearRequest = Dev.GearRequest;                    // the H-shifter's gate (the sim refuses it without the clutch)
	if (GearMode == HtsVeh::Ignition::Mode::PureReal) bClutchDown = Input.Clutch >= HtsVeh::Clutch::FreeFrom;    // the start and a shift need the pedal really down, not only the key (the sim's own rule)
	Input.ShiftRequest = (ActionPressed(PC, Action::ShiftUp) ? 1 : 0) - (ActionPressed(PC, Action::ShiftDown) ? 1 : 0);
	if (Input.bAutomatic) Input.ShiftRequest = 0;                                                                // the automatic box has no gear keys; in Manual the sim shifts in its time, in Pure real the sim refuses a shift without the clutch and counts the clash (GrindCount: the HUD message, the sound)
	Input.EngineBrakeLevel = ActionDown(PC, Action::ExhaustBrake) ? 2 : 0;
	bMapKeyDown = ActionDown(PC, Action::MiniMap);
	// the transfer range: G toggles, the D-pad up / down (automatic gearbox) ask for high / low; one-shot like the shift request, the sim takes it only at a stop (HtsVeh::TransferRange::ShiftMaxMs) and says so when it refuses
	if (ActionPressed(PC, Action::RangeToggle)) Input.RangeRequest = HtsVeh::TransferRange::Toggle;
	else if (ActionPressed(PC, Action::RangeHigh)) Input.RangeRequest = HtsVeh::TransferRange::High;
	else if (ActionPressed(PC, Action::RangeLow)) Input.RangeRequest = HtsVeh::TransferRange::Low;
	if (ActionPressed(PC, Action::CameraToggle)) SetView(HtsVeh::NextView(ViewIndex));                       // C / Y: the next of the seven views
	for (int32 i = 0; i < ViewCount; ++i) if (ActionPressed(PC, static_cast<Action>(static_cast<int32>(Action::View1) + i))) SetView(i + 1);      // 1 .. 7: that view
	if (ActionPressed(PC, Action::ResetUpright)) ResetUpright();
	UpdateLook(PC, Dt);
#if !UE_BUILD_SHIPPING
	// developer: the next drivable truck of the catalogue at this spot (compare the cabs). On the next tick: the switch destroys this truck, and this tick goes on using it (it crashed on its freed sim)
	if (PC->WasInputKeyJustPressed(EKeys::F9))
		GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, WeakPC = TWeakObjectPtr<APlayerController>(PC)]() { DevSwitchTruck(WeakPC.Get()); }));
#endif
}

void AHtsTruckPawn::UpdateFeel(float Dt)
{
	if (!SwayRoot || Dt <= 0.f) return;
	// body and cab sway (the Unity eye: 1.6 Hz, damping ratio 0.35, 0.5 / 0.4 degrees per m/s2): here a little heavier, the whole body mesh and the driver's eye move, the wheels stay on the hull
	const FVector A = LastOutput.AccelLocalSmooth;                             // m/s2 in vehicle axes: X forward, Y right; smoothed on every physics step (8 per second, Unity's rig): the raw value of the last step, read once a frame, aliased the chatter of the tyres into the sway and the head (D-SMOOTH1)
	SwayAcc = A;
	const HtsVeh::SwayTarget Tgt = HtsVeh::SwayTargetFor(SwayAcc.X, SwayAcc.Y, SwayRollGain, SwayPitchGain, SwayLimit);       // the signs are pinned by Test_Feel.cpp: a bend rolls the body outwards, braking dives the nose
	const float RollT = static_cast<float>(Tgt.RollDeg);
	const float PitchT = static_cast<float>(Tgt.PitchDeg);
	const float W = 2.f * PI * 1.3f, Z = 0.45f;
	const int32 N = FMath::Clamp(FMath::CeilToInt(Dt / 0.01f), 1, 10);
	const float H = Dt / N;
	for (int32 i = 0; i < N; ++i)
	{
		SwayRollV += (W * W * (RollT - SwayRoll) - 2.f * Z * W * SwayRollV) * H;
		SwayRoll += SwayRollV * H;
		SwayPitchV += (W * W * (PitchT - SwayPitch) - 2.f * Z * W * SwayPitchV) * H;
		SwayPitch += SwayPitchV * H;
	}
	SwayRoot->SetRelativeRotation(FRotator(SwayPitch, 0.f, SwayRoll));
	if (CockpitCam)
	{
		if (!bEyeInit) { EyeRest = CockpitCam->GetRelativeLocation(); bEyeInit = true; }
		const FVector Pivot(0.0, 0.0, SwayPivotZ);
		// the head: lifted and leaned forward when the driver looks down at the instruments (smoothed), a gentle bob with the body's acceleration (HtsVeh::HeadLift / HeadBob, Core/HtsVehCockpit.h)
		const HtsVeh::Lift L = HeadLiftState.Update(LookPitchShown.Value(), Dt);
		const HtsVeh::Vec3 Bob = HeadBobState.Update(A.X, A.Y, Dt);
		HeadLiftNow = L; HeadBobNow = Bob;
		const FVector Eye = EyeRest + FVector(L.FwdM + Bob.X, Bob.Y, L.UpM) * 100.0;
		CockpitCam->SetRelativeLocation(Pivot + FQuat(FRotator(SwayPitch, 0.f, SwayRoll)).RotateVector(Eye - Pivot));
	}

	// the steering wheel follows the road wheels (450 degrees at the full lock of 36), the right-hand turn turns it clockwise for the driver
	if (bSteerWheelOk && SteeringWheelMesh && LastOutput.Wheels.Num() > 0)
	{
		WheelVisualRad = static_cast<float>(WheelFollower.Update(HtsVeh::SteeringWheelAngle(LastOutput.Wheels[0].SteerRad), Dt));       // the sim wheel reaches 450 degrees in 0.6 s: the picture follows at 240 deg/s at most, eased (800 deg/s2), unwrapped (HtsVeh::WheelFollower)
		const FQuat Q(SteerAxis, WheelVisualRad);                                    // the sense is pinned by Test_Feel.cpp: a right turn turns the wheel clockwise for the driver
		SteeringWheelMesh->SetRelativeLocationAndRotation(SteerPivot - Q.RotateVector(SteerPivot), Q);
	}
}

void AHtsTruckPawn::ToggleEngine()
{
	Engine.Toggle();                                        // E: off -> cranking; E while cranking does nothing; running -> off
}

void AHtsTruckPawn::UpdateAirAlert(float Dt)
{
	if (LastOutput.Steps <= 0) return;                               // the sim has not stepped yet: its pressure is not a reading
	AirAlertOut = AirAlertState.Update(LastOutput.AirBar, Dt, HtsVeh::SpringIn{ LastOutput.SpringBrakeShare, LastOutput.bSpringBrakeOn, LastOutput.bParkingBrake });       // the springs are the sim's own output
	if (AirAlertOut.BuzzerEdge != 0)
	{
		UE_LOG(LogTemp, Log, TEXT("HtsTruck: LOW AIR buzzer %s at %.2f bar"), AirAlertOut.BuzzerEdge > 0 ? TEXT("on") : TEXT("off"), LastOutput.AirBar);
		OnDriverAlert.Broadcast(FName(HtsVeh::Air::BuzzerEvent), AirAlertOut.BuzzerEdge > 0);
	}
}

void AHtsTruckPawn::UpdateEngine(float Dt)
{
	SyncGearboxSetting();
	Engine.Update(Dt);
	if (LastOutput.StallCount != StallsSeen)
	{
		// the sim stalled the engine (Pure real: the clutch let out too early, too high a gear, against the brake): the key goes off, the start sequence asks for the clutch and E again
		if (LastOutput.StallCount > StallsSeen && LastOutput.bStalled) Engine.S = HtsVeh::EngineStarter::State::Off;
		if (LastOutput.StallCount > StallsSeen) bStalledPrompt = true;
		StallsSeen = LastOutput.StallCount;
	}
	if (LastOutput.GrindCount != GrindsSeen)
	{
		// the sim refused a gear change with a clash (Pure real: no clutch, reverse while rolling): the message only when the pedal really is up (the sound is the audio core's, from the same counter)
		if (LastOutput.GrindCount > GrindsSeen && Input.Clutch < HtsVeh::Clutch::FreeFrom) GrindMessageT = 2.f;
		GrindsSeen = LastOutput.GrindCount;
	}
	{
		// the engine start: hold the key (with the clutch pressed on a manual gearbox) and the starter cranks until the engine catches; let go early and it stops; hold the key a second with the engine running
		// and it stops (HtsVeh::Ignition::Sequence, Test_Ignition.cpp). The ambient temperature from the altitude (6.5 degrees a km from a 25 degree valley): a cold morning in the mountains cranks longer
		HtsVeh::Ignition::In I;
		I.Dt = Dt; I.bKeyDown = bIgnitionKeyDown; I.bClutchOk = HtsVeh::Ignition::StartClutchOk(GearMode, bClutchDown);
		I.State = Engine.Ignition() ? HtsVeh::EngineView::Running : (Engine.Starter() ? HtsVeh::EngineView::Cranking : HtsVeh::EngineView::Off);
		I.AmbientC = 25.0 - 0.0065 * static_cast<double>(Input.AltitudeM);
		I.Roll = FMath::FRand();
		const HtsVeh::Ignition::Out O = IgnitionSeq.Update(I);
		IgnitionHint = O.Hint;
		if (I.State != HtsVeh::EngineView::Off) bStalledPrompt = false;                                      // the restart is on its way
		else if (bStalledPrompt && O.Hint != HtsVeh::Ignition::Hint::DidNotCatch) IgnitionHint = HtsVeh::Ignition::Hint::Stalled;      // the stall says what to do (clutch, hold E), until the next try
		StopProgressShown = static_cast<float>(O.HoldProgress);
		if (O.Action == HtsVeh::Ignition::Act::BeginCrank) { Engine.S = HtsVeh::EngineStarter::State::Cranking; Engine.T = 0.0; Engine.CrankSeconds = O.bWillFail ? 1e9 : O.CrankNeededS; }
		else if (O.Action == HtsVeh::Ignition::Act::Cancel || O.Action == HtsVeh::Ignition::Act::Stop) Engine.S = HtsVeh::EngineStarter::State::Off;
		GrindMessageT = FMath::Max(0.f, GrindMessageT - Dt);
		GearboxToastT = FMath::Max(0.f, GearboxToastT - Dt);
	}
	Input.bStarter = Engine.Starter();                    // the starter turns the engine, no fuel
	Input.bIgnition = Engine.Ignition();                  // then the fuel and the idle governor take it
	Input.AltitudeM = static_cast<float>(RealAltitudeM());   // game height in metres x the loaded map's vertical scale = the real altitude (one source: the world-state subsystem)
	if (bWindModel && Hull)
	{
		// the wind model: the place (game metres), the real altitude, the exposure and the game time give the wind vector; the gusts travel with the mean wind
		const FVector Loc = Hull->GetComponentLocation();
		const HtsVeh::V3 Wv = WindModel.WindAt(Loc.X * 0.01, Loc.Y * 0.01, RealAltitudeM(), WindExposure, GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0);
		Input.Wind = FVector(Wv.X, Wv.Y, 0.0);
	}
	else Input.Wind = WindMs;
	// the weather on the road for the wheels' grip: sampled here, on the game thread, four times a second and pushed by value (the physics thread never reads the world state); which physical material means which surface refreshes every 2 s
	GripPullT -= Dt; SurfaceMapT -= Dt;
	if (SurfaceMapT <= 0.f) { SurfaceMapT = 2.f; FHtsVehicleSim::RefreshSurfaceMap(); }
	if (GripPullT <= 0.f && Hull && GetWorld())
	{
		GripPullT = 0.25f;
		if (const UHtsWorldStateSubsystem* Wx = GetWorld()->GetSubsystem<UHtsWorldStateSubsystem>()) Input.Grip = HtsGripAt(*Wx, Hull->GetComponentLocation());
	}
}

void AHtsTruckPawn::LogTest(const TCHAR* Tag)
{
	if (LogFile.IsEmpty()) return;
	const FVector P = GetActorLocation() * 0.01;
	const FRotator R = GetActorRotation();
	int32 Contact = 0;
	for (const FHtsWheelOutput& W : LastOutput.Wheels) Contact += W.bContact ? 1 : 0;
	FString Comp;
	for (const FHtsWheelOutput& W : LastOutput.Wheels) Comp += FString::Printf(TEXT(" %.2f/%.0fk"), W.Compression, W.Load * 0.001f);
	const FString Line = FString::Printf(TEXT("%s t %.2f pos %.2f %.2f %.2f yaw %.1f pitch %.1f roll %.1f | speed %.2f m/s %.1f km/h rpm %.0f gear %d grounded %d/%d grade %.1f %% throttle %.2f brake %.2f steer %.2f | drive %.0f N brake %.0f N resist %.0f N steps %lld | comp/load%s"),
		Tag, ScriptTime, P.X, P.Y, P.Z, R.Yaw, R.Pitch, R.Roll, LastOutput.SpeedMs, LastOutput.SpeedMs * 3.6f, LastOutput.EngineRpm, LastOutput.Gear, Contact, LastOutput.Wheels.Num(), LastOutput.GradePct,
		Input.Throttle, Input.Brake, Input.Steer, LastOutput.DriveN, LastOutput.BrakeN, LastOutput.ResistN, LastOutput.Steps, *Comp);
	FFileHelper::SaveStringToFile(Line + LINE_TERMINATOR, *LogFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}

void AHtsTruckPawn::TakeShot(const TCHAR* Tag)
{
	if (ShotsTaken >= 16) return;
	++ShotsTaken;
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) PC->ConsoleCommand(TEXT("HighResShot 1920x1080"));
	LogTest(Tag);
#if !UE_BUILD_SHIPPING
	LogCamGround(TEXT("CAMGROUND shot"));
	if (SteeringWheelMesh && LastOutput.Wheels.Num() > 0)
	{
		const double RoadDeg = FMath::RadiansToDegrees(static_cast<double>(LastOutput.Wheels[0].SteerRad)), WheelDeg = FMath::RadiansToDegrees(HtsVeh::SteeringWheelAngle(LastOutput.Wheels[0].SteerRad));
		const FQuat RelQ = SteeringWheelMesh->GetRelativeRotation().Quaternion();
		FVector Ax; float Ang;
		RelQ.ToAxisAndAngle(Ax, Ang);
		AppendTestLog(FString::Printf(TEXT("STEER shot: key %.2f, road wheel %.1f deg, steering wheel asked %.0f deg, VISUAL (unwrapped, 240 deg/s at most, eased) %.0f deg (orientation %.0f deg about (%.2f %.2f %.2f)); look ahead yaw %.1f pitch %.1f; fov %.0f; %s"), Input.Steer, RoadDeg, WheelDeg, FMath::RadiansToDegrees(WheelVisualRad), FMath::RadiansToDegrees(Ang), Ax.X, Ax.Y, Ax.Z, LookAheadState.Update(0.0, 0.0, 0.0).YawDeg, LookAheadState.Update(0.0, 0.0, 0.0).PitchDeg, CockpitCam ? CockpitCam->FieldOfView : 0.f, *SteerNote));
	}
	if (ViewIndex == 1 && CockpitCam) AppendTestLog(FString::Printf(TEXT("COCKPIT shot: look pitch %.0f yaw %.0f, head lift up %.1f cm forward %.1f cm, bob %.1f %.1f cm, eye (cab space) %.1f %.1f %.1f cm; %s"), LookPitch, LookYaw, HeadLiftNow.UpM * 100.0, HeadLiftNow.FwdM * 100.0, HeadBobNow.X * 100.0, HeadBobNow.Y * 100.0, EyeRest.X, EyeRest.Y, EyeRest.Z, *CockpitEyeNote));
#endif
}

void AHtsTruckPawn::RunTestScript(float Dt)
{
	ScriptTime += Dt;
	FVector4 Cur(0, 0, 1, 0);
	for (const FVector4& Row : Script) { if (Row.X <= ScriptTime) Cur = Row; else break; }
	Input.Throttle = Cur.Y; Input.Brake = Cur.Z; Input.Steer = Cur.W;
	ApplyLockAid(Dt);                                                                                    // the scripted drive has the player's lock aid too (the hands-free climb of 2026-10-24 stood with a hanging wheel and open differentials)
	if (ScriptTime - LastLog >= 0.5) { LastLog = ScriptTime; LogTest(TEXT("DRIVE")); }
	if (NextShot < ShotTimes.Num() && ScriptTime >= ShotTimes[NextShot])
	{
		++NextShot;
		TakeShot(TEXT("SHOT"));
	}
	if (!bScriptDone && ScriptTime > Script.Last().X) { bScriptDone = true; LogTest(TEXT("DONE")); }
}

bool AHtsTruckPawn::RoutePointAt(float S, FVector2D& OutP, FVector2D& OutDir) const
{
	if (Route.Num() < 2) return false;
	S = FMath::Clamp(S, 0.f, RouteS.Last());
	int32 Lo = 0, Hi = Route.Num() - 1;
	while (Hi - Lo > 1) { const int32 Mid = (Lo + Hi) / 2; if (RouteS[Mid] <= S) Lo = Mid; else Hi = Mid; }
	const float Len = FMath::Max(RouteS[Lo + 1] - RouteS[Lo], 1e-3f);
	OutP = FMath::Lerp(Route[Lo], Route[Lo + 1], (S - RouteS[Lo]) / Len);
	OutDir = (Route[Lo + 1] - Route[Lo]) / Len;
	return true;
}

void AHtsTruckPawn::NoteAnomaly(const TCHAR* Kind, float Value)
{
	const FName K(Kind);
	AnomalyKinds.FindOrAdd(K)++;
	const double* Last = AnomalyLast.Find(K);
	if (Last && ScriptTime - *Last < 4.0) return;                    // one line per kind and 4 s: the same bump is not written fifty times
	AnomalyLast.Add(K, ScriptTime);
	++AnomalyCount;
	if (LogFile.IsEmpty()) return;
	const FVector P = GetActorLocation() * 0.01;
	const FString Line = FString::Printf(TEXT("ANOM %s t %.1f s %.0f pos %.1f %.1f %.1f value %.2f speed %.1f gear %d rpm %.0f thr %.2f brk %.2f grade %.0f %%"), Kind, ScriptTime, RouteProgressCm * 0.01f, P.X, P.Y, P.Z, Value, LastOutput.SpeedMs, LastOutput.Gear, LastOutput.EngineRpm, Input.Throttle, Input.Brake, LastOutput.GradePct);
	FFileHelper::SaveStringToFile(Line + LINE_TERMINATOR, *LogFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	if (K == FName(TEXT("stuck")) || K == FName(TEXT("offroad")) || (K == FName(TEXT("jolt")) && FMath::Abs(Value) > 30.f)) { LogContacts(Kind); TakeShot(*FString::Printf(TEXT("SHOT-%s"), Kind)); }
}

void AHtsTruckPawn::LogContacts(const TCHAR* Why)
{
	if (LogFile.IsEmpty() || !GetWorld()) return;
	TArray<FOverlapResult> Hits;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HtsTruckContacts), false);
	Q.AddIgnoredActor(this);
	const FTransform T = GetActorTransform();
	const FVector Centre = T.TransformPosition(FVector(-60.f, 0.f, 175.f));
	GetWorld()->OverlapMultiByObjectType(Hits, Centre, T.GetRotation(), FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects), FCollisionShape::MakeBox(FVector(440.f, 150.f, 110.f)), Q);
	FString Names;
	int32 N = 0;
	for (const FOverlapResult& H : Hits)
	{
		if (N++ >= 8) break;
		Names += FString::Printf(TEXT(" [%s / %s]"), H.GetActor() ? *H.GetActor()->GetName() : TEXT("?"), H.GetComponent() ? *H.GetComponent()->GetName() : TEXT("?"));
	}
	const FString Line = FString::Printf(TEXT("CONTACT %s t %.1f s %.0f overlaps %d%s"), Why, ScriptTime, RouteProgressCm * 0.01f, Hits.Num(), *Names);
	FFileHelper::SaveStringToFile(Line + LINE_TERMINATOR, *LogFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}

void AHtsTruckPawn::PutOnRoute(float S)
{
	FVector2D P, D;
	if (!RoutePointAt(S, P, D)) return;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HtsTruckRecover), false);
	Q.AddIgnoredActor(this);
	// the road under the middle, the front and the rear axle: the truck is set down at its ride height and pitched with the road (it was dropped from 0.45 m above the middle, level: the landing
	// counted as a jolt and an airborne moment of the route log, and on a 15 % grade the nose sat 0.5 m in the road)
	auto GroundZ = [&](const FVector2D& At, float Default) { FHitResult H; return GetWorld()->LineTraceSingleByChannel(H, FVector(At.X, At.Y, 600000.0), FVector(At.X, At.Y, -80000.0), ECC_Visibility, Q) ? static_cast<float>(H.ImpactPoint.Z) : Default; };
	const float Z = GroundZ(P, GetActorLocation().Z);
	const float Zf = GroundZ(P + D * 340.f, Z), Zr = GroundZ(P - D * 300.f, Z);
	const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
	const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(Zf - Zr, 640.f));
	SetActorLocationAndRotation(FVector(P.X, P.Y, FMath::Max(Z, 0.5f * (Zf + Zr)) + 12.0), FRotator(Pitch, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	RecoverUntil = ScriptTime + 2.5;                                                                           // the route log ignores the set-down (DriveRoute's put-back does the same)
	Hull->SetPhysicsLinearVelocity(FVector::ZeroVector);
	Hull->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	if (Sim.IsValid()) Sim->RequestTeleport();
	SteerFeel.Reset(); BrakeFeel.Reset(); SteerSmooth = 0.f; AirT = 0.f; StuckT = 0.f; OffT = 0.f; FallT = 0.f;
	for (int32 i = 0; i + 1 < Route.Num(); ++i) { if (RouteS[i + 1] >= S) { RouteIdx = i; break; } }
}

void AHtsTruckPawn::RunRoute(float Dt)
{
	ScriptTime += Dt;
	if (NextShot < ShotTimes.Num() && ScriptTime >= ShotTimes[NextShot]) { ++NextShot; TakeShot(TEXT("SHOT")); }
	const FVector Pos = GetActorLocation();
	const FVector2D P2(Pos.X, Pos.Y);
	const float V = LastOutput.SpeedMs;
	const float Total = RouteS.Last();

	// where on the route the truck is (a window of segments around the last one; the whole route when it has lost the thread)
	auto Nearest = [&](int32 From, int32 To, float& OutDist, float& OutProg, int32& OutIdx)
	{
		OutDist = 1e12f;
		for (int32 j = FMath::Max(From, 0); j <= FMath::Min(To, Route.Num() - 2); ++j)
		{
			const FVector2D A = Route[j], B = Route[j + 1], AB = B - A;
			const float L2 = FMath::Max(static_cast<float>(AB.SizeSquared()), 1e-3f);
			const float T = FMath::Clamp(static_cast<float>(FVector2D::DotProduct(P2 - A, AB)) / L2, 0.f, 1.f);
			const float D = static_cast<float>(FVector2D::Distance(P2, A + AB * T));
			if (D < OutDist) { OutDist = D; OutProg = RouteS[j] + T * FMath::Sqrt(L2); OutIdx = j; }
		}
	};
	float Dist = 0.f, Prog = RouteProgressCm;
	int32 Idx = RouteIdx;
	Nearest(RouteIdx - 4, RouteIdx + 80, Dist, Prog, Idx);
	if (Dist > 3000.f) Nearest(0, Route.Num() - 2, Dist, Prog, Idx);
	RouteIdx = Idx; RouteProgressCm = FMath::Max(Prog, RouteProgressCm - 500.f); RouteLateralCm = Dist;

	if (bRouteDone || RouteProgressCm > Total - 800.f || ScriptTime > RouteMaxSeconds)
	{
		if (!bRouteDone)
		{
			bRouteDone = true;
			FString Kinds;
			for (const TPair<FName, int32>& K : AnomalyKinds) Kinds += FString::Printf(TEXT(" %s=%d"), *K.Key.ToString(), K.Value);
			LogTest(TEXT("ROUTE DONE"));
			if (!LogFile.IsEmpty())
			{
				const FString Line = FString::Printf(TEXT("SUMMARY s %.0f m of %.0f m in %.0f s, %d anomaly lines;%s"), RouteProgressCm * 0.01f, Total * 0.01f, ScriptTime, AnomalyCount, *Kinds);
				FFileHelper::SaveStringToFile(Line + LINE_TERMINATOR, *LogFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
			}
		}
		Input.Throttle = 0.f; Input.Brake = 1.f; Input.Steer = 0.f; Input.bParkingBrake = FMath::Abs(V) < 0.5f;
		return;
	}

	// the core's autopilot drives (the driver of the offline lane drive-through: the steered axle on the left lane, a speed plan from the bends and the end of the route, the lock aid on a
	// spinning climb), and brakes for the traffic in its path: the boxes of the traffic's own contact check within 90 m (the hill-traffic film of 2026-10-27: a coach stood 24 s in plain view
	// and the truck drove into it at 4.9 m/s)
	{
		std::vector<HtsVeh::AutopilotObstacle> Obs;
		if (const UHtsTrafficSubsystem* Traffic = GetWorld()->GetSubsystem<UHtsTrafficSubsystem>())
		{
			TArray<Hts::ContactBox> Boxes;
			Traffic->GetVehicleBoxesNear(Pos, 90.0, Boxes);
			Obs.reserve(Boxes.Num());
			for (const Hts::ContactBox& B : Boxes)
			{
				HtsVeh::AutopilotObstacle O;
				O.Centre = HtsVeh::V2{ B.Centre.X, B.Centre.Y }; O.Forward = HtsVeh::V2{ B.Forward.X, B.Forward.Y }; O.HalfLen = B.HalfLen; O.HalfWidth = B.HalfWidth; O.Velocity = HtsVeh::V2{ B.Velocity.X, B.Velocity.Y };
				Obs.push_back(O);
			}
		}
		if (const UHtsTollSubsystem* Toll = GetWorld()->GetSubsystem<UHtsTollSubsystem>())
		{
			TArray<const AHtsTollBarrierActor*> Arms;
			Toll->ClosedArms(Arms);
			for (const AHtsTollBarrierActor* Boom : Arms)
			{
				const UBoxComponent* Solid = Boom->GetSolid();
				const FVector C = Solid->GetComponentLocation() * 0.01, F = Solid->GetForwardVector(), E = Solid->GetScaledBoxExtent() * 0.01;
				HtsVeh::AutopilotObstacle O;
				O.Centre = HtsVeh::V2{ C.X, C.Y }; O.Forward = HtsVeh::V2{ F.X, F.Y }; O.HalfLen = E.X; O.HalfWidth = E.Y; O.Velocity = HtsVeh::V2{ 0.0, 0.0 };
				Obs.push_back(O);
			}
		}
		Pilot.SetObstacles(std::move(Obs));
	}
	const FVector Fwd = GetActorForwardVector();
	const HtsVeh::DriverInput D = Pilot.Update(Pos.X * 0.01, Pos.Y * 0.01, Fwd.X, Fwd.Y, V, Dt, LastOutput.bWheelspin, LastOutput.GradePct, LastOutput.GroundedWheels, LastOutput.Wheels.Num(), LastOutput.EngineRpm);      // the grade: the exhaust brake on long descents (it was never passed), the throttle's feed-forward on climbs; the wheels and rpm: the lock aid sees a hanging wheel
	const float Vt = static_cast<float>(Pilot.TargetSpeed);
	SteerSmooth = static_cast<float>(D.Steer);
	Input.Throttle = static_cast<float>(D.Throttle);
	Input.Brake = static_cast<float>(D.Brake);
	Input.Steer = SteerSmooth;
	Input.bParkingBrake = false;
	Input.bDiffLock = D.bDiffLock;
	Input.bInterAxleLock = D.bInterAxleLock;
	const bool bHeld = Pilot.ObstacleGap < 1e8 && Pilot.TargetSpeed < 0.5;
	if (bHeld != bPilotHeld && !LogFile.IsEmpty())
	{
		const FString Line = bHeld ? FString::Printf(TEXT("AUTOPILOT held for traffic t %.1f s %.0f gap %.1f m speed %.1f"), ScriptTime, RouteProgressCm * 0.01f, Pilot.ObstacleGap, V)
		                           : FString::Printf(TEXT("AUTOPILOT drives on t %.1f s %.0f"), ScriptTime, RouteProgressCm * 0.01f);
		FFileHelper::SaveStringToFile(Line + LINE_TERMINATOR, *LogFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	}
	bPilotHeld = bHeld;

	// what a driver would feel
	const FVector Vel = Hull->GetPhysicsLinearVelocity() * 0.01;
	const float Az = (static_cast<float>(Vel.Z) - PrevVz) / FMath::Max(Dt, 1e-3f);
	PrevVz = static_cast<float>(Vel.Z);
	int32 Grounded = 0;
	for (const FHtsWheelOutput& W : LastOutput.Wheels) Grounded += W.bContact ? 1 : 0;
	const FRotator R = GetActorRotation();
	if (ScriptTime > 3.0 && ScriptTime > RecoverUntil)
	{
		if (FMath::Abs(Az) > 14.f) NoteAnomaly(TEXT("jolt"), Az);
		AirT = Grounded <= 3 ? AirT + Dt : 0.f;
		if (AirT > 0.35f) NoteAnomaly(TEXT("airborne"), static_cast<float>(Grounded));
		if (FMath::Abs(R.Roll) > 9.f) NoteAnomaly(TEXT("roll"), R.Roll);
		const float PitchRel = R.Pitch - FMath::RadiansToDegrees(FMath::Atan(LastOutput.GradePct * 0.01f));       // against the road: a 30 % grade is 16.7 degrees of pitch by itself (the offline DriveMonitor does the same)
		if (FMath::Abs(PitchRel) > 16.f) NoteAnomaly(TEXT("pitch"), PitchRel);
		StuckT = (V < 0.35f && Vt > 2.f) ? StuckT + Dt : 0.f;
		OffT = RouteLateralCm > 700.f ? OffT + Dt : 0.f;
		FallT = Grounded == 0 ? FallT + Dt : 0.f;
		if (StuckT > 5.f) { NoteAnomaly(TEXT("stuck"), Vt); PutOnRoute(RouteProgressCm + 1500.f); }
		else if (OffT > 3.f) { NoteAnomaly(TEXT("offroad"), RouteLateralCm * 0.01f); PutOnRoute(RouteProgressCm + 1000.f); }
		else if (FallT > 1.5f) { NoteAnomaly(TEXT("fall"), 0.f); PutOnRoute(RouteProgressCm + 1500.f); }
	}
	if (ScriptTime - LastTrack >= 5.f)
	{
		LastTrack = static_cast<float>(ScriptTime);
		if (!LogFile.IsEmpty())
		{
			const FString Line = FString::Printf(TEXT("TRACK t %.0f s %.0f of %.0f pos %.1f %.1f %.1f speed %.1f target %.1f lateral %.1f grounded %d/%d gear %d rpm %.0f thr %.2f brk %.2f grade %.0f %% | slip %.0f brakeT %.0f eff %.2f air %.1f lock %d spin %d"), ScriptTime, RouteProgressCm * 0.01f, Total * 0.01f, Pos.X * 0.01, Pos.Y * 0.01, Pos.Z * 0.01, V, Vt, RouteLateralCm * 0.01f, Grounded, LastOutput.Wheels.Num(), LastOutput.Gear, LastOutput.EngineRpm, Input.Throttle, Input.Brake, LastOutput.GradePct, LastOutput.ClutchSlipRpm, LastOutput.BrakeTempMax, LastOutput.BrakeEffectiveness, LastOutput.AirBar, Input.bDiffLock ? 1 : 0, LastOutput.bWheelspin ? 1 : 0);
			FFileHelper::SaveStringToFile(Line + LINE_TERMINATOR, *LogFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
		}
	}
}

void AHtsTruckPawn::UpdateWheels()
{
	if (!Sim.IsValid()) return;
	const int32 N = FMath::Min3(Sim->NumWheels(), HubPivots.Num(), LastOutput.Wheels.Num());
	for (int32 i = 0; i < N; ++i)
	{
		const FHtsWheelOutput& Wo = LastOutput.Wheels[i];
		const FVector Hub = Sim->HubRestLocal(i) * 100.0;
		const float Up = (Wo.Compression - Sim->TravelOf(i) * 0.5f) * 100.f;      // 0 = at rest, > 0 = the wheel is pushed up into the body (the travel is the sim's: the feel profile changes it)
		HubPivots[i]->SetRelativeLocation(Hub + FVector(0.f, 0.f, FMath::Clamp(Up, -30.f, 30.f)));
		HubPivots[i]->SetRelativeRotation(FRotator(-Wo.SpinAngle * RadToDeg, Wo.SteerRad * RadToDeg, 0.f));
	}
}

#if !UE_BUILD_SHIPPING
void AHtsTruckPawn::RunKeyScript(float RealDt)
{
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (KeyScript.Num() == 0 || !bGroundReady || !PC) return;
	if (!bConventionLogged && !LogFile.IsEmpty())
	{
		// the rotation sense of the engine, measured once (HtsVehFeel.h assumes: positive roll = right side down, positive pitch = nose up, positive turn about +X = counter-clockwise for the driver)
		bConventionLogged = true;
		const double RightZ = FRotator(0.f, 0.f, 10.f).RotateVector(FVector::RightVector).Z, FwdZ = FRotator(10.f, 0.f, 0.f).RotateVector(FVector::ForwardVector).Z, UpY = FQuat(FVector::ForwardVector, 0.3).RotateVector(FVector::UpVector).Y;
		const FString L = FString::Printf(TEXT("CONVENTION roll+10: right vector z %.3f (negative = right side down) | pitch+10: forward vector z %.3f (positive = nose up) | turn+0.3 about +X: up vector y %.3f (negative = up tips to the left)"), RightZ, FwdZ, UpY);
		FFileHelper::SaveStringToFile(L + LINE_TERMINATOR, *LogFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	}
	KeyTime += FMath::Min(RealDt, 0.1f);                                         // a 20 s first frame (the map streaming in) must not fire the whole key script in one tick: the player-journey test pressed E, Space, W, A, D and H in the same frame
	FViewport* Viewport = PC->GetLocalPlayer() && PC->GetLocalPlayer()->ViewportClient ? PC->GetLocalPlayer()->ViewportClient->Viewport : nullptr;
	while (NextKey < KeyScript.Num() && KeyScript[NextKey].T <= KeyTime)
	{
		const FKeyEvent& E = KeyScript[NextKey++];
		const bool bAxis = E.Key.IsAxis1D() && !E.Key.IsButtonAxis();                                       // mouse X / Y, sticks: the "down" value is the amount, the event an axis event
		FInputKeyEventArgs Args(Viewport, FInputDeviceId::CreateFromInternalId(0), E.Key, bAxis ? IE_Axis : (E.bDown ? IE_Pressed : IE_Released), E.bDown ? 1.f : 0.f, false, FPlatformTime::Cycles64());
		PC->InputKey(Args);
		LastKeyName = FString::Printf(TEXT("%s %s"), *E.Name, E.bDown ? TEXT("down") : TEXT("up"));
		LogKeyState(*LastKeyName);
	}
	if (KeyTime - LastKeyLog >= 0.25)
	{
		LastKeyLog = KeyTime;
		LogKeyState(TEXT("tick"));
	}
	// pictures at the "shots" times (also in a key test), and the camera variants of "cam_shots"
	if (NextShot < ShotTimes.Num() && KeyTime >= ShotTimes[NextShot]) { ++NextShot; TakeShot(TEXT("SHOT")); }
	if (NextCamShot < CamShots.Num() && KeyTime >= CamShots[NextCamShot].T)
	{
		const FCamShot& C = CamShots[NextCamShot++];
		ChasePitchDeg = C.PitchDeg; ChaseYawOffsetDeg = C.YawOffsetDeg;
		if (C.bHide) { SetActorHiddenInGame(true); if (AActor* Tr = Trailer.Get()) Tr->SetActorHiddenInGame(true); }      // 31 Oct: the eye-height tour pictures show the road, not the tailgate
		Arm->SetRelativeLocation(FVector(0.f, 0.f, C.HeightM * 100.f));
		Arm->TargetArmLength = C.DistM * 100.f;
		CamShotDue = KeyTime + 1.0;
	}
	if (CamShotDue >= 0.0 && KeyTime >= CamShotDue) { CamShotDue = -1.0; TakeShot(TEXT("CAMSHOT")); }
	while (NextLookShot < LookShots.Num() && KeyTime >= LookShots[NextLookShot].X)           // "look_shots": the head turned to yaw / pitch (it stays: the swing back is held off)
	{
		LookYaw = static_cast<float>(LookShots[NextLookShot].Y); LookPitch = static_cast<float>(LookShots[NextLookShot].Z); LookIdle = -1000.f;
		LookYawShown.Snap(LookYaw); LookPitchShown.Snap(LookPitch);                 // the film takes its picture at once: no smoothing swing in it
		++NextLookShot;
	}
}

void AHtsTruckPawn::UpdateTestObstacles(float Dt)
{
	if (PendingObstacles.Num() == 0 && SpawnedObstaclesM.Num() == 0 && LogFile.IsEmpty()) return;
	UWorld* World = GetWorld();
	const FVector2D Me(GetActorLocation().X * 0.01, GetActorLocation().Y * 0.01);
	ObstacleCheckT += Dt;
	if (ObstacleCheckT >= 0.5f && World)
	{
		ObstacleCheckT = 0.f;
		for (int32 i = PendingObstacles.Num() - 1; i >= 0; --i)
		{
			const FTestObstacle& O = PendingObstacles[i];
			if (FVector2D::Distance(O.PosM, Me) > 250.0) continue;
			FHitResult Hit;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(HtsTestObstacle), false);
			Q.AddIgnoredActor(this);
			if (!World->LineTraceSingleByChannel(Hit, FVector(O.PosM.X * 100.0, O.PosM.Y * 100.0, 600000.0), FVector(O.PosM.X * 100.0, O.PosM.Y * 100.0, -80000.0), ECC_Visibility, Q)) continue;
			UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
			if (!Cube) { PendingObstacles.RemoveAt(i); continue; }
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AStaticMeshActor* A = World->SpawnActor<AStaticMeshActor>(FVector(O.PosM.X * 100.0, O.PosM.Y * 100.0, Hit.ImpactPoint.Z + O.SizeM.Z * 50.0), FRotator(0.f, O.YawDeg, 0.f), P);
			if (A)
			{
				A->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
				A->GetStaticMeshComponent()->SetStaticMesh(Cube);
				A->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
				A->SetActorScale3D(O.SizeM);
				UE_LOG(LogTemp, Log, TEXT("HtsTruck test obstacle %.0f x %.0f x %.1f m at (%.1f, %.1f)"), O.SizeM.X, O.SizeM.Y, O.SizeM.Z, O.PosM.X, O.PosM.Y);
				SpawnedObstaclesM.Add(O.PosM);
			}
			PendingObstacles.RemoveAt(i);
		}
	}
	// why a wheel has no ground: every 2 s while a wheel is without contact and the log is on, a trace like the wheel's own tells what it hits (actor, component, how far, how high above the rest ground)
	WheelRayLogT += Dt;
	if (WheelRayLogT >= 2.f && World && !LogFile.IsEmpty() && Sim.IsValid() && LastOutput.Wheels.Num() > 0 && LastOutput.GroundedWheels < LastOutput.Wheels.Num() && Spec)
	{
		WheelRayLogT = 0.f;
		for (int32 i = 0; i < LastOutput.Wheels.Num(); ++i)
		{
			if (LastOutput.Wheels[i].bContact) continue;
			const float Trv = Sim->TravelOf(i), R = Sim->WheelRadius(i);
			const FVector TopLocal = Sim->HubRestLocal(i) * 100.0 + FVector(0.0, 0.0, 0.5 * Trv * 100.0);
			const FVector Top = GetActorTransform().TransformPosition(TopLocal);
			const FVector Up = GetActorUpVector();
			FHitResult Hit;
			FCollisionQueryParams Q(SCENE_QUERY_STAT(HtsWheelRayLog), false);
			Q.AddIgnoredActor(this);
			const FVector A = Top + Up * 30.0, B = Top + Up * 30.0 - Up * (30.0 + Trv * 100.0 + R * 100.0 + 5.0);
			const bool bHit = World->LineTraceSingleByChannel(Hit, A, B, ECC_Visibility, Q);
			const FString Who = bHit && Hit.GetActor() ? FString::Printf(TEXT("%s / %s"), *Hit.GetActor()->GetName(), Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("-")) : FString(TEXT("nothing"));
			const FString Line = FString::Printf(TEXT("WHEELRAY wheel %d no contact: %s, hit distance %.2f m (rest %.2f m), grounded %d/%d, pitch %.1f roll %.1f"), i, *Who, bHit ? Hit.Distance * 0.01 : -1.0, 0.3 + Trv * 0.5 + R, LastOutput.GroundedWheels, LastOutput.Wheels.Num(), GetActorRotation().Pitch, GetActorRotation().Roll);
			FFileHelper::SaveStringToFile(Line + LINE_TERMINATOR, *LogFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
		}
	}
	// the wheel log ("wheel_log_s"): every wheel's own ray (the WHEELRAY one) gives the height it stands on and the component under it, so a drive over a bridge shows
	// whether the wheels met the deck pieces at the road height (bridge kit, 31 Oct): WHEELS t <s> route <m> speed <km/h> | <wheel>:<contact 0/1> z <m> <actor> / <component> ...
	WheelLogT += Dt;
	if (WheelLogEveryS > 0.f && WheelLogT >= WheelLogEveryS && World && !LogFile.IsEmpty() && Sim.IsValid() && LastOutput.Wheels.Num() > 0 && Spec)
	{
		WheelLogT = 0.f;
		FString Line = FString::Printf(TEXT("WHEELS t %.2f route %.1f speed %.1f |"), ScriptTime, RouteProgressCm * 0.01f, LastOutput.SpeedMs * 3.6f);
		const FVector Up = GetActorUpVector();
		FCollisionQueryParams Q(SCENE_QUERY_STAT(HtsWheelLog), false);
		Q.AddIgnoredActor(this);
		for (int32 i = 0; i < LastOutput.Wheels.Num(); ++i)
		{
			const float Trv = Sim->TravelOf(i), R = Sim->WheelRadius(i);
			const FVector Top = GetActorTransform().TransformPosition(Sim->HubRestLocal(i) * 100.0 + FVector(0.0, 0.0, 0.5 * Trv * 100.0));
			const FVector A = Top + Up * 30.0, B = Top + Up * 30.0 - Up * (30.0 + Trv * 100.0 + R * 100.0 + 50.0);
			FHitResult Hit;
			const bool bHit = World->LineTraceSingleByChannel(Hit, A, B, ECC_Visibility, Q);
			if (bHit) Line += FString::Printf(TEXT(" %d:%d z %.3f %s / %s"), i, LastOutput.Wheels[i].bContact ? 1 : 0, Hit.ImpactPoint.Z * 0.01, Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("-"), Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("-"));
			else Line += FString::Printf(TEXT(" %d:%d z none"), i, LastOutput.Wheels[i].bContact ? 1 : 0);
		}
		FFileHelper::SaveStringToFile(Line + LINE_TERMINATOR, *LogFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	}
	// the impact log: close to a block, every 0.1 s
	ImpactLogT += Dt;
	if (ImpactLogT >= 0.1f && !LogFile.IsEmpty())
	{
		double Near = 1e9;
		for (const FVector2D& P : SpawnedObstaclesM) Near = FMath::Min(Near, static_cast<double>(FVector2D::Distance(P, Me)));
		if (Near < 15.0)
		{
			ImpactLogT = 0.f;
			const FVector V = Hull->GetPhysicsLinearVelocity() * 0.01;
			const FRotator R = GetActorRotation();
			int32 Contact = 0;
			for (const FHtsWheelOutput& W : LastOutput.Wheels) Contact += W.bContact ? 1 : 0;
			const FString Line = FString::Printf(TEXT("IMPACT dist %.1f speed %.1f up %.2f pitch %.1f roll %.1f wheels %d/%d pos %.1f %.1f %.2f"), Near, LastOutput.SpeedMs, V.Z, R.Pitch, R.Roll, Contact, LastOutput.Wheels.Num(), Me.X, Me.Y, GetActorLocation().Z * 0.01);
			FFileHelper::SaveStringToFile(Line + LINE_TERMINATOR, *LogFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
		}
	}
}

double AHtsTruckPawn::SteeringWheelRimY() const
{
	// the sideways position (vehicle Y, cm) of the top of the steering wheel rim relative to its centre: a right turn must move it to the right (positive)
	if (!bSteerWheelOk || !SteeringWheelMesh) return 0.0;
	FVector Up = FVector::UpVector; Up -= SteerAxis * FVector::DotProduct(Up, SteerAxis);
	if (!Up.Normalize()) return 0.0;
	const FTransform& C = SteeringWheelMesh->GetComponentTransform();
	const FTransform V = GetActorTransform();
	return V.InverseTransformPosition(C.TransformPosition(SteerPivot + Up * SteerRadius)).Y - V.InverseTransformPosition(C.TransformPosition(SteerPivot)).Y;
}

void AHtsTruckPawn::LogKeyState(const TCHAR* Tag)
{
	if (LogFile.IsEmpty()) return;
	const TCHAR* Eng = Engine.Ignition() ? TEXT("running") : (Engine.Starter() ? TEXT("cranking") : TEXT("off"));
	const FString Line = FString::Printf(TEXT("KEYSTATE t %.2f [%s] engine %s paused %d auto %d gear %d rpm %.0f speed %.1f throttle %.2f brake %.2f steer %.2f parking %d reverse %d exhaust %d lock %d cockpit %d lookyaw %.0f back %.2f pad %d swayroll %.2f swaypitch %.2f bodyroll %.2f bodypitch %.2f wheelY %.1f ax %.2f ay %.2f view %d air %.2f"),
		KeyTime, Tag, Eng, bPaused ? 1 : 0, Input.bAutomatic ? 1 : 0, LastOutput.Gear, LastOutput.EngineRpm, LastOutput.SpeedMs, Input.Throttle, Input.Brake, Input.Steer, Input.bParkingBrake ? 1 : 0, bReverseMode ? 1 : 0, Input.EngineBrakeLevel, Input.bDiffLock ? 1 : 0, bCockpitView ? 1 : 0, LookYaw, LookBackBlend, bUsingPad ? 1 : 0, SwayRoll, SwayPitch, GetActorRotation().Roll, GetActorRotation().Pitch, SteeringWheelRimY(), LastOutput.AccelLocal.X, LastOutput.AccelLocal.Y, ViewIndex, LastOutput.AirBar);
	FFileHelper::SaveStringToFile(Line + LINE_TERMINATOR, *LogFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}
#endif

void AHtsTruckPawn::UpdateTrailer()
{
	// off unless the spec says so (no spec does yet): the trailer pawn is joined to the fifth wheel by the physics thread (FHtsVehicleSim::Couple_PT, tested offline in Test_Coupling.cpp)
	if (!Spec || !Spec->bTrailerJoint || !Sim.IsValid()) return;
	AHtsTruckPawn* T = Trailer;
	if (!T || T == this || !T->bGroundReady || !T->Sim.IsValid() || !T->Spec || T->Spec->bHasEngine || T->Spec->Kingpin.IsNearlyZero() || Spec->FifthWheel.IsNearlyZero())
	{
		if (bTrailerCoupled) { Sim->ClearTrailer(); Sim->SetExternalLoad(0.f, 0.f); bTrailerCoupled = false; }
		return;
	}
	if (!bTrailerCoupled)
	{
		const UHtsVehicleSpec& TS = *T->Spec;
		T->bTowed = true;
		// the springs of the tractor are sized for the weight the kingpin puts on the fifth wheel (the trailer's own are sized by its kingpin: Vehicle::ComputeStaticLoads)
		const float TrailerKg = (TS.KerbTonnes + FMath::Min(T->CargoTonnes, TS.MaxCargoTonnes)) * 1000.f;
		const float Share = TS.MaxCargoTonnes > 0.f ? FMath::Clamp(T->CargoTonnes / TS.MaxCargoTonnes, 0.f, 1.f) : 0.f;
		float AxlesX = 0.f;
		for (const FHtsAxle& A : TS.Axles) AxlesX += A.X;
		AxlesX /= static_cast<float>(FMath::Max(1, TS.Axles.Num()));
		Sim->SetExternalLoad(static_cast<float>(HtsVeh::KingpinLoadN(TrailerKg, FMath::Lerp(TS.CogXEmpty, TS.CogXLoaded, Share), AxlesX, TS.Kingpin.X)), Spec->FifthWheel.X);
		Sim->SetTrailer(T->Sim, Spec->FifthWheel, TS.Kingpin);
		bTrailerCoupled = true;
	}
	// the brake line: the service-brake demand (not the brake key: in the automatic's reverse that key drives the truck back) and the spring brakes of this truck, the same air over both
	HtsVeh::DriverInput Mine;
	Mine.bParkingBrake = Input.bParkingBrake;
	const HtsVeh::DriverInput Line = HtsVeh::BrakeLine(Mine, LastOutput.BrakeDemand);
	FHtsDriverInput L;
	L.Throttle = 0.f; L.Brake = static_cast<float>(Line.Brake); L.bParkingBrake = Line.bParkingBrake; L.bIgnition = false; L.Wind = Input.Wind; L.Grip = Input.Grip;
	T->Sim->PushInput(L);
	T->Hull->WakeRigidBody();
}

void AHtsTruckPawn::Tick(float Dt)
{
	Super::Tick(Dt);
#if !UE_BUILD_SHIPPING
	RunKeyScript(FApp::GetDeltaTime());
	if (bGroundReady && !bPaused) UpdateTestObstacles(Dt);
	if (bDevJumpPending && !bPaused) UpdateDevJump(Dt);
#endif
	if (bPaused)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController())) HandlePauseKeys(PC);
		return;
	}
	if (!bGroundReady)
	{
		// the map streams in around the truck: it waits, frozen, until the ground (road, landscape) under it answers a trace, then it is set down on it
		WaitedForGround += Dt;
		FVector G;
		if (WaitedForGround > 0.5f && FindGround(G))
		{
			bGroundReady = true;
			SetActorLocation(G + FVector(0.0, 0.0, 45.0), false, nullptr, ETeleportType::TeleportPhysics);
			SetupSim();
#if !UE_BUILD_SHIPPING
			if (StartSpeedMs > 0.5f)
			{
				// the hit test throws the truck at speed along its heading; the wheels turn with the road (the sim's teleport carries the speed)
				Hull->SetPhysicsLinearVelocity(GetActorForwardVector() * StartSpeedMs * 100.f);
				if (Sim.IsValid()) Sim->RequestTeleport(StartSpeedMs);
			}
#endif
			UE_LOG(LogTemp, Log, TEXT("HtsTruck: ground found after %.1f s at z %.1f m"), WaitedForGround, G.Z * 0.01);
		}
		return;
	}
	if (!Sim.IsValid()) return;
	LastOutput = Sim->ReadOutput();
	if (bTowed) { UpdateWheels(); return; }                      // a trailer: the tractor that pulls it gives it the brake line (UpdateTrailer); no driver, engine or audio
	if (bRoute) RunRoute(Dt);
	else if (bScript) RunTestScript(Dt);
	else ReadDriverInput(Dt);
	UpdateEngine(Dt);
	UpdateAirAlert(Dt);
	if (Lamps)
	{
		// the lamps: the sky's light (the sky hands it to the traffic subsystem), the driver's switches, the service brake (R13's stop-lamp signal)
		const UHtsTrafficSubsystem* Traffic = GetWorld()->GetSubsystem<UHtsTrafficSubsystem>();
		const HtsVeh::PlayerSignals& Sg = Signals.Get();
		Hts::LampInput LI;
		LI.Dt = Dt; LI.Time = GetWorld()->GetTimeSeconds();
		if (Traffic) { LI.Daylight01 = Traffic->GetDaylight(); LI.FogVisibilityM = Traffic->GetFogVisibilityM(); }
		LI.Headlights = Sg.Headlights; LI.Indicator = Sg.Indicator; LI.bHazards = Sg.bHazards;
		LI.bServiceBrake = LastOutput.BrakeDemand > 0.02f; LI.bIgnition = Input.bIgnition;
		Hts::StepPlayerLamps(LI, LampMemory);
		Lamps->SetState(LampMemory);
	}
	Sim->PushInput(Input);
	UpdateTrailer();
	Hull->WakeRigidBody();                        // a body that rests on its springs falls asleep, and a sleeping body is not stepped by the sim
	Input.ShiftRequest = 0;
	Input.RangeRequest = 0;
	Input.ForceGear = INT32_MIN;
	const double TFeel = FPlatformTime::Seconds();
	UpdateWheels();
	UpdateFeel(Dt);
	UpdateCabNeedles(Dt);
	UpdateCabLight();
	UpdateMirrors(Dt);
	const double TAudio = FPlatformTime::Seconds();
	if (Audio) Audio->Update(LastOutput, Input.Throttle, Input.bParkingBrake, Input.bIgnition, Input.bStarter, Input.bAutomatic, Dt, bCockpitView);
	if (Smoke) Smoke->Update(LastOutput, Input.Throttle, Input.bIgnition, Input.bStarter, Input.AltitudeM, Dt);
	// what the truck costs per frame (written to the log every 10 s of play: HtsTruck perf ...)
	const double TEnd = FPlatformTime::Seconds();
	PerfFeelMs += (static_cast<float>((TAudio - TFeel) * 1000.0) - PerfFeelMs) * 0.05f;
	PerfAudioMs += (static_cast<float>((TEnd - TAudio) * 1000.0) - PerfAudioMs) * 0.05f;
	PerfLogT += Dt;
	if (PerfLogT >= 10.f)
	{
		PerfLogT = 0.f;
		UE_LOG(LogTemp, Log, TEXT("HtsTruck perf: sim step %.3f ms on the physics thread (about %.0f steps a second, %.2f ms a frame at 60 fps), wheels + feel %.3f ms, audio %.3f ms per frame (game thread)"),
			LastOutput.StepMs, 1.f / FMath::Max(LastOutput.LastDt, 1e-4f), LastOutput.StepMs * FMath::Max(1.f, 1.f / FMath::Max(LastOutput.LastDt, 1e-4f) / 60.f), PerfFeelMs, PerfAudioMs);
	}
}

#if !UE_BUILD_SHIPPING
void AHtsTruckPawn::AppendTestLog(const FString& Line)
{
	UE_LOG(LogTemp, Log, TEXT("HtsTruck: %s"), *Line);
	if (!LogFile.IsEmpty()) FFileHelper::SaveStringToFile(Line + LINE_TERMINATOR, *LogFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}
#endif
