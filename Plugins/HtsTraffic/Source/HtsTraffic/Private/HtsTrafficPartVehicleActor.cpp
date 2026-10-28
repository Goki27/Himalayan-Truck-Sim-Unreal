#include "HtsTrafficPartVehicleActor.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HtsTrafficGround.h"
#include "HtsTrafficSubsystem.h"
#include "HtsTrafficShellComponent.h"
#include "HtsWheelFit.h"

AHtsTrafficPartVehicleActor::AHtsTrafficPartVehicleActor()
{
	PrimaryActorTick.bCanEverTick = false; // driven explicitly by the subsystem's own clock (DriveTo), not the engine tick
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	SetRootComponent(Body);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetMobility(EComponentMobility::Movable);
	Shell = CreateDefaultSubobject<UHtsTrafficShellComponent>(TEXT("Shell"));
	Shell->SetupAttachment(Body);
}

void AHtsTrafficPartVehicleActor::SetupFromCatalogue(UStaticMesh* BodyMesh, const TArray<UStaticMesh*>& WheelMesh, const TArray<FVector>& HubM, const FHtsWheelRig& InRig)
{
	Rig = InRig;
	if (BodyMesh)
	{
		Body->SetStaticMesh(BodyMesh);
		Shell->FitTo(BodyMesh->GetBounds().GetBox()); // mesh space is actor space: the body is the root, unrotated
	}
	else UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic: part vehicle has no body mesh"));

	// wheel count is only known now (2 for a bike, 3 for an auto-rickshaw, 4 for a car or van), so the components are
	// created here, not as fixed CreateDefaultSubobject members; clears any previous set first (SetupFromCatalogue should
	// only run once per actor in practice, but stays correct if it doesn't).
	for (UStaticMeshComponent* Comp : WheelMeshComp) if (Comp) Comp->DestroyComponent();
	WheelMeshComp.Reset();
	WheelTurn.Reset();
	WheelAt.Reset();
	HubCm.Reset();
	bIsFrontWheel.Reset();

	const int32 Count = HubM.Num();
	HubCm.Reserve(Count);
	for (int32 I = 0; I < Count; ++I)
	{
		// the mesh's own geometry is baked at the hub (in the vehicle's space), so at rest it sits at the body's origin; turning it about the
		// hub is one relative transform, Translate(hub) x Turn x Translate(-hub) (SpinWheels): one component a wheel, not a pivot and a mesh
		const FVector HubPosCm = HubM[I] * 100.0;
		HubCm.Add(HubPosCm);
		WheelTurn.Add(FQuat::Identity);
		WheelAt.Add(HubPosCm);

		UStaticMeshComponent* MeshComp = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		MeshComp->SetupAttachment(Body);
		MeshComp->RegisterComponent();
		MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		MeshComp->SetMobility(EComponentMobility::Movable);
		if (WheelMesh.IsValidIndex(I) && WheelMesh[I])
		{
			MeshComp->SetStaticMesh(WheelMesh[I]);
		}
		else
		{
			MeshComp->SetVisibility(false);
			UE_LOG(LogTemp, Warning, TEXT("Hts.Traffic: part vehicle wheel %d has no mesh"), I);
		}
		WheelMeshComp.Add(MeshComp);
	}


	if (Count == 0)
	{
		WheelRadiusCm = 33.0f;
		WheelbaseCm = 270.0f;
		TrackCm = 150.0f;
		return;
	}

	// measured from the model, not guessed: each tyre's radius is half its own mesh's height (a lorry's twin tyres, a roller's drum, a
	// rickshaw's small front wheel each their own), the hub height only when a mesh is missing, the rig file's radii only when it gives
	// them; wheelbase and track are the X/Y spread of the hubs (any layout: a rickshaw's single front wheel, a bike's pair on one line)
	double SumR = 0.0, MinX = HubM[0].X, MaxX = HubM[0].X, MinY = HubM[0].Y, MaxY = HubM[0].Y;
	RadiusCm.SetNum(Count);
	WheelRoll.Init(0.0f, Count);
	for (int32 I = 0; I < Count; ++I)
	{
		const FVector& H = HubM[I];
		MinX = FMath::Min(MinX, H.X); MaxX = FMath::Max(MaxX, H.X);
		MinY = FMath::Min(MinY, H.Y); MaxY = FMath::Max(MaxY, H.Y);
		float R = static_cast<float>(H.Z * 100.0);
		if (WheelMesh.IsValidIndex(I) && WheelMesh[I])
		{
			const float FromMesh = static_cast<float>(WheelMesh[I]->GetBounds().BoxExtent.Z);
			if (FromMesh >= 1.0f) R = FromMesh;
		}
		if (Rig.RadiusM.IsValidIndex(I) && Rig.RadiusM[I] > 0.01f) R = Rig.RadiusM[I] * 100.0f;
		RadiusCm[I] = R >= 1.0f ? R : 33.0f; // a broken hub never gives a zero-radius spin
		SumR += RadiusCm[I];
	}
	WheelRadiusCm = static_cast<float>(SumR / Count);
	WheelbaseCm = static_cast<float>((MaxX - MinX) * 100.0);
	if (WheelbaseCm < 1.0f) WheelbaseCm = 270.0f;
	TrackCm = static_cast<float>((MaxY - MinY) * 100.0); // near 0 for a bike: no roll is measured (Hts::FitWheels)

	bIsFrontWheel.SetNum(Count);
	for (int32 I = 0; I < Count; ++I)
		bIsFrontWheel[I] = Rig.Front.Num() > 0 ? Rig.Front.Contains(I) : (MaxX - HubM[I].X) * 100.0 < 5.0; // the front-most hubs steer
	MotionAxlesOf(HubM, Rig, FrontAxleAheadM, MotionWheelbaseM);
	FitState = Hts::WheelFitState();
}

void AHtsTrafficPartVehicleActor::DriveTo(const FVector& WorldLocationCm, float HeadingRadians, float InSpeedMs, float DeltaSeconds)
{
	SpeedMs = InSpeedMs;
	if (Shell->IsWreck()) return; // physics has it now; the subsystem no longer drives it

	Shell->SetKinematicVelocity(FVector(FMath::Cos(HeadingRadians), FMath::Sin(HeadingRadians), 0.0) * (InSpeedMs * 100.0));
	FVector SnappedLocation;
	FRotator GroundRotation;
	SnapToGround(WorldLocationCm, HeadingRadians, DeltaSeconds, SnappedLocation, GroundRotation);
	FRotator Rotation = GroundRotation;
	Rotation.Yaw = FMath::RadiansToDegrees(HeadingRadians);
	SetActorLocationAndRotation(SnappedLocation, Rotation);

	// the steering is not in VehiclePose: read from how fast the heading turns through a one-track model (Hts::SteerFromTurn: the signed
	// speed, so a car backing round a bend points its wheels the right way), within this model's own lock
	if (bHasLastHeading && DeltaSeconds > KINDA_SMALL_NUMBER)
	{
		const double YawRate = FMath::FindDeltaAngleRadians(LastHeadingRadians, HeadingRadians) / DeltaSeconds;
		SteerRadians = static_cast<float>(Hts::SteerFromTurn(YawRate, SpeedMs, WheelbaseCm * 0.01, FMath::DegreesToRadians(Rig.MaxSteerDeg)));
	}
	else
	{
		SteerRadians = 0.0f;
	}
	LastHeadingRadians = HeadingRadians;
	bHasLastHeading = true;

	SpinWheels(DeltaSeconds);
}

void AHtsTrafficPartVehicleActor::MotionAxlesOf(const TArray<FVector>& HubM, const FHtsWheelRig& InRig, double& OutFrontAheadM, double& OutWheelbaseM)
{
	// the motion layer's bicycle: the front axle where the steered hubs are, the rear one in the middle of the others (a tandem is one axle)
	OutFrontAheadM = 1.35;
	OutWheelbaseM = 2.5;
	if (HubM.Num() == 0) return;
	double MaxX = HubM[0].X, MinX = HubM[0].X;
	for (const FVector& H : HubM) { MaxX = FMath::Max(MaxX, H.X); MinX = FMath::Min(MinX, H.X); }
	double FrontX = 0.0, RearX = 0.0;
	int32 NFront = 0, NRear = 0;
	for (int32 I = 0; I < HubM.Num(); ++I)
	{
		const bool bFront = InRig.Front.Num() > 0 ? InRig.Front.Contains(I) : (MaxX - HubM[I].X) * 100.0 < 5.0;
		if (bFront) { FrontX += HubM[I].X; ++NFront; }
		else { RearX += HubM[I].X; ++NRear; }
	}
	OutFrontAheadM = NFront > 0 ? FrontX / NFront : MaxX;
	OutWheelbaseM = OutFrontAheadM - (NRear > 0 ? RearX / NRear : MinX);
	if (!(OutWheelbaseM > 0.3)) OutWheelbaseM = FMath::Max(MaxX - MinX, 0.5);
}

void AHtsTrafficPartVehicleActor::DriveShown(const Hts::ShownPose& Pose, double CoreZm, float InSpeedMs, float DeltaSeconds, bool bTraceGround, bool bTurnWheels, double CoreGrade)
{
	SpeedMs = InSpeedMs;
	if (Shell->IsWreck()) return; // physics has it now
	// the origin is FrontAxleAheadM behind the shown front axle along the body (the motion layer drew the axles, the model hangs on them)
	const double Heading = Pose.Yaw;
	const FVector Fwd(FMath::Cos(Heading), FMath::Sin(Heading), 0.0);
	const FVector OriginCm(Pose.FrontAxle.X * 100.0 - Fwd.X * FrontAxleAheadM * 100.0, Pose.FrontAxle.Y * 100.0 - Fwd.Y * FrontAxleAheadM * 100.0, CoreZm * 100.0);
	Shell->SetKinematicVelocity(Fwd * (InSpeedMs * 100.0));
	FVector SnappedLocation;
	FRotator GroundRotation;
	SnapToGround(OriginCm, static_cast<float>(Heading), DeltaSeconds, SnappedLocation, GroundRotation, bTraceGround, FrontAxleAheadM, CoreGrade); // CoreZm is at the front axle
	// the ground's own tilt plus the body on its springs (dive, squat, roll out of the bend) and a two-wheeler's lean
	const FRotator Rotation(GroundRotation.Pitch + FMath::RadiansToDegrees(Pose.Pitch), FMath::RadiansToDegrees(Heading), GroundRotation.Roll + FMath::RadiansToDegrees(Pose.Roll + Pose.Lean));
	// the steer is the motion layer's geometry, within this model's own lock; the wheels' new places are written first and updated by the
	// actor's own move below (once, not twice)
	const float Lock = FMath::DegreesToRadians(Rig.MaxSteerDeg);
	SteerRadians = FMath::Clamp(static_cast<float>(Pose.Steer), -Lock, Lock);
	LastHeadingRadians = static_cast<float>(Heading);
	bHasLastHeading = true;
	if (bTurnWheels)
	{
		SpinWheels(DeltaSeconds + WheelTimeOwed, true);
		WheelTimeOwed = 0.0f;
	}
	else
	{
		WheelTimeOwed += DeltaSeconds;
	}
	const FTransform Was = GetActorTransform();
	if (!UHtsTrafficSubsystem::IsDrawableTransform(FTransform(Rotation, SnappedLocation))) return; // the wheel fit went wrong: it stays where it was, never a NaN to the renderer
	SetActorLocationAndRotation(SnappedLocation, Rotation);
	if (bTurnWheels && GetActorTransform().Equals(Was, 1e-4)) // the actor did not move (standing): the move updated nothing
		for (UStaticMeshComponent* Wheel : WheelMeshComp) if (Wheel) Wheel->UpdateComponentToWorld();
}

void AHtsTrafficPartVehicleActor::SpinWheels(float DeltaSeconds, bool bDeferred)
{
	RollRadians = static_cast<float>(Hts::RollStep(RollRadians, SpeedMs, WheelRadiusCm * 0.01, DeltaSeconds)); // the average wheel, for the log
	const FQuat Steer(FVector::UpVector, SteerRadians);
	for (int32 I = 0; I < WheelMeshComp.Num(); ++I)
	{
		UStaticMeshComponent* Wheel = WheelMeshComp[I];
		if (!Wheel) continue;
		// each wheel by its own radius about the model's axle (the rig: +Y by the catalogue's convention), wrapped (Hts::RollStep)
		const float R = RadiusCm.IsValidIndex(I) ? RadiusCm[I] : WheelRadiusCm;
		if (WheelRoll.IsValidIndex(I)) WheelRoll[I] = static_cast<float>(Hts::RollStep(WheelRoll[I], SpeedMs, R * 0.01, DeltaSeconds));
		const FQuat Roll(Rig.SpinAxis, WheelRoll.IsValidIndex(I) ? WheelRoll[I] : RollRadians);
		const bool bFront = bIsFrontWheel.IsValidIndex(I) && bIsFrontWheel[I];
		// the suspension: the hub up or down from rest along the body's up (Hts::FitWheels), the tyre stays on the road
		const FVector At = HubCm[I] + FVector(0.0, 0.0, GetWheelTravelCm(I));
		const FQuat Turn = bFront ? (Steer * Roll) : Roll;
		WheelTurn[I] = Turn;
		WheelAt[I] = At;
		const FVector Place = At - Turn.RotateVector(HubCm[I]); // the baked hub turned onto At
		if (bDeferred)
		{
			Wheel->SetRelativeLocation_Direct(Place);
			Wheel->SetRelativeRotation_Direct(Turn.Rotator());
		}
		else
		{
			Wheel->SetRelativeLocationAndRotation(Place, Turn);
		}
	}
}

void AHtsTrafficPartVehicleActor::SnapToGround(const FVector& CoreLocationCm, float HeadingRadians, float DeltaSeconds, FVector& OutLocationCm, FRotator& OutExtraRotation, bool bTrace,
	double CoreAtXM, double CoreGrade)
{
	UWorld* World = GetWorld();
	const int32 Count = HubCm.Num();
	if (!World || Count == 0)
	{
		OutLocationCm = CoreLocationCm;
		OutExtraRotation = FRotator::ZeroRotator;
		return;
	}

	// the road under each hub, then Hts::FitWheels: the body on the plane through the hits (exact on a grade), its angles smoothed, each
	// wheel's travel keeping its tyre on the road
	const FRotator HeadingRotation(0.0, FMath::RadiansToDegrees(HeadingRadians), 0.0);
	std::vector<Hts::Vec3> Hubs;
	std::vector<double> Ground, Radii;
	Hubs.reserve(Count);
	Ground.reserve(Count);
	Radii.reserve(Count);
	float Worst = 0.0f;
	for (int32 I = 0; I < Count; ++I)
	{
		const float R = RadiusCm.IsValidIndex(I) ? RadiusCm[I] : WheelRadiusCm;
		Hubs.emplace_back(HubCm[I].X * 0.01, HubCm[I].Y * 0.01, HubCm[I].Z * 0.01); // where the rig put the hub
		Radii.push_back(R * 0.01);                                                  // the tyre's own radius: its suspension takes the difference
		const FVector WheelWorldPos = CoreLocationCm + HeadingRotation.RotateVector(HubCm[I]);
		if (GroundLast.Num() != Count) { GroundLast.Init(FVector(0.0, 0.0, Hts::NoValue), Count); GroundPrev = GroundLast; }
		if (!bTrace && Hts::IsFinite(GroundLast[I].Z))
		{
			// between traces: the road carried on along the grade of this wheel's last two traces
			const FVector L = GroundLast[I] * 0.01, P = GroundPrev[I] * 0.01; // metres
			Ground.push_back(Hts::GroundAhead(L.Z, Hts::Vec2(L.X, L.Y), P.Z, Hts::Vec2(P.X, P.Y), Hts::Vec2(WheelWorldPos.X * 0.01, WheelWorldPos.Y * 0.01)));
			continue;
		}
		float GroundZ = 0.0f;
		const bool bHit = HtsTrafficGround::Trace(World, WheelWorldPos, this, GroundZ); // near window first, then a wide one
		Ground.push_back(bHit ? GroundZ * 0.01 : Hts::NoValue);
		if (bHit) Worst = FMath::Max(Worst, FMath::Abs(CoreLocationCm.Z - GroundZ));
		GroundPrev[I] = GroundLast[I];
		GroundLast[I] = FVector(WheelWorldPos.X, WheelWorldPos.Y, bHit ? GroundZ : Hts::NoValue);
	}
	// the worst gap this tick between the core's own ground claim and the traced surface (for Hts.Traffic.SpawnSmoke's 5 cm check)
	WorstGroundGapCm_ = Worst;
	Hts::WheelFitParams Params;
	Params.Travel = Rig.TravelM;
	Params.CoreAtX = CoreAtXM;
	Params.CoreGrade = CoreGrade;
	Hts::FitWheels(Hubs, Ground, CoreLocationCm.Z * 0.01, DeltaSeconds, Params, FitState, &Radii);

	OutLocationCm = FVector(CoreLocationCm.X, CoreLocationCm.Y, FitState.Z * 100.0);
	OutExtraRotation = FRotator(FMath::RadiansToDegrees(FitState.Pitch), 0.0, FMath::RadiansToDegrees(FitState.Roll));
}

FVector AHtsTrafficPartVehicleActor::GetWheelHubWorld(int32 Index) const
{
	return Body ? Body->GetComponentTransform().TransformPosition(GetWheelHubCm(Index)) : GetActorTransform().TransformPosition(GetWheelHubCm(Index));
}
