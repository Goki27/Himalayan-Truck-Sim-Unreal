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
