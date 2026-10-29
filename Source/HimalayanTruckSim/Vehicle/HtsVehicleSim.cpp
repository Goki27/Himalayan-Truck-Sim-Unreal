#include "Vehicle/HtsVehicleSim.h"

#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "GameFramework/Actor.h"
#include "CollisionQueryParams.h"
#include "PhysicsProxy/SingleParticlePhysicsProxy.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "UObject/UObjectIterator.h"

namespace
{
	constexpr double M2Cm = 100.0;
	constexpr double Cm2M = 0.01;

	HtsVeh::V3 ToV3(const FVector& V) { return HtsVeh::V3(V.X, V.Y, V.Z); }
	FVector ToFVector(const HtsVeh::V3& V) { return FVector(V.X, V.Y, V.Z); }
	// the physical materials the wheel traces know by name (RefreshSurfaceMap, game thread) as a pointer -> surface table; the physics thread only compares pointers, it never reads the objects
	using FHtsGripSurfaceMap = TMap<const UPhysicalMaterial*, int32>;
	FCriticalSection HtsGripMapLock;
	TSharedPtr<const FHtsGripSurfaceMap, ESPMode::ThreadSafe> HtsGripMapShared;

	TSharedPtr<const FHtsGripSurfaceMap, ESPMode::ThreadSafe> HtsGripMapSnapshot()
	{
		FScopeLock L(&HtsGripMapLock);
		return HtsGripMapShared;
	}
}

HtsVeh::Spec FHtsVehicleSim::ToCoreSpec(const UHtsVehicleSpec& In, int32 DrivelineMode)
{
	HtsVeh::Spec S;
	S.bHasEngine = In.bHasEngine;
	for (const FHtsAxle& A : In.Axles)
	{
		HtsVeh::AxleSpec C;
		C.X = A.X; C.HalfTrack = A.HalfTrack; C.TyreRadius = A.TyreRadius; C.TyreWidth = A.TyreWidth;
		C.bSteered = A.bSteered; C.bDriven = A.bDriven; C.bParkingBrake = A.bParkingBrake; C.MaxSteerDeg = A.MaxSteerDeg;
		C.Travel = A.Travel; C.DampingBump = A.DampingBump; C.DampingRebound = A.DampingRebound; C.AntiRoll = A.AntiRoll;
		S.Axles.push_back(C);
	}
	for (float R : In.GearRatios) S.GearRatios.push_back(R);
	S.TyreGrip = In.TyreGrip; S.LoadSensitivity = In.LoadSensitivity; S.LoadSensitivityLong = In.LoadSensitivityLong; S.SlipB = In.SlipB; S.SlipC = In.SlipC;
	S.RollingResistance = In.RollingResistance; S.DragArea = In.DragArea;
	{
		// the side area for the crosswind: the box sides of the body and the cab (metres), 1.2 for the shape
		const double A1 = In.BodyBoxSize.X * In.BodyBoxSize.Z, A2 = In.CabBoxSize.X * In.CabBoxSize.Z;
		S.SideDragArea = In.SideDragArea > 0.f ? In.SideDragArea : 1.2 * (A1 + A2);
		S.SideAreaHeight = (A1 + A2) > 0.0 ? (A1 * In.BodyBoxCentre.Z + A2 * In.CabBoxCentre.Z) / (A1 + A2) : 1.8;
	}
	S.PeakTorqueNm = In.PeakTorqueNm; S.Horsepower = In.Horsepower; S.bTurbo = In.bTurbo;
	S.IdleRpm = In.IdleRpm; S.PeakTorqueRpm = In.PeakTorqueRpm; S.RatedRpm = In.RatedRpm; S.RedlineRpm = In.RedlineRpm;
	S.IdleTorqueFraction = In.IdleTorqueFraction; S.FrictionTorqueFraction = In.FrictionTorqueFraction;
	S.RevUpTime = In.RevUpTime; S.TurboLag = In.TurboLag; S.TurboOffTorque = In.TurboOffTorque;
	S.ReverseRatio = In.ReverseRatio; S.FinalDrive = In.FinalDrive; S.DrivetrainEfficiency = In.DrivetrainEfficiency;
	S.TransferHigh = In.TransferHigh; S.TransferLow = In.TransferLow;
	S.ShiftTime = In.ShiftTime; S.AutoShiftTime = In.AutoShiftTime; S.UpshiftRpm = In.UpshiftRpm; S.UpshiftRpmLight = In.UpshiftRpmLight;
	S.DownshiftRpm = In.DownshiftRpm; S.ClutchEngageRpm = In.ClutchEngageRpm;
	S.StartGear = In.StartGear; S.GovernorKmh = In.GovernorKmh;
	S.MaxBrakeDecelG = In.MaxBrakeDecelG; S.BrakeApplyTime = In.BrakeApplyTime; S.bABS = In.bABS;
	S.bStabilityControl = In.bStabilityControl; S.RscLatG = In.RscLatG; S.bYawControl = In.bYawControl;
	S.ParkingBrakeG = In.ParkingBrakeG; S.EngineBrakeLevels = In.EngineBrakeLevels;
	S.BrakeRefMass = (In.KerbTonnes + In.MaxCargoTonnes) * 1000.0; S.BrakeLoadSensing = In.BrakeLoadSensing;      // the brakes are sized for the laden truck
	S.ExhaustBrakeTorqueFraction = In.ExhaustBrakeTorqueFraction; S.RetarderMaxNm = In.RetarderMaxNm; S.RetarderRefRpm = In.RetarderRefRpm;
	S.Kingpin = ToV3(In.Kingpin);
	S.SteerWheelbase = In.SteerWheelbase();

	// brake heat and air
	S.BrakeHeatScale = In.BrakeHeatScale; S.BrakeThermalMassKJ = In.BrakeThermalMassKJ; S.BrakeCooling = In.BrakeCooling; S.AmbientTemp = In.AmbientTemp;
	S.FadeStartTemp = In.FadeStartTemp; S.FadeFullTemp = In.FadeFullTemp; S.MinBrakeEffectiveness = In.MinBrakeEffectiveness;
	S.AirMaxBar = In.AirMaxBar; S.AirCompressorBarPerSec = In.AirCompressorBarPerSec; S.AirPerApplication = In.AirPerApplication; S.AirWeakBar = In.AirWeakBar;

	// the slip driveline needs an engine (a trailer keeps the old model); the mode argument overrides the spec's flag for a test drive
	S.bSlipDriveline = In.bHasEngine && (DrivelineMode < 0 ? In.bSlipDriveline : DrivelineMode > 0);
	S.bHillStartAssist = S.bSlipDriveline && In.bHillStartAssist;
	S.bTractionControl = S.bSlipDriveline && In.bTractionControl;
	S.EngineInertia = In.EngineInertia; S.WheelInertia = In.WheelInertia; S.ClutchStrength = In.ClutchStrength; S.ClutchCapacity = In.ClutchCapacity;
	S.AltitudeFullPowerM = In.AltitudeFullPowerM; S.AltitudePowerLossPerKm = In.AltitudePowerLossPerKm;
	S.TyrePeakSlipLong = In.TyrePeakSlipLong; S.TyrePeakSlipLat = In.TyrePeakSlipLat; S.TyreCLong = In.TyreCLong; S.TyreCLat = In.TyreCLat;
	S.TyreRelaxation = In.TyreRelaxation; S.TyreSlipFloor = In.TyreSlipFloor;
	S.UnsprungMassKg = In.UnsprungMassKg;       // wheel hop (0 = off; only the slip driveline has it)

	// the ride and the gearbox of the truck the producer liked, over the asset's per-axle numbers (a trailer has no gearbox: ApplyFeel leaves ShiftTime of an engine-less spec alone)
	HtsVeh::FeelProfile Feel;
	Feel.Travel = In.FeelTravel; Feel.DampingBump = In.FeelDampingBump; Feel.DampingRebound = In.FeelDampingRebound; Feel.AntiRollScale = In.FeelAntiRollScale; Feel.ShiftTime = In.FeelShiftTime;
	HtsVeh::ApplyFeel(S, Feel);
	return S;
}

FHtsVehicleSim::FHtsVehicleSim(const UHtsVehicleSpec& Spec, int32 DrivelineMode)
	: Core(ToCoreSpec(Spec, DrivelineMode))
{
	bSlip = Core.GetSpec().bSlipDriveline;
	NumWheelsCached = Core.NumWheels();
	Output.Wheels.SetNum(NumWheelsCached);
}

void FHtsVehicleSim::SetIgnoredActors(const TArray<const AActor*>& Actors)
{
	TArray<uint32> Ids;
	for (const AActor* A : Actors) if (A) Ids.Add(A->GetUniqueID());
	FScopeLock L(&Lock);
	IgnoredIds = MoveTemp(Ids);
}

void FHtsVehicleSim::SetMassLayout(float MassKg, const FVector& CogLocal)
{
	FScopeLock L(&Lock);
	LayoutMass = MassKg;
	LayoutCog = CogLocal;
	bLayoutDirty = true;
}

void FHtsVehicleSim::SetExternalLoad(float Newtons, float XLocal)
{
	FScopeLock L(&Lock);
	ExternalLoadN = Newtons;
	ExternalLoadX = XLocal;
	bExternalDirty = true;
}

void FHtsVehicleSim::SetTrailer(const TSharedPtr<FHtsVehicleSim, ESPMode::ThreadSafe>& InTrailer, const FVector& FifthLocal, const FVector& KingpinLocal)
{
	FScopeLock L(&Lock);
	TrailerSim = InTrailer;
	JointFifth = ToV3(FifthLocal);
	JointKingpin = ToV3(KingpinLocal);
}

void FHtsVehicleSim::ClearTrailer()
{
	FScopeLock L(&Lock);
	TrailerSim.Reset();
}

void FHtsVehicleSim::PushInput(const FHtsDriverInput& In)
{
	FScopeLock L(&Lock);
	const int32 PendingShift = Input.ShiftRequest;
	const int32 PendingForce = Input.ForceGear;
	const int32 PendingRange = Input.RangeRequest;
	Input = In;
	// a request the physics thread has not consumed yet survives the next frame's push
	if (In.ShiftRequest == 0) Input.ShiftRequest = PendingShift;
	if (In.RangeRequest == 0) Input.RangeRequest = PendingRange;
	if (In.ForceGear == INT32_MIN) Input.ForceGear = PendingForce;
}

int32 FHtsVehicleSim::RefreshSurfaceMap()
{
	TSharedRef<FHtsGripSurfaceMap, ESPMode::ThreadSafe> Map = MakeShared<FHtsGripSurfaceMap, ESPMode::ThreadSafe>();
	for (TObjectIterator<UPhysicalMaterial> It; It; ++It)
	{
		const UPhysicalMaterial* Material = *It;
		if (!Material || Material->HasAnyFlags(RF_ClassDefaultObject)) continue;
		const FString Name = Material->GetName();
		const HtsVeh::Surface Kind = HtsVeh::SurfaceOfMaterialName(TCHAR_TO_UTF8(*Name));
		if (Kind != HtsVeh::Surface::AsphaltDry || Name.StartsWith(TEXT("PM_HTS_"))) Map->Add(Material, static_cast<int32>(Kind));
	}
	const int32 Count = Map->Num();
	FScopeLock L(&HtsGripMapLock);
	HtsGripMapShared = Map;
	return Count;
}

HtsVeh::Surface FHtsVehicleSim::SurfaceOfPhysMaterial(const UPhysicalMaterial* Material)
{
	const TSharedPtr<const FHtsGripSurfaceMap, ESPMode::ThreadSafe> Map = HtsGripMapSnapshot();
	if (!Map.IsValid() || !Material) return HtsVeh::Surface::AsphaltDry;
	const int32* Kind = Map->Find(Material);
	return Kind ? static_cast<HtsVeh::Surface>(*Kind) : HtsVeh::Surface::AsphaltDry;
}

void FHtsVehicleSim::RequestTeleport(float SpeedMs)
{
	FScopeLock L(&Lock);
	bTeleportPending = true; TeleportSpeed = SpeedMs;
}

FHtsVehicleOutput FHtsVehicleSim::ReadOutput() const
{
	FScopeLock L(&Lock);
	return Output;
}

FVector FHtsVehicleSim::HubRestLocal(int32 Wheel) const
{
	return ToFVector(Core.HubRestLocal(Wheel));
}

float FHtsVehicleSim::WheelRadius(int32 Wheel) const
{
	return static_cast<float>(Core.WheelRadius(Wheel));
}

void FHtsVehicleSim::Couple_PT(float Dt)
{
	TSharedPtr<FHtsVehicleSim, ESPMode::ThreadSafe> Trailer;
	HtsVeh::V3 Fifth, Kingpin;
	{
		FScopeLock L(&Lock);
		Trailer = TrailerSim.Pin();
		Fifth = JointFifth; Kingpin = JointKingpin;
	}
	if (!Trailer.IsValid() || Trailer.Get() == this || !Cache.bValid || !Trailer->Cache.bValid || !Proxy || !Trailer->Proxy || Dt <= 0.f) return;
	Chaos::FRigidBodyHandle_Internal* HA = Proxy->GetPhysicsThreadAPI();
	Chaos::FRigidBodyHandle_Internal* HB = Trailer->Proxy->GetPhysicsThreadAPI();
	if (!HA || !HB || HA->ObjectState() != Chaos::EObjectStateType::Dynamic || HB->ObjectState() != Chaos::EObjectStateType::Dynamic) return;

	// both bodies as they will be after their own vehicle's force and gravity; the joint takes the relative motion of the two hitch points out of that, as a force over the step on each
	HtsVeh::JointBody A = Cache.Body, B = Trailer->Cache.Body;
	HtsVeh::PredictVelocities(A, Cache.Force, Cache.Torque, static_cast<double>(Dt));
	HtsVeh::PredictVelocities(B, Trailer->Cache.Force, Trailer->Cache.Torque, static_cast<double>(Dt));
	const HtsVeh::V3 PA = Cache.Origin + Cache.Axes.Rotate(Fifth), PB = Trailer->Cache.Origin + Trailer->Cache.Axes.Rotate(Kingpin);
	const HtsVeh::V3 F = HtsVeh::SolveBallJoint(A, PA, B, PB, static_cast<double>(Dt)) * (1.0 / static_cast<double>(Dt));
	const HtsVeh::V3 TorqueB = HtsVeh::Cross(PB - B.Com, F), TorqueA = HtsVeh::Cross(PA - A.Com, F * -1.0);
	HB->AddForce(Chaos::FVec3(ToFVector(F) * M2Cm), false);
	HB->AddTorque(Chaos::FVec3(ToFVector(TorqueB) * M2Cm * M2Cm), false);
	HA->AddForce(Chaos::FVec3(ToFVector(F * -1.0) * M2Cm), false);
	HA->AddTorque(Chaos::FVec3(ToFVector(TorqueA) * M2Cm * M2Cm), false);
}

void FHtsVehicleSim::Step_PT(UWorld* World, float Dt)
{
	Cache.bValid = false;
	if (!Proxy || !World || Dt <= 0.f) return;
	const double T0 = FPlatformTime::Seconds();
	Chaos::FRigidBodyHandle_Internal* H = Proxy->GetPhysicsThreadAPI();
	if (!H || H->ObjectState() != Chaos::EObjectStateType::Dynamic) return;

	HtsVeh::DriverInput In;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HtsWheelTrace), false);
	bool bTeleported = false;
	float TeleSpeed = 0.f;
	HtsVeh::GripEnv Weather;
	{
		FScopeLock L(&Lock);
		In.Throttle = Input.Throttle; In.Brake = Input.Brake; In.Steer = Input.Steer;
		In.bParkingBrake = Input.bParkingBrake; In.bAutomatic = Input.bAutomatic; In.Clutch = Input.Clutch; In.bClutchPedal = Input.bClutchPedal;
		In.EngineBrakeLevel = Input.EngineBrakeLevel; In.bAutoEngineBrake = Input.bAutoEngineBrake;
		In.ShiftRequest = Input.ShiftRequest; In.ForceGear = Input.ForceGear; In.GearRequest = Input.GearRequest;
		In.bDiffLock = Input.bDiffLock; In.bInterAxleLock = Input.bInterAxleLock; In.RangeRequest = Input.RangeRequest; In.bIgnition = Input.bIgnition; In.bStarter = Input.bStarter; In.AltitudeM = Input.AltitudeM; In.Wind = ToV3(Input.Wind);
		bTeleported = bTeleportPending; bTeleportPending = false; TeleSpeed = TeleportSpeed;
		Weather = Input.Grip;
		Input.ShiftRequest = 0;
		Input.RangeRequest = 0;
		Input.ForceGear = INT32_MIN;
		Input.GearRequest = INT32_MIN;
		for (const uint32 Id : IgnoredIds) Params.AddIgnoredActor(Id);
		if (bLayoutDirty) { Core.SetMassLayout(LayoutMass, ToV3(LayoutCog)); bLayoutDirty = false; }
		if (bExternalDirty) { Core.SetExternalLoad(ExternalLoadN, ExternalLoadX); bExternalDirty = false; }
	}

	// ---------------------------------------------------------------- body state, SI
	const FQuat R = FQuat(H->R());
	HtsVeh::BodyState Body;
	Body.Origin = ToV3(FVector(H->X()) * Cm2M);
	Body.R.Fwd = ToV3(R.GetForwardVector());
	Body.R.Right = ToV3(R.GetRightVector());
	Body.R.Up = ToV3(R.GetUpVector());
	Body.V = ToV3(FVector(H->V()) * Cm2M);
	Body.W = ToV3(FVector(H->W()));
	Body.Mass = static_cast<double>(H->M());
	Body.Com = ToV3(FVector(H->X()) * Cm2M + R.RotateVector(FVector(H->CenterOfMass()) * Cm2M));

	// the ground: a line trace per call (the core asks for three per wheel)
	// the grip of each hit = the surface of its physical material (a pointer lookup, the object is not read) x the weather the game thread sampled at the truck (HtsVeh::ApplyGrip)
	const TSharedPtr<const FHtsGripSurfaceMap, ESPMode::ThreadSafe> SurfaceMap = HtsGripMapSnapshot();
	Params.bReturnPhysicalMaterial = SurfaceMap.IsValid() && SurfaceMap->Num() > 0;
	const HtsVeh::GroundFn Ground = [World, &Params, &SurfaceMap, Weather](const HtsVeh::V3& A, const HtsVeh::V3& B, HtsVeh::GroundHit& Out) -> bool
	{
		FHitResult Hit;
		if (!World->LineTraceSingleByChannel(Hit, FVector(A.X, A.Y, A.Z) * M2Cm, FVector(B.X, B.Y, B.Z) * M2Cm, ECC_Visibility, Params)) return false;
		Out.Dist = static_cast<double>(Hit.Distance) * Cm2M;
		Out.Point = ToV3(FVector(Hit.ImpactPoint) * Cm2M);
		Out.Normal = ToV3(FVector(Hit.ImpactNormal));
		HtsVeh::Surface Base = HtsVeh::Surface::AsphaltDry;
		if (Params.bReturnPhysicalMaterial)
			if (const int32* Kind = SurfaceMap->Find(Hit.PhysMaterial.Get())) Base = static_cast<HtsVeh::Surface>(*Kind);
		HtsVeh::ApplyGrip(Out, Base, Weather);
		return true;
	};

	if (bTeleported) Core.OnTeleport(static_cast<double>(TeleSpeed));
	const HtsVeh::ForceTorque FT = Core.Step(Body, In, Ground, static_cast<double>(Dt));
	H->AddForce(Chaos::FVec3(ToFVector(FT.Force) * M2Cm), false);
	H->AddTorque(Chaos::FVec3(ToFVector(FT.Torque) * M2Cm * M2Cm), false);

	// what the joint with a trailer needs (Couple_PT): the body before the step on its principal axes, the inverse inertia in SI (Chaos keeps kg cm2), the vehicle's force and torque
	{
		const FQuat Principal = R * FQuat(H->RotationOfMass());
		Cache.Body.Com = Body.Com; Cache.Body.V = Body.V; Cache.Body.W = Body.W; Cache.Body.Mass = Body.Mass;
		Cache.Body.R.Fwd = ToV3(Principal.GetForwardVector()); Cache.Body.R.Right = ToV3(Principal.GetRightVector()); Cache.Body.R.Up = ToV3(Principal.GetUpVector());
		const FVector InvI(H->InvI());
		Cache.Body.InvInertia = ToV3(InvI * (M2Cm * M2Cm));
		Cache.Origin = Body.Origin; Cache.Axes = Body.R;
		Cache.Force = FT.Force; Cache.Torque = FT.Torque;
		Cache.bValid = true;
	}

	// ---------------------------------------------------------------- output
	const HtsVeh::VehicleOut& C = Core.Output();
	FScopeLock L(&Lock);
	Output.Wheels.SetNum(NumWheelsCached);
	for (int32 i = 0; i < NumWheelsCached && i < static_cast<int32>(C.Wheels.size()); ++i)
	{
		const HtsVeh::WheelOut& W = C.Wheels[i];
		FHtsWheelOutput& O = Output.Wheels[i];
		O.bContact = W.bContact; O.Compression = static_cast<float>(W.Compression); O.SteerRad = static_cast<float>(W.SteerRad);
		O.SpinAngle = static_cast<float>(W.SpinAngle); O.Load = static_cast<float>(W.Load); O.SlipAngle = static_cast<float>(W.SlipAngle);
		O.bLocked = W.bLocked; O.bSpinning = W.bSpinning; O.Surface = W.Surface;
	}
	Output.SpeedMs = static_cast<float>(C.SpeedMs);
	Output.EngineRpm = static_cast<float>(C.EngineRpm);
	Output.Gear = C.Gear;
	Output.bShifting = C.bShifting;
	Output.DriveN = static_cast<float>(C.DriveN);
	Output.BrakeN = static_cast<float>(C.BrakeN);
	Output.ResistN = static_cast<float>(C.ResistN);
	Output.GradePct = static_cast<float>(C.GradePct);
	Output.BrakeApplied = static_cast<float>(C.BrakeApplied);
	Output.BrakeDemand = static_cast<float>(C.BrakeDemand);
	Output.bWheelspin = C.bWheelspin;
	Output.bLocked = C.bLocked;
	Output.bEngineBrake = C.bEngineBrake;
	Output.bGradeHold = C.bGradeHold; Output.bKickdown = C.bKickdown;
	Output.GroundedWheels = C.GroundedWheels;
	Output.MassKg = static_cast<float>(C.MassKg);
	Output.SelfAligningNm = static_cast<float>(C.SelfAligningNm);
	Output.SimTime = C.SimTime;
	Output.LastDt = static_cast<float>(C.LastDt);
	Output.Steps = C.Steps;
	StepMsAvg += (static_cast<float>((FPlatformTime::Seconds() - T0) * 1000.0) - StepMsAvg) * 0.02f;
	Output.StepMs = StepMsAvg;
	Output.AngVelLocal = ToFVector(C.AngVelLocal);
	Output.AccelLocal = ToFVector(C.AccelLocal);
	Output.AccelLocalSmooth = ToFVector(C.AccelLocalSmooth);
	Output.ClutchSlipRpm = static_cast<float>(C.ClutchSlipRpm);
	Output.BrakeTempMax = static_cast<float>(C.BrakeTempMax);
	Output.BrakeEffectiveness = static_cast<float>(C.BrakeEffectiveness);
	Output.AirBar = static_cast<float>(C.AirBar);
	Output.SpringBrakeShare = static_cast<float>(C.SpringBrakeShare);
	Output.bSpringBrakeOn = C.bSpringBrakeOn;
	Output.bParkingBrake = C.bParkingBrake;
	Output.bLowRange = C.bLowRange;
	Output.bLowRangeAuto = C.bLowRangeAuto;
	Output.bRangeRefused = C.bRangeRefused;
	Output.bDiffLockIn = C.bDiffLockIn; Output.bInterAxleLockIn = C.bInterAxleLockIn;
	Output.bEngineRunning = C.bEngineRunning; Output.bStalled = C.bStalled; Output.StallCount = C.StallCount; Output.GrindCount = C.GrindCount;
	Output.bOverRev = C.bOverRev; Output.EngineDamage = static_cast<float>(C.EngineDamage);
	Output.ClutchTempC = static_cast<float>(C.ClutchTempC); Output.bClutchSmoke = C.bClutchSmoke; Output.ClutchWear = static_cast<float>(C.ClutchWear); Output.ClutchSlipKW = static_cast<float>(C.ClutchSlipKW);
	Output.TractionControl = static_cast<float>(C.TractionControl);
	Output.bSlipDriveline = bSlip;
}
