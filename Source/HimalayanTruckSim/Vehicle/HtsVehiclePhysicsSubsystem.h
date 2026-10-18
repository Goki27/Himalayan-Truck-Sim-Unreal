// HtsVehiclePhysicsSubsystem: runs every registered FHtsVehicleSim inside the Chaos solver, once per physics step
// (the 1/120 s substep from DefaultEngine.ini), through a sim callback object - the same hook Chaos Vehicles uses.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "HtsVehiclePhysicsSubsystem.generated.h"

class FHtsVehicleSim;
class FHtsSimCallback;

UCLASS()
class HIMALAYANTRUCKSIM_API UHtsVehiclePhysicsSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	void Register(const TSharedPtr<FHtsVehicleSim, ESPMode::ThreadSafe>& Sim);
	void Unregister(const TSharedPtr<FHtsVehicleSim, ESPMode::ThreadSafe>& Sim);

	/** Physics steps run since the subsystem started and the last step's dt (diagnostics: proves the substep rate). */
	int64 GetStepCount() const;
	float GetLastDt() const;

private:
	void EnsureCallback();

	FHtsSimCallback* Callback = nullptr;
};
