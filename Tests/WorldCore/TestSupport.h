#pragma once

// Shared by the world core tests: reading the project's own data files (--set project=<project folder>, run_tests.bat passes it) and a loaded world with its rule book.

#include <cstdio>
#include <string>

#include "HtsTest.h"
#include "World/Core/HtsWorldData.h"
#include "World/Core/HtsWorldProgress.h"

namespace HtsWorldTest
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
	/** R1d: the start areas drawn as pins (a 1:1 variant of a pinned town's start is listed, not pinned). */
	inline size_t PinnedAreas(const HtsWorld::WorldMap& W) { size_t N = 0; for (const HtsWorld::StartArea& A : W.Areas) N += A.bPin ? 1 : 0; return N; }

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

	struct LoadedWorld
	{
		HtsWorld::WorldMap World;
		HtsWorld::RuleBook Rules;
	};

	/** Data/World/world_map.json, its outline file and progress_rules.json exactly as the game loads them. */
	inline LoadedWorld MustLoadWorld(bool bWithOutline = true)
	{
		LoadedWorld L;
		std::string Error;
		if (!HtsWorld::LoadWorldMap(MustReadProjectFile("Data/World/world_map.json"), L.World, Error))
		{
			HtsTest::Report(__FILE__, __LINE__, "world_map.json does not load: " + Error);
			throw HtsTest::Abort();
		}
		if (!L.Rules.Load(MustReadProjectFile("Data/World/progress_rules.json"), Error))
		{
			HtsTest::Report(__FILE__, __LINE__, "progress_rules.json does not load: " + Error);
			throw HtsTest::Abort();
		}
		if (bWithOutline && !HtsWorld::LoadOutline(L.World, MustReadProjectFile(L.World.OutlineFile), Error))
		{
			HtsTest::Report(__FILE__, __LINE__, "the outline file " + L.World.OutlineFile + " does not load: " + Error);
			throw HtsTest::Abort();
		}
		return L;
	}
}
