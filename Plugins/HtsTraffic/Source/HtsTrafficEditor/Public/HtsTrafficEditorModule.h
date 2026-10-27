#pragma once

#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"
#include "Modules/ModuleInterface.h"

class FHtsTrafficEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

private:
	void RegisterMenus();

	TArray<TUniquePtr<FAutoConsoleCommand>> Commands;
	FDelegateHandle PreSaveHandle;
};
