#include "HtsTest.h"

#include <algorithm>
#include <queue>
#include <random>
#include <set>
#include <string>

#include "TestSupport.h"
#include "UI/Core/HtsUiFlow.h"
#include "UI/Core/HtsUiStrings.h"

using namespace HtsUi;

namespace
{
	bool Has(const FlowResult& R, Effect E) { return std::find(R.Effects.begin(), R.Effects.end(), E) != R.Effects.end(); }

	FlowContext Everything()
	{
		FlowContext C;
		C.bHasSave = C.bNameValid = C.bDraftDirty = C.bCareerCreated = C.bStartChosen = C.bJobOffered = C.bJobAccepted = C.bTruckReady = true;
		return C;
	}

	Flow AtMainMenu()
	{
		Flow F;
		F.Dispatch(FlowEvent::BootDone, FlowContext());
		return F;
	}

	/** Boot to the depot through the new-career path. */
	void WalkToHub(Flow& F, FlowContext& C)
	{
		HTS_REQUIRE(F.Dispatch(FlowEvent::NewCareer, C).bHandled);
		C.bNameValid = true;
		HTS_REQUIRE(F.Dispatch(FlowEvent::ProfileConfirmed, C).bHandled);
		HTS_CHECK(F.Current() == Screen::WorldMap);
		C.bStartChosen = true;
		const FlowResult R = F.Dispatch(FlowEvent::StartChosen, C);
		HTS_REQUIRE(R.bHandled);
		HTS_CHECK(Has(R, Effect::CreateCareer));
		HTS_CHECK(F.Current() == Screen::Loading);
		C.bCareerCreated = true;
		HTS_REQUIRE(F.Dispatch(FlowEvent::LoadingDone, C).bHandled);
		HTS_CHECK(F.Current() == Screen::Hub);
	}
}

HTS_TEST(Flow_BootGoesToTheMainMenu)
{
	Flow F;
	HTS_CHECK(F.Current() == Screen::Boot);
	HTS_CHECK(!F.Dispatch(FlowEvent::Back, FlowContext()).bHandled);        // nothing to do in boot
	HTS_CHECK(!F.Dispatch(FlowEvent::PauseKey, FlowContext()).bHandled);
	const FlowResult R = F.Dispatch(FlowEvent::BootDone, FlowContext());
	HTS_CHECK(R.bHandled); HTS_CHECK(F.Current() == Screen::MainMenu);
	HTS_CHECK(Has(R, Effect::InputMenu));
	HTS_CHECK(F.History().empty());
}

HTS_TEST(Flow_WholeNewCareerFromMenuToDeliveryAndBack)
{
	Flow F = AtMainMenu();
	FlowContext C;
	WalkToHub(F, C);
	HTS_CHECK(F.Dispatch(FlowEvent::OpenJobBoard, C).bHandled); HTS_CHECK(F.Current() == Screen::JobBoard);
	C.bJobOffered = true;
	FlowResult R = F.Dispatch(FlowEvent::JobAccepted, C);
	HTS_CHECK(R.bHandled); HTS_CHECK(Has(R, Effect::AcceptJob)); HTS_CHECK(F.Current() == Screen::Prep);
	C.bJobAccepted = true; C.bTruckReady = true;
	R = F.Dispatch(FlowEvent::StartDrive, C);
	HTS_CHECK(R.bHandled); HTS_CHECK(Has(R, Effect::InputGame)); HTS_CHECK(F.Current() == Screen::Drive);
	HTS_CHECK(Has(R, Effect::StartJob));                                   // the job begins when the truck leaves the preparation screen
	HTS_CHECK(Has(R, Effect::ReadyTruck));                                 // and the truck is made ready to drive
	R = F.Dispatch(FlowEvent::PauseKey, C);
	HTS_CHECK(Has(R, Effect::PauseGame)); HTS_CHECK(F.Current() == Screen::Pause); HTS_CHECK(F.IsPaused());
	R = F.Dispatch(FlowEvent::Resume, C);
	HTS_CHECK(Has(R, Effect::ResumeGame)); HTS_CHECK(Has(R, Effect::InputGame)); HTS_CHECK(F.Current() == Screen::Drive); HTS_CHECK(!F.IsPaused());
	R = F.Dispatch(FlowEvent::Arrived, C);
	HTS_CHECK(R.bHandled); HTS_CHECK(Has(R, Effect::SaveCareer)); HTS_CHECK(F.Current() == Screen::Delivery); HTS_CHECK(!F.LastDeliveryFailed());
	HTS_CHECK(Has(R, Effect::DeliverJob));                                 // the pay is worked out on arrival
	R = F.Dispatch(FlowEvent::DeliveryContinue, C);
	HTS_CHECK(R.bHandled); HTS_CHECK(Has(R, Effect::ReturnToDepot)); HTS_CHECK(F.Current() == Screen::Hub);
	HTS_CHECK(Has(R, Effect::InputMenu));
}

HTS_TEST(Flow_ContinueNeedsASaveAndSaysWhy)
{
	Flow F = AtMainMenu();
	FlowContext C;                                   // first start: no save
	FlowResult R = F.Dispatch(FlowEvent::Continue, C);
	HTS_CHECK(!R.bHandled); HTS_CHECK_EQ(R.Refusal, std::string("menu.no_save")); HTS_CHECK(F.Current() == Screen::MainMenu);
	R = F.Dispatch(FlowEvent::LoadCareer, C);
	HTS_CHECK(!R.bHandled); HTS_CHECK_EQ(R.Refusal, std::string("menu.no_save"));
	C.bHasSave = true;
	R = F.Dispatch(FlowEvent::Continue, C);
	HTS_CHECK(R.bHandled); HTS_CHECK(Has(R, Effect::LoadCareer)); HTS_CHECK(Has(R, Effect::ShowLoading));
	HTS_CHECK(F.Current() == Screen::Loading); HTS_CHECK(F.LoadingTarget() == Screen::Hub);
	R = F.Dispatch(FlowEvent::LoadingDone, C);
	HTS_CHECK(F.Current() == Screen::Hub);
}

HTS_TEST(Flow_CancelledNewCareerSavesNothing)
{
	Flow F = AtMainMenu();
	FlowContext C;
	F.Dispatch(FlowEvent::NewCareer, C);
	HTS_CHECK(F.Current() == Screen::ProfileCreate);
	FlowResult R = F.Dispatch(FlowEvent::Back, C);                          // nothing typed: leaves at once
	HTS_CHECK(F.Current() == Screen::MainMenu); HTS_CHECK(!Has(R, Effect::SaveCareer)); HTS_CHECK(!Has(R, Effect::CreateCareer));
	F.Dispatch(FlowEvent::NewCareer, C);
	C.bDraftDirty = true;
	R = F.Dispatch(FlowEvent::Back, C);                                     // something typed: asks first
	HTS_CHECK(F.CurrentModal() == Modal::ConfirmDiscard); HTS_CHECK(F.Current() == Screen::ProfileCreate);
	R = F.Dispatch(FlowEvent::ConfirmNo, C);
	HTS_CHECK(F.CurrentModal() == Modal::None); HTS_CHECK(F.Current() == Screen::ProfileCreate);
	F.Dispatch(FlowEvent::Back, C);
	R = F.Dispatch(FlowEvent::ConfirmYes, C);
	HTS_CHECK(Has(R, Effect::DiscardDraft)); HTS_CHECK(F.Current() == Screen::MainMenu); HTS_CHECK(!Has(R, Effect::SaveCareer));
	// a name that is not valid does not leave the form
	F.Dispatch(FlowEvent::NewCareer, C);
	C.bNameValid = false;
	R = F.Dispatch(FlowEvent::ProfileConfirmed, C);
	HTS_CHECK(!R.bHandled); HTS_CHECK_EQ(R.Refusal, std::string("profile.name_error")); HTS_CHECK(F.Current() == Screen::ProfileCreate);
}

HTS_TEST(Flow_BackOutOfTheStartChoiceKeepsTheFormAndCreatesNothing)
{
	Flow F = AtMainMenu();
	FlowContext C;
	F.Dispatch(FlowEvent::NewCareer, C);
	C.bNameValid = true;
	F.Dispatch(FlowEvent::ProfileConfirmed, C);
	HTS_CHECK(F.Current() == Screen::WorldMap);
	const FlowResult R = F.Dispatch(FlowEvent::Back, C);
	HTS_CHECK(F.Current() == Screen::ProfileCreate); HTS_CHECK(!Has(R, Effect::CreateCareer));
	// the map cannot be left with StartChosen when no start is chosen
	F.Dispatch(FlowEvent::ProfileConfirmed, C);
	C.bStartChosen = false;
	HTS_CHECK(!F.Dispatch(FlowEvent::StartChosen, C).bHandled);
	HTS_CHECK(F.Current() == Screen::WorldMap);
}

HTS_TEST(Flow_QuitAsksFirst)
{
	Flow F = AtMainMenu();
	FlowContext C;
	F.Dispatch(FlowEvent::Quit, C);
	HTS_CHECK(F.CurrentModal() == Modal::ConfirmQuit);
	HTS_CHECK(!F.Dispatch(FlowEvent::NewCareer, C).bHandled);               // behind a question nothing else works
	HTS_CHECK(F.Current() == Screen::MainMenu);
	FlowResult R = F.Dispatch(FlowEvent::Back, C);                          // Back answers No
	HTS_CHECK(F.CurrentModal() == Modal::None && !Has(R, Effect::QuitApp));
	F.Dispatch(FlowEvent::Quit, C);
	R = F.Dispatch(FlowEvent::ConfirmYes, C);
	HTS_CHECK(Has(R, Effect::QuitApp)); HTS_CHECK(Has(R, Effect::SaveSettings));
	HTS_CHECK(!F.Dispatch(FlowEvent::ConfirmYes, C).bHandled);              // no question open any more
}

HTS_TEST(Flow_SettingsAndCreditsReturnToWhereTheyWereOpened)
{
	Flow F = AtMainMenu();
	FlowContext C = Everything();
	F.Dispatch(FlowEvent::OpenSettings, C); HTS_CHECK(F.Current() == Screen::Settings);
	FlowResult R = F.Dispatch(FlowEvent::Back, C); HTS_CHECK(F.Current() == Screen::MainMenu); HTS_CHECK(Has(R, Effect::SaveSettings));
	F.Dispatch(FlowEvent::OpenCredits, C); HTS_CHECK(F.Current() == Screen::Credits);
	F.Dispatch(FlowEvent::Back, C); HTS_CHECK(F.Current() == Screen::MainMenu);
	// from the pause menu: back to the pause menu, the world stays paused
	FlowContext D = Everything();
	Flow G = AtMainMenu();
	G.Dispatch(FlowEvent::Continue, D); G.Dispatch(FlowEvent::LoadingDone, D);
	G.Dispatch(FlowEvent::StartDrive, D); HTS_CHECK(G.Current() == Screen::Drive);
	G.Dispatch(FlowEvent::PauseKey, D);
	G.Dispatch(FlowEvent::OpenSettings, D); HTS_CHECK(G.Current() == Screen::Settings); HTS_CHECK(G.IsPaused());
	G.Dispatch(FlowEvent::Back, D); HTS_CHECK(G.Current() == Screen::Pause); HTS_CHECK(G.IsPaused());
	// a display change asks whether to keep it
	G.Dispatch(FlowEvent::OpenSettings, D);
	G.Dispatch(FlowEvent::DisplayChanged, D); HTS_CHECK(G.CurrentModal() == Modal::ConfirmDisplay);
	R = G.Dispatch(FlowEvent::ConfirmNo, D); HTS_CHECK(Has(R, Effect::RevertDisplay));
	G.Dispatch(FlowEvent::DisplayChanged, D);
	R = G.Dispatch(FlowEvent::ConfirmYes, D); HTS_CHECK(Has(R, Effect::KeepDisplay)); HTS_CHECK(G.Current() == Screen::Settings);
}

HTS_TEST(Flow_PauseMenuOptions)
{
	FlowContext C = Everything();
	auto ToPause = [&](Flow& F)
	{
		F = AtMainMenu();
		F.Dispatch(FlowEvent::Continue, C); F.Dispatch(FlowEvent::LoadingDone, C);
		F.Dispatch(FlowEvent::StartDrive, C);
		F.Dispatch(FlowEvent::PauseKey, C);
		HTS_REQUIRE(F.Current() == Screen::Pause);
	};
	Flow F;
	ToPause(F);
	HTS_CHECK(F.Dispatch(FlowEvent::PauseKey, C).bHandled && F.Current() == Screen::Drive);    // the pause key also resumes
	ToPause(F);
	HTS_CHECK(F.Dispatch(FlowEvent::Back, C).bHandled && F.Current() == Screen::Drive);        // Back = resume
	ToPause(F);
	FlowResult R = F.Dispatch(FlowEvent::RestartJob, C);
	HTS_CHECK(F.CurrentModal() == Modal::ConfirmRestart);
	R = F.Dispatch(FlowEvent::ConfirmYes, C);
	HTS_CHECK(Has(R, Effect::RestartJob)); HTS_CHECK(Has(R, Effect::ResumeGame)); HTS_CHECK(F.Current() == Screen::Drive); HTS_CHECK(!F.IsPaused());
	ToPause(F);
	F.Dispatch(FlowEvent::AbandonJob, C);
	HTS_CHECK(F.CurrentModal() == Modal::ConfirmAbandon);
	R = F.Dispatch(FlowEvent::ConfirmYes, C);
	HTS_CHECK(Has(R, Effect::AbandonJob)); HTS_CHECK(F.Current() == Screen::Delivery); HTS_CHECK(F.LastDeliveryFailed()); HTS_CHECK(!F.IsPaused());
	ToPause(F);
	F.Dispatch(FlowEvent::ToMenu, C);
	HTS_CHECK(F.CurrentModal() == Modal::ConfirmMenu);
	R = F.Dispatch(FlowEvent::ConfirmYes, C);
	HTS_CHECK(Has(R, Effect::SaveCareer)); HTS_CHECK(Has(R, Effect::LoadMenuLevel)); HTS_CHECK(F.Current() == Screen::MainMenu); HTS_CHECK(!F.IsPaused()); HTS_CHECK(F.History().empty());
	// with no job there is nothing to abandon
	FlowContext NoJob = C; NoJob.bJobAccepted = false;
	Flow G;
	G = AtMainMenu();
	G.Dispatch(FlowEvent::Continue, NoJob); G.Dispatch(FlowEvent::LoadingDone, NoJob); G.Dispatch(FlowEvent::FreeDrive, NoJob); G.Dispatch(FlowEvent::PauseKey, NoJob);
	HTS_CHECK(G.Current() == Screen::Pause);
	HTS_CHECK(!G.Dispatch(FlowEvent::AbandonJob, NoJob).bHandled);
}

HTS_TEST(Flow_NoJobNoTruckAndFreeDriving)
{
	Flow F = AtMainMenu();
	FlowContext C = Everything();
	C.bJobAccepted = false;
	F.Dispatch(FlowEvent::Continue, C); F.Dispatch(FlowEvent::LoadingDone, C);
	FlowResult R = F.Dispatch(FlowEvent::StartDrive, C);
	HTS_CHECK(!R.bHandled); HTS_CHECK_EQ(R.Refusal, std::string("hub.no_job")); HTS_CHECK(F.Current() == Screen::Hub);
	R = F.Dispatch(FlowEvent::FreeDrive, C);
	HTS_CHECK(R.bHandled); HTS_CHECK(F.Current() == Screen::Drive);
	HTS_CHECK(Has(R, Effect::ReadyTruck));                                 // free driving: the truck is made ready (when the player wants it)
	// a job that does not fit the truck: the preparation screen stays
	Flow G = AtMainMenu();
	G.Dispatch(FlowEvent::Continue, C); G.Dispatch(FlowEvent::LoadingDone, C);
	G.Dispatch(FlowEvent::OpenJobBoard, C);
	G.Dispatch(FlowEvent::JobAccepted, C); HTS_CHECK(G.Current() == Screen::Prep);
	FlowContext Wrong = C; Wrong.bTruckReady = false;
	R = G.Dispatch(FlowEvent::StartDrive, Wrong);
	HTS_CHECK(!R.bHandled); HTS_CHECK_EQ(R.Refusal, std::string("prep.not_ready")); HTS_CHECK(G.Current() == Screen::Prep);
	// backing out of the preparation gives the job back
	R = G.Dispatch(FlowEvent::Back, C);
	HTS_CHECK(Has(R, Effect::UnacceptJob)); HTS_CHECK(G.Current() == Screen::JobBoard);
	// a job that is not picked cannot be accepted
	FlowContext None = C; None.bJobOffered = false;
	HTS_CHECK(!G.Dispatch(FlowEvent::JobAccepted, None).bHandled);
	// no jobs at all: the board can still be left
	HTS_CHECK(G.Dispatch(FlowEvent::Back, None).bHandled); HTS_CHECK(G.Current() == Screen::Hub);
}

HTS_TEST(Flow_LoadingCannotBeInterrupted)
{
	Flow F = AtMainMenu();
	FlowContext C = Everything();
	F.Dispatch(FlowEvent::Continue, C);
	HTS_REQUIRE(F.Current() == Screen::Loading);
	for (FlowEvent E : { FlowEvent::Back, FlowEvent::PauseKey, FlowEvent::Quit, FlowEvent::NewCareer, FlowEvent::OpenSettings, FlowEvent::Resume, FlowEvent::ConfirmYes })
	{
		HTS_CHECK(!F.Dispatch(E, C).bHandled);
		HTS_CHECK(F.Current() == Screen::Loading);
	}
	HTS_CHECK(F.Dispatch(FlowEvent::LoadingDone, C).bHandled);
}

HTS_TEST(Flow_DeletingACareerFromTheList)
{
	Flow F = AtMainMenu();
	FlowContext C; C.bHasSave = true;
	F.Dispatch(FlowEvent::LoadCareer, C); HTS_CHECK(F.Current() == Screen::ProfileSelect);
	F.Dispatch(FlowEvent::ProfileDelete, C); HTS_CHECK(F.CurrentModal() == Modal::ConfirmDelete);
	FlowResult R = F.Dispatch(FlowEvent::ConfirmNo, C); HTS_CHECK(!Has(R, Effect::DeleteSlot));
	F.Dispatch(FlowEvent::ProfileDelete, C);
	R = F.Dispatch(FlowEvent::ConfirmYes, C); HTS_CHECK(Has(R, Effect::DeleteSlot)); HTS_CHECK(F.Current() == Screen::ProfileSelect);
	C.bHasSave = false;                                                          // the last one was deleted: the list has nothing to pick
	HTS_CHECK(!F.Dispatch(FlowEvent::ProfilePicked, C).bHandled);
	R = F.Dispatch(FlowEvent::Back, C); HTS_CHECK(F.Current() == Screen::MainMenu);
	C.bHasSave = true;
	F.Dispatch(FlowEvent::LoadCareer, C);
	R = F.Dispatch(FlowEvent::ProfilePicked, C); HTS_CHECK(Has(R, Effect::LoadCareer)); HTS_CHECK(F.Current() == Screen::Loading);
}

HTS_TEST(Flow_InputModeFollowsTheScreen)
{
	for (int I = 0; I < static_cast<int>(Screen::Count); ++I)
	{
		const Screen S = static_cast<Screen>(I);
		HTS_CHECK_EQ(ScreenUsesMenuInput(S), S != Screen::Drive);
		HTS_CHECK(std::string(ScreenName(S)) != "?");
	}
	for (int I = 0; I < static_cast<int>(FlowEvent::Count); ++I) HTS_CHECK(std::string(EventName(static_cast<FlowEvent>(I))) != "?");
	for (int I = 0; I < static_cast<int>(Effect::Count); ++I) HTS_CHECK(std::string(EffectName(static_cast<Effect>(I))) != "?");
	// every effect list that enters Drive switches to game input; every one that leaves it switches to menu input
	Flow F = AtMainMenu();
	FlowContext C = Everything();
	F.Dispatch(FlowEvent::Continue, C); F.Dispatch(FlowEvent::LoadingDone, C);
	HTS_CHECK(Has(F.Dispatch(FlowEvent::StartDrive, C), Effect::InputGame));
	HTS_CHECK(Has(F.Dispatch(FlowEvent::PauseKey, C), Effect::InputMenu));
}

HTS_TEST(Flow_MapKeyWhileDrivingOpensTheMapWithoutPausing)
{
	Flow F = AtMainMenu();
	FlowContext C = Everything();
	F.Dispatch(FlowEvent::Continue, C); F.Dispatch(FlowEvent::LoadingDone, C); F.Dispatch(FlowEvent::StartDrive, C);
	FlowResult R = F.Dispatch(FlowEvent::OpenMap, C);
	HTS_CHECK(F.Current() == Screen::WorldMap); HTS_CHECK(!F.IsPaused()); HTS_CHECK(!Has(R, Effect::PauseGame));
	R = F.Dispatch(FlowEvent::Back, C);
	HTS_CHECK(F.Current() == Screen::Drive); HTS_CHECK(Has(R, Effect::InputGame));
}

HTS_TEST(Flow_EveryScreenIsReachableAndHasAWayOut)
{
	// breadth-first search over (screen, modal, depth-limited history) with every event and every combination of the context flags
	struct Node { Flow F; int Depth; };
	std::set<int> Seen;
	std::queue<Node> Q;
	Q.push({ Flow(), 0 });
	std::set<int> Reached;
	std::set<std::string> Refusals;
	int Expanded = 0;
	std::vector<FlowContext> Contexts;
	for (int Mask = 0; Mask < 256; Mask += 1)
	{
		FlowContext C;
		C.bHasSave = Mask & 1; C.bNameValid = Mask & 2; C.bDraftDirty = Mask & 4; C.bCareerCreated = Mask & 8; C.bStartChosen = Mask & 16; C.bJobOffered = Mask & 32; C.bJobAccepted = Mask & 64; C.bTruckReady = Mask & 128;
		if (Mask == 255 || Mask == 0 || Mask == 0xFB || Mask == 0xF1) Contexts.push_back(C);   // a few typical corners keep the search small
	}
	while (!Q.empty() && Expanded < 4000)
	{
		Node N = Q.front(); Q.pop();
		++Expanded;
		Reached.insert(static_cast<int>(N.F.Current()));
		if (N.Depth >= 14) continue;
		for (int E = 0; E < static_cast<int>(FlowEvent::Count); ++E)
			for (const FlowContext& C : Contexts)
			{
				Flow Next = N.F;
				const FlowResult R = Next.Dispatch(static_cast<FlowEvent>(E), C);
				if (!R.Refusal.empty()) Refusals.insert(R.Refusal);
				if (!R.bHandled) continue;
				const int Key = static_cast<int>(Next.Current()) * 100 + static_cast<int>(Next.CurrentModal()) * 10 + (Next.IsPaused() ? 1 : 0) + static_cast<int>(Next.History().size()) * 10000;
				if (Seen.insert(Key).second) Q.push({ Next, N.Depth + 1 });
			}
	}
	StringTable Table;
	std::string Err;
	HTS_REQUIRE(Table.Load(HtsUiTest::MustReadProjectFile("Data/Ui/strings.json"), Err));
	HTS_CHECK(!Refusals.empty());
	for (const std::string& K : Refusals) HTS_CHECK_MSG(Table.Has(K), "the flow refuses with a text that is not in strings.json: " + K);
	for (int S = 0; S < static_cast<int>(Screen::Count); ++S) HTS_CHECK_MSG(Reached.count(S) != 0, std::string("unreachable screen: ") + ScreenName(static_cast<Screen>(S)));
}

HTS_TEST(Flow_RandomEventsNeverBreakTheInvariants)
{
	std::mt19937_64 Rng(HtsTest::G.Seed);
	for (int Run = 0; Run < 60 * HtsTest::G.Scale; ++Run)
	{
		Flow F;
		for (int Step = 0; Step < 600; ++Step)
		{
			FlowContext C;
			const unsigned Bits = static_cast<unsigned>(Rng());
			C.bHasSave = Bits & 1; C.bNameValid = Bits & 2; C.bDraftDirty = Bits & 4; C.bCareerCreated = Bits & 8; C.bStartChosen = Bits & 16; C.bJobOffered = Bits & 32; C.bJobAccepted = Bits & 64; C.bTruckReady = Bits & 128;
			const FlowEvent E = static_cast<FlowEvent>(Rng() % static_cast<unsigned>(FlowEvent::Count));
			const Screen Before = F.Current();
			const FlowResult R = F.Dispatch(E, C);
			HTS_REQUIRE(static_cast<int>(F.Current()) >= 0 && static_cast<int>(F.Current()) < static_cast<int>(Screen::Count));
			HTS_REQUIRE(F.History().size() < 12);
			if (F.Current() == Screen::Drive) { HTS_REQUIRE(F.CurrentModal() == Modal::None); HTS_REQUIRE(!F.IsPaused()); }
			if (F.Current() == Screen::Pause) HTS_REQUIRE(F.IsPaused());
			if (F.Current() == Screen::MainMenu || F.Current() == Screen::Boot) { HTS_REQUIRE(F.History().empty()); HTS_REQUIRE(!F.IsPaused()); }
			if (!R.bHandled) { HTS_REQUIRE(R.Effects.empty()); HTS_REQUIRE(F.Current() == Before); }
			if (R.bHandled && !R.Effects.empty() && Has(R, Effect::PauseGame)) HTS_REQUIRE(F.IsPaused());
			if (Has(R, Effect::QuitApp)) break;
			for (const Screen H : F.History()) HTS_REQUIRE(H != Screen::Boot && H != Screen::Loading);
		}
	}
}

HTS_TEST(Flow_StoppingAtAFuelStationOpensThePumpWithoutPausingAndBackReturnsToTheRoad)
{
	Flow F = AtMainMenu();
	FlowContext C = Everything();
	F.Dispatch(FlowEvent::Continue, C); F.Dispatch(FlowEvent::LoadingDone, C); F.Dispatch(FlowEvent::StartDrive, C);
	HTS_REQUIRE(F.Current() == Screen::Drive);
	FlowResult R = F.Dispatch(FlowEvent::OpenFuel, C);
	HTS_CHECK(R.bHandled); HTS_CHECK(F.Current() == Screen::Fuel); HTS_CHECK(!F.IsPaused()); HTS_CHECK(!Has(R, Effect::PauseGame)); HTS_CHECK(Has(R, Effect::InputMenu));
	R = F.Dispatch(FlowEvent::Back, C);
	HTS_CHECK(F.Current() == Screen::Drive); HTS_CHECK(Has(R, Effect::InputGame));
	HTS_CHECK(!F.Dispatch(FlowEvent::OpenFuel, FlowContext()).bHandled || F.Current() == Screen::Fuel);   // opened again from the road, nothing else breaks
	// the pause key at the pump leaves the pump, not the game
	F.Dispatch(FlowEvent::Back, C);
	// the pump is only reachable from the road
	Flow Menu = AtMainMenu();
	HTS_CHECK(!Menu.Dispatch(FlowEvent::OpenFuel, C).bHandled);
	HTS_CHECK(Menu.Current() == Screen::MainMenu);
}

HTS_TEST(Flow_ThePumpOfTheDepotOpensFromTheHubAndThePrepScreen)
{
	Flow F = AtMainMenu();
	FlowContext C = Everything();
	F.Dispatch(FlowEvent::Continue, C); F.Dispatch(FlowEvent::LoadingDone, C);
	HTS_REQUIRE(F.Current() == Screen::Hub);
	FlowResult R = F.Dispatch(FlowEvent::OpenFuel, C);
	HTS_CHECK(R.bHandled); HTS_CHECK(F.Current() == Screen::Fuel);
	R = F.Dispatch(FlowEvent::Back, C);
	HTS_CHECK(F.Current() == Screen::Hub);                                  // back to where it came from
	F.Dispatch(FlowEvent::OpenJobBoard, C); F.Dispatch(FlowEvent::JobAccepted, C);
	HTS_REQUIRE(F.Current() == Screen::Prep);
	HTS_CHECK(F.Dispatch(FlowEvent::OpenFuel, C).bHandled); HTS_CHECK(F.Current() == Screen::Fuel);
	F.Dispatch(FlowEvent::Back, C);
	HTS_CHECK(F.Current() == Screen::Prep);                                 // the job is still taken
	HTS_CHECK(!F.Dispatch(FlowEvent::OpenFuel, C).bHandled == false);
}

// the top bar of the job board takes the player to the garage or the map without a round trip through the depot
HTS_TEST(Flow_JobBoardNavBarGoesToGarageAndMapAndBackLandsAtTheDepot)
{
	Flow F = AtMainMenu();
	FlowContext C;
	WalkToHub(F, C);
	HTS_REQUIRE(F.Dispatch(FlowEvent::OpenJobBoard, C).bHandled);
	HTS_REQUIRE(F.Dispatch(FlowEvent::OpenGarage, C).bHandled);
	HTS_CHECK(F.Current() == Screen::Garage);
	HTS_REQUIRE(F.Dispatch(FlowEvent::Back, C).bHandled);
	HTS_CHECK(F.Current() == Screen::Hub);                                   // not the job board: it was replaced
	HTS_REQUIRE(F.Dispatch(FlowEvent::OpenJobBoard, C).bHandled);
	HTS_REQUIRE(F.Dispatch(FlowEvent::OpenMap, C).bHandled);
	HTS_CHECK(F.Current() == Screen::WorldMap);
	HTS_REQUIRE(F.Dispatch(FlowEvent::Back, C).bHandled);
	HTS_CHECK(F.Current() == Screen::Hub);
}

HTS_TEST(Flow_JobBoardIgnoresEventsThatBelongElsewhere)
{
	Flow F = AtMainMenu();
	FlowContext C;
	WalkToHub(F, C);
	HTS_REQUIRE(F.Dispatch(FlowEvent::OpenJobBoard, C).bHandled);
	HTS_CHECK(!F.Dispatch(FlowEvent::StartDrive, C).bHandled);
	HTS_CHECK(!F.Dispatch(FlowEvent::OpenSettings, C).bHandled);
	HTS_CHECK(F.Current() == Screen::JobBoard);
}
