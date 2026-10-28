#include "Vehicle/HtsExhaustSmoke.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemInstance.h"
#include "NiagaraSystemInstanceController.h"
#include "NiagaraEmitterInstance.h"
#include "Vehicle/HtsVehicleSim.h"
#include "Vehicle/HtsVehicleSpec.h"
#include "World/HtsWorldStateSubsystem.h"

namespace
{
	/** The Niagara system the flipbooks and the parameters are built into (Docs/DRIVING.md "Exhaust smoke": built once by the editor, never in a shipping path that needs the editor). */
	const TCHAR* const SystemPath = TEXT("/Game/HimalayanTruckSim/Effects/NS_HTS_ExhaustSmoke.NS_HTS_ExhaustSmoke");
}

UHtsExhaustSmoke::UHtsExhaustSmoke()
{
	PrimaryComponentTick.bCanEverTick = false;       // the pawn calls Update: one place where the order of the frame is known
}

UHtsExhaustSmoke::~UHtsExhaustSmoke() = default;

void UHtsExhaustSmoke::Setup(FName InVehicleId, const UHtsVehicleSpec& Spec, USceneComponent* AttachTo, const FVector& OriginInAttachCm)
{
	VehicleId = InVehicleId;
	Pipe = HtsSmoke::SmokeOfVehicle(TCHAR_TO_UTF8(*InVehicleId.ToString()));
	EngineSpec = HtsSmoke::EngineSpec();
	EngineSpec.SmokeClass = Pipe.SmokeClass;
	EngineSpec.bTurbo = Spec.bTurbo;
	EngineSpec.IdleRpm = Spec.IdleRpm; EngineSpec.PeakTorqueRpm = Spec.PeakTorqueRpm; EngineSpec.RatedRpm = Spec.RatedRpm; EngineSpec.RedlineRpm = Spec.RedlineRpm;
	EngineSpec.PeakTorqueNm = Spec.PeakTorqueNm;
	EngineSpec.TurboOffTorque = Spec.TurboOffTorque; EngineSpec.TurboLag = Spec.TurboLag;       // the altitude derate (1000 m, 7 % per km) is the core's own default: the spec asset does not carry it
	EngineSpec.PipeDiameterM = Pipe.DiameterM > 0.0 ? Pipe.DiameterM : 0.127;
	Core = MakeUnique<HtsSmoke::Smoke>(EngineSpec);
	Air = HtsSmoke::Ambient();
	Core->Reset(Air);
	double Dir[3];
	HtsSmoke::PipeDirection(Pipe.Where, Dir);
	PipeLocalDir = FVector(Dir[0], Dir[1], Dir[2]);

	bool bMirror = false;                                 // debug drive argument "smoke_mirror": the pipe on the other side of the truck (to see the plume from the roadside camera)
#if !UE_BUILD_SHIPPING
	{
		// the recorded drive: "smoke_script": [[seconds, rpm, pedal, boost (-1 estimated), exhaust brake 0 / 1], ...] holds the engine state that drives the smoke at those times (rpm 0 lets go)
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectDir() / TEXT("Data/Generated/ue_drive_args.json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid())
		{
			bool bStats = false;
			if (Root->TryGetBoolField(TEXT("smoke_stats"), bStats)) bStatsLog = bStats;
			Root->TryGetBoolField(TEXT("smoke_mirror"), bMirror);
			if (bMirror) PipeLocalDir.Y = -PipeLocalDir.Y;
			const TSharedPtr<FJsonObject>* Tune = nullptr;
			if (Root->TryGetObjectField(TEXT("smoke_tune"), Tune) && Tune)
			{
				double V = 0.0;
				if ((*Tune)->TryGetNumberField(TEXT("puff"), V)) TunePuff = static_cast<float>(V);
				if ((*Tune)->TryGetNumberField(TEXT("tau"), V)) TuneTau = static_cast<float>(V);
				if ((*Tune)->TryGetNumberField(TEXT("rate"), V)) TuneRate = static_cast<float>(V);
				if ((*Tune)->TryGetNumberField(TEXT("wind"), V)) TuneWind = static_cast<float>(V);
				if ((*Tune)->TryGetNumberField(TEXT("exit"), V)) TuneExitMs = static_cast<float>(V);
				const TArray<TSharedPtr<FJsonValue>>* St = nullptr;
				if ((*Tune)->TryGetArrayField(TEXT("stack"), St) && St->Num() >= 3) TuneStackM = FVector((*St)[0]->AsNumber(), (*St)[1]->AsNumber(), (*St)[2]->AsNumber());
			}
			const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
			if (Root->TryGetArrayField(TEXT("smoke_script"), Rows))
			{
				for (const TSharedPtr<FJsonValue>& R : *Rows)
				{
					const TArray<TSharedPtr<FJsonValue>>& A = R->AsArray();
					if (A.Num() >= 4) HeldScript.Add({ static_cast<float>(A[0]->AsNumber()), static_cast<float>(A[1]->AsNumber()), static_cast<float>(A[2]->AsNumber()), static_cast<float>(A[3]->AsNumber()), A.Num() > 4 && A[4]->AsNumber() > 0.5 });
				}
				HeldScript.StableSort([](const FSmokeRow& A, const FSmokeRow& B) { return A.T < B.T; });
				UE_LOG(LogTemp, Log, TEXT("HtsExhaustSmoke: smoke_script with %d rows"), HeldScript.Num());
			}
		}
	}
#endif

	if (Pipe.Where == HtsSmoke::Layout::None || !AttachTo || !GetOwner()) return;

	UNiagaraSystem* System = LoadObject<UNiagaraSystem>(nullptr, SystemPath);
	if (!System)
	{
		if (!bMissingLogged) { bMissingLogged = true; UE_LOG(LogTemp, Warning, TEXT("HtsExhaustSmoke: %s is not in the project: no smoke is drawn (the core still runs; build the system: Docs/DRIVING.md \"Exhaust smoke\")"), SystemPath); }
		return;
	}
	double P[3];
	const double Size[3] = { 9.0, 2.5, 3.0 };                // the pipe of a player truck is in the table (bHasPos); the size only serves the traffic's default
	HtsSmoke::PipePosition(Pipe, Size[0], Size[1], Size[2], P);
	if (!TuneStackM.IsZero()) { P[0] = TuneStackM.X; P[1] = TuneStackM.Y; P[2] = TuneStackM.Z; }
	if (Pipe.bDrawPipe)
	{
		// a plain steel stack from the frame up to the outlet: the smoke must start at something (QA 2026-10-28: "it looked like it was coming from the air")
		// our own stack (Tools/blender/make_exhaust_stack.py: 12.5 cm x 270 cm, pivot in the middle, Z up: the cylinder's pivot and axis) once it is imported; until then the engine's cylinder
		UStaticMesh* Own = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/HimalayanTruckSim/Vehicles/Parts/SM_HTS_ExhaustStack.SM_HTS_ExhaustStack"));
		if (Own)
		{
			const FVector Ext = Own->GetBounds().BoxExtent * 2.0;            // cm; the FBX unit of the first import was wrong (100 times too big): never draw a stack that is not the size it was made with
			if (!HtsSmoke::StackMeshFits(Ext.X, Ext.Y, Ext.Z))
			{
				UE_LOG(LogTemp, Warning, TEXT("HtsExhaustSmoke: SM_HTS_ExhaustStack bounds %.1f x %.1f x %.1f cm are not 37 x 18 x 270: the engine cylinder is drawn instead"), Ext.X, Ext.Y, Ext.Z);
				Own = nullptr;
			}
		}
		UStaticMesh* Cyl = Own ? Own :LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (Cyl)
		{
			const double BaseZ = 0.9, TopZ = P[2], Len = FMath::Max(0.3, TopZ - BaseZ), Dia = FMath::Max(0.08, Pipe.DiameterM * 1.25);
			StackMesh = NewObject<UStaticMeshComponent>(GetOwner(), TEXT("ExhaustStack"));
			StackMesh->SetStaticMesh(Cyl);
			StackMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			StackMesh->SetCastShadow(true);
			StackMesh->SetupAttachment(AttachTo);
			StackMesh->SetRelativeLocation(OriginInAttachCm + FVector(P[0], bMirror ? -P[1] : P[1], BaseZ + 0.5 * Len) * 100.0);
			StackMesh->SetRelativeScale3D(Own ? FVector(Dia / 0.125, Dia / 0.125, Len / 2.7) : FVector(Dia, Dia, Len));     // the engine's cylinder is 1 m across and 1 m long; ours 0.125 m x 2.7 m (the Tahr's stack: scale 1)
			if (Base) { UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, StackMesh); M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.05f, 0.05f, 0.055f)); StackMesh->SetMaterial(0, M); }
			StackMesh->RegisterComponent();
		}
	}
	Fx = NewObject<UNiagaraComponent>(GetOwner(), TEXT("ExhaustSmokeFx"));
	Fx->SetAsset(System);
	Fx->SetAutoActivate(false);
	Fx->SetCastShadow(false);
	Fx->SetupAttachment(AttachTo);
	Fx->SetRelativeLocation(OriginInAttachCm + FVector(P[0], bMirror ? -P[1] : P[1], P[2]) * 100.0);
	Fx->RegisterComponent();
	Fx->Activate(true);
	UE_LOG(LogTemp, Log, TEXT("HtsExhaustSmoke: %s class %d (%s), %s pipe at (%.2f, %.2f, %.2f) m, %.0f mm"), *VehicleId.ToString(), Pipe.SmokeClass, UTF8_TO_TCHAR(HtsSmoke::ClassOf(Pipe.SmokeClass).Name),
		Pipe.Where == HtsSmoke::Layout::Stack ? TEXT("stack") : Pipe.Where == HtsSmoke::Layout::SideBack ? TEXT("side") : TEXT("rear"), P[0], P[1], P[2], Pipe.DiameterM * 1000.0);
}

void UHtsExhaustSmoke::SetEngineTemperature(float CoolantC)
{
	if (Core) Core->Reset(Air, CoolantC);
}

void UHtsExhaustSmoke::PullAir(float Dt)
{
#if !UE_BUILD_SHIPPING
	if (bAmbientForced) return;
#endif
	AirPullT -= Dt;
	if (AirPullT > 0.f || !GetOwner() || !GetWorld()) return;
	AirPullT = 0.25f;
	if (const UHtsWorldStateSubsystem* Env = GetWorld()->GetSubsystem<UHtsWorldStateSubsystem>())
	{
		const HtsEnv::Sample S = Env->SampleAt(GetOwner()->GetActorLocation());
		Air.TempC = S.TempC; Air.Humidity01 = S.Humidity;
		NightScale = static_cast<float>(HtsSmoke::NightTintScale(S.Darkness01));
		WindX = static_cast<float>(S.WindX); WindY = static_cast<float>(S.WindY); WindZ = static_cast<float>(S.WindZ);
	}
}

void UHtsExhaustSmoke::Update(const FHtsVehicleOutput& O, float Pedal, bool bIgnition, bool bStarter, float AltitudeM, float Dt)
{
	if (!Core || !(Dt > 0.f)) return;
#if !UE_BUILD_SHIPPING
	const double T0 = FPlatformTime::Seconds();
#endif
	PullAir(Dt);
	Air.AltitudeM = AltitudeM;
#if !UE_BUILD_SHIPPING
	if (HeldScript.Num() > 0)
	{
		HeldT += Dt;
		while (HeldIdx < HeldScript.Num() && HeldScript[HeldIdx].T <= HeldT) { const FSmokeRow& R = HeldScript[HeldIdx++]; DebugHold(R.Rpm, R.Pedal, R.Boost, R.bBrake); }
	}
#endif
	HtsSmoke::In I;
	I.Dt = Dt;
	I.bEngineRunning = bIgnition && !bStarter;
	I.bCranking = bStarter;
	I.Rpm = O.EngineRpm;
	I.Pedal = Pedal * O.TractionControl;
	I.bShifting = O.bShifting;
	I.bEngineBrake = O.bEngineBrake;
	I.SpeedMs = O.SpeedMs;
	I.Boost = -1.0;                                  // until VehicleOut carries the core's boost the smoke core runs the same law (HtsSmoke.h)
#if !UE_BUILD_SHIPPING
	if (bHold) { I.Rpm = HoldRpm; I.Pedal = HoldPedal; I.Boost = HoldBoost; I.bEngineRunning = true; I.bShifting = false; I.bEngineBrake = bHoldBrake; }
#endif
	Out = Core->Step(I, Air);
#if !UE_BUILD_SHIPPING
	if (bStatsLog) { StatsT += Dt; if (StatsT >= 3.f) { StatsT = 0.f; LogStats(); } }
#endif
	PushToNiagara(Dt);
#if !UE_BUILD_SHIPPING
	LastUpdateMs += (static_cast<float>((FPlatformTime::Seconds() - T0) * 1000.0) - LastUpdateMs) * 0.05f;
#endif
}

void UHtsExhaustSmoke::PushToNiagara(float Dt)
{
	if (!Fx) return;
	const AActor* Owner = GetOwner();
	// an invisible smoke costs nothing: the system is switched off after 4 s without any and back on at once
	if (Out.bEmitting) IdleOffT = 0.f; else IdleOffT += Dt;
	if (IdleOffT > 4.f) { if (Fx->IsActive()) Fx->Deactivate(); return; }
	if (!Fx->IsActive()) Fx->Activate(false);

	const FQuat Q = Owner ? Owner->GetActorQuat() : FQuat::Identity;
	const FVector Dir = Q.RotateVector(PipeLocalDir).GetSafeNormal();
	const FVector Vel = Owner ? Owner->GetVelocity() : FVector::ZeroVector;           // cm/s
	// the size of a puff follows the pipe and the flow (a bigger engine at full load blows a bigger puff); the air beside a moving body goes with it, so the puffs are pulled along (Wind Force of the system)
	const float PuffScale = static_cast<float>(HtsSmoke::PuffScale(EngineSpec.PipeDiameterM, Out.ExhaustKgS)) * TunePuff;
	const FVector AirCmS(WindX * 100.0, WindY * 100.0, WindZ * 100.0 * TuneWind);
	const FVector WakeWind = AirCmS + Vel * static_cast<float>(HtsSmoke::WakeCarry(Vel.Size() / 100.0));
	Fx->SetVariableFloat(FName("User.SpawnRate"), static_cast<float>(Out.SpawnRate) * TuneRate);
	Fx->SetVariableFloat(FName("User.Tau0"), static_cast<float>(HtsSmoke::VisibleTau0(HtsSmoke::VisibleK(Out), EngineSpec.PipeDiameterM)) * HtsSmokeFx::TauGain * TuneTau);      // optical depth through the pipe's width: the opacity of the puff at birth is 1 - exp(-Tau0)
	Fx->SetVariableLinearColor(FName("User.Tint"), FLinearColor(static_cast<float>(Out.Tint[0]) * NightScale, static_cast<float>(Out.Tint[1]) * NightScale, static_cast<float>(Out.Tint[2]) * NightScale, 1.f));
	Fx->SetVariableVec3(FName("User.ExitDir"), Dir);
	Fx->SetVariableFloat(FName("User.ExitSpeed"), static_cast<float>(FMath::Min(Out.ExitSpeedMs, static_cast<double>(TuneExitMs)) * 100.0) * HtsSmokeFx::VelocityScale);            // cm/s
	Fx->SetVariableFloat(FName("User.Buoyancy"), static_cast<float>(Out.BuoyancyAccel * 100.0));          // cm/s2
	Fx->SetVariableVec3(FName("User.Wind"), WakeWind);
	Fx->SetVariableVec3(FName("User.VehicleVelocity"), Vel * HtsSmokeFx::VelocityScale);
	Fx->SetVariableFloat(FName("User.PuffScale"), PuffScale);
}

#if !UE_BUILD_SHIPPING
void UHtsExhaustSmoke::DebugHold(float Rpm, float Pedal, float Boost, bool bBrake)
{
	bHold = Rpm > 0.f;
	HoldRpm = Rpm; HoldPedal = FMath::Clamp(Pedal, 0.f, 1.f); HoldBoost = Boost; bHoldBrake = bBrake;
}

void UHtsExhaustSmoke::DebugAmbient(float TempC, float Humidity, float AltitudeM)
{
	bAmbientForced = FMath::IsFinite(TempC);
	if (bAmbientForced) { Air.TempC = TempC; Air.Humidity01 = Humidity; Air.AltitudeM = AltitudeM; }
}

void UHtsExhaustSmoke::DebugClass(int32 SmokeClass)
{
	EngineSpec.SmokeClass = SmokeClass;
	const float Cool = Out.CoolantC;
	Core = MakeUnique<HtsSmoke::Smoke>(EngineSpec);
	Core->Reset(Air, Cool);
}

void UHtsExhaustSmoke::DebugWarm(bool bWarm)
{
	if (Core) Core->Reset(Air, bWarm ? 85.0 : -1.0);
}

void UHtsExhaustSmoke::LogStats() const
{
	UE_LOG(LogTemp, Log, TEXT("hts.smoke.stats: %s class %d | k soot %.2f white %.2f blue %.2f vapour %.2f start %.2f total %.2f (opacity %.3f, shade %.1f) lambda %.2f boost %.2f | rate %.0f/s exit %.1f m/s %.0f C buoy %.1f m/s2 flow %.3f kg/s | coolant %.0f C | effect %s %s | %.4f ms a frame | air %.0f C %.0f %% %.0f m"),
		*VehicleId.ToString(), EngineSpec.SmokeClass, Out.KSoot, Out.KWhite, Out.KBlue, Out.KVapour, Out.KStart, Out.KTotal, Out.Opacity0, Out.Ringelmann, Out.Lambda, Out.Boost, Out.SpawnRate, Out.ExitSpeedMs, Out.ExitTempC,
		Out.BuoyancyAccel, Out.ExhaustKgS, Out.CoolantC, Fx ? TEXT("yes") : TEXT("NO"), Fx && Fx->IsActive() ? TEXT("active") : TEXT("off"), LastUpdateMs, Air.TempC, Air.Humidity01 * 100.0, Air.AltitudeM);
	if (Fx)
	{
		// what Niagara itself holds: a drive that shows no smoke tells here whether the effect makes particles (and where) or none
		int32 Particles = -1, EmitterState = -1;
		FNiagaraSystemInstanceControllerPtr Ctl = Fx->GetSystemInstanceController();
		if (Ctl.IsValid())
			if (FNiagaraSystemInstance* Inst = Ctl->GetSystemInstance_Unsafe())
				if (Inst->GetEmitters().Num() > 0) { Particles = Inst->GetEmitters()[0]->GetNumParticles(); EmitterState = static_cast<int32>(Inst->GetEmitters()[0]->GetExecutionState()); }
		const FVector L = Fx->GetComponentLocation();
		UE_LOG(LogTemp, Log, TEXT("hts.smoke.fx: particles %d emitter state %d (0 active) | component at (%.0f, %.0f, %.0f) cm | registered %d visible %d | world wind (%.1f, %.1f, %.1f) m/s"), Particles, EmitterState, L.X, L.Y, L.Z, Fx->IsRegistered() ? 1 : 0, Fx->IsVisible() ? 1 : 0, WindX, WindY, WindZ);
	}
}

namespace
{
	UHtsExhaustSmoke* PlayerSmoke(UWorld* World)
	{
		APlayerController* Pc = World ? World->GetFirstPlayerController() : nullptr;
		APawn* Pawn = Pc ? Pc->GetPawn() : nullptr;
		return Pawn ? Pawn->FindComponentByClass<UHtsExhaustSmoke>() : nullptr;
	}

	FAutoConsoleCommandWithWorldAndArgs GHtsSmokeHold(TEXT("hts.smoke.hold"), TEXT("hts.smoke.hold <rpm> <pedal 0..1> [boost 0..1]: holds the engine state that drives the player truck's exhaust smoke (debug, not shipped); hts.smoke.hold 0 lets go."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UHtsExhaustSmoke* S = PlayerSmoke(World);
			if (!S) { UE_LOG(LogTemp, Warning, TEXT("hts.smoke.hold: no player truck")); return; }
			const float Rpm = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 0.f, Pedal = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.5f, Boost = Args.Num() > 2 ? FCString::Atof(*Args[2]) : -1.f;
			S->DebugHold(Rpm, Pedal, Boost);
			UE_LOG(LogTemp, Log, TEXT("hts.smoke.hold: %s"), Rpm > 0.f ? *FString::Printf(TEXT("%.0f rpm, pedal %.2f, boost %.2f"), Rpm, Pedal, Boost) : TEXT("released"));
		}));

	FAutoConsoleCommandWithWorldAndArgs GHtsSmokeAmbient(TEXT("hts.smoke.ambient"), TEXT("hts.smoke.ambient <tempC> <humidity 0..1> <altitude m>: forces the air of the player truck's smoke (debug); hts.smoke.ambient off lets go."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UHtsExhaustSmoke* S = PlayerSmoke(World);
			if (!S) { UE_LOG(LogTemp, Warning, TEXT("hts.smoke.ambient: no player truck")); return; }
			if (Args.Num() < 3) { S->DebugAmbient(NAN, 0.f, 0.f); UE_LOG(LogTemp, Log, TEXT("hts.smoke.ambient: released")); return; }
			S->DebugAmbient(FCString::Atof(*Args[0]), FCString::Atof(*Args[1]), FCString::Atof(*Args[2]));
			UE_LOG(LogTemp, Log, TEXT("hts.smoke.ambient: %s C, %s, %s m"), *Args[0], *Args[1], *Args[2]);
		}));

	FAutoConsoleCommandWithWorldAndArgs GHtsSmokeClass(TEXT("hts.smoke.class"), TEXT("hts.smoke.class <0..4>: the smoke class of the player truck (0 clean .. 4 smoker)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UHtsExhaustSmoke* S = PlayerSmoke(World)) { if (Args.Num() > 0) S->DebugClass(FCString::Atoi(*Args[0])); }
		}));

	FAutoConsoleCommandWithWorldAndArgs GHtsSmokeWarm(TEXT("hts.smoke.warm"), TEXT("hts.smoke.warm <0|1>: the player truck's engine warm (85 C) or cold (the air's temperature)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UHtsExhaustSmoke* S = PlayerSmoke(World)) S->DebugWarm(Args.Num() == 0 || FCString::Atoi(*Args[0]) != 0);
		}));

	FAutoConsoleCommandWithWorldAndArgs GHtsSmokeStats(TEXT("hts.smoke.stats"), TEXT("hts.smoke.stats: the numbers of the player truck's exhaust smoke to the log."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (const UHtsExhaustSmoke* S = PlayerSmoke(World)) S->LogStats(); else UE_LOG(LogTemp, Warning, TEXT("hts.smoke.stats: no player truck"));
		}));
}
#endif
