#include "HtsTest.h"

#include <cmath>
#include <map>
#include <string>

#include "TestSupport.h"
#include "UI/Core/HtsUiSettings.h"

using namespace HtsUi;

namespace
{
	Settings Everything()
	{
		Settings S;
		S.Graphics.Preset = PresetCustom; S.Graphics.WindowModeValue = 2; S.Graphics.ResX = 2560; S.Graphics.ResY = 1440; S.Graphics.bVSync = true; S.Graphics.FpsCap = 144;
		S.Graphics.ResolutionScale = 83; S.Graphics.Aa = 1; S.Graphics.ViewDistance = 3; S.Graphics.Shadows = 1; S.Graphics.Textures = 0; S.Graphics.Effects = 3; S.Graphics.Foliage = 1; S.Graphics.Post = 0;
		S.Graphics.Mirrors = 3; S.Graphics.Traffic = 0; S.Graphics.Fov = 92.5; S.Graphics.bMotionBlur = true;
		S.Audio.Master = 0.35; S.Audio.Engine = 0.5; S.Audio.World = 0.25; S.Audio.Music = 0.0; S.Audio.Ui = 1.0; S.Audio.Voice = 0.75; S.Audio.bMuteUnfocused = false;
		S.Controls.MouseSens = 1.75; S.Controls.SteerSens = 0.5; S.Controls.Deadzone = 0.3; S.Controls.bVibration = false; S.Controls.bInvertLook = true;
		BindingOverride O; O.bKey1 = true; O.Key1 = "J"; O.bPad = true; O.Pad = "";
		S.Controls.Bindings["Horn"] = O;
		S.Gameplay.Assist = 2; S.Gameplay.Economy = 0; S.Gameplay.Hud = 1; S.Gameplay.bHints = false; S.Gameplay.bEngineRunning = true; S.Gameplay.Gearbox = GearboxMode::Pure; S.Gameplay.bMirrors = false; S.Gameplay.bMapTilt = true;
		S.Access.UiScale = 1.4; S.Access.TextScale = 1.2; S.Access.HudOpacity = 0.6; S.Access.ColourBlind = 2; S.Access.bSubtitles = false; S.Access.bReduceMotion = true; S.Access.bHighContrast = true;
		S.Language.Language = Lang::Hi; S.Language.bDevanagariDigits = true;
		return S;
	}

	bool HasProblemAbout(const SettingsLoad& L, const char* Word)
	{
		for (const std::string& P : L.Problems) if (P.find(Word) != std::string::npos) return true;
		return false;
	}
}

HTS_TEST(Settings_DefaultsRoundTripWithoutProblems)
{
	const Settings D;
	const SettingsLoad L = SettingsFromJson(SettingsToJson(D));
	HTS_CHECK(L.bUsable);
	HTS_CHECK(L.Problems.empty());
	HTS_CHECK(L.Value == D);
}

HTS_TEST(Settings_EveryFieldRoundTrips)
{
	const Settings S = Everything();
	const std::string Text = SettingsToJson(S);
	const SettingsLoad L = SettingsFromJson(Text);
	HTS_CHECK(L.bUsable);
	for (const std::string& P : L.Problems) HTS_FAIL(P);
	HTS_CHECK(L.Value == S);
	HTS_CHECK_EQ(SettingsToJson(L.Value), Text);   // the same text again: a stable file
	HTS_CHECK(SettingsTextIsUsable(Text));
}

HTS_TEST(Settings_MissingKeysTakeTheirDefaults)
{
	const SettingsLoad L = SettingsFromJson("{}");
	HTS_CHECK(L.bUsable); HTS_CHECK(L.Problems.empty());
	HTS_CHECK(L.Value == Settings());
	const SettingsLoad P = SettingsFromJson(R"({"audio":{"master":0.2}})");   // only one key: the rest stays
	HTS_CHECK_NEAR(P.Value.Audio.Master, 0.2, 1e-9);
	HTS_CHECK_NEAR(P.Value.Audio.Music, Settings().Audio.Music, 1e-9);
	HTS_CHECK(P.Value.Graphics == Settings().Graphics);
}

HTS_TEST(Settings_DamagedFilesGiveDefaultsAndNeverCrash)
{
	const char* Bad[] = { "", "   ", "not json at all", "[1,2,3]", "42", "null", "{\"graphics\": {", "{\"audio\":{\"master\":}}", "\x01\x02\xff\xfe\x00zz", "{\"a\":1,}", "\"just a string\"" };
	for (const char* T : Bad)
	{
		const SettingsLoad L = SettingsFromJson(std::string_view(T, T[0] == '\x01' ? 7 : std::char_traits<char>::length(T)));
		HTS_CHECK(!L.bUsable);
		HTS_CHECK(L.Value == Settings());
		HTS_CHECK(!L.Problems.empty());
		HTS_CHECK(!SettingsTextIsUsable(std::string(T)));
	}
	// a byte order mark in front is fine (an editor added it)
	HTS_CHECK(SettingsFromJson("\xEF\xBB\xBF{\"audio\":{\"master\":0.5}}").bUsable);
	// a deep nest and a huge file do not hang
	HTS_CHECK(!SettingsFromJson(std::string(100000, '[')).bUsable);
	HTS_CHECK(!SettingsFromJson("{\"x\":\"" + std::string(5'000'000, 'a')).bUsable);
}

HTS_TEST(Settings_WrongValuesAreRepairedOneByOne)
{
	const SettingsLoad L = SettingsFromJson(R"({
		"graphics":{"fov":500,"res_x":0,"res_y":"tall","fps_cap":5,"vsync":3,"shadows":9,"textures":-2,"resolution_scale":10,"window_mode":7,"aa":1.5},
		"audio":{"master":2,"engine":-1,"music":"loud"},
		"controls":{"mouse_sens":1e308,"deadzone":0.9,"bindings":"nonsense"},
		"gameplay":{"assist":99},
		"access":{"ui_scale":0.1,"colour_blind":8,"hud_opacity":0},
		"language":{"language":"xx","digits":"yes"}
	})");
	HTS_CHECK(L.bUsable);
	HTS_CHECK_NEAR(L.Value.Graphics.Fov, 110.0, 1e-9);          // clamped to the largest allowed
	HTS_CHECK(L.Value.Graphics.ResX >= 640);                     // clamped to the smallest
	HTS_CHECK_EQ(L.Value.Graphics.ResY, Settings().Graphics.ResY);   // wrong type: the default
	HTS_CHECK(L.Value.Graphics.FpsCap == 0 || L.Value.Graphics.FpsCap >= 30);
	HTS_CHECK_EQ(L.Value.Graphics.bVSync, Settings().Graphics.bVSync);
	HTS_CHECK_EQ(L.Value.Graphics.Shadows, 3);
	HTS_CHECK_EQ(L.Value.Graphics.Textures, 0);
	HTS_CHECK_EQ(L.Value.Graphics.ResolutionScale, 50);
	HTS_CHECK_EQ(L.Value.Graphics.WindowModeValue, 2);
	HTS_CHECK_EQ(L.Value.Graphics.Aa, Settings().Graphics.Aa);   // 1.5 is not a whole number
	HTS_CHECK_NEAR(L.Value.Audio.Master, 1.0, 1e-9);
	HTS_CHECK_NEAR(L.Value.Audio.Engine, 0.0, 1e-9);
	HTS_CHECK_NEAR(L.Value.Audio.Music, Settings().Audio.Music, 1e-9);
	HTS_CHECK_NEAR(L.Value.Controls.MouseSens, 3.0, 1e-9);
	HTS_CHECK_NEAR(L.Value.Controls.Deadzone, 0.5, 1e-9);
	HTS_CHECK(L.Value.Controls.Bindings.empty());
	HTS_CHECK_EQ(L.Value.Gameplay.Assist, 2);
	HTS_CHECK_NEAR(L.Value.Access.UiScale, 0.8, 1e-9);
	HTS_CHECK_EQ(L.Value.Access.ColourBlind, 3);
	HTS_CHECK_NEAR(L.Value.Access.HudOpacity, 0.3, 1e-9);
	HTS_CHECK(L.Value.Language.Language == Lang::En);
	HTS_CHECK(HasProblemAbout(L, "fov"));
	HTS_CHECK(HasProblemAbout(L, "language"));
	HTS_CHECK(L.Problems.size() >= 12);
}

HTS_TEST(Settings_TheTruckStartsWithTheEngineOffByDefaultAndTheChoiceIsSaved)
{
	HTS_CHECK(!Settings().Gameplay.bEngineRunning);                                                       // the producer's rule: engine off, the player starts it
	HTS_CHECK(!SettingsFromJson("{}").Value.Gameplay.bEngineRunning);                                     // a file without this setting gets the default
	HTS_CHECK(!SettingsFromJson(R"({"gameplay":{"hints":false}})").Value.Gameplay.bEngineRunning);
	Settings S;
	S.Gameplay.bEngineRunning = true;
	const SettingsLoad L = SettingsFromJson(SettingsToJson(S));
	HTS_CHECK(L.Value.Gameplay.bEngineRunning);                                                           // switched on stays on
	HTS_CHECK(SettingsToJson(S).find("\"engine_running\":true") != std::string::npos);
	HTS_CHECK(!SettingsFromJson(R"({"version":2,"gameplay":{"engine_running":"yes"}})").Value.Gameplay.bEngineRunning);   // a wrong type is repaired to the default
}

HTS_TEST(Settings_AnEngineRunningTrueOfTheOldDefaultIsNotAChoice)
{
	// files saved while the default was ON (version 1) hold a true the player never picked
	HTS_CHECK(!SettingsFromJson(R"({"version":1,"gameplay":{"engine_running":true,"hints":false}})").Value.Gameplay.bEngineRunning);
	HTS_CHECK(!SettingsFromJson(R"({"gameplay":{"engine_running":true}})").Value.Gameplay.bEngineRunning);   // no version = the first one
	HTS_CHECK(SettingsFromJson(R"({"version":2,"gameplay":{"engine_running":true}})").Value.Gameplay.bEngineRunning);   // a choice of today is kept
	HTS_CHECK(!SettingsFromJson(R"({"version":1,"gameplay":{"engine_running":true,"hints":false}})").Value.Gameplay.bHints);   // the rest of an old file is read as before
	HTS_CHECK(!SettingsFromJson(R"({"version":"2","gameplay":{"engine_running":true}})").Value.Gameplay.bEngineRunning);   // break attempts: a text, a huge, a negative version
	HTS_CHECK(!SettingsFromJson(R"({"version":1e300,"gameplay":{"engine_running":true}})").Value.Gameplay.bEngineRunning);
	HTS_CHECK(!SettingsFromJson(R"({"version":-5,"gameplay":{"engine_running":true}})").Value.Gameplay.bEngineRunning);
	Settings S;
	HTS_CHECK(SettingsToJson(S).find("\"version\":" + std::to_string(Settings::CurrentVersion)) != std::string::npos);
}

HTS_TEST(Settings_MirrorsAreOnAndTheMapTiltIsOffByDefaultAndSaved)
{
	HTS_CHECK(Settings().Gameplay.bMirrors);
	HTS_CHECK(!Settings().Gameplay.bMapTilt);
	const Settings Old = SettingsFromJson(R"({"gameplay":{"hints":false}})").Value;     // a file of before these settings
	HTS_CHECK(Old.Gameplay.bMirrors); HTS_CHECK(!Old.Gameplay.bMapTilt);
	Settings S;
	S.Gameplay.bMirrors = false; S.Gameplay.bMapTilt = true;
	const std::string Text = SettingsToJson(S);
	HTS_CHECK(Text.find("\"mirrors\":false") != std::string::npos);
	HTS_CHECK(Text.find("\"map_tilt\":true") != std::string::npos);
	const Settings Back = SettingsFromJson(Text).Value;
	HTS_CHECK(!Back.Gameplay.bMirrors); HTS_CHECK(Back.Gameplay.bMapTilt);
	const Settings Wrong = SettingsFromJson(R"({"gameplay":{"mirrors":"no","map_tilt":3}})").Value;   // wrong types are repaired to the defaults
	HTS_CHECK(Wrong.Gameplay.bMirrors); HTS_CHECK(!Wrong.Gameplay.bMapTilt);
}

HTS_TEST(Settings_UnknownKeysAndNewerVersionsAreHarmless)
{
	const SettingsLoad L = SettingsFromJson(R"({"version":99,"future":{"x":1},"audio":{"master":0.1,"hologram":1}})");
	HTS_CHECK(L.bUsable);
	HTS_CHECK_NEAR(L.Value.Audio.Master, 0.1, 1e-9);
	HTS_CHECK(HasProblemAbout(L, "newer"));      // told, not refused: a downgrade keeps what it understands
	HTS_CHECK(!HasProblemAbout(L, "hologram"));  // unknown keys are silent
}

HTS_TEST(Settings_HostileTextInKeysDoesNotMatter)
{
	const SettingsLoad L = SettingsFromJson(R"({"controls":{"bindings":{"Horn":{"key1":"<script>alert(1)</script>\u0000"},"../../x":{"key1":"A"}}}})");
	HTS_CHECK(L.bUsable);
	HTS_CHECK(L.Value.Controls.Bindings.size() <= 1);   // the checks of the key names happen when the map takes them, see Bindings tests
}

HTS_TEST(Presets_LoadApplyDetect)
{
	PresetTable T;
	std::string Err;
	HTS_REQUIRE(T.Load(HtsUiTest::MustReadProjectFile("Data/Ui/graphics_presets.json"), Err));
	HTS_CHECK_EQ(T.Count(), size_t(4));
	GraphicsSettings G;
	G.Fov = 99; G.ResX = 3840; G.ResY = 2160; G.bVSync = true; G.WindowModeValue = 0;
	for (int P = 0; P < 4; ++P)
	{
		T.Apply(G, P);
		HTS_CHECK_EQ(T.Detect(G), P);
		HTS_CHECK_EQ(G.Preset, P);
		HTS_CHECK_NEAR(G.Fov, 99.0, 1e-9);            // the player's own values stay
		HTS_CHECK_EQ(G.ResX, 3840); HTS_CHECK(G.bVSync);
	}
	T.Apply(G, PresetHigh);
	G.Shadows = 0;                                      // one knob moved: Custom
	HTS_CHECK_EQ(T.Detect(G), PresetCustom);
	const GraphicsSettings Before = G;
	T.Apply(G, PresetCustom); T.Apply(G, -1); T.Apply(G, 99);   // not presets: nothing happens
	HTS_CHECK(G == Before);
}

HTS_TEST(Presets_LowIsReallyLighter)
{
	PresetTable T;
	std::string Err;
	HTS_REQUIRE(T.Load(HtsUiTest::MustReadProjectFile("Data/Ui/graphics_presets.json"), Err));
	GraphicsSettings G;
	double Previous = -1.0;
	for (int P = 0; P < 4; ++P)
	{
		T.Apply(G, P);
		const double C = PresetTable::Cost(G);
		HTS_CHECK_MSG(C > Previous + 0.5, "preset " + std::to_string(P) + " does not cost more than the one before");
		Previous = C;
	}
	T.Apply(G, PresetLow);
	HTS_CHECK(G.Textures == 0 && G.Shadows == 0);       // 4 to 6 GB of video memory: the smallest textures
	// every quality value of a preset is at most the value of the next one (a step never lowers anything)
	GraphicsSettings A, B;
	for (int P = 0; P < 3; ++P)
	{
		T.Apply(A, P); T.Apply(B, P + 1);
		HTS_CHECK(A.ViewDistance <= B.ViewDistance && A.Shadows <= B.Shadows && A.Textures <= B.Textures && A.Effects <= B.Effects && A.Foliage <= B.Foliage && A.Post <= B.Post && A.Mirrors <= B.Mirrors && A.ResolutionScale <= B.ResolutionScale);
	}
}

HTS_TEST(Presets_BadFilesAreRefused)
{
	PresetTable T;
	std::string Err;
	HTS_CHECK(!T.Load("", Err));
	HTS_CHECK(!T.Load("{}", Err));
	HTS_CHECK(!T.Load(R"({"presets":[{"id":"low"}]})", Err));        // not four
	HTS_CHECK(!T.Load(R"({"presets":[1,2,3,4]})", Err));
	std::string Text = HtsUiTest::MustReadProjectFile("Data/Ui/graphics_presets.json");
	const size_t At = Text.find("\"shadows\": 0");
	HTS_REQUIRE(At != std::string::npos);
	Text.replace(At, 12, "\"shadows\": 9");                             // out of range
	HTS_CHECK(!T.Load(Text, Err)); HTS_CHECK(!Err.empty());
	HTS_CHECK_EQ(T.Count(), size_t(0));
	GraphicsSettings G; const GraphicsSettings Before = G;
	T.Apply(G, 1);                                                      // an empty table changes nothing and does not crash
	HTS_CHECK(G == Before);
	HTS_CHECK_EQ(T.Detect(G), PresetCustom);
}

HTS_TEST(Engine_GraphicsBecomeConsoleVariables)
{
	GraphicsSettings G;
	G.ViewDistance = 3; G.Shadows = 1; G.Textures = 0; G.Effects = 2; G.Foliage = 3; G.Post = 1; G.ResolutionScale = 77; G.Aa = 1; G.FpsCap = 0; G.bVSync = true; G.bMotionBlur = false;
	std::map<std::string, std::string> M;
	for (const EngineCommand& C : GraphicsToEngineCommands(G)) M[C.Name] = C.Value;
	HTS_CHECK_EQ(M["sg.ViewDistanceQuality"], std::string("3"));
	HTS_CHECK_EQ(M["sg.ShadowQuality"], std::string("1"));
	HTS_CHECK_EQ(M["sg.TextureQuality"], std::string("0"));
	HTS_CHECK_EQ(M["sg.EffectsQuality"], std::string("2"));
	HTS_CHECK_EQ(M["sg.FoliageQuality"], std::string("3"));
	HTS_CHECK_EQ(M["sg.PostProcessQuality"], std::string("1"));
	HTS_CHECK_EQ(M["r.ScreenPercentage"], std::string("77"));
	HTS_CHECK_EQ(M["r.AntiAliasingMethod"], std::string("1"));   // FXAA
	HTS_CHECK_EQ(M["t.MaxFPS"], std::string("0"));
	HTS_CHECK_EQ(M["r.VSync"], std::string("1"));
	HTS_CHECK_EQ(M["r.MotionBlurQuality"], std::string("0"));
	G.Aa = 0; G.bMotionBlur = true; G.FpsCap = 120; G.bVSync = false;
	M.clear();
	for (const EngineCommand& C : GraphicsToEngineCommands(G)) M[C.Name] = C.Value;
	HTS_CHECK_EQ(M["r.AntiAliasingMethod"], std::string("4"));   // TSR
	HTS_CHECK_EQ(M["r.MotionBlurQuality"], std::string("4"));
	HTS_CHECK_EQ(M["t.MaxFPS"], std::string("120"));
	G.Aa = 2;
	M.clear();
	for (const EngineCommand& C : GraphicsToEngineCommands(G)) M[C.Name] = C.Value;
	HTS_CHECK_EQ(M["r.AntiAliasingMethod"], std::string("0"));
}

HTS_TEST(DisplayRevert_TheOldSettingsComeBackUnlessConfirmed)
{
	GraphicsSettings Old; Old.ResX = 1280;
	DisplayRevert R;
	HTS_CHECK(!R.IsPending()); HTS_CHECK(!R.Tick(1.0)); HTS_CHECK(!R.Cancel());   // nothing pending: nothing happens
	R.Begin(Old, 15.0);
	HTS_CHECK(R.IsPending());
	HTS_CHECK(!R.Tick(14.0)); HTS_CHECK_NEAR(R.SecondsLeft(), 1.0, 1e-9);
	HTS_CHECK(!R.Tick(-5.0));                           // a negative step does not add time
	HTS_CHECK_NEAR(R.SecondsLeft(), 1.0, 1e-9);
	HTS_CHECK(R.Tick(2.0));                             // ran out: the caller applies Old()
	HTS_CHECK(!R.IsPending()); HTS_CHECK_EQ(R.Old().ResX, 1280);
	GraphicsSettings Newer; Newer.ResX = 800;
	R.Begin(Old, 10.0); R.Begin(Newer, 10.0);           // the player tries two modes: the first Old stays
	HTS_CHECK_EQ(R.Old().ResX, 1280);
	R.Confirm();
	HTS_CHECK(!R.IsPending()); HTS_CHECK(!R.Tick(100.0));
	R.Begin(Old, 5.0);
	HTS_CHECK(R.Cancel()); HTS_CHECK(!R.IsPending());
	R.Begin(Old, 0.0);                                  // zero seconds: ends at the first tick, never hangs
	HTS_CHECK(R.Tick(0.016));
}

HTS_TEST(Settings_TheGearboxModeIsManualByDefaultAndTheThreeModesRoundTrip)
{
	HTS_CHECK(Settings().Gameplay.Gearbox == GearboxMode::Manual);                                   // the producer's default: shift with keys, the clutch works for you
	HTS_CHECK(SettingsFromJson("{}").Value.Gameplay.Gearbox == GearboxMode::Manual);
	for (const GearboxMode M : { GearboxMode::Auto, GearboxMode::Manual, GearboxMode::Pure })
	{
		Settings S;
		S.Gameplay.Gearbox = M;
		const SettingsLoad L = SettingsFromJson(SettingsToJson(S));
		HTS_CHECK(L.Value.Gameplay.Gearbox == M);
		HTS_CHECK(L.Problems.empty());
		HTS_CHECK(!(S == Settings()) || M == GearboxMode::Manual);                                       // the mode is part of "has the player changed something"
	}
	Settings P;
	P.Gameplay.Gearbox = GearboxMode::Pure;
	HTS_CHECK(SettingsToJson(P).find("\"gearbox_mode\":\"pure\"") != std::string::npos);
	HTS_CHECK(std::string(GearboxModeCode(GearboxMode::Auto)) == "auto" && std::string(GearboxModeCode(GearboxMode::Manual)) == "manual");
}

HTS_TEST(Settings_AnOldManualWithClutchBecomesPureAndBadValuesFallBackToManual)
{
	const auto Load = [](const char* Json) { return SettingsFromJson(Json); };
	HTS_CHECK(Load(R"({"gameplay":{"gearbox_mode":"manual_clutch"}})").Value.Gameplay.Gearbox == GearboxMode::Pure);   // the name of the first manual with the clutch pedal
	HTS_CHECK(Load(R"({"gameplay":{"gearbox_mode":"clutch"}})").Value.Gameplay.Gearbox == GearboxMode::Pure);
	HTS_CHECK(Load(R"({"gameplay":{"gearbox_mode":"auto"}})").Value.Gameplay.Gearbox == GearboxMode::Auto);
	// break attempts: an unknown word, a number, a bool, an empty text, another case, a huge text, null
	for (const char* Bad : { R"({"gameplay":{"gearbox_mode":"sequential"}})", R"({"gameplay":{"gearbox_mode":2}})", R"({"gameplay":{"gearbox_mode":true}})", R"({"gameplay":{"gearbox_mode":""}})",
		R"({"gameplay":{"gearbox_mode":"PURE"}})", R"({"gameplay":{"gearbox_mode":null}})" })
	{
		const SettingsLoad L = Load(Bad);
		HTS_CHECK_MSG(L.Value.Gameplay.Gearbox == GearboxMode::Manual, Bad);
		HTS_CHECK_MSG(HasProblemAbout(L, "gearbox_mode"), Bad);
	}
	const std::string Huge = std::string(R"({"gameplay":{"gearbox_mode":")") + std::string(100000, 'x') + R"("}})";
	HTS_CHECK(Load(Huge.c_str()).Value.Gameplay.Gearbox == GearboxMode::Manual);
	HTS_CHECK(Load(R"({"gameplay":{"gearbox_mode":"pure","hints":false}})").Value.Gameplay.bHints == false);   // the rest of the section is read as before
}

HTS_TEST(Settings_TheGearboxModeCyclesInBothDirections)
{
	HTS_CHECK(NextGearboxMode(GearboxMode::Auto, 1) == GearboxMode::Manual);
	HTS_CHECK(NextGearboxMode(GearboxMode::Manual, 1) == GearboxMode::Pure);
	HTS_CHECK(NextGearboxMode(GearboxMode::Pure, 1) == GearboxMode::Auto);                              // T: automatic, manual, pure real, round again
	HTS_CHECK(NextGearboxMode(GearboxMode::Auto, -1) == GearboxMode::Pure);
	HTS_CHECK(NextGearboxMode(GearboxMode::Pure, -1) == GearboxMode::Manual);
	HTS_CHECK(NextGearboxMode(GearboxMode::Manual, 0) == GearboxMode::Manual);
	HTS_CHECK(NextGearboxMode(GearboxMode::Auto, 7) == GearboxMode::Manual);                           // a big step still wraps
	HTS_CHECK(NextGearboxMode(static_cast<GearboxMode>(42), 1) == GearboxMode::Manual);                 // a value that is none of the three is repaired
}

HTS_TEST(Settings_AnOldDevicesObjectInTheFileIsIgnoredWithoutAProblem)
{
	// controls.devices was carried by an earlier version; the device layer keeps its own file (Saved/Config/HtsDevices.json), so the key is unknown now and harmless
	const SettingsLoad L = SettingsFromJson(R"({"version":2,"controls":{"steer_sens":0.5,"devices":{"v":3,"devices":[{"id":"x"}]}}})");
	HTS_CHECK(L.Problems.empty());
	HTS_CHECK_NEAR(L.Value.Controls.SteerSens, 0.5, 1e-9);
	HTS_CHECK(SettingsToJson(L.Value).find("devices") == std::string::npos);                              // and it is not written back
}

HTS_TEST(Settings_TheCabFieldOfViewAndLookIntoTurnsHaveDefaultsRoundTripAndClamp)
{
	const Settings D;
	HTS_CHECK_NEAR(D.Gameplay.CabFovDeg, 89.0, 1e-9);                                                      // the producer's default
	HTS_CHECK(D.Gameplay.bLookIntoTurns);                                                                   // on by default since D-COCK1 (producer 1 Nov: hairpins hidden behind the A-pillar); the player can turn it off
	HTS_CHECK_NEAR(SettingsFromJson("{}").Value.Gameplay.CabFovDeg, 89.0, 1e-9);
	HTS_CHECK(SettingsFromJson("{}").Value.Gameplay.bLookIntoTurns);
	Settings S;
	S.Gameplay.CabFovDeg = 72.0; S.Gameplay.bLookIntoTurns = false;
	const SettingsLoad L = SettingsFromJson(SettingsToJson(S));
	HTS_CHECK(L.Problems.empty());
	HTS_CHECK_NEAR(L.Value.Gameplay.CabFovDeg, 72.0, 1e-9);
	HTS_CHECK(!L.Value.Gameplay.bLookIntoTurns);                                                            // a player's "off" survives the round trip
	HTS_CHECK(L.Value == S && !(S == D));
	const std::string Json = SettingsToJson(S);
	HTS_CHECK(Json.find("\"cab_fov\":72") != std::string::npos && Json.find("\"look_into_turns\":false") != std::string::npos);
	// a file of version 1 or 2 holds the OLD default (off), not a choice: it gets the new default; version 3 on is a choice and is kept; the rest of an old file is read as before
	HTS_CHECK(Settings::CurrentVersion >= 3);
	HTS_CHECK(SettingsFromJson(R"({"version":2,"gameplay":{"look_into_turns":false,"cab_fov":75}})").Value.Gameplay.bLookIntoTurns);
	HTS_CHECK_NEAR(SettingsFromJson(R"({"version":2,"gameplay":{"look_into_turns":false,"cab_fov":75}})").Value.Gameplay.CabFovDeg, 75.0, 1e-9);
	HTS_CHECK(SettingsFromJson(R"({"version":1,"gameplay":{"look_into_turns":false}})").Value.Gameplay.bLookIntoTurns);
	HTS_CHECK(!SettingsFromJson(R"({"version":3,"gameplay":{"look_into_turns":false}})").Value.Gameplay.bLookIntoTurns);
	HTS_CHECK(SettingsFromJson(R"({"version":"3","gameplay":{"look_into_turns":false}})").Value.Gameplay.bLookIntoTurns);       // a text version is the first one
	HTS_CHECK(SettingsFromJson(R"({"version":-3,"gameplay":{"look_into_turns":false}})").Value.Gameplay.bLookIntoTurns);
	HTS_CHECK(SettingsToJson(D).find("\"version\":" + std::to_string(Settings::CurrentVersion)) != std::string::npos);
	// break attempts: out of range, wrong types, not a number
	const SettingsLoad Low = SettingsFromJson(R"({"gameplay":{"cab_fov":20}})");
	HTS_CHECK_NEAR(Low.Value.Gameplay.CabFovDeg, 60.0, 1e-9);
	HTS_CHECK(HasProblemAbout(Low, "cab_fov"));
	HTS_CHECK_NEAR(SettingsFromJson(R"({"gameplay":{"cab_fov":500}})").Value.Gameplay.CabFovDeg, 110.0, 1e-9);
	HTS_CHECK_NEAR(SettingsFromJson(R"({"gameplay":{"cab_fov":"wide"}})").Value.Gameplay.CabFovDeg, 89.0, 1e-9);
	HTS_CHECK_NEAR(SettingsFromJson(R"({"gameplay":{"cab_fov":-1e300}})").Value.Gameplay.CabFovDeg, 60.0, 1e-9);
	const SettingsLoad Bad = SettingsFromJson(R"({"version":3,"gameplay":{"look_into_turns":"yes"}})");
	HTS_CHECK(Bad.Value.Gameplay.bLookIntoTurns && HasProblemAbout(Bad, "look_into_turns"));                 // a wrong type is repaired to the default
}

HTS_TEST(Presets_TheDefaultGraphicsAreTheEpicPreset)
{
	// 30 Oct (the head, master directive: visual quality first): a new player starts at Epic, the state the perf numbers measured; Low / Medium / High stay in the menu.
	// Before this, the defaults were High (every sg group but a few at 2) and the engine's fog grid, shadows and sky ran coarser than the numbers said.
	PresetTable T;
	std::string Err;
	HTS_REQUIRE(T.Load(HtsUiTest::MustReadProjectFile("Data/Ui/graphics_presets.json"), Err));
	const GraphicsSettings D;
	HTS_CHECK_EQ(D.Preset, PresetEpic);
	HTS_CHECK_EQ(T.Detect(D), PresetEpic);              // the default values ARE the Epic row of the table
	std::map<std::string, std::string> M;
	for (const EngineCommand& C : GraphicsToEngineCommands(D)) M[C.Name] = C.Value;
	for (const char* Name : { "sg.ViewDistanceQuality", "sg.ShadowQuality", "sg.TextureQuality", "sg.EffectsQuality", "sg.FoliageQuality", "sg.PostProcessQuality" })
		HTS_CHECK_MSG(M[Name] == "3", std::string(Name) + " is " + M[Name]);
	// a player's saved choice keeps its values (only a missing key falls back to the default)
	Settings S;
	S.Graphics.Preset = PresetCustom; S.Graphics.Shadows = 1; S.Graphics.Effects = 2; S.Graphics.Post = 0;
	const SettingsLoad L = SettingsFromJson(SettingsToJson(S));
	HTS_REQUIRE(L.bUsable);
	HTS_CHECK_EQ(L.Value.Graphics.Shadows, 1); HTS_CHECK_EQ(L.Value.Graphics.Effects, 2); HTS_CHECK_EQ(L.Value.Graphics.Post, 0);
}

HTS_TEST(Presets_TrafficIsNotAGraphicsPreset)
{
	// 30 Oct (the head): traffic density is a gameplay and realism value, not a GPU tier. A preset leaves it alone, the preset detection ignores it, the default is Normal (2).
	PresetTable T;
	std::string Err;
	HTS_REQUIRE(T.Load(HtsUiTest::MustReadProjectFile("Data/Ui/graphics_presets.json"), Err));
	const GraphicsSettings D;
	HTS_CHECK_EQ(D.Traffic, 2);
	HTS_CHECK_EQ(T.Detect(D), PresetEpic);              // the default reads Epic, not Custom
	for (int P = 0; P < 4; ++P)
	{
		GraphicsSettings G; G.Traffic = 0;              // the player turned traffic off: no preset brings it back
		T.Apply(G, P);
		HTS_CHECK_EQ(G.Traffic, 0);
		G.Traffic = 3;
		HTS_CHECK_EQ(T.Detect(G), P);                   // and a different density is still the same preset
	}
	GraphicsSettings A, B; A.Traffic = 0; B.Traffic = 3;
	HTS_CHECK_NEAR(PresetTable::Cost(A), PresetTable::Cost(B), 1e-9);   // the cost of a preset is the cost of the picture
}

HTS_TEST(Presets_AnOldPresetFileWithATrafficKeyStillLoads)
{
	// break attempt: a copy of graphics_presets.json from before 30 Oct has "traffic" in every row; the key is ignored, nothing is refused
	std::string Text = HtsUiTest::MustReadProjectFile("Data/Ui/graphics_presets.json");
	for (size_t At = Text.find("\"resolution_scale\""); At != std::string::npos; At = Text.find("\"resolution_scale\"", At + 40))
		Text.insert(At, "\"traffic\": 3, ");
	PresetTable T;
	std::string Err;
	HTS_CHECK_MSG(T.Load(Text, Err), Err);
	GraphicsSettings G; G.Traffic = 1;
	T.Apply(G, PresetLow);
	HTS_CHECK_EQ(G.Traffic, 1);
}
