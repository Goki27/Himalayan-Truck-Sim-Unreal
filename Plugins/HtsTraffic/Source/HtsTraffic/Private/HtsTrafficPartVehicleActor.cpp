#include "HtsTrafficPartVehicleActor.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HtsTrafficGround.h"
#include "HtsTrafficShellComponent.h"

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

void AHtsTrafficPartVehicleActor::SetupFromCatalogue(UStaticMesh* BodyMesh, const TArray<UStaticMesh*>& WheelMesh, const TArray<FVector>& HubM)
{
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
	for (USceneComponent* Comp : WheelPivot) if (Comp) Comp->DestroyComponent();
	WheelMeshComp.Reset();
	WheelPivot.Reset();
	HubCm.Reset();
	bIsFrontWheel.Reset();

	const int32 Count = HubM.Num();
	HubCm.Reserve(Count);
	for (int32 I = 0; I < Count; ++I)
	{
		// the pivot sits at the hub; the mesh (a child of the pivot) sits at -hub, cancelling that offset so the mesh's own
		// baked geometry (already positioned at the hub, relative to the vehicle origin) renders in the right place — but
		// rotating the PIVOT now swings that same geometry around the hub, which is the wheel spinning in place.
		const FVector HubPosCm = HubM[I] * 100.0;
		HubCm.Add(HubPosCm);

		USceneComponent* Pivot = NewObject<USceneComponent>(this, NAME_None, RF_Transient);
		Pivot->SetupAttachment(Body);
		Pivot->RegisterComponent();
		Pivot->SetRelativeLocation(HubPosCm);
		WheelPivot.Add(Pivot);

		UStaticMeshComponent* MeshComp = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		MeshComp->SetupAttachment(Pivot);
		MeshComp->RegisterComponent();
		MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		MeshComp->SetMobility(EComponentMobility::Movable);
		if (WheelMesh.IsValidIndex(I) && WheelMesh[I])
		{
			MeshComp->SetStaticMesh(WheelMesh[I]);
			MeshComp->SetRelativeLocation(-HubPosCm);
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

	// measured from the catalogue, not guessed: hub Z averages to a wheel radius (rigging convention: ground z 0, wheel
	// touching the ground); wheelbase/track are the X/Y spread of the hubs — works for any layout (an auto-rickshaw's
	// single front wheel plus a rear pair, a bike's front/rear pair sharing one Y, or an ordinary 4-wheel car).
	double SumZ = 0.0, MinX = HubM[0].X, MaxX = HubM[0].X, MinY = HubM[0].Y, MaxY = HubM[0].Y;
	for (const FVector& H : HubM)
	{
		SumZ += H.Z;
		MinX = FMath::Min(MinX, H.X);
		MaxX = FMath::Max(MaxX, H.X);
		MinY = FMath::Min(MinY, H.Y);
		MaxY = FMath::Max(MaxY, H.Y);
	}
	WheelRadiusCm = static_cast<float>((SumZ / Count) * 100.0);
	if (WheelRadiusCm < 1.0f) WheelRadiusCm = 33.0f; // a bad/zero hub falls back rather than producing a zero-radius spin
	WheelbaseCm = static_cast<float>((MaxX - MinX) * 100.0);
	if (WheelbaseCm < 1.0f) WheelbaseCm = 270.0f;
	TrackCm = static_cast<float>((MaxY - MinY) * 100.0); // near 0 for a bike or a rickshaw's single front wheel: SnapToGround then skips roll

	bIsFrontWheel.SetNum(Count);
	for (int32 I = 0; I < Count; ++I) bIsFrontWheel[I] = (MaxX - HubM[I].X) * 100.0 < 5.0; // within 5 cm of the front-most hub
	RadiusCm.SetNum(Count);
	WheelRoll.Init(0.0f, Count);
	for (int32 I = 0; I < Count; ++I) RadiusCm[I] = HubM[I].Z * 100.0 >= 1.0 ? static_cast<float>(HubM[I].Z * 100.0) : WheelRadiusCm;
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

	// steering is not in VehiclePose: approximated from how fast the heading itself is turning (a one-track bicycle model
	// read backwards), same as AHtsTrafficVehicleActor's estimate but using this vehicle's own measured wheelbase.
	if (bHasLastHeading && DeltaSeconds > KINDA_SMALL_NUMBER)
	{
		const float YawRateRadS = FMath::FindDeltaAngleRadians(LastHeadingRadians, HeadingRadians) / DeltaSeconds;
		const float AbsSpeedCmS = FMath::Max(FMath::Abs(SpeedMs) * 100.0f, 50.0f);
		SteerRadians = FMath::Clamp(FMath::Atan2(YawRateRadS * WheelbaseCm, AbsSpeedCmS), -MaxSteerRadians, MaxSteerRadians);
	}
	else
	{
		SteerRadians = 0.0f;
	}
	LastHeadingRadians = HeadingRadians;
	bHasLastHeading = true;

	SpinWheels(DeltaSeconds);
}

void AHtsTrafficPartVehicleActor::SpinWheels(float DeltaSeconds)
{
	RollRadians = FMath::Fmod(RollRadians + (SpeedMs * 100.0f / WheelRadiusCm) * DeltaSeconds, 2.0f * PI); // the average wheel, for the log
	const FQuat Steer(FVector::UpVector, SteerRadians);
	for (int32 I = 0; I < WheelPivot.Num(); ++I)
	{
		if (!WheelPivot[I]) continue;
		// each wheel by its own radius, wrapped so a long drive never costs the angle its precision
		const float R = RadiusCm.IsValidIndex(I) ? RadiusCm[I] : WheelRadiusCm;
		if (WheelRoll.IsValidIndex(I)) WheelRoll[I] = FMath::Fmod(WheelRoll[I] + (SpeedMs * 100.0f / R) * DeltaSeconds, 2.0f * PI);
		const FQuat Roll(FVector::RightVector, WheelRoll.IsValidIndex(I) ? WheelRoll[I] : RollRadians); // the lateral (Y) axis: a wheel's real spin axis
		const bool bFront = bIsFrontWheel.IsValidIndex(I) && bIsFrontWheel[I];
		WheelPivot[I]->SetRelativeRotation(bFront ? (Steer * Roll) : Roll);
	}
}

void AHtsTrafficPartVehicleActor::SnapToGround(const FVector& CoreLocationCm, float HeadingRadians, float DeltaSeconds, FVector& OutLocationCm, FRotator& OutExtraRotation)
{
	UWorld* World = GetWorld();
	const int32 Count = HubCm.Num();
	if (!World || Count == 0)
	{
		OutLocationCm = CoreLocationCm;
		OutExtraRotation = FRotator::ZeroRotator;
		return;
	}

	const FRotator HeadingRotation(0.0, FMath::RadiansToDegrees(HeadingRadians), 0.0);
	TArray<float> HitZ;
	HitZ.SetNum(Count);
	bool bAnyHit = false;
	float SumZ = 0.0f;
	float FrontZSum = 0.0f, RearZSum = 0.0f;
	int32 FrontCount = 0, RearCount = 0;
	float LeftZSum = 0.0f, RightZSum = 0.0f;
	int32 LeftCount = 0, RightCount = 0;

	for (int32 I = 0; I < Count; ++I)
	{
		const FVector WheelWorldPos = CoreLocationCm + HeadingRotation.RotateVector(HubCm[I]);
		float GroundZ = 0.0f;
		const bool bHit = HtsTrafficGround::Trace(World, WheelWorldPos, this, GroundZ); // near window first, then a wide one
		HitZ[I] = bHit ? GroundZ : WheelWorldPos.Z;
		bAnyHit |= bHit;
		SumZ += HitZ[I];

		if (bIsFrontWheel.IsValidIndex(I) && bIsFrontWheel[I]) { FrontZSum += HitZ[I]; ++FrontCount; }
		else { RearZSum += HitZ[I]; ++RearCount; }
		if (HubCm[I].Y <= 0.0f) { LeftZSum += HitZ[I]; ++LeftCount; } // vehicle-local left is -Y (catalogue convention)
		else { RightZSum += HitZ[I]; ++RightCount; }
	}

	const float TargetZ = SumZ / Count;
	const float TargetPitchDeg = (FrontCount > 0 && RearCount > 0 && WheelbaseCm > 1.0f)
		? FMath::RadiansToDegrees(FMath::Atan2(FrontZSum / FrontCount - RearZSum / RearCount, WheelbaseCm)) : 0.0f;
	const float TargetRollDeg = (LeftCount > 0 && RightCount > 0 && TrackCm > 5.0f) // a bike/rickshaw's near-zero track skips roll entirely: no pair to measure it from
		? FMath::RadiansToDegrees(FMath::Atan2(LeftZSum / LeftCount - RightZSum / RightCount, TrackCm)) : 0.0f;

	// at least one wheel's trace is reliable almost every tick on a continuous road surface, so tracking the computed
	// Z/pitch/roll directly (no lag) is what keeps the car on the ground while it drives a grade — a hill road's own
	// surface changes continuously, and a smoothed value always trails a moving target (found 2026-10-24: 7.7 cm worst
	// gap, consistent with lag on a loaded hill section, not a one-time settle-in delay). Smoothing now only holds the last
	// good pose when every wheel misses at once, so a genuine gap in the collision mesh still does not pop the car.
	if (bAnyHit || !bHasGroundHit)
	{
		SmoothedZ = TargetZ;
		SmoothedPitchDeg = TargetPitchDeg;
		SmoothedRollDeg = TargetRollDeg;
	}
	else
	{
		SmoothedZ = FMath::FInterpTo(SmoothedZ, CoreLocationCm.Z, DeltaSeconds, 8.0f);
		SmoothedPitchDeg = FMath::FInterpTo(SmoothedPitchDeg, 0.0f, DeltaSeconds, 8.0f);
		SmoothedRollDeg = FMath::FInterpTo(SmoothedRollDeg, 0.0f, DeltaSeconds, 8.0f);
	}
	bHasGroundHit = bAnyHit || bHasGroundHit;

	// worst (largest) gap this tick between the core's own ground assumption at a wheel's X/Y and the traced surface there
	// (CoreLocationCm.Z is the core's "ground here" claim; a wheel's lowest point at a correct CoreLocationCm.Z would sit
	// exactly at CoreLocationCm.Z by the catalogue's own convention) — for the automation test's "within 5 cm" check.
	float Worst = 0.0f;
	for (int32 I = 0; I < Count; ++I) Worst = FMath::Max(Worst, FMath::Abs(CoreLocationCm.Z - HitZ[I]));
	WorstGroundGapCm_ = Worst;

	OutLocationCm = FVector(CoreLocationCm.X, CoreLocationCm.Y, SmoothedZ);
	OutExtraRotation = FRotator(SmoothedPitchDeg, 0.0, SmoothedRollDeg);
}
