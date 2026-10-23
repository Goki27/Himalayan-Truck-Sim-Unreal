#include "HtsTest.h"

#include <cmath>
#include <random>

#include "TestSupport.h"

using namespace HtsWorld;
using namespace HtsWorldTest;

namespace
{
	int AreaIndex(const WorldMap& W, const char* Id)
	{
		const int I = W.FindArea(Id);
		if (I < 0) HTS_FAIL(std::string("no such start area: ") + Id);
		return I;
	}

	/** The real world plus three start areas that open later (the game's three towns are open from the start): the rules of progress_rules.json are exercised on these. */
	LoadedWorld WorldWithLockedAreas()
	{
		LoadedWorld L = MustLoadWorld(false);
		const StartArea Template = L.World.Areas[0];
		for (const auto& Spec : { std::pair<const char*, const char*>{ "test_terai", "terai_freight" }, { "test_hills", "kumaon_hills" }, { "test_far", "kumaon_far" } })
		{
			StartArea A = Template;
			A.Id = Spec.first;
			A.Name = Spec.first;
			A.Unlock = Spec.second;
			L.World.Areas.push_back(A);
		}
		return L;
	}

	const char* SmallRules()
	{
		return R"({"version":1,"stats":[{"id":"reputation","label":"Reputation"},{"id":"licence","label":"Licence level","start":1},{"id":"money","label":"Money","unit":"Rs","start":100}],
		  "rules":{"open":[],"hard":[{"stat":"reputation","min":150},{"stat":"licence","min":2},{"stat":"money","min":2.5}]}})";
	}
}

HTS_TEST(Progress_RuleBookOfTheGameLoads)
{
	const LoadedWorld L = MustLoadWorld(false);
	HTS_CHECK_EQ(L.Rules.Stats.size(), size_t(5));
	HTS_REQUIRE(L.Rules.Find("open") != nullptr);
	HTS_CHECK(L.Rules.Find("open")->All.empty());
	HTS_REQUIRE(L.Rules.Find("kumaon_hills") != nullptr);
	HTS_CHECK_EQ(L.Rules.Find("kumaon_hills")->All.size(), size_t(2));
	HTS_CHECK(L.Rules.Find("no_such_rule") == nullptr);
	const ProgressState S = L.Rules.NewState();
	HTS_CHECK_NEAR(S.Stat("licence"), 1.0, 0.0);
	HTS_CHECK_NEAR(S.Stat("reputation"), 0.0, 0.0);
	HTS_CHECK_NEAR(S.Stat("money"), 25000.0, 0.0);
	HTS_CHECK_NEAR(S.Stat("no_such_stat"), 0.0, 0.0);
	HTS_CHECK(S.SelectedStart.empty());
	HTS_CHECK(S.Unlocked.empty());
}

HTS_TEST(Progress_RuleBookRefusesBrokenFiles)
{
	RuleBook B;
	std::string Error;
	HTS_CHECK(B.Load(SmallRules(), Error));
	HTS_CHECK(!B.Load(R"({"version":1,"stats":[{"id":"a"}],"rules":{"r":[{"stat":"b","min":1}]}})", Error));
	HTS_CHECK(Error.find("unknown stat 'b'") != std::string::npos);
	HTS_CHECK(!B.Load(R"({"version":1,"stats":[{"id":"a"},{"id":"a"}],"rules":{}})", Error));
	HTS_CHECK(!B.Load(R"({"version":1,"stats":[{"id":"a"}]})", Error));          // no rules
	HTS_CHECK(!B.Load(R"({"version":1,"rules":{}})", Error));                    // no stats
	HTS_CHECK(!B.Load(R"({"version":2,"stats":[],"rules":{}})", Error));
	HTS_CHECK(!B.Load(R"({"version":1,"stats":[{"id":"a"}],"rules":{"r":[],"r":[]}})", Error));   // a rule id twice
	HTS_CHECK(!B.Load("{", Error));
	HTS_CHECK(Error.find("line ") != std::string::npos);
}

HTS_TEST(Progress_RulesAreAllOfTheRequirements)
{
	RuleBook B;
	std::string Error;
	HTS_REQUIRE(B.Load(SmallRules(), Error));
	const Rule& Hard = *B.Find("hard");
	ProgressState S = B.NewState();
	HTS_CHECK(RuleMet(*B.Find("open"), S));
	HTS_CHECK(!RuleMet(Hard, S));
	S.Stats["reputation"] = 150;
	S.Stats["licence"] = 2;
	S.Stats["money"] = 2.4;
	HTS_CHECK(!RuleMet(Hard, S));   // money is a little short
	S.Stats["money"] = 2.5;
	HTS_CHECK(RuleMet(Hard, S));    // a minimum is reached when the value equals it
	S.Stats["reputation"] = 149.999;
	HTS_CHECK(!RuleMet(Hard, S));
	// a stat that was never set counts as 0
	ProgressState Empty;
	HTS_CHECK(RuleMet(*B.Find("open"), Empty));
	HTS_CHECK(!RuleMet(Hard, Empty));
}

HTS_TEST(Progress_MissingRequirementsAreSaidInPlainWords)
{
	RuleBook B;
	std::string Error;
	HTS_REQUIRE(B.Load(SmallRules(), Error));
	const Rule& Hard = *B.Find("hard");
	ProgressState S = B.NewState();
	HTS_CHECK_EQ(DescribeMissing(Hard, B, S), std::string("Reputation 150 (you have 0), Licence level 2 (you have 1)"));   // money (100) is enough
	S.Stats["reputation"] = 200;
	S.Stats["money"] = 1;
	HTS_CHECK_EQ(DescribeMissing(Hard, B, S), std::string("Licence level 2 (you have 1), Money 2.5 Rs (you have 1)"));
	S.Stats["licence"] = 2;
	S.Stats["money"] = 3;
	HTS_CHECK_EQ(DescribeMissing(Hard, B, S), std::string());
	HTS_CHECK_EQ(DescribeMissing(*B.Find("open"), B, S), std::string());
}

HTS_TEST(Progress_StartAreasOpenAndCloseWithTheRules)
{
	const LoadedWorld L = WorldWithLockedAreas();
	ProgressState S = L.Rules.NewState();
	const int Hald = AreaIndex(L.World, "haldwani"), Nai = AreaIndex(L.World, "nainital"), Alm = AreaIndex(L.World, "almora");
	const int Kash = AreaIndex(L.World, "test_terai"), Ran = AreaIndex(L.World, "test_hills");
	// a new career: the three towns are open, the others say what they need
	for (const int I : { Hald, Nai, Alm })
	{
		const UnlockStatus St = AreaStatus(L.World, L.Rules, S, I);
		HTS_CHECK(St.bUnlocked);
		HTS_CHECK(St.bAvailable);
		HTS_CHECK(St.Why.empty());
	}
	UnlockStatus K = AreaStatus(L.World, L.Rules, S, Kash);
	HTS_CHECK(!K.bUnlocked);
	HTS_CHECK(!K.bAvailable);
	HTS_CHECK_EQ(K.Why, std::string("Locked: needs Reputation 100 (you have 0)"));
	HTS_CHECK_EQ(AreaStatus(L.World, L.Rules, S, Ran).Why, std::string("Locked: needs Reputation 200 (you have 0), Licence level 2 (you have 1)"));

	S.Stats["reputation"] = 100;
	HTS_CHECK(AreaStatus(L.World, L.Rules, S, Kash).bAvailable);
	HTS_CHECK(!AreaStatus(L.World, L.Rules, S, Ran).bAvailable);
	S.Stats["reputation"] = 250;
	HTS_CHECK_EQ(AreaStatus(L.World, L.Rules, S, Ran).Why, std::string("Locked: needs Licence level 2 (you have 1)"));
	S.Stats["licence"] = 2;
	HTS_CHECK(AreaStatus(L.World, L.Rules, S, Ran).bAvailable);
}

HTS_TEST(Progress_RegionsWithoutAMapSayComingLater)
{
	const LoadedWorld L = MustLoadWorld(false);
	ProgressState S = L.Rules.NewState();
	const int Uk = L.World.FindRegion("uttarakhand"), Him = L.World.FindRegion("himachal"), Lad = L.World.FindRegion("ladakh");
	HTS_REQUIRE(Uk >= 0 && Him >= 0 && Lad >= 0);
	HTS_CHECK(RegionStatus(L.World, L.Rules, S, Uk).bAvailable);
	UnlockStatus H = RegionStatus(L.World, L.Rules, S, Him);
	HTS_CHECK(!H.bUnlocked);
	HTS_CHECK(!H.bAvailable);
	HTS_CHECK_EQ(H.Why, std::string("Coming later. Opens with Reputation 500 (you have 0), Licence level 3 (you have 1)"));
	// progress opens the region by the rules, but with no map it is still not playable
	S.Stats["reputation"] = 900;
	S.Stats["licence"] = 3;
	S.Stats["money"] = 600000;
	H = RegionStatus(L.World, L.Rules, S, Him);
	HTS_CHECK(H.bUnlocked);
	HTS_CHECK(!H.bAvailable);
	HTS_CHECK_EQ(H.Why, std::string("Coming later"));
	HTS_CHECK(RegionStatus(L.World, L.Rules, S, Lad).bUnlocked);
	// the same region once its map exists
	WorldMap W = L.World;
	W.Regions[static_cast<size_t>(Him)].bPlayable = true;
	HTS_CHECK(RegionStatus(W, L.Rules, S, Him).bAvailable);
	RefreshUnlocks(W, L.Rules, S);   // the region is remembered ...
	S.Stats["reputation"] = 10;
	HTS_CHECK(RegionStatus(W, L.Rules, S, Him).bAvailable);   // ... and does not close when the reputation falls
}

HTS_TEST(Progress_AnAreaOfARegionWithoutAMapIsNotAvailable)
{
	const LoadedWorld L = MustLoadWorld(false);
	WorldMap W = L.World;
	ProgressState S = L.Rules.NewState();
	const int A = AreaIndex(W, "haldwani");
	W.Areas[static_cast<size_t>(A)].Region = "himachal";   // a start area in a region that is not built yet
	const UnlockStatus St = AreaStatus(W, L.Rules, S, A);
	HTS_CHECK(!St.bAvailable);
	HTS_CHECK(!St.Why.empty());
}

HTS_TEST(Progress_AnUnlockIsForGood)
{
	const LoadedWorld L = WorldWithLockedAreas();
	ProgressState S = L.Rules.NewState();
	const int Kash = AreaIndex(L.World, "test_terai");
	HTS_CHECK(RefreshUnlocks(L.World, L.Rules, S).size() >= 1);   // the open regions and areas are remembered first
	const size_t Known = S.Unlocked.size();
	HTS_CHECK(S.IsUnlocked("haldwani"));
	HTS_CHECK(S.IsUnlocked("uttarakhand"));
	HTS_CHECK(!S.IsUnlocked("test_terai"));
	HTS_CHECK(RefreshUnlocks(L.World, L.Rules, S).empty());       // nothing new: nothing is reported twice

	S.Stats["reputation"] = 120;
	const std::vector<std::string> New = RefreshUnlocks(L.World, L.Rules, S);
	HTS_REQUIRE(New.size() == 1);
	HTS_CHECK_EQ(New[0], std::string("test_terai"));
	HTS_CHECK_EQ(S.Unlocked.size(), Known + 1);

	S.Stats["reputation"] = 0;   // reputation falls: the area stays open
	HTS_CHECK(AreaStatus(L.World, L.Rules, S, Kash).bAvailable);
	HTS_CHECK(RefreshUnlocks(L.World, L.Rules, S).empty());
}

HTS_TEST(Progress_AnAreaCanBeOpenedByHand)
{
	const LoadedWorld L = WorldWithLockedAreas();
	ProgressState S = L.Rules.NewState();
	const int Ran = AreaIndex(L.World, "test_hills");
	HTS_CHECK(!AreaStatus(L.World, L.Rules, S, Ran).bAvailable);
	HTS_CHECK(S.AddUnlocked("test_hills"));    // a story event, or the debug command
	HTS_CHECK(!S.AddUnlocked("test_hills"));   // the second time it is already there
	HTS_CHECK(AreaStatus(L.World, L.Rules, S, Ran).bAvailable);
	HTS_CHECK_EQ(S.Unlocked.size(), size_t(1));
}

HTS_TEST(Progress_SaveRoundTrip)
{
	std::mt19937_64 Rng(HtsTest::G.Seed);
	std::uniform_real_distribution<double> U(-1.0e6, 1.0e6);
	const char* Names[] = { "reputation", "licence", "money", "deliveries", "km_driven", "caf\xC3\xA9", "quote\"slash\\", "tab\tnewline\n" };
	for (int Round = 0; Round < 300 * HtsTest::G.Scale; ++Round)
	{
		ProgressState S;
		for (const char* N : Names)
			if (Rng() % 2) S.Stats[N] = (Rng() % 3 == 0) ? static_cast<double>(Rng() % 100000) : U(Rng);
		const size_t Ids = Rng() % 6;
		for (size_t I = 0; I < Ids; ++I) S.AddUnlocked(std::string(Names[Rng() % 8]) + std::to_string(Rng() % 4));
		if (Rng() % 2) S.SelectedStart = "haldwani";
		if (Rng() % 2) S.CurrentRegion = "uttarakhand";
		S.bHasLastPosition = Rng() % 2 == 0;
		if (S.bHasLastPosition)
		{
			S.LastRegion = "uttarakhand";
			S.LastX = U(Rng) / 100.0;
			S.LastY = U(Rng) / 100.0;
			S.LastZ = U(Rng) / 1000.0;
			S.LastYawDeg = std::fmod(U(Rng), 180.0);
		}
		const std::string Text = S.ToJson();
		ProgressState Back;
		std::string Error;
		HTS_REQUIRE(ProgressState::FromJson(Text, Back, Error));
		HTS_CHECK_MSG(Back == S, "the progress did not read back the same: " + Text);
		HTS_CHECK_EQ(Back.ToJson(), Text);   // and writes the same text again
	}
}

HTS_TEST(Progress_SaveTextIsStable)
{
	ProgressState S;
	S.Stats["reputation"] = 150.5;
	S.Stats["licence"] = 2;
	S.Stats["money"] = 25000;
	S.AddUnlocked("a");
	S.AddUnlocked("b");
	S.SelectedStart = "haldwani";
	S.CurrentRegion = "uttarakhand";
	S.bHasLastPosition = true;
	S.LastRegion = "uttarakhand";
	S.LastX = 1169.52;
	S.LastY = 4182.93;
	S.LastZ = 46;
	S.LastYawDeg = -83;
	HTS_CHECK_EQ(S.ToJson(),
		std::string(R"({"version":1,"stats":{"licence":2,"money":25000,"reputation":150.5},"unlocked":["a","b"],"selected_start":"haldwani","current_region":"uttarakhand","last":{"region":"uttarakhand","x":1169.52,"y":4182.93,"z":46,"yaw":-83}})"));
	// a career without a last position writes none
	S.bHasLastPosition = false;
	HTS_CHECK(S.ToJson().find("\"last\"") == std::string::npos);
}

HTS_TEST(Progress_SaveToleratesNewerAndOlderFiles)
{
	ProgressState S;
	S.SelectedStart = "keep";
	std::string Error;
	// a newer game wrote more: unknown members and a higher version are no reason to lose the known ones
	HTS_REQUIRE(ProgressState::FromJson(R"({"version":7,"future":{"a":[1,2,3]},"stats":{"reputation":12,"label":"x"},"unlocked":["one",5,"two"],"selected_start":"s","current_region":"r"})", S, Error));
	HTS_CHECK_EQ(S.Version, 7);
	HTS_CHECK_NEAR(S.Stat("reputation"), 12.0, 0.0);
	HTS_CHECK(S.Stats.find("label") == S.Stats.end());   // a stat that is not a number is dropped
	HTS_CHECK(S.IsUnlocked("one") && S.IsUnlocked("two"));
	HTS_CHECK_EQ(S.Unlocked.size(), size_t(2));
	HTS_CHECK_EQ(S.SelectedStart, std::string("s"));
	HTS_CHECK(!S.bHasLastPosition);
	// an older file with fewer members: the rest has the defaults
	HTS_REQUIRE(ProgressState::FromJson(R"({"version":1})", S, Error));
	HTS_CHECK(S.Stats.empty() && S.Unlocked.empty() && S.SelectedStart.empty());
}

HTS_TEST(Progress_SaveRefusesWhatIsNoProgress)
{
	ProgressState S;
	S.SelectedStart = "keep";
	std::string Error;
	for (const char* Text : { "", "{", "[]", "42", "\"x\"", "{}", "{\"version\":0}", "{\"version\":\"1\"}", "{\"stats\":{}}", "null" })
	{
		HTS_CHECK_MSG(!ProgressState::FromJson(Text, S, Error), std::string("accepted: ") + Text);
		HTS_CHECK_EQ(S.SelectedStart, std::string("keep"));   // the state is left alone
	}
}
