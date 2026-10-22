#include "Vehicle/HtsVehicleSim.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "CollisionQueryParams.h"
#include "PhysicsProxy/SingleParticlePhysicsProxy.h"

namespace
{
	constexpr float G = 9.81f;
	constexpr float AirDensity = 1.225f;
	constexpr float RpmToRad = UE_TWO_PI / 60.f;
	constexpr float M2Cm = 100.f;
	constexpr float Cm2M = 0.01f;

	float SmoothStep01(float A, float B, float X)
	{
		const float T = FMath::Clamp((X - A) / FMath::Max(1e-4f, B - A), 0.f, 1.f);
		return T * T * (3.f - 2.f * T);
	}
}

FHtsVehicleSim::FHtsVehicleSim(const UHtsVehicleSpec& Spec)
{
	Axles = Spec.Axles;
	S.bHasEngine = Spec.bHasEngine;
	S.TyreGrip = Spec.TyreGrip; S.LoadSensitivity = Spec.LoadSensitivity; S.SlipB = Spec.SlipB; S.SlipC = Spec.SlipC;
	S.RollingResistance = Spec.RollingResistance; S.DragArea = Spec.DragArea;
	S.PeakTorqueNm = Spec.PeakTorqueNm; S.Horsepower = Spec.Horsepower; S.bTurbo = Spec.bTurbo;
	S.IdleRpm = Spec.IdleRpm; S.PeakTorqueRpm = Spec.PeakTorqueRpm; S.RatedRpm = Spec.RatedRpm; S.RedlineRpm = Spec.RedlineRpm;
	S.IdleTorqueFraction = Spec.IdleTorqueFraction; S.FrictionTorqueFraction = Spec.FrictionTorqueFraction;
	S.RevUpTime = Spec.RevUpTime; S.TurboLag = Spec.TurboLag; S.TurboOffTorque = Spec.TurboOffTorque;
	S.GearRatios = Spec.GearRatios;
	S.ReverseRatio = Spec.ReverseRatio; S.FinalDrive = Spec.FinalDrive; S.DrivetrainEfficiency = Spec.DrivetrainEfficiency;
	S.ShiftTime = Spec.ShiftTime; S.UpshiftRpm = Spec.UpshiftRpm; S.UpshiftRpmLight = Spec.UpshiftRpmLight;
	S.DownshiftRpm = Spec.DownshiftRpm; S.ClutchEngageRpm = Spec.ClutchEngageRpm;
	S.StartGear = Spec.StartGear; S.GovernorKmh = Spec.GovernorKmh;
	S.MaxBrakeDecelG = Spec.MaxBrakeDecelG; S.BrakeApplyTime = Spec.BrakeApplyTime; S.bABS = Spec.bABS;
	S.ParkingBrakeG = Spec.ParkingBrakeG; S.EngineBrakeLevels = Spec.EngineBrakeLevels;
	S.ExhaustBrakeTorqueFraction = Spec.ExhaustBrakeTorqueFraction;
	S.Kingpin = Spec.Kingpin;
	S.SteerWheelbase = Spec.SteerWheelbase();
	for (const FHtsAxle& A : Axles) if (A.bDriven) { S.DriveRadius = A.TyreRadius; break; }

	for (int32 A = 0; A < Axles.Num(); ++A)
	{
		for (int32 Side = 0; Side < 2; ++Side)
		{
			FWheel& W = Wheels.AddDefaulted_GetRef();
			W.Axle = A;
			W.Side = Side == 0 ? -1.f : 1.f;
			W.Compression = Axles[A].Travel * 0.5f;
		}
	}
	Output.Wheels.SetNum(Wheels.Num());
	Gear = S.bHasEngine ? FMath::Clamp(S.StartGear, 1, FMath::Max(1, S.GearRatios.Num())) : 0;
	EngineRpm = S.bHasEngine ? S.IdleRpm : 0.f;
}

void FHtsVehicleSim::SetIgnoredActors(const TArray<const AActor*>& Actors)
{
	FScopeLock L(&Lock);
	Ignored = Actors;
}

void FHtsVehicleSim::SetMassLayout(float MassKg, const FVector& CogLocal)
{
	FScopeLock L(&Lock);
	LayoutMass = FMath::Max(100.f, MassKg);
	LayoutCog = CogLocal;
	bLoadsDirty = true;
}

void FHtsVehicleSim::SetExternalLoad(float Newtons, float XLocal)
{
	FScopeLock L(&Lock);
	ExternalLoadN = FMath::Max(0.f, Newtons);
	ExternalLoadX = XLocal;
	bLoadsDirty = true;
}

void FHtsVehicleSim::PushInput(const FHtsDriverInput& In)
{
	FScopeLock L(&Lock);
	const int32 PendingShift = Input.ShiftRequest;
	const int32 PendingForce = Input.ForceGear;
	Input = In;
	// a request the physics thread has not consumed yet survives the next frame's push
	if (In.ShiftRequest == 0) Input.ShiftRequest = PendingShift;
	if (In.ForceGear == INT32_MIN) Input.ForceGear = PendingForce;
}

FHtsVehicleOutput FHtsVehicleSim::ReadOutput() const
{
	FScopeLock L(&Lock);
	return Output;
}

FVector FHtsVehicleSim::HubRestLocal(int32 Wheel) const
{
	const FWheel& W = Wheels[Wheel];
	const FHtsAxle& A = Axles[W.Axle];
	return FVector(A.X, W.Side * A.HalfTrack, A.TyreRadius);
}

float FHtsVehicleSim::WheelRadius(int32 Wheel) const
{
	return Axles[Wheels[Wheel].Axle].TyreRadius;
}

float FHtsVehicleSim::Ratio(int32 G_) const
{
	if (G_ == 0 || S.GearRatios.Num() == 0) return 0.f;
	if (G_ < 0) return -S.ReverseRatio * S.FinalDrive;
	return S.GearRatios[FMath::Clamp(G_ - 1, 0, S.GearRatios.Num() - 1)] * S.FinalDrive;
}

float FHtsVehicleSim::MaxTorque(float Rpm) const
{
	// rises from idle to the peak, held until rated power caps it, then droops to the redline (Unity TruckController)
	const float PowerW = S.Horsepower * 745.7f;
	float T = 1.f;
	if (Rpm <= S.PeakTorqueRpm)
	{
		const float X = FMath::Clamp((Rpm - S.IdleRpm * 0.8f) / FMath::Max(1.f, S.PeakTorqueRpm - S.IdleRpm * 0.8f), 0.f, 1.f);
		T = FMath::Lerp(S.IdleTorqueFraction, 1.f, X * X * (3.f - 2.f * X));
	}
	float Torque = S.PeakTorqueNm * T;
	Torque = FMath::Min(Torque, PowerW / (FMath::Max(Rpm, 1.f) * RpmToRad));
	if (Rpm > S.RatedRpm) Torque *= FMath::Clamp(1.f - (Rpm - S.RatedRpm) / (S.RedlineRpm - S.RatedRpm + 1.f), 0.f, 1.f);
	return Torque;
}

float FHtsVehicleSim::PullAt(int32 G_, float Rpm) const
{
	return MaxTorque(FMath::Max(Rpm, S.IdleRpm)) * FMath::Abs(Ratio(G_)) * S.DrivetrainEfficiency / S.DriveRadius;
}

void FHtsVehicleSim::ComputeStaticLoads()
{
	// Two support groups and the lever rule: a truck's steer axles vs the rest; a trailer's kingpin vs its axles.
	const float Weight = LayoutMass * G;
	const bool bTrailer = !S.Kingpin.IsNearlyZero();
	float XA = 0.f, XB = 0.f; int32 NA = 0, NB = 0;
	for (const FHtsAxle& A : Axles)
	{
		if (!bTrailer && A.bSteered) { XA += A.X; ++NA; }
		else { XB += A.X; ++NB; }
	}
	if (bTrailer) { XA = S.Kingpin.X; NA = 0; }
	else XA = NA > 0 ? XA / NA : LayoutCog.X + 1.f;
	XB = NB > 0 ? XB / NB : LayoutCog.X - 1.f;
	const float Span = FMath::Max(0.5f, FMath::Abs(XA - XB));
	// load carried by group B (moments about group A), then A gets the rest
	float LoadB = (Weight * (XA - LayoutCog.X) + ExternalLoadN * (XA - ExternalLoadX)) / (XA - XB);
	LoadB = FMath::Clamp(LoadB, 0.05f * Weight, Weight + ExternalLoadN);
	const float LoadA = Weight + ExternalLoadN - LoadB;
	(void)Span;
	for (FWheel& W : Wheels)
	{
		const FHtsAxle& A = Axles[W.Axle];
		const bool bInA = !bTrailer && A.bSteered;
		W.StaticLoad = bInA ? LoadA / FMath::Max(1, NA * 2) : LoadB / FMath::Max(1, NB * 2);
	}
}

void FHtsVehicleSim::BeginShift(int32 To, float SpeedMs)
{
	if (To == Gear) return;
	const int32 From = Gear;
	Gear = To;
	AccelAvg = FMath::Max(AccelAvg, 0.2f);
	ShiftTimer = ((From <= 0 || To <= 0) && FMath::Abs(SpeedMs) < 1.f) ? 0.4f : S.ShiftTime;
	SinceShift = 0.f;
}

void FHtsVehicleSim::AutoShift(float Fuel, float Rpm, bool bEngaged, float ResistN, float MassKg, float SpeedMs, float BrakePedal)
{
	// A first, simple port of the Unity AutoShift: upshift when the next gear can still pull the load at the driver's
	// pedal, downshift on low rpm, never upshift on a slipping clutch, pre-select while braking. The full Unity rule set
	// (lift-off hold, kickdown guards, hairpin retarget) comes over after the proof sprint.
	const int32 NumGears = S.GearRatios.Num();
	if (Gear <= 0 || ShiftTimer > 0.f || SinceShift < 0.7f) return;
	const bool bInterlock = SinceShift < 1.5f;                       // upshifts wait 1.5 s after a shift, a downshift on a lugging engine only 0.7 s (a climb that gets steeper cannot wait)
	const int32 Start = FMath::Clamp(S.StartGear, 1, NumGears);
	const float Resist = FMath::Max(0.f, ResistN);
	if (!bEngaged)
	{
		// clutch slipping: a gear too tall for the speed drops back towards the start gear when the driver pulls
		if (Gear > Start && Fuel > 0.3f) BeginShift(FMath::Max(Start, Gear - 1), SpeedMs);
		return;
	}
	const float UpRpm = FMath::Lerp(S.UpshiftRpmLight, S.UpshiftRpm, FMath::Clamp(FuelSmooth, 0.f, 1.f));
	if (!bInterlock && Gear < NumGears && Rpm > UpRpm && Fuel > 0.05f)
	{
		const float NextRpm = Rpm * Ratio(Gear + 1) / Ratio(Gear);
		const float NextPull = PullAt(Gear + 1, NextRpm) * FMath::Max(FuelSmooth, 0.35f);
		if (NextRpm > S.DownshiftRpm + 120.f && NextPull > 1.25f * Resist + 0.03f * MassKg * G)           // headroom: the road may get steeper in the next gear's first seconds
		{
			BeginShift(Gear + 1, SpeedMs);
			return;
		}
	}
	const bool bLugging = Rpm < S.DownshiftRpm && Gear > 1;
	const bool bBrakeDown = BrakePedal > 0.1f && Rpm < S.DownshiftRpm + 200.f && Gear > Start;
	if (bLugging || bBrakeDown)
	{
		// on a climb skip to the gear whose rpm lands near the torque peak
		int32 To = Gear - 1;
		if (Resist > 0.03f * MassKg * G)
		{
			while (To > 1 && Rpm * Ratio(To) / Ratio(Gear) < S.PeakTorqueRpm * 1.05f) --To;
			while (To < Gear - 1 && Rpm * Ratio(To) / Ratio(Gear) > S.RatedRpm) ++To;
		}
		BeginShift(FMath::Max(1, To), SpeedMs);
	}
}

void FHtsVehicleSim::Step_PT(UWorld* World, float Dt)
{
	if (!Proxy || !World || Dt <= 0.f) return;
	Chaos::FRigidBodyHandle_Internal* H = Proxy->GetPhysicsThreadAPI();
	if (!H || H->ObjectState() != Chaos::EObjectStateType::Dynamic) return;

	FHtsDriverInput In;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HtsWheelTrace), false);
	{
		FScopeLock L(&Lock);
		In = Input;
		Input.ShiftRequest = 0;
		Input.ForceGear = INT32_MIN;
		for (const AActor* A : Ignored) Params.AddIgnoredActor(A);
		if (bLoadsDirty) { ComputeStaticLoads(); bLoadsDirty = false; }
	}

	// ---------------------------------------------------------------- body state, SI
	const FQuat R = FQuat(H->R());
	const FVector Xm = FVector(H->X()) * Cm2M;
	const FVector V = FVector(H->V()) * Cm2M;
	const FVector Wv = FVector(H->W());
	const float Mass = (float)H->M();
	const FVector Com = Xm + R.RotateVector(FVector(H->CenterOfMass()) * Cm2M);
	const FVector Up = R.GetUpVector(), Fwd = R.GetForwardVector(), Right = R.GetRightVector();

	FVector ForceSum = FVector::ZeroVector, TorqueSum = FVector::ZeroVector;
	auto AddForceAt = [&](const FVector& F, const FVector& P)
	{
		ForceSum += F;
		TorqueSum += FVector::CrossProduct(P - Com, F);
	};

	// ---------------------------------------------------------------- suspension: trace, spring, damper, bump stop
	const int32 NW = Wheels.Num();
	TArray<float, TInlineAllocator<16>> SpringN; SpringN.SetNumZeroed(NW);
	int32 Grounded = 0;
	FVector NormalSum = FVector::ZeroVector;
	for (int32 i = 0; i < NW; ++i)
	{
		FWheel& Wh = Wheels[i];
		const FHtsAxle& A = Axles[Wh.Axle];
		const FVector TopLocal(A.X, Wh.Side * A.HalfTrack, A.TyreRadius + A.Travel * 0.5f);
		const FVector Top = Xm + R.RotateVector(TopLocal);
		// the trace starts 0.3 m above the top of travel, so a wheel pushed into the ground still finds it (bump stop)
		constexpr float Lead = 0.3f;
		const float Len = Lead + A.Travel + A.TyreRadius + 0.05f;
		// a tyre does not feel a hole shorter than its contact patch: three traces along the wheel (the patch is about 0.6 m long) and their mean height; a single ray fell into every pothole
		constexpr float Foot = 0.3f;
		float DistSum = 0.f;
		int32 NHit = 0;
		FVector PtSum = FVector::ZeroVector, NrmSum = FVector::ZeroVector;
		for (int32 Kf = -1; Kf <= 1; ++Kf)
		{
			const FVector Off = Fwd * (Foot * Kf);
			FHitResult H3;
			if (World->LineTraceSingleByChannel(H3, (Top + Up * Lead + Off) * M2Cm, (Top + Up * Lead - Up * Len + Off) * M2Cm, ECC_Visibility, Params))
			{
				DistSum += static_cast<float>(H3.Distance) * Cm2M; ++NHit;
				PtSum += FVector(H3.ImpactPoint) * Cm2M; NrmSum += FVector(H3.ImpactNormal);
			}
		}
		const bool bHit = NHit > 0;
		const float HitDist = bHit ? DistSum / NHit : 0.f;
		const float PrevC = Wh.Compression;
		const bool bWasContact = Wh.bContact;
		if (bHit && HitDist - Lead <= A.Travel + A.TyreRadius)
		{
			const float Dist = HitDist - Lead;
			Wh.Compression = A.Travel - (Dist - A.TyreRadius);      // > Travel: on the bump stop
			Wh.bContact = true;
			Wh.Point = PtSum / static_cast<float>(NHit);
			Wh.Normal = NrmSum.GetSafeNormal();
			++Grounded;
			NormalSum += Wh.Normal;
		}
		else
		{
			Wh.Compression = 0.f;
			Wh.bContact = false;
			Wh.bAnchor = false;
			Wh.Load = 0.f;
			continue;
		}

		// spring sized so the static load sits at half travel; dampers by ratio of critical for the corner mass
		const float K = Wh.StaticLoad / FMath::Max(0.01f, A.Travel * 0.5f);
		const float CornerMass = Wh.StaticLoad / G;
		const float Crit = 2.f * FMath::Sqrt(FMath::Max(1.f, K * CornerMass));
		float CVel;
		if (bWasContact) CVel = (Wh.Compression - PrevC) / Dt;
		else
		{
			const FVector PV = V + FVector::CrossProduct(Wv, Wh.Point - Com);
			CVel = -FVector::DotProduct(PV, Up);
		}
		CVel = FMath::Clamp(CVel, -5.f, 5.f);
		const float Zeta = CVel > 0.f ? A.DampingBump : A.DampingRebound;
		float F = K * FMath::Min(Wh.Compression, A.Travel) + Zeta * Crit * CVel;
		if (Wh.Compression > A.Travel) F += 10.f * K * (Wh.Compression - A.Travel) + Crit * FMath::Max(0.f, CVel);
		SpringN[i] = FMath::Max(0.f, F);
	}

	// anti-roll bars: each axle's left/right compression difference
	for (int32 a = 0; a < Axles.Num(); ++a)
	{
		const int32 L = a * 2, Rr = a * 2 + 1;
		if (!Wheels[L].bContact || !Wheels[Rr].bContact) continue;
		const float K = Wheels[L].StaticLoad / FMath::Max(0.01f, Axles[a].Travel * 0.5f);
		const float D = Axles[a].AntiRoll * K * (Wheels[L].Compression - Wheels[Rr].Compression);
		SpringN[L] = FMath::Max(0.f, SpringN[L] + D);
		SpringN[Rr] = FMath::Max(0.f, SpringN[Rr] - D);
	}

	const FVector GroundUp = Grounded > 0 ? NormalSum.GetSafeNormal() : Up;
	const FVector Along = FVector::VectorPlaneProject(Fwd, GroundUp).GetSafeNormal();
	const float Speed = FVector::DotProduct(V, Along);
	const float Horiz = FVector2D(Along.X, Along.Y).Size();
	const float GradePct = Horiz > 0.01f ? Along.Z / Horiz * 100.f : 0.f;
	float LoadSum = 0.f;
	for (int32 i = 0; i < NW; ++i) { Wheels[i].Load = SpringN[i]; LoadSum += SpringN[i]; }

	// ---------------------------------------------------------------- drivetrain (Unity TruckController, simplified)
	float DriveN = 0.f;
	float Fuel = 0.f;
	bool bEngineBrake = false;
	float Accel = FMath::Clamp(In.Throttle, 0.f, 1.f);
	float BrakePedal = FMath::Clamp(In.Brake, 0.f, 1.f);
	const int32 NumGears = S.GearRatios.Num();
	if (S.bHasEngine && NumGears > 0)
	{
		if (In.ForceGear != INT32_MIN) { Gear = FMath::Clamp(In.ForceGear, -1, NumGears); ShiftTimer = 0.f; SinceShift = 10.f; }
		if (In.ShiftRequest > 0 && ShiftTimer <= 0.f)
		{
			if (Gear < 0) { if (FMath::Abs(Speed) < 1.f) BeginShift(0, Speed); }
			else if (Gear < NumGears) BeginShift(Gear + 1, Speed);
		}
		else if (In.ShiftRequest < 0 && ShiftTimer <= 0.f)
		{
			if (Gear > 0) BeginShift(Gear - 1, Speed);
			else if (Gear == 0 && FMath::Abs(Speed) < 1.f) BeginShift(-1, Speed);
		}

		// automatic: holding the brake at a stop selects reverse and the pedals swap (S drives back)
		if (In.bAutomatic)
		{
			const bool bStopped = FMath::Abs(Speed) < 0.4f;
			const int32 Start = FMath::Clamp(S.StartGear, 1, NumGears);
			if (Gear > 0)
			{
				StopTimer = (bStopped && BrakePedal > 0.5f && Accel < 0.05f) ? StopTimer + Dt : 0.f;
				if (StopTimer > 0.4f) { BeginShift(-1, Speed); StopTimer = 0.f; }
			}
			else if (Gear < 0)
			{
				StopTimer = (bStopped && Accel > 0.5f && BrakePedal < 0.05f) ? StopTimer + Dt : 0.f;
				if (StopTimer > 0.15f) { BeginShift(Start, Speed); StopTimer = 0.f; }
				Swap(Accel, BrakePedal);
			}
			else if (Accel > 0.5f) BeginShift(Start, Speed);
		}

		if (ShiftTimer > 0.f) ShiftTimer -= Dt;
		SinceShift += Dt;
		const bool bShifting = ShiftTimer > 0.f;
		const float Kmh = FMath::Abs(Speed) * 3.6f;
		const float Limit = Gear < 0 ? 12.f : S.GovernorKmh;
		Fuel = Accel * FMath::Clamp((Limit + 1.5f - Kmh) / 2.5f, 0.f, 1.f);
		if (EngineRpm > S.RedlineRpm || bShifting) Fuel = 0.f;
		if (Gear < 0 && EngineRpm > S.RedlineRpm + 50.f) BrakePedal = FMath::Max(BrakePedal, FMath::Clamp((EngineRpm - S.RedlineRpm - 50.f) / 400.f, 0.f, 1.f));

		const float Rat = Ratio(Gear);
		const float WheelRpm = Speed / (UE_TWO_PI * S.DriveRadius) * 60.f;
		const float DrivenRpm = WheelRpm * Rat;
		const bool bInGear = Gear != 0 && !bShifting;
		const bool bSlipping = bInGear && DrivenRpm < S.ClutchEngageRpm;
		const bool bEngaged = bInGear && !bSlipping;

		const float BoostTarget = FMath::Clamp(Fuel * 1.2f, 0.f, 1.f) * FMath::Clamp((EngineRpm - S.IdleRpm) / 500.f, 0.f, 1.f);
		TurboBoost = S.bTurbo ? FMath::FInterpConstantTo(TurboBoost, BoostTarget, Dt, 1.f / FMath::Max(0.05f, S.TurboLag)) : 1.f;
		const float MaxT = MaxTorque(EngineRpm) * (S.bTurbo ? FMath::Lerp(S.TurboOffTorque, 1.f, TurboBoost) : 1.f);
		const float Combustion = MaxT * Fuel;
		const float RpmNorm = FMath::Clamp((EngineRpm - S.IdleRpm) / (S.RedlineRpm - S.IdleRpm), 0.f, 1.f);
		const float Friction = S.PeakTorqueNm * S.FrictionTorqueFraction * (0.25f + 0.75f * RpmNorm) * (1.f - Fuel);
		const int32 EBLevel = (In.bAutoEngineBrake && BrakePedal > 0.1f) ? S.EngineBrakeLevels : FMath::Clamp(In.EngineBrakeLevel, 0, S.EngineBrakeLevels);
		bEngineBrake = EBLevel > 0 && bEngaged && Fuel < 0.05f && EngineRpm > S.IdleRpm + 150.f;
		const float Exhaust = bEngineBrake ? S.PeakTorqueNm * S.ExhaustBrakeTorqueFraction * EBLevel / FMath::Max(1, S.EngineBrakeLevels) * FMath::Clamp(EngineRpm / S.RatedRpm, 0.f, 1.f) : 0.f;

		float Crank = 0.f;
		if (bEngaged)
		{
			EngineRpm = FMath::Max(DrivenRpm, S.IdleRpm * 0.9f);
			Crank = Combustion - Friction - Exhaust;
		}
		else
		{
			const float Target = bSlipping ? FMath::Lerp(S.IdleRpm, S.ClutchEngageRpm + 250.f, Fuel)
				: (bShifting && Gear != 0) ? FMath::Clamp(DrivenRpm, S.IdleRpm, S.RedlineRpm)
				: FMath::Lerp(S.IdleRpm, S.RedlineRpm * 0.95f, Fuel);
			const float Rate = (S.RedlineRpm - S.IdleRpm) / FMath::Max(0.1f, S.RevUpTime);
			EngineRpm = FMath::FInterpConstantTo(EngineRpm, Target, Dt, Rate * (Target > EngineRpm ? 1.f : 0.7f));
			Crank = bSlipping ? Combustion : 0.f;
		}
		DriveN = bInGear ? Crank * Rat * S.DrivetrainEfficiency / S.DriveRadius : 0.f;

		// shift decisions see the driver's intent, filtered (Unity: 0.6 s pedal, 0.5 s resistance)
		const float GravityAlong = FVector::DotProduct(FVector(0, 0, -G), Along) * Mass;
		const float RollingN = S.RollingResistance * LoadSum;
		const float AeroN = 0.5f * AirDensity * S.DragArea * Speed * Speed;
		FuelSmooth = FMath::Lerp(FuelSmooth, Accel, FMath::Clamp(Dt / 0.6f, 0.f, 1.f));
		ResistSmooth = FMath::Lerp(ResistSmooth, RollingN + AeroN - GravityAlong, FMath::Clamp(Dt / 0.5f, 0.f, 1.f));
		if (In.bAutomatic && Gear > 0 && !bShifting) AutoShift(Accel, bEngaged ? DrivenRpm : 0.f, bEngaged, ResistSmooth, Mass, Speed, BrakePedal);
	}

	// ---------------------------------------------------------------- brakes: air lag, load-shared service, parking
	const float ApplyRate = 1.f / FMath::Max(0.02f, S.BrakeApplyTime);
	BrakeApplied = FMath::FInterpConstantTo(BrakeApplied, BrakePedal, Dt, BrakePedal > BrakeApplied ? ApplyRate : ApplyRate * 1.6f);
	const float ServiceTotal = BrakeApplied * S.MaxBrakeDecelG * G * Mass;
	const float ParkingTotal = In.bParkingBrake ? S.ParkingBrakeG * G * Mass : 0.f;
	float ParkLoad = 0.f; int32 NDrivenGrounded = 0;
	for (int32 i = 0; i < NW; ++i)
	{
		if (!Wheels[i].bContact) continue;
		if (Axles[Wheels[i].Axle].bParkingBrake) ParkLoad += Wheels[i].Load;
		if (Axles[Wheels[i].Axle].bDriven) ++NDrivenGrounded;
	}

	// ---------------------------------------------------------------- tyres
	const float SteerIn = FMath::Clamp(In.Steer, -1.f, 1.f);
	float BrakeOut = 0.f;
	bool bAnySpin = false, bAnyLock = false;
	const float PeakSlip = FMath::Atan(FMath::Tan(UE_PI / (2.f * FMath::Max(1.05f, S.SlipC)))) / FMath::Max(0.1f, S.SlipB);
	(void)PeakSlip;
	// the drive torque goes where the grip is (a locked differential, as the off-road trucks have it): shared by grip, not equally, so that a lightly loaded wheel on a cross slope does not throw away
	// its share (the KrAZ stopped on a 30 % climb with 7 degrees of roll: 4 equal shares, two of them on wheels with 1-8 kN on them, the force of the other two was not enough)
	float GripSumDriven = 0.f;
	for (int32 i = 0; i < NW; ++i)
	{
		const FWheel& Wd = Wheels[i];
		if (!Wd.bContact || !Axles[Wd.Axle].bDriven) continue;
		const float N0d = FMath::Max(1.f, Wd.StaticLoad);
		GripSumDriven += S.TyreGrip * FMath::Clamp(1.f - S.LoadSensitivity * (Wd.Load / N0d - 1.f), 0.5f, 1.3f) * Wd.Load;
	}
	for (int32 i = 0; i < NW; ++i)
	{
		FWheel& Wh = Wheels[i];
		const FHtsAxle& A = Axles[Wh.Axle];

		// steering with Ackermann: the inner wheel turns more
		Wh.SteerRad = 0.f;
		if (A.bSteered && FMath::Abs(SteerIn) > 1e-3f)
		{
			const float Delta = FMath::DegreesToRadians(A.MaxSteerDeg) * SteerIn;
			const float Rt = S.SteerWheelbase / FMath::Tan(FMath::Abs(Delta));
			const bool bInner = (Delta > 0.f) == (Wh.Side > 0.f);
			Wh.SteerRad = FMath::Sign(Delta) * FMath::Atan(S.SteerWheelbase / FMath::Max(0.5f, Rt + (bInner ? -A.HalfTrack : A.HalfTrack)));
		}

		const float Radius = A.TyreRadius;
		if (!Wh.bContact)
		{
			Wh.bLocked = false; Wh.bSpinning = false; Wh.SlipAngle = 0.f;
			Wh.SpinAngle += FVector::DotProduct(V, Fwd) / Radius * Dt;
			continue;
		}

		const FVector N = Wh.Normal;
		const FVector HeadBody = Fwd * FMath::Cos(Wh.SteerRad) + Right * FMath::Sin(Wh.SteerRad);
		const FVector F = FVector::VectorPlaneProject(HeadBody, N).GetSafeNormal();
		const FVector Rt = FVector::CrossProduct(N, F);
		const FVector PV = V + FVector::CrossProduct(Wv, Wh.Point - Com);
		const float VLong = FVector::DotProduct(PV, F);
		const float VLat = FVector::DotProduct(PV, Rt);
		const float Load = Wh.Load;
		const float N0 = FMath::Max(1.f, Wh.StaticLoad);
		const float Mu = S.TyreGrip * FMath::Clamp(1.f - S.LoadSensitivity * (Load / N0 - 1.f), 0.5f, 1.3f);
		const float MuN = Mu * Load;
		const float WheelMass = FMath::Max(50.f, Wh.StaticLoad / G);

		// longitudinal demands
		float DriveF = 0.f;
		if (A.bDriven && NDrivenGrounded > 0) DriveF = GripSumDriven > 1.f ? DriveN * MuN / GripSumDriven : DriveN / NDrivenGrounded;
		float BrakeCap = LoadSum > 0.f ? ServiceTotal * Load / LoadSum : 0.f;
		if (A.bParkingBrake && ParkLoad > 0.f) BrakeCap += ParkingTotal * Load / ParkLoad;
		const float RollF = S.RollingResistance * Load;
		bool bLocked = false;
		if (S.bABS) BrakeCap = FMath::Min(BrakeCap, 0.95f * MuN);
		else if (BrakeCap > 0.95f * MuN && FMath::Abs(VLong) > 1.f) bLocked = true;

		// side force: slip curve at speed
		const float Alpha = FMath::Atan2(VLat, FMath::Max(FMath::Abs(VLong), 1.f));
		Wh.SlipAngle = Alpha;
		float LatSlip = -MuN * FMath::Sin(S.SlipC * FMath::Atan(S.SlipB * Alpha));
		if (bLocked) LatSlip *= 0.25f;

		float LongMove;
		if (bLocked) LongMove = -FMath::Sign(VLong) * 0.75f * MuN;
		else
		{
			const float Hold = BrakeCap + RollF;
			LongMove = DriveF - FMath::Sign(VLong) * FMath::Min(Hold, WheelMass * FMath::Abs(VLong) / Dt);
		}

		// low speed: the contact patch sticks (spring + damper to an anchor), so a parked truck neither creeps nor
		// shimmers; blended out between 0.5 and 1.5 m/s
		const float Blend = SmoothStep01(0.5f, 1.5f, FMath::Abs(VLong));
		float LatF = LatSlip, LongF = LongMove;
		if (Blend < 1.f)
		{
			if (!Wh.bAnchor) { Wh.Anchor = Wh.Point; Wh.bAnchor = true; }
			FVector D = FVector::VectorPlaneProject(Wh.Point - Wh.Anchor, N);
			float DLong = FVector::DotProduct(D, F), DLat = FVector::DotProduct(D, Rt);
			const float KAnchor = FMath::Max(1000.f, Load) / 0.02f;       // 2 cm of give at 1 g
			const float CAnchor = 2.f * FMath::Sqrt(KAnchor * WheelMass);
			const float HoldCap = FMath::Min(BrakeCap + 0.3f * RollF, MuN);
			if (HoldCap <= 1.f) DLong = 0.f;                               // free-rolling wheel: no longitudinal anchor
			float AL = -KAnchor * DLat - CAnchor * VLat;
			float AO = HoldCap > 1.f ? (-KAnchor * DLong - CAnchor * VLong) : 0.f;
			if (FMath::Abs(AL) > MuN) { AL = FMath::Sign(AL) * MuN; DLat = -(AL + CAnchor * VLat) / KAnchor; }
			if (FMath::Abs(AO) > HoldCap) { AO = FMath::Sign(AO) * HoldCap; DLong = -(AO + CAnchor * VLong) / KAnchor; }
			Wh.Anchor = Wh.Point - F * DLong - Rt * DLat;
			LatF = FMath::Lerp(AL, LatSlip, Blend);
			const float LongStick = DriveF + AO - (HoldCap > 1.f ? 0.f : FMath::Sign(VLong) * FMath::Min(RollF, WheelMass * FMath::Abs(VLong) / Dt));
			LongF = FMath::Lerp(LongStick, LongMove, Blend);
		}
		else Wh.bAnchor = false;

		// friction circle; a drive force over the grip spins the wheel
		const float Tot = FMath::Sqrt(LongF * LongF + LatF * LatF);
		bool bSpin = false;
		if (Tot > MuN && Tot > 1.f)
		{
			bSpin = FMath::Abs(DriveF) > 0.5f * MuN && FMath::Abs(LongF) > 0.5f * Tot && !bLocked;
			const float Sc = MuN / Tot;
			LongF *= Sc; LatF *= Sc;
		}
		Wh.bLocked = bLocked; Wh.bSpinning = bSpin;
		bAnySpin |= bSpin; bAnyLock |= bLocked;
		BrakeOut += FMath::Min(BrakeCap, FMath::Abs(LongF - DriveF));

		const FVector Total = Up * Wh.Load + F * LongF + Rt * LatF;
		AddForceAt(Total, Wh.Point);

		// wheel spin for the visuals
		float Omega = VLong / Radius;
		if (bLocked) Omega = 0.f;
		else if (bSpin && S.bHasEngine && Gear != 0) Omega = FMath::Sign(DriveF) * FMath::Max(FMath::Abs(Omega), EngineRpm * RpmToRad / FMath::Max(0.1f, FMath::Abs(Ratio(Gear))));
		Wh.SpinAngle = FMath::Fmod(Wh.SpinAngle + Omega * Dt, 1000.f * UE_TWO_PI);
	}

	// aerodynamic drag at the centre of mass
	if (S.DragArea > 0.f)
	{
		const float Vs = V.Size();
		if (Vs > 0.1f) ForceSum += -0.5f * AirDensity * S.DragArea * Vs * V;
	}

	H->AddForce(Chaos::FVec3(ForceSum * M2Cm), false);
	H->AddTorque(Chaos::FVec3(TorqueSum * M2Cm * M2Cm), false);

	// ---------------------------------------------------------------- output
	SimTime += Dt;
	++Steps;
	const FVector AccelW = (V - LastVel) / Dt;
	LastVel = V;
	{
		FScopeLock L(&Lock);
		Output.Wheels.SetNum(NW);
		for (int32 i = 0; i < NW; ++i)
		{
			const FWheel& Wh = Wheels[i];
			FHtsWheelOutput& O = Output.Wheels[i];
			O.bContact = Wh.bContact; O.Compression = Wh.Compression; O.SteerRad = Wh.SteerRad; O.SpinAngle = Wh.SpinAngle;
			O.Load = Wh.Load; O.SlipAngle = Wh.SlipAngle; O.bLocked = Wh.bLocked; O.bSpinning = Wh.bSpinning;
		}
		Output.SpeedMs = Speed;
		Output.EngineRpm = EngineRpm;
		Output.Gear = Gear;
		Output.bShifting = ShiftTimer > 0.f;
		Output.DriveN = DriveN;
		Output.BrakeN = BrakeOut;
		Output.ResistN = ResistSmooth;
		Output.GradePct = GradePct;
		Output.BrakeApplied = BrakeApplied;
		Output.bWheelspin = bAnySpin;
		Output.bLocked = bAnyLock;
		Output.bEngineBrake = bEngineBrake;
		Output.GroundedWheels = Grounded;
		Output.MassKg = Mass;
		Output.SimTime = SimTime;
		Output.LastDt = Dt;
		Output.Steps = Steps;
		Output.AngVelLocal = R.UnrotateVector(Wv);
		Output.AccelLocal = R.UnrotateVector(AccelW);
	}
}
