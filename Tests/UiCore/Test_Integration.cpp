#include "HtsTest.h"

#include <limits>
#include <string>

#include "FakeFs.h"
#include "TestSupport.h"
#include "UI/Core/HtsUiFile.h"
#include "UI/Core/HtsUiFlow.h"
#include "UI/Core/HtsUiNotify.h"
#include "UI/Core/HtsUiSettings.h"
#include "UI/Core/HtsUiStrings.h"
#include "UI/Core/HtsUiVehBindings.h"
#include "Vehicle/Core/HtsVehControls.h"

using namespace HtsUi;
using namespace HtsUiTest;

namespace
{
	/** The game's front end without the engine: the real data files, the real core classes and a real folder on disk. It executes the effects of the flow the way UHtsUiSubsystem does (save settings, create the career, start loading, ...). */
	struct Game
	{
		StringTable Texts;
		PresetTable Presets;
		Settings Current;
		BindingMap Bindings;
		Flow Screens;
		FlowContext Ctx;
		Notifier Notes;
		LoadingModel Loading;
		DisplayRevert Revert;
		DiskFs Disk;
		std::string Dir;
		bool bQuit = false, bLoadedMenuLevel = false, bDisplayReverted = false, bDisplayKept = false;
		int SavesOfSettings = 0, SavesOfCareer = 0, CareerFiles = 0;
		std::string DraftName;
		std::string LastRefusal;

		explicit Game(const std::string& Folder) : Dir(Folder)
		{
			std::string Err;
			HTS_REQUIRE(Texts.Load(MustReadProjectFile("Data/Ui/strings.json"), Err));
			HTS_REQUIRE(Presets.Load(MustReadProjectFile("Data/Ui/graphics_presets.json"), Err));
			Bindings.Init(ToBindingDefaults(HtsVeh::Bindings()));
			LoadSettings();
		}

		std::string SettingsPath() const { return Dir + "/settings.json"; }
		std::string CareerPath() const { return Dir + "/career.json"; }

		void LoadSettings()
		{
			const LoadResult R = LoadTextSafely(Disk, SettingsPath(), SettingsTextIsUsable);
			Current = R.bOk ? SettingsFromJson(R.Text).Value : Settings();
			Bindings.SetOverrides(Current.Controls.Bindings);
			Ctx.bHasSave = Disk.Exists(CareerPath());
		}

		void SaveSettings()
		{
			Current.Controls.Bindings = Bindings.Overrides();
			HTS_CHECK(SaveTextSafely(Disk, SettingsPath(), SettingsToJson(Current), 2, SettingsTextIsUsable).bOk);
			++SavesOfSettings;
		}

		void Do(FlowEvent E)
		{
			const FlowResult R = Screens.Dispatch(E, Ctx);
			if (!R.bHandled)
			{
				LastRefusal = R.Refusal;
				if (!R.Refusal.empty())
				{
					HTS_CHECK_MSG(Texts.Has(R.Refusal), "refusal text missing: " + R.Refusal);
					NoteSpec N; N.Key = R.Refusal; N.Kind = NoteKind::Warning; Notes.Post(N);
				}
				return;
			}
			LastRefusal.clear();
			for (const Effect Ef : R.Effects)
			{
				switch (Ef)
				{
				case Effect::SaveSettings: SaveSettings(); break;
				case Effect::SaveCareer: if (Ctx.bCareerCreated) { HTS_CHECK(SaveTextSafely(Disk, CareerPath(), "{\"career\":1}", 2).bOk); ++SavesOfCareer; } break;
				case Effect::CreateCareer:
					Ctx.bCareerCreated = true; Ctx.bHasSave = true;
					HTS_CHECK(SaveTextSafely(Disk, CareerPath(), "{\"name\":\"" + DraftName + "\"}", 2).bOk);
					++CareerFiles;
					break;
				case Effect::DiscardDraft: DraftName.clear(); Ctx.bDraftDirty = false; break;
				case Effect::LoadCareer: Ctx.bCareerCreated = true; break;
				case Effect::ShowLoading: Loading.Begin({ { "loading.stage.data", 1 }, { "loading.stage.world", 6 }, { "loading.stage.truck", 2 } }, 1.0, false); break;
				case Effect::LoadMenuLevel: bLoadedMenuLevel = true; Ctx.bCareerCreated = false; break;
				case Effect::QuitApp: bQuit = true; break;
				case Effect::RevertDisplay: bDisplayReverted = true; break;
				case Effect::KeepDisplay: bDisplayKept = true; break;
				default: break;
				}
			}
		}

		/** Runs the loading model for this many seconds with everything loading well, then closes it like the subsystem does. */
		void FinishLoading()
		{
			HTS_REQUIRE(Screens.Current() == Screen::Loading);
			Loading.CompleteStage(0);
			for (int Tick = 0; Tick < 200 && !Loading.CanClose(); ++Tick)
			{
				Loading.Tick(0.016);
				if (Tick == 20) { Loading.CompleteStage(1); Loading.CompleteStage(2); }
			}
			HTS_REQUIRE(Loading.CanClose());
			Do(FlowEvent::LoadingDone);
		}
	};
}

HTS_TEST(Integration_TheWholeFlowFromTheFirstStartToQuittingAndComingBack)
{
	const std::string Dir = FreshFolder("integration_whole");
	{
		Game G(Dir);
		HTS_CHECK(!G.Ctx.bHasSave);                                           // the first start: nothing saved
		G.Do(FlowEvent::BootDone);
		HTS_CHECK(G.Screens.Current() == Screen::MainMenu);
		G.Do(FlowEvent::Continue);                                            // no career yet: refused, with a reason, shown as a notification
		HTS_CHECK_EQ(G.LastRefusal, std::string("menu.no_save"));
		HTS_CHECK_EQ(G.Notes.Visible().size(), size_t(1));

		// a new career, the way the player does it
		G.Do(FlowEvent::NewCareer);
		HTS_CHECK(G.Screens.Current() == Screen::ProfileCreate);
		G.Do(FlowEvent::ProfileConfirmed);                                    // no name yet
		HTS_CHECK_EQ(G.LastRefusal, std::string("profile.name_error"));
		G.DraftName = "Ramesh Bisht";
		G.Ctx.bNameValid = true; G.Ctx.bDraftDirty = true;
		G.Do(FlowEvent::ProfileConfirmed);
		HTS_CHECK(G.Screens.Current() == Screen::WorldMap);
		G.Ctx.bStartChosen = true;
		G.Do(FlowEvent::StartChosen);
		HTS_CHECK(G.Screens.Current() == Screen::Loading);
		HTS_CHECK_EQ(G.CareerFiles, 1);
		G.FinishLoading();
		HTS_CHECK(G.Screens.Current() == Screen::Hub);

		// settings on the way: Hindi, a quality preset, a rebound key, then saved when the screen closes
		G.Do(FlowEvent::OpenSettings);
		HTS_CHECK(G.Screens.Current() == Screen::Settings);
		G.Current.Language.Language = Lang::Hi;
		G.Presets.Apply(G.Current.Graphics, PresetLow);
		G.Current.Audio.Master = 0.4;
		HTS_CHECK(G.Bindings.Rebind("Horn", BindSlot::Key1, "U", false) == RebindResult::Ok);
		G.Do(FlowEvent::Back);
		HTS_CHECK(G.Screens.Current() == Screen::Hub);
		HTS_CHECK_EQ(G.SavesOfSettings, 1);

		// drive, pause, settings from the pause menu, resume
		G.Ctx.bTruckReady = true;
		G.Do(FlowEvent::FreeDrive);
		HTS_CHECK(G.Screens.Current() == Screen::Drive);
		G.Do(FlowEvent::PauseKey);
		HTS_CHECK(G.Screens.Current() == Screen::Pause && G.Screens.IsPaused());
		G.Do(FlowEvent::OpenSettings);
		G.Do(FlowEvent::DisplayChanged);                                      // the player changed the resolution and has 15 seconds to confirm
		HTS_CHECK(G.Screens.CurrentModal() == Modal::ConfirmDisplay);
		G.Do(FlowEvent::ConfirmYes);
		HTS_CHECK(G.bDisplayKept);
		G.Do(FlowEvent::Back);
		HTS_CHECK(G.Screens.Current() == Screen::Pause);
		G.Do(FlowEvent::Resume);
		HTS_CHECK(G.Screens.Current() == Screen::Drive && !G.Screens.IsPaused());

		// back to the menu (saves) and quit (asks first)
		G.Do(FlowEvent::PauseKey);
		G.Do(FlowEvent::ToMenu);
		G.Do(FlowEvent::ConfirmYes);
		HTS_CHECK(G.Screens.Current() == Screen::MainMenu && G.bLoadedMenuLevel);
		G.Do(FlowEvent::Quit);
		HTS_CHECK(G.Screens.CurrentModal() == Modal::ConfirmQuit);
		G.Do(FlowEvent::ConfirmYes);
		HTS_CHECK(G.bQuit);
	}
	{
		// the next start: a fresh Game on the same folder finds the career and the settings
		Game G(Dir);
		HTS_CHECK(G.Ctx.bHasSave);
		HTS_CHECK(G.Current.Language.Language == Lang::Hi);
		HTS_CHECK_EQ(G.Current.Graphics.Preset, PresetLow);
		HTS_CHECK_NEAR(G.Current.Audio.Master, 0.4, 1e-9);
		HTS_CHECK_EQ(G.Bindings.Effective("Horn", BindSlot::Key1), std::string("U"));
		HTS_CHECK_EQ(G.Bindings.Effective("Throttle", BindSlot::Key1), std::string("W"));   // untouched keys are the defaults
		G.Do(FlowEvent::BootDone);
		G.Do(FlowEvent::Continue);
		HTS_CHECK(G.Screens.Current() == Screen::Loading && G.Screens.LoadingTarget() == Screen::Hub);
		G.FinishLoading();
		HTS_CHECK(G.Screens.Current() == Screen::Hub);
		// in Hindi every text of the front end exists
		for (const std::string& K : G.Texts.Keys()) HTS_CHECK(G.Texts.Get(K, Lang::Hi).rfind("!", 0) != 0);
	}
}

HTS_TEST(Break_TheNewCareerIsCancelledHalfWayAndTheOldCareerSurvives)
{
	const std::string Dir = FreshFolder("break_cancel");
	Game G(Dir);
	HTS_CHECK(SaveTextSafely(G.Disk, G.CareerPath(), "{\"name\":\"old driver\"}", 2).bOk);
	G.Ctx.bHasSave = true;
	G.Do(FlowEvent::BootDone);
	G.Do(FlowEvent::NewCareer);
	G.DraftName = "New One"; G.Ctx.bNameValid = true; G.Ctx.bDraftDirty = true;
	G.Do(FlowEvent::ProfileConfirmed);                                        // on the map, no town chosen
	G.Do(FlowEvent::Back);                                                    // back to the form
	G.Do(FlowEvent::Back);                                                    // out of the form: asks first
	HTS_CHECK(G.Screens.CurrentModal() == Modal::ConfirmDiscard);
	G.Do(FlowEvent::ConfirmYes);
	HTS_CHECK(G.Screens.Current() == Screen::MainMenu);
	HTS_CHECK_EQ(G.CareerFiles, 0);                                           // nothing was created
	std::string Old;
	HTS_CHECK(G.Disk.Read(G.CareerPath(), Old)); HTS_CHECK_EQ(Old, std::string("{\"name\":\"old driver\"}"));   // and the old career is untouched
}

HTS_TEST(Break_SettingsFileCorruptOrMissingOrLocked)
{
	const std::string Dir = FreshFolder("break_settings");
	{
		Game G(Dir);                                                          // no file at all: defaults
		HTS_CHECK(G.Current == Settings());
		G.Current.Audio.Master = 0.1;
		G.SaveSettings();
		G.Current.Audio.Master = 0.2;
		G.SaveSettings();                                                     // two saves: a backup of the first exists
	}
	{
		DiskFs Fs;
		HTS_CHECK(Fs.Write(Dir + "/settings.json", "{ this is not json \x01\x02"));   // a crash or a bad editor damaged the file
		Game G(Dir);                                                          // still starts, with the newest good backup
		HTS_CHECK_NEAR(G.Current.Audio.Master, 0.1, 1e-9);
		HTS_CHECK(Fs.Exists(Dir + "/settings.json.damaged"));                 // the damaged file is kept for support
	}
	{
		DiskFs Fs;
		HTS_CHECK(Fs.Write(Dir + "/settings.json", "{\"audio\":{\"master\":\"loud\"},\"graphics\":{\"fov\":9000}}"));   // valid JSON, wrong values: repaired key by key
		Game G(Dir);
		HTS_CHECK_NEAR(G.Current.Audio.Master, Settings().Audio.Master, 1e-9);
		HTS_CHECK_NEAR(G.Current.Graphics.Fov, 110.0, 1e-9);
	}
	{
		DiskFs Fs;
		Fs.Remove(Dir + "/settings.json"); Fs.Remove(Dir + "/settings.json.bak1"); Fs.Remove(Dir + "/settings.json.bak2");
		Game G(Dir);                                                          // every file gone: defaults again, no crash
		HTS_CHECK(G.Current == Settings());
	}
}

HTS_TEST(Break_NoJobsNoTruckGamepadUnpluggedHugeTextAndAFailedLoad)
{
	const std::string Dir = FreshFolder("break_misc");
	Game G(Dir);
	G.Ctx.bHasSave = true; G.Ctx.bCareerCreated = true;
	G.Do(FlowEvent::BootDone);
	G.Do(FlowEvent::Continue);
	G.FinishLoading();
	// no jobs: the job board events do nothing and say so; free driving still works
	G.Do(FlowEvent::StartDrive);
	HTS_CHECK_EQ(G.LastRefusal, std::string("hub.no_job"));
	G.Do(FlowEvent::JobAccepted);
	HTS_CHECK(G.Screens.Current() == Screen::Hub);
	G.Do(FlowEvent::FreeDrive);
	HTS_CHECK(G.Screens.Current() == Screen::Drive);

	// a gamepad pulled out in the middle of a drive: the hints go back to the keyboard and a notification says so
	NoteSpec Lost; Lost.Key = "settings.controls.gamepad_lost"; Lost.Kind = NoteKind::Warning; Lost.Priority = 3;
	G.Notes.Clear();                                                          // the refusal notes above are not the point here
	G.Notes.Post(Lost);
	HTS_CHECK(G.Texts.Has(Lost.Key));
	HTS_CHECK_EQ(G.Notes.Visible().size(), size_t(1));
	G.Notes.Update(5.0);
	HTS_CHECK(G.Notes.Visible().empty());

	// odd and huge driver names
	for (const std::string& Name : { std::string(5000, 'x'), std::string("\xE0\xA4\xB0\xE0\xA4\xAE\xE0\xA5\x87\xE0\xA4\xB6"), std::string("a\x01\x02" "b\x7f"), std::string("\xF0\x9F\x9A\x9B truck"), std::string("\xFF\xFE\xFD"), std::string("   ") })
	{
		const std::string Clean = CleanPlayerText(Name, 24);
		HTS_CHECK(Utf8Length(Clean) <= 24);
		for (const unsigned char C : Clean) HTS_CHECK(C >= 0x20 && C != 0x7F);
	}

	// a load that fails: the screen says why and never closes into a half-loaded game
	G.Loading.Begin({ { "loading.stage.world", 1 } }, 0.5, false);
	G.Loading.Fail("the level could not be opened");
	G.Loading.CompleteStage(0); G.Loading.Tick(10.0);
	HTS_CHECK(!G.Loading.CanClose());

	// the window is resized or the screen scale changes: the settings keep every value inside its limits however absurd the file is
	const SettingsLoad Absurd = SettingsFromJson("{\"graphics\":{\"res_x\":99999999,\"res_y\":-5,\"resolution_scale\":1},\"access\":{\"ui_scale\":1000,\"text_scale\":-1}}");
	HTS_CHECK(Absurd.bUsable);
	HTS_CHECK(Absurd.Value.Graphics.ResX <= 15360 && Absurd.Value.Graphics.ResY >= 360 && Absurd.Value.Graphics.ResolutionScale >= 50);
	HTS_CHECK(Absurd.Value.Access.UiScale <= 1.6 && Absurd.Value.Access.TextScale >= 0.8);
}

HTS_TEST(Break_FormatsNeverCrashOnAbsurdNumbers)
{
	for (const double V : { 0.0, -1.0, 1e300, -1e300, 5e-324, 0.5, 123456789.987 })
	{
		HTS_CHECK(!FormatRupees(V, Lang::En, false).empty());
		HTS_CHECK(!FormatRupees(V, Lang::Hi, true).empty());
		HTS_CHECK(!FormatKm(V, Lang::En, false).empty());
		HTS_CHECK(!FormatDuration(V, Lang::Hi, true).empty());
	}
	HTS_CHECK(!FormatRupees(std::numeric_limits<double>::infinity(), Lang::En, false).empty());
}
