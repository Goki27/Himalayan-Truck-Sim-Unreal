#include "HtsTest.h"

#include <cmath>
#include <string>

#include "UI/Core/HtsUiDevices.h"

using namespace HtsUi::Devices;

HTS_TEST(Devices_KeyNamesOfTheDeviceKeysAreReadForTheScreen)
{
	KeyParts A = ParseDeviceKey("Axis3");
	HTS_CHECK(A.Kind == KeyKind::Axis && A.Index == 3);
	KeyParts B = ParseDeviceKey("Btn12");
	HTS_CHECK(B.Kind == KeyKind::Button && B.Index == 12);
	KeyParts H = ParseDeviceKey("Hat2_Left");
	HTS_CHECK(H.Kind == KeyKind::Hat && H.Index == 2 && H.Direction == "Left");
	HTS_CHECK(std::string(KindTextKey(KeyKind::Axis)) == "input.key.axis" && std::string(KindTextKey(KeyKind::Button)) == "input.key.button" && std::string(KindTextKey(KeyKind::Hat)) == "input.key.hat");
	HTS_CHECK(std::string(DirectionTextKey("Up")) == "input.dir.up" && std::string(DirectionTextKey("Right")) == "input.dir.right");
	HTS_CHECK(DirectionTextKey("Diagonal") == nullptr);
}

HTS_TEST(Devices_HostileKeyNamesAreNeverAnIndexOrACrash)
{
	for (const char* Bad : { "", "Axis", "Btn", "Btn0", "Axis-1", "Axis3x", "axis3", "Hat1", "Hat1_", "Hat1_Diagonal", "Hat_Up", "Gamepad_LeftX", "Axis99999999999999999999", "Btn 5" })
		HTS_CHECK_MSG(ParseDeviceKey(Bad).Kind == KeyKind::Other, Bad);
	HTS_CHECK(ParseDeviceKey(std::string(100000, 'A')).Kind == KeyKind::Other);
	HTS_CHECK(ParseDeviceKey("Btn128").Index == 128);
}

HTS_TEST(Devices_TheRolesHaveTheirTexts)
{
	for (const char* R : { "steer", "throttle", "brake", "clutch", "handbrake", "combined" })
		HTS_CHECK_MSG(RoleTextKey(R) == std::string("input.role.") + R, R);
	HTS_CHECK(RoleTextKey("gearbox").empty() && RoleTextKey("").empty());
}

HTS_TEST(Devices_ALiveBarIsAlwaysInsideItsTrack)
{
	HTS_CHECK_NEAR(LiveFraction(-1.0, true), 0.0, 1e-12);
	HTS_CHECK_NEAR(LiveFraction(0.0, true), 0.5, 1e-12);
	HTS_CHECK_NEAR(LiveFraction(1.0, true), 1.0, 1e-12);
	HTS_CHECK_NEAR(LiveFraction(0.0, false), 0.0, 1e-12);
	HTS_CHECK_NEAR(LiveFraction(0.25, false), 0.25, 1e-12);
	HTS_CHECK_NEAR(LiveFraction(7.0, true), 1.0, 1e-12);                        // out of range values are held at the ends
	HTS_CHECK_NEAR(LiveFraction(-7.0, false), 0.0, 1e-12);
	HTS_CHECK_NEAR(LiveFraction(std::nan(""), true), 0.0, 1e-12);                // NaN and infinity never reach the painter as they are
	HTS_CHECK_NEAR(LiveFraction(HUGE_VAL, false), 1.0, 1e-12);
	HTS_CHECK_NEAR(LiveFraction(-HUGE_VAL, true), 0.0, 1e-12);
}
