#include "HtsTest.h"

#include <string>

#include "UI/Core/HtsUiStart.h"

using namespace HtsUi;

HTS_TEST(Start_TheMenuIsTheDefault)
{
	HTS_CHECK(ShouldStartFrontEnd(true, false, ""));
	HTS_CHECK(ShouldStartFrontEnd(true, false, R"({"x": 1, "y": 2, "yaw": 90, "cargo": 5})"));   // the old drive arguments (a spawn spot) do not mean a scripted drive
}

HTS_TEST(Start_TheSwitchesTurnTheMenuOff)
{
	HTS_CHECK(!ShouldStartFrontEnd(true, true, ""));                                            // -HtsDirectDrive
	HTS_CHECK(!ShouldStartFrontEnd(false, false, ""));                                          // hts.Ui.FrontEnd 0
}

HTS_TEST(Start_AScriptARouteOrKeysInTheDriveArgumentsMeanAScriptedDrive)
{
	HTS_CHECK(!ShouldStartFrontEnd(true, false, R"({"script": [{"t": 1, "key": "W"}]})"));
	HTS_CHECK(!ShouldStartFrontEnd(true, false, R"({"route": {"from": "a", "to": "b"}})"));
	HTS_CHECK(!ShouldStartFrontEnd(true, false, R"({"keys": ["W", "E"]})"));
	HTS_CHECK(!ShouldStartFrontEnd(true, false, R"({"script": "drive_test.json"})"));
	// an empty entry is no script
	HTS_CHECK(ShouldStartFrontEnd(true, false, R"({"script": [], "route": {}, "keys": ""})"));
	HTS_CHECK(ShouldStartFrontEnd(true, false, R"({"script": null})"));
}

HTS_TEST(Start_TheExplicitFrontEndKeyWinsOverEverything)
{
	HTS_CHECK(!ShouldStartFrontEnd(true, false, R"({"front_end": false})"));
	HTS_CHECK(ShouldStartFrontEnd(true, true, R"({"front_end": true})"));                      // a recorded menu run on an editor that started with -HtsDirectDrive
	HTS_CHECK(ShouldStartFrontEnd(false, true, R"({"front_end": true, "script": [1]})"));
	HTS_CHECK(!ShouldStartFrontEnd(true, false, R"({"front_end": false, "x": 3})"));
	// not a boolean: ignored
	HTS_CHECK(ShouldStartFrontEnd(true, false, R"({"front_end": "yes"})"));
	HTS_CHECK(!ShouldStartFrontEnd(true, true, R"({"front_end": 1})"));
}

HTS_TEST(Start_BrokenDriveArgumentsAreIgnored)
{
	for (const char* Text : { "not json", "{", "[1, 2]", "null", "42", "\"front_end\"", "{\"front_end\": }" })
	{
		HTS_CHECK_MSG(ShouldStartFrontEnd(true, false, Text), std::string("a broken file does not switch the menu off: ") + Text);
		HTS_CHECK_MSG(!ShouldStartFrontEnd(true, true, Text), std::string("the switch still works: ") + Text);
	}
	HTS_CHECK(ShouldStartFrontEnd(true, false, std::string(200000, '{')));                       // huge, hostile: no crash
}
