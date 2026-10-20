#include "HtsWorldGenCommandlet.h"

#include "HtsRoadNetwork.h"
#include "HtsWorldGenCore.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{
	TMap<FString, int32 (*)(const FString&)>& Tasks()
	{
		static TMap<FString, int32 (*)(const FString&)> T;
		return T;
	}
}

FHtsCommandRegistrar::FHtsCommandRegistrar(const TCHAR* Name, int32 (*Fn)(const FString& Params))
{
	Tasks().Add(FString(Name).ToLower(), Fn);
}

static FHtsCommandRegistrar GNetworkInfo(TEXT("NetworkInfo"), &HtsCommands::NetworkInfo);

UHtsWorldGenCommandlet::UHtsWorldGenCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UHtsWorldGenCommandlet::Main(const FString& Params)
{
	FString Task;
	if (!FParse::Value(*Params, TEXT("Task="), Task))
	{
		UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -run=HtsWorldGen -Task=<NetworkInfo|...> [-Network=file] [-Out=file]"));
		return 1;
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("task %s"), *Task);
	if (int32 (**Fn)(const FString&) = Tasks().Find(Task.ToLower())) return (*Fn)(Params);
	UE_LOG(LogHtsWorldGen, Error, TEXT("unknown task %s"), *Task);
	return 2;
}

int32 HtsCommands::RunTask(const FString& Name, const FString& Params)
{
	if (int32 (**Fn)(const FString&) = Tasks().Find(Name.ToLower())) return (*Fn)(Params);
	return -1;
}

int32 HtsCommands::NetworkInfo(const FString& Params)
{
	FString File;
	if (!FParse::Value(*Params, TEXT("Network="), File))
	{
		File = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Generated/kumaon_roads.json"));
	}
	FHtsRoadNetwork Net;
	FString Error;
	if (!Net.LoadJson(File, Error))
	{
		UE_LOG(LogHtsWorldGen, Error, TEXT("%s"), *Error);
		return 3;
	}
	const FString Summary = Net.Summary();
	UE_LOG(LogHtsWorldGen, Log, TEXT("network summary: %s"), *Summary);
	FString Out;
	if (FParse::Value(*Params, TEXT("Out="), Out)) FFileHelper::SaveStringToFile(Summary, *Out);
	return 0;
}
