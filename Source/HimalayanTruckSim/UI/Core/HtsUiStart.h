// Does the game start with the main menu or straight in the truck? Plain C++ so that the rule is tested (Docs/UI_SYSTEM.md, "How the game starts").
// The drive arguments file (Data/Generated/ue_drive_args.json) belongs to scripted and recorded drives: it may say "front_end": true or false, and a script, a route or a key list in it means a scripted drive.
#pragma once

#include <string_view>

namespace HtsUi
{
	/** Order: the drive arguments' "front_end" (explicit, either way) > the command line -HtsDirectDrive (no menu) > the cvar hts.Ui.FrontEnd 0 (no menu) > a "script", "route" or "keys" entry in the drive arguments (no menu) > the menu.
	 *  DriveArgsJson may be empty or broken: it is then ignored. */
	bool ShouldStartFrontEnd(bool bCvarOn, bool bDirectDriveSwitch, std::string_view DriveArgsJson);
}
