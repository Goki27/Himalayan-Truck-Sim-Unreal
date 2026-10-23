#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HtsProjectZip.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <windows.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

// Tests of "Create project zip" (the producer's rule of 2026-10-24: unit tests, integration tests, and break your own feature).
// Every test builds its own small project folder under Saved/HtsWorldGen/ziptests, zips it with the real FHtsProjectZip (the real tar.exe), unpacks the zip again with tar.exe and compares the
// SET OF FILES that comes out with the set that must go in. Break attempts: excluded folders, the zip inside the folder, no files, a missing folder, a wrong name, cancel in the middle,
// letters outside ASCII, a file that another program holds open, a path longer than 260 characters.
namespace
{
	FString HtsZipTestDir(const TCHAR* Name)
	{
		const FString D = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()) / TEXT("HtsWorldGen/ziptests") / Name;
		IFileManager::Get().DeleteDirectory(*D, false, true);
		IFileManager::Get().MakeDirectory(*D, true);
		return D;
	}

	void HtsZipPut(const FString& Root, const FString& Rel, const FString& Text = TEXT("x"))
	{
		FFileHelper::SaveStringToFile(Text, *(Root / Rel));
	}

	TSet<FString> HtsZipFilesIn(const FString& Dir)
	{
		TArray<FString> Found;
		IFileManager::Get().FindFilesRecursive(Found, *Dir, TEXT("*"), true, false);
		TSet<FString> Out;
		FString Base = Dir;
		FPaths::NormalizeDirectoryName(Base);
		for (const FString& F : Found)
		{
			FString R = F;
			FPaths::NormalizeFilename(R);
			R.RemoveFromStart(Base + TEXT("/"));
			Out.Add(R);
		}
		return Out;
	}

	/** Unpacks with the tar.exe of Windows into OutDir; false when tar.exe fails. */
	bool HtsZipUnpack(const FString& Zip, const FString& OutDir)
	{
		IFileManager::Get().DeleteDirectory(*OutDir, false, true);
		IFileManager::Get().MakeDirectory(*OutDir, true);
		const FString Tar = FPaths::Combine(FPlatformMisc::GetEnvironmentVariable(TEXT("SystemRoot")), TEXT("System32"), TEXT("tar.exe"));
		int32 Code = -1;
		FString Out, Err;
		FPlatformProcess::ExecProcess(*Tar, *FString::Printf(TEXT("-xf \"%s\" -C \"%s\""), *Zip, *OutDir), &Code, &Out, &Err);
		return Code == 0;
	}

	FString HtsZipDump(const TSet<FString>& S)
	{
		TArray<FString> A = S.Array();
		A.Sort();
		return FString::Join(A, TEXT(" | "));
	}

	/** Zips Root into <Root>/../out/test.zip (or ZipFile), blocking; returns the zipper for the status. */
	TSharedRef<FHtsProjectZip> HtsZipRun(FHtsZipOptions& O, bool& bOk)
	{
		TSharedRef<FHtsProjectZip> Z = MakeShared<FHtsProjectZip>();
		bOk = Z->Run(O);
		return Z;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsZipBasicTest, "Hts.ProjectZip.Basic", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsZipBasicTest::RunTest(const FString& Parameters)
{
	const FString Root = HtsZipTestDir(TEXT("basic/root"));
	const FString Out = HtsZipTestDir(TEXT("basic/out"));
	HtsZipPut(Root, TEXT("Content/A B/with space.txt"));
	HtsZipPut(Root, TEXT("Content/A B/sub/deep.uasset"));
	HtsZipPut(Root, TEXT("Plugins/P/Source/p.cpp"));
	HtsZipPut(Root, TEXT("Plugins/P/Binaries/p.dll"));          // left out: built code
	HtsZipPut(Root, TEXT("Binaries/x.dll"));                    // left out
	HtsZipPut(Root, TEXT("Intermediate/y.txt"));                // left out
	HtsZipPut(Root, TEXT("DerivedDataCache/c.ddc"));            // left out
	HtsZipPut(Root, TEXT("Saved/z.log"));                       // left out by default
	HtsZipPut(Root, TEXT(".git/config"));                       // left out by default
	HtsZipPut(Root, TEXT("Test.sln"));                          // left out
	HtsZipPut(Root, TEXT("Test.uproject"));

	FHtsZipOptions O;
	O.RootDir = Root;
	O.ZipFile = Out / TEXT("test.zip");
	bool bOk = false;
	TSharedRef<FHtsProjectZip> Z = HtsZipRun(O, bOk);
	TestTrue(*FString::Printf(TEXT("zip written (%s)"), *Z->Status()), bOk);
	const FString Dir = Out / TEXT("unpacked");
	TestTrue(TEXT("tar.exe can unpack it"), HtsZipUnpack(O.ZipFile, Dir));
	TSet<FString> Want;
	for (const TCHAR* R : { TEXT("Content/A B/with space.txt"), TEXT("Content/A B/sub/deep.uasset"), TEXT("Plugins/P/Source/p.cpp"), TEXT("Test.uproject") }) Want.Add(R);
	const TSet<FString> Got = HtsZipFilesIn(Dir);
	TestTrue(*FString::Printf(TEXT("exactly the wanted files: want [%s] got [%s]"), *HtsZipDump(Want), *HtsZipDump(Got)), Want.Num() == Got.Num() && Want.Difference(Got).Num() == 0);

	// with the options on, the left-out folders come in
	O.bIncludeBinaries = true; O.bIncludeSaved = true; O.bIncludeGit = true;
	O.ZipFile = Out / TEXT("test_all.zip");
	TSharedRef<FHtsProjectZip> Z2 = HtsZipRun(O, bOk);
	TestTrue(*FString::Printf(TEXT("zip with all options (%s)"), *Z2->Status()), bOk);
	TestTrue(TEXT("unpack 2"), HtsZipUnpack(O.ZipFile, Out / TEXT("unpacked_all")));
	const TSet<FString> All = HtsZipFilesIn(Out / TEXT("unpacked_all"));
	for (const TCHAR* R : { TEXT("Plugins/P/Binaries/p.dll"), TEXT("Binaries/x.dll"), TEXT("Saved/z.log"), TEXT(".git/config") }) TestTrue(*FString::Printf(TEXT("option brings in %s"), R), All.Contains(R));
	TestFalse(TEXT("Intermediate stays out even with all options"), All.Contains(TEXT("Intermediate/y.txt")));
	TestFalse(TEXT("DerivedDataCache stays out even with all options"), All.Contains(TEXT("DerivedDataCache/c.ddc")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsZipBreakInputTest, "Hts.ProjectZip.BreakInput", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsZipBreakInputTest::RunTest(const FString& Parameters)
{
	const FString Out = HtsZipTestDir(TEXT("breakinput/out"));
	bool bOk = false;
	{   // a folder that does not exist
		FHtsZipOptions O; O.RootDir = Out / TEXT("nope"); O.ZipFile = Out / TEXT("a.zip");
		TSharedRef<FHtsProjectZip> Z = HtsZipRun(O, bOk);
		TestFalse(TEXT("missing folder fails"), bOk);
		TestTrue(*FString::Printf(TEXT("missing folder: clear message (%s)"), *Z->Status()), Z->Status().Contains(TEXT("does not exist")));
		TestFalse(TEXT("missing folder: no zip written"), IFileManager::Get().FileExists(*O.ZipFile));
	}
	{   // a folder with nothing in it but folders that are left out
		const FString Root = HtsZipTestDir(TEXT("breakinput/emptyroot"));
		HtsZipPut(Root, TEXT("Intermediate/y.txt"));
		FHtsZipOptions O; O.RootDir = Root; O.ZipFile = Out / TEXT("b.zip");
		TSharedRef<FHtsProjectZip> Z = HtsZipRun(O, bOk);
		TestFalse(TEXT("nothing to zip fails"), bOk);
		TestTrue(*FString::Printf(TEXT("nothing to zip: clear message (%s)"), *Z->Status()), Z->Status().Contains(TEXT("no file found")));
		TestFalse(TEXT("nothing to zip: no zip written"), IFileManager::Get().FileExists(*O.ZipFile));
	}
	{   // a name that is not a zip, and an existing older zip of the same name must survive a failed run
		const FString Root = HtsZipTestDir(TEXT("breakinput/root3"));
		HtsZipPut(Root, TEXT("a.txt"));
		HtsZipPut(Out, TEXT("old.zip"), TEXT("older archive"));
		FHtsZipOptions O; O.RootDir = Root; O.ZipFile = Out / TEXT("c.txt");
		TSharedRef<FHtsProjectZip> Z = HtsZipRun(O, bOk);
		TestFalse(TEXT("wrong name fails"), bOk);
		TestTrue(TEXT("wrong name: clear message"), Z->Status().Contains(TEXT(".zip")));
		O.RootDir = Out / TEXT("nope"); O.ZipFile = Out / TEXT("old.zip");
		HtsZipRun(O, bOk);
		TestTrue(TEXT("a failed run before writing leaves the older zip alone"), IFileManager::Get().FileExists(*(Out / TEXT("old.zip"))));
	}
	{   // the zip is written INSIDE the folder that is zipped: it must not be in itself
		const FString Root = HtsZipTestDir(TEXT("breakinput/root4"));
		HtsZipPut(Root, TEXT("a.txt")); HtsZipPut(Root, TEXT("sub/b.txt"));
		FHtsZipOptions O; O.RootDir = Root; O.ZipFile = Root / TEXT("self.zip");
		TSharedRef<FHtsProjectZip> Z = HtsZipRun(O, bOk);
		TestTrue(*FString::Printf(TEXT("zip inside the folder works (%s)"), *Z->Status()), bOk);
		TestTrue(TEXT("unpack"), HtsZipUnpack(O.ZipFile, Out / TEXT("unpacked4")));
		const TSet<FString> Got = HtsZipFilesIn(Out / TEXT("unpacked4"));
		TestTrue(*FString::Printf(TEXT("the zip is not inside itself: [%s]"), *HtsZipDump(Got)), Got.Num() == 2 && !Got.Contains(TEXT("self.zip")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsZipBreakNamesTest, "Hts.ProjectZip.BreakNames", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsZipBreakNamesTest::RunTest(const FString& Parameters)
{
	const FString Out = HtsZipTestDir(TEXT("breaknames/out"));
	bool bOk = false;
	{   // letters outside ASCII (Hindi) in a folder and a file name: the zip must hold them under the same names, or fail loudly; never a silent loss
		const FString Root = HtsZipTestDir(TEXT("breaknames/root1"));
		HtsZipPut(Root, TEXT("a.txt"));
		HtsZipPut(Root, FString(TEXT("ट्रक/गाड़ी.txt")));
		FHtsZipOptions O; O.RootDir = Root; O.ZipFile = Out / TEXT("n.zip");
		TSharedRef<FHtsProjectZip> Z = HtsZipRun(O, bOk);
		if (bOk)
		{
			TestTrue(TEXT("unpack"), HtsZipUnpack(O.ZipFile, Out / TEXT("unpacked1")));
			const TSet<FString> Got = HtsZipFilesIn(Out / TEXT("unpacked1"));
			const TSet<FString> Want = HtsZipFilesIn(Root);
			TestTrue(*FString::Printf(TEXT("Hindi names survive: want [%s] got [%s]"), *HtsZipDump(Want), *HtsZipDump(Got)), Want.Num() == Got.Num() && Want.Difference(Got).Num() == 0);
		}
		else
		{
			TestTrue(*FString::Printf(TEXT("if it fails it says why (%s)"), *Z->Status()), Z->Status().StartsWith(TEXT("Failed: ")) && Z->Status().Len() > 20);
			TestFalse(TEXT("a failed zip is not left behind"), IFileManager::Get().FileExists(*O.ZipFile));
		}
	}
	{   // accents and an en dash, as the Fab downloads have them (Content/Fab/Model - Hi...): the real project has 91 such names; the zip has to hold them under the same names (or fail loudly where the code page lacks a letter)
		const FString Root = HtsZipTestDir(TEXT("breaknames/root3"));
		const TCHAR Dash = 0x2013, EAcute = 0x00E9, AGrave = 0x00E0;
		const FString Name = FString::Printf(TEXT("Fab/Model %c Hi/caf%c %c.txt"), Dash, EAcute, AGrave);
		HtsZipPut(Root, TEXT("a.txt"));
		HtsZipPut(Root, Name);
		FHtsZipOptions O; O.RootDir = Root; O.ZipFile = Out / TEXT("acc.zip");
		TSharedRef<FHtsProjectZip> Z = HtsZipRun(O, bOk);
		if (bOk)
		{
			TestTrue(TEXT("unpack"), HtsZipUnpack(O.ZipFile, Out / TEXT("unpacked3")));
			const TSet<FString> Got = HtsZipFilesIn(Out / TEXT("unpacked3"));
			const TSet<FString> Want = HtsZipFilesIn(Root);
			TestTrue(*FString::Printf(TEXT("names with accents and an en dash survive: want [%s] got [%s]"), *HtsZipDump(Want), *HtsZipDump(Got)), Want.Num() == Got.Num() && Want.Difference(Got).Num() == 0);
		}
		else
		{
			TestTrue(*FString::Printf(TEXT("accents: if it fails it says why (%s)"), *Z->Status()), Z->Status().StartsWith(TEXT("Failed: ")) && Z->Status().Contains(TEXT("code page")));
			TestFalse(TEXT("accents: a failed zip is not left behind"), IFileManager::Get().FileExists(*O.ZipFile));
		}
	}
	{   // a path longer than 260 characters
		FString Deep = HtsZipTestDir(TEXT("breaknames/root2"));
		const FString Root = Deep;
		for (int32 i = 0; i < 12; ++i) Deep /= TEXT("folder_with_a_long_name_0123456789");
		IFileManager::Get().MakeDirectory(*Deep, true);
		HtsZipPut(Deep, TEXT("deep.txt"));
		HtsZipPut(Root, TEXT("a.txt"));
		FHtsZipOptions O; O.RootDir = Root; O.ZipFile = Out / TEXT("long.zip");
		TSharedRef<FHtsProjectZip> Z = HtsZipRun(O, bOk);
		if (bOk)
		{
			TestTrue(TEXT("unpack"), HtsZipUnpack(O.ZipFile, Out / TEXT("unpacked2")));
			TestEqual(TEXT("both files of the long path tree are in"), HtsZipFilesIn(Out / TEXT("unpacked2")).Num(), 2);
		}
		else
		{
			TestTrue(*FString::Printf(TEXT("long path: if it fails it says why (%s)"), *Z->Status()), Z->Status().StartsWith(TEXT("Failed: ")));
			TestFalse(TEXT("long path: a failed zip is not left behind"), IFileManager::Get().FileExists(*O.ZipFile));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsZipBreakLockedTest, "Hts.ProjectZip.BreakLockedFile", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsZipBreakLockedTest::RunTest(const FString& Parameters)
{
#if PLATFORM_WINDOWS
	const FString Root = HtsZipTestDir(TEXT("locked/root"));
	const FString Out = HtsZipTestDir(TEXT("locked/out"));
	HtsZipPut(Root, TEXT("a.txt"));
	HtsZipPut(Root, TEXT("locked.bin"), TEXT("held open by another program"));
	// another program holds the file open without sharing (like the editor holds an asset it has loaded)
	HANDLE H = CreateFileW(*(Root / TEXT("locked.bin")), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	TestTrue(TEXT("the test could lock the file"), H != INVALID_HANDLE_VALUE);
	FHtsZipOptions O; O.RootDir = Root; O.ZipFile = Out / TEXT("locked.zip");
	bool bOk = false;
	TSharedRef<FHtsProjectZip> Z = HtsZipRun(O, bOk);
	if (H != INVALID_HANDLE_VALUE) CloseHandle(H);
	TestFalse(*FString::Printf(TEXT("a locked file must not give a 'successful' zip (%s)"), *Z->Status()), bOk);
	TestTrue(TEXT("the message says what happened"), Z->Status().StartsWith(TEXT("Failed: ")));
	TestFalse(TEXT("the half-written zip is deleted"), IFileManager::Get().FileExists(*O.ZipFile));
#endif
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHtsZipBreakCancelTest, "Hts.ProjectZip.BreakCancel", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FHtsZipBreakCancelTest::RunTest(const FString& Parameters)
{
	const FString Root = HtsZipTestDir(TEXT("cancel/root"));
	const FString Out = HtsZipTestDir(TEXT("cancel/out"));
	TArray<uint8> Block;
	Block.SetNumUninitialized(6 * 1024 * 1024);
	for (int32 i = 0; i < Block.Num(); ++i) Block[i] = static_cast<uint8>((i * 2654435761u) >> 24);       // not compressible
	for (int32 i = 0; i < 80; ++i) FFileHelper::SaveArrayToFile(Block, *(Root / FString::Printf(TEXT("f%02d.bin"), i)));      // ~480 MB: tar.exe needs seconds for it
	FHtsZipOptions O; O.RootDir = Root; O.ZipFile = Out / TEXT("cancel.zip");
	TSharedRef<FHtsProjectZip> Z = MakeShared<FHtsProjectZip>();
	Z->Start(O);
	const double T0 = FPlatformTime::Seconds();
	while (!Z->IsDone() && !Z->Status().StartsWith(TEXT("Zipping")) && FPlatformTime::Seconds() - T0 < 30.0) FPlatformProcess::Sleep(0.02f);     // cancel while tar.exe is really writing
	TestFalse(TEXT("the test cancels in the middle of the zipping (not before, not after)"), Z->IsDone());
	FPlatformProcess::Sleep(0.3f);
	Z->Cancel();
	while (!Z->IsDone() && FPlatformTime::Seconds() - T0 < 60.0) FPlatformProcess::Sleep(0.05f);
	TestTrue(TEXT("it stops after the cancel"), Z->IsDone());
	TestFalse(TEXT("a cancelled zip is not a success"), Z->Succeeded());
	TestTrue(*FString::Printf(TEXT("the status says cancelled (%s)"), *Z->Status()), Z->Status().Contains(TEXT("cancel")));
	TestFalse(TEXT("the partial zip is deleted"), IFileManager::Get().FileExists(*O.ZipFile));
	TestFalse(TEXT("the list file is deleted"), IFileManager::Get().FileExists(*(O.ZipFile + TEXT(".files.txt"))));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
