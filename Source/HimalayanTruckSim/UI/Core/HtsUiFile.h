// Saving a text file so that a crash, a full disk or a damaged file never costs the player's progress (T2, H3 of Docs/Research/PLAYER_WANTS_TRUCK_SIMS.md): settings, profiles and career saves all go through here.
// The disk is behind a small interface (IFileSystem): the game gives it the engine's file manager, the tests give it a memory file system that can fail on purpose and a real folder. Plain C++.
//   Save:  write NAME.tmp, read it back and compare, copy the old NAME to NAME.bak1 (after .bak1 moved to .bak2) only when the old file is itself valid, then replace NAME by the .tmp in one rename. NAME is never missing and never half written.
//   Load:  NAME when the validator accepts it, else NAME.bak1, else NAME.bak2; a damaged NAME is kept as NAME.damaged for support.
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace HtsUi
{
	class IFileSystem
	{
	public:
		virtual ~IFileSystem() = default;
		/** The whole file; false when it does not exist or cannot be read. */
		virtual bool Read(const std::string& Path, std::string& Out) = 0;
		/** Writes (and replaces) a file, making its folder when needed; false on any failure (the file may then be partial). */
		virtual bool Write(const std::string& Path, const std::string& Data) = 0;
		/** Moves From onto To, replacing To; false on failure (nothing changed then). */
		virtual bool Rename(const std::string& From, const std::string& To) = 0;
		virtual bool Remove(const std::string& Path) = 0;
		virtual bool Exists(const std::string& Path) = 0;
	};

	using TextValidator = std::function<bool(const std::string&)>;

	struct SaveResult
	{
		bool bOk = false;
		std::string Error;                 // plain words, set when !bOk
		std::vector<std::string> Warnings; // the save worked but something around it did not (a backup could not be written)
	};

	enum class LoadSource { None, Main, Backup1, Backup2 };

	struct LoadResult
	{
		bool bOk = false;
		LoadSource Source = LoadSource::None;
		std::string Text;
		std::vector<std::string> Notes;    // what was wrong with the files that were not used
	};

	/** Keep = number of backups (0 to 2). Validate (may be empty = every text is valid) decides whether the existing file is worth keeping as a backup. */
	SaveResult SaveTextSafely(IFileSystem& Fs, const std::string& Path, const std::string& Text, int Keep = 2, const TextValidator& Validate = TextValidator());
	LoadResult LoadTextSafely(IFileSystem& Fs, const std::string& Path, const TextValidator& Validate = TextValidator(), int Keep = 2);
}
