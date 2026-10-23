#pragma once

#include "CoreMinimal.h"
#include <atomic>

/** What goes into the zip and where it goes. */
struct FHtsZipOptions
{
	FString RootDir;                  // the folder to zip (the project folder)
	FString ZipFile;                  // the archive to write
	bool bIncludeBinaries = false;    // the built code of the project and the plugins (Binaries): the team builds it again, the sources are in
	bool bIncludeGit = false;         // the .git folder (history and the LFS store: many GB)
	bool bIncludeSaved = false;       // Saved: logs, autosaves, crash dumps
	bool bStoreOnly = false;          // no compression: much faster, the packs are compressed already
};

/**
 * The whole project as one zip, with a progress that can be shown (the "Create project zip" button of the HTS World Generator panel and -Task=ZipProject).
 * It counts the files first (everything except what the engine rebuilds: Intermediate, DerivedDataCache, Binaries, Saved, .git, solution files), checks the free space,
 * hands the list to the tar.exe that Windows ships (it writes zip files, also over 4 GB), follows its output file by file for the progress, and at the end lists the archive
 * and compares the number of files with the list, so that nothing is missed.
 */
class FHtsProjectZip : public TSharedFromThis<FHtsProjectZip>
{
public:
	/** <Folder>/<ProjectName>_<yyyy-MM-dd_HH-mm>.zip */
	static FString DefaultZipFile(const FString& Folder);

	/** Starts the work on its own thread. */
	void Start(const FHtsZipOptions& Options);
	/** The work on the calling thread (the commandlet). True when the archive is written and checked. */
	bool Run(const FHtsZipOptions& Options);
	void Cancel() { bCancel = true; }

	bool IsRunning() const { return bRunning; }
	bool IsDone() const { return bDone; }
	bool Succeeded() const { return bOk; }
	/** 0..1 while the files are zipped, unset (marquee) while they are counted or checked. */
	TOptional<float> Progress() const;
	/** One line for the panel. */
	FString Status() const;
	FString ResultFile() const;
	/** Several lines: what is in, what is left out, what was checked. */
	FString Report() const;

private:
	struct FEntry { FString Rel; int64 Size = 0; };
	enum class EPhase : int32 { Idle, Counting, Zipping, Checking, Done };

	bool Work(const FHtsZipOptions& Options);
	void Scan(const FHtsZipOptions& O, const FString& Abs, const FString& Rel, TArray<FEntry>& Out);
	bool Skip(const FHtsZipOptions& O, const FString& Rel, bool bDir, const FString& AbsPath) const;
	int32 RunTar(const FString& Args, const FString& WorkDir, TFunctionRef<void(const FString&)> OnLine);
	void Fail(const FString& Message);
	void Say(const FString& Line);

	std::atomic<bool> bRunning{ false };
	std::atomic<bool> bDone{ false };
	std::atomic<bool> bCancel{ false };
	std::atomic<bool> bOk{ false };
	std::atomic<int32> Phase{ static_cast<int32>(EPhase::Idle) };
	std::atomic<int64> TotalBytes{ 0 };
	std::atomic<int64> DoneBytes{ 0 };
	std::atomic<int32> TotalFiles{ 0 };
	std::atomic<int32> DoneFiles{ 0 };
	std::atomic<int32> Found{ 0 };
	std::atomic<double> StartedAt{ 0.0 };
	std::atomic<double> ZipStartedAt{ 0.0 };
	mutable FCriticalSection Lock;
	FString Error, Result;
	TArray<FString> Lines;
	FString WrittenZip;                 // the archive this run has started to write: deleted again when the run fails
	int64 ZipBytes = 0;
	double Seconds = 0.0;
};
