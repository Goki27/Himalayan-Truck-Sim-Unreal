#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "HtsWorldGenCommandlet.generated.h"

/**
 * Headless entry point of the world generator: UnrealEditor-Cmd.exe <project> -run=HtsWorldGen -Task=<name> [-Network=file] [-Out=file] ...
 * Used for automated runs and for comparing a C++ stage with the Python stage it replaces (the oracle) without opening the editor window.
 * Tasks (see HtsWorldGenCommandlet.cpp): NetworkInfo, Carve (HtsCarveCommand.cpp).
 */
UCLASS()
class UHtsWorldGenCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UHtsWorldGenCommandlet();
	virtual int32 Main(const FString& Params) override;
};

namespace HtsCommands
{
	/** -Task=NetworkInfo -Network=<kumaon_roads.json> [-Out=<json>] : loads the network file and prints / writes its summary. */
	int32 NetworkInfo(const FString& Params);
}
