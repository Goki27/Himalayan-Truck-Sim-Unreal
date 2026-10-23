#pragma once

// Console commands for the traffic subsystem (Hts.Traffic.Load/Spawn/Clear/Pause/Quality): a test can load a graph, spawn
// and watch it run from the engine's own console, with no editor click and no script.

#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "Modules/ModuleInterface.h"

class FHtsTrafficModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

private:
	TArray<TUniquePtr<FAutoConsoleCommandWithWorldAndArgs>> Commands;
};
