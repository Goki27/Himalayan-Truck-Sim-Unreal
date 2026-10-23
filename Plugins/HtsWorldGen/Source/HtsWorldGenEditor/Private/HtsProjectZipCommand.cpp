#include "HtsWorldGenCommandlet.h"
#include "HtsProjectZip.h"
#include "HtsWorldGenCore.h"

#include "HAL/PlatformProcess.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

/**
 * -Task=ZipProject [-Root=<folder>] [-Out=<file.zip>] [-Store] [-Binaries] [-Git] [-Saved]
 *
 * The whole project as one zip (the same work as the "Create project zip" button of the HTS World Generator panel), headless: counts the files, zips them with the tar.exe of Windows, lists the
 * finished archive and compares the number of files with the list. Default root = the project folder, default archive = ../zips/<ProjectName>_<date>.zip next to the project folder.
 *   -Store      no compression (faster; the asset files are compressed already)
 *   -Binaries   also the built code (Binaries folders), -Git also the .git folder, -Saved also the Saved folder
 * Exit code: 0 written and checked, 5 failed (the report says why).
 */
namespace
{
	int32 ZipProjectMain(const FString& Params)
	{
		FHtsZipOptions O;
		FString Root, Out;
		O.RootDir = FParse::Value(*Params, TEXT("Root="), Root) ? Root : FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
		O.ZipFile = FParse::Value(*Params, TEXT("Out="), Out) ? Out : FHtsProjectZip::DefaultZipFile(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../zips")));
		O.bStoreOnly = FParse::Param(*Params, TEXT("Store"));
		O.bIncludeBinaries = FParse::Param(*Params, TEXT("Binaries"));
		O.bIncludeGit = FParse::Param(*Params, TEXT("Git"));
		O.bIncludeSaved = FParse::Param(*Params, TEXT("Saved"));
		TSharedRef<FHtsProjectZip> Zip = MakeShared<FHtsProjectZip>();
		Zip->Start(O);
		double Last = 0.0;
		while (!Zip->IsDone())
		{
			FPlatformProcess::Sleep(0.5f);
			const double Now = FPlatformTime::Seconds();
			if (Now - Last > 5.0) { Last = Now; UE_LOG(LogHtsWorldGen, Log, TEXT("zip: %s"), *Zip->Status()); }
		}
		TArray<FString> ReportLines;
		Zip->Report().ParseIntoArrayLines(ReportLines);
		for (const FString& L : ReportLines) UE_LOG(LogHtsWorldGen, Log, TEXT("zip report: %s"), *L);
		UE_LOG(LogHtsWorldGen, Log, TEXT("zip: %s"), *Zip->Status());
		return Zip->Succeeded() ? 0 : 5;
	}

	FHtsCommandRegistrar GZipProject(TEXT("ZipProject"), &ZipProjectMain);
}
