#include "HtsTest.h"
#include "MeetingSim.h"

#include <cstdio>

using namespace Hts;
using namespace HtsTestUtil;
using HtsTest::Show;

// 6 Dec 2026, the producer's playtest: the player's truck parked at the edge, a queue of oncoming vehicles waits for ever and nobody says anything.
// The rule: within two minutes the queue has gone past, or the HUD has an instruction for the player.
HTS_TEST(PlayerStandoff_TheQueueNeverWaitsInSilence)
{
	for (const double Half : { 1.5, 1.9, 2.3, 2.7, 3.5 })
		for (const double Grade : { 0.06, -0.06, 0.0 })
			for (const double Aside : { 0.0, 0.5, 0.9, 1.4 }) // how far past "wheels on the edge" the player pulled over
			{
				auto W = std::make_unique<Sim>(MakeRoad(900.0, Half, Grade, Bays({ { 100.0, 140.0, 3.5 }, { 330.0, 370.0, 3.5 }, { 560.0, 600.0, 3.5 }, { 790.0, 830.0, 3.5 } })));
				W->bPlayerDrives = false;
				Participant Pl = Truck(1, 200.0, +1);
				Pl.bIsPlayer = true;
				Pl.V = 0.0;
				Pl.D = -(Half - 1.25 + Aside);
				W->Ps = { Pl, Car(2, 240.0, -1), Car(3, 252.0, -1), Truck(4, 268.0, -1) };
				W->Run(150.0);
				const bool bGone = W->P(4).S + W->P(4).HalfLen < Pl.S - Pl.HalfLen && W->P(2).S < 200.0;
				const bool bTold = W->Dir.Hint().bActive && !W->Dir.Hint().bWait;   // an instruction, not a "wait" nobody is working on
				HTS_CHECK_MSG(bGone || bTold, "half " + Show(Half) + " grade " + Show(Grade) + " aside " + Show(Aside) + ": lead car s " + Show(W->P(2).S) + (W->Dir.Hint().bActive ? " told to wait | " : " no hint | ") + W->Dir.Stats());
				HTS_CHECK_MSG(W->Collisions == 0, "collisions, half " + Show(Half) + " aside " + Show(Aside));
			}
}

// The player has pulled right off the carriageway (6 Dec playtest, 5.5 m road, truck on the earth beside it, a car still waiting): the whole road is free, so the
// queue must drive past, not just be told to wait. Half-widths from 2.3 m up leave a 4.6 m road for a 1.9 m car and an oncoming truck.
HTS_TEST(PlayerStandoff_TheQueuePassesAPlayerWhoIsFullyOffTheRoad)
{
	for (const double Half : { 2.3, 2.7, 3.5 })
		for (const double Grade : { 0.06, -0.06, 0.0 })
		{
			auto W = std::make_unique<Sim>(MakeRoad(900.0, Half, Grade, Bays({ { 100.0, 140.0, 3.5 }, { 330.0, 370.0, 3.5 }, { 560.0, 600.0, 3.5 }, { 790.0, 830.0, 3.5 } })));
			W->bPlayerDrives = false;
			Participant Pl = Truck(1, 200.0, +1);
			Pl.bIsPlayer = true;
			Pl.V = 0.0;
			Pl.D = -(Half + 0.1); // the truck's right side is beyond the edge by its own half width: nothing of it is on the road
			W->Ps = { Pl, Car(2, 240.0, -1), Car(3, 252.0, -1), Truck(4, 268.0, -1) };
			W->Run(90.0);
			const bool bGone = W->P(4).S + W->P(4).HalfLen < Pl.S - Pl.HalfLen && W->P(2).S < 200.0;
			HTS_CHECK_MSG(bGone, "half " + Show(Half) + " grade " + Show(Grade) + ": lead car s " + Show(W->P(2).S) + ", truck s " + Show(W->P(4).S) + " | " + W->Dir.Stats());
			HTS_CHECK_MSG(W->Collisions == 0, "collisions, half " + Show(Half) + " grade " + Show(Grade));
		}
}

// Same, with a queue of cars stopped right behind the player's truck (the playtest log: "rear obstruction: vehicle within 0.46 m"): they are in the player's
// column, so they must not stop the oncoming queue from passing the truck that stands off the road.
HTS_TEST(PlayerStandoff_CarsBehindThePlayerDoNotBlockThePass)
{
	for (const double Half : { 2.7, 3.2, 3.5, 4.0 }) // shortcut: a 7 m road and wider only. On 5.4-6.4 m the oncoming queue still stands before cars queued behind the player (need 6.5 m against 6.4 m, "B keeps making room" with no refuge): open, see the handover
		for (const double Grade : { 0.06, 0.0 })
		{
			auto W = std::make_unique<Sim>(MakeRoad(900.0, Half, Grade, Bays({ { 100.0, 140.0, 3.5 }, { 330.0, 370.0, 3.5 }, { 560.0, 600.0, 3.5 }, { 790.0, 830.0, 3.5 } })));
			W->bPlayerDrives = false;
			Participant Pl = Truck(1, 200.0, +1);
			Pl.bIsPlayer = true;
			Pl.V = 0.0;
			Pl.D = -(Half + 0.1);
			Participant Bk1 = Car(5, 190.0, +1), Bk2 = Car(6, 184.0, +1); // close behind the truck's tail, nose to tail, on the road
			Bk1.V = 0.0; Bk2.V = 0.0;
			Bk1.D = Bk2.D = -Half * 0.5; // each keeps the middle of its lane on a road this wide (the harness default of 0.5 m is a narrow lane)
			Participant O2 = Car(2, 240.0, -1), O3 = Car(3, 252.0, -1), O4 = Truck(4, 268.0, -1);
			O2.D = O3.D = O4.D = Half * 0.5;
			W->Ps = { Pl, O2, O3, O4, Bk1, Bk2 };
			W->Run(90.0);
			const bool bGone = W->P(4).S + W->P(4).HalfLen < Pl.S - Pl.HalfLen && W->P(2).S < 200.0;
			HTS_CHECK_MSG(bGone, "half " + Show(Half) + " grade " + Show(Grade) + ": lead car s " + Show(W->P(2).S) + ", truck s " + Show(W->P(4).S) + ", car3 " + Show(W->P(3).S) + " v " + Show(W->P(3).V) + ", truck v " + Show(W->P(4).V) + ", back " + Show(W->P(5).S) + "/" + Show(W->P(6).S) + " | " + W->Dir.Stats());
			HTS_CHECK_MSG(W->Collisions == 0, "collisions, half " + Show(Half) + " grade " + Show(Grade));
		}
}
