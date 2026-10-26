#include "HtsTrafficPartVehicleActor.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HtsTrafficGround.h"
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

void AHtsTrafficPartVehicleActor::SpinWheels(float DeltaSeconds)
{
	RollRadians = static_cast<float>(Hts::RollStep(RollRadians, SpeedMs, WheelRadiusCm * 0.01, DeltaSeconds)); // the average wheel, for the log
	const FQuat Steer(FVector::UpVector, SteerRadians);
	for (int32 I = 0; I < WheelPivot.Num(); ++I)
	{
		if (!WheelPivot[I]) continue;
		// each wheel by its own radius about the model's axle (the rig: +Y by the catalogue's convention), wrapped (Hts::RollStep)
		const float R = RadiusCm.IsValidIndex(I) ? RadiusCm[I] : WheelRadiusCm;
		if (WheelRoll.IsValidIndex(I)) WheelRoll[I] = static_cast<float>(Hts::RollStep(WheelRoll[I], SpeedMs, R * 0.01, DeltaSeconds));
		const FQuat Roll(Rig.SpinAxis, WheelRoll.IsValidIndex(I) ? WheelRoll[I] : RollRadians);
		const bool bFront = bIsFrontWheel.IsValidIndex(I) && bIsFrontWheel[I];
		WheelPivot[I]->SetRelativeRotation(bFront ? (Steer * Roll) : Roll);
		// the suspension: the hub up or down from rest along the body's up (Hts::FitWheels), the tyre stays on the road
		const float Travel = GetWheelTravelCm(I);
		WheelPivot[I]->SetRelativeLocation(HubCm[I] + FVector(0.0, 0.0, Travel));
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
		float GroundZ = 0.0f;
		const bool bHit = HtsTrafficGround::Trace(World, WheelWorldPos, this, GroundZ); // near window first, then a wide one
		Ground.push_back(bHit ? GroundZ * 0.01 : Hts::NoValue);
		if (bHit) Worst = FMath::Max(Worst, FMath::Abs(CoreLocationCm.Z - GroundZ));
	}
	// the worst gap this tick between the core's own ground claim and the traced surface (for Hts.Traffic.SpawnSmoke's 5 cm check)
	WorstGroundGapCm_ = Worst;
	Hts::WheelFitParams Params;
	Params.Travel = Rig.TravelM;
	Hts::FitWheels(Hubs, Ground, CoreLocationCm.Z * 0.01, DeltaSeconds, Params, FitState, &Radii);

	OutLocationCm = FVector(CoreLocationCm.X, CoreLocationCm.Y, FitState.Z * 100.0);
	OutExtraRotation = FRotator(FMath::RadiansToDegrees(FitState.Pitch), 0.0, FMath::RadiansToDegrees(FitState.Roll));
}
