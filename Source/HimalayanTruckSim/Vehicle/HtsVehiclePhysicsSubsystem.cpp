#include "Vehicle/HtsVehiclePhysicsSubsystem.h"

#include "Vehicle/HtsVehicleSim.h"
#include "Engine/World.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "PBDRigidsSolver.h"
#include "Chaos/SimCallbackObject.h"
#include "Chaos/SimCallbackInput.h"

class FHtsSimCallback : public Chaos::TSimCallbackObject<Chaos::FSimCallbackNoInput, Chaos::FSimCallbackNoOutput, Chaos::ESimCallbackOptions::Presimulate>
{
public:
	UWorld* World = nullptr;              // only for scene queries; the subsystem unregisters before the world goes away
	FCriticalSection Lock;
	TArray<TSharedPtr<FHtsVehicleSim, ESPMode::ThreadSafe>> Sims;
	std::atomic<int64> StepCount{ 0 };
	std::atomic<float> LastDt{ 0.f };

	virtual void OnPreSimulate_Internal() override
	{
		const float Dt = (float)GetDeltaTime_Internal();
		StepCount.fetch_add(1);
		LastDt.store(Dt);
		TArray<TSharedPtr<FHtsVehicleSim, ESPMode::ThreadSafe>, TInlineAllocator<8>> Local;
		{
			FScopeLock L(&Lock);
			Local.Append(Sims);
		}
		for (const TSharedPtr<FHtsVehicleSim, ESPMode::ThreadSafe>& Sim : Local)
		{
			if (Sim.IsValid()) Sim->Step_PT(World, Dt);
		}
		// a tractor and its trailer: every sim has worked out its force, now the joint (it adds to the same step)
		for (const TSharedPtr<FHtsVehicleSim, ESPMode::ThreadSafe>& Sim : Local)
		{
			if (Sim.IsValid()) Sim->Couple_PT(Dt);
		}
	}
};

bool UHtsVehiclePhysicsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UHtsVehiclePhysicsSubsystem::EnsureCallback()
{
	if (Callback) return;
	UWorld* World = GetWorld();
	FPhysScene* Scene = World ? World->GetPhysicsScene() : nullptr;
	if (!Scene || !Scene->GetSolver()) return;
	Callback = Scene->GetSolver()->CreateAndRegisterSimCallbackObject_External<FHtsSimCallback>();
	Callback->World = World;
}

void UHtsVehiclePhysicsSubsystem::Register(const TSharedPtr<FHtsVehicleSim, ESPMode::ThreadSafe>& Sim)
{
	EnsureCallback();
	if (!Callback || !Sim.IsValid()) return;
	FScopeLock L(&Callback->Lock);
	Callback->Sims.AddUnique(Sim);
}

void UHtsVehiclePhysicsSubsystem::Unregister(const TSharedPtr<FHtsVehicleSim, ESPMode::ThreadSafe>& Sim)
{
	if (!Callback) return;
	FScopeLock L(&Callback->Lock);
	Callback->Sims.Remove(Sim);
}

int64 UHtsVehiclePhysicsSubsystem::GetStepCount() const { return Callback ? Callback->StepCount.load() : 0; }
float UHtsVehiclePhysicsSubsystem::GetLastDt() const { return Callback ? Callback->LastDt.load() : 0.f; }

void UHtsVehiclePhysicsSubsystem::Deinitialize()
{
	if (Callback)
	{
		{
			FScopeLock L(&Callback->Lock);
			Callback->Sims.Reset();
		}
		UWorld* World = GetWorld();
		FPhysScene* Scene = World ? World->GetPhysicsScene() : nullptr;
		if (Scene && Scene->GetSolver()) Scene->GetSolver()->UnregisterAndFreeSimCallbackObject_External(Callback);
		Callback = nullptr;
	}
	Super::Deinitialize();
}
