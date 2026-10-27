#include "UI/Core/HtsUiSettings.h"

#include <algorithm>
#include <cmath>

#include "World/Core/HtsWorldJson.h"

namespace HtsUi
{
	namespace
	{
		using UiSetJson = HtsWorld::Json;
		using UiSetProblems = std::vector<std::string>;

		/** An integer member: absent = untouched, not a whole number = problem and untouched, outside the range = clamped with a problem. */
		void UiSetInt(const UiSetJson* Obj, const char* Section, const char* Key, int& Value, int Lo, int Hi, UiSetProblems& P)
		{
			const UiSetJson* V = Obj ? Obj->Find(Key) : nullptr;
			if (!V) return;
			const std::string Name = std::string(Section) + "." + Key;
			if (!V->IsNumber() || !std::isfinite(V->Number) || std::fabs(V->Number - std::round(V->Number)) > 1e-9)
			{
				P.push_back(Name + ": not a whole number, the default is used");
				return;
			}
			const double Clamped = std::fmax(static_cast<double>(Lo), std::fmin(static_cast<double>(Hi), V->Number));
			if (Clamped != V->Number) P.push_back(Name + ": outside " + std::to_string(Lo) + " .. " + std::to_string(Hi) + ", clamped");
			Value = static_cast<int>(Clamped);
		}

		void UiSetNum(const UiSetJson* Obj, const char* Section, const char* Key, double& Value, double Lo, double Hi, UiSetProblems& P)
		{
			const UiSetJson* V = Obj ? Obj->Find(Key) : nullptr;
			if (!V) return;
			const std::string Name = std::string(Section) + "." + Key;
			if (!V->IsNumber() || !std::isfinite(V->Number))
			{
				P.push_back(Name + ": not a number, the default is used");
				return;
			}
			const double Clamped = std::fmax(Lo, std::fmin(Hi, V->Number));
			if (Clamped != V->Number) P.push_back(Name + ": outside " + std::to_string(Lo) + " .. " + std::to_string(Hi) + ", clamped");
			Value = Clamped;
		}

		void UiSetBool(const UiSetJson* Obj, const char* Section, const char* Key, bool& Value, UiSetProblems& P)
		{
			const UiSetJson* V = Obj ? Obj->Find(Key) : nullptr;
			if (!V) return;
			if (!V->IsBool()) { P.push_back(std::string(Section) + "." + Key + ": not true or false, the default is used"); return; }
			Value = V->bValue;
		}

		const UiSetJson* UiSetSection(const UiSetJson& Root, const char* Name, UiSetProblems& P)
		{
			const UiSetJson* S = Root.Find(Name);
			if (!S) return nullptr;
			if (!S->IsObject()) { P.push_back(std::string(Name) + ": not an object, the defaults are used"); return nullptr; }
			return S;
		}

		bool UiSetActionNameIsValid(const std::string& N)
		{
			if (N.empty() || N.size() > 40) return false;
			for (const char C : N) if (!((C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z') || (C >= '0' && C <= '9') || C == '_')) return false;
			return true;
		}

		std::string UiSetJsonText(const UiSetJson& J)
		{
			HtsWorld::JsonWriter W;
			W.Value(J);
			return W.Output();
		}

		constexpr size_t UiSetDevicesMaxBytes = 256 * 1024;   // the devices object of one machine is a few kilobytes; more is a damaged file

		void UiSetWriteBindings(HtsWorld::JsonWriter& W, const std::map<std::string, BindingOverride>& Map)
		{
			W.BeginObject();
			for (const auto& [Action, O] : Map)
			{
				W.Key(Action).BeginObject();
				if (O.bKey1) W.Key("key1").Str(O.Key1);
				if (O.bKey2) W.Key("key2").Str(O.Key2);
				if (O.bPad) W.Key("pad").Str(O.Pad);
				W.EndObject();
			}
			W.EndObject();
		}

		void UiSetReadSlot(const UiSetJson& Entry, const char* Key, bool& bSet, std::string& Out, const std::string& Action, UiSetProblems& P)
		{
			const UiSetJson* V = Entry.Find(Key);
			if (!V) return;
			if (!V->IsString() || (!V->Text.empty() && !BindingMap::KeyNameIsValid(V->Text)))
			{
				P.push_back("controls.bindings." + Action + "." + Key + ": not a key name, ignored");
				return;
			}
			bSet = true;
			Out = V->Text;
		}
	}

	const char* GearboxModeCode(GearboxMode M)
	{
		switch (M)
		{
		case GearboxMode::Auto: return "auto";
		case GearboxMode::Pure: return "pure";
		default: return "manual";
		}
	}

	bool ParseGearboxMode(std::string_view Code, GearboxMode& M)
	{
		if (Code == "auto") { M = GearboxMode::Auto; return true; }
		if (Code == "manual") { M = GearboxMode::Manual; return true; }
		if (Code == "pure" || Code == "manual_clutch" || Code == "clutch") { M = GearboxMode::Pure; return true; }
		return false;
	}

	GearboxMode NextGearboxMode(GearboxMode M, int Step)
	{
		const int V = static_cast<int>(M);
		if (V < 0 || V > 2) return GearboxMode::Manual;
		return static_cast<GearboxMode>(((V + Step) % 3 + 3) % 3);
	}

	const char* GearboxModeSettingsKey(GearboxMode M)
	{
		switch (M)
		{
		case GearboxMode::Auto: return "settings.gameplay.gearbox_mode.auto";
		case GearboxMode::Pure: return "settings.gameplay.gearbox_mode.pure";
		default: return "settings.gameplay.gearbox_mode.manual";
		}
	}

	const char* GearboxModeHudKey(GearboxMode M)
	{
		switch (M)
		{
		case GearboxMode::Auto: return "hud.gearbox_mode.auto";
		case GearboxMode::Pure: return "hud.gearbox_mode.pure";
		default: return "hud.gearbox_mode.manual";
		}
	}

	bool operator==(const GraphicsSettings& A, const GraphicsSettings& B)
	{
		return A.Preset == B.Preset && A.WindowModeValue == B.WindowModeValue && A.ResX == B.ResX && A.ResY == B.ResY && A.bVSync == B.bVSync && A.FpsCap == B.FpsCap && A.ResolutionScale == B.ResolutionScale && A.Aa == B.Aa
			&& A.ViewDistance == B.ViewDistance && A.Shadows == B.Shadows && A.Textures == B.Textures && A.Effects == B.Effects && A.Foliage == B.Foliage && A.Post == B.Post && A.Mirrors == B.Mirrors && A.Traffic == B.Traffic
			&& A.Fov == B.Fov && A.bMotionBlur == B.bMotionBlur;
	}

	bool operator==(const Settings& A, const Settings& B)
	{
		const auto& CA = A.Controls;
		const auto& CB = B.Controls;
		bool bBindings = CA.Bindings.size() == CB.Bindings.size();
		if (bBindings)
		{
			for (const auto& [Name, O] : CA.Bindings)
			{
				const auto It = CB.Bindings.find(Name);
				if (It == CB.Bindings.end() || It->second.bKey1 != O.bKey1 || It->second.bKey2 != O.bKey2 || It->second.bPad != O.bPad || It->second.Key1 != O.Key1 || It->second.Key2 != O.Key2 || It->second.Pad != O.Pad) { bBindings = false; break; }
			}
		}
		return A.Version == B.Version && UiSetJsonText(CA.Devices) == UiSetJsonText(CB.Devices) && A.Graphics == B.Graphics && A.Audio.Master == B.Audio.Master && A.Audio.Engine == B.Audio.Engine && A.Audio.World == B.Audio.World && A.Audio.Music == B.Audio.Music
			&& A.Audio.Ui == B.Audio.Ui && A.Audio.Voice == B.Audio.Voice && A.Audio.bMuteUnfocused == B.Audio.bMuteUnfocused
			&& CA.MouseSens == CB.MouseSens && CA.SteerSens == CB.SteerSens && CA.Deadzone == CB.Deadzone && CA.bVibration == CB.bVibration && CA.bInvertLook == CB.bInvertLook && bBindings
			&& A.Gameplay.Assist == B.Gameplay.Assist && A.Gameplay.Economy == B.Gameplay.Economy && A.Gameplay.Hud == B.Gameplay.Hud && A.Gameplay.bHints == B.Gameplay.bHints && A.Gameplay.bEngineRunning == B.Gameplay.bEngineRunning && A.Gameplay.Gearbox == B.Gameplay.Gearbox && A.Gameplay.CabFovDeg == B.Gameplay.CabFovDeg && A.Gameplay.bLookIntoTurns == B.Gameplay.bLookIntoTurns && A.Gameplay.bMirrors == B.Gameplay.bMirrors && A.Gameplay.bMapTilt == B.Gameplay.bMapTilt
			&& A.Access.UiScale == B.Access.UiScale && A.Access.TextScale == B.Access.TextScale && A.Access.HudOpacity == B.Access.HudOpacity && A.Access.ColourBlind == B.Access.ColourBlind
			&& A.Access.bSubtitles == B.Access.bSubtitles && A.Access.bReduceMotion == B.Access.bReduceMotion && A.Access.bHighContrast == B.Access.bHighContrast
			&& A.Language.Language == B.Language.Language && A.Language.bDevanagariDigits == B.Language.bDevanagariDigits;
	}

	// ------------------------------------------------------------------------------------------------ the file

	std::string SettingsToJson(const Settings& S)
	{
		auto Section = [](auto&& Fill)
		{
			HtsWorld::JsonWriter W;
			Fill(W);
			return W.Output();
		};
		const GraphicsSettings& G = S.Graphics;
		const std::string Graphics = Section([&](HtsWorld::JsonWriter& W)
		{
			W.BeginObject().Key("preset").Int(G.Preset).Key("window_mode").Int(G.WindowModeValue).Key("res_x").Int(G.ResX).Key("res_y").Int(G.ResY).Key("vsync").Bool(G.bVSync).Key("fps_cap").Int(G.FpsCap)
				.Key("resolution_scale").Int(G.ResolutionScale).Key("aa").Int(G.Aa).Key("view_distance").Int(G.ViewDistance).Key("shadows").Int(G.Shadows).Key("textures").Int(G.Textures).Key("effects").Int(G.Effects)
				.Key("foliage").Int(G.Foliage).Key("post").Int(G.Post).Key("mirrors").Int(G.Mirrors).Key("traffic").Int(G.Traffic).Key("fov").Num(G.Fov).Key("motion_blur").Bool(G.bMotionBlur).EndObject();
		});
		const AudioSettings& A = S.Audio;
		const std::string Audio = Section([&](HtsWorld::JsonWriter& W)
		{
			W.BeginObject().Key("master").Num(A.Master).Key("engine").Num(A.Engine).Key("world").Num(A.World).Key("music").Num(A.Music).Key("ui").Num(A.Ui).Key("voice").Num(A.Voice).Key("mute_unfocused").Bool(A.bMuteUnfocused).EndObject();
		});
		const ControlSettings& C = S.Controls;
		const std::string Controls = Section([&](HtsWorld::JsonWriter& W)
		{
			W.BeginObject().Key("mouse_sens").Num(C.MouseSens).Key("steer_sens").Num(C.SteerSens).Key("deadzone").Num(C.Deadzone).Key("vibration").Bool(C.bVibration).Key("invert_look").Bool(C.bInvertLook).Key("bindings");
			UiSetWriteBindings(W, C.Bindings);
			if (C.Devices.IsObject()) W.Key("devices").Value(C.Devices);
			W.EndObject();
		});
		const GameplaySettings& P = S.Gameplay;
		const std::string Gameplay = Section([&](HtsWorld::JsonWriter& W)
		{
			W.BeginObject().Key("assist").Int(P.Assist).Key("economy").Int(P.Economy).Key("hud").Int(P.Hud).Key("hints").Bool(P.bHints).Key("engine_running").Bool(P.bEngineRunning).Key("gearbox_mode").Str(GearboxModeCode(P.Gearbox)).Key("cab_fov").Num(P.CabFovDeg).Key("look_into_turns").Bool(P.bLookIntoTurns).Key("mirrors").Bool(P.bMirrors).Key("map_tilt").Bool(P.bMapTilt).EndObject();
		});
		const AccessSettings& X = S.Access;
		const std::string Access = Section([&](HtsWorld::JsonWriter& W)
		{
			W.BeginObject().Key("ui_scale").Num(X.UiScale).Key("text_scale").Num(X.TextScale).Key("hud_opacity").Num(X.HudOpacity).Key("colour_blind").Int(X.ColourBlind).Key("subtitles").Bool(X.bSubtitles)
				.Key("reduce_motion").Bool(X.bReduceMotion).Key("high_contrast").Bool(X.bHighContrast).EndObject();
		});
		const std::string Language = Section([&](HtsWorld::JsonWriter& W)
		{
			W.BeginObject().Key("language").Str(LangCode(S.Language.Language)).Key("digits").Bool(S.Language.bDevanagariDigits).EndObject();
		});
		// one section per line: a person who opens the file can read and edit it
		return "{\n\"version\":" + std::to_string(S.Version) + ",\n\"graphics\":" + Graphics + ",\n\"audio\":" + Audio + ",\n\"controls\":" + Controls + ",\n\"gameplay\":" + Gameplay + ",\n\"access\":" + Access + ",\n\"language\":" + Language + "\n}\n";
	}

	SettingsLoad SettingsFromJson(std::string_view Text)
	{
		SettingsLoad R;
		UiSetJson Root;
		std::string Error;
		if (!HtsWorld::ParseJson(Text, Root, Error))
		{
			R.Problems.push_back("the settings file is not valid JSON: " + Error);
			return R;
		}
		if (!Root.IsObject())
		{
			R.Problems.push_back("the settings file is not a JSON object");
			return R;
		}
		R.bUsable = true;
		UiSetProblems& P = R.Problems;
		Settings& S = R.Value;

		int FileVersion = 1;
		if (const UiSetJson* V = Root.Find("version"))
		{
			if (V->IsNumber() && V->Number >= 1.0 && V->Number < 1e6) FileVersion = static_cast<int>(V->Number);   // a wild number is the first version
			if (V->IsNumber() && V->Number > Settings::CurrentVersion) P.push_back("the file is from a newer version of the game (" + std::to_string(static_cast<int>(V->Number)) + "): what this version understands was read");
		}

		if (const UiSetJson* J = UiSetSection(Root, "graphics", P))
		{
			GraphicsSettings& G = S.Graphics;
			UiSetInt(J, "graphics", "preset", G.Preset, 0, 4, P);
			UiSetInt(J, "graphics", "window_mode", G.WindowModeValue, 0, 2, P);
			UiSetInt(J, "graphics", "res_x", G.ResX, 640, 15360, P);
			UiSetInt(J, "graphics", "res_y", G.ResY, 360, 8640, P);
			UiSetBool(J, "graphics", "vsync", G.bVSync, P);
			UiSetInt(J, "graphics", "fps_cap", G.FpsCap, 0, 360, P);
			if (G.FpsCap != 0 && G.FpsCap < 30) { G.FpsCap = 30; P.push_back("graphics.fps_cap: below 30, raised to 30"); }
			UiSetInt(J, "graphics", "resolution_scale", G.ResolutionScale, 50, 100, P);
			UiSetInt(J, "graphics", "aa", G.Aa, 0, 2, P);
			UiSetInt(J, "graphics", "view_distance", G.ViewDistance, 0, 3, P);
			UiSetInt(J, "graphics", "shadows", G.Shadows, 0, 3, P);
			UiSetInt(J, "graphics", "textures", G.Textures, 0, 3, P);
			UiSetInt(J, "graphics", "effects", G.Effects, 0, 3, P);
			UiSetInt(J, "graphics", "foliage", G.Foliage, 0, 3, P);
			UiSetInt(J, "graphics", "post", G.Post, 0, 3, P);
			UiSetInt(J, "graphics", "mirrors", G.Mirrors, 0, 3, P);
			UiSetInt(J, "graphics", "traffic", G.Traffic, 0, 3, P);
			UiSetNum(J, "graphics", "fov", G.Fov, 60.0, 110.0, P);
			UiSetBool(J, "graphics", "motion_blur", G.bMotionBlur, P);
		}
		if (const UiSetJson* J = UiSetSection(Root, "audio", P))
		{
			AudioSettings& A = S.Audio;
			UiSetNum(J, "audio", "master", A.Master, 0.0, 1.0, P);
			UiSetNum(J, "audio", "engine", A.Engine, 0.0, 1.0, P);
			UiSetNum(J, "audio", "world", A.World, 0.0, 1.0, P);
			UiSetNum(J, "audio", "music", A.Music, 0.0, 1.0, P);
			UiSetNum(J, "audio", "ui", A.Ui, 0.0, 1.0, P);
			UiSetNum(J, "audio", "voice", A.Voice, 0.0, 1.0, P);
			UiSetBool(J, "audio", "mute_unfocused", A.bMuteUnfocused, P);
		}
		if (const UiSetJson* J = UiSetSection(Root, "controls", P))
		{
			ControlSettings& C = S.Controls;
			UiSetNum(J, "controls", "mouse_sens", C.MouseSens, 0.2, 3.0, P);
			UiSetNum(J, "controls", "steer_sens", C.SteerSens, 0.3, 2.0, P);
			UiSetNum(J, "controls", "deadzone", C.Deadzone, 0.0, 0.5, P);
			UiSetBool(J, "controls", "vibration", C.bVibration, P);
			UiSetBool(J, "controls", "invert_look", C.bInvertLook, P);
			if (const UiSetJson* D = J->Find("devices"))
			{
				if (!D->IsObject()) P.push_back("controls.devices: not an object, ignored");
				else if (UiSetJsonText(*D).size() > UiSetDevicesMaxBytes) P.push_back("controls.devices: too big, ignored");
				else C.Devices = *D;
			}
			if (const UiSetJson* B = J->Find("bindings"))
			{
				if (!B->IsObject()) P.push_back("controls.bindings: not an object, ignored");
				else
				{
					for (size_t I = 0; I < B->Keys.size() && I < B->Items.size(); ++I)
					{
						const std::string& Action = B->Keys[I];
						const UiSetJson& E = B->Items[I];
						if (!UiSetActionNameIsValid(Action) || !E.IsObject()) { P.push_back("controls.bindings." + Action.substr(0, 40) + ": not an action, ignored"); continue; }
						BindingOverride O;
						UiSetReadSlot(E, "key1", O.bKey1, O.Key1, Action, P);
						UiSetReadSlot(E, "key2", O.bKey2, O.Key2, Action, P);
						UiSetReadSlot(E, "pad", O.bPad, O.Pad, Action, P);
						if (O.bKey1 || O.bKey2 || O.bPad) C.Bindings[Action] = O;
					}
				}
			}
		}
		if (const UiSetJson* J = UiSetSection(Root, "gameplay", P))
		{
			GameplaySettings& G = S.Gameplay;
			UiSetInt(J, "gameplay", "assist", G.Assist, 0, 2, P);
			UiSetInt(J, "gameplay", "economy", G.Economy, 0, 2, P);
			UiSetInt(J, "gameplay", "hud", G.Hud, 0, 1, P);
			UiSetBool(J, "gameplay", "hints", G.bHints, P);
			if (FileVersion >= 2) UiSetBool(J, "gameplay", "engine_running", G.bEngineRunning, P);   // a version 1 file holds the old default, not a choice
			if (const UiSetJson* M = J->Find("gearbox_mode"))
			{
				GearboxMode Parsed = G.Gearbox;
				if (M->IsString() && ParseGearboxMode(M->Text, Parsed)) G.Gearbox = Parsed;
				else P.push_back("gameplay.gearbox_mode: not auto, manual or pure, the default is used");
			}
			UiSetNum(J, "gameplay", "cab_fov", G.CabFovDeg, 60.0, 110.0, P);
			UiSetBool(J, "gameplay", "look_into_turns", G.bLookIntoTurns, P);
			UiSetBool(J, "gameplay", "mirrors", G.bMirrors, P);
			UiSetBool(J, "gameplay", "map_tilt", G.bMapTilt, P);
		}
		if (const UiSetJson* J = UiSetSection(Root, "access", P))
		{
			AccessSettings& X = S.Access;
			UiSetNum(J, "access", "ui_scale", X.UiScale, 0.8, 1.6, P);
			UiSetNum(J, "access", "text_scale", X.TextScale, 0.8, 1.6, P);
			UiSetNum(J, "access", "hud_opacity", X.HudOpacity, 0.3, 1.0, P);
			UiSetInt(J, "access", "colour_blind", X.ColourBlind, 0, 3, P);
			UiSetBool(J, "access", "subtitles", X.bSubtitles, P);
			UiSetBool(J, "access", "reduce_motion", X.bReduceMotion, P);
			UiSetBool(J, "access", "high_contrast", X.bHighContrast, P);
		}
		if (const UiSetJson* J = UiSetSection(Root, "language", P))
		{
			if (const UiSetJson* L = J->Find("language"))
			{
				Lang Parsed = S.Language.Language;
				if (L->IsString() && ParseLang(L->Text, Parsed)) S.Language.Language = Parsed;
				else P.push_back("language.language: not a language the game has (en, hi), the default is used");
			}
			UiSetBool(J, "language", "digits", S.Language.bDevanagariDigits, P);
		}
		return R;
	}

	bool SettingsTextIsUsable(const std::string& Text)
	{
		return SettingsFromJson(Text).bUsable;
	}

	// ------------------------------------------------------------------------------------------------ presets

	bool PresetTable::Load(std::string_view JsonText, std::string& Error)
	{
		Presets.clear();
		HtsWorld::Json Root;
		if (!HtsWorld::ParseJson(JsonText, Root, Error)) return false;
		const HtsWorld::Json* Arr = Root.IsObject() ? Root.Find("presets") : nullptr;
		if (!Arr || !Arr->IsArray() || Arr->Items.size() != 4)
		{
			Error = "\"presets\" must be an array of exactly four presets (low, medium, high, epic)";
			return false;
		}
		std::vector<GraphicsSettings> Out;
		for (size_t I = 0; I < 4; ++I)
		{
			const HtsWorld::Json& E = Arr->Items[I];
			if (!E.IsObject()) { Error = "presets[" + std::to_string(I) + "] is not an object"; return false; }
			GraphicsSettings G;
			UiSetProblems P;
			const std::string Name = "presets[" + std::to_string(I) + "]";
			auto Need = [&](const char* Key, int& Value, int Lo, int Hi)
			{
				UiSetInt(&E, Name.c_str(), Key, Value, Lo, Hi, P);
				if (!E.Find(Key)) P.push_back(Name + "." + Key + ": missing");
			};
			Need("view_distance", G.ViewDistance, 0, 3); Need("shadows", G.Shadows, 0, 3); Need("textures", G.Textures, 0, 3); Need("effects", G.Effects, 0, 3);
			Need("foliage", G.Foliage, 0, 3); Need("post", G.Post, 0, 3); Need("mirrors", G.Mirrors, 0, 3); Need("traffic", G.Traffic, 0, 3);
			Need("resolution_scale", G.ResolutionScale, 50, 100); Need("aa", G.Aa, 0, 2);
			if (!P.empty()) { Error = P.front(); return false; }
			G.Preset = static_cast<int>(I);
			Out.push_back(G);
		}
		Presets = std::move(Out);
		return true;
	}

	void PresetTable::Apply(GraphicsSettings& G, int Preset) const
	{
		if (Preset < 0 || Preset > 3 || Presets.size() != 4) return;
		const GraphicsSettings& P = Presets[static_cast<size_t>(Preset)];
		G.ViewDistance = P.ViewDistance; G.Shadows = P.Shadows; G.Textures = P.Textures; G.Effects = P.Effects; G.Foliage = P.Foliage; G.Post = P.Post;
		G.Mirrors = P.Mirrors; G.Traffic = P.Traffic; G.ResolutionScale = P.ResolutionScale; G.Aa = P.Aa;
		G.Preset = Preset;
	}

	int PresetTable::Detect(const GraphicsSettings& G) const
	{
		for (size_t I = 0; I < Presets.size(); ++I)
		{
			const GraphicsSettings& P = Presets[I];
			if (G.ViewDistance == P.ViewDistance && G.Shadows == P.Shadows && G.Textures == P.Textures && G.Effects == P.Effects && G.Foliage == P.Foliage && G.Post == P.Post
				&& G.Mirrors == P.Mirrors && G.Traffic == P.Traffic && G.ResolutionScale == P.ResolutionScale && G.Aa == P.Aa) return static_cast<int>(I);
		}
		return PresetCustom;
	}

	double PresetTable::Cost(const GraphicsSettings& G)
	{
		const double Quality = 3.0 * G.ViewDistance + 4.0 * G.Shadows + 2.0 * G.Textures + 2.0 * G.Effects + 2.0 * G.Foliage + 1.5 * G.Post + 2.0 * G.Mirrors + 2.0 * G.Traffic;
		const double Pixels = (G.ResolutionScale / 100.0) * (G.ResolutionScale / 100.0);   // the cost grows with the rendered pixels
		return Quality + 20.0 * Pixels;
	}

	std::vector<EngineCommand> GraphicsToEngineCommands(const GraphicsSettings& G)
	{
		auto I = [](int V) { return std::to_string(V); };
		static const int AaMethod[3] = { 4, 1, 0 };   // TSR, FXAA, none: r.AntiAliasingMethod
		return {
			{ "sg.ViewDistanceQuality", I(G.ViewDistance) }, { "sg.ShadowQuality", I(G.Shadows) }, { "sg.TextureQuality", I(G.Textures) }, { "sg.EffectsQuality", I(G.Effects) },
			{ "sg.FoliageQuality", I(G.Foliage) }, { "sg.PostProcessQuality", I(G.Post) }, { "r.ScreenPercentage", I(G.ResolutionScale) },
			{ "r.AntiAliasingMethod", I(AaMethod[std::clamp(G.Aa, 0, 2)]) }, { "t.MaxFPS", I(G.FpsCap) }, { "r.VSync", G.bVSync ? "1" : "0" }, { "r.MotionBlurQuality", G.bMotionBlur ? "4" : "0" },
		};
	}

	// ------------------------------------------------------------------------------------------------ display safety

	void DisplayRevert::Begin(const GraphicsSettings& Old, double Seconds)
	{
		if (!bPending) Saved = Old;
		bPending = true;
		Left = Seconds > 0.0 ? Seconds : 0.0;
	}

	bool DisplayRevert::Tick(double Dt)
	{
		if (!bPending) return false;
		if (Dt > 0.0) Left -= Dt;
		if (Left > 0.0) return false;
		Left = 0.0;
		bPending = false;
		return true;
	}

	void DisplayRevert::Confirm()
	{
		bPending = false;
		Left = 0.0;
	}

	bool DisplayRevert::Cancel()
	{
		if (!bPending) return false;
		bPending = false;
		Left = 0.0;
		return true;
	}
}
