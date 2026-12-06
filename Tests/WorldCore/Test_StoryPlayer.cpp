// The story player (World/Core/HtsStoryPlayer.h): reads the dialogue files of Data/Story, and given what the game reports (a trigger with its arguments) and what is true
// at that moment (mission, passenger, flags, speed), says which lines are spoken now. Plain C++; the pawn and the HUD only feed it and play what it returns.
#include "HtsTest.h"

#include <set>
#include <string>
#include <vector>

#include "TestSupport.h"
#include "World/Core/HtsStoryPlayer.h"

using namespace HtsStory;

namespace
{
	const char* TwoLines = R"J({"version":1,"entries":[
		{"id":"A.1","mission":"M01","speaker":"ustad","channel":"cab","trigger":"veh.engine.off","args":{},"conditions":["mission:M01:active","passenger:ustad"],"text_hi":"हिं","text_en":"Start it.","once":true},
		{"id":"A.2","mission":"M01","speaker":"hint","channel":"hint","trigger":"road.hairpin.ahead","args":{"distance_m":120},"conditions":["!flag:horn_taught","speed:10-200"],"text_hi":"हिं","text_en":"Hairpin.","cooldown_s":30}
	]})J";

	Player Make(const char* Text = TwoLines)
	{
		Player P; std::vector<std::string> Problems;
		HTS_REQUIRE(P.Load(Text, Problems));
		HTS_CHECK(Problems.empty());
		return P;
	}
	State Cab() { State S; S.Truths = { "mission:M01:active", "passenger:ustad" }; S.SpeedKmh = 20.0; return S; }
	Event Ev(const char* T) { Event E; E.Trigger = T; return E; }
}

HTS_TEST(Story_ALineSpeaksWhenItsTriggerFiresAndItsConditionsHold)
{
	Player P = Make(); State S = Cab();
	const std::vector<const Entry*> Out = P.OnEvent(Ev("veh.engine.off"), S);
	HTS_REQUIRE(Out.size() == 1u);
	HTS_CHECK(Out[0]->Id == "A.1");
	HTS_CHECK(Out[0]->TextEn == "Start it.");
	HTS_CHECK(Out[0]->Speaker == "ustad");
}

HTS_TEST(Story_ALineWithOnceSpeaksOnlyOnce)
{
	Player P = Make(); State S = Cab();
	HTS_CHECK_EQ(P.OnEvent(Ev("veh.engine.off"), S).size(), size_t(1));
	HTS_CHECK_EQ(P.OnEvent(Ev("veh.engine.off"), S).size(), size_t(0));
	HTS_CHECK(P.HasPlayed("A.1"));
	P.ResetPlayed();
	HTS_CHECK_EQ(P.OnEvent(Ev("veh.engine.off"), S).size(), size_t(1));
}

HTS_TEST(Story_AnotherTriggerOrAFalseConditionStaysSilent)
{
	Player P = Make(); State S = Cab();
	HTS_CHECK(P.OnEvent(Ev("veh.engine.running"), S).empty());
	S.Truths.erase("passenger:ustad");
	HTS_CHECK(P.OnEvent(Ev("veh.engine.off"), S).empty());          // Ustad is not in the cab
	S.Truths.insert("passenger:ustad"); S.Truths.erase("mission:M01:active");
	HTS_CHECK(P.OnEvent(Ev("veh.engine.off"), S).empty());          // the mission is not active
	HTS_CHECK(!P.HasPlayed("A.1"));                                 // a refused line is not "played"
}

HTS_TEST(Story_ArgumentsMustMatchAndANegatedConditionAndASpeedRangeAreUnderstood)
{
	Player P = Make(); State S = Cab();
	Event E = Ev("road.hairpin.ahead"); E.Args["distance_m"] = 80;
	HTS_CHECK(P.OnEvent(E, S).empty());                              // 80 m is not the 120 m the line waits for
	E.Args["distance_m"] = 120;
	HTS_CHECK_EQ(P.OnEvent(E, S).size(), size_t(1));
	S.SpeedKmh = 5.0; P.ResetPlayed(); P.Tick(1000.0);
	HTS_CHECK(P.OnEvent(E, S).empty());                              // speed:10-200 does not hold at 5 km/h
	S.SpeedKmh = 50.0; S.Truths.insert("flag:horn_taught");
	HTS_CHECK(P.OnEvent(E, S).empty());                              // !flag:horn_taught does not hold
}

HTS_TEST(Story_ACooldownKeepsAHintFromRepeatingAndLetsItReturnLater)
{
	Player P = Make(); State S = Cab();
	Event E = Ev("road.hairpin.ahead"); E.Args["distance_m"] = 120;
	HTS_CHECK_EQ(P.OnEvent(E, S).size(), size_t(1));
	P.Tick(10.0);
	HTS_CHECK(P.OnEvent(E, S).empty());                              // 10 s later: still cooling (30 s)
	P.Tick(25.0);
	HTS_CHECK_EQ(P.OnEvent(E, S).size(), size_t(1));                 // 35 s: allowed again
}

HTS_TEST(Story_BadFilesAreRefusedWithAReasonAndAnUnknownConditionIsReportedNotIgnored)
{
	Player P; std::vector<std::string> Problems;
	HTS_CHECK(!P.Load("{not json", Problems)); HTS_CHECK(!Problems.empty());
	Problems.clear();
	HTS_CHECK(!P.Load(R"J({"entries":[{"id":"X","trigger":"t"}]})J", Problems));            // no text_en: a line nobody can read
	Problems.clear();
	HTS_CHECK(!P.Load(R"J({"entries":[{"id":"X","trigger":"t","text_en":"a"},{"id":"X","trigger":"t","text_en":"b"}]})J", Problems));   // the same id twice
	Problems.clear();
	HTS_CHECK(P.Load(R"J({"entries":[{"id":"X","trigger":"t","text_en":"a","conditions":["speed:fast"]}]})J", Problems));
	HTS_CHECK(!Problems.empty());                                                                // a speed range that is not numbers is a problem, the line never plays
	State S;
	HTS_CHECK(P.OnEvent(Ev("t"), S).empty());
}

HTS_TEST(Story_TheRealOpeningFileLoadsCleanAndEveryVoiceFileHasItsLine)
{
	Player P; std::vector<std::string> Problems;
	HTS_REQUIRE(P.Load(HtsWorldTest::MustReadProjectFile("Data/Story/dialogue_opening.json"), Problems));
	for (const std::string& X : Problems) HtsTest::Report(__FILE__, __LINE__, X);
	HTS_CHECK(Problems.empty());
	HTS_CHECK(P.Count() == 71u);
	size_t WithVoice = 0;
	for (const char* Id : { "OP.049", "OP.060", "OP.077", "OP.043", "OP.015", "OP.081" }) { const Entry* E = P.Find(Id); HTS_REQUIRE(E != nullptr); ++WithVoice; HTS_CHECK(!E->TextHi.empty()); }
	HTS_CHECK_EQ(WithVoice, size_t(6));
}

HTS_TEST(Story_TheFirstMinutesInTheCabPlayInTheScriptedOrder)
{
	// Ustad's first lines, in the order the producer's script gives them, driven only by the events the pawn will report
	Player P; std::vector<std::string> Problems;
	HTS_REQUIRE(P.Load(HtsWorldTest::MustReadProjectFile("Data/Story/dialogue_opening.json"), Problems));
	State S = Cab(); S.Truths.insert("gearbox:manual"); S.SpeedKmh = 0.0;
	const auto Has = [](const std::vector<const Entry*>& V, const char* Id) { for (const Entry* E : V) if (E->Id == Id) return true; return false; };
	const auto Say = [&](const char* Trigger, double Time) { P.Tick(Time); return P.OnEvent(Ev(Trigger), S); };
	std::vector<const Entry*> A = Say("veh.engine.off", 0.5);      HTS_CHECK(Has(A, "OP.060")); HTS_CHECK(Has(A, "HC.001"));   // Ustad speaks and the hint card shows
	A = Say("veh.engine.cranking", 2.0);                           HTS_CHECK(Has(A, "OP.061"));
	A = Say("veh.engine.off", 1.0);                                HTS_CHECK(!Has(A, "OP.060"));              // said once
}

HTS_TEST(Story_HostileFilesNeverCrashAndAGroupSpeaksOnlyItsFirstVariant)
{
	std::vector<std::string> Problems;
	for (const char* Bad : { "", "[]", "{}", "{\"entries\":5}", "{\"entries\":[null,1,\"x\"]}", "{\"entries\":[{\"id\":\"A\",\"trigger\":\"t\",\"text_en\":\"x\",\"args\":[1,2],\"conditions\":\"no\",\"tags\":7}]}" })
	{
		Player P; Problems.clear();
		P.Load(Bad, Problems);                    // true or false, but never a crash
		State S; (void)P.OnEvent(Ev("t"), S);
	}
	Player P; Problems.clear();
	HTS_REQUIRE(P.Load(R"J({"entries":[
		{"id":"G.1","trigger":"t","text_en":"one","group":"hello"},{"id":"G.2","trigger":"t","text_en":"two","group":"hello"},{"id":"G.3","trigger":"t","text_en":"three"}]})J", Problems));
	State S;
	const std::vector<const Entry*> Out = P.OnEvent(Ev("t"), S);
	HTS_REQUIRE(Out.size() == 2u);
	HTS_CHECK(Out[0]->Id == "G.1"); HTS_CHECK(Out[1]->Id == "G.3");
}
