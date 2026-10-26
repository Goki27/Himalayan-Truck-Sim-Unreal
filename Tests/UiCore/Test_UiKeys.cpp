#include "HtsTest.h"

#include <filesystem>
#include <set>
#include <string>

#include "TestSupport.h"
#include "UI/Core/HtsUiStrings.h"

using namespace HtsUi;

namespace
{
	/** Every string literal that looks like a text key: dotted lower-case words whose first word is the first word of a key of the table ("settings.audio.master"). File names like "settings.json" are not keys. */
	void CollectKeys(const std::string& Text, const std::set<std::string>& Prefixes, std::set<std::string>& Out)
	{
		size_t At = 0;
		while ((At = Text.find('"', At)) != std::string::npos)
		{
			const size_t End = Text.find('"', At + 1);
			if (End == std::string::npos) break;
			const std::string Lit = Text.substr(At + 1, End - At - 1);
			At = End + 1;
			const size_t Dot = Lit.find('.');
			if (Dot == std::string::npos || Dot == 0 || Lit.size() > 80) continue;
			bool bOk = true;
			for (const char C : Lit) if (!((C >= 'a' && C <= 'z') || (C >= '0' && C <= '9') || C == '_' || C == '.')) { bOk = false; break; }
			if (!bOk || Lit.back() == '.' || Prefixes.count(Lit.substr(0, Dot)) == 0) continue;
			const std::string Ext = Lit.substr(Lit.rfind('.') + 1);
			if (Ext == "json" || Ext == "txt" || Ext == "cpp" || Ext == "h") continue;
			Out.insert(Lit);
		}
	}
}

HTS_TEST(Screens_EveryTextKeyTheScreensAskForIsInTheTable)
{
	StringTable T;
	std::string Err;
	HTS_REQUIRE(T.Load(HtsUiTest::MustReadProjectFile("Data/Ui/strings.json"), Err));
	std::set<std::string> Prefixes;
	for (const std::string& K : T.Keys()) Prefixes.insert(K.substr(0, K.find('.')));
	std::set<std::string> Keys;
	int Files = 0;
	std::error_code Ec;
	for (const auto& Entry : std::filesystem::directory_iterator(HtsUiTest::ProjectFile("Source/HimalayanTruckSim/UI"), Ec))
	{
		const std::string Name = Entry.path().filename().string();
		const bool bScreen = Name.rfind("SHts", 0) == 0 || Name.rfind("HtsUiSubsystem", 0) == 0;
		if (Entry.path().extension() != ".cpp" || !bScreen) continue;
		if (Name.find("WorldMap") != std::string::npos) continue;   // the world map screen has its own English texts (WORLD_MAP.md)
		std::string Text;
		if (!HtsUiTest::ReadWholeFile(Entry.path().string(), Text)) continue;
		++Files;
		CollectKeys(Text, Prefixes, Keys);
	}
	HTS_CHECK_MSG(Files >= 4, "the screens' source files were not found");
	HTS_CHECK_MSG(Keys.size() >= 20, "found only " + std::to_string(Keys.size()) + " keys in the screens");
	for (const std::string& K : Keys) HTS_CHECK_MSG(T.Has(K), "a screen asks for a text that is not in Data/Ui/strings.json: " + K);
}
