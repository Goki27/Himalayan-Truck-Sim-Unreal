#pragma once

// File systems for the UI core tests: a memory one that can fail on purpose (disk full in the middle of a write, a locked file, a rename that fails, data that changes on the way) and a real folder.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <system_error>

#include "UI/Core/HtsUiFile.h"

namespace HtsUiTest
{
	class MemFs : public HtsUi::IFileSystem
	{
	public:
		std::map<std::string, std::string> Files;
		std::set<std::string> Locked;          // paths that can be read but not written, renamed over or removed
		bool bDiskFull = false;                // a write stores only the first half of the data and fails
		bool bCorruptWrites = false;           // a write "succeeds" but stores the data with one byte changed
		bool bFailRename = false;
		bool bFailRead = false;
		int Writes = 0, Renames = 0;

		bool Read(const std::string& Path, std::string& Out) override
		{
			const auto It = Files.find(Path);
			if (bFailRead || It == Files.end()) return false;
			Out = It->second;
			return true;
		}
		bool Write(const std::string& Path, const std::string& Data) override
		{
			++Writes;
			if (Locked.count(Path)) return false;
			if (bDiskFull) { Files[Path] = Data.substr(0, Data.size() / 2); return false; }
			Files[Path] = Data;
			if (bCorruptWrites && !Data.empty()) Files[Path][Data.size() / 2] ^= 0x55;
			return true;
		}
		bool Rename(const std::string& From, const std::string& To) override
		{
			++Renames;
			if (bFailRename || Locked.count(To) || Locked.count(From)) return false;
			const auto It = Files.find(From);
			if (It == Files.end()) return false;
			Files[To] = It->second;
			Files.erase(From);
			return true;
		}
		bool Remove(const std::string& Path) override
		{
			if (Locked.count(Path)) return false;
			return Files.erase(Path) != 0;
		}
		bool Exists(const std::string& Path) override { return Files.count(Path) != 0; }
	};

	/** The real disk (std::filesystem with error codes, no exceptions): the integration tests save into a folder under D:. Paths are UTF-8 (Windows: converted to wide). */
	class DiskFs : public HtsUi::IFileSystem
	{
	public:
		static std::filesystem::path Wide(const std::string& Utf8)
		{
			if (Utf8.empty()) return std::filesystem::path();
			const int N = MultiByteToWideChar(CP_UTF8, 0, Utf8.data(), static_cast<int>(Utf8.size()), nullptr, 0);
			std::wstring W(static_cast<size_t>(N), L'\0');
			MultiByteToWideChar(CP_UTF8, 0, Utf8.data(), static_cast<int>(Utf8.size()), W.data(), N);
			return std::filesystem::path(W);
		}
		bool Read(const std::string& Path, std::string& Out) override
		{
			std::FILE* F = _wfopen(Wide(Path).c_str(), L"rb");
			if (!F) return false;
			Out.clear();
			char Buf[1 << 16];
			size_t N;
			while ((N = std::fread(Buf, 1, sizeof(Buf), F)) > 0) Out.append(Buf, N);
			std::fclose(F);
			return true;
		}
		bool Write(const std::string& Path, const std::string& Data) override
		{
			std::error_code Ec;
			const std::filesystem::path P = Wide(Path);
			if (P.has_parent_path()) std::filesystem::create_directories(P.parent_path(), Ec);
			std::FILE* F = _wfopen(P.c_str(), L"wb");
			if (!F) return false;
			const size_t N = std::fwrite(Data.data(), 1, Data.size(), F);
			const bool bClosed = std::fclose(F) == 0;
			return N == Data.size() && bClosed;
		}
		bool Rename(const std::string& From, const std::string& To) override
		{
			std::error_code Ec;
			std::filesystem::rename(Wide(From), Wide(To), Ec);   // replaces an existing file on Windows
			return !Ec;
		}
		bool Remove(const std::string& Path) override
		{
			std::error_code Ec;
			return std::filesystem::remove(Wide(Path), Ec) && !Ec;
		}
		bool Exists(const std::string& Path) override
		{
			std::error_code Ec;
			return std::filesystem::exists(Wide(Path), Ec);
		}
	};
}
