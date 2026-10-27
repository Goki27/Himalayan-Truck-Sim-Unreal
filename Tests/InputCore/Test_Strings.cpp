#include "HtsTest.h"

#include <cstdio>
#include <set>
#include <string>

#include "World/Core/HtsWorldJson.h"

namespace
{
	std::string ReadAll(const std::string& Path)
	{
		std::string Text;
		if (std::FILE* F = std::fopen(Path.c_str(), "rb"))
		{
			char Buf[8192];
			size_t N;
			while ((N = std::fread(Buf, 1, sizeof(Buf), F)) > 0) Text.append(Buf, N);
			std::fclose(F);
		}
		return Text;
	}

	std::set<std::string> Args(const std::string& S)
	{
		std::set<std::string> Out;
		for (size_t I = 0; I < S.size(); ++I)
		{
			if (S[I] == '{' && I + 2 < S.size() && S[I + 1] >= '0' && S[I + 1] <= '9' && S[I + 2] == '}') Out.insert(S.substr(I, 3));
		}
		return Out;
	}
}

HTS_TEST(Strings_EveryInputTextHasBothLanguagesAndTheSameArguments)
{
	HtsWorld::Json Root;
	std::string Error;
	const std::string Text = ReadAll(HtsTest::Setting("project") + "/Data/Input/input_strings.json");
	HTS_REQUIRE(!Text.empty());
	HTS_REQUIRE(HtsWorld::ParseJson(Text, Root, Error));
	const HtsWorld::Json* S = Root.Find("strings");
	HTS_REQUIRE(S && S->IsObject());
	HTS_CHECK(S->Keys.size() >= 60);
	for (size_t I = 0; I < S->Keys.size(); ++I)
	{
		const std::string& Key = S->Keys[I];
		HTS_CHECK_MSG(Key.rfind("input.", 0) == 0, Key);
		const HtsWorld::Json& E = S->Items[I];
		const std::string En = E.StringOr("en"), Hi = E.StringOr("hi");
		HTS_CHECK_MSG(!En.empty() && !Hi.empty(), Key);
		HTS_CHECK_MSG(Args(En) == Args(Hi), Key + ": the arguments of the two texts differ");
		// no brand word in a text the player reads
		std::string Low = En;
		for (char& C : Low) C = static_cast<char>(std::tolower(static_cast<unsigned char>(C)));
		for (const char* Brand : { "logitech", "thrustmaster", "fanatec", "moza", "xbox", "playstation", "nintendo", "sony", "steam" })
			HTS_CHECK_MSG(Low.find(Brand) == std::string::npos, Key + ": " + Brand);
		// the Hindi text must contain Devanagari (the first byte of a Devanagari letter in UTF-8 is 0xE0), unless it is only an argument
		bool bDevanagari = false;
		for (const char C : Hi) if (static_cast<unsigned char>(C) == 0xE0) bDevanagari = true;
		HTS_CHECK_MSG(bDevanagari || Hi == "{0}", Key + ": the Hindi text has no Devanagari");
	}
}

HTS_TEST(Strings_KeysAreUniqueAndLowerCase)
{
	HtsWorld::Json Root;
	std::string Error;
	HTS_REQUIRE(HtsWorld::ParseJson(ReadAll(HtsTest::Setting("project") + "/Data/Input/input_strings.json"), Root, Error));
	const HtsWorld::Json* S = Root.Find("strings");
	HTS_REQUIRE(S);
	std::set<std::string> Seen;
	for (const std::string& Key : S->Keys)
	{
		HTS_CHECK_MSG(Seen.insert(Key).second, Key + " is twice in the table");
		for (const char C : Key) HTS_CHECK_MSG((C >= 'a' && C <= 'z') || (C >= '0' && C <= '9') || C == '_' || C == '.', Key);
	}
}

HTS_TEST(Strings_KindNamesMatchTheDeviceDatabase)
{
	// the English text of each input.kind.* key is the generic name of the data file, so the translated screen and the file never drift apart
	HtsWorld::Json Strings, Db;
	std::string Error;
	HTS_REQUIRE(HtsWorld::ParseJson(ReadAll(HtsTest::Setting("project") + "/Data/Input/input_strings.json"), Strings, Error));
	HTS_REQUIRE(HtsWorld::ParseJson(ReadAll(HtsTest::Setting("project") + "/Data/Input/device_profiles.json"), Db, Error));
	const HtsWorld::Json* S = Strings.Find("strings");
	const HtsWorld::Json* G = Db.Find("generic");
	HTS_REQUIRE(S && G && G->IsArray());
	for (const HtsWorld::Json& Row : G->Items)
	{
		const std::string Kind = Row.StringOr("kind");
		const HtsWorld::Json* E = S->Find("input.kind." + Kind);
		HTS_CHECK_MSG(E != nullptr, Kind);
		if (E) HTS_CHECK_EQ(E->StringOr("en"), Row.StringOr("name"));
	}
}
