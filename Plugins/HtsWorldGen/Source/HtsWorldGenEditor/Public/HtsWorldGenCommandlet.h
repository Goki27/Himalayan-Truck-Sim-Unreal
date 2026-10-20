#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "HtsWorldGenCommandlet.generated.h"

/**
 * Headless entry point of the world generator: UnrealEditor-Cmd.exe <project> -run=HtsWorldGen -Task=<name> [-Network=file] [-Out=file] ...
 * Used for automated runs and for comparing a C++ stage with the Python stage it replaces (the oracle) without opening the editor window.
 * Tasks register themselves (FHtsCommandRegistrar): NetworkInfo (HtsWorldGenCommandlet.cpp), Carve (HtsCarveCommand.cpp), ...
 */
UCLASS()
class UHtsWorldGenCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UHtsWorldGenCommandlet();
	virtual int32 Main(const FString& Params) override;
};

/** A headless task: -Task=<Name> runs Fn(Params). Register one per task from its own .cpp with a static: static FHtsCommandRegistrar GReg(TEXT("Carve"), &MyMain); */
struct HTSWORLDGENEDITOR_API FHtsCommandRegistrar
{
	FHtsCommandRegistrar(const TCHAR* Name, int32 (*Fn)(const FString& Params));
};

namespace HtsCommands
{
	/** Runs a registered headless task by name (the same tasks -run=HtsWorldGen -Task=<name> starts); returns its exit code, -1 when there is no such task. */
	HTSWORLDGENEDITOR_API int32 RunTask(const FString& Name, const FString& Params);

	/** -Task=NetworkInfo -Network=<kumaon_roads.json> [-Out=<json>] : loads the network file and prints / writes its summary. */
	int32 NetworkInfo(const FString& Params);
}
