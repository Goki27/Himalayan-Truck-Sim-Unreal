#include "HtsTest.h"

#include <cmath>
#include <limits>
#include <set>
#include <string>

#include "TestSupport.h"
#include "UI/Core/HtsUiNotify.h"
#include "UI/Core/HtsUiStrings.h"

using namespace HtsUi;

namespace
{
	NoteSpec Make(const char* Key, int Priority = 0, double Duration = 4.0)
	{
		NoteSpec S;
		S.Key = Key; S.Priority = Priority; S.Duration = Duration;
		return S;
	}
}

HTS_TEST(Notify_ShowsPostedNotesAndExpiresThem)
{
	Notifier N;
	const int Id = N.Post(Make("notify.saved", 0, 2.0));
	HTS_CHECK(Id > 0);
	HTS_REQUIRE(N.Visible().size() == 1);
	HTS_CHECK_EQ(N.Visible()[0]->Spec.Key, std::string("notify.saved"));
	N.Update(1.9);
	HTS_CHECK_EQ(N.Visible().size(), size_t(1));
	N.Update(0.2);
	HTS_CHECK(N.Visible().empty()); HTS_CHECK_EQ(N.ActiveCount(), size_t(0));
	HTS_CHECK_EQ(N.History().size(), size_t(1));
}

HTS_TEST(Notify_ThreeVisibleTheRestWaitAndTheirTimeWaitsToo)
{
	Notifier N(3);
	for (int I = 0; I < 5; ++I) N.Post(Make(("note.n" + std::to_string(I)).c_str(), 0, 3.0));
	HTS_CHECK_EQ(N.Visible().size(), size_t(3));
	HTS_CHECK_EQ(N.ActiveCount(), size_t(5));
	N.Update(2.5);                                    // the two that wait have not been seen: no time ran for them
	HTS_CHECK_EQ(N.Visible().size(), size_t(3));
	N.Update(0.6);                                    // the first three are gone, the other two now show
	std::set<std::string> Keys;
	for (const Note* P : N.Visible()) Keys.insert(P->Spec.Key);
	HTS_CHECK_EQ(Keys.size(), size_t(2));
	HTS_CHECK(Keys.count("note.n3") == 1 && Keys.count("note.n4") == 1);
	HTS_CHECK(N.Visible()[0]->Age < 0.1);
}

HTS_TEST(Notify_PriorityFirstThenFirstCome)
{
	Notifier N(3);
	N.Post(Make("a.low", 0)); N.Post(Make("b.low_newer", 0)); N.Post(Make("c.alert", 5)); N.Post(Make("d.mid", 2));
	const std::vector<const Note*> V = N.Visible();
	HTS_REQUIRE(V.size() == 3);
	HTS_CHECK_EQ(V[0]->Spec.Key, std::string("c.alert"));
	HTS_CHECK_EQ(V[1]->Spec.Key, std::string("d.mid"));
	HTS_CHECK_EQ(V[2]->Spec.Key, std::string("a.low"));   // the same priority: first come, first shown
}

HTS_TEST(Notify_RepeatsBecomeOneNoteWithACount)
{
	Notifier N;
	NoteSpec S = Make("fuel.low", 3, 4.0);
	S.Args = { "12 km" };
	const int A = N.Post(S);
	N.Update(3.0);
	const int B = N.Post(S);                          // the same warning again: one note, time restarted
	HTS_CHECK_EQ(A, B);
	HTS_REQUIRE(N.Visible().size() == 1);
	HTS_CHECK_EQ(N.Visible()[0]->Count, 2);
	HTS_CHECK(N.Visible()[0]->Age < 0.01);
	S.Args = { "11 km" };                             // other arguments: another note
	HTS_CHECK(N.Post(S) != A);
	HTS_CHECK_EQ(N.ActiveCount(), size_t(2));
}

HTS_TEST(Notify_ACooldownStopsAWarningThatFiresEveryFrame)
{
	Notifier N;
	NoteSpec S = Make("fuel.low", 3, 1.0);
	S.Cooldown = 30.0;
	HTS_CHECK(N.Post(S) > 0);
	N.Update(1.1);                                    // it ended
	HTS_CHECK(N.Visible().empty());
	for (int Frame = 0; Frame < 100; ++Frame) { HTS_CHECK_EQ(N.Post(S), 0); N.Update(0.016); }   // 1.6 s later: still cooling down
	N.Update(31.0);
	HTS_CHECK(N.Post(S) > 0);
}

HTS_TEST(Notify_StickyStaysUntilDismissedAndAlertsAreNotPushedOut)
{
	Notifier N(2, 4);
	NoteSpec Empty = Make("fuel.empty", 9);
	Empty.bSticky = true;
	const int Id = N.Post(Empty);
	N.Update(1000.0);
	HTS_CHECK_EQ(N.Visible().size(), size_t(1));
	for (int I = 0; I < 10; ++I) N.Post(Make(("spam.n" + std::to_string(I)).c_str(), 0));   // a full queue drops the least important, never the alert
	HTS_CHECK(N.ActiveCount() <= 4);
	bool bFound = false;
	for (const Note* P : N.Visible()) if (P->Id == Id) bFound = true;
	HTS_CHECK(bFound);
	N.Dismiss(Id);
	for (const Note* P : N.Visible()) HTS_CHECK(P->Id != Id);
	N.Dismiss(99999);                                 // an unknown id does nothing
	N.Clear();
	HTS_CHECK_EQ(N.ActiveCount(), size_t(0));
}

HTS_TEST(Notify_HostileInput)
{
	Notifier N;
	HTS_CHECK_EQ(N.Post(Make("", 0)), 0);             // no key: dropped
	NoteSpec S = Make("x.y", 0, -5.0);                // a negative or absurd duration is repaired
	const int A = N.Post(S);
	HTS_CHECK(A > 0);
	N.Update(-1.0); N.Update(std::numeric_limits<double>::quiet_NaN()); N.Update(std::numeric_limits<double>::infinity());
	HTS_CHECK_EQ(N.Visible().size(), size_t(1));      // junk steps change nothing
	N.Update(1.0);
	HTS_CHECK(N.Visible().empty());                   // the repaired duration is at least 0.5 s and at most 30 s
	NoteSpec Huge = Make("x.huge", 0, 1e9);
	N.Post(Huge);
	N.Update(31.0);
	HTS_CHECK(N.Visible().empty());
	for (int I = 0; I < 100000; ++I) N.Post(Make(("x.flood" + std::to_string(I)).c_str(), I % 7));                          // a flood stays bounded
	HTS_CHECK(N.ActiveCount() <= 20); HTS_CHECK(N.History().size() <= 50);
}

HTS_TEST(Loading_ProgressIsWeightedAndNeverGoesBack)
{
	LoadingModel L;
	L.Begin({ { "loading.stage.data", 1.0 }, { "loading.stage.world", 6.0 }, { "loading.stage.truck", 3.0 } }, 0.0, false);
	HTS_CHECK_NEAR(L.Progress(), 0.0, 1e-9);
	HTS_CHECK_EQ(L.CurrentStage(), 0); HTS_CHECK_EQ(L.CurrentStageKey(), std::string("loading.stage.data"));
	L.CompleteStage(0);
	HTS_CHECK_NEAR(L.Progress(), 0.1, 1e-9);
	L.SetStageProgress(1, 0.5);
	HTS_CHECK_NEAR(L.Progress(), 0.4, 1e-9);
	L.SetStageProgress(1, 0.2);                       // a streaming system reports less: the bar stays
	HTS_CHECK_NEAR(L.Progress(), 0.4, 1e-9);
	L.SetStageProgress(7, 1.0); L.SetStageProgress(-1, 1.0);   // no such stage
	L.SetStageProgress(2, std::nan("")); L.SetStageProgress(2, -3.0); L.SetStageProgress(2, 9.0);
	HTS_CHECK_NEAR(L.Progress(), 0.1 + 0.3 + 0.3, 1e-9);       // 9.0 is clamped to done, NaN and negative did nothing
	HTS_CHECK_EQ(L.CurrentStage(), 1);
	L.CompleteStage(1);
	HTS_CHECK(L.IsComplete()); HTS_CHECK_NEAR(L.Progress(), 1.0, 1e-9); HTS_CHECK_EQ(L.CurrentStage(), -1);
}

HTS_TEST(Loading_MinimumTimeAndWaitingForAKey)
{
	LoadingModel L;
	L.Begin({ { "loading.stage.world", 1.0 } }, 1.5, true);
	L.CompleteStage(0);
	HTS_CHECK(!L.CanClose());                          // done but only 0 s on screen: no flash
	L.Tick(1.0); HTS_CHECK(!L.CanClose());
	L.Tick(0.6); HTS_CHECK(!L.CanClose()); HTS_CHECK(L.NeedsKey());
	L.PressKey();
	HTS_CHECK(L.CanClose()); HTS_CHECK(!L.NeedsKey());
	LoadingModel M;
	M.Begin({ { "loading.stage.world", 1.0 } }, 0.0, false);
	HTS_CHECK(!M.CanClose());                          // not complete
	M.CompleteStage(0);
	HTS_CHECK(M.CanClose());
	LoadingModel Z;                                    // no stages at all: complete at once, still shown for the minimum
	Z.Begin({}, 1.0, false);
	HTS_CHECK(Z.IsComplete()); HTS_CHECK_NEAR(Z.Progress(), 1.0, 1e-9); HTS_CHECK(!Z.CanClose());
	Z.Tick(1.0); HTS_CHECK(Z.CanClose());
	LoadingModel W;                                    // all weights zero or negative: treated as equal, never a division by zero
	W.Begin({ { "a.b", 0.0 }, { "c.d", -2.0 } }, 0.0, false);
	W.CompleteStage(0);
	HTS_CHECK_NEAR(W.Progress(), 0.5, 1e-9);
}

HTS_TEST(Loading_FailureIsShownNotHidden)
{
	LoadingModel L;
	L.Begin({ { "loading.stage.world", 1.0 } }, 0.0, false);
	L.Fail("the level could not be opened");
	HTS_CHECK(L.HasFailed()); HTS_CHECK_EQ(L.FailReason(), std::string("the level could not be opened"));
	L.CompleteStage(0); L.Tick(100.0); L.PressKey();
	HTS_CHECK(!L.CanClose());                          // a failed load never "closes" into a half-loaded game
	L.Begin({ { "a.b", 1.0 } }, 0.0, false);           // a new Begin resets everything
	HTS_CHECK(!L.HasFailed()); HTS_CHECK_NEAR(L.Progress(), 0.0, 1e-9);
}

HTS_TEST(Loading_TipsRotateWithoutRepeatsUntilAllWereShown)
{
	StringTable T;
	std::string Err;
	HTS_REQUIRE(T.Load(HtsUiTest::MustReadProjectFile("Data/Ui/strings.json"), Err));
	std::vector<std::string> Tips;
	for (const std::string& K : T.Keys()) if (K.rfind("tip.", 0) == 0) Tips.push_back(K);
	HTS_REQUIRE(Tips.size() >= 8);
	LoadingModel L;
	L.Begin({ { "a.b", 1.0 } }, 0.0, false);
	L.SetTips(Tips, 7, 8.0);
	std::set<std::string> Seen;
	std::string Last;
	for (size_t I = 0; I < Tips.size(); ++I)
	{
		const std::string& Tip = L.CurrentTip();
		HTS_CHECK(Seen.insert(Tip).second);           // every tip once before any repeats
		HTS_CHECK(Tip != Last);
		Last = Tip;
		L.Tick(8.01);
	}
	HTS_CHECK_EQ(Seen.size(), Tips.size());
	HTS_CHECK(L.CurrentTip() != Last);                // the second round does not start with the tip that was last
	LoadingModel Other;
	Other.Begin({ { "a.b", 1.0 } }, 0.0, false);
	Other.SetTips(Tips, 8, 8.0);
	LoadingModel Same;
	Same.Begin({ { "a.b", 1.0 } }, 0.0, false);
	Same.SetTips(Tips, 7, 8.0);
	LoadingModel First;
	First.Begin({ { "a.b", 1.0 } }, 0.0, false);
	First.SetTips(Tips, 7, 8.0);
	HTS_CHECK_EQ(Same.CurrentTip(), First.CurrentTip());   // the same seed gives the same order
	LoadingModel None;
	None.Begin({ { "a.b", 1.0 } }, 0.0, false);
	HTS_CHECK_EQ(None.CurrentTip(), std::string(""));      // no tips: nothing, no crash
	None.SetTips({}, 1, 8.0); None.Tick(100.0);
	HTS_CHECK_EQ(None.CurrentTip(), std::string(""));
	LoadingModel One;
	One.SetTips({ "tip.only" }, 1, 8.0); One.Tick(100.0);
	HTS_CHECK_EQ(One.CurrentTip(), std::string("tip.only"));
}
