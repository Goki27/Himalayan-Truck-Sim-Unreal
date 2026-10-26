#pragma once

// Shared by the UI core tests: reading the project's own data files (--set project=<project folder>, run_tests.bat passes it), a temp folder under D: and a real-disk file system for the save tests.

#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>

#include "HtsTest.h"

namespace HtsUiTest
{
	inline bool ReadWholeFile(const std::string& Path, std::string& Out)
	{
		std::FILE* F = std::fopen(Path.c_str(), "rb");
		if (!F) return false;
		Out.clear();
		char Buf[1 << 16];
		size_t N;
		while ((N = std::fread(Buf, 1, sizeof(Buf), F)) > 0) Out.append(Buf, N);
		std::fclose(F);
		return true;
	}

	inline std::string ProjectFile(const std::string& Relative)
	{
		return HtsTest::Setting("project", ".") + "/" + Relative;
	}

	/** The text of a file of the project; the test stops when it is missing. */
	inline std::string MustReadProjectFile(const std::string& Relative)
	{
		std::string Text;
		if (!ReadWholeFile(ProjectFile(Relative), Text))
		{
			HtsTest::Report(__FILE__, __LINE__, "cannot read " + ProjectFile(Relative));
			throw HtsTest::Abort();
		}
		return Text;
	}

	/** A fresh empty folder for one test, under the test output folder on D: (--set tmp=<folder>, run_tests.bat passes it). */
	inline std::string FreshFolder(const std::string& Name)
	{
		const std::string Root = HtsTest::Setting("tmp", "ui_test_tmp") + "/" + Name;
		std::error_code Ec;
		std::filesystem::remove_all(Root, Ec);
		std::filesystem::create_directories(Root, Ec);
		return Root;
	}
}
