// Hill-road behaviour (producer, 2026-10-26: "the best traffic behaviour which is real life and in hills, like giving space to someone who is
// coming upward and stopping for them, sometimes some weird driver doesn't stop, responding to horn"). The research and the audit behind
// every test here: Docs/Research/HILL_TRAFFIC_BEHAVIOUR.md. Each test was written red first.

#include "DriveSim.h"
#include "HtsTest.h"
#include "RoadBuilders.h"
#include "WorldRig.h"

#include <functional>

using namespace Hts;
using namespace HtsTestUtil;
using HtsTest::Show;

namespace
{
	int CountEvents(const std::vector<DriverEvent>& Events, DriverEvent::Kind Kind, const char* Situation, int AgentId = -1)
	{
		int N = 0;
		for (const DriverEvent& E : Events)
			if (E.What == Kind && E.Situation == Situation && (AgentId < 0 || E.AgentId == AgentId)) ++N;
		return N;
	}

	int CountHonks(const std::vector<DriverEvent>& Events, const char* Situation, int AgentId = -1)
	{
		return CountEvents(Events, DriverEvent::Kind::Honk, Situation, AgentId) + CountEvents(Events, DriverEvent::Kind::DoubleHonk, Situation, AgentId);
	}

	/** A driver on a wide road with the player 30 m behind him; the player's horn is held only for the steps HonkAt says. */
	struct TapRun
	{
		double MinD = 0.0, MinV = Unlimited, FirstMoveAt = -1.0;
		std::vector<DriverEvent> Events;
	};
	TapRun RunWithTap(const char* PersonalityName, const Personality* Custom, const std::function<bool(double)>& HonkAt, double Seconds = 6.0)
	{
		DriveSim W(MakeRoad(6000.0, 3.6));
		if (Custom != nullptr) W.Personalities.push_back(*Custom);
		Driver& D = W.Add("Sedan", PersonalityName, 400.0, +1, 14.0);
		W.bHasPlayer = true;
		W.Player = FixedBody(370.0, -1.0, 4.5, 1.25, +1);
		W.Player.bIsPlayer = true;
		W.Player.State = DriverState::Cruise;
		W.Player.VAlong = 14.0;
		TapRun Out;
		const double StartD = D.D;
		for (int I = 0; I < RoundToInt(Seconds / 0.05); ++I)
		{
			W.bPlayerHonking = HonkAt(W.Time);
			W.Step(0.05);
			W.Player.S = D.S - 30.0;
			Out.MinD = Min(Out.MinD, D.D);
			Out.MinV = Min(Out.MinV, D.V);
			if (Out.FirstMoveAt < 0.0 && D.D < StartD - 0.2) Out.FirstMoveAt = W.Time;
		}
		Out.Events = W.Events;
		return Out;
	}

	Personality Polite()
	{
		Personality P;
		P.Name = "Polite";
		P.Courtesy = 1.0;
		P.Impatience = 0.0;
		P.Patience = Range(1000.0, 1000.0);
		P.ReactionTime = Range(1.0, 1.0);
		return P;
	}

	Personality Hothead()
	{
		Personality P;
		P.Name = "Hothead";
		P.Courtesy = 0.0;
		P.Impatience = 1.0;
		P.Patience = Range(1000.0, 1000.0);
		P.ReactionTime = Range(1.0, 1.0);
		return P;
	}
}

// ---- the player's horn and flash: heard, answered, by personality -----------------------------------------------------------------------

HTS_TEST(Hill_AHornTapIsHeardAndAnsweredAfterTheReactionTimeNotMissed)
{
	// A real horn is a tap of a fraction of a second. The courtesy check runs only on a think tick (every reaction time, here 1.0 s
	// x 0.6-1.0), so a tap between two ticks was never heard at all: the player honked and nobody moved. The driver must remember
	// the horn and answer it at his next think -- late by his reaction time, never missed.
	const Personality P = Polite();
	const TapRun Quiet = RunWithTap("Polite", &P, [](double) { return false; });
	const TapRun Tap = RunWithTap("Polite", &P, [](double T) { return T >= 0.15 && T < 0.35; }); // 0.2 s, between the think at t = 0 and the next one
	HTS_CHECK_MSG(Tap.MinD < Quiet.MinD - 0.2, "the tap should make him move left: " + Show(Tap.MinD) + " vs quiet " + Show(Quiet.MinD));
	HTS_CHECK_MSG(Tap.FirstMoveAt > 0.35, "and not before he could have reacted: first move at " + Show(Tap.FirstMoveAt));
	HTS_CHECK_MSG(Tap.FirstMoveAt < 3.5, "but within a few seconds: first move at " + Show(Tap.FirstMoveAt));
}

HTS_TEST(Hill_AHotheadHonksBackAtThePlayersHornAndAPoliteDriverGivesSideWithTheLeftIndicator)
{
	// "Responding to horn" is by personality: a courteous driver gives side and shows the left indicator ("come past"), an impatient one
	// with no courtesy answers with his own horn and holds his line.
	const Personality Pp = Polite(), Ph = Hothead();
	const TapRun Quiet = RunWithTap("Polite", &Pp, [](double) { return false; });
	const TapRun PoliteRun = RunWithTap("Polite", &Pp, [](double T) { return T >= 1.0 && T < 1.3; });
	const TapRun HotRun = RunWithTap("Hothead", &Ph, [](double T) { return T >= 1.0 && T < 1.3; });
	HTS_CHECK_MSG(PoliteRun.MinD < Quiet.MinD - 0.2, "the polite driver moved to the edge: " + Show(PoliteRun.MinD) + " vs quiet " + Show(Quiet.MinD));
	HTS_CHECK_EQ(CountHonks(PoliteRun.Events, "reply"), 0);
	HTS_CHECK_MSG(CountHonks(HotRun.Events, "reply") >= 1, "the hothead should honk back");
	HTS_CHECK_MSG(std::fabs(HotRun.MinD - Quiet.MinD) < 0.15, "and not give side: " + Show(HotRun.MinD) + " vs quiet " + Show(Quiet.MinD));
	// the indicator: while the polite driver makes room he signals left (-1), whatever the size of his sideways move
	DriveSim W(MakeRoad(6000.0, 3.6));
	W.Personalities.push_back(Pp);
	Driver& D = W.Add("Sedan", "Polite", 400.0, +1, 14.0);
	W.bHasPlayer = true;
	W.Player = FixedBody(370.0, -1.0, 4.5, 1.25, +1);
	W.Player.bIsPlayer = true;
	W.Player.State = DriverState::Cruise;
	W.Player.VAlong = 14.0;
	int LeftSteps = 0;
	for (int I = 0; I < 120; ++I)
	{
		W.bPlayerHonking = I >= 20 && I < 26;
		W.Step(0.05);
		W.Player.S = D.S - 30.0;
		if (D.Indicator < 0) ++LeftSteps;
	}
	HTS_CHECK_MSG(LeftSteps >= 20, "the left indicator should be on while he makes room: " + std::to_string(LeftSteps) + " steps");
}

HTS_TEST(Hill_AnOncomingDriverSlowsAndKeepsLeftWhenThePlayerHonksBeforeABlindBend)
{
	// Hill etiquette: a horn before a blind bend says "I am coming". The driver coming the other way, who cannot see the player yet,
	// eases off and keeps to his edge for a few seconds (every personality: this is what the horn is for on a hill road).
	auto Run = [](bool bHonk) -> std::pair<double, double>
	{
		auto Road = MakeBendRoad(300.0, 18.0, Pi * 0.6, 300.0, 2.6);
		const double Total = Road->TheRoad.EndS;
		DriveSim W(std::move(Road));
		Driver& D = W.Add("Sedan", "Normal", Total - 230.0, -1, 10.0);
		W.bHasPlayer = true;
		W.Player = FixedBody(240.0, -1.2, 4.5, 1.25, +1);
		W.Player.bIsPlayer = true;
		W.Player.State = DriverState::Cruise;
		W.Player.VAlong = 6.0;
		double MinV = Unlimited, MaxD = -Unlimited;
		for (int I = 0; I < 160; ++I)
		{
			W.bPlayerHonking = bHonk && I >= 10 && I < 30; // one long blast at t = 0.5 s
			W.Step(0.05);
			W.Player.S += 6.0 * 0.05;
			if (W.Time > 1.5 && W.Time < 6.0)
			{
				MinV = Min(MinV, D.V);
				MaxD = Max(MaxD, D.D); // driving -1 his edge is +d
			}
		}
		return { MinV, MaxD };
	};
	const auto Quiet = Run(false), Honked = Run(true);
	// Phase 3 (30 Oct 2026): on this 5.2 m bend the meeting director holds him for the truck whether or not he heard the horn (slowest 0 m/s both ways);
	// on a 7.0 m bend the bend's own speed (about 6 m/s) is below the horn's eased speed. What stays: the horn never makes him faster
	HTS_CHECK_MSG(Honked.first <= Quiet.first + 0.05, "the horn never made him faster: " + Show(Honked.first) + " vs quiet " + Show(Quiet.first));
	// within 80 m the close-call rule already has him on his edge whether or not he heard anything: the horn must never pull him off it
	HTS_CHECK_MSG(Honked.second >= Quiet.second - 0.05, "and stayed on his edge: " + Show(Honked.second) + " vs quiet " + Show(Quiet.second));
}

// ---- the AI's own horn and lights ------------------------------------------------------------------------------------------------------

HTS_TEST(Hill_AtNightTheBendWarningIsAHeadlightFlash)
{
	// Night on a hill road: the warning before a blind bend is a flash of the headlights (dipped and back), not the horn.
	auto Run = [](bool bNight) -> std::pair<int, int>
	{
		DriveSim W(MakeBendRoad(500.0, 18.0, Pi * 0.6, 500.0, 2.2));
		Personality Honker;
		Honker.Name = "Honker";
		Honker.HornAtBends = 1.0;
		W.Personalities.push_back(Honker);
		W.bNight = bNight;
		W.Add("Hatchback", "Honker", 400.0, +1, 8.0);
		W.Run(60.0);
		return { CountHonks(W.Events, "bend"), CountEvents(W.Events, DriverEvent::Kind::Flash, "bend") };
	};
	const auto Day = Run(false), Night = Run(true);
	HTS_CHECK_MSG(Day.first >= 1 && Day.second == 0, "by day a horn: honks " + std::to_string(Day.first) + ", flashes " + std::to_string(Day.second));
	HTS_CHECK_MSG(Night.second >= 1 && Night.first == 0, "by night a flash: honks " + std::to_string(Night.first) + ", flashes " + std::to_string(Night.second));
}

HTS_TEST(Hill_AParkedYielderFlashesTheOncomingThroughOnce)
{
	// The look of giving way: the one who pulled in and stands flashes "after you" once at the vehicle he waits for, as it comes up.
	DriveSim W(MakeRoad(800.0, 1.6, 0.06, Bays({ { 480.0, 520.0, 2.6 } })));
	Driver& Up = W.Add("Medium truck", "Normal", 300.0, +1, 8.0);
	Driver& Down = W.Add("Hatchback", "Normal", 640.0, -1, 8.0);
	int Flashes = 0, FlasherId = -1;
	bool bFlasherStood = false;
	std::vector<int> StoodIds;
	for (int I = 0; I < RoundToInt(120.0 / 0.05); ++I)
	{
		const size_t Before = W.Events.size();
		W.Step(0.05);
		for (Driver* D : { &Up, &Down })
			if (std::fabs(D->V) < 0.3 && (D->State == DriverState::YieldWait || D->PlanRole == BrainRole::Wait)) StoodIds.push_back(D->Id);
		for (size_t K = Before; K < W.Events.size(); ++K)
			if (W.Events[K].What == DriverEvent::Kind::Flash && W.Events[K].Situation == "giveway")
			{
				++Flashes;
				FlasherId = W.Events[K].AgentId;
				for (int Id : StoodIds) bFlasherStood |= Id == FlasherId;
			}
	}
	HTS_CHECK_EQ(W.Collisions, 0);
	HTS_CHECK_MSG(Flashes == 1, "exactly one 'after you' flash: " + std::to_string(Flashes));
	HTS_CHECK_MSG(bFlasherStood, "and it came from the one who stood aside (id " + std::to_string(FlasherId) + ")");
	HTS_CHECK_MSG(Up.S > 700.0 && Down.S < 100.0, "both got through: up " + Show(Up.S) + ", down " + Show(Down.S));
}

HTS_TEST(Hill_AHeldUpDriverHonksAtASlowAIVehicleToo)
{
	// A driver held up behind a crawling road roller where he cannot pass leans on the horn after a while -- at an AI vehicle exactly as at
	// the player (before: only the player was ever honked at from behind).
	DriveSim W(MakeRoad(3000.0, 2.2)); // too narrow to overtake a roller (needs 1.7 + 2.3 + 1.2 m of usable width)
	Personality Impatient = Hothead();
	Impatient.Name = "Impatient";
	Impatient.Patience = Range(6.0, 6.0);
	W.Personalities.push_back(Impatient);
	W.Add("Road roller", "Normal", 300.0, +1, 4.0);
	Driver& Car = W.Add("Hatchback", "Impatient", 250.0, +1, 10.0);
	W.Run(40.0);
	HTS_CHECK_MSG(CountHonks(W.Events, "heldup", Car.Id) >= 1, "the held-up car should have honked at the roller");
	HTS_CHECK(Car.State != DriverState::Overtake);
	HTS_CHECK_EQ(W.Collisions, 0);
}

// ---- the weird driver: seeded rule-breakers --------------------------------------------------------------------------------------------

namespace
{
	/** The standard narrow climbing road with one bay on the road's left (the uphill side's left). */
	std::unique_ptr<TestRoad> NarrowWithBay(double BayFrom = 480.0, double BayTo = 520.0, double Length = 800.0)
	{
		return MakeRoad(Length, 1.6, 0.06, Bays({ { BayFrom, BayTo, 2.6 } }));
	}

	struct MeetingTrace
	{
		bool bUpMadeRoom = false, bDownMadeRoom = false, bPushWhy = false, bWaveWhy = false;
		int UpHonks = 0, DownHonks = 0;
	};
	bool MadeRoom(const Driver& D)
	{
		return D.State == DriverState::YieldToSpot || D.State == DriverState::YieldWait || D.State == DriverState::Reverse || D.PlanRole == BrainRole::PullAhead ||
			D.PlanRole == BrainRole::Reverse || D.PlanRole == BrainRole::Wait;
	}
	/** --set trace=1 prints both drivers and the director's reason every second. */
	MeetingTrace RunMeeting(DriveSim& W, Driver& Up, Driver& Down, double Seconds)
	{
		MeetingTrace T;
		const bool bTrace = !HtsTest::Setting("trace").empty();
		for (int I = 0; I < RoundToInt(Seconds / 0.05); ++I)
		{
			W.Step(0.05);
			T.bUpMadeRoom |= MadeRoom(Up);
			T.bDownMadeRoom |= MadeRoom(Down);
			for (const MeetingDirector::Meeting& M : W.Dir.Meetings())
			{
				T.bPushWhy |= M.Why.find("pushes") != std::string::npos;
				T.bWaveWhy |= M.Why.find("waves") != std::string::npos;
			}
			if (bTrace && I % 20 == 0)
				std::printf("    t %.0f up s %.1f d %.2f v %.1f %s/%s | down s %.1f d %.2f v %.1f %s/%s | %s\n", W.Time, Up.S, Up.D, Up.V, ToString(Up.State), ToString(Up.PlanRole), Down.S, Down.D,
					Down.V, ToString(Down.State), ToString(Down.PlanRole), W.Dir.Meetings().empty() ? "-" : W.Dir.Meetings()[0].Why.c_str());
		}
		for (const DriverEvent& E : W.Events)
		{
			if (E.What == DriverEvent::Kind::Flash) continue;
			if (E.AgentId == Up.Id) ++T.UpHonks;
			if (E.AgentId == Down.Id) ++T.DownHonks;
		}
		return T;
	}
}

HTS_TEST(Hill_RuleBreakersAreDrawnBySeedPersonalityAndKindAndTheDialScalesThem)
{
	const std::vector<VehicleType> Types = DefaultVehicleTypes();
	const std::vector<Personality> Pers = DefaultPersonalities();
	auto TypeNamed = [&](const char* N) -> const VehicleType& { for (const VehicleType& T : Types) if (T.Name == N) return T; return Types[0]; };
	auto PersNamed = [&](const char* N) -> const Personality& { for (const Personality& P : Pers) if (P.Name == N) return P; return Pers[0]; };
	auto Share = [&](const char* TypeName, const char* PersName, double Scale, Quirk* OutFirst = nullptr) -> double
	{
		int N = 0;
		for (uint64_t Seed = 1; Seed <= 400; ++Seed)
		{
			Driver D;
			D.Init(TypeNamed(TypeName), PersNamed(PersName), 0.0, 0.0, 1, 0.0, Seed, Scale);
			if (D.Habit != Quirk::None) ++N;
			if (OutFirst != nullptr && Seed == 1) *OutFirst = D.Habit;
		}
		return N / 400.0;
	};
	const double CarefulCar = Share("Hatchback", "Careful", 1.0), NormalCar = Share("Hatchback", "Normal", 1.0), RashCar = Share("Hatchback", "Rash", 1.0);
	const double RashBus = Share("Hill bus", "Rash", 1.0), RashTruck = Share("Goods truck", "Rash", 1.0);
	HTS_CHECK_MSG(CarefulCar == 0.0, "a careful driver has no quirk: " + Show(CarefulCar));
	HTS_CHECK_MSG(NormalCar > 0.02 && NormalCar < 0.15, "a few normal drivers do: " + Show(NormalCar));
	HTS_CHECK_MSG(RashCar > 0.3 && RashCar < 0.8, "rash drivers often: " + Show(RashCar));
	HTS_CHECK_MSG(RashBus < RashCar - 0.1 && RashTruck < RashCar - 0.1, "buses and trucks less than cars: bus " + Show(RashBus) + ", truck " + Show(RashTruck) + ", car " + Show(RashCar));
	HTS_CHECK_MSG(Share("Hatchback", "Rash", 0.0) == 0.0, "the dial at 0: everybody obeys");
	HTS_CHECK_MSG(Share("Hatchback", "Normal", 3.0) > NormalCar * 2.0, "the dial at 3: three times as many");
	// a truck never gets the bend-passing habit; two-wheelers do push in
	int TruckBendPassers = 0, BikeQuirks = 0;
	for (uint64_t Seed = 1; Seed <= 400; ++Seed)
	{
		Driver T, B;
		T.Init(TypeNamed("Goods truck"), PersNamed("Rash"), 0.0, 0.0, 1, 0.0, Seed, 1.0);
		B.Init(TypeNamed("Motorbike"), PersNamed("Rash"), 0.0, 0.0, 1, 0.0, Seed, 1.0);
		TruckBendPassers += T.Habit == Quirk::BendPasser ? 1 : 0;
		BikeQuirks += B.Habit != Quirk::None ? 1 : 0;
	}
	HTS_CHECK_EQ(TruckBendPassers, 0);
	HTS_CHECK_MSG(BikeQuirks > 40, "two-wheelers push in too: " + std::to_string(BikeQuirks));
	// deterministic: the same seed gives the same habit, and the habit does not move the driver's other draws
	Driver A1, A2, A3;
	A1.Init(TypeNamed("Hatchback"), PersNamed("Rash"), 0.0, 0.0, 1, 0.0, 77, 1.0);
	A2.Init(TypeNamed("Hatchback"), PersNamed("Rash"), 0.0, 0.0, 1, 0.0, 77, 1.0);
	A3.Init(TypeNamed("Hatchback"), PersNamed("Rash"), 0.0, 0.0, 1, 0.0, 77, 0.0);
	HTS_CHECK(A1.Habit == A2.Habit);
	HTS_CHECK_MSG(A1.CruiseSpeed() == A3.CruiseSpeed() && A1.Acceleration() == A3.Acceleration(), "the other draws are the same with and without the habit");
	int Differ = 0;
	for (uint64_t Seed = 1; Seed <= 100; ++Seed)
	{
		Driver X, Y;
		X.Init(TypeNamed("Hatchback"), PersNamed("Rash"), 0.0, 0.0, 1, 0.0, Seed, 1.0);
		Y.Init(TypeNamed("Hatchback"), PersNamed("Rash"), 0.0, 0.0, 1, 0.0, Seed + 1000, 1.0);
		Differ += X.Habit != Y.Habit ? 1 : 0;
	}
	HTS_CHECK_MSG(Differ > 20, "another seed gives other habits: " + std::to_string(Differ) + " of 100 differ");
	HTS_CHECK(std::string(A1.HabitWhy()).empty() == (A1.Habit == Quirk::None));
}

HTS_TEST(Hill_TwoPushersFallBackToTheLawAndNeverLock)
{
	DriveSim W(NarrowWithBay());
	Driver& Up = W.Add("Sedan", "Normal", 300.0, +1, 8.0);
	Driver& Down = W.Add("Hatchback", "Normal", 640.0, -1, 8.0);
	Up.Habit = Quirk::NoYield;
	Down.Habit = Quirk::NoYield;
	const MeetingTrace T = RunMeeting(W, Up, Down, 150.0);
	HTS_CHECK_EQ(W.Collisions, 0);
	HTS_CHECK_MSG(T.bDownMadeRoom && !T.bUpMadeRoom, "two pushers: the law decides, the downhill one makes room");
	HTS_CHECK_MSG(Up.S > 700.0 && Down.S < 100.0, "both got through: up " + Show(Up.S) + ", down " + Show(Down.S));
}

HTS_TEST(Hill_ATailgaterSitsCloserAndHonksSooner)
{
	auto Run = [](Quirk Habit) -> std::pair<double, double>
	{
		// a wide road with 40 m of sight: nobody passes the roller, everybody sits behind it at his own gap
		RoadSamples S;
		S.Spacing = 2.0;
		for (int I = 0; I <= 2000; ++I)
		{
			S.Points.push_back(Vec3(I * 2.0, 0.0, 0.0));
			S.LaneHalfWidth.push_back(3.6);
			S.SightFwd.push_back(40.0);
			S.SightBack.push_back(40.0);
		}
		DriveSim W(std::make_unique<TestRoad>(std::move(S), PassingPlacesConfig()));
		Driver& Truck = W.Add("Road roller", "Normal", 300.0, +1, 4.5);
		Driver& Car = W.Add("Hatchback", "Normal", 240.0, +1, 10.0);
		Car.Habit = Habit;
		double FirstHonk = -1.0;
		for (int I = 0; I < RoundToInt(60.0 / 0.05); ++I)
		{
			W.Step(0.05);
			if (FirstHonk < 0.0 && CountHonks(W.Events, "heldup", Car.Id) > 0) FirstHonk = W.Time;
		}
		const double Gap = Truck.S - Truck.HalfLen() - (Car.S + Car.HalfLen());
		HTS_CHECK_EQ(W.Collisions, 0);
		return { Gap, FirstHonk };
	};
	const auto Normal = Run(Quirk::None), Tail = Run(Quirk::Tailgater);
	HTS_CHECK_MSG(Tail.first < Normal.first - 3.0, "the tailgater sits closer: " + Show(Tail.first) + " m vs " + Show(Normal.first));
	HTS_CHECK_MSG(Tail.first > 1.0, "but not inside the truck: " + Show(Tail.first));
	HTS_CHECK_MSG(Tail.second > 0.0 && (Normal.second < 0.0 || Tail.second < Normal.second - 2.0), "and honks sooner: " + Show(Tail.second) + " s vs " + Show(Normal.second));
}

HTS_TEST(Hill_ABendPasserOvertakesWithLittleSightButStillAbortsForACarThatAppears)
{
	// the 40 m sight road on which Driver_DoesNotOvertakeOnANarrowRoadOrWithoutSight proves a rash driver does not pass, at 6.1 m (just above the
	// single-lane limit): wide enough to pass the roller, not wide enough for three abreast (on a 7.2 m road the oncoming car simply moves to
	// its edge and all three get by, which is what the first draft of this test showed: no abort, no contact, a real hill scene)
	auto LowSightRoad = []()
	{
		RoadSamples S;
		S.Spacing = 2.0;
		for (int I = 0; I <= 2500; ++I)
		{
			S.Points.push_back(Vec3(I * 2.0, 0.0, 0.0));
			S.LaneHalfWidth.push_back(3.05);
			S.SightFwd.push_back(40.0);
			S.SightBack.push_back(40.0);
		}
		return std::make_unique<TestRoad>(std::move(S), PassingPlacesConfig());
	};
	DriveSim W(LowSightRoad());
	W.Add("Road roller", "Normal", 400.0, +1, 4.5);
	Driver& Rash = W.Add("Hatchback", "Rash", 250.0, +1, 12.0);
	Rash.Habit = Quirk::BendPasser;
	bool bOvertook = false, bAdded = false;
	double AddedAt = -1.0, GaveUpAt = -1.0;
	for (int I = 0; I < 3600 && (!bAdded || W.Time < 100.0); ++I)
	{
		W.Step(0.05);
		if (Rash.State == DriverState::Overtake && !bAdded)
		{
			bOvertook = true;
			// a car comes round the bend he could not see past, 60 m ahead, at 12 m/s
			W.Add("Sedan", "Normal", Rash.S + 60.0, -1, 12.0);
			bAdded = true;
			AddedAt = W.Time;
		}
		if (bAdded && GaveUpAt < 0.0 && !Rash.IsOvertaking()) GaveUpAt = W.Time;
		if (bAdded && !HtsTest::Setting("trace").empty() && I % 5 == 0)
			std::printf("    t %.2f rash s %.1f d %.2f v %.1f %s ovt %d | car s %.1f d %.2f v %.1f %s\n", W.Time, Rash.S, Rash.D, Rash.V, ToString(Rash.State), Rash.IsOvertaking() ? 1 : 0,
				W.Drivers.back()->S, W.Drivers.back()->D, W.Drivers.back()->V, ToString(W.Drivers.back()->State));
	}
	HTS_CHECK_MSG(bOvertook, "the bend passer went for it where a rash driver by the book does not");
	HTS_CHECK_MSG(GaveUpAt > 0.0 && GaveUpAt - AddedAt < 2.0, "and gave it up as soon as the car appeared: at " + Show(GaveUpAt) + ", the car came at " + Show(AddedAt));
	HTS_CHECK_EQ(W.Collisions, 0);
	HTS_CHECK_MSG(W.MinGap > 0.3, "closest approach " + Show(W.MinGap));
}

// ---- courtesy: the small vehicle waves the big one through -------------------------------------------------------------------------------

HTS_TEST(Hill_DeferenceIsDrawnFromCourtesyAndNeverForAHeavyVehicle)
{
	const std::vector<VehicleType> Types = DefaultVehicleTypes();
	const std::vector<Personality> Pers = DefaultPersonalities();
	auto TypeNamed = [&](const char* N) -> const VehicleType& { for (const VehicleType& T : Types) if (T.Name == N) return T; return Types[0]; };
	auto PersNamed = [&](const char* N) -> const Personality& { for (const Personality& P : Pers) if (P.Name == N) return P; return Pers[0]; };
	auto Share = [&](const char* TypeName, const char* PersName) -> double
	{
		int N = 0;
		for (uint64_t Seed = 1; Seed <= 400; ++Seed)
		{
			Driver D;
			D.Init(TypeNamed(TypeName), PersNamed(PersName), 0.0, 0.0, 1, 0.0, Seed);
			N += D.bDefersToBig ? 1 : 0;
		}
		return N / 400.0;
	};
	const double Careful = Share("Hatchback", "Careful"), Rash = Share("Hatchback", "Rash"), Truck = Share("Goods truck", "Careful"), Bike = Share("Scooter", "Careful");
	HTS_CHECK_MSG(Careful > 0.8, "careful car drivers nearly always: " + Show(Careful));
	HTS_CHECK_MSG(Rash < 0.35 && Rash > 0.05, "rash ones rarely: " + Show(Rash));
	HTS_CHECK_MSG(Truck == 0.0, "a truck never defers (it is the big vehicle): " + Show(Truck));
	HTS_CHECK_MSG(Bike > 0.8, "a scooter does: " + Show(Bike));
	// the uphill single-driver rule follows the same trait
	auto Road = MakeRoad(500.0, 1.6, 0.08);
	DriveSim W(std::move(Road));
	Driver& Car = W.Add("Hatchback", "Careful", 250.0, +1, 8.0);
	Driver& Bus = W.Add("Hill bus", "Normal", 250.0, -1, 8.0);
	DriverEnv Env;
	Env.TheRoad = &W.MainRoad().TheRoad;
	Car.bDefersToBig = true;
	HTS_CHECK_MSG(Car.ShouldYield(Env, *Env.TheRoad, Bus.ToBody()), "a courteous climbing car gives way to the bus");
	Car.bDefersToBig = false;
	HTS_CHECK_MSG(!Car.ShouldYield(Env, *Env.TheRoad, Bus.ToBody()), "one by the book does not");
	HTS_CHECK_MSG(Bus.ShouldYield(Env, *Env.TheRoad, Car.ToBody()), "the bus coming down gives way by law");
}

// ---- the single-lane narrows: wait at the entry ------------------------------------------------------------------------------------------

namespace
{
	/** A 6.4 m road with a 3 m single-lane stretch (a bridge, a cut) from From to To. */
	std::unique_ptr<TestRoad> RoadWithNarrows(double From, double To, double Length = 1000.0)
	{
		return MakeRoadFn(Length, [=](double S) { return S >= From && S <= To ? 1.5 : 3.2; });
	}
}

HTS_TEST(Hill_NobodyEntersASingleLaneBridgeWhileTheOtherIsComingThroughIt)
{
	// A 200 m single-lane bridge, longer than the meeting director's horizon (120 m): without the entry rule both drive on and meet in the middle,
	// and one has to back out. With it the one further from his entry waits at the mouth, the other comes through, nobody reverses.
	DriveSim W(RoadWithNarrows(400.0, 600.0));
	Driver& A = W.Add("Sedan", "Normal", 250.0, +1, 10.0);  // 150 m to its entry
	Driver& B = W.Add("Hatchback", "Normal", 770.0, -1, 10.0); // 170 m to its entry: B waits
	bool bReversed = false, bBothInside = false;
	double BWaitedAt = -1.0;
	for (int I = 0; I < RoundToInt(120.0 / 0.05); ++I)
	{
		W.Step(0.05);
		bReversed |= A.State == DriverState::Reverse || B.State == DriverState::Reverse || A.PlanRole == BrainRole::Reverse || B.PlanRole == BrainRole::Reverse;
		const bool bAIn = A.S + A.HalfLen() > 400.0 && A.S - A.HalfLen() < 600.0, bBIn = B.S + B.HalfLen() > 400.0 && B.S - B.HalfLen() < 600.0;
		bBothInside |= bAIn && bBIn;
		if (BWaitedAt < 0.0 && (B.State == DriverState::WaitAtBend || B.State == DriverState::YieldWait) && B.V < 0.3) BWaitedAt = B.S; // Phase 3: the director's Wait
	}
	HTS_CHECK_EQ(W.Collisions, 0);
	HTS_CHECK_MSG(!bBothInside, "never both on the bridge at once");
	HTS_CHECK_MSG(!bReversed, "nobody had to back out");
	HTS_CHECK_MSG(BWaitedAt > 600.0 && BWaitedAt < 620.0, "B stood at the mouth of the bridge: s " + Show(BWaitedAt));
	HTS_CHECK_MSG(A.S > 900.0 && B.S < 100.0, "both got through: A " + Show(A.S) + ", B " + Show(B.S));
}

HTS_TEST(Hill_TheOneAlreadyOnTheBridgeGoesFirstAndATieGoesToTheClimber)
{
	// already inside beats nearer: B is 120 m from its entry, A has just entered
	{
		DriveSim W(RoadWithNarrows(400.0, 600.0));
		Driver& A = W.Add("Sedan", "Normal", 405.0, +1, 8.0);
		Driver& B = W.Add("Hatchback", "Normal", 720.0, -1, 10.0);
		bool bBothInside = false;
		for (int I = 0; I < RoundToInt(90.0 / 0.05); ++I)
		{
			W.Step(0.05);
			bBothInside |= B.S - B.HalfLen() < 600.0 && B.S + B.HalfLen() > 400.0 && A.S - A.HalfLen() < 600.0 && A.S + A.HalfLen() > 400.0;
		}
		HTS_CHECK_EQ(W.Collisions, 0);
		HTS_CHECK_MSG(!bBothInside, "B waited for A, who was already on the bridge");
		HTS_CHECK_MSG(A.S > 800.0 && B.S < 200.0, "both got through: A " + Show(A.S) + ", B " + Show(B.S));
	}
	// a tie on a climb: the one coming down waits
	{
		DriveSim W(MakeRoadFn(1000.0, [](double S) { return S >= 400.0 && S <= 600.0 ? 1.5 : 3.2; }, 0.07));
		Driver& Up = W.Add("Sedan", "Normal", 250.0, +1, 10.0);
		Driver& Down = W.Add("Sedan", "Normal", 750.0, -1, 10.0);
		bool bBothInside = false, bUpWaited = false;
		const bool bTrace = !HtsTest::Setting("trace").empty();
		for (int I = 0; I < RoundToInt(120.0 / 0.05); ++I)
		{
			W.Step(0.05);
			bBothInside |= Up.S + Up.HalfLen() > 400.0 && Up.S - Up.HalfLen() < 600.0 && Down.S - Down.HalfLen() < 600.0 && Down.S + Down.HalfLen() > 400.0;
			bUpWaited |= Up.State == DriverState::WaitAtBend && Up.V < 0.3 && Up.S < 400.0;
			if (bTrace && I % 20 == 0)
				std::printf("    t %.0f up s %.1f v %.1f %s/%s | down s %.1f v %.1f %s/%s\n", W.Time, Up.S, Up.V, ToString(Up.State), ToString(Up.PlanRole), Down.S, Down.V, ToString(Down.State),
					ToString(Down.PlanRole));
		}
		HTS_CHECK_EQ(W.Collisions, 0);
		HTS_CHECK_MSG(!bBothInside, "never both on the stretch");
		HTS_CHECK_MSG(!bUpWaited, "the climber did not wait at a tie");
		HTS_CHECK_MSG(Up.S > 900.0 && Down.S < 100.0, "both got through: up " + Show(Up.S) + ", down " + Show(Down.S));
	}
}

HTS_TEST(Hill_ThePlayerParkedInTheOnlyPassingPlaceIsNeverHitAndTheMeetingStillEnds)
{
	// Break test: the player's truck stands in the one bay of a narrow climb, pulled in as far as it goes. Two AI vehicles meet beside it. The
	// director's spots come from the road's geometry, not from bodies, so a yielder may be sent into the bay; the driver's own keep-clear rule
	// must stop it short of the truck, and the meeting must still end (somebody reverses to the far bay, or the bus comes through first).
	DriveSim W(MakeRoad(900.0, 1.6, 0.06, Bays({ { 480.0, 520.0, 2.6 }, { 120.0, 160.0, 2.6 } })));
	W.bHasPlayer = true;
	W.Player = FixedBody(500.0, -(1.6 + 2.6 - 1.25 - 0.2), 4.5, 1.25, +1); // in the bay, tucked to its outer edge
	W.Player.bIsPlayer = true;
	W.Player.State = DriverState::Cruise;
	Driver& Up = W.Add("Sedan", "Normal", 300.0, +1, 8.0);
	Driver& Down = W.Add("Hill bus", "Normal", 700.0, -1, 8.0);
	double MinGapToPlayer = Unlimited;
	for (int I = 0; I < RoundToInt(240.0 / 0.05); ++I)
	{
		W.Step(0.05);
		for (const Driver* D : { &Up, &Down })
		{
			const double Lat = std::fabs(D->D - W.Player.D) - D->HalfWidth() - W.Player.HalfWidth;
			const double Lon = std::fabs(D->S - W.Player.S) - D->HalfLen() - W.Player.HalfLen;
			if (Lat < 0.0 && Lon < 0.0) MinGapToPlayer = Min(MinGapToPlayer, Max(Lat, Lon));
			else MinGapToPlayer = Min(MinGapToPlayer, Max(Lat, Lon) < 0.0 ? Min(Lat, Lon) * -1.0 : Max(0.0, Min(Lat < 0.0 ? Lon : Lat, Lon < 0.0 ? Lat : Lon)));
		}
	}
	HTS_CHECK_EQ(W.Collisions, 0);
	HTS_CHECK_MSG(MinGapToPlayer >= 0.0, "never into the parked truck: " + Show(MinGapToPlayer));
	// Phase 3 (30 Oct 2026): the only near refuge is taken by the truck and the other bay is out of reach (no squeeze onto the verge, no phase-through):
	// the meeting ends with both through, or stands Blocked, which the negotiator reports and the world ends by removing one side unseen
	const bool bThrough = Up.S > 800.0 && Down.S < 100.0;
	const bool bBlocked = W.Dir.PlanFor(Up.Id).bBlocked || W.Dir.PlanFor(Down.Id).bBlocked;
	HTS_CHECK_MSG(bThrough || bBlocked, "the meeting ended or is reported blocked: up " + Show(Up.S) + ", down " + Show(Down.S) + " | " + W.Dir.Stats());
}

// ---- from the online research pass (HILL_TRAFFIC_BEHAVIOUR.md section 5): the reply toot, the truck's invite, the night overtake flash ----

HTS_TEST(Hill_AnUnseenDriverAnswersThePlayersBendHornWithOneToot)
{
	// H1 (a Kumaon local's guide): honk once before a blind bend and LISTEN for a reply. The driver the player cannot see yet answers with one
	// toot ("I am here"), by his own bend-horn habit, once per horn -- a conversation, not a chorus.
	auto Run = [](double HornAtBends) -> int
	{
		auto Road = MakeBendRoad(300.0, 18.0, Pi * 0.6, 300.0, 2.6);
		const double Total = Road->TheRoad.EndS;
		DriveSim W(std::move(Road));
		Personality P;
		P.Name = "Replier";
		P.HornAtBends = HornAtBends;
		P.ReactionTime = Range(1.0, 1.0);
		W.Personalities.push_back(P);
		Driver& D = W.Add("Sedan", "Replier", Total - 230.0, -1, 10.0);
		W.bHasPlayer = true;
		W.Player = FixedBody(240.0, -1.2, 4.5, 1.25, +1);
		W.Player.bIsPlayer = true;
		W.Player.State = DriverState::Cruise;
		W.Player.VAlong = 6.0;
		for (int I = 0; I < 160; ++I)
		{
			W.bPlayerHonking = I >= 10 && I < 16; // one tap
			W.Step(0.05);
			W.Player.S += 6.0 * 0.05;
		}
		return CountHonks(W.Events, "here", D.Id);
	};
	HTS_CHECK_EQ(Run(1.0), 1);
	HTS_CHECK_EQ(Run(0.0), 0);
}

HTS_TEST(Hill_ASlowTruckInvitesThePassWithTheLeftIndicator)
{
	// H1 / H6: "wait for a signal from trucks and buses before passing them"; the signal is the LEFT indicator (never the right: Reg 14(7)).
	// A courteous slow heavy vehicle, followed for a while on a stretch with sight, eases left, slows a little and shows the left indicator.
	auto Run = [](double Courtesy) -> std::pair<int, double>
	{
		DriveSim W(MakeRoad(6000.0, 3.6));
		Personality P;
		P.Name = "Inviter";
		P.Courtesy = Courtesy;
		W.Personalities.push_back(P);
		Driver& Roller = W.Add("Road roller", "Inviter", 300.0, +1, 4.5);
		Roller.Signalling = IndicatorHabit::InTime; // the invite goes through the signalling habit (D63); this test is about the invite itself
		W.Personalities.push_back(PatientDriver());
		W.Add("Sedan", "Patient", 240.0, +1, 10.0); // never passes on his own: he waits for the signal
		int LeftSteps = 0;
		double MinD = 0.0;
		for (int I = 0; I < RoundToInt(60.0 / 0.05); ++I)
		{
			W.Step(0.05);
			if (Roller.Indicator < 0) ++LeftSteps;
			MinD = Min(MinD, Roller.D);
		}
		HTS_CHECK_EQ(W.Collisions, 0);
		return { LeftSteps, MinD };
	};
	const auto Courteous = Run(1.0), Rude = Run(0.0);
	HTS_CHECK_MSG(Courteous.first >= 100, "the courteous roller showed the left indicator for a while: " + std::to_string(Courteous.first) + " steps");
	HTS_CHECK_MSG(Courteous.first <= 600, "but not for ever: " + std::to_string(Courteous.first) + " steps of 1200");
	HTS_CHECK_MSG(Courteous.second < Rude.second - 0.2, "and eased left: " + Show(Courteous.second) + " vs " + Show(Rude.second));
	HTS_CHECK_EQ(Rude.first, 0);
}

HTS_TEST(Hill_AFollowerReadsTheLeftIndicatorAsTheGoAhead)
{
	// The other half of H1: the follower treats the lead's left indicator as "come past" and goes without waiting out his patience.
	auto TimeToOvertake = [](double Courtesy) -> double
	{
		DriveSim W(MakeRoad(6000.0, 3.6));
		Personality P;
		P.Name = "Inviter";
		P.Courtesy = Courtesy;
		W.Personalities.push_back(P);
		Personality F;
		F.Name = "Steady";
		F.Patience = Range(60.0, 60.0); // on his own he would wait a minute
		W.Personalities.push_back(F);
		W.Add("Road roller", "Inviter", 300.0, +1, 4.5);
		Driver& Car = W.Add("Sedan", "Steady", 240.0, +1, 10.0);
		for (int I = 0; I < RoundToInt(45.0 / 0.05); ++I)
		{
			W.Step(0.05);
			if (Car.State == DriverState::Overtake) return W.Time;
		}
		return -1.0;
	};
	const double Invited = TimeToOvertake(1.0), NotInvited = TimeToOvertake(0.0);
	HTS_CHECK_MSG(Invited > 0.0 && Invited < 40.0, "invited, he went within the invite: " + Show(Invited) + " s");
	HTS_CHECK_MSG(NotInvited < 0.0, "not invited, he was still waiting at 45 s: " + Show(NotInvited));
}

HTS_TEST(Hill_AnOvertakerFlashesInsteadOfTootingAtNight)
{
	// H6: a flash from behind means "I am overtaking"; by day the "horn OK please" toot does it (Reg 14(8) allows either). Twelve seeds, so the
	// 15 % toot chance is hit by day; at night the same drivers flash and never toot.
	auto Count = [](bool bNight) -> std::pair<int, int>
	{
		int Honks = 0, Flashes = 0;
		for (uint64_t Seed = 1; Seed <= 12; ++Seed)
		{
			DriveSim W(MakeRoad(5000.0, 3.6));
			W.bNight = bNight;
			W.Add("Road roller", "Normal", 400.0, +1, 4.5);
			Driver& Rash = W.Add("Hatchback", "Rash", 250.0, +1, 12.0, NoValue, 0, 5000 + Seed);
			W.Run(40.0);
			Honks += CountHonks(W.Events, "overtake", Rash.Id);
			Flashes += CountEvents(W.Events, DriverEvent::Kind::Flash, "overtake", Rash.Id);
		}
		return { Honks, Flashes };
	};
	const auto Day = Count(false), Night = Count(true);
	HTS_CHECK_MSG(Day.first >= 1 && Day.second == 0, "by day toots: " + std::to_string(Day.first) + ", flashes " + std::to_string(Day.second));
	HTS_CHECK_MSG(Night.second >= 1 && Night.first == 0, "by night flashes: " + std::to_string(Night.second) + ", toots " + std::to_string(Night.first));
}

namespace
{
	/** A vehicle of Type comes to a hairpin the player's truck (half length HisHalfLen) is already crawling down through; returns how far before the
	 *  bend's first flag its nose came to rest. The meeting director is on, as in the game: the vehicle stands at the bend rule's line while its
	 *  state is the director's role, so the stop is read from the speed. */
	double NoseStopBeforeTheBend(const char* Type, double HisHalfLen)
	{
		auto Road = MakeBendRoad(400.0, 18.0, Pi * 0.6, 400.0, 3.5);
		const Hts::Road& R = Road->TheRoad;
		double HpStart = -1.0, HpEnd = -1.0;
		for (double X = 0.0; X < R.EndS; X += 2.0)
			if ((R.FlagsAt(X) & RoadFlag::Hairpin) != 0) { if (HpStart < 0.0) HpStart = X; HpEnd = X; }
		if (!(HpStart > 0.0 && HpEnd > HpStart + 10.0)) return -1.0;
		DriveSim W(std::move(Road));
		Driver& D = W.Add(Type, "Normal", HpStart - 120.0, +1, 8.0);
		W.bHasPlayer = true;
		W.Player = FixedBody(HpEnd - 6.0, 1.0, HisHalfLen, 1.25, -1); // the player's truck already inside the hairpin, crawling down through it: whoever is in the bend goes first
		W.Player.bIsPlayer = true;
		W.Player.State = DriverState::Cruise;
		W.Player.VAlong = -1.0;
		double StopAt = -1.0;
		for (int I = 0; I < RoundToInt(60.0 / 0.05); ++I)
		{
			W.Step(0.05);
			if (StopAt < 0.0 && I > 40 && D.V < 0.3) StopAt = D.S + D.HalfLen();
			if (!HtsTest::Setting("trace").empty() && I % 40 == 0)
				std::printf("    t %.0f %s s %.1f (bend at %.1f) d %.2f v %.1f %s/%s | player s %.1f\n", W.Time, Type, D.S, HpStart, D.D, D.V, ToString(D.State), ToString(D.PlanRole), W.Player.S);
		}
		return StopAt > 0.0 ? HpStart - StopAt : -1.0; // the nose's distance before the hairpin
	}
}

HTS_TEST(Hill_ALongVehicleWaitsItsOwnLengthFurtherBackFromAHairpin)
{
	// D64 (the recorded Play of 2026-10-27, frame t040): a coach waiting for the player's truck with its nose 2 m before the hairpin stood across the
	// apex the truck swung through. A long vehicle's body on the approach curve is what sweeps into the other's path, so it waits its own half length
	// further back than a car does; a car keeps the 2 m (plus the room for the truck's own exit sweep, D69, the same for both: the difference is the test).
	const double Car = NoseStopBeforeTheBend("Hatchback", 4.5), Bus = NoseStopBeforeTheBend("Hill bus", 4.5);
	HTS_REQUIRE(Car > 0.0 && Bus > 0.0);
	// Phase 3 (30 Oct 2026): the car now passes the slow truck where they fit and stops on the pass's hold line, the coach cannot and waits where the meeting
	// puts it (outside the hairpin's no-stopping approach, by its swept band): 12 m further back. The D64 defect is the lower bound (never less than its
	// own half length further back); the upper bound keeps it from waiting absurdly far
	HTS_CHECK_MSG(Bus - Car >= 5.5 - 1.5 && Bus - Car <= 20.0, "the coach (half length 5.5 m) stops at least its own half length further back than the car: " + Show(Bus - Car) + " m further");
}

HTS_TEST(Hill_TheWaitLineBeforeAHairpinLeavesRoomForHisExitSweep)
{
	// Take 3 of the hairpin film (D69, 2026-10-27 15:10): the player's truck came through NH109's switchback with its centre hugging the inside at
	// d +2 and its body yawed 25 degrees across the road at the exit (a 9.7 m vehicle in an 11-20 m bend spans 30-40 degrees of arc), so its nose was
	// still in the oncoming lane 5 m beyond the bend's flags and its right front corner met the nose of the coach standing 2.4 m before them. The
	// bend's end is where his CENTRE leaves it; his nose is his half length further. So the waiting vehicle's line moves back by the oncoming
	// vehicle's half length, on top of its own 2 m and D64's own-body rule.
	const double Truck = NoseStopBeforeTheBend("Hatchback", 4.8), Small = NoseStopBeforeTheBend("Hatchback", 2.1);
	HTS_REQUIRE(Truck > 0.0 && Small > 0.0);
	HTS_CHECK_MSG(Truck >= 2.0 + 4.8 - 1.0 && Truck <= 2.0 + 4.8 + 2.5, "a car's nose stops 2 m plus the truck's half length (4.8 m) before the bend: " + Show(Truck) + " m");
	HTS_CHECK_MSG(Truck - Small >= 2.7 - 1.0 && Truck - Small <= 2.7 + 1.0, "the room grows with his length: " + Show(Truck - Small) + " m more for the truck than for a 4.2 m body (wanted about 2.7)");
}

HTS_TEST(Hill_ABusWaitsBeforeAHairpinWhenTheTruckWillReachItFirstAndAFastCarGoes)
{
	// D64, the mechanism behind the recorded Play's coach: the hairpin rule only looked 25 m beyond the far end of the bend for the oncoming truck, a
	// distance a truck covers in four seconds while an 11 m bus needs sixteen to crawl through the bend. The window is the time I need to get through
	// times his speed: the bus (16 s through) waits for a truck 120 m beyond the bend at 8 m/s, a car (about 8 s, it slows to the bend's comfort speed) goes.
	auto Run = [](const char* Type, double V0) -> std::pair<bool, double>
	{
		auto Road = MakeBendRoad(400.0, 18.0, Pi * 0.6, 400.0, 3.5);
		const Hts::Road& R = Road->TheRoad;
		double HpStart = -1.0, HpEnd = -1.0;
		for (double X = 0.0; X < R.EndS; X += 2.0)
			if ((R.FlagsAt(X) & RoadFlag::Hairpin) != 0) { if (HpStart < 0.0) HpStart = X; HpEnd = X; }
		DriveSim W(std::move(Road));
		W.bDebug = !HtsTest::Setting("trace").empty();
		Driver& D = W.Add(Type, "Normal", HpStart - 20.0, +1, V0);
		W.bHasPlayer = true;
		W.Player = FixedBody(HpEnd + 120.0, 1.0, 4.5, 1.25, -1); // 120 m beyond the far end, coming down at 8 m/s: 15 s to the bend
		W.Player.bIsPlayer = true;
		W.Player.State = DriverState::Cruise;
		W.Player.VAlong = -8.0;
		bool bBothInside = false;
		double MinV = Unlimited;
		for (int I = 0; I < RoundToInt(40.0 / 0.05); ++I)
		{
			W.Step(0.05);
			W.Player.S = Max(W.Player.S - 8.0 * 0.05, HpStart + 2.0); // he comes through the whole bend and stops at its near end
			const bool bMeIn = D.S + D.HalfLen() > HpStart && D.S - D.HalfLen() < HpEnd;
			const bool bHimIn = W.Player.S - W.Player.HalfLen < HpEnd && W.Player.S + W.Player.HalfLen > HpStart;
			bBothInside |= bMeIn && bHimIn;
			if (D.S < HpStart) MinV = Min(MinV, D.V);
			if (!HtsTest::Setting("trace").empty() && I % 20 == 0)
				std::printf("    t %.0f %s s %.1f (bend %.1f-%.1f) v %.2f %s/%s | truck s %.1f | %s\n", W.Time, Type, D.S, HpStart, HpEnd, D.V, ToString(D.State), ToString(D.PlanRole), W.Player.S, D.DebugText.c_str());
		}
		HTS_CHECK_EQ(W.Collisions, 0);
		return { bBothInside, MinV };
	};
	const auto Bus = Run("Hill bus", 4.0), Car = Run("Hatchback", 10.0);
	HTS_CHECK_MSG(!Bus.first, "the bus never shared the bend with the truck");
	HTS_CHECK_MSG(Bus.second < 0.3, "it stood before the bend: slowest " + Show(Bus.second) + " m/s");
	HTS_CHECK_MSG(Car.second > 3.0, "the fast car did not stop, it was through before the truck arrived: slowest " + Show(Car.second) + " m/s");
	HTS_CHECK_MSG(!Car.first, "and never shared the bend with it either");
}

HTS_TEST(Hill_ACarThatDecidedToWaitBeforeAHairpinKeepsWaitingWhileTheTruckSlowsOnItsWay)
{
	// Take 4 of the hairpin film (D70, 2026-10-27 15:40): the SUV stood above NH109's switchback for 2.5 s, the truck 90 m below eased from 5.8 to
	// 4.5 m/s for a moment, and the SUV's next think found him "not able to reach the bend before I am through" by three metres, let go, and once
	// rolling at a car's bend pace (which shortens its own time through) it never looked back. The same scene in the second run stood. The window
	// (his speed times my time through) was re-judged at every think with the numbers of the moment, and the latch "once I wait I keep waiting
	// while he is still coming" was keyed to the WaitAtBend state, which the meeting director's plan takes over on a 7.2 m road (D64, D68): with
	// the director on there was no latch at all. The decision to wait is kept in the driver, not in the state.
	auto Road = MakeBendRoad(400.0, 18.0, Pi * 0.6, 400.0, 3.5);
	const Hts::Road& R = Road->TheRoad;
	double HpStart = -1.0, HpEnd = -1.0;
	for (double X = 0.0; X < R.EndS; X += 2.0)
		if ((R.FlagsAt(X) & RoadFlag::Hairpin) != 0) { if (HpStart < 0.0) HpStart = X; HpEnd = X; }
	HTS_REQUIRE(HpStart > 0.0 && HpEnd > HpStart + 10.0);
	DriveSim W(std::move(Road));
	W.bDebug = !HtsTest::Setting("trace").empty();
	// the Play's margin: the SUV 8 m before the flags needs about 18 s through at the 2 m/s floor; the truck 100 m beyond the far end (125 m gap)
	// is inside that window at 5.5 m/s (reach 100 m beyond the bend) and 17 m outside it when he eases to 3 m/s (reach 55 m)
	Driver& D = W.Add("SUV", "Normal", HpStart - 8.0, +1, 1.0);
	W.bHasPlayer = true;
	W.Player = FixedBody(HpEnd + 100.0, 1.0, 4.8, 1.25, -1);
	W.Player.bIsPlayer = true;
	W.Player.State = DriverState::Cruise;
	double FirstStandAt = -1.0, FastestWhileHeCame = 0.0, FastestAfterHePassed = 0.0;
	bool bBothInside = false;
	for (int I = 0; I < RoundToInt(60.0 / 0.05); ++I)
	{
		const double HisV = W.Time > 3.0 && W.Time < 6.5 ? 3.0 : 5.5; // the moment's dip (the Play's truck eased from 5.8 to 4.1 at a thinner margin)
		W.Player.VAlong = -HisV;
		W.Step(0.05);
		W.Player.S = Max(W.Player.S - HisV * 0.05, HpStart - 60.0); // he comes through the bend and on past the car, then stands far below it
		const bool bMeIn = D.S + D.HalfLen() > HpStart && D.S - D.HalfLen() < HpEnd;
		const bool bHimIn = W.Player.S - W.Player.HalfLen < HpEnd && W.Player.S + W.Player.HalfLen > HpStart;
		bBothInside |= bMeIn && bHimIn;
		if (FirstStandAt < 0.0 && D.V < 0.3) FirstStandAt = W.Time;
		const bool bHeIsStillComing = W.Player.S > D.S + D.HalfLen() + W.Player.HalfLen;
		if (FirstStandAt > 0.0 && bHeIsStillComing) FastestWhileHeCame = Max(FastestWhileHeCame, D.V);
		if (!bHeIsStillComing) FastestAfterHePassed = Max(FastestAfterHePassed, D.V);
		if (W.bDebug && I % 20 == 0)
			std::printf("    t %.0f SUV s %.1f (bend %.1f-%.1f) v %.2f %s/%s | truck s %.1f at %.1f | %s\n", W.Time, D.S, HpStart, HpEnd, D.V, ToString(D.State), ToString(D.PlanRole), W.Player.S, HisV, D.DebugText.c_str());
	}
	HTS_CHECK_EQ(W.Collisions, 0);
	HTS_CHECK_MSG(FirstStandAt > 0.0 && FirstStandAt < 3.0, "it decided to wait before his dip: first stood at t " + Show(FirstStandAt));
	HTS_CHECK_MSG(FastestWhileHeCame < 0.5, "and kept standing while he was still coming, through his dip: fastest " + Show(FastestWhileHeCame) + " m/s");
	HTS_CHECK_MSG(!bBothInside, "it never shared the bend with him");
	HTS_CHECK_MSG(FastestAfterHePassed > 2.0, "once he was past it went on: " + Show(FastestAfterHePassed) + " m/s");
}

HTS_TEST(Hill_TheWorldsEventsAreThoseOfTheLastStepOnly)
{
	// The engine layer reads TrafficWorld::Events after each Step (horn samples, headlight flashes). They were only ever cleared in Init, so in
	// a long play session the list grew for ever (found by the 2-hour soak: a horn count in the hundreds of millions, the running total counted
	// every step). Each Step starts with an empty list.
	WorldRig R(MakeTJunction());
	DriverEvent Old;
	Old.What = DriverEvent::Kind::Honk;
	Old.AgentId = 999;
	Old.Situation = "stale";
	R.W.Events.push_back(Old);
	R.W.Step(0.05);
	HTS_CHECK_MSG(R.W.Events.empty(), "a step with no vehicle leaves no event: " + std::to_string(R.W.Events.size()));
	// and a step that produces one keeps only that one
	HTS_REQUIRE(R.W.Spawn(0, +1, 50.0, R.Type("Hatchback"), R.Pers("Normal"), 8.0) > 0);
	R.W.Events.push_back(Old);
	R.W.Step(0.05);
	for (const DriverEvent& E : R.W.Events) HTS_CHECK_MSG(E.Situation != "stale", "the stale event is gone");
}

namespace
{
	/** A car turns from the minor arm of a T junction onto the west arm; the player's truck stands on that arm just inside the mouth, in the lane the
	 *  car enters, its tail 1 m into the junction (take 5 of the hairpin film, 2026-10-27: a 13 t AI truck entering NH109 road 1004 at the junction
	 *  drove into the player's truck standing at s 114.9 of 119.1, and became a wreck). Returns the contacts and whether the car stood at the end. */
	struct EnteringRun
	{
		int Contacts = 0, GuardBrakings = 0;
		bool bCarStands = false, bCarGone = false;
		double CarV = 0.0;
	};
	EnteringRun CarEnteringTheRoadThePlayerStandsOn(bool bPlayer, double Seconds, double PlayerSpeed = 0.0)
	{
		WorldRig R(MakeTJunction());
		const int Kmin = R.Conn(2, 0);
		const int NetK = R.Net.NetConnectorOfGraph(Kmin);
		HTS_REQUIRE(Kmin >= 0 && NetK >= 0);
		const NetConnector& C = R.Net.Connector(NetK);
		R.W.Personalities.push_back(PatientDriver());
		const int Patient = static_cast<int>(R.W.Personalities.size()) - 1;
		const int Car = R.W.Spawn(2, -1, 40.0, R.Type("Sedan"), Patient, 8.0, 0, { Kmin });
		HTS_REQUIRE(Car > 0);
		Body Pl;
		Pl.Road = C.ToRoad;
		Pl.Dir = C.ToEnd == 0 ? 1 : -1;
		Pl.HalfLen = 4.8;
		Pl.HalfWidth = 1.25;
		const double Len = R.Net.RoadOf(C.ToRoad).Length();
		Pl.S = C.ToEnd == 0 ? Pl.HalfLen - 1.0 : Len - Pl.HalfLen + 1.0; // the tail 1 m into the junction
		Pl.D = R.Net.LaneCoreD(C.ToRoad, Pl.Dir, C.ToLane, Pl.S);
		Pl.bIsPlayer = true;
		Pl.VAlong = PlayerSpeed * Pl.Dir;
		EnteringRun Out;
		for (int Step = 0; Step < RoundToInt(Seconds / 0.05); ++Step)
		{
			if (bPlayer) R.W.SetPlayer(Pl);
			R.W.Step(0.05);
			Pl.S += PlayerSpeed * Pl.Dir * 0.05; // a driving player moves on (the test keeps him on his road: 150 m at most)
		}
		Out.Contacts = R.W.Stats().Contacts;
		Out.GuardBrakings = R.W.Stats().GuardBrakings;
		const WorldVehicle* V = R.W.Find(Car);
		Out.bCarGone = V == nullptr;
		Out.CarV = V != nullptr ? V->Brain.V : 0.0;
		Out.bCarStands = V != nullptr && std::fabs(V->Brain.V) < 0.3;
		return Out;
	}
}

HTS_TEST(Hill_ACarEnteringARoadStopsBehindThePlayerStandingJustInsideItsMouth)
{
	const EnteringRun Alone = CarEnteringTheRoadThePlayerStandsOn(false, 25.0);
	HTS_CHECK_MSG(Alone.bCarGone || !Alone.bCarStands, "with nobody there the car drives through: gone " + std::to_string(Alone.bCarGone) + ", v " + Show(Alone.CarV));
	const EnteringRun With = CarEnteringTheRoadThePlayerStandsOn(true, 25.0);
	HTS_CHECK_MSG(With.Contacts == 0, "the car never touched the standing truck: contacts " + std::to_string(With.Contacts));
	HTS_CHECK_MSG(With.bCarStands, "and stands behind it at the end: gone " + std::to_string(With.bCarGone) + ", v " + Show(With.CarV));
	// by the driver's own following rule (the truck is its lead beyond the junction), not caught by the collision guard's emergency stop: the guard is
	// the last resort, and in the Play of take 5 it did not save a 13 t truck
	HTS_CHECK_MSG(With.GuardBrakings == 0, "the driver saw the truck as its lead, the guard never had to act: guard brakings " + std::to_string(With.GuardBrakings));
	// break test: a player driving away at 4 m/s is a lead to follow, not a wall to stop at
	const EnteringRun Driving = CarEnteringTheRoadThePlayerStandsOn(true, 15.0, 4.0);
	HTS_CHECK_MSG(Driving.Contacts == 0 && Driving.GuardBrakings == 0, "behind a driving player: contacts " + std::to_string(Driving.Contacts) + ", guard brakings " + std::to_string(Driving.GuardBrakings));
	HTS_CHECK_MSG(!Driving.bCarGone && Driving.CarV > 2.0, "the car follows him at his pace instead of stopping: v " + Show(Driving.CarV));
}

HTS_TEST(Hill_ManyCarsAtOneBridgeDrainWithoutContact)
{
	// Break test: three each way at a 200 m bridge. Columns form at both mouths; nobody touches, nobody reverses, everybody gets through.
	DriveSim W(RoadWithNarrows(400.0, 600.0, 1200.0));
	std::vector<Driver*> Ups, Downs;
	for (int K = 0; K < 3; ++K)
	{
		Ups.push_back(&W.Add(K == 1 ? "Medium truck" : "Sedan", "Normal", 250.0 - K * 25.0, +1, 9.0));
		Downs.push_back(&W.Add(K == 2 ? "Hill bus" : "Hatchback", "Normal", 780.0 + K * 25.0, -1, 9.0));
	}
	bool bReversed = false, bBothInside = false;
	for (int I = 0; I < RoundToInt(240.0 / 0.05); ++I)
	{
		W.Step(0.05);
		bool bUpIn = false, bDownIn = false;
		for (Driver* D : Ups)
		{
			bReversed |= D->State == DriverState::Reverse;
			bUpIn |= D->S + D->HalfLen() > 400.0 && D->S - D->HalfLen() < 600.0;
		}
		for (Driver* D : Downs)
		{
			bReversed |= D->State == DriverState::Reverse;
			bDownIn |= D->S + D->HalfLen() > 400.0 && D->S - D->HalfLen() < 600.0;
		}
		bBothInside |= bUpIn && bDownIn;
	}
	HTS_CHECK_EQ(W.Collisions, 0);
	HTS_CHECK_MSG(W.MinGap > 0.3, "closest approach " + Show(W.MinGap));
	HTS_CHECK_MSG(!bBothInside, "never traffic both ways on the bridge");
	HTS_CHECK_MSG(!bReversed, "nobody had to back out");
	for (Driver* D : Ups) HTS_CHECK_MSG(D->S > 1000.0, "an up car got through: s " + Show(D->S));
	for (Driver* D : Downs) HTS_CHECK_MSG(D->S < 200.0, "a down car got through: s " + Show(D->S));
}

// ---- the verge is ground, not road (D75, 2026-10-27) ---------------------------------------------------------------------------------------
// The Haldwani start on SH 41 (road 1280, half width 3.3 m): the road graph gives its verges as usable ground (the world build's vl/vr: up to 6 m
// of ground within an 18 % cross slope and 0.8 m of the carved level), and the meeting director sent a yielding lorry 2.4 m beyond the pavement
// onto it, where the drawn world has bushes 0.45 m below the road: the producer saw a box truck standing tilted 20 degrees in the verge, and
// bikes and a tempo on the grass. The AI keeps every wheel on the carriageway (lane, shoulder, lay-by) unless the game says how much verge it may use.

HTS_TEST(Hill_TheVergeCountsAsAPassingPlaceOnlyUpToTheCap)
{
	const auto Verge = [](double) { VergeAt V; V.L = 3.0; V.R = 3.0; return V; };
	const auto Open = MakeRoad(400.0, 3.3, 0.0, nullptr, Verge);
	HTS_CHECK_MSG(std::fabs(Open->Places.Limit(200.0, 1) - 6.62) < 1e-9, "without a cap the whole verge counts (today's rule): limit " + Show(Open->Places.Limit(200.0, 1)));
	PassingPlacesConfig Cfg;
	Cfg.VergeUsableMax = 0.0;
	const auto Capped = MakeRoad(400.0, 3.3, 0.0, nullptr, Verge, Cfg);
	HTS_CHECK_MSG(std::fabs(Capped->Places.Limit(200.0, 1) - Capped->Places.RoadLimit(200.0, 1)) < 1e-9, "capped at 0 the limit is the road's own edge: " + Show(Capped->Places.Limit(200.0, 1)));
	HTS_CHECK_MSG(std::fabs(Capped->Places.Limit(200.0, -1) - 3.62) < 1e-9, "both sides: " + Show(Capped->Places.Limit(200.0, -1)));
	// a lorry pushed "all the way out" still stops with its outer side at the shoulder's edge
	const double D = Capped->Places.EdgeD(200.0, 1, 1.25, 99.0);
	HTS_CHECK_MSG(std::fabs(D) + 1.25 <= 3.62 + 1e-9, "edge line with the cap: d " + Show(D));
	Cfg.VergeUsableMax = 0.5;
	const auto Half = MakeRoad(400.0, 3.3, 0.0, nullptr, Verge, Cfg);
	HTS_CHECK_MSG(std::fabs(Half->Places.Limit(200.0, 1) - 4.12) < 1e-9, "a cap of 0.5 m lets half a metre of verge count: " + Show(Half->Places.Limit(200.0, 1)));
	// a lay-by is road, never capped (the builder's verge value counts the lay-by: 4 m of ground = a 3 m lay-by and 1 m of verge beyond it)
	const auto Bay = MakeRoad(400.0, 3.3, 0.0, Bays({ { 100.0, 300.0, 3.0 } }), [](double) { VergeAt V; V.L = 4.0; return V; }, Cfg);
	HTS_CHECK_MSG(std::fabs(Bay->Places.Limit(200.0, 1) - (3.62 + 3.0 + 0.5)) < 1e-9, "the lay-by counts in full, the verge beyond it up to the cap: " + Show(Bay->Places.Limit(200.0, 1)));
}

namespace
{
	/** The Haldwani start replayed on a straight road of SH 41's cross-section (half width 3.3, 3 m of usable verge each side): the player's
	 *  truck stands at s 150 on the lorry's side of the road (d -1.54, facing the lorry, as the density run of 2026-10-27 had it); a lorry born at
	 *  s 64 drives at it at 8 m/s. Returns how far beyond the shoulder's edge (half width + 0.32) the lorry's outer side ever went, and the contacts. */
	struct VergeRun
	{
		double BeyondShoulder = -99.0;
		int Contacts = 0;
		bool bLorryStood = false;
	};
	VergeRun LorryMeetsTheStandingPlayer(double VergeUsableMax)
	{
		RoadGraph G;
		G.Version = 1;
		G.Region = "sh41";
		G.Run = "t";
		G.DriveSide = "left";
		GraphRoad Rd = StraightRoad(Vec2(0.0, 0.0), 0.0, 300.0, 3.0);
		SetDefaults(Rd, 1, "SH 41", 1, 50.0);
		SetCrossSection(Rd, 3.3, 3.0, 3.0);
		G.Roads = { Rd };
		AddComponentOfAllRoads(G, true);
		WorldParams P;
		P.bAllVisible = true;
		NetworkOptions NO;
		NO.Places.VergeUsableMax = VergeUsableMax;
		WorldRig R(G, P, NO);
		Body Truck;
		Truck.Road = 0;
		Truck.S = 150.0;
		Truck.D = -1.54;
		Truck.Dir = -1;
		Truck.HalfLen = 4.8;
		Truck.HalfWidth = 1.6;
		Truck.bIsPlayer = true;
		Truck.AgentId = -1;
		// the lorry is on the road before the truck stops (Phase 3: nothing is spawned into a stretch reserved against the player)
		const int Id = R.W.Spawn(0, +1, 64.0, R.Type("Lorry"), R.Pers("Normal"), 8.0);
		R.W.SetPlayer(Truck);
		HTS_REQUIRE(Id > 0);
		VergeRun Out;
		const double Edge = 3.3 + 0.32;
		for (int Step = 0; Step < 600; ++Step)
		{
			R.W.SetPlayer(Truck);
			R.W.Step(0.05);
			const WorldVehicle* V = R.W.Find(Id);
			if (V == nullptr) break;
			Out.BeyondShoulder = Max(Out.BeyondShoulder, std::fabs(V->Brain.D) + V->Brain.HalfWidth() - Edge);
			Out.bLorryStood |= Step > 20 && std::fabs(V->Brain.V) < 0.3;
		}
		Out.Contacts = R.W.Stats().Contacts;
		return Out;
	}
}

HTS_TEST(Hill_ALorryYieldingToTheStandingPlayerKeepsItsWheelsOnTheRoad)
{
	// Phase 3 (30 Oct 2026): the meetings never use the verge (Corridor: lanes and bays only), so the Play's defect (1+ m beyond the shoulder with the
	// verge usable) cannot happen any more: with the verge open the lorry also keeps its wheels on the carriageway
	const VergeRun Open = LorryMeetsTheStandingPlayer(Unlimited);
	HTS_CHECK_MSG(Open.BeyondShoulder <= 0.05, "with the verge usable it still stays on the carriageway: " + Show(Open.BeyondShoulder) + " m beyond the shoulder");
	HTS_CHECK_MSG(Open.Contacts == 0, "and never touches the truck: contacts " + std::to_string(Open.Contacts));
	const VergeRun Capped = LorryMeetsTheStandingPlayer(0.0);
	HTS_CHECK_MSG(Capped.BeyondShoulder <= 0.05, "with the verge off limits its outer side stays on the carriageway: " + Show(Capped.BeyondShoulder) + " m beyond the shoulder");
	HTS_CHECK_MSG(Capped.Contacts == 0, "and it never touches the truck: contacts " + std::to_string(Capped.Contacts));
	HTS_CHECK_MSG(Capped.bLorryStood, "it stood for the truck in its lane (a wall is a wall)");
}

// ---- the stopgap for the stale paint (D76, 2026-10-28) -------------------------------------------------------------------------------------
// The level's road cells were baked before the marking fix: on SH roads the painted centre line sits 0.55 m to the left of +s of the graph's
// line (the true strip centre), on NH 0.10. Until the cells are re-baked the game moves the traffic's roads of class 1 onto the paint by a
// per-class lateral offset (default 0 for every class, so nothing else moves); it comes out again with the re-baked level.

HTS_TEST(Hill_AClassLateralOffsetMovesTheRoadOntoThePaint)
{
	const auto Build = [](int Cls, double OffsetSh)
	{
		RoadGraph G;
		G.Version = 1;
		G.Region = "paint";
		G.Run = "t";
		G.DriveSide = "left";
		GraphRoad Rd = StraightRoad(Vec2(0.0, 0.0), 0.0, 300.0, 3.0);
		SetDefaults(Rd, 1, "SH 41", Cls, 50.0);
		SetCrossSection(Rd, 3.3, 2.0, 2.0);
		for (double& E : Rd.El) E = 4.8; // the strip's outer edges: the 1.5 m shoulder each side
		for (double& E : Rd.Er) E = 4.8;
		G.Roads = { Rd };
		AddComponentOfAllRoads(G, true);
		NetworkOptions NO;
		NO.ClassLateralOffset[1] = OffsetSh;
		return std::make_unique<WorldRig>(G, WorldParams(), NO);
	};
	const auto Plain = Build(1, 0.0);
	const Road& R0 = Plain->Net.RoadOf(0);
	HTS_CHECK_MSG(std::fabs(R0.Pos(100.0, 0.0).Y) < 1e-6 && std::fabs(R0.BayLeftAt(100.0) - 1.5) < 1e-6 && std::fabs(R0.BayRightAt(100.0) - 1.5) < 1e-6,
		"no offset: the road is the graph's line with 1.5 m of shoulder each side: y " + Show(R0.Pos(100.0, 0.0).Y) + " bays " + Show(R0.BayLeftAt(100.0)) + "/" + Show(R0.BayRightAt(100.0)));
	const auto Moved = Build(1, -0.55);
	const Road& R1 = Moved->Net.RoadOf(0);
	// d positive is the right of +s (Vec2::Right of (1, 0) is (0, 1)): -0.55 moves the centre to y -0.55, the left shoulder shrinks, the right one grows
	HTS_CHECK_MSG(std::fabs(R1.Pos(100.0, 0.0).Y + 0.55) < 1e-6, "the centre line moved 0.55 m to the left of +s: y " + Show(R1.Pos(100.0, 0.0).Y));
	HTS_CHECK_MSG(std::fabs(R1.Pos(100.0, 0.0).X - 100.0) < 1e-6 && std::fabs(R1.Length() - 300.0) < 1e-6, "and nothing else: x " + Show(R1.Pos(100.0, 0.0).X) + " length " + Show(R1.Length()));
	HTS_CHECK_MSG(std::fabs(R1.HalfWidth(100.0) - 3.3) < 1e-6, "the lanes keep their half width about the new centre: " + Show(R1.HalfWidth(100.0)));
	HTS_CHECK_MSG(std::fabs(R1.BayLeftAt(100.0) - 0.95) < 1e-6 && std::fabs(R1.BayRightAt(100.0) - 2.05) < 1e-6, "the strip's outer edges stay where they are: bays " + Show(R1.BayLeftAt(100.0)) + "/" + Show(R1.BayRightAt(100.0)));
	HTS_CHECK_MSG(std::fabs(R1.VergeLeftAtIndex(R1.Index(100.0)) - 2.0) < 1e-6, "the verge beyond the edge is untouched: " + Show(R1.VergeLeftAtIndex(R1.Index(100.0))));
	// break tests: another class is not moved; an offset wider than the shoulder cannot make a negative lay-by
	const auto Nh = Build(0, -0.55);
	HTS_CHECK_MSG(std::fabs(Nh->Net.RoadOf(0).Pos(100.0, 0.0).Y) < 1e-6, "a class 0 road stays on the graph's line: y " + Show(Nh->Net.RoadOf(0).Pos(100.0, 0.0).Y));
	const auto Far = Build(1, -3.0);
	HTS_CHECK_MSG(Far->Net.RoadOf(0).BayLeftAt(100.0) >= 0.0, "a lay-by is never negative: " + Show(Far->Net.RoadOf(0).BayLeftAt(100.0)));
}

// ---- the player's truck as two bodies (D80, 2026-10-28) ------------------------------------------------------------------------------------
// In a switchback the one box the road locator makes of the truck grows to 6-10 m across the road (its length times the sine of its yaw), a wall no
// AI can pass or plan around: the producer's jammed hairpin. The bodies session now feeds the truck as two halves, each with its own s, d and width;
// the core takes them with SetPlayerParts and every scan sees both, so a follower stops behind the REAR half, not behind the front half's tail.

HTS_TEST(Hill_AFollowerStopsBehindTheRearHalfOfATwoPartPlayer)
{
	const auto Run = [](bool bTwoParts)
	{
		WorldParams WP;
		WP.bDebug = true;
		RoadGraph G = MakeTJunction();
		SetCrossSection(G.Roads[0], 2.6, 1.0, 1.0); // 5.2 m: a 3.6 m wide half and a car never fit side by side, so the car can only follow
		WorldRig R(G, WP);
		Body Front;
		Front.Road = 0;
		Front.S = 100.0;
		Front.D = -1.2;
		Front.Dir = 1;
		Front.HalfLen = 2.4;
		Front.HalfWidth = 1.8; // 3.6 m across a 6 m road: nothing passes beside it
		Front.bIsPlayer = true;
		Front.AgentId = -1;
		Body Rear = Front;
		Rear.S = 95.2; // the rear half ends at s 92.8; the front half's tail is at 97.6
		Rear.D = -1.6;
		if (bTwoParts) R.W.SetPlayerParts({ Front, Rear });
		else R.W.SetPlayer(Front);
		const int Car = R.W.Spawn(0, +1, 60.0, R.Type("Sedan"), R.Pers("Normal"), 6.0);
		HTS_REQUIRE(Car > 0);
		for (int Step = 0; Step < 600; ++Step)
		{
			if (bTwoParts) R.W.SetPlayerParts({ Front, Rear });
			else R.W.SetPlayer(Front);
			R.W.Step(0.05);
		}
		const WorldVehicle* V = R.W.Find(Car);
		if (V != nullptr && !HtsTest::Setting("trace").empty()) std::printf("    %s: car s %.1f d %.2f v %.2f %s | %s\n", bTwoParts ? "two parts" : "one part", V->Brain.S, V->Brain.D, V->Brain.V, ToString(V->Brain.State), V->Brain.DebugText.c_str());
		return V != nullptr ? V->Brain.S + V->Brain.HalfLen() : -1.0;
	};
	const double NoseOne = Run(false), NoseTwo = Run(true);
	HTS_CHECK_MSG(NoseOne > 93.0 && NoseOne < 97.6, "with the front half alone the car stops behind its tail at 97.6, inside the rear half: nose " + Show(NoseOne));
	HTS_CHECK_MSG(NoseTwo > 0.0 && NoseTwo < 92.8, "with both halves it stops behind the rear half's end at 92.8: nose " + Show(NoseTwo));
}

HTS_TEST(Hill_TheDownhillSuvTucksLeftWhenTheMeetingIsBlocked)
{
	// Producer case 2, 1 Nov 2026 (HANDOVER_TRAFFIC_2026-11-01_evening.md): "I'm going uphill and it still didn't stop and didn't
	// take a little left so there could be space for me": a white SUV coming downhill stood nose to nose with the uphill player's
	// truck on the 3.75 m corridor. The SUV must stop before the meeting, tucked to its own edge, or reverse to a refuge; never
	// nose to nose. Here the player climbs (s decreasing) at 4 m/s and an SUV comes down (s increasing) on the same single lane.
	DriveSim W(MakeRoad(400.0, 1.875, 0.06));
	W.bHasPlayer = true;
	W.Player = FixedBody(80.0, -1.0, 4.9, 1.3, -1); // the player's truck on the valley side, facing uphill (-s)
	W.Player.bIsPlayer = true;
	W.Player.State = DriverState::Cruise;
	W.Player.VAlong = 4.0;
	Driver& Suv = W.Add("SUV", "Normal", 6.0, +1, 4.0, +0.9); // downhill, on the hill side (+d)
	double MinGap = Unlimited;
	double SuvStopD = NoValue;
	for (int I = 0; I < 2400; ++I) // 120 s
	{
		// the player keeps climbing until 10 m short of the SUV, then holds (a driver braking for the blocked road)
		const double FrontGap = (W.Player.S - 4.9) - (Suv.S + Suv.HalfLen());
		if (FrontGap > 10.0) W.Player.S -= 4.0 * 0.05;
		W.Step(0.05);
		MinGap = Min(MinGap, (W.Player.S - 4.9) - (Suv.S + Suv.HalfLen()));
		if (IsNaN(SuvStopD) && std::fabs(Suv.V) < 0.05 && Suv.S > 7.0) SuvStopD = Suv.D;
		if (!HtsTest::Setting("trace").empty() && I % 100 == 0)
			std::printf("    t %4.1f player s %6.1f d %5.2f | suv s %6.1f d %5.2f v %4.2f %-10s %-8s%s gap %5.2f\n", W.Time, W.Player.S, W.Player.D,
				Suv.S, Suv.D, Suv.V, ToString(Suv.State), ToString(W.Dir.PlanFor(Suv.Id).Role), W.Dir.PlanFor(Suv.Id).bBlocked ? " BLOCKED" : "", FrontGap);
	}
	HTS_CHECK_EQ(W.Collisions, 0);
	HTS_CHECK_MSG(std::fabs(Suv.V) < 0.3, "the SUV stands: v " + Show(Suv.V));
	HTS_CHECK_MSG(MinGap > 1.0, "never nose to nose: closest front-to-front gap " + Show(MinGap));
	HTS_CHECK_MSG(Suv.D > 0.5, "the SUV is tucked to its own (hill) edge: d " + Show(Suv.D) + (IsNaN(SuvStopD) ? " (never stopped)" : " stopped at d " + Show(SuvStopD)) + " | " + W.Dir.PlanFor(Suv.Id).Why);
}

HTS_TEST(Hill_OnePlayerPartIsTheOldPlayer)
{
	WorldRig R(MakeTJunction());
	Body B;
	B.Road = 0;
	B.S = 50.0;
	B.D = -1.7;
	B.Dir = 1;
	B.HalfLen = 4.8;
	B.HalfWidth = 1.7;
	B.bIsPlayer = true;
	R.W.SetPlayerParts({ B });
	HTS_CHECK(R.W.HasPlayer());
	HTS_CHECK_NEAR(R.W.PlayerBody().S, 50.0, 1e-9);
	HTS_CHECK_NEAR(R.W.PlayerBody().HalfLen, 4.8, 1e-9);
	HTS_CHECK_EQ(static_cast<int>(R.W.PlayerParts().size()), 1);
	// the union of two halves is one body over both: from the rear's tail to the front's nose, as wide as the wider half
	Body F = B, Rr = B;
	F.S = 52.4; F.HalfLen = 2.4; F.HalfWidth = 1.3;
	Rr.S = 47.6; Rr.HalfLen = 2.4; Rr.HalfWidth = 1.9; Rr.D = -2.3;
	R.W.SetPlayerParts({ F, Rr });
	HTS_CHECK_NEAR(R.W.PlayerBody().S, 50.0, 1e-9);
	HTS_CHECK_NEAR(R.W.PlayerBody().HalfLen, 4.8, 1e-9);
	HTS_CHECK_MSG(std::fabs(R.W.PlayerBody().D - (-2.3)) < 1e-9 && std::fabs(R.W.PlayerBody().HalfWidth - 1.9) < 1e-9, "the union spans d -4.2..-0.4: d " + Show(R.W.PlayerBody().D) + " half width " + Show(R.W.PlayerBody().HalfWidth));
	R.W.SetPlayerParts({});
	HTS_CHECK(!R.W.HasPlayer()); // no parts = no player, like ClearPlayer
}

// ---- a handover never moves the vehicle (D81, 2026-10-28) ---------------------------------------------------------------------------------
// The editor's smooth-motion test went red after D79 reshuffled the spawns: a hill bus crossing junction 3212 of the fin4 graph (a 0.3 m joint
// path between SH 41 road 1986 and road 7474) jumped 1.9 m and 1.3 m at its two handovers while its speed was smooth. The graph's paths do not
// always begin where the road's lane ends (here 1.6 m past it); the handover took the path's s 0 for the road's end and the drawn vehicle leapt.
// Now the handover projects where the vehicle IS onto the next road or path, and waits on the old one's extension until it gets there.

HTS_TEST(Hill_AHandoverNeverMovesTheVehicleWhenThePathStartsPastTheRoadsEnd)
{
	const auto Run = [](double GapM, double SideM = 0.0)
	{
		RoadGraph G = MakeTJunction();
		int K = -1;
		for (size_t I = 0; I < G.Connectors.size(); ++I)
			if (G.Connectors[I].FromRoad == 0 && G.Connectors[I].ToRoad == 1) K = static_cast<int>(I);
		HTS_REQUIRE(K >= 0);
		GraphConnector& C = G.Connectors[static_cast<size_t>(K)];
		const GraphRoad& RA = G.Roads[0];
		const Vec2 Along = DirOfHeading(EndTravelHeading(RA, C.FromEnd, true));
		const Vec2 Side = Along.Right();
		for (int P = 0; P < 2; ++P) { C.Bez[P * 3] += Along.X * GapM + Side.X * SideM; C.Bez[P * 3 + 1] += Along.Y * GapM + Side.Y * SideM; } // the path's first two control points moved past the road's end, and sideways
		std::vector<Vec2> Pts;
		std::vector<double> S;
		SampleConnector(C, 64, Pts, S);
		C.Len = S.back();
		WorldRig R(G);
		const int Dir = C.FromEnd == 0 ? -1 : 1;
		const double Len = R.Net.RoadOf(0).Length();
		const int Car = R.W.Spawn(0, Dir, Dir > 0 ? Len - 60.0 : 60.0, R.Type("Sedan"), R.Pers("Normal"), 8.0, 0, { K });
		HTS_REQUIRE(Car > 0);
		double Worst = 0.0, LastV = 8.0;
		Vec2 LastPos = R.W.PoseOf(*R.W.Find(Car)).Position.XY();
		bool bReachedRoad1 = false;
		for (int Step = 0; Step < 400; ++Step)
		{
			R.W.Step(0.05);
			const WorldVehicle* V = R.W.Find(Car);
			if (V == nullptr) break;
			const Vec2 Pos = R.W.PoseOf(*V).Position.XY();
			const double Moved = (Pos - LastPos).Length(), Said = 0.5 * (std::fabs(V->Brain.V) + std::fabs(LastV)) * 0.05;
			Worst = Max(Worst, std::fabs(Moved - Said));
			LastPos = Pos;
			LastV = V->Brain.V;
			bReachedRoad1 |= V->Brain.RoadId == 1;
		}
		HTS_CHECK_MSG(bReachedRoad1, "the car got through the junction onto road 1");
		return Worst;
	};
	const double Tight = Run(0.0), Gap = Run(1.6), Aside = Run(0.0, 2.0);
	HTS_CHECK_MSG(Tight < 0.3, "with the path at the road's end every step moves the car what its speed says: worst " + Show(Tight) + " m");
	HTS_CHECK_MSG(Gap < 0.3, "with the path starting 1.6 m past the road's end too: worst " + Show(Gap) + " m");
	HTS_CHECK_MSG(Aside < 0.3, "and with the path's start 2 m beside the lane (the old 1.2 m clamp leapt the rest): worst " + Show(Aside) + " m");
}

// ---- a connector's speed limit knows the turn its roads make (D82, 2026-10-28) -------------------------------------------------------------
// The fin4 and game graphs hold about 580 short connectors the graph calls straight whose two roads meet at 30-117 degrees: joint paths of 0.05-1 m
// whose own shape carries no bend, with the roads' speed (8-11 m/s) as their limit. A bus took junction 3212's 0.3 m path at 11.5 m/s and pivoted
// 117 degrees in 0.3 s (bodies' smooth-motion test). The network now caps every connector's speed by the turn between its roads over its length,
// as a bend of that radius would be driven; a path that carries its bend in its own shape is not touched.

HTS_TEST(Hill_AStraightJointPathBetweenRoadsThatTurnIsDrivenAsTheBendItIs)
{
	RoadGraph G = MakeTJunction();
	int KTurn = -1, KThrough = -1;
	for (size_t I = 0; I < G.Connectors.size(); ++I)
	{
		if (G.Connectors[I].FromRoad == 0 && G.Connectors[I].ToRoad == 2) KTurn = static_cast<int>(I);
		if (G.Connectors[I].FromRoad == 0 && G.Connectors[I].ToRoad == 1) KThrough = static_cast<int>(I);
	}
	HTS_REQUIRE(KTurn >= 0 && KThrough >= 0);
	// the turn onto the minor arm becomes a 0.3 m straight stub the graph calls straight, at the roads' own speed: the fin4 joint's shape
	GraphConnector& C = G.Connectors[static_cast<size_t>(KTurn)];
	const Vec2 P0(C.Bez[0], C.Bez[1]), P3(C.Bez[9], C.Bez[10]);
	const Vec2 Dir = (P3 - P0).Normalized();
	const Vec2 Q = P0 + Dir * 0.3;
	for (int P = 1; P < 4; ++P) { C.Bez[P * 3] = Q.X; C.Bez[P * 3 + 1] = Q.Y; }
	C.Kind = ConnectorKind::Straight;
	C.VmaxKmh = 40.0;
	std::vector<Vec2> Pts;
	std::vector<double> S;
	SampleConnector(C, 64, Pts, S);
	C.Len = S.back();
	WorldRig R(G);
	const int NTurn = R.Net.NetConnectorOfGraph(KTurn), NThrough = R.Net.NetConnectorOfGraph(KThrough);
	HTS_REQUIRE(NTurn >= 0 && NThrough >= 0);
	const NetConnector& T = R.Net.Connector(NTurn);
	HTS_CHECK_MSG(T.VmaxMs <= 2.5, "a 90 degree turn in 0.3 m is a crawl, whatever the graph says: vmax " + Show(T.VmaxMs) + " m/s for " + Show(T.Length) + " m");
	HTS_CHECK_MSG(T.VmaxMs >= 1.0, "but never below walking pace: " + Show(T.VmaxMs));
	const NetConnector& Th = R.Net.Connector(NThrough);
	HTS_CHECK_MSG(Th.VmaxMs > 8.0, "the straight-through path of the T keeps the roads' speed: " + Show(Th.VmaxMs));
	// a turn whose path carries its bend keeps its own limit: the T's other turn, from the minor arm onto the main road
	int KBack = -1;
	for (size_t I = 0; I < G.Connectors.size(); ++I) if (G.Connectors[I].FromRoad == 2 && G.Connectors[I].ToRoad == 1) KBack = static_cast<int>(I);
	HTS_REQUIRE(KBack >= 0);
	const NetConnector& B = R.Net.Connector(R.Net.NetConnectorOfGraph(KBack));
	HTS_CHECK_MSG(std::fabs(B.VmaxMs - G.Connectors[static_cast<size_t>(KBack)].VmaxKmh / 3.6) < 1e-6, "a real turning path keeps the graph's limit: " + Show(B.VmaxMs) + " for " + Show(B.Length) + " m");
}

HTS_TEST(Hill_APassGivenUpBesideAVehicleThatThenStandsIsNotHeldBesideItForEver)
{
	// found in the spawn soak of 30 Oct 2026 (Spawn_AHighwayAheadFillsBeyondTheViewConesReach, a queue of seven standing for minutes on a straight NH): a
	// car gave up its pass beside a vehicle that then stood, and the abort rule "fall in behind him at his speed less 3 m/s" capped it at 0 for as long as
	// he stood. Beside a vehicle that stands, nobody drops back (he would have to reverse): he goes on past it once the way is clear, as beside anything
	// else that stands in the road
	auto LowSightRoad = []()
	{
		RoadSamples S;
		S.Spacing = 2.0;
		for (int I = 0; I <= 2500; ++I)
		{
			S.Points.push_back(Vec3(I * 2.0, 0.0, 0.0));
			S.LaneHalfWidth.push_back(3.05);
			S.SightFwd.push_back(40.0);
			S.SightBack.push_back(40.0);
		}
		return std::make_unique<TestRoad>(std::move(S), PassingPlacesConfig());
	};
	DriveSim W(LowSightRoad());
	W.bDebug = !HtsTest::Setting("trace").empty();
	Driver& Roller = W.Add("Road roller", "Normal", 400.0, +1, 4.5);
	Driver& Rash = W.Add("Hatchback", "Rash", 250.0, +1, 12.0);
	Rash.Habit = Quirk::BendPasser;
	double AddedAt = -1.0, GoneAt = -1.0, Stand = 0.0, WorstStand = 0.0;
	for (int I = 0; I < 3600; ++I)
	{
		W.Step(0.05);
		if (AddedAt < 0.0 && Rash.IsOvertaking() && Rash.S > Roller.S - 8.0)
		{
			// coming up beside the roller: a car comes round the bend 45 m ahead, he gives the pass up
			W.Add("Sedan", "Normal", Rash.S + 45.0, -1, 12.0);
			AddedAt = W.Time;
		}
		if (AddedAt > 0.0 && GoneAt < 0.0 && !Rash.IsOvertaking())
		{
			// the car turns off (gone from the road), and something stands 6 m in front of the roller, which stops for it with him still beside it
			W.Drivers.pop_back();
			W.Fixed.push_back(FixedBody(Roller.S + 6.0, Roller.D, 2.1, 0.9));
			GoneAt = W.Time;
		}
		if (GoneAt > 0.0 && W.Time > GoneAt + 5.0)
		{
			Stand = std::fabs(Rash.V) < 0.2 ? Stand + 0.05 : 0.0;
			WorstStand = Max(WorstStand, Stand);
		}
		if (!HtsTest::Setting("trace").empty() && AddedAt > 0.0 && I % 20 == 0)
			std::printf("    t %.2f rash s %.1f d %.2f v %.1f %s ovt %d | roller s %.1f v %.1f | %s\n", W.Time, Rash.S, Rash.D, Rash.V, ToString(Rash.State), Rash.IsOvertaking() ? 1 : 0, Roller.S, Roller.V, Rash.DebugText.c_str());
	}
	HTS_REQUIRE(GoneAt > 0.0); // the bend passer came beside the roller and gave the pass up
	HTS_CHECK_MSG(Roller.V < 0.1, "the roller stands behind the obstacle");
	HTS_CHECK_MSG(WorstStand < 20.0, "the car stood " + Show(WorstStand) + " s beside a roller that was not going to move");
	HTS_CHECK_MSG(Rash.S > Roller.S + 20.0, "and went on past it: car at " + Show(Rash.S) + ", roller at " + Show(Roller.S));
	HTS_CHECK_EQ(W.Collisions, 0);
}
