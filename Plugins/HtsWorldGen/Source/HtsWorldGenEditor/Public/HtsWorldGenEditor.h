#pragma once

#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "Modules/ModuleInterface.h"

class FHtsWorldGenEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	/** Phase 1: read the OSM file, build the raw road network, write the statistics, draw the network over the landscape. */
	static void RunPhase1(const TArray<FString>& Args);
	static void ClearOverlay();

private:
	void RegisterMenus();

	TArray<TUniquePtr<FAutoConsoleCommand>> Commands;
};
