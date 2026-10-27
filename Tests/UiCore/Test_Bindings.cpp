#include "HtsTest.h"

#include <set>
#include <string>

#include "TestSupport.h"
#include "UI/Core/HtsUiSettings.h"
#include "UI/Core/HtsUiVehBindings.h"
#include "Vehicle/Core/HtsVehControls.h"

using namespace HtsUi;

namespace
{
	std::vector<BindingDefault> Mini()
	{
		return {
			{ "Throttle", "drive", "W", "Up", "Gamepad_RightTriggerAxis" },
			{ "Steer", "drive", "A", "", "Gamepad_LeftX" },
			{ "Horn", "drive", "H", "", "Gamepad_FaceButton_Bottom" },
			{ "Reverse", "drive", "R", "", "Gamepad_DPad_Right" },
			{ "Pause", "system", "Escape", "P", "Gamepad_Special_Right" },
			{ "PauseResume", "pause", "Escape", "P", "Gamepad_Special_Right" },
			{ "PauseRestart", "pause", "R", "", "Gamepad_FaceButton_Left" },
			{ "Look", "view", "", "", "Gamepad_RightX" },
		};
	}
}

HTS_TEST(Bindings_DefaultsAreTheTable)
{
	BindingMap M;
	M.Init(Mini());
	HTS_CHECK_EQ(M.Effective("Horn", BindSlot::Key1), std::string("H"));
	HTS_CHECK_EQ(M.Effective("Throttle", BindSlot::Key2), std::string("Up"));
	HTS_CHECK_EQ(M.Effective("Throttle", BindSlot::Pad), std::string("Gamepad_RightTriggerAxis"));
	HTS_CHECK_EQ(M.Effective("Nope", BindSlot::Key1), std::string(""));
	HTS_CHECK(M.Has("Horn")); HTS_CHECK(!M.Has("Nope"));
	HTS_CHECK(M.Collisions().empty());              // R is in two contexts (game and pause): that is not a collision
	HTS_CHECK(M.Overrides().empty());
	HTS_CHECK(!M.IsChanged("Horn"));
}

HTS_TEST(Bindings_RebindConflictAndSwap)
{
	BindingMap M;
	M.Init(Mini());
	std::string Other;
	HTS_CHECK(M.Rebind("Horn", BindSlot::Key1, "J", false) == RebindResult::Ok);
	HTS_CHECK_EQ(M.Effective("Horn", BindSlot::Key1), std::string("J"));
	HTS_CHECK(M.IsChanged("Horn"));
	HTS_CHECK(M.Rebind("Horn", BindSlot::Key1, "J", false) == RebindResult::Unchanged);
	HTS_CHECK(M.Rebind("Horn", BindSlot::Key1, "W", false, &Other) == RebindResult::Conflict);   // W is the throttle
	HTS_CHECK_EQ(Other, std::string("Throttle"));
	HTS_CHECK_EQ(M.Effective("Horn", BindSlot::Key1), std::string("J"));                          // refused: unchanged
	HTS_CHECK(M.Rebind("Horn", BindSlot::Key1, "W", true, &Other) == RebindResult::Swapped);
	HTS_CHECK_EQ(M.Effective("Horn", BindSlot::Key1), std::string("W"));
	HTS_CHECK_EQ(M.Effective("Throttle", BindSlot::Key1), std::string("J"));                      // the throttle got the horn's old key
	HTS_CHECK(M.Collisions().empty());
	// the pause context is separate: R may be the reverse key and the restart key
	HTS_CHECK(M.Rebind("PauseRestart", BindSlot::Key1, "R", false) == RebindResult::Unchanged);
	HTS_CHECK(M.Rebind("PauseRestart", BindSlot::Key1, "J", false) == RebindResult::Ok);          // J in the pause context is free
	HTS_CHECK(M.Collisions().empty());
	// a key moves between slots of the same action
	HTS_CHECK_EQ(static_cast<int>(M.Rebind("Throttle", BindSlot::Key2, "J", false)), 0);
}

HTS_TEST(Bindings_ReservedInvalidAndWrongDevice)
{
	BindingMap M;
	M.Init(Mini());
	HTS_CHECK(M.Rebind("Horn", BindSlot::Key1, "Tilde", false) == RebindResult::Reserved);          // the console
	HTS_CHECK(M.Rebind("Horn", BindSlot::Key1, "LeftWindows", false) == RebindResult::Reserved);
	HTS_CHECK(M.Rebind("Horn", BindSlot::Key1, "Escape", false) == RebindResult::Reserved);         // Escape belongs to the pause actions
	HTS_CHECK(M.Rebind("PauseResume", BindSlot::Key1, "BackSpace", false) == RebindResult::Ok);
	HTS_CHECK(M.Rebind("Pause", BindSlot::Key1, "Escape", false) == RebindResult::Unchanged);
	HTS_CHECK(M.Rebind("Horn", BindSlot::Key1, "a b", false) == RebindResult::InvalidKey);
	HTS_CHECK(M.Rebind("Horn", BindSlot::Key1, "<x>", false) == RebindResult::InvalidKey);
	HTS_CHECK(M.Rebind("Horn", BindSlot::Key1, std::string(200, 'K'), false) == RebindResult::InvalidKey);
	HTS_CHECK(M.Rebind("Horn", BindSlot::Key1, "Gamepad_FaceButton_Top", false) == RebindResult::WrongDevice);   // a pad key in a keyboard slot
	HTS_CHECK(M.Rebind("Horn", BindSlot::Pad, "K", false) == RebindResult::WrongDevice);                          // a key in the pad slot
	HTS_CHECK(M.Rebind("Throttle", BindSlot::Pad, "Gamepad_FaceButton_Top", false) == RebindResult::WrongDevice);  // the throttle is an axis
	HTS_CHECK(M.Rebind("Throttle", BindSlot::Pad, "Gamepad_LeftTriggerAxis", false) == RebindResult::Ok);
	HTS_CHECK(M.Rebind("Horn", BindSlot::Pad, "Gamepad_RightTriggerAxis", false) == RebindResult::WrongDevice);    // an axis for a button
	HTS_CHECK(M.Rebind("Nope", BindSlot::Key1, "K", false) == RebindResult::UnknownAction);
	HTS_CHECK(M.Rebind("Horn", BindSlot::Key1, "MouseScrollUp", false) == RebindResult::Ok);                       // mouse keys are keys
	HTS_CHECK_EQ(M.Effective("Horn", BindSlot::Key1), std::string("MouseScrollUp"));
}

HTS_TEST(Bindings_ClearResetAndAnActionMayHaveNoKey)
{
	BindingMap M;
	M.Init(Mini());
	HTS_CHECK(M.Rebind("Horn", BindSlot::Key1, "", false) == RebindResult::Ok);
	HTS_CHECK_EQ(M.Effective("Horn", BindSlot::Key1), std::string(""));
	HTS_CHECK(M.IsChanged("Horn"));
	HTS_CHECK(M.Rebind("Horn", BindSlot::Key1, "", false) == RebindResult::Unchanged);
	M.Reset("Horn");
	HTS_CHECK_EQ(M.Effective("Horn", BindSlot::Key1), std::string("H"));
	HTS_CHECK(!M.IsChanged("Horn"));
	M.Rebind("Horn", BindSlot::Key1, "J", false); M.Rebind("Throttle", BindSlot::Key2, "K", false);
	M.ResetAll();
	HTS_CHECK(M.Overrides().empty());
	HTS_CHECK_EQ(M.Effective("Throttle", BindSlot::Key2), std::string("Up"));
}

HTS_TEST(Bindings_OverridesTravelThroughTheSettingsFile)
{
	BindingMap M;
	M.Init(Mini());
	M.Rebind("Horn", BindSlot::Key1, "J", false);
	M.Rebind("Throttle", BindSlot::Pad, "", false);
	Settings S;
	S.Controls.Bindings = M.Overrides();
	HTS_CHECK_EQ(S.Controls.Bindings.size(), size_t(2));
	const SettingsLoad L = SettingsFromJson(SettingsToJson(S));
	HTS_CHECK(L.bUsable); HTS_CHECK(L.Problems.empty());
	BindingMap N;
	N.Init(Mini());
	HTS_CHECK(N.SetOverrides(L.Value.Controls.Bindings).empty());
	HTS_CHECK_EQ(N.Effective("Horn", BindSlot::Key1), std::string("J"));
	HTS_CHECK_EQ(N.Effective("Throttle", BindSlot::Pad), std::string(""));      // deliberately unbound stays unbound
	HTS_CHECK_EQ(N.Effective("Throttle", BindSlot::Key1), std::string("W"));    // untouched slots follow the defaults
}

HTS_TEST(Bindings_AGameUpdateThatChangesADefaultReachesPlayersWhoDidNotTouchIt)
{
	BindingMap Old;
	Old.Init(Mini());
	Old.Rebind("Horn", BindSlot::Key1, "J", false);
	const std::map<std::string, BindingOverride> Saved = Old.Overrides();
	std::vector<BindingDefault> Newer = Mini();
	for (BindingDefault& D : Newer) if (D.Action == "Reverse") D.Key1 = "B";   // the update moved the reverse key
	BindingMap N;
	N.Init(Newer);
	HTS_CHECK(N.SetOverrides(Saved).empty());
	HTS_CHECK_EQ(N.Effective("Reverse", BindSlot::Key1), std::string("B"));    // not reset, not frozen on the old default
	HTS_CHECK_EQ(N.Effective("Horn", BindSlot::Key1), std::string("J"));
}

HTS_TEST(Bindings_StoredChangesThatNowConflictOrAreInvalidAreDropped)
{
	BindingMap M;
	M.Init(Mini());
	std::map<std::string, BindingOverride> Stored;
	BindingOverride A; A.bKey1 = true; A.Key1 = "R";            // the horn on R: the reverse key has R
	Stored["Horn"] = A;
	BindingOverride B; B.bKey1 = true; B.Key1 = "bad key!";
	Stored["Reverse"] = B;
	BindingOverride C; C.bKey1 = true; C.Key1 = "Q";
	Stored["Ghost"] = C;                                        // an action that no longer exists
	BindingOverride D; D.bPad = true; D.Pad = "K";              // a key in a pad slot
	Stored["Steer"] = D;
	const std::vector<std::string> Problems = M.SetOverrides(Stored);
	HTS_CHECK_EQ(Problems.size(), size_t(4));
	HTS_CHECK_EQ(M.Effective("Horn", BindSlot::Key1), std::string("H"));       // every bad change is ignored, the defaults stay
	HTS_CHECK(M.Collisions().empty());
}

HTS_TEST(Bindings_TheRealControlTableIsCovered)
{
	const std::vector<BindingDefault> Defs = ToBindingDefaults(HtsVeh::Bindings());
	HTS_CHECK_EQ(Defs.size(), HtsVeh::Bindings().size());
	std::set<std::string> Names;
	for (const BindingDefault& D : Defs)
	{
		HTS_CHECK_MSG(D.Action.rfind("action_", 0) != 0, "an action of HtsVehControls.h has no name in HtsUiVehBindings.h: " + D.Group + "/" + D.Action);
		HTS_CHECK_MSG(Names.insert(D.Action).second, "two actions with the name " + D.Action);
	}
	BindingMap M;
	M.Init(Defs);
	HTS_CHECK_MSG(M.Collisions().empty(), "the game's own table has a collision");
	HTS_CHECK_EQ(M.Effective("Horn", BindSlot::Key1), std::string("H"));
	HTS_CHECK_EQ(M.Effective("Throttle", BindSlot::Pad), std::string("Gamepad_RightTriggerAxis"));
	// the throttle and the brake are axes: only axes fit there
	HTS_CHECK(M.Rebind("Brake", BindSlot::Pad, "Gamepad_FaceButton_Top", false) == RebindResult::WrongDevice);
	// every default must be a valid key of its slot
	for (const BindingDefault& D : Defs)
	{
		for (const std::string* K : { &D.Key1, &D.Key2, &D.Pad }) if (!K->empty()) HTS_CHECK_MSG(BindingMap::KeyNameIsValid(*K), "invalid key name " + *K);
	}
}

HTS_TEST(Bindings_EveryActionOfTheTableHasAnEnglishAndAHindiName)
{
	StringTable T;
	std::string Err;
	HTS_REQUIRE(T.Load(HtsUiTest::MustReadProjectFile("Data/Ui/strings.json"), Err));
	HTS_CHECK_EQ(ActionStringKey("Throttle"), std::string("action.throttle"));
	HTS_CHECK_EQ(ActionStringKey("ReverseToggle"), std::string("action.reverse_toggle"));
	HTS_CHECK_EQ(ActionStringKey("View1"), std::string("action.view1"));
	HTS_CHECK_EQ(ActionStringKey("PauseResume"), std::string("action.pause_resume"));
	for (const BindingDefault& D : ToBindingDefaults(HtsVeh::Bindings()))
		HTS_CHECK_MSG(T.Has(ActionStringKey(D.Action)), "no text for the control " + D.Action);
	for (const char* Group : { "drive", "view", "system", "pause" })
		HTS_CHECK_MSG(T.Has(std::string("settings.controls.group.") + Group), std::string("no text for the group ") + Group);
}

HTS_TEST(Bindings_APadKeyMayBeSharedOnlyByTwoDifferentContexts)
{
	const auto Def = [](const char* A, const char* K1, const char* Pad, const char* Ctx)
	{
		BindingDefault D;
		D.Action = A; D.Group = "drive"; D.Key1 = K1; D.Pad = Pad; D.PadContext = Ctx;
		return D;
	};
	BindingMap M;
	M.Init({ Def("ShiftUp", "X1", "Gamepad_DPad_Up", "manual"), Def("RangeHigh", "X2", "Gamepad_DPad_Up", "auto"), Def("Plain", "X3", "Gamepad_FaceButton_Top", ""), Def("Plain2", "X4", "", "") });
	HTS_CHECK_MSG(M.Collisions().empty(), "manual and auto may share the D-pad key");
	// a keyboard key is never shared, whatever the pad contexts are
	HTS_CHECK(M.Rebind("RangeHigh", BindSlot::Key1, "X1", false) == RebindResult::Conflict);
	// a pad key moves onto an action of the other context without a conflict, onto one without a context with one
	HTS_CHECK(M.Rebind("Plain", BindSlot::Pad, "Gamepad_DPad_Up", false) == RebindResult::Conflict);
	HTS_CHECK(M.Rebind("RangeHigh", BindSlot::Pad, "Gamepad_FaceButton_Top", false) == RebindResult::Conflict);   // Plain has no context: it is live in both
	// two actions of the same context never share
	BindingMap Same;
	Same.Init({ Def("A", "X1", "Gamepad_DPad_Up", "auto"), Def("B", "X2", "Gamepad_DPad_Down", "auto") });
	HTS_CHECK(Same.Rebind("B", BindSlot::Pad, "Gamepad_DPad_Up", false) == RebindResult::Conflict);
	HTS_CHECK(Same.Rebind("B", BindSlot::Pad, "Gamepad_DPad_Up", true) == RebindResult::Swapped);
	// the context of an action is kept by a swap (it belongs to the action, not to the key)
	// and a table in which two actions of one context share a pad key is a collision
	BindingMap Bad;
	Bad.Init({ Def("A", "X1", "Gamepad_DPad_Up", "auto"), Def("B", "X2", "Gamepad_DPad_Up", "auto") });
	HTS_CHECK_EQ(Bad.Collisions().size(), size_t(1));
	// a saved file that moved a pad key into a clash with the same context is repaired back to the defaults
	BindingMap Saved;
	Saved.Init({ Def("ShiftUp", "X1", "Gamepad_DPad_Up", "manual"), Def("RangeHigh", "X2", "Gamepad_DPad_Down", "auto"), Def("ShiftDown", "X3", "Gamepad_DPad_Left", "manual") });
	std::map<std::string, BindingOverride> O;
	O["ShiftDown"].bPad = true; O["ShiftDown"].Pad = "Gamepad_DPad_Up";
	Saved.SetOverrides(O);
	HTS_CHECK(Saved.Collisions().empty());
	HTS_CHECK_EQ(Saved.Effective("ShiftDown", BindSlot::Pad), std::string("Gamepad_DPad_Left"));
}

HTS_TEST(Bindings_TheClutchAndTheExhaustBrakeShareTheLeftBumperInTheirOwnGearboxes)
{
	BindingMap M;
	M.Init(ToBindingDefaults(HtsVeh::Bindings()));
	HTS_CHECK(M.Collisions().empty());
	HTS_CHECK_EQ(M.Effective("Clutch", BindSlot::Key1), std::string("LeftShift"));
	HTS_CHECK_EQ(M.Effective("Clutch", BindSlot::Pad), std::string("Gamepad_LeftShoulder"));
	HTS_CHECK_EQ(M.Effective("ExhaustBrake", BindSlot::Key1), std::string("LeftControl"));
	HTS_CHECK_EQ(M.Effective("ExhaustBrake", BindSlot::Pad), std::string("Gamepad_LeftShoulder"));
	HTS_CHECK_EQ(M.Effective("ShiftUp", BindSlot::Key2), std::string("PageUp"));
	HTS_CHECK_EQ(M.Effective("ShiftUp", BindSlot::Key1), std::string("MouseScrollUp"));
	// the player may not take the clutch's key for another action, nor put the horn on the bumper both gearboxes use
	HTS_CHECK(M.Rebind("Horn", BindSlot::Key1, "LeftShift", false) == RebindResult::Conflict);
	HTS_CHECK(M.Rebind("Horn", BindSlot::Pad, "Gamepad_LeftShoulder", false) == RebindResult::Conflict);
	// a swap hands each action the other's key and the table stays free of collisions
	HTS_CHECK(M.Rebind("Horn", BindSlot::Key1, "LeftShift", true) == RebindResult::Swapped);
	HTS_CHECK_EQ(M.Effective("Clutch", BindSlot::Key1), std::string("H"));
	HTS_CHECK(M.Collisions().empty());
}

HTS_TEST(Bindings_TheRealTableKeepsThePadContextOfTheDrivingCode)
{
	const std::vector<BindingDefault> Defs = ToBindingDefaults(HtsVeh::Bindings());
	for (const HtsVeh::Binding& B : HtsVeh::Bindings())
		for (const BindingDefault& D : Defs)
			if (D.Action == VehActionName(B.Id)) HTS_CHECK_EQ(D.PadContext, std::string(B.PadContext ? B.PadContext : ""));
	int WithContext = 0;
	for (const BindingDefault& D : Defs) WithContext += D.PadContext.empty() ? 0 : 1;
	HTS_CHECK_MSG(WithContext >= 4, "the shift and range actions have pad contexts");
}
