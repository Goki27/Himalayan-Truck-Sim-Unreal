#include "HtsTest.h"

#include "Input/Core/HtsInpSlots.h"

using namespace HtsInp;

HTS_TEST(Slots_KeyNamesRoundTrip)
{
	HTS_CHECK_EQ(AxisKey(0, 0), "HtsDev0_Axis1");
	HTS_CHECK_EQ(ButtonKey(2, 11), "HtsDev2_Btn12");
	HTS_CHECK_EQ(HatKey(1, 0, 3), "HtsDev1_Hat1_Left");
	for (int S = 0; S < MaxSlots; ++S)
	{
		for (int A = 0; A < MaxAxes; ++A) { ParsedKey P; HTS_REQUIRE(ParseKey(AxisKey(S, A), P)); HTS_CHECK(P.Slot == S && P.Kind == 'A' && P.Index == A); }
		for (int B = 0; B < MaxButtons; ++B) { ParsedKey P; HTS_REQUIRE(ParseKey(ButtonKey(S, B), P)); HTS_CHECK(P.Slot == S && P.Kind == 'B' && P.Index == B); }
		for (int H = 0; H < MaxHats; ++H)
			for (int D = 0; D < 4; ++D) { ParsedKey P; HTS_REQUIRE(ParseKey(HatKey(S, H, D), P)); HTS_CHECK(P.Slot == S && P.Kind == 'H' && P.Index == H && P.Direction == D); }
	}
}

HTS_TEST(Slots_ParseRefusesAnythingElse)
{
	ParsedKey P;
	for (const char* Bad : { "", "W", "Gamepad_LeftX", "HtsDev", "HtsDev_Axis1", "HtsDev9_Axis1", "HtsDev0_Axis0", "HtsDev0_Axis9", "HtsDev0_Btn0", "HtsDev0_Btn129", "HtsDev0_Hat5_Up", "HtsDev0_Hat1_Sideways",
		"HtsDev0_Axis", "HtsDev0_Axis1x", "HtsDev-1_Axis1", "HtsDev0_Axis99999999999999999999", "HtsDev00_Axis1", "htsdev0_axis1" })
		HTS_CHECK_MSG(!ParseKey(Bad, P), Bad);
}

HTS_TEST(Slots_DeviceId)
{
	HTS_CHECK_EQ(DeviceId(0x046d, 0xc24f, 0), "046d:c24f#0");
	HTS_CHECK_EQ(DeviceId(0x044f, 0xb66e, 1), "044f:b66e#1");
	unsigned V = 0, P = 0; int I = -1;
	HTS_REQUIRE(ParseDeviceId("046d:c24f#1", V, P, I));
	HTS_CHECK(V == 0x046d && P == 0xc24f && I == 1);
	for (const char* Bad : { "", "046d", "046d:c24f", "046d:c24f#", "zzzz:c24f#0", "046d:c24f#-1", "046d:c24f#99", "046d:c24f#0 ", "46d:c24f#0" })
		HTS_CHECK_MSG(!ParseDeviceId(Bad, V, P, I), Bad);
}

HTS_TEST(Slots_DeviceKeepsItsSlotWhileUnplugged)
{
	SlotTable T;
	HTS_CHECK_EQ(T.Assign("046d:c24f#0"), 0);
	HTS_CHECK_EQ(T.Assign("044f:b66e#0"), 1);
	HTS_CHECK_EQ(T.Assign("046d:c24f#0"), 0);          // asked again: same slot
	HTS_CHECK_EQ(T.Find("044f:b66e#0"), 1);
	HTS_CHECK_EQ(T.Find("dead:beef#0"), -1);
	HTS_CHECK_EQ(T.IdOf(1), "044f:b66e#0");
	HTS_CHECK(T.IdOf(3).empty());
	HTS_CHECK(T.IdOf(-1).empty() && T.IdOf(99).empty());
}

HTS_TEST(Slots_FullTableRefusesTheFifthDevice)
{
	SlotTable T;
	for (int I = 0; I < MaxSlots; ++I) HTS_CHECK_EQ(T.Assign(DeviceId(0x1000 + I, 1, 0)), I);
	HTS_CHECK_EQ(T.Assign(DeviceId(0x2000, 1, 0)), -1);
	HTS_CHECK_EQ(T.Assign(""), -1);
}

HTS_TEST(Slots_RestoreFromHostileSavedList)
{
	SlotTable T;
	T.Set({ "046d:c24f#0", "046d:c24f#0", "", "044f:b66e#0", "a", "b", "c", "d", "e" });
	HTS_CHECK_EQ(T.Find("046d:c24f#0"), 0);
	HTS_CHECK_EQ(T.Ids().size(), static_cast<size_t>(MaxSlots));
	int Used = 0;
	for (const std::string& S : T.Ids()) if (!S.empty()) ++Used;
	HTS_CHECK(Used <= MaxSlots);
	HTS_CHECK_EQ(T.Find("046d:c24f#0"), 0);            // not duplicated
	int Count = 0;
	for (const std::string& S : T.Ids()) if (S == "046d:c24f#0") ++Count;
	HTS_CHECK_EQ(Count, 1);
}

HTS_TEST(Slots_HatDirections)
{
	struct Case { int Deg; bool U, R, D, L; };
	const Case Cases[] = { { -1, 0, 0, 0, 0 }, { 0, 1, 0, 0, 0 }, { 4500, 1, 1, 0, 0 }, { 9000, 0, 1, 0, 0 }, { 13500, 0, 1, 1, 0 }, { 18000, 0, 0, 1, 0 }, { 22500, 0, 0, 1, 1 }, { 27000, 0, 0, 0, 1 },
		{ 31500, 1, 0, 0, 1 }, { 35999, 1, 0, 0, 0 }, { 36000, 0, 0, 0, 0 }, { 99999, 0, 0, 0, 0 }, { -5, 0, 0, 0, 0 }, { 0x7fffffff, 0, 0, 0, 0 }, { static_cast<int>(0xFFFFFFFFu), 0, 0, 0, 0 } };
	for (const Case& C : Cases)
	{
		bool O[4];
		HatToDirections(C.Deg, O);
		HTS_CHECK_MSG(O[0] == C.U && O[1] == C.R && O[2] == C.D && O[3] == C.L, std::to_string(C.Deg));
	}
}
