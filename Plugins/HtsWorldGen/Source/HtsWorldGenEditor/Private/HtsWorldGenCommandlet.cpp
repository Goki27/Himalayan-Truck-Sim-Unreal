#include "HtsWorldGenCommandlet.h"

#include "HtsRoadNetwork.h"
#include "HtsWorldGenCore.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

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
	if (Task.Equals(TEXT("NetworkInfo"), ESearchCase::IgnoreCase)) return HtsCommands::NetworkInfo(Params);
	UE_LOG(LogHtsWorldGen, Error, TEXT("unknown task %s"), *Task);
	return 2;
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
