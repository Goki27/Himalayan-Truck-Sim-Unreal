#include "HtsProjectZip.h"

#include "Async/Async.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <windows.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace
{
	FString Gb(int64 Bytes) { return FString::Printf(TEXT("%.1f GB"), static_cast<double>(Bytes) / 1073741824.0); }

	FString Duration(double Seconds)
	{
		const int32 S = FMath::Max(0, FMath::RoundToInt(Seconds));
		return S >= 3600 ? FString::Printf(TEXT("%d h %d min"), S / 3600, (S % 3600) / 60) : (S >= 60 ? FString::Printf(TEXT("%d min %d s"), S / 60, S % 60) : FString::Printf(TEXT("%d s"), S));
	}

	/** The killed tar.exe (or its antivirus scan) still holds the half-written file for a moment: found by the break test BreakCancel, the plain delete failed. */
	void DeleteWithRetry(const FString& File)
	{
		for (int32 Try = 0; Try < 40 && IFileManager::Get().FileExists(*File); ++Try)
		{
			if (Try > 0) FPlatformProcess::Sleep(0.1f);
			IFileManager::Get().Delete(*File, false, true, true);
		}
	}

	/**
	 * The file list of tar.exe (Windows) is read in the ANSI code page of the machine, not in UTF-8: a name with an en dash or an accent (the Fab downloads have them: "Model - Hi...") works when the
	 * code page has the letters, a name with letters it has not (Devanagari on a Western machine) cannot be written. Found by zipping the real project: 91 such names, 0 of them outside the code page.
	 */
	bool ToListBytes(const FString& S, TArray<uint8>& Out)
	{
#if PLATFORM_WINDOWS
		if (S.IsEmpty()) return true;
		BOOL bDefault = 0;
		const int32 Need = WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, reinterpret_cast<LPCWCH>(*S), S.Len(), nullptr, 0, nullptr, &bDefault);
		if (Need <= 0) return false;
		const int32 At = Out.AddUninitialized(Need);
		bDefault = 0;
		WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, reinterpret_cast<LPCWCH>(*S), S.Len(), reinterpret_cast<LPSTR>(Out.GetData() + At), Need, nullptr, &bDefault);
		if (bDefault) { Out.SetNum(At); return false; }              // a letter the code page does not have
		return true;
#else
		FTCHARToUTF8 Utf8(*S);
		Out.Append(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
		return true;
#endif
	}
}

FString FHtsProjectZip::DefaultZipFile(const FString& Folder)
{
	return FPaths::ConvertRelativePathToFull(Folder) / FString::Printf(TEXT("%s_%s.zip"), FApp::GetProjectName(), *FDateTime::Now().ToString(TEXT("%Y-%m-%d_%H-%M")));
}

void FHtsProjectZip::Start(const FHtsZipOptions& Options)
{
	bDone = false; bOk = false; bCancel = false; bRunning = true;
	Phase = static_cast<int32>(EPhase::Counting);
	TSharedRef<FHtsProjectZip> Self = AsShared();
	Async(EAsyncExecution::Thread, [Self, Options]() { Self->Run(Options); });
}

bool FHtsProjectZip::Run(const FHtsZipOptions& Options)
{
	bDone = false; bOk = false; bRunning = true;
	WrittenZip.Reset();
	const bool bGood = Work(Options);
	if (!bGood && !WrittenZip.IsEmpty()) DeleteWithRetry(WrittenZip);       // a failed run never leaves a half-written (or unchecked) zip that could be handed over
	WrittenZip.Reset();
	bOk = bGood;
	Phase = static_cast<int32>(EPhase::Done);
	bRunning = false;
	bDone = true;
	return bGood;
}

void FHtsProjectZip::Fail(const FString& Message)
{
	FScopeLock L(&Lock);
	if (Error.IsEmpty()) Error = Message;
	Lines.Add(TEXT("FAILED: ") + Message);
}

void FHtsProjectZip::Say(const FString& Line)
{
	FScopeLock L(&Lock);
	Lines.Add(Line);
}

bool FHtsProjectZip::Skip(const FHtsZipOptions& O, const FString& Rel, bool bDir, const FString& AbsPath) const
{
	const FString Name = FPaths::GetCleanFilename(Rel).ToLower();
	const bool bRoot = !Rel.Contains(TEXT("/"));
	if (bDir)
	{
		if (Name == TEXT("intermediate") || Name == TEXT("deriveddatacache") || Name == TEXT(".vs") || Name == TEXT(".idea") || Name == TEXT("__pycache__")) return true;     // what the engine and the tools rebuild
		if (bRoot && Name == TEXT("saved") && !O.bIncludeSaved) return true;
		if (bRoot && Name == TEXT(".git") && !O.bIncludeGit) return true;
		if (Name == TEXT("binaries") && !O.bIncludeBinaries) return true;                                                                    // the project's and every plugin's built code
		return false;
	}
	if (FPaths::ConvertRelativePathToFull(AbsPath).Equals(O.ZipFile, ESearchCase::IgnoreCase)) return true;                                    // the archive itself, when it is written inside the folder
	const FString Ext = FPaths::GetExtension(Name);
	return Ext == TEXT("sln") || Ext == TEXT("slnx") || Ext == TEXT("suo") || Ext == TEXT("sdf") || Ext == TEXT("opensdf") || Name.EndsWith(TEXT(".vc.db")) || Name.EndsWith(TEXT(".vc.opendb"));
}

void FHtsProjectZip::Scan(const FHtsZipOptions& O, const FString& Abs, const FString& Rel, TArray<FEntry>& Out)
{
	IFileManager::Get().IterateDirectoryStat(*Abs, [&](const TCHAR* Path, const FFileStatData& Stat) -> bool
	{
		if (bCancel) return false;
		const FString Name = FPaths::GetCleanFilename(FString(Path));
		const FString R = Rel.IsEmpty() ? Name : Rel / Name;
		if (Skip(O, R, Stat.bIsDirectory, Path)) return true;
		if (Stat.bIsDirectory) { Scan(O, Path, R, Out); return true; }
		FEntry E;
		E.Rel = R;
		E.Size = Stat.FileSize;
		Out.Add(MoveTemp(E));
		TotalBytes += Stat.FileSize;
		Found = Out.Num();
		return true;
	});
}

int32 FHtsProjectZip::RunTar(const FString& Args, const FString& WorkDir, TFunctionRef<void(const FString&)> OnLine)
{
	const FString Tar = FPaths::Combine(FPlatformMisc::GetEnvironmentVariable(TEXT("SystemRoot")), TEXT("System32"), TEXT("tar.exe"));
	if (!IFileManager::Get().FileExists(*Tar)) { Fail(FString::Printf(TEXT("tar.exe not found at %s (Windows 10 and 11 ship it)"), *Tar)); return -1; }
	void* ReadPipe = nullptr;
	void* WritePipe = nullptr;
	FPlatformProcess::CreatePipe(ReadPipe, WritePipe);
	// cmd.exe joins the error output of tar (the file-by-file list of -v goes there) into the one pipe
	const FString Params = FString::Printf(TEXT("/c \"\"%s\" %s 2>&1\""), *Tar, *Args);
	FProcHandle H = FPlatformProcess::CreateProc(TEXT("cmd.exe"), *Params, false, true, true, nullptr, 0, *WorkDir, WritePipe, nullptr);
	if (!H.IsValid()) { FPlatformProcess::ClosePipe(ReadPipe, WritePipe); Fail(TEXT("tar.exe could not be started")); return -1; }
	FString Buf;
	auto Pump = [&]()
	{
		Buf += FPlatformProcess::ReadPipe(ReadPipe);
		int32 NL = INDEX_NONE;
		while (Buf.FindChar(TEXT('\n'), NL))
		{
			FString L = Buf.Left(NL);
			Buf.RightChopInline(NL + 1);
			L.TrimEndInline();
			if (!L.IsEmpty()) OnLine(L);
		}
	};
	while (FPlatformProcess::IsProcRunning(H))
	{
		Pump();
		if (bCancel) { FPlatformProcess::TerminateProc(H, true); FPlatformProcess::WaitForProc(H); break; }
		FPlatformProcess::Sleep(0.05f);
	}
	Pump();
	Buf.TrimEndInline();
	if (!Buf.IsEmpty()) OnLine(Buf);
	int32 Code = -1;
	FPlatformProcess::GetProcReturnCode(H, &Code);
	FPlatformProcess::CloseProc(H);
	FPlatformProcess::ClosePipe(ReadPipe, WritePipe);
	return Code;
}

bool FHtsProjectZip::Work(const FHtsZipOptions& Options)
{
	{ FScopeLock L(&Lock); Error.Reset(); Result.Reset(); Lines.Reset(); }
	TotalBytes = 0; DoneBytes = 0; TotalFiles = 0; DoneFiles = 0; Found = 0; ZipBytes = 0;
	StartedAt = FPlatformTime::Seconds();
	Phase = static_cast<int32>(EPhase::Counting);

	FHtsZipOptions O = Options;
	O.RootDir = FPaths::ConvertRelativePathToFull(O.RootDir);
	FPaths::NormalizeDirectoryName(O.RootDir);
	O.ZipFile = FPaths::ConvertRelativePathToFull(O.ZipFile);
	if (!IFileManager::Get().DirectoryExists(*O.RootDir)) { Fail(TEXT("the folder does not exist: ") + O.RootDir); return false; }
	if (O.ZipFile.IsEmpty() || !O.ZipFile.EndsWith(TEXT(".zip"), ESearchCase::IgnoreCase)) { Fail(TEXT("the archive name must end in .zip: ") + O.ZipFile); return false; }
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(O.ZipFile), true);

	// 1. every file that belongs to the project
	TArray<FEntry> Entries;
	Scan(O, O.RootDir, FString(), Entries);
	if (bCancel) { Fail(TEXT("cancelled")); return false; }
	if (Entries.Num() == 0) { Fail(TEXT("no file found in ") + O.RootDir); return false; }
	TotalFiles = Entries.Num();
	{
		TMap<FString, TPair<int64, int32>> PerTop;
		int32 NonAscii = 0, Accented = 0;
		TArray<FString> NonAsciiNames;
		for (const FEntry& E : Entries)
		{
			int32 Slash = INDEX_NONE;
			const FString Top = E.Rel.FindChar(TEXT('/'), Slash) ? E.Rel.Left(Slash) : TEXT("(files in the project folder)");
			TPair<int64, int32>& P = PerTop.FindOrAdd(Top);
			P.Key += E.Size;
			++P.Value;
			TArray<uint8> Bytes;
			if (!ToListBytes(E.Rel, Bytes)) { ++NonAscii; if (NonAsciiNames.Num() < 5) NonAsciiNames.Add(E.Rel); }
			else if (Bytes.Num() != E.Rel.Len()) ++Accented;
		}
		PerTop.ValueSort([](const TPair<int64, int32>& A, const TPair<int64, int32>& B) { return A.Key > B.Key; });
		Say(FString::Printf(TEXT("%d files, %s, from %s"), Entries.Num(), *Gb(TotalBytes), *O.RootDir));
		for (const TPair<FString, TPair<int64, int32>>& It : PerTop) Say(FString::Printf(TEXT("  %-34s %9s  %d files"), *It.Key, *Gb(It.Value.Key), It.Value.Value));
		Say(FString::Printf(TEXT("left out: Intermediate, DerivedDataCache, .vs, solution files%s%s%s"),
			O.bIncludeBinaries ? TEXT("") : TEXT(", Binaries (built code, the team builds it)"), O.bIncludeSaved ? TEXT("") : TEXT(", Saved"), O.bIncludeGit ? TEXT("") : TEXT(", .git")));
		if (Accented > 0) Say(FString::Printf(TEXT("%d file names have accents or dashes outside ASCII (written through the ANSI code page of this machine)"), Accented));
		if (NonAscii > 0)
		{
			// the tar.exe of Windows reads its file list in the ANSI code page: a name with a letter that code page does not have cannot be written (found by the break test BreakNames); say so before anything is written
			Fail(FString::Printf(TEXT("%d file names have letters that the ANSI code page of this machine cannot write into the tar file list: rename them, first ones: %s"), NonAscii, *FString::Join(NonAsciiNames, TEXT(" | "))));
			return false;
		}
	}

	// 2. room for it
	uint64 DiskTotal = 0, DiskFree = 0;
	if (FPlatformMisc::GetDiskTotalAndFreeSpace(FPaths::GetPath(O.ZipFile), DiskTotal, DiskFree) && DiskFree < static_cast<uint64>(TotalBytes))
	{
		Fail(FString::Printf(TEXT("not enough free space for the zip: up to %s needed, %s free on that drive"), *Gb(TotalBytes), *Gb(static_cast<int64>(DiskFree))));
		return false;
	}

	// 3. the list for tar (relative paths, forward slashes) and the zip
	const FString ListFile = O.ZipFile + TEXT(".files.txt");
	{
		TArray<uint8> Bytes;
		for (const FEntry& E : Entries) { ToListBytes(E.Rel, Bytes); Bytes.Add('\n'); }
		if (!FFileHelper::SaveArrayToFile(Bytes, *ListFile)) { Fail(TEXT("the file list could not be written: ") + ListFile); return false; }
	}
	IFileManager::Get().Delete(*O.ZipFile, false, true, true);
	WrittenZip = O.ZipFile;
	TMap<FString, int64> SizeOf;
	SizeOf.Reserve(Entries.Num());
	for (const FEntry& E : Entries) SizeOf.Add(E.Rel, E.Size);

	Phase = static_cast<int32>(EPhase::Zipping);
	ZipStartedAt = FPlatformTime::Seconds();
	TArray<FString> TarErrors;
	// hdrcharset=UTF-8: the names go into the zip as UTF-8 with the flag set; without it tar writes the console code page (437) and an en dash comes back as a hyphen (found by BreakNames)
	const FString ZipArgs = FString::Printf(TEXT("-a -c -v --options %szip:hdrcharset=UTF-8 -f \"%s\" -T \"%s\""), O.bStoreOnly ? TEXT("zip:compression=store,") : TEXT(""), *O.ZipFile, *ListFile);
	const int32 Code = RunTar(ZipArgs, O.RootDir, [&](const FString& Line)
	{
		if (Line.StartsWith(TEXT("a ")))
		{
			FString Rel = Line.Mid(2);
			Rel.ReplaceInline(TEXT("\\"), TEXT("/"));
			if (const int64* S = SizeOf.Find(Rel)) { DoneBytes += *S; ++DoneFiles; }
		}
		else if (TarErrors.Num() < 20) TarErrors.Add(Line);
	});
	IFileManager::Get().Delete(*ListFile, false, true, true);
	if (bCancel) { DeleteWithRetry(O.ZipFile); Fail(TEXT("cancelled; the partial zip was deleted")); return false; }
	if (Code != 0)
	{
		for (const FString& L : TarErrors) Say(TEXT("  tar: ") + L);
		Fail(FString::Printf(TEXT("tar.exe stopped with code %d"), Code));
		return false;
	}
	DoneBytes = TotalBytes.load();
	DoneFiles = TotalFiles.load();

	// 4. nothing missed: the archive is listed and the files are counted against the list
	Phase = static_cast<int32>(EPhase::Checking);
	int32 InZip = 0;
	const int32 ListCode = RunTar(FString::Printf(TEXT("-t -f \"%s\""), *O.ZipFile), O.RootDir, [&](const FString& Line) { if (!Line.EndsWith(TEXT("/"))) ++InZip; });
	if (ListCode != 0) { Fail(FString::Printf(TEXT("the finished zip could not be listed (tar.exe code %d)"), ListCode)); return false; }
	if (InZip != Entries.Num()) { Fail(FString::Printf(TEXT("the zip holds %d files, the project has %d: something is missing, do not hand it over"), InZip, Entries.Num())); return false; }

	ZipBytes = IFileManager::Get().FileSize(*O.ZipFile);
	Seconds = FPlatformTime::Seconds() - StartedAt.load();
	{
		FScopeLock L(&Lock);
		Result = O.ZipFile;
		Lines.Add(FString::Printf(TEXT("DONE: %s (%s) in %s; the archive was listed again and holds all %d files of the list"), *O.ZipFile, *Gb(ZipBytes), *Duration(Seconds), InZip));
	}
	return true;
}

TOptional<float> FHtsProjectZip::Progress() const
{
	const EPhase P = static_cast<EPhase>(Phase.load());
	if (P == EPhase::Done) return bOk ? 1.0f : 0.0f;
	if (P == EPhase::Zipping && TotalBytes.load() > 0) return static_cast<float>(static_cast<double>(DoneBytes.load()) / static_cast<double>(TotalBytes.load()));
	if (P == EPhase::Idle) return 0.0f;
	return TOptional<float>();
}

FString FHtsProjectZip::Status() const
{
	const EPhase P = static_cast<EPhase>(Phase.load());
	switch (P)
	{
	case EPhase::Idle: return TEXT("Create project zip writes the whole project (everything the engine does not rebuild) into one zip and checks that nothing is missing.");
	case EPhase::Counting: return FString::Printf(TEXT("Counting the files of the project... %d found"), Found.load());
	case EPhase::Zipping:
	{
		const double Elapsed = FMath::Max(0.5, FPlatformTime::Seconds() - ZipStartedAt.load());
		const double Done = static_cast<double>(DoneBytes.load()), Total = static_cast<double>(FMath::Max<int64>(1, TotalBytes.load()));
		const double Rate = Done / Elapsed;
		return FString::Printf(TEXT("Zipping: %s of %s (%.0f %%), %d of %d files, %.0f MB/s, about %s left"), *Gb(DoneBytes.load()), *Gb(TotalBytes.load()), 100.0 * Done / Total, DoneFiles.load(), TotalFiles.load(), Rate / 1048576.0,
			(Rate > 1.0 && Elapsed > 3.0) ? *Duration((Total - Done) / Rate) : TEXT("?"));
	}
	case EPhase::Checking: return TEXT("Checking the finished zip: listing it and counting the files against the project...");
	case EPhase::Done:
	{
		FScopeLock L(&Lock);
		if (bOk) return FString::Printf(TEXT("Done: %s (%s, %d files checked, %s)"), *Result, *Gb(ZipBytes), TotalFiles.load(), *Duration(Seconds));
		return TEXT("Failed: ") + Error;
	}
	}
	return FString();
}

FString FHtsProjectZip::ResultFile() const
{
	FScopeLock L(&Lock);
	return Result;
}

FString FHtsProjectZip::Report() const
{
	FScopeLock L(&Lock);
	return FString::Join(Lines, TEXT("\n"));
}
