// The player's settings as a plain value: graphics, audio, controls, gameplay, accessibility and language (Docs/UI_SYSTEM.md). No Unreal types: reading and writing the settings file, clamping, the quality presets (Data/Ui/graphics_presets.json),
// the engine commands a graphics setting turns into, the control rebinding with conflicts and the display-change safety timer all run in Tests/UiCore. The engine side (UI/HtsUiSubsystem) only applies the result.
// A damaged settings file never stops the game: every key that is wrong falls back to its default and is listed in Problems.
#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "UI/Core/HtsUiStrings.h"
#include "World/Core/HtsWorldJson.h"

namespace HtsUi
{
	// ------------------------------------------------------------------------------------------------ the values

	enum class WindowMode : int { Fullscreen = 0, Borderless = 1, Windowed = 2 };
	constexpr int PresetLow = 0, PresetMedium = 1, PresetHigh = 2, PresetEpic = 3, PresetCustom = 4;

	struct GraphicsSettings
	{
		int Preset = PresetEpic;            // 0 Low .. 3 Epic, 4 Custom (any quality value differs from the preset). Epic since 30 Oct 2026 (the master directive: visual quality first; the state the perf numbers measured): the defaults below are the Epic row of Data/Ui/graphics_presets.json
		int WindowModeValue = static_cast<int>(WindowMode::Borderless);
		int ResX = 1920, ResY = 1080;       // 640x360 .. 15360x8640
		bool bVSync = false;
		int FpsCap = 0;                     // 0 = no limit, else 30 .. 360
		int ResolutionScale = 100;          // percent of the screen resolution that is rendered, 50 .. 100 (the upscaler does the rest)
		int Aa = 0;                         // 0 temporal (TSR), 1 FXAA, 2 off
		int ViewDistance = 3, Shadows = 3, Textures = 3, Effects = 3, Foliage = 3, Post = 3;   // 0 .. 3
		int Mirrors = 3;                    // 0 .. 3
		int Traffic = 2;                    // 0 off, 1 low, 2 normal, 3 dense: a gameplay value, not part of a graphics preset (30 Oct)
		double Fov = 75.0;                  // degrees, 60 .. 110
		bool bMotionBlur = false;
	};

	struct AudioSettings
	{
		double Master = 0.8, Engine = 1.0, World = 1.0, Music = 0.6, Ui = 0.8, Voice = 1.0;   // 0 .. 1
		bool bMuteUnfocused = true;
	};

	struct BindingOverride
	{
		bool bKey1 = false, bKey2 = false, bPad = false;   // which slots the player changed
		std::string Key1, Key2, Pad;                       // "" = deliberately unbound
	};

	struct ControlSettings
	{
		double MouseSens = 1.0;     // 0.2 .. 3
		double SteerSens = 1.0;     // 0.3 .. 2
		double Deadzone = 0.15;     // 0 .. 0.5
		bool bVibration = true;
		bool bInvertLook = false;
		std::map<std::string, BindingOverride> Bindings;   // by action name; only what the player changed (a default that changes with an update reaches everybody who did not touch it)
	};

	/** The transmission the player drives with (Settings > Gameplay, T cycles it in the drive). Auto: automatic box. Manual: the driver shifts up and down, the clutch works for him. Pure: the full manual of ETS2:
	 *  the clutch pedal is needed to start, to shift and to move off, and the engine can stall and the gears grind. The vehicle core has its own enum in the same order (HtsVeh::TransmissionMode); the glue maps by value. */
	enum class GearboxMode : int { Auto = 0, Manual = 1, Pure = 2 };

	const char* GearboxModeCode(GearboxMode M);                       // "auto" | "manual" | "pure": what the settings file holds
	bool ParseGearboxMode(std::string_view Code, GearboxMode& M);     // also reads "manual_clutch" / "clutch" (the first manual with the clutch pedal) as Pure
	GearboxMode NextGearboxMode(GearboxMode M, int Step = 1);         // auto -> manual -> pure -> auto; any other value gives Manual
	const char* GearboxModeSettingsKey(GearboxMode M);                // the text key of the full name ("Pure real"); add ".detail" for the one-line description
	const char* GearboxModeHudKey(GearboxMode M);                     // the text key of the name on the HUD chip (hud.gearbox_mode.*)

	struct GameplaySettings
	{
		int Assist = 1;             // 0 relaxed, 1 normal, 2 strict
		int Economy = 1;            // 0 relaxed, 1 normal, 2 hard
		int Hud = 0;                // 0 full, 1 minimal
		bool bHints = true;
		bool bMirrors = true;       // live reflections in the mirrors of the cab view (hts.Mirrors)
		bool bMapTilt = false;      // the mini map with a slight 3D tilt (hts.MapTilt)
		GearboxMode Gearbox = GearboxMode::Manual;
		double CabFovDeg = 89.0;    // 60 .. 110: the horizontal field of view in the cab view (HtsVeh::Cockpit::FovDeg)
		bool bLookIntoTurns = true;  // in the cab view the head turns toward the bend's tangent point (D-COCK1, producer 1 Nov: on by default; was off: Unity lookIntoBend 0)
		bool bEngineRunning = false; // off: the truck starts cold (engine off, handbrake on, neutral) and the player starts it; on: it is made ready to drive when a drive starts from the menu
	};

	struct AccessSettings
	{
		double UiScale = 1.0;       // 0.8 .. 1.6
		double TextScale = 1.0;     // 0.8 .. 1.6
		double HudOpacity = 1.0;    // 0.3 .. 1
		int ColourBlind = 0;        // 0 off, 1 protan, 2 deutan, 3 tritan
		bool bSubtitles = true;
		bool bReduceMotion = false;
		bool bHighContrast = false;
	};

	struct LanguageSettings
	{
		Lang Language = Lang::En;
		bool bDevanagariDigits = false;
	};

	struct Settings
	{
		static constexpr int CurrentVersion = 3;   // 2: engine_running defaults to off (a true written by version 1 was the old default, not a choice); 3: look_into_turns defaults to on (D-COCK1)
		int Version = CurrentVersion;
		GraphicsSettings Graphics;
		AudioSettings Audio;
		ControlSettings Controls;
		GameplaySettings Gameplay;
		AccessSettings Access;
		LanguageSettings Language;
	};

	bool operator==(const GraphicsSettings& A, const GraphicsSettings& B);
	bool operator==(const Settings& A, const Settings& B);

	// ------------------------------------------------------------------------------------------------ the file

	struct SettingsLoad
	{
		Settings Value;                      // defaults where the file was wrong
		bool bUsable = false;                // the text was a JSON object (false: nothing was read, Value is all defaults)
		std::vector<std::string> Problems;   // one plain sentence per key that was wrong, clamped or ignored
	};

	std::string SettingsToJson(const Settings& S);
	SettingsLoad SettingsFromJson(std::string_view Text);
	/** The validator of the save code: the text is a JSON object (single wrong keys are repaired by SettingsFromJson). */
	bool SettingsTextIsUsable(const std::string& Text);

	// ------------------------------------------------------------------------------------------------ presets and engine commands

	struct PresetTable
	{
		/** Data/Ui/graphics_presets.json: {"presets":[{"id":"low","view_distance":0,...},...]} in order Low, Medium, High, Epic. False with Error when it is unusable. */
		bool Load(std::string_view JsonText, std::string& Error);
		/** Applies the quality values of the preset (not the window, resolution, vsync or fov: those are the player's). A preset number outside 0 .. 3 does nothing. */
		void Apply(GraphicsSettings& G, int Preset) const;
		/** The preset whose quality values G has (0 .. 3), else PresetCustom. */
		int Detect(const GraphicsSettings& G) const;
		/** A relative cost of the quality values (view distance, shadows, textures, effects, foliage, post, mirrors, resolution scale): Low must cost less than Medium (a "Low" that is no lighter is what players hate). */
		static double Cost(const GraphicsSettings& G);
		size_t Count() const { return Presets.size(); }

	private:
		std::vector<GraphicsSettings> Presets;
	};

	struct EngineCommand
	{
		std::string Name;    // an Unreal console variable
		std::string Value;
	};

	/** The console variables a graphics setting turns into (sg.*Quality, r.ScreenPercentage, r.AntiAliasingMethod, r.MotionBlurQuality, t.MaxFPS, r.VSync). The window mode and resolution go through the engine's user settings, not here. */
	std::vector<EngineCommand> GraphicsToEngineCommands(const GraphicsSettings& G);

	// ------------------------------------------------------------------------------------------------ control rebinding

	struct BindingDefault
	{
		std::string Action;       // stable name, e.g. "Horn" (saved in the settings file)
		std::string Group;        // "drive", "view", "system", "reserved", "pause": "pause" is its own context, every other group shares the game context
		std::string Key1, Key2;   // Unreal key names; "" = none
		std::string Pad;          // gamepad key or axis; "" = none
		std::string PadContext;   // the pad key is live only while the gearbox is "auto" or "manual"; "" = always. Two actions may share a pad key only when both contexts are set and differ
	};

	enum class BindSlot : int { Key1 = 0, Key2 = 1, Pad = 2 };

	enum class RebindResult
	{
		Ok,
		Swapped,        // the other action got the key this slot had
		Unchanged,      // the same key was already there
		Conflict,       // another action of the same context uses the key and no swap was asked
		Reserved,       // a key the game keeps for itself (Escape outside the pause actions, the console key, the Windows keys)
		InvalidKey,     // not a key name
		WrongDevice,    // a gamepad key in a keyboard slot or the other way round, or a button where the action needs an axis
		UnknownAction,
	};

	class BindingMap
	{
	public:
		void Init(const std::vector<BindingDefault>& Defaults);
		/** Puts a key in a slot. Key "" clears the slot (an action may be left without a key). With bSwapOnConflict the other action gets the key this slot had; else a conflict is refused and OtherAction names it. */
		RebindResult Rebind(const std::string& Action, BindSlot Slot, const std::string& Key, bool bSwapOnConflict, std::string* OtherAction = nullptr);
		void Reset(const std::string& Action);
		void ResetAll();

		bool Has(const std::string& Action) const;
		/** The key in effect for a slot ("" = none). */
		std::string Effective(const std::string& Action, BindSlot Slot) const;
		bool IsChanged(const std::string& Action) const;
		/** Two actions of one context that share a key after the changes (empty = none). */
		std::vector<std::string> Collisions() const;
		const std::vector<BindingDefault>& Defaults() const { return Defs; }

		/** What the player changed, in the form the settings file stores. */
		std::map<std::string, BindingOverride> Overrides() const;
		/** Puts the stored changes on top of the defaults; a change that is invalid or that would make two actions share a key is dropped and listed (an update may have changed a default). */
		std::vector<std::string> SetOverrides(const std::map<std::string, BindingOverride>& Stored);

		static bool KeyNameIsValid(std::string_view Key);
		static bool KeyIsAxis(std::string_view Key);

	private:
		struct Item
		{
			BindingDefault Def;
			std::string Cur[3];
		};
		int Find(const std::string& Action) const;
		bool ContextsMatch(const Item& A, const Item& B) const;
		/** Do slot SA of A and slot SB of B fight for one key? A pad key shared by two different pad contexts does not. */
		bool SlotsClash(const Item& A, int SA, const Item& B, int SB) const;
		RebindResult Check(const Item& It, BindSlot Slot, const std::string& Key) const;

		std::vector<Item> Items;
		std::vector<BindingDefault> Defs;
	};

	// ------------------------------------------------------------------------------------------------ display change safety

	/** After a resolution or window change the old settings come back by themselves unless the player confirms within the time (the screen may be unreadable on the new mode). */
	class DisplayRevert
	{
	public:
		/** Starts the countdown; Old is what comes back. A second Begin while one runs keeps the first Old (the player may try several modes). */
		void Begin(const GraphicsSettings& Old, double Seconds);
		/** Advances the time; true when the time ran out in this call (the caller applies Old()). */
		bool Tick(double Dt);
		/** Keeps the new settings. */
		void Confirm();
		/** Gives up now: the caller applies Old(). Returns false when nothing was pending. */
		bool Cancel();
		bool IsPending() const { return bPending; }
		double SecondsLeft() const { return Left; }
		const GraphicsSettings& Old() const { return Saved; }

	private:
		bool bPending = false;
		double Left = 0.0;
		GraphicsSettings Saved;
	};
}
