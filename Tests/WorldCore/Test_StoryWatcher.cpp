// The story watcher (World/Core/HtsStoryWatcher.h): turns what the truck does each frame (engine, brake, speed, horn) into the story's trigger events, once per change.
#include "HtsTest.h"

#include <cmath>
#include <string>
#include <vector>

#include "World/Core/HtsStoryWatcher.h"

using namespace HtsStory;

namespace
{
	bool Has(const std::vector<Event>& V, const char* T) { for (const Event& E : V) if (E.Trigger == T) return true; return false; }
	Sample Standing() { Sample S; S.bEngineOn = false; S.bCranking = false; S.bParkBrake = true; S.SpeedKmh = 0.0; S.Gear = 0; S.HornBlasts = 0; return S; }
}

HTS_TEST(Watcher_TheTruckStartsWithTheEngineOffAndTheStoryHearsItOnce)
{
	Watcher W; Sample S = Standing();
	HTS_CHECK(Has(W.Update(S), "veh.engine.off"));
	HTS_CHECK(!Has(W.Update(S), "veh.engine.off"));                  // not every frame
}

HTS_TEST(Watcher_TheStarterTheCatchAndTheBrakeAreEdges)
{
	Watcher W; Sample S = Standing(); W.Update(S);
	S.bCranking = true;           HTS_CHECK(Has(W.Update(S), "veh.engine.cranking"));
	S.bCranking = false; S.bEngineOn = true; HTS_CHECK(Has(W.Update(S), "veh.engine.running"));
	S.bParkBrake = false;         HTS_CHECK(Has(W.Update(S), "veh.parkbrake.off"));
	S.bParkBrake = true;          HTS_CHECK(Has(W.Update(S), "veh.parkbrake.on"));
	S.bEngineOn = false;          HTS_CHECK(Has(W.Update(S), "veh.engine.off"));      // switched off again: said again
}

HTS_TEST(Watcher_FirstGearIsNotSaidWhileTheEngineIsOffEvenIfAnAutomaticSitsInGear)
{
	Watcher W; Sample S = Standing(); S.Gear = 1; // an automatic is in D at the start
	{ const std::vector<Event> Off = W.Update(S); HTS_CHECK(!Has(Off, "veh.gear.first")); }
	S.bEngineOn = true; const std::vector<Event> On = W.Update(S); HTS_CHECK(Has(On, "veh.gear.first"));        // it is the engine that starts the lesson
}

HTS_TEST(Watcher_FirstMovementAndFirstGearComeOncePerJob)
{
	Watcher W; Sample S = Standing(); S.bEngineOn = true; W.Update(S);
	S.Gear = 1;                   HTS_CHECK(Has(W.Update(S), "veh.gear.first"));
	S.SpeedKmh = 3.0;             HTS_CHECK(Has(W.Update(S), "veh.moving.first"));
	S.SpeedKmh = 0.0; S.Gear = 0; W.Update(S);
	S.SpeedKmh = 4.0; S.Gear = 1; const std::vector<Event> Again = W.Update(S);
	HTS_CHECK(!Has(Again, "veh.moving.first")); HTS_CHECK(!Has(Again, "veh.gear.first"));
	W.NewJob(); S.SpeedKmh = 0.0; S.Gear = 0; W.Update(S);
	S.SpeedKmh = 4.0; S.Gear = 1; HTS_CHECK(Has(W.Update(S), "veh.moving.first"));
}

HTS_TEST(Watcher_SpeedThresholdsFireWhenCrossedUpwardAndHornBlastsEachCount)
{
	Watcher W; W.SpeedUp = { 15.0, 30.0 }; Sample S = Standing(); S.bEngineOn = true; W.Update(S);
	S.SpeedKmh = 14.0; HTS_CHECK(!Has(W.Update(S), "veh.speed.above"));
	S.SpeedKmh = 16.0; const std::vector<Event> A = W.Update(S);
	HTS_REQUIRE(Has(A, "veh.speed.above"));
	for (const Event& E : A) if (E.Trigger == "veh.speed.above") HTS_CHECK_NEAR(E.Args.at("kmh"), 15.0, 1e-9);
	S.SpeedKmh = 35.0; HTS_CHECK(Has(W.Update(S), "veh.speed.above"));                 // 30 crossed (15 already said)
	S.SpeedKmh = 10.0; W.Update(S); S.SpeedKmh = 40.0; HTS_CHECK(Has(W.Update(S), "veh.speed.above"));   // crossing again after dropping
	S.HornBlasts = 1; HTS_CHECK(Has(W.Update(S), "veh.horn.blast"));
	HTS_CHECK(!Has(W.Update(S), "veh.horn.blast"));
	S.HornBlasts = 3; HTS_CHECK(Has(W.Update(S), "veh.horn.blast"));
}

HTS_TEST(Watcher_ANonsenseSampleNeverMakesAnEvent)
{
	Watcher W; Sample S = Standing(); S.bEngineOn = true; W.Update(S);
	S.SpeedKmh = std::nan(""); HTS_CHECK(W.Update(S).empty());
	S.SpeedKmh = -1e9;         HTS_CHECK(W.Update(S).empty());
}
