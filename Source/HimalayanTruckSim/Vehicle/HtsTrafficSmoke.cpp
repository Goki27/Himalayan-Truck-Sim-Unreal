#include "Vehicle/HtsTrafficSmoke.h"
#include "Vehicle/HtsExhaustSmoke.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "HtsTrafficPartVehicleActor.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "World/HtsWorldStateSubsystem.h"

namespace
{
	const TCHAR* const TrafficSmokeSystemPath = TEXT("/Game/HimalayanTruckSim/Effects/NS_HTS_ExhaustSmoke.NS_HTS_ExhaustSmoke");
}

bool UHtsTrafficSmoke::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* W = Cast<UWorld>(Outer);
	return W && W->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

FString UHtsTrafficSmoke::SmokeIdOfActor(const AActor* Actor)
{
	const AHtsTrafficPartVehicleActor* P = Cast<AHtsTrafficPartVehicleActor>(Actor);
	if (!P || !P->Body || !P->Body->GetStaticMesh()) return FString();
	// /Game/HimalayanTruckSim/Vehicles/Indian/Truck_Goods_A/Body.Body -> traffic_truck_goods_a (the catalogue's id of the folder)
	const FString Path = P->Body->GetStaticMesh()->GetPathName();
	const int32 At = Path.Find(TEXT("/Vehicles/Indian/"));
	if (At == INDEX_NONE) return FString();
	FString Rest = Path.Mid(At + 17);
	int32 Slash;
	if (!Rest.FindChar(TEXT('/'), Slash)) return FString();
	return TEXT("traffic_") + Rest.Left(Slash).ToLower();
}

int32 UHtsTrafficSmoke::ActiveEffects() const
{
	int32 N = 0;
	for (const auto& KV : Tracked) if (KV.Value.IsValid() && KV.Value->Fx.IsValid()) ++N;
	return N;
}

void UHtsTrafficSmoke::Tick(float DeltaTime)
{
	Accum += DeltaTime;
	if (Accum < 0.1f) return;
	const double Dt = Accum;
	Accum = 0.f;
	const double T0 = FPlatformTime::Seconds();
	Step(Dt);
	LastTickMs += (static_cast<float>((FPlatformTime::Seconds() - T0) * 1000.0) - LastTickMs) * 0.1f;
}

void UHtsTrafficSmoke::DropEffect(FTracked& T)
{
	if (UNiagaraComponent* C = T.Fx.Get()) { C->DestroyComponent(); }
	T.Fx.Reset();
}

void UHtsTrafficSmoke::GiveEffect(FTracked& T, UNiagaraSystem* System)
{
	AActor* A = T.Actor.Get();
	if (!A || !System || !A->GetRootComponent()) return;
	FVector Origin, Extent;
	A->GetActorBounds(true, Origin, Extent);
	const double L = 2.0 * FMath::Max(Extent.X, Extent.Y) / 100.0, W = 2.0 * FMath::Min(Extent.X, Extent.Y) / 100.0, H = 2.0 * Extent.Z / 100.0;
	double P[3];
	HtsSmoke::PipePosition(T.Entry, L, W, H, P);
	UNiagaraComponent* C = NewObject<UNiagaraComponent>(A);
	C->SetAsset(System);
	C->SetAutoActivate(false);
	C->SetCastShadow(false);
	C->SetupAttachment(A->GetRootComponent());
	C->SetRelativeLocation(FVector(P[0], P[1], P[2]) * 100.0);        // the actor's frame is the vehicle space of the catalogue: nose +X, right +Y
	C->RegisterComponent();
	C->Activate(true);
	T.Fx = C;
}

void UHtsTrafficSmoke::Step(double Dt)
{
	UWorld* W = GetWorld();
	if (!W) return;
	FVector Player = FVector::ZeroVector;
	if (APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(W, 0)) Player = Cam->GetCameraLocation(); else return;
	const double Now = W->GetTimeSeconds();
	HtsSmoke::Ambient Air;
	float NightScale = 1.f;
	if (const UHtsWorldStateSubsystem* Env = W->GetSubsystem<UHtsWorldStateSubsystem>())
	{
		const HtsEnv::Sample S = Env->SampleAt(Player);
		Air.TempC = S.TempC; Air.Humidity01 = S.Humidity;
		NightScale = static_cast<float>(HtsSmoke::NightTintScale(S.Darkness01));
	}
	UNiagaraSystem* System = nullptr;

	TSet<TWeakObjectPtr<AActor>> Seen;
	auto Gather = [&](AActor* A)
	{
		const FString Id = SmokeIdOfActor(A);
		if (Id.IsEmpty()) return;
		const FVector Pos = A->GetActorLocation();
		const float Dist = static_cast<float>(FVector::Dist(Pos, Player) / 100.0);
		if (Dist > RadiusM) return;
		const HtsSmoke::VehicleSmoke E = HtsSmoke::SmokeOfVehicle(TCHAR_TO_UTF8(*Id));
		if (E.Where == HtsSmoke::Layout::None) return;
		Seen.Add(A);
		TSharedPtr<FTracked>& Slot = Tracked.FindOrAdd(A);
		if (!Slot.IsValid())
		{
			Slot = MakeShared<FTracked>();
			Slot->Actor = A;
			Slot->Entry = E;
			Slot->Spec.SmokeClass = E.SmokeClass;
			Slot->Spec.PipeDiameterM = E.DiameterM > 0.0 ? E.DiameterM : 0.06;
			if (E.EngineTorqueNm > 0.0) Slot->Spec.PeakTorqueNm = E.EngineTorqueNm;
			Slot->Core = MakeUnique<HtsSmoke::Smoke>(Slot->Spec);
			Slot->Core->Reset(Air, 85.0);                       // traffic on the road is warm
		}
		FTracked& T = *Slot;
		HtsSmoke::TrafficIn In;
		In.Dt = Dt;
		const double Elapsed = T.Time > 0.0 ? Now - T.Time : 0.0;
		double Accel = 0.0, Grade = 0.0, Speed = T.Speed;
		if (Elapsed > 1e-3)
		{
			const FVector V = (Pos - T.Pos) / Elapsed;                       // cm/s
			const double Horizontal = FVector(V.X, V.Y, 0.0).Size() / 100.0;
			const double Prev = T.Speed;
			Speed = Horizontal;
			Accel = (Speed - Prev) / Elapsed;
			Grade = Horizontal > 1.0 ? (V.Z / 100.0) / Horizontal : 0.0;
			T.Vel = V;
		}
		T.Pos = Pos; T.Time = Now; T.Speed = static_cast<float>(Speed); T.DistM = Dist;
		In.SpeedMs = Speed; In.AccelMs2 = Accel; In.GradeFrac = Grade;
		In.MassKg = E.MassKg > 0.0 ? E.MassKg : 10000.0; In.PowerKw = E.PowerKw > 0.0 ? E.PowerKw : 120.0;
		HtsSmoke::In SIn = HtsSmoke::TrafficToIn(In, T.Spec);
		T.Core->Step(SIn, Air);
	};
	for (TActorIterator<AHtsTrafficPartVehicleActor> It(W); It; ++It) Gather(*It);

	// forget the vehicles that left the radius or the world
	for (auto It = Tracked.CreateIterator(); It; ++It)
		if (!Seen.Contains(It.Key()) || !It.Value().IsValid()) { if (It.Value().IsValid()) DropEffect(*It.Value()); It.RemoveCurrent(); }

	// the nearest emitting vehicles get the few effects there are
	TArray<FTracked*> Order;
	for (auto& KV : Tracked) if (KV.Value.IsValid()) Order.Add(KV.Value.Get());
	Order.Sort([](const FTracked& A, const FTracked& B) { return A.DistM < B.DistM; });          // TArray::Sort hands the pointed-to elements to the predicate
	int32 Free = MaxEffects;
	for (FTracked* T : Order)
	{
		const HtsSmoke::Out& O = T->Core->Get();
		const bool bWant = O.bEmitting && Free > 0;
		if (!bWant)
		{
			if (T->Fx.IsValid()) DropEffect(*T);
			continue;
		}
		--Free;
		if (!T->Fx.IsValid())
		{
			if (!System) System = LoadObject<UNiagaraSystem>(nullptr, TrafficSmokeSystemPath);
			if (!System) { if (!bSystemMissingLogged) { bSystemMissingLogged = true; UE_LOG(LogTemp, Warning, TEXT("HtsTrafficSmoke: %s is not in the project: no traffic smoke"), TrafficSmokeSystemPath); } return; }
			GiveEffect(*T, System);
		}
		if (UNiagaraComponent* C = T->Fx.Get())
		{
			AActor* A = T->Actor.Get();
			double Dir[3];
			HtsSmoke::PipeDirection(T->Entry.Where, Dir);
			const FVector D = A ? A->GetActorQuat().RotateVector(FVector(Dir[0], Dir[1], Dir[2])).GetSafeNormal() : FVector::UpVector;
			C->SetVariableFloat(FName("User.SpawnRate"), static_cast<float>(O.SpawnRate));
			C->SetVariableFloat(FName("User.Tau0"), static_cast<float>(HtsSmoke::VisibleTau0(HtsSmoke::VisibleK(O), T->Spec.PipeDiameterM)) * HtsSmokeFx::TauGain);
			C->SetVariableLinearColor(FName("User.Tint"), FLinearColor(static_cast<float>(O.Tint[0]) * NightScale, static_cast<float>(O.Tint[1]) * NightScale, static_cast<float>(O.Tint[2]) * NightScale, 1.f));
			C->SetVariableVec3(FName("User.ExitDir"), D);
			C->SetVariableFloat(FName("User.ExitSpeed"), static_cast<float>(FMath::Min(O.ExitSpeedMs, 25.0) * 100.0) * HtsSmokeFx::VelocityScale);
			C->SetVariableFloat(FName("User.Buoyancy"), static_cast<float>(O.BuoyancyAccel * 100.0));
			C->SetVariableVec3(FName("User.Wind"), T->Vel * static_cast<float>(HtsSmoke::WakeCarry(T->Vel.Size() / 100.0)));
			C->SetVariableVec3(FName("User.VehicleVelocity"), T->Vel * HtsSmokeFx::VelocityScale);
			C->SetVariableFloat(FName("User.PuffScale"), static_cast<float>(HtsSmoke::PuffScale(T->Spec.PipeDiameterM, O.ExhaustKgS)));
		}
	}
}
