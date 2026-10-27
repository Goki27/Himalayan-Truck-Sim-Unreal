#include "HtsTest.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "Input/Core/HtsInpProfile.h"

using namespace HtsInp;

namespace
{
	std::string ReadFileText(const std::string& Path)
	{
		std::string Text;
		if (std::FILE* F = std::fopen(Path.c_str(), "rb"))
		{
			char Buf[8192];
			size_t N;
			while ((N = std::fread(Buf, 1, sizeof(Buf), F)) > 0) Text.append(Buf, N);
			std::fclose(F);
		}
		return Text;
	}

	std::string DataText()
	{
		return ReadFileText(HtsTest::Setting("project") + "/Data/Input/device_profiles.json");
	}

	const char* Wheel0() { return "046d:c24f#0"; }

	InputProfile FullProfile()
	{
		InputProfile P;
		P.Slots = { "046d:c24f#0", "044f:b66e#0", "", "" };
		AxisBinding Steer; Steer.Src = { "046d:c24f#0", "Axis1" }; Steer.Cal.Mode = AxisMode::Bipolar; Steer.Cal.RawMin = -0.98; Steer.Cal.RawMax = 0.97; Steer.Cal.RawCentre = 0.01; Steer.Cal.bCentreSet = true; Steer.Cal.Deadzone = 0.02; Steer.Cal.Curve = 1.3;
		P.Axes[Role::Steer] = Steer;
		AxisBinding Clutch; Clutch.Src = { "044f:b66e#0", "Axis3" }; Clutch.Cal.Mode = AxisMode::Pedal; Clutch.Cal.RawMin = 1.0; Clutch.Cal.RawMax = -1.0; Clutch.Cal.bInvert = true; Clutch.Cal.Saturation = 0.95;
		P.Axes[Role::Clutch] = Clutch;
		AxisBinding Th; Th.Src = { "", "Gamepad_RightTriggerAxis" }; Th.Cal.Mode = AxisMode::Pedal; Th.Cal.RawMin = 0.0; Th.Cal.RawMax = 1.0;
		P.Axes[Role::Throttle] = Th;
		P.Steer.LockToLockDeg = 720.0; P.Steer.DeviceRangeDeg = 1080.0; P.Steer.bSpeedSensitive = true;
		P.Shifter.Cfg.Positions = 4; P.Shifter.Cfg.bRange = true; P.Shifter.Cfg.bSplitter = true;
		for (int I = 0; I < 4; ++I) P.Shifter.Gates.push_back({ "046d:c24f#0", "Btn" + std::to_string(I + 10) });
		P.Shifter.Reverse = { "046d:c24f#0", "Btn20" };
		P.Shifter.Range = { "046d:c24f#0", "Btn21" };
		P.Shifter.Split = { "046d:c24f#0", "Hat1_Up" };
		P.Ffb.Strength = 0.55; P.Ffb.bInvert = true; P.Ffb.MaxForce = 0.6;
		return P;
	}
}

HTS_TEST(Profile_RoleNamesRoundTrip)
{
	for (int I = 0; I < static_cast<int>(Role::Count); ++I)
	{
		Role R = Role::Count;
		HTS_REQUIRE(ParseRole(RoleName(static_cast<Role>(I)), R));
		HTS_CHECK(R == static_cast<Role>(I));
	}
	Role R;
	HTS_CHECK(!ParseRole("", R) && !ParseRole("Throttle", R) && !ParseRole("gas", R));
	HTS_CHECK(RoleMode(Role::Steer) == AxisMode::Bipolar && RoleMode(Role::Combined) == AxisMode::Bipolar);
	HTS_CHECK(RoleMode(Role::Clutch) == AxisMode::Pedal && RoleMode(Role::Handbrake) == AxisMode::Pedal);
}

HTS_TEST(Profile_SourcesResolveThroughTheSlotTable)
{
	SlotTable T;
	T.Assign("046d:c24f#0"); T.Assign("044f:b66e#0");
	HTS_CHECK_EQ(ResolveKey({ "044f:b66e#0", "Axis3" }, T), "HtsDev1_Axis3");
	HTS_CHECK_EQ(ResolveKey({ "046d:c24f#0", "Btn12" }, T), "HtsDev0_Btn12");
	HTS_CHECK_EQ(ResolveKey({ "046d:c24f#0", "Hat1_Up" }, T), "HtsDev0_Hat1_Up");
	HTS_CHECK_EQ(ResolveKey({ "", "Gamepad_LeftX" }, T), "Gamepad_LeftX");
	HTS_CHECK_EQ(ResolveKey({ "dead:beef#0", "Axis1" }, T), "");           // the device has no slot (never seen)
	HTS_CHECK_EQ(ResolveKey({ "046d:c24f#0", "Axis99" }, T), "");
	HTS_CHECK_EQ(ResolveKey({ "046d:c24f#0", "" }, T), "");
	HTS_CHECK_EQ(ResolveKey({ "", "" }, T), "");
	HTS_CHECK_EQ(ResolveKey({ "", "bad key!" }, T), "");
}

HTS_TEST(Profile_SourceOfKeyIsTheInverse)
{
	SlotTable T;
	T.Assign("046d:c24f#0"); T.Assign("044f:b66e#0");
	for (const char* Key : { "HtsDev0_Axis1", "HtsDev1_Btn7", "HtsDev1_Hat2_Left" })
	{
		const Source S = SourceOfKey(Key, T);
		HTS_CHECK(!S.Empty());
		HTS_CHECK_EQ(ResolveKey(S, T), Key);
	}
	const Source Lit = SourceOfKey("Gamepad_LeftX", T);
	HTS_CHECK(Lit.Device.empty() && Lit.Key == "Gamepad_LeftX");
	HTS_CHECK(SourceOfKey("HtsDev3_Axis1", T).Empty());                      // slot 3 has no device
	HTS_CHECK(SourceOfKey("", T).Empty());
}

HTS_TEST(Profile_JsonRoundTrip)
{
	const InputProfile P = FullProfile();
	const std::string A = ProfileToJson(P);
	const ProfileLoad L = ProfileFromJson(A);
	HTS_REQUIRE(L.bUsable);
	for (const std::string& Pr : L.Problems) HTS_FAIL(Pr);
	const std::string B = ProfileToJson(L.Value);
	HTS_CHECK_EQ(A, B);
	HTS_CHECK_EQ(L.Value.Axes.size(), static_cast<size_t>(3));
	HTS_CHECK_NEAR(L.Value.Axes.at(Role::Steer).Cal.RawCentre, 0.01, 1e-12);
	HTS_CHECK(L.Value.Axes.at(Role::Clutch).Cal.bInvert);
	HTS_CHECK_EQ(L.Value.Shifter.Gates.size(), static_cast<size_t>(4));
	HTS_CHECK(L.Value.Shifter.Cfg.bSplitter);
	HTS_CHECK_NEAR(L.Value.Steer.LockToLockDeg, 720.0, 0.0);
	HTS_CHECK_NEAR(L.Value.Ffb.MaxForce, 0.6, 1e-12);
	HTS_CHECK_EQ(L.Value.Slots.size(), static_cast<size_t>(4));
}

HTS_TEST(Profile_EmptyProfileRoundTripsAndDefaultsAreSane)
{
	const InputProfile P;
	const ProfileLoad L = ProfileFromJson(ProfileToJson(P));
	HTS_REQUIRE(L.bUsable);
	HTS_CHECK(L.Problems.empty());
	HTS_CHECK(L.Value.Axes.empty() && !L.Value.Shifter.Present());
	HTS_CHECK_NEAR(L.Value.Steer.LockToLockDeg, 900.0, 0.0);
	HTS_CHECK(!L.Value.Steer.bSpeedSensitive);                              // off by default for wheels
	HTS_CHECK(L.Value.Ffb.bEnabled);
}

HTS_TEST(Profile_ReadingNeverFails)
{
	for (const char* Bad : { "", "   ", "not json", "[]", "42", "null", "\"x\"", "{", "{\"axes\":", "{\"axes\":[]}", "{\"axes\":{\"steer\":5}}", "{\"version\":\"x\"}", "{\"steer\":[1,2]}", "{\"ffb\":null}" })
	{
		const ProfileLoad L = ProfileFromJson(Bad);
		const bool bObject = Bad[0] == '{' && std::strlen(Bad) > 1 && Bad[std::strlen(Bad) - 1] == '}';
		if (!bObject) HTS_CHECK_MSG(!L.bUsable, Bad);
		HTS_CHECK_NEAR(L.Value.Steer.LockToLockDeg, 900.0, 0.0);            // defaults whatever happened
		HTS_CHECK(L.Value.Axes.empty());
	}
}

HTS_TEST(Profile_WrongValuesAreRepairedAndListed)
{
	const std::string Text = R"({"version":1,
		"steer":{"lock_to_lock":5,"device_range":99999,"speed_sensitive":"yes"},
		"ffb":{"strength":7,"max_force":9,"road":null},
		"axes":{
			"steer":{"device":"046d:c24f#0","key":"Axis1","mode":"bipolar","min":-1,"max":1,"deadzone":99,"curve":-4},
			"gas":{"device":"046d:c24f#0","key":"Axis2"},
			"brake":{"device":"zzz","key":"Axis3"},
			"clutch":{"device":"046d:c24f#0","key":"Axis99"},
			"handbrake":{"device":"046d:c24f#0","key":"Axis4","min":"low","max":null}
		}})";
	const ProfileLoad L = ProfileFromJson(Text);
	HTS_REQUIRE(L.bUsable);
	HTS_CHECK(!L.Problems.empty());
	HTS_CHECK_NEAR(L.Value.Steer.LockToLockDeg, 180.0, 0.0);
	HTS_CHECK_NEAR(L.Value.Steer.DeviceRangeDeg, 2520.0, 0.0);
	HTS_CHECK(!L.Value.Steer.bSpeedSensitive);
	HTS_CHECK(L.Value.Ffb.Strength <= 1.0 && L.Value.Ffb.MaxForce <= FfbHardCap);
	HTS_CHECK(L.Value.Axes.count(Role::Steer) == 1);
	HTS_CHECK(L.Value.Axes.at(Role::Steer).Cal.Deadzone <= 0.5 && L.Value.Axes.at(Role::Steer).Cal.Curve >= 0.3);
	HTS_CHECK(L.Value.Axes.count(Role::Brake) == 0);                        // bad device id: dropped
	HTS_CHECK(L.Value.Axes.count(Role::Clutch) == 0);                       // key out of range: dropped
	HTS_CHECK(L.Value.Axes.count(Role::Handbrake) == 1);                    // wrong numbers: the binding stays with the default range
	HTS_CHECK(L.Value.Axes.size() == 2);                                    // "gas" is not a role
}

HTS_TEST(Profile_HugeAndHostileText)
{
	std::string Deep = "{\"axes\":";
	for (int I = 0; I < 5000; ++I) Deep += "[";
	const ProfileLoad L1 = ProfileFromJson(Deep);
	HTS_CHECK(!L1.bUsable);                                                 // too deep: an error, not a stack overflow
	std::string Many = "{\"axes\":{";
	for (int I = 0; I < 20000; ++I) Many += "\"r" + std::to_string(I) + "\":{\"key\":\"Axis1\"},";
	Many += "\"steer\":{\"device\":\"046d:c24f#0\",\"key\":\"Axis1\"}}}";
	const ProfileLoad L2 = ProfileFromJson(Many);
	HTS_CHECK(L2.bUsable);
	HTS_CHECK_EQ(L2.Value.Axes.size(), static_cast<size_t>(1));
	HTS_CHECK(L2.Problems.size() <= 100);                                   // the list of problems is capped
	std::string Long = "{\"axes\":{\"steer\":{\"device\":\"" + std::string(100000, 'a') + "\",\"key\":\"Axis1\"}}}";
	HTS_CHECK(ProfileFromJson(Long).Value.Axes.empty());
	const ProfileLoad Bom = ProfileFromJson("\xEF\xBB\xBF{\"version\":1}");
	HTS_CHECK(Bom.bUsable);
}

HTS_TEST(Profile_NewerVersionIsStillReadButNeverWrittenBack)
{
	const ProfileLoad L = ProfileFromJson(R"({"version":99,"future":{"x":1},"steer":{"lock_to_lock":540}})");
	HTS_REQUIRE(L.bUsable);
	HTS_CHECK_NEAR(L.Value.Steer.LockToLockDeg, 540.0, 0.0);
	HTS_CHECK(!L.Problems.empty());                                         // the newer version is mentioned
	HTS_CHECK_EQ(L.Value.Version, InputProfile::CurrentVersion);
}

HTS_TEST(Profile_BindMovesASourceToOneRoleOnly)
{
	InputProfile P;
	AxisCal Cal; Cal.Mode = AxisMode::Pedal; Cal.RawMin = 0; Cal.RawMax = 1;
	HTS_CHECK(BindAxis(P, Role::Clutch, { "046d:c24f#0", "Axis3" }, Cal).empty());
	const std::vector<std::string> Lost = BindAxis(P, Role::Brake, { "046d:c24f#0", "Axis3" }, Cal);    // the same pedal for the brake
	HTS_CHECK_EQ(Lost.size(), static_cast<size_t>(1));
	HTS_CHECK(P.Axes.count(Role::Clutch) == 0);
	HTS_CHECK(P.Axes.count(Role::Brake) == 1);
	HTS_CHECK(BindAxis(P, Role::Throttle, { "", "bad key!" }, Cal).empty());   // an invalid source binds nothing
	HTS_CHECK(P.Axes.count(Role::Throttle) == 0);
	UnbindAxis(P, Role::Brake);
	HTS_CHECK(P.Axes.empty());
	UnbindAxis(P, Role::Brake);                                              // twice is harmless
}

HTS_TEST(Profile_ConflictsAreFoundInAHandEditedFile)
{
	InputProfile P = FullProfile();
	HTS_CHECK(Conflicts(P).empty());
	P.Axes[Role::Brake] = P.Axes[Role::Clutch];                              // two roles on one pedal
	HTS_CHECK_EQ(Conflicts(P).size(), static_cast<size_t>(1));
	P = FullProfile();
	P.Shifter.Range = P.Shifter.Gates[1];                                    // the range switch on a gate
	HTS_CHECK(!Conflicts(P).empty());
}

HTS_TEST(Profile_ApplyingDuplicatesSurvivesLoading)
{
	InputProfile P = FullProfile();
	P.Axes[Role::Brake] = P.Axes[Role::Clutch];
	const ProfileLoad L = ProfileFromJson(ProfileToJson(P));
	HTS_REQUIRE(L.bUsable);
	HTS_CHECK(Conflicts(L.Value).empty());                                   // loading resolves it: the first role in table order keeps the control
	HTS_CHECK(!L.Problems.empty());
}

HTS_TEST(DeviceDb_TheRealDataFileLoads)
{
	DeviceDb Db;
	std::vector<std::string> Problems;
	const std::string Text = DataText();
	HTS_REQUIRE(!Text.empty());
	HTS_REQUIRE(Db.Load(Text, &Problems));
	for (const std::string& P : Problems) HTS_FAIL(P);
	HTS_CHECK(Db.Count() >= 15);
	DeviceInfo D; D.Vendor = 0x046d; D.Product = 0xc24f; D.KindHint = DeviceKind::Wheel;
	const DeviceTemplate& T = Db.Match(D);
	HTS_CHECK(T.Kind == DeviceKind::Wheel);
	HTS_CHECK_EQ(T.Name, "Steering wheel (USB)");
	HTS_CHECK_NEAR(T.RangeDeg, 900.0, 0.0);
	HTS_CHECK_EQ(T.SteerAxis, 0);
}

HTS_TEST(DeviceDb_NoBrandInAnyNameThePlayerSees)
{
	DeviceDb Db;
	HTS_REQUIRE(Db.Load(DataText()));
	const std::string Text = DataText();
	// every "name" value of the file
	size_t At = 0, Names = 0;
	while ((At = Text.find("\"name\"", At)) != std::string::npos)
	{
		const size_t Q1 = Text.find('"', Text.find(':', At) + 1), Q2 = Text.find('"', Q1 + 1);
		std::string N = Text.substr(Q1 + 1, Q2 - Q1 - 1);
		std::transform(N.begin(), N.end(), N.begin(), [](unsigned char C) { return static_cast<char>(std::tolower(C)); });
		for (const char* Brand : { "logitech", "thrustmaster", "fanatec", "moza", "xbox", "playstation", "dualsense", "dualshock", "nintendo", "switch", "sony", "microsoft", "valve", "steam", "g29", "g920", "g923", "t300", "csl" })
			HTS_CHECK_MSG(N.find(Brand) == std::string::npos, N);
		++Names;
		At = Q2;
	}
	HTS_CHECK(Names >= 20);
}

HTS_TEST(DeviceDb_UnknownDevicesFallBackToTheirKind)
{
	DeviceDb Db;
	HTS_REQUIRE(Db.Load(DataText()));
	DeviceInfo W; W.Vendor = 0x1234; W.Product = 0x5678; W.KindHint = DeviceKind::Wheel;
	HTS_CHECK_EQ(Db.Match(W).Name, "Steering wheel (USB)");
	DeviceInfo U; U.Vendor = 0x1234; U.Product = 0x5678;
	HTS_CHECK_EQ(Db.Match(U).Name, "USB device");
	DeviceInfo Pad; Pad.KindHint = DeviceKind::Pad;
	HTS_CHECK(Db.Match(Pad).Kind == DeviceKind::Pad);
	DeviceDb Empty;                                                          // before a Load there is still an answer
	HTS_CHECK(!Empty.Match(U).Name.empty());
}

HTS_TEST(DeviceDb_DamagedFilesAreSurvived)
{
	DeviceDb Db;
	HTS_CHECK(!Db.Load("nope"));
	HTS_CHECK(!Db.Load(""));
	std::vector<std::string> Problems;
	HTS_CHECK(Db.Load(R"json({"devices":[{"vendor":"zzzz","product":"1","kind":"wheel"},{"vendor":"046d","product":"c24f","kind":"spaceship","name":"x"},{"vendor":"046d","product":"c24f","kind":"wheel","name":"Steering wheel (USB)","range_deg":-5,"steer_axis":99}, 7, {"name":5}]})json", &Problems));
	HTS_CHECK(!Problems.empty());
	DeviceInfo D; D.Vendor = 0x046d; D.Product = 0xc24f; D.KindHint = DeviceKind::Wheel;
	const DeviceTemplate& T = Db.Match(D);
	HTS_CHECK(T.RangeDeg >= 90.0 && T.RangeDeg <= 2520.0);                   // the row with the bad range was repaired
	HTS_CHECK(T.SteerAxis >= -1 && T.SteerAxis < MaxAxes);
}

HTS_TEST(DeviceDb_DefaultsBindTheWheelAndNothingElse)
{
	DeviceDb Db;
	HTS_REQUIRE(Db.Load(DataText()));
	DeviceInfo D; D.Vendor = 0x044f; D.Product = 0xb66e; D.KindHint = DeviceKind::Wheel; D.Axes = 6; D.Buttons = 24; D.bFfb = true;
	InputProfile P;
	ApplyDeviceDefaults(P, D, Db.Match(D));
	HTS_REQUIRE(P.Axes.count(Role::Steer) == 1);
	HTS_CHECK_EQ(P.Axes.size(), static_cast<size_t>(1));                    // the pedals stay empty: the player presses them
	HTS_CHECK_EQ(P.Axes.at(Role::Steer).Src.Device, D.Id());
	HTS_CHECK_EQ(P.Axes.at(Role::Steer).Src.Key, "Axis1");
	HTS_CHECK_NEAR(P.Steer.DeviceRangeDeg, 1080.0, 0.0);
	P.Axes[Role::Steer].Cal.Deadzone = 0.1;                                  // the player changed something
	ApplyDeviceDefaults(P, D, Db.Match(D));
	HTS_CHECK_NEAR(P.Axes.at(Role::Steer).Cal.Deadzone, 0.1, 0.0);          // defaults never overwrite
	DeviceInfo Pad; Pad.Vendor = 0x054c; Pad.Product = 0x0ce6; Pad.KindHint = DeviceKind::Pad;
	InputProfile Q;
	ApplyDeviceDefaults(Q, Pad, Db.Match(Pad));
	HTS_CHECK(Q.Axes.empty());
}

HTS_TEST(DeviceDb_ResetOneDeviceLeavesTheOthers)
{
	DeviceDb Db;
	HTS_REQUIRE(Db.Load(DataText()));
	InputProfile P = FullProfile();                                          // steer on the first wheel, clutch on the second device, throttle on a pad key
	P.Shifter.Gates.clear();
	DeviceInfo D; D.Vendor = 0x046d; D.Product = 0xc24f; D.KindHint = DeviceKind::Wheel;
	P.Axes[Role::Steer].Cal.Curve = 2.5;
	P.Steer.LockToLockDeg = 400.0;
	ResetDevice(P, D, Db.Match(D));
	HTS_CHECK_NEAR(P.Axes.at(Role::Steer).Cal.Curve, 1.0, 0.0);             // reset: the wheel is back to its defaults
	HTS_CHECK(P.Axes.count(Role::Clutch) == 1);                              // the other device is untouched
	HTS_CHECK(P.Axes.count(Role::Throttle) == 1);                            // and so is the pad key
	HTS_CHECK_NEAR(P.Steer.LockToLockDeg, 900.0, 0.0);
}

HTS_TEST(Profile_UsedKeysListTheGateAndSwitchKeys)
{
	SlotTable T;
	T.Assign("046d:c24f#0");
	const InputProfile P = FullProfile();
	const std::vector<std::string> K = UsedKeys(P, T);
	HTS_CHECK(std::find(K.begin(), K.end(), "HtsDev0_Btn10") != K.end());
	HTS_CHECK(std::find(K.begin(), K.end(), "HtsDev0_Btn21") != K.end());
	HTS_CHECK(std::find(K.begin(), K.end(), "HtsDev0_Axis1") != K.end());
	HTS_CHECK(std::find(K.begin(), K.end(), "Gamepad_RightTriggerAxis") != K.end());
	HTS_CHECK(std::find(K.begin(), K.end(), "HtsDev1_Axis3") == K.end());    // that device has no slot in this table
}

HTS_TEST(Profile_FuzzedTextNeverCrashesAndAlwaysEndsWithoutConflicts)
{
	uint64_t Rng = HtsTest::G.Seed;
	auto Next = [&]() { Rng = Rng * 6364136223846793005ULL + 1442695040888963407ULL; return static_cast<uint32_t>(Rng >> 33); };
	const std::string Good = ProfileToJson(FullProfile());
	for (int Run = 0; Run < 400 * HtsTest::G.Scale; ++Run)
	{
		std::string S = Good;
		const int Edits = 1 + static_cast<int>(Next() % 8);
		for (int E = 0; E < Edits; ++E)
		{
			if (S.empty()) break;
			const size_t At = Next() % S.size();
			switch (Next() % 4)
			{
			case 0: S[At] = static_cast<char>(Next() & 0xff); break;           // a flipped byte
			case 1: S.erase(At, 1 + Next() % 10); break;                       // a cut
			case 2: S.insert(At, "{\"x\":[1,2,null,\"\u00e9\"]}"); break;     // junk
			default: S.resize(At); break;                                      // truncation
			}
		}
		const ProfileLoad L = ProfileFromJson(S);
		HTS_CHECK(Conflicts(L.Value).empty());
		HTS_CHECK(L.Problems.size() <= 100);
		for (const auto& A : L.Value.Axes) HTS_CHECK(SourceIsValid(A.second.Src));
		const ProfileLoad Again = ProfileFromJson(ProfileToJson(L.Value));     // whatever came out is itself a valid file
		HTS_CHECK(Again.bUsable && Again.Problems.empty());
	}
}

HTS_TEST(Shifter_BindGatesInOrderAndReplace)
{
	InputProfile P;
	HTS_CHECK(BindShifter(P, ShifterControl::Gate, 1, { Wheel0(), "Btn1" }).empty());
	HTS_CHECK(BindShifter(P, ShifterControl::Gate, 2, { Wheel0(), "Btn2" }).empty());
	HTS_CHECK(BindShifter(P, ShifterControl::Gate, 3, { Wheel0(), "Btn3" }).empty());
	HTS_CHECK_EQ(P.Shifter.Gates.size(), static_cast<size_t>(3));
	HTS_CHECK_EQ(P.Shifter.Cfg.Positions, 3);
	HTS_CHECK(!BindShifter(P, ShifterControl::Gate, 5, { Wheel0(), "Btn5" }).empty());      // 4 is next: a hole is refused
	HTS_CHECK(!BindShifter(P, ShifterControl::Gate, 9, { Wheel0(), "Btn9" }).empty());
	HTS_CHECK(!BindShifter(P, ShifterControl::Gate, 0, { Wheel0(), "Btn9" }).empty());
	HTS_CHECK_EQ(P.Shifter.Gates.size(), static_cast<size_t>(3));
	HTS_CHECK(BindShifter(P, ShifterControl::Gate, 2, { Wheel0(), "Btn20" }).empty());     // replace gate 2
	HTS_CHECK_EQ(P.Shifter.Gates[1].Key, "Btn20");
	HTS_CHECK(BindShifter(P, ShifterControl::Gate, 2, { Wheel0(), "Btn20" }).empty());     // the same again is fine
	for (int I = 4; I <= 8; ++I) HTS_CHECK(BindShifter(P, ShifterControl::Gate, I, { Wheel0(), "Btn" + std::to_string(30 + I) }).empty());
	HTS_CHECK_EQ(P.Shifter.Gates.size(), static_cast<size_t>(8));
	HTS_CHECK(Conflicts(P).empty());
}

HTS_TEST(Shifter_BindRefusesAControlThatHasAnotherJob)
{
	InputProfile P = FullProfile();                                         // Btn10..13 gates, Btn14 reverse, Btn15 range, Hat1_Up split; axes elsewhere
	HTS_CHECK(!BindShifter(P, ShifterControl::Gate, 1, P.Shifter.Gates[2]).empty());       // another gate's button
	HTS_CHECK(!BindShifter(P, ShifterControl::Reverse, 0, P.Axes.at(Role::Steer).Src).empty());   // the steering axis
	HTS_CHECK(!BindShifter(P, ShifterControl::Gate, 1, { "", "bad key!" }).empty());
	HTS_CHECK(Conflicts(P).empty());
	HTS_CHECK_EQ(P.Shifter.Gates[0].Key, "Btn10");                          // nothing changed
}

HTS_TEST(Shifter_RangeSplitterReverseAndUnbind)
{
	InputProfile P;
	BindShifter(P, ShifterControl::Gate, 1, { Wheel0(), "Btn1" });
	HTS_CHECK(BindShifter(P, ShifterControl::Range, 0, { Wheel0(), "Btn6" }).empty());
	HTS_CHECK(BindShifter(P, ShifterControl::Split, 0, { Wheel0(), "Btn7" }).empty());
	HTS_CHECK(BindShifter(P, ShifterControl::Reverse, 0, { Wheel0(), "Btn8" }).empty());
	HTS_CHECK(P.Shifter.Cfg.bRange && P.Shifter.Cfg.bSplitter && P.Shifter.Cfg.bReverse);
	const ProfileLoad L = ProfileFromJson(ProfileToJson(P));
	HTS_REQUIRE(L.bUsable);
	HTS_CHECK(L.Problems.empty() && L.Value.Shifter.Cfg.bRange && L.Value.Shifter.Cfg.bSplitter);
	HTS_CHECK(UnbindShifter(P, ShifterControl::Range));
	HTS_CHECK(!P.Shifter.Cfg.bRange && P.Shifter.Range.Empty());
	HTS_CHECK(!UnbindShifter(P, ShifterControl::Range));                    // already empty
	HTS_CHECK(UnbindShifter(P, ShifterControl::Gate));                      // the last gate goes: no gates, no lever
	HTS_CHECK(!P.Shifter.Present() && P.Shifter.Reverse.Empty() && P.Shifter.Split.Empty());
	HTS_CHECK(!UnbindShifter(P, ShifterControl::Gate));
}

HTS_TEST(Kinds_EveryKindHasATextKey)
{
	for (int I = 0; I < 7; ++I)
	{
		const std::string K = KindTextKey(static_cast<DeviceKind>(I));
		HTS_CHECK_MSG(K.rfind("input.kind.", 0) == 0, K);
	}
	HTS_CHECK_EQ(KindTextKey(static_cast<DeviceKind>(99)), "input.kind.unknown");
}
