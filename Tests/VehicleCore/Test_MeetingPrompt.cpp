// The HUD's prompt for a narrow-road meeting only the player can end (Vehicle/Core/HtsVehMeetingPrompt.h, traffic Phase 3, head order 31 Oct 2026): the
// traffic's hint (UHtsTrafficSubsystem::GetMeetingHint) turned into "REVERSE 60 m TO THE PASSING PLACE" / "PULL AHEAD ..." with an arrow, or
// "WAIT: ONCOMING TRUCK" while the other side makes room. Plain C++: the text, the arrow and the distance rounded to 5 m; empty when there is nothing.
#include "HtsTest.h"
#include "Vehicle/Core/HtsVehMeetingPrompt.h"

using namespace HtsVeh;

HTS_TEST(MeetingPrompt_Nothing_When_There_Is_No_Hint)
{
	const MeetingPrompt::Out O = MeetingPrompt::Make(MeetingPrompt::In());
	HTS_CHECK(!O.bShow);
	HTS_CHECK(O.English.empty() && O.Arg.empty() && O.Key.empty());
	HTS_CHECK_EQ(O.Arrow, 0);
}

HTS_TEST(MeetingPrompt_Distance_Is_Rounded_To_5_m_And_Never_Below_5)
{
	HTS_CHECK_EQ(MeetingPrompt::RoundMetres(62.4), 60);
	HTS_CHECK_EQ(MeetingPrompt::RoundMetres(62.6), 65);
	HTS_CHECK_EQ(MeetingPrompt::RoundMetres(57.5), 60);
	HTS_CHECK_EQ(MeetingPrompt::RoundMetres(2.0), 5);
	HTS_CHECK_EQ(MeetingPrompt::RoundMetres(0.0), 5);
	HTS_CHECK_EQ(MeetingPrompt::RoundMetres(-3.0), 5);
	HTS_CHECK_EQ(MeetingPrompt::RoundMetres(1.0e9), 995); // a broken number never prints a 10-digit distance
	HTS_CHECK_EQ(MeetingPrompt::RoundMetres(std::nan("")), 5);
}

HTS_TEST(MeetingPrompt_Reverse_And_Pull_Ahead_Say_Where_With_An_Arrow)
{
	MeetingPrompt::In I;
	I.K = MeetingPrompt::Kind::Reverse;
	I.Metres = 61.3;
	MeetingPrompt::Out O = MeetingPrompt::Make(I);
	HTS_CHECK(O.bShow);
	HTS_CHECK_EQ(O.English, std::string("REVERSE 60 m TO THE PASSING PLACE"));
	HTS_CHECK_EQ(O.Arg, std::string("60"));
	HTS_CHECK_EQ(O.Key, std::string(MeetingPrompt::ReverseKey));
	HTS_CHECK_EQ(O.Arrow, -1); // backwards
	I.K = MeetingPrompt::Kind::PullAhead;
	I.Metres = 23.0;
	O = MeetingPrompt::Make(I);
	HTS_CHECK_EQ(O.English, std::string("PULL AHEAD 25 m TO THE PASSING PLACE"));
	HTS_CHECK_EQ(O.Arrow, 1);
}

HTS_TEST(MeetingPrompt_Wait_Names_What_Is_Coming)
{
	MeetingPrompt::In I;
	I.K = MeetingPrompt::Kind::Wait;
	I.Metres = 40.0; // no distance in a wait
	I.O = MeetingPrompt::Other::Truck;
	MeetingPrompt::Out O = MeetingPrompt::Make(I);
	HTS_CHECK(O.bShow);
	HTS_CHECK_EQ(O.English, std::string("WAIT: ONCOMING TRUCK"));
	HTS_CHECK_EQ(O.Arrow, 0);
	HTS_CHECK(O.Arg.empty());
	I.O = MeetingPrompt::Other::Bus;
	HTS_CHECK_EQ(MeetingPrompt::Make(I).English, std::string("WAIT: ONCOMING BUS"));
	I.O = MeetingPrompt::Other::Car;
	HTS_CHECK_EQ(MeetingPrompt::Make(I).English, std::string("WAIT: ONCOMING CAR"));
	I.O = MeetingPrompt::Other::Bike;
	HTS_CHECK_EQ(MeetingPrompt::Make(I).English, std::string("WAIT: ONCOMING BIKE"));
	I.O = MeetingPrompt::Other::Vehicle;
	HTS_CHECK_EQ(MeetingPrompt::Make(I).English, std::string("WAIT: ONCOMING VEHICLE"));
}

HTS_TEST(MeetingPrompt_Kind_Of_The_Other_From_Its_Size_And_Class)
{
	HTS_CHECK(MeetingPrompt::OtherOf(true, true, false) == MeetingPrompt::Other::Bus);
	HTS_CHECK(MeetingPrompt::OtherOf(true, false, false) == MeetingPrompt::Other::Truck);
	HTS_CHECK(MeetingPrompt::OtherOf(false, false, true) == MeetingPrompt::Other::Bike);
	HTS_CHECK(MeetingPrompt::OtherOf(false, false, false) == MeetingPrompt::Other::Car);
}

HTS_TEST(MeetingPrompt_Blocked_Says_There_Is_No_Room_And_To_Back_Up)
{
	HtsVeh::MeetingPrompt::In I;
	I.K = HtsVeh::MeetingPrompt::Kind::Blocked;
	const HtsVeh::MeetingPrompt::Out O = HtsVeh::MeetingPrompt::Make(I);
	HTS_CHECK(O.bShow);
	HTS_CHECK(O.Arrow < 0);
	HTS_CHECK(!O.Key.empty() && !O.English.empty());
}
