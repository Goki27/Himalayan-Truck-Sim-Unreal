// The controls of the truck in ONE table: every action with its keyboard keys, its gamepad key and the words the HUD and the documentation print. The pawn reads its input through this
// table (no key is written anywhere else), the HUD help lines and the pause menu are built from it, Docs/DRIVING.md copies its markdown (Tests/VehicleCore: run_tests.bat --filter Controls
// --verbose --set md=1 prints it), and the test checks that no key is used twice. Plain C++ (key names are Unreal's FKey names as text), so the test runs without Unreal.
// Remapping later: the pawn builds its FKey lists from this table once; a rebind screen only has to replace these strings.
#pragma once

#include <map>
#include <string>
#include <vector>

namespace HtsVeh
{
	enum class Action : int
	{
		Throttle, Brake, SteerLeft, SteerRight, ParkingBrake, ReverseToggle, GearboxMode, ShiftUp, ShiftDown, Clutch, ExhaustBrake, DiffLock, Horn, Ignition, RangeToggle, RangeHigh, RangeLow,
		CameraToggle, LookBack, Look, View1, View2, View3, View4, View5, View6, View7, MiniMap,
		ResetUpright, WorldMap, Pause,
		Headlights, HighBeam, IndicatorLeft, IndicatorRight, Hazards, Wipers,                // parked: they need model parts and emissive materials; the keys are reserved
		PauseResume, PauseRestart, PauseQuit,                                                // only while the game is paused
		Count
	};

	struct Binding
	{
		Action Id;
		const char* Group;        // "drive", "view", "system", "reserved", "pause"
		const char* Key1;         // Unreal key names; nullptr = none
		const char* Key2;
		const char* Pad;          // gamepad key or axis
		const char* KeyLabel;     // what the HUD and the docs print for the keyboard
		const char* PadLabel;
		const char* Help;
		const char* PadContext = nullptr;   // the pad key is live only in this context: "auto" (automatic gearbox) or "manual"; nullptr = always. Two actions may share a pad key only in two different contexts
	};

	inline const std::vector<Binding>& Bindings()
	{
		static const std::vector<Binding> B = {
			{ Action::Throttle,      "drive",    "W", "Up", "Gamepad_RightTriggerAxis", "W / Up", "RT", "throttle (the parking brake comes off)" },
			{ Action::Brake,         "drive",    "S", "Down", "Gamepad_LeftTriggerAxis", "S / Down", "LT", "service brake; held at a stop the automatic box selects reverse" },
			{ Action::SteerLeft,     "drive",    "A", "Left", nullptr, "A / Left", "", "steer left (full lock at walking pace, a third of it at 20 m/s)" },
			{ Action::SteerRight,    "drive",    "D", "Right", "Gamepad_LeftX", "D / Right", "left stick", "steer right; the left stick steers both ways" },
			{ Action::ParkingBrake,  "drive",    "SpaceBar", nullptr, "Gamepad_FaceButton_Left", "Space", "X", "parking brake on / off" },
			{ Action::ReverseToggle, "drive",    "R", nullptr, "Gamepad_DPad_Right", "R", "D-pad right", "reverse / forward (when stopped)" },
			{ Action::GearboxMode,   "drive",    "T", nullptr, "Gamepad_LeftThumbstick", "T", "L3", "automatic / manual gearbox" },
			{ Action::ShiftUp,       "drive",    "LeftShift", nullptr, "Gamepad_DPad_Up", "Shift", "D-pad up", "shift up (manual gearbox: hold the clutch, Q)", "manual" },
			{ Action::ShiftDown,     "drive",    "LeftControl", nullptr, "Gamepad_DPad_Down", "Ctrl", "D-pad down", "shift down (manual gearbox: hold the clutch, Q)", "manual" },
			{ Action::Clutch,        "drive",    "Q", nullptr, "Gamepad_LeftShoulder", "Q (hold)", "LB (hold)", "clutch (manual gearbox): needed to start the engine and to change gear; the automatic box needs none", "manual" },
			{ Action::ExhaustBrake,  "drive",    "J", nullptr, "Gamepad_LeftShoulder", "J (hold)", "LB (hold)", "exhaust brake (the pad: automatic gearbox; in manual the left bumper is the clutch)", "auto" },
			{ Action::DiffLock,      "drive",    "L", nullptr, "Gamepad_RightShoulder", "L (hold)", "RB (hold)", "differential locks (they also come in by themselves on wheelspin)" },
			{ Action::Horn,          "drive",    "H", nullptr, "Gamepad_FaceButton_Bottom", "H", "A", "horn (each press the next of three)" },
			{ Action::Ignition,      "drive",    "E", nullptr, "Gamepad_DPad_Left", "E", "D-pad left", "engine start: HOLD it 1.5 to 2.5 s (manual gearbox: with the clutch pressed), the starter cranks and the engine catches; a tap does nothing; hold 1 s with the engine running to stop it" },
			{ Action::RangeToggle,   "drive",    "G", nullptr, nullptr, "G", "", "transfer case range high / low (at a stop)" },
			{ Action::RangeHigh,     "drive",    nullptr, nullptr, "Gamepad_DPad_Up", "-", "D-pad up", "transfer case high range (at a stop; automatic gearbox: in manual the D-pad shifts)", "auto" },
			{ Action::RangeLow,      "drive",    nullptr, nullptr, "Gamepad_DPad_Down", "-", "D-pad down", "transfer case low range (at a stop; automatic gearbox: in manual the D-pad shifts)", "auto" },
			{ Action::CameraToggle,  "view",     "C", nullptr, "Gamepad_FaceButton_Top", "C", "Y", "camera: next view (wraps round)" },
			{ Action::LookBack,      "view",     "B", nullptr, "Gamepad_RightThumbstick", "B (hold)", "R3 (hold)", "look back" },
			{ Action::Look,          "view",     nullptr, nullptr, "Gamepad_RightX", "mouse", "right stick", "look around in the cab (the look stays; 1 again looks ahead), orbit in the chase view (it swings back by itself after 3 s)" },
			{ Action::View1,         "view",     "One", nullptr, nullptr, "1", "", "camera view 1: driver's eye" },
			{ Action::View2,         "view",     "Two", nullptr, nullptr, "2", "", "camera view 2: chase, near (the default)" },
			{ Action::View3,         "view",     "Three", nullptr, nullptr, "3", "", "camera view 3: chase, far and high" },
			{ Action::View4,         "view",     "Four", nullptr, nullptr, "4", "", "camera view 4: front bumper, low and wide" },
			{ Action::View5,         "view",     "Five", nullptr, nullptr, "5", "", "camera view 5: roadside, left of the cab at the wheels" },
			{ Action::View6,         "view",     "Six", nullptr, nullptr, "6", "", "camera view 6: orbit round the truck (mouse, swings back after 3 s)" },
			{ Action::View7,         "view",     "Seven", nullptr, nullptr, "7", "", "camera view 7: cinematic fly-by, no HUD" },
			{ Action::MiniMap,       "view",     "Tab", nullptr, nullptr, "Tab", "", "mini map: tap shows / hides it, hold shows the big map" },
			{ Action::ResetUpright,  "system",   "BackSpace", nullptr, "Gamepad_FaceButton_Right", "Backspace", "B", "stand the truck upright on the spot" },
			{ Action::WorldMap,      "system",   "M", nullptr, "Gamepad_Special_Left", "M", "View", "world map" },
			{ Action::Pause,         "system",   "Escape", "P", "Gamepad_Special_Right", "Esc / P", "Menu", "pause menu (P in the editor, where Esc ends the play session)" },
			{ Action::Headlights,    "reserved", "F", nullptr, nullptr, "F", "", "headlights (low beam on / off: the truck's lamps and the traffic see it)" },
			{ Action::HighBeam,      "reserved", "K", nullptr, nullptr, "K", "", "high beam (hold) / flash (tap): the main beam of the truck's lamps; the traffic sees the flash" },
			{ Action::IndicatorLeft, "reserved", "Z", nullptr, nullptr, "Z", "", "indicator left (the truck's indicator lamps and the traffic)" },
			{ Action::IndicatorRight,"reserved", "X", nullptr, nullptr, "X", "", "indicator right (the truck's indicator lamps and the traffic)" },
			{ Action::Hazards,       "reserved", "V", nullptr, nullptr, "V", "", "hazard lights (all indicator lamps and the traffic)" },
			{ Action::Wipers,        "reserved", "N", nullptr, nullptr, "N", "", "wipers (parked)" },
			{ Action::PauseResume,   "pause",    "Escape", "P", "Gamepad_Special_Right", "Esc / P", "Menu", "resume" },
			{ Action::PauseRestart,  "pause",    "R", nullptr, "Gamepad_FaceButton_Left", "R", "X", "restart the level" },
			{ Action::PauseQuit,     "pause",    "Q", nullptr, "Gamepad_FaceButton_Right", "Q", "B", "quit to the world map (or end the game)" },
		};
		return B;
	}

	inline const Binding* Find(Action A)
	{
		for (const Binding& B : Bindings()) if (B.Id == A) return &B;
		return nullptr;
	}

	/** Keys (keyboard, gamepad) used by two actions of the same context; empty = none. Mouse and axes of the sticks are not keys. A pad key may be shared by two actions only when their pad contexts
	 *  (Binding::PadContext: "auto" / "manual") are both set and differ; a keyboard key never. */
	inline std::vector<std::string> Collisions(const std::vector<Binding>& Table)
	{
		struct Use { std::string Who; const char* Ctx; };
		std::vector<std::string> Out;
		std::map<std::string, std::vector<Use>> Seen;
		for (const Binding& B : Table)
		{
			const std::string Space = std::string(B.Group) == "pause" ? "pause" : "game";
			const std::string Who = B.Group + std::string("/") + std::to_string(static_cast<int>(B.Id));
			auto Add = [&](const char* K, const char* Ctx)
			{
				if (!K) return;
				std::vector<Use>& V = Seen[Space + ":" + K];
				for (const Use& U : V)
					if (U.Who != Who && (!U.Ctx || !Ctx || std::string(U.Ctx) == Ctx))
						Out.push_back(std::string(K) + " is used twice (" + U.Who + " and " + Who + ")");
				V.push_back(Use{ Who, Ctx });
			};
			Add(B.Key1, nullptr);
			Add(B.Key2, nullptr);
			Add(B.Pad, B.PadContext);
		}
		return Out;
	}

	inline std::vector<std::string> Collisions() { return Collisions(Bindings()); }

	/** Is a pad key with this context live while the gearbox is automatic / manual? No context = always; a context that is not known never silences a key. */
	inline bool PadContextLive(const char* Context, bool bAutomatic)
	{
		if (!Context) return true;
		const std::string C = Context;
		if (C == "auto") return bAutomatic;
		if (C == "manual") return !bAutomatic;
		return true;
	}

	/** "W / Up throttle   S / Down brake ..." for a group, with the gamepad labels when bPad. Skips actions without a label for that device. */
	inline std::string HelpLine(bool bPad, const char* Group, const char* Group2 = nullptr)
	{
		std::string Out;
		for (const Binding& B : Bindings())
		{
			if (std::string(B.Group) != Group && !(Group2 && std::string(B.Group) == Group2)) continue;
			const char* Label = bPad ? B.PadLabel : B.KeyLabel;
			if (!Label || !*Label) continue;
			std::string Short = B.Help;
			const size_t Cut = Short.find_first_of(";(");
			if (Cut != std::string::npos) Short = Short.substr(0, Cut);
			while (!Short.empty() && Short.back() == ' ') Short.pop_back();
			if (!Out.empty()) Out += "   ";
			Out += std::string(Label) + " " + Short;
		}
		return Out;
	}

	/** The table as markdown for Docs/DRIVING.md. */
	inline std::string MarkdownTable()
	{
		std::string Out = "| action | keyboard / mouse | gamepad |\n|---|---|---|\n";
		for (const Binding& B : Bindings())
		{
			if (std::string(B.Group) == "pause") continue;
			Out += std::string("| ") + B.Help + " | " + B.KeyLabel + " | " + (*B.PadLabel ? B.PadLabel : "-") + " |\n";
		}
		Out += "\nPaused: ";
		for (const Binding& B : Bindings()) if (std::string(B.Group) == "pause") Out += std::string(B.KeyLabel) + " / " + B.PadLabel + " " + B.Help + "; ";
		Out += "\n";
		return Out;
	}
}
