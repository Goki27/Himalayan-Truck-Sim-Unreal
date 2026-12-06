#include "HtsTest.h"

#include <climits>
#include <cmath>
#include <string>

#include "TestSupport.h"
#include "UI/Core/HtsUiStrings.h"
#include "UI/Core/HtsUiSettings.h"

using namespace HtsUi;

namespace
{
	const char* TinyTable()
	{
		return R"({"version":1,"strings":{
			"menu.new":{"en":"New career","hi":"नया करियर"},
			"menu.only_english":{"en":"Only English"},
			"job.pay":{"en":"Pay: {0} for {1}","hi":"भुगतान: {1} के लिए {0}"},
			"msg.braces":{"en":"Use {{0}} like {0}","hi":"{{0}} {0}"}
		}})";
	}
}

HTS_TEST(Strings_LanguageCodes)
{
	Lang L = Lang::En;
	HTS_CHECK(ParseLang("hi", L)); HTS_CHECK(L == Lang::Hi);
	HTS_CHECK(ParseLang("EN-in", L)); HTS_CHECK(L == Lang::En);
	HTS_CHECK(ParseLang("hi_IN", L)); HTS_CHECK(L == Lang::Hi);
	L = Lang::Hi;
	HTS_CHECK(!ParseLang("fr", L)); HTS_CHECK(L == Lang::Hi);   // untouched on failure
	HTS_CHECK(!ParseLang("", L));
	HTS_CHECK_EQ(std::string(LangCode(Lang::Hi)), std::string("hi"));
	HTS_CHECK_EQ(std::string(LangCode(Lang::En)), std::string("en"));
}

HTS_TEST(Strings_LookupAndFallback)
{
	StringTable T;
	std::string Err;
	HTS_REQUIRE(T.Load(TinyTable(), Err));
	HTS_CHECK_EQ(T.Size(), size_t(4));
	HTS_CHECK_EQ(T.Get("menu.new", Lang::En), std::string("New career"));
	HTS_CHECK_EQ(T.Get("menu.new", Lang::Hi), std::string("नया करियर"));
	HTS_CHECK_EQ(T.Get("menu.only_english", Lang::Hi), std::string("Only English"));   // no Hindi: English, never empty
	HTS_CHECK_EQ(T.Get("menu.nope", Lang::En), std::string("!menu.nope!"));             // visible in the UI, not a crash
	HTS_CHECK_EQ(T.Get("", Lang::Hi), std::string("!!"));
	HTS_CHECK(T.Has("menu.new")); HTS_CHECK(!T.Has("menu.nope"));
}

HTS_TEST(Strings_FormatArguments)
{
	StringTable T;
	std::string Err;
	HTS_REQUIRE(T.Load(TinyTable(), Err));
	HTS_CHECK_EQ(T.Format("job.pay", Lang::En, { "Rs 5,000", "Almora" }), std::string("Pay: Rs 5,000 for Almora"));
	HTS_CHECK_EQ(T.Format("job.pay", Lang::Hi, { "Rs 5,000", "Almora" }), std::string("भुगतान: Almora के लिए Rs 5,000"));   // the Hindi order differs: numbered placeholders allow it
	HTS_CHECK_EQ(T.Format("job.pay", Lang::En, { "only one" }), std::string("Pay: only one for {1}"));                  // a missing argument stays visible
	HTS_CHECK_EQ(T.Format("msg.braces", Lang::En, { "x" }), std::string("Use {0} like x"));
	HTS_CHECK_EQ(FormatArgs("{0}{0}{1}", { "a", "b" }), std::string("aab"));
	HTS_CHECK_EQ(FormatArgs("{x} { 0} {", { "a" }), std::string("{x} { 0} {"));                                           // not placeholders: untouched, no crash
	HTS_CHECK_EQ(FormatArgs("{12}", { "a" }), std::string("{12}"));
	HTS_CHECK_EQ(PlaceholderCount("{0} and {2}"), 3);
	HTS_CHECK_EQ(PlaceholderCount("{{0}}"), 0);
	HTS_CHECK_EQ(PlaceholderCount("none"), 0);
}

HTS_TEST(Strings_BadFilesAreRefusedWithAReason)
{
	StringTable T;
	std::string Err;
	HTS_CHECK(!T.Load("", Err)); HTS_CHECK(!Err.empty());
	HTS_CHECK(!T.Load("{\"strings\": [", Err)); HTS_CHECK(Err.find("line") != std::string::npos);
	HTS_CHECK(!T.Load("[1,2]", Err));
	HTS_CHECK(!T.Load("{\"version\":1}", Err));                 // no strings member
	HTS_CHECK_EQ(T.Size(), size_t(0));
	// one broken entry does not take the others down
	HTS_REQUIRE(T.Load(R"({"strings":{"a.b":{"en":"ok"},"c.d":5,"e.f":{"en":3},"g.h":{"hi":"x"}}})", Err));
	HTS_CHECK_EQ(T.Get("a.b", Lang::En), std::string("ok"));
	HTS_CHECK(!T.Problems().empty());
}

HTS_TEST(Strings_ProblemsFindMissingHindiAndMismatchedPlaceholders)
{
	StringTable T;
	std::string Err;
	HTS_REQUIRE(T.Load(TinyTable(), Err));
	const std::vector<std::string> P = T.Problems();
	bool bOnlyEnglish = false;
	for (const std::string& S : P) if (S.find("menu.only_english") != std::string::npos && S.find("hi") != std::string::npos) bOnlyEnglish = true;
	HTS_CHECK(bOnlyEnglish);
	HTS_CHECK_EQ(P.size(), size_t(1));
	HTS_REQUIRE(T.Load(R"({"strings":{"a.b":{"en":"{0} {1}","hi":"{0}"},"c.d":{"en":"","hi":"x"},"Bad Key":{"en":"x","hi":"y"}}})", Err));
	HTS_CHECK_EQ(T.Problems().size(), size_t(3));   // placeholder mismatch, empty English, key that is not dotted lower-case words
}

HTS_TEST(Strings_IndianGrouping)
{
	HTS_CHECK_EQ(GroupIndian(0), std::string("0"));
	HTS_CHECK_EQ(GroupIndian(999), std::string("999"));
	HTS_CHECK_EQ(GroupIndian(1000), std::string("1,000"));
	HTS_CHECK_EQ(GroupIndian(12345), std::string("12,345"));
	HTS_CHECK_EQ(GroupIndian(100000), std::string("1,00,000"));
	HTS_CHECK_EQ(GroupIndian(1234567), std::string("12,34,567"));
	HTS_CHECK_EQ(GroupIndian(-1234567), std::string("-12,34,567"));
	HTS_CHECK_EQ(GroupIndian(LLONG_MIN), std::string("-92,23,37,20,36,85,47,75,808"));   // no overflow at the end of the range
}

HTS_TEST(Strings_RupeesKmAndTime)
{
	HTS_CHECK_EQ(FormatRupees(1234.5, Lang::En, false), std::string("Rs 1,235"));
	HTS_CHECK_EQ(FormatRupees(-0.4, Lang::En, false), std::string("Rs 0"));
	HTS_CHECK_EQ(FormatRupees(-2500, Lang::En, false), std::string("-Rs 2,500"));
	HTS_CHECK_EQ(FormatRupees(NAN, Lang::En, false), std::string("Rs 0"));
	HTS_CHECK_EQ(FormatRupees(1e30, Lang::En, false), FormatRupees(9.0e18, Lang::En, false));   // clamped, never undefined
	HTS_CHECK_EQ(FormatRupees(25000, Lang::Hi, true), std::string("₹ २५,०००"));
	HTS_CHECK_EQ(FormatRupees(25000, Lang::Hi, false), std::string("₹ 25,000"));
	HTS_CHECK_EQ(FormatKm(148.54, Lang::En, false), std::string("149 km"));
	HTS_CHECK_EQ(FormatKm(48.54, Lang::En, false), std::string("48.5 km"));
	HTS_CHECK_EQ(FormatKm(0.0, Lang::En, false), std::string("0.0 km"));
	HTS_CHECK_EQ(FormatKm(48.5, Lang::Hi, true), std::string("४८.५ कि.मी."));
	HTS_CHECK_EQ(FormatDuration(125, Lang::En, false), std::string("2 h 05 min"));
	HTS_CHECK_EQ(FormatDuration(59.4, Lang::En, false), std::string("59 min"));
	HTS_CHECK_EQ(FormatDuration(-3, Lang::En, false), std::string("0 min"));
	HTS_CHECK_EQ(FormatDuration(125, Lang::Hi, true), std::string("२ घं ०५ मि"));
	HTS_CHECK_EQ(ToDevanagariDigits("a1b09"), std::string("a१b०९"));
}

HTS_TEST(Strings_OddAndHugeText)
{
	const std::string Hindi = "नमस्ते हिमालय";   // 13 code points, every letter several bytes
	HTS_CHECK_EQ(Utf8Length(Hindi), size_t(13));
	HTS_CHECK_EQ(TruncateUtf8(Hindi, 13), Hindi);
	const std::string Cut = TruncateUtf8(Hindi, 5);
	HTS_CHECK_EQ(Cut, std::string("नमस्त") + "...");   // never in the middle of a letter
	HTS_CHECK_EQ(Utf8Length(Cut), size_t(8));
	HTS_CHECK_EQ(TruncateUtf8("abc", 0), std::string(""));
	const std::string Broken = std::string("ab\xE0\xA4") + "c";   // a cut-off letter in the middle
	HTS_CHECK(Utf8Length(Broken) >= 3);
	HTS_CHECK(TruncateUtf8(Broken, 10).find("\xEF\xBF\xBD") != std::string::npos);          // replaced by U+FFFD
	const std::string Huge(2'000'000, 'x');
	HTS_CHECK_EQ(Utf8Length(TruncateUtf8(Huge, 40)), size_t(43));
	HTS_CHECK_EQ(CleanPlayerText("  Ra\tm\nesh\x01\x7f  ", 40), std::string("Ra m esh"));
	HTS_CHECK_EQ(CleanPlayerText("\x01\x02", 10), std::string(""));
	HTS_CHECK_EQ(Utf8Length(CleanPlayerText(std::string(500, 'a'), 24)), size_t(24));   // names are cut without dots
}

HTS_TEST(Strings_TheGameTableIsComplete)
{
	StringTable T;
	std::string Err;
	HTS_REQUIRE(T.Load(HtsUiTest::MustReadProjectFile("Data/Ui/strings.json"), Err));
	HTS_CHECK_MSG(T.Size() >= 60, "only " + std::to_string(T.Size()) + " strings");
	for (const std::string& S : T.Problems()) HTS_FAIL(S);
	for (const std::string& K : T.Keys())
	{
		const bool bSame = T.Get(K, Lang::Hi) == T.Get(K, Lang::En);
		const bool bAllowed = K.rfind("brand.", 0) == 0 || K.rfind("unit.", 0) == 0 || T.Get(K, Lang::En).size() <= 3 || K == "menu.continue_hint" || K == "settings.graphics.aa.fxaa" || K == "settings.language.en";   // names and bare arguments are written the same
		HTS_CHECK_MSG(!bSame || bAllowed, "the Hindi text equals the English one for " + K);
	}
}

HTS_TEST(Strings_TheDriveHudTextsExistInBothLanguagesWithTheirArguments)
{
	// the drive HUD (Vehicle/HtsTruckPawn.cpp) asks for these keys; before they existed it showed its English fallback
	StringTable T;
	std::string Err;
	HTS_REQUIRE(T.Load(HtsUiTest::MustReadProjectFile("Data/Ui/strings.json"), Err));
	const struct { const char* Key; int Args; } Wanted[] = { { "hud.air.low", 1 }, { "hud.air.spring", 0 }, { "hud.engine_off", 1 }, { "hud.starting", 0 }, { "hud.handbrake_on", 1 },
		{ "hud.engine_hold", 1 }, { "hud.engine_clutch", 2 }, { "hud.engine_nocatch", 1 }, { "hud.engine_stopping", 0 }, { "hud.clutch_to_shift", 1 }, { "hud.gearbox_auto", 0 }, { "hud.gearbox_manual", 0 }, { "hud.gearbox_pure", 1 }, { "hud.gear.real", 0 },
		{ "hud.toll_prompt", 1 }, { "hud.toll_balance", 1 }, { "hud.toll_paid", 2 }, { "hud.toll_denied", 2 }, { "hud.toll_free", 0 }, { "hud.wallet_label", 0 },
		{ "hud.flag_hold", 0 }, { "hud.flag_kickdown", 0 }, { "hud.flag_engbrake", 0 } };      // the toll plaza's messages and the wallet chip (hud.wallet is "{0}" in both languages)   // the cold start: hold E, with the clutch on a manual gearbox
	for (const auto& W : Wanted)
	{
		HTS_CHECK_MSG(T.Has(W.Key), std::string("missing: ") + W.Key);
		if (!T.Has(W.Key)) continue;
		for (const Lang L : { Lang::En, Lang::Hi })
		{
			const std::string& Text = T.Get(W.Key, L);
			HTS_CHECK_MSG(!Text.empty() && Text.find("!") == std::string::npos, std::string("empty or a missing marker: ") + W.Key);
			HTS_CHECK_EQ(PlaceholderCount(Text), W.Args);
		}
		HTS_CHECK(T.Get(W.Key, Lang::Hi) != T.Get(W.Key, Lang::En));
		const std::string Filled = T.Format(W.Key, Lang::Hi, { "E" });   // an argument that is too many or too few never breaks the line
		HTS_CHECK(!Filled.empty());
	}
	HTS_CHECK_EQ(T.Format("hud.engine_off", Lang::En, { "E" }), std::string("ENGINE OFF - press E"));
	HTS_CHECK_EQ(T.Format("hud.air.low", Lang::En, { "4.2" }), std::string("LOW AIR 4.2 bar"));
	HTS_CHECK_EQ(T.Format("hud.engine_hold", Lang::En, { "E" }), std::string("ENGINE OFF - HOLD E to start"));
	HTS_CHECK_EQ(T.Format("hud.engine_clutch", Lang::En, { "E", "Shift" }), std::string("ENGINE OFF - press the clutch (Shift) and HOLD E"));   // {1} is the clutch, {0} the key
	HTS_CHECK_EQ(T.Format("hud.gearbox_manual", Lang::En, { "Q" }), std::string("MANUAL GEARBOX"));   // no clutch in Manual
	HTS_CHECK_EQ(T.Format("hud.gearbox_pure", Lang::En, { "Q" }), std::string("PURE REAL GEARBOX - clutch: Q"));
}

HTS_TEST(Strings_TheDriveClusterTextsExistInBothLanguages)
{
	// the instrument cluster of the HUD (Vehicle/HtsDriveHud.cpp) asks for these; without them it shows its English fallback
	StringTable T;
	std::string Err;
	HTS_REQUIRE(T.Load(HtsUiTest::MustReadProjectFile("Data/Ui/strings.json"), Err));
	const struct { const char* Key; int Args; } Wanted[] = {
		{ "hud.unit.kmh", 0 }, { "hud.unit.mph", 0 }, { "hud.rpm", 0 }, { "hud.air", 0 }, { "hud.bar", 0 }, { "hud.brake_temp", 0 }, { "hud.gear.neutral", 0 }, { "hud.gear.reverse", 0 },
		{ "hud.gear.auto", 0 }, { "hud.gear.manual", 0 }, { "hud.cargo", 0 }, { "hud.tonnes", 1 }, { "hud.lamp.park", 0 }, { "hud.lamp.spring", 0 }, { "hud.lamp.engine", 0 }, { "hud.lamp.diff_lock", 0 },
		{ "hud.lamp.traction", 0 }, { "hud.lamp.wheelspin", 0 }, { "hud.lamp.exhaust", 0 }, { "hud.lamp.high_beam", 0 }, { "hud.lamp.low_beam", 0 }, { "hud.lamp.hazard", 0 }, { "hud.lamp.low_air", 0 }, { "hud.grade", 0 } };
	for (const auto& W : Wanted)
	{
		HTS_CHECK_MSG(T.Has(W.Key), std::string("missing: ") + W.Key);
		if (!T.Has(W.Key)) continue;
		for (const Lang L : { Lang::En, Lang::Hi })
		{
			const std::string& Text = T.Get(W.Key, L);
			HTS_CHECK_MSG(!Text.empty() && Text.find('!') == std::string::npos, std::string("empty or a missing marker: ") + W.Key);
			HTS_CHECK_EQ(PlaceholderCount(Text), W.Args);
		}
	}
	HTS_CHECK_EQ(T.Format("hud.tonnes", Lang::En, { "12.5" }), std::string("12.5 t"));
}

HTS_TEST(Strings_TheTransmissionModeTextsExistInBothLanguages)
{
	StringTable T;
	std::string Err;
	HTS_REQUIRE(T.Load(HtsUiTest::MustReadProjectFile("Data/Ui/strings.json"), Err));
	HTS_CHECK(T.Has("settings.gameplay.gearbox_mode"));
	for (const GearboxMode M : { GearboxMode::Auto, GearboxMode::Manual, GearboxMode::Pure })
	{
		for (const std::string& Key : { std::string(GearboxModeSettingsKey(M)), std::string(GearboxModeSettingsKey(M)) + ".detail", std::string(GearboxModeHudKey(M)) })
		{
			HTS_CHECK_MSG(T.Has(Key), "missing: " + Key);
			if (!T.Has(Key)) continue;
			HTS_CHECK_MSG(!T.Get(Key, Lang::En).empty() && !T.Get(Key, Lang::Hi).empty(), Key);
			HTS_CHECK_MSG(T.Get(Key, Lang::En).find("!") == std::string::npos, Key);
			HTS_CHECK_MSG(PlaceholderCount(T.Get(Key, Lang::En)) == PlaceholderCount(T.Get(Key, Lang::Hi)), Key);
		}
	}
	HTS_CHECK_EQ(T.Get("settings.gameplay.gearbox_mode.manual.detail", Lang::En), std::string("Shift up and down with the keys; the clutch works for you."));
	HTS_CHECK(T.Get("settings.gameplay.gearbox_mode.pure.detail", Lang::En).find("stall") != std::string::npos);   // it says what can go wrong
	HTS_CHECK_EQ(T.Get("settings.gameplay.gearbox_mode.pure", Lang::En), std::string("Pure real"));
	HTS_CHECK(T.Has("hud.gearbox_pure") && PlaceholderCount(T.Get("hud.gearbox_pure", Lang::En)) == 1);
	HTS_CHECK(T.Has("pause.gearbox") && PlaceholderCount(T.Get("pause.gearbox", Lang::En)) == 1 && PlaceholderCount(T.Get("pause.gearbox", Lang::Hi)) == 1);
	HTS_CHECK(T.Get("action.clutch", Lang::En).find("Pure real") != std::string::npos);                        // the Controls row says where the clutch is used
	HTS_CHECK(T.Has("settings.controls.clutch_hint") && T.Get("settings.controls.clutch_hint", Lang::En).find("LB") != std::string::npos);   // the pad hint
	for (const char* K : { "settings.gameplay.gearbox_mode", "settings.controls.clutch_hint", "pause.gearbox" })
		HTS_CHECK_MSG(T.Get(K, Lang::Hi) != T.Get(K, Lang::En), K);
}

HTS_TEST(Strings_TheInputDeviceTextsAreMergedWithTheirArguments)
{
	// Controls > Devices (wheels, pedals, shifters): the texts come from the input-devices session
	StringTable T;
	std::string Err;
	HTS_REQUIRE(T.Load(HtsUiTest::MustReadProjectFile("Data/Ui/strings.json"), Err));
	const struct { const char* Key; int Args; } Wanted[] = { { "input.devices.title", 0 }, { "input.devices.none", 0 }, { "input.devices.slot", 1 }, { "input.role.steer", 0 }, { "input.role.bound_to", 1 },
		{ "input.bind.axis_prompt", 1 }, { "input.bind.found", 1 }, { "input.bind.moved", 3 }, { "input.calib.pedal", 0 }, { "input.calib.wheel", 0 }, { "input.steer.degrees", 1 }, { "input.ffb.enabled", 0 },
		{ "input.ffb.clipping", 0 }, { "input.shifter.gate", 1 }, { "input.event.connected", 1 }, { "input.event.lost", 1 } };
	for (const auto& W : Wanted)
	{
		HTS_CHECK_MSG(T.Has(W.Key), std::string("missing: ") + W.Key);
		if (!T.Has(W.Key)) continue;
		for (const Lang L : { Lang::En, Lang::Hi })
		{
			HTS_CHECK_MSG(!T.Get(W.Key, L).empty() && T.Get(W.Key, L).find("!") != 0, std::string("empty text: ") + W.Key);
			HTS_CHECK_MSG(PlaceholderCount(T.Get(W.Key, L)) == W.Args, std::string("wrong arguments: ") + W.Key);
		}
	}
	HTS_CHECK_EQ(T.Format("input.bind.moved", Lang::En, { "Brake", "Clutch", "Throttle" }), std::string("Brake was already used for Clutch. It now belongs to Throttle."));
	HTS_CHECK(T.Problems().empty());   // every key has both languages and the same arguments in both
}

HTS_TEST(Strings_TheCabViewSettingsHaveTextsInBothLanguages)
{
	StringTable T;
	std::string Err;
	HTS_REQUIRE(T.Load(HtsUiTest::MustReadProjectFile("Data/Ui/strings.json"), Err));
	for (const char* K : { "settings.gameplay.cab_fov", "settings.gameplay.cab_fov.detail", "settings.gameplay.look_into_turns", "settings.gameplay.look_into_turns.detail" })
	{
		HTS_CHECK_MSG(T.Has(K), std::string("missing: ") + K);
		if (!T.Has(K)) continue;
		HTS_CHECK_MSG(!T.Get(K, Lang::En).empty() && !T.Get(K, Lang::Hi).empty() && T.Get(K, Lang::En) != T.Get(K, Lang::Hi), K);
	}
}

HTS_TEST(Strings_TheDevicesPageNamesItsControlsInBothLanguages)
{
	StringTable T;
	std::string Err;
	HTS_REQUIRE(T.Load(HtsUiTest::MustReadProjectFile("Data/Ui/strings.json"), Err));
	const struct { const char* Key; int Args; } Wanted[] = { { "settings.tab.devices", 0 }, { "input.key.axis", 1 }, { "input.key.button", 1 }, { "input.key.hat", 2 },
		{ "input.dir.up", 0 }, { "input.dir.down", 0 }, { "input.dir.left", 0 }, { "input.dir.right", 0 } };
	for (const auto& W : Wanted)
	{
		HTS_CHECK_MSG(T.Has(W.Key), std::string("missing: ") + W.Key);
		if (!T.Has(W.Key)) continue;
		for (const Lang L : { Lang::En, Lang::Hi }) HTS_CHECK_MSG(PlaceholderCount(T.Get(W.Key, L)) == W.Args && !T.Get(W.Key, L).empty(), W.Key);
		HTS_CHECK_MSG(T.Get(W.Key, Lang::Hi) != T.Get(W.Key, Lang::En), W.Key);
	}
	HTS_CHECK_EQ(T.Format("input.key.hat", Lang::En, { "2", "Left" }), std::string("Hat 2 Left"));
	// every role the page shows has its text (the keys come from HtsUi::Devices::RoleTextKey)
	for (const char* R : { "steer", "throttle", "brake", "clutch", "handbrake", "combined" }) HTS_CHECK_MSG(T.Has(std::string("input.role.") + R), R);
}

HTS_TEST(Strings_TheKindsOfDeviceHaveTranslatedNames)
{
	// the Devices page shows the translated kind of a device ("Steering wheel (USB)" in English, the Hindi name in Hindi) instead of the English name of the device database
	StringTable T;
	std::string Err;
	HTS_REQUIRE(T.Load(HtsUiTest::MustReadProjectFile("Data/Ui/strings.json"), Err));
	for (const char* K : { "wheel", "pedals", "shifter", "pad", "joystick", "buttonbox", "unknown" })
	{
		const std::string Key = std::string("input.kind.") + K;
		HTS_CHECK_MSG(T.Has(Key), Key);
		if (!T.Has(Key)) continue;
		HTS_CHECK_MSG(!T.Get(Key, Lang::En).empty() && !T.Get(Key, Lang::Hi).empty() && T.Get(Key, Lang::En) != T.Get(Key, Lang::Hi), Key);
	}
	HTS_CHECK_EQ(T.Get("input.kind.wheel", Lang::En), std::string("Steering wheel (USB)"));
}

#include "Vehicle/Core/HtsVehMeetingPrompt.h"

HTS_TEST(Strings_EveryMeetingPromptHasItsKeyInBothLanguagesWithTheSameEnglish)
{
	// the narrow-road prompt (Vehicle/Core/HtsVehMeetingPrompt.h) asks for its keys; without them the Hindi player read English
	StringTable T;
	std::string Err;
	HTS_REQUIRE(T.Load(HtsUiTest::MustReadProjectFile("Data/Ui/strings.json"), Err));
	using namespace HtsVeh::MeetingPrompt;
	std::vector<In> Cases;
	for (Kind K : { Kind::Reverse, Kind::PullAhead, Kind::Blocked, Kind::Wait })
		for (Other O : { Other::Vehicle, Other::Car, Other::Truck, Other::Bus, Other::Bike }) { In I; I.K = K; I.O = O; I.Metres = 60.0; Cases.push_back(I); }
	for (const In& I : Cases)
	{
		const Out O = Make(I);
		HTS_REQUIRE(O.bShow);
		HTS_CHECK_MSG(T.Has(O.Key), "missing: " + O.Key);
		if (!T.Has(O.Key)) continue;
		HTS_CHECK_EQ(T.Format(O.Key, Lang::En, { O.Arg }), O.English);                  // the table's English is the fallback text
		const std::string Hi = T.Format(O.Key, Lang::Hi, { O.Arg });
		HTS_CHECK_MSG(!Hi.empty() && Hi != O.English, "no Hindi for " + O.Key);
	}
}
