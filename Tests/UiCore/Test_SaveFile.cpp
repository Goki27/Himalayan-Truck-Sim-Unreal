#include "HtsTest.h"

#include <string>

#include "FakeFs.h"
#include "TestSupport.h"
#include "UI/Core/HtsUiFile.h"

using namespace HtsUi;
using namespace HtsUiTest;

namespace
{
	bool IsGood(const std::string& T) { return T.rfind("GOOD", 0) == 0; }   // a "valid" text starts with GOOD
}

HTS_TEST(SaveFile_RoundTrip)
{
	MemFs Fs;
	const SaveResult S = SaveTextSafely(Fs, "a/save.json", "GOOD one", 2, IsGood);
	HTS_CHECK(S.bOk);
	HTS_CHECK(!Fs.Exists("a/save.json.tmp"));                // no leftover
	const LoadResult L = LoadTextSafely(Fs, "a/save.json", IsGood);
	HTS_CHECK(L.bOk); HTS_CHECK(L.Source == LoadSource::Main); HTS_CHECK_EQ(L.Text, std::string("GOOD one"));
}

HTS_TEST(SaveFile_KeepsTwoBackups)
{
	MemFs Fs;
	for (const char* T : { "GOOD 1", "GOOD 2", "GOOD 3", "GOOD 4" }) HTS_CHECK(SaveTextSafely(Fs, "s", T, 2, IsGood).bOk);
	HTS_CHECK_EQ(Fs.Files["s"], std::string("GOOD 4"));
	HTS_CHECK_EQ(Fs.Files["s.bak1"], std::string("GOOD 3"));
	HTS_CHECK_EQ(Fs.Files["s.bak2"], std::string("GOOD 2"));
	HTS_CHECK(!Fs.Exists("s.bak3"));
	MemFs None;
	for (const char* T : { "GOOD 1", "GOOD 2" }) HTS_CHECK(SaveTextSafely(None, "s", T, 0, IsGood).bOk);
	HTS_CHECK(!None.Exists("s.bak1"));                       // Keep = 0: no backups at all
}

HTS_TEST(SaveFile_DiskFullInTheMiddleLeavesTheOldFile)
{
	MemFs Fs;
	HTS_REQUIRE(SaveTextSafely(Fs, "s", "GOOD old data of the career", 2, IsGood).bOk);
	Fs.bDiskFull = true;
	const SaveResult S = SaveTextSafely(Fs, "s", "GOOD new data that does not fit", 2, IsGood);
	HTS_CHECK(!S.bOk); HTS_CHECK(!S.Error.empty());
	HTS_CHECK_EQ(Fs.Files["s"], std::string("GOOD old data of the career"));   // the old file is intact
	HTS_CHECK(!Fs.Exists("s.tmp"));                                            // the half-written file is gone
	Fs.bDiskFull = false;
	HTS_CHECK(SaveTextSafely(Fs, "s", "GOOD after the disk was cleaned", 2, IsGood).bOk);   // and saving works again
}

HTS_TEST(SaveFile_DataChangedOnTheWayIsRefused)
{
	MemFs Fs;
	HTS_REQUIRE(SaveTextSafely(Fs, "s", "GOOD fine", 2, IsGood).bOk);
	Fs.bCorruptWrites = true;                                // the disk says OK and stores something else
	const SaveResult S = SaveTextSafely(Fs, "s", "GOOD never stored right", 2, IsGood);
	HTS_CHECK(!S.bOk);
	HTS_CHECK_EQ(Fs.Files["s"], std::string("GOOD fine"));
}

HTS_TEST(SaveFile_RenameFailureLeavesTheOldFile)
{
	MemFs Fs;
	HTS_REQUIRE(SaveTextSafely(Fs, "s", "GOOD fine", 2, IsGood).bOk);
	Fs.bFailRename = true;
	const SaveResult S = SaveTextSafely(Fs, "s", "GOOD newer", 2, IsGood);
	HTS_CHECK(!S.bOk);
	HTS_CHECK_EQ(Fs.Files["s"], std::string("GOOD fine"));
	HTS_CHECK(!Fs.Exists("s.tmp"));
}

HTS_TEST(SaveFile_LockedFileIsAnErrorNotACrash)
{
	MemFs Fs;
	HTS_REQUIRE(SaveTextSafely(Fs, "s", "GOOD fine", 2, IsGood).bOk);
	Fs.Locked.insert("s");                                   // an antivirus or a second game holds it
	const SaveResult S = SaveTextSafely(Fs, "s", "GOOD newer", 2, IsGood);
	HTS_CHECK(!S.bOk); HTS_CHECK(!S.Error.empty());
	HTS_CHECK_EQ(Fs.Files["s"], std::string("GOOD fine"));
	Fs.Locked.clear();
	Fs.Locked.insert("s.bak1");                              // a locked backup does not stop the save, it is a warning
	const SaveResult S2 = SaveTextSafely(Fs, "s", "GOOD newest", 2, IsGood);
	HTS_CHECK(S2.bOk); HTS_CHECK(!S2.Warnings.empty());
	HTS_CHECK_EQ(Fs.Files["s"], std::string("GOOD newest"));
}

HTS_TEST(SaveFile_DamagedMainFallsBackToTheBackupAndIsKept)
{
	MemFs Fs;
	HTS_REQUIRE(SaveTextSafely(Fs, "s", "GOOD 1", 2, IsGood).bOk);
	HTS_REQUIRE(SaveTextSafely(Fs, "s", "GOOD 2", 2, IsGood).bOk);
	Fs.Files["s"] = "garbage \x01\x02";                      // a crash, a bad sector, an editor that saved rubbish
	const LoadResult L = LoadTextSafely(Fs, "s", IsGood);
	HTS_CHECK(L.bOk); HTS_CHECK(L.Source == LoadSource::Backup1); HTS_CHECK_EQ(L.Text, std::string("GOOD 1"));
	HTS_CHECK(!L.Notes.empty());
	HTS_CHECK_EQ(Fs.Files["s.damaged"], std::string("garbage \x01\x02"));   // kept for support
	// the next save must not push the damaged file over the good backup
	HTS_REQUIRE(SaveTextSafely(Fs, "s", "GOOD 3", 2, IsGood).bOk);
	HTS_CHECK_EQ(Fs.Files["s.bak1"], std::string("GOOD 1"));
	HTS_CHECK_EQ(Fs.Files["s"], std::string("GOOD 3"));
}

HTS_TEST(SaveFile_EverythingDamagedOrMissing)
{
	MemFs Fs;
	LoadResult L = LoadTextSafely(Fs, "s", IsGood);           // nothing at all: the first start
	HTS_CHECK(!L.bOk); HTS_CHECK(L.Source == LoadSource::None); HTS_CHECK(L.Notes.empty());
	Fs.Files["s"] = "bad"; Fs.Files["s.bak1"] = "bad"; Fs.Files["s.bak2"] = "bad";
	L = LoadTextSafely(Fs, "s", IsGood);
	HTS_CHECK(!L.bOk); HTS_CHECK_EQ(L.Notes.size(), size_t(3));
	Fs.bFailRead = true;                                      // unreadable disk
	L = LoadTextSafely(Fs, "s", IsGood);
	HTS_CHECK(!L.bOk);
	Fs.bFailRead = false;
	Fs.Files["s.bak2"] = "GOOD old backup";                    // only the oldest backup survives
	L = LoadTextSafely(Fs, "s", IsGood);
	HTS_CHECK(L.bOk); HTS_CHECK(L.Source == LoadSource::Backup2);
}

HTS_TEST(SaveFile_StaleTmpFromACrashIsIgnoredAndReplaced)
{
	MemFs Fs;
	HTS_REQUIRE(SaveTextSafely(Fs, "s", "GOOD 1", 2, IsGood).bOk);
	Fs.Files["s.tmp"] = "GOOD half writt";                    // the game was killed between write and rename
	LoadResult L = LoadTextSafely(Fs, "s", IsGood);
	HTS_CHECK(L.bOk); HTS_CHECK_EQ(L.Text, std::string("GOOD 1"));
	HTS_CHECK(SaveTextSafely(Fs, "s", "GOOD 2", 2, IsGood).bOk);
	HTS_CHECK(!Fs.Exists("s.tmp"));
}

HTS_TEST(SaveFile_NoValidatorMeansEveryTextCounts_EmptyAndHuge)
{
	MemFs Fs;
	HTS_CHECK(SaveTextSafely(Fs, "e", "").bOk);
	LoadResult L = LoadTextSafely(Fs, "e");
	HTS_CHECK(L.bOk); HTS_CHECK(L.Text.empty());
	const std::string Big(20 * 1024 * 1024, 'q');
	HTS_CHECK(SaveTextSafely(Fs, "big", Big).bOk);
	L = LoadTextSafely(Fs, "big");
	HTS_CHECK(L.bOk); HTS_CHECK_EQ(L.Text.size(), Big.size());
}

HTS_TEST(SaveFile_RealDiskWithSpacesAndHindiInThePath)
{
	const std::string Dir = FreshFolder("savefile");
	DiskFs Fs;
	const std::string Path = Dir + "/मेरा करियर/slot 1.json";
	HTS_REQUIRE(SaveTextSafely(Fs, Path, "GOOD disk one", 2, IsGood).bOk);
	HTS_REQUIRE(SaveTextSafely(Fs, Path, "GOOD disk two", 2, IsGood).bOk);
	LoadResult L = LoadTextSafely(Fs, Path, IsGood);
	HTS_CHECK(L.bOk); HTS_CHECK_EQ(L.Text, std::string("GOOD disk two"));
	HTS_CHECK(Fs.Exists(Path + ".bak1"));
	HTS_CHECK(!Fs.Exists(Path + ".tmp"));
	Fs.Write(Path, "damaged on disk");
	L = LoadTextSafely(Fs, Path, IsGood);
	HTS_CHECK(L.bOk); HTS_CHECK(L.Source == LoadSource::Backup1);
}
