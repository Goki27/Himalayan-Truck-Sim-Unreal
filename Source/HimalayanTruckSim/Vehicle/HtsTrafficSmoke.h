// HtsTrafficSmoke: the exhaust smoke of the traffic around the player, at idle quality (Docs/DRIVING.md "Exhaust smoke", D-SMK1). Only the nearest few heavy vehicles within 70 m get a Niagara
// system (the player's own NS_HTS_ExhaustSmoke at the vehicle's pipe from the catalogue's smoke table); the rest cost nothing. A traffic vehicle has no engine model, so the same smoke core is fed
// from its motion (speed, acceleration, grade: HtsSmoke::TrafficToIn) ten times a second. Petrol cars and the bike have no smoke entry (Layout::None) and cost nothing at all.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Vehicle/Core/HtsSmoke.h"
#include "HtsTrafficSmoke.generated.h"

class UNiagaraComponent;
class UNiagaraSystem;

UCLASS()
class HIMALAYANTRUCKSIM_API UHtsTrafficSmoke : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UHtsTrafficSmoke, STATGROUP_Tickables); }

	/** Which smoke entry (HtsSmokeTable id, e.g. traffic_truck_goods_a) a traffic actor is: from the folder of its body mesh. Empty for an actor that is not a part-mesh traffic vehicle. */
	static FString SmokeIdOfActor(const AActor* Actor);

	static constexpr int32 MaxEffects = 6;
	static constexpr float RadiusM = 70.f;

	int32 ActiveEffects() const;
	int32 TrackedVehicles() const { return Tracked.Num(); }
	float LastTickMs = 0.f;

private:
	struct FTracked
	{
		TWeakObjectPtr<AActor> Actor;
		TUniquePtr<HtsSmoke::Smoke> Core;
		HtsSmoke::VehicleSmoke Entry;
		HtsSmoke::EngineSpec Spec;
		FVector Pos = FVector::ZeroVector, Vel = FVector::ZeroVector;
		double Time = -1.0;
		float Speed = 0.f;
		float DistM = 1e9f;
		TWeakObjectPtr<UNiagaraComponent> Fx;
	};

	void Step(double Dt);
	void GiveEffect(FTracked& T, UNiagaraSystem* System);
	void DropEffect(FTracked& T);

	TMap<TWeakObjectPtr<AActor>, TSharedPtr<FTracked>> Tracked;
	float Accum = 0.f;
	bool bSystemMissingLogged = false;
};
