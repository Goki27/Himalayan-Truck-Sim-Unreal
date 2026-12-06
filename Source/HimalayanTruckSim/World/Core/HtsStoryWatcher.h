// The story watcher: what the truck does each frame (engine, handbrake, speed, gear, horn) becomes the story's trigger events (Docs/Story/TRIGGERS.md, the "veh." rows), once per change.
// Plain C++ (Tests/WorldCore, Test_StoryWatcher.cpp); UHtsStorySubsystem samples the pawn and feeds the events to HtsStory::Player.
#pragma once

#include <cmath>
#include <vector>

#include "World/Core/HtsStoryPlayer.h"

namespace HtsStory
{
	struct Sample
	{
		bool bEngineOn = false, bCranking = false, bParkBrake = true;
		double SpeedKmh = 0.0;
		int Gear = 0;
		int HornBlasts = 0;   // a counter that only goes up
	};

	class Watcher
	{
	public:
		/** The speeds (km/h) the story waits for ("veh.speed.above"); read them from the entries' args. */
		std::vector<double> SpeedUp;

		/** A new job starts: "first movement" and "first gear" count again. */
		void NewJob() { bMovedSaid = bGearSaid = false; }

		std::vector<Event> Update(const Sample& S)
		{
			std::vector<Event> Out;
			const auto Add = [&Out](const char* T) { Event E; E.Trigger = T; Out.push_back(E); };
			const bool bOff = !S.bEngineOn && !S.bCranking;
			if (!bHave)
			{
				if (bOff) Add("veh.engine.off");
			}
			else
			{
				if (bOff && !bWasOff) Add("veh.engine.off");
				if (S.bCranking && !bWasCranking) Add("veh.engine.cranking");
				if (S.bEngineOn && !bWasOn) Add("veh.engine.running");
				if (!S.bParkBrake && bWasPark) Add("veh.parkbrake.off");
				if (S.bParkBrake && !bWasPark) Add("veh.parkbrake.on");
			}
			if (S.Gear == 1 && S.bEngineOn && !bGearSaid) { bGearSaid = true; Add("veh.gear.first"); }
			const bool bSane = std::isfinite(S.SpeedKmh) && S.SpeedKmh >= 0.0 && S.SpeedKmh < 500.0;
			if (bSane)
			{
				if (S.SpeedKmh > 0.5 && !bMovedSaid) { bMovedSaid = true; Add("veh.moving.first"); }
				for (const double T : SpeedUp)
					if (bHave && PrevSpeed < T && S.SpeedKmh >= T) { Event E; E.Trigger = "veh.speed.above"; E.Args["kmh"] = T; Out.push_back(E); }
				PrevSpeed = S.SpeedKmh;
			}
			if (bHave && S.HornBlasts > PrevHorn) Add("veh.horn.blast");
			PrevHorn = S.HornBlasts;
			bWasOff = bOff; bWasCranking = S.bCranking; bWasOn = S.bEngineOn; bWasPark = S.bParkBrake; bHave = true;
			return Out;
		}

	private:
		bool bHave = false, bWasOff = false, bWasCranking = false, bWasOn = false, bWasPark = true, bMovedSaid = false, bGearSaid = false;
		double PrevSpeed = 0.0;
		int PrevHorn = 0;
	};
}
