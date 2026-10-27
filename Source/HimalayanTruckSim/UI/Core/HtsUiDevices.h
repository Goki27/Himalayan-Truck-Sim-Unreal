// Small plain-C++ helpers of the Controls > Devices page (UI/SHtsDevicesPage.cpp): the words a device key is read as, the text key of each role, the fill of a live bar. The device layer itself
// is Input/Core (the input-devices session); nothing here depends on it, so the page logic that can be tested without Unreal is tested in Tests/UiCore.
#pragma once

#include <string>
#include <string_view>

namespace HtsUi::Devices
{
	enum class KeyKind { Other, Axis, Button, Hat };

	struct KeyParts
	{
		KeyKind Kind = KeyKind::Other;
		int Index = 0;                 // Axis3 -> 3, Btn12 -> 12, Hat2_Left -> 2 (1-based, as the device layer names them)
		std::string Direction;         // hats: "Up", "Down", "Left", "Right"
	};

	/** "Axis3", "Btn12", "Hat2_Left" (the key of a control relative to its device). Anything else, an index of 0, a number too big, a direction that is not one of the four: Kind Other. */
	KeyParts ParseDeviceKey(std::string_view Key);

	const char* KindTextKey(KeyKind K);                 // "input.key.axis" / ".button" / ".hat"; "" for Other
	const char* DirectionTextKey(std::string_view Dir); // "input.dir.up" ...; nullptr when it is not a direction

	/** "steer" -> "input.role.steer" for the six roles of the profile; "" for any other name. */
	std::string RoleTextKey(std::string_view RoleName);

	/** The fill of a live bar, 0 .. 1: a pedal value 0..1 as it is, a wheel value -1..1 mapped to the whole bar; out of range values are held at the ends, NaN is 0. */
	double LiveFraction(double Value, bool bBipolar);
}
