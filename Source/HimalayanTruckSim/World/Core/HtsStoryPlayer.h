// The story player: the dialogue files of Data/Story (Docs/Story/STORY_DATA_SPEC.md, TRIGGERS.md) in, the lines to speak out. Plain C++ (Tests/WorldCore, Test_StoryPlayer.cpp);
// the pawn reports triggers, the HUD shows the subtitle, the voice player plays Data/AudioVoice/<id>.wav.
//
// An entry has a trigger name with arguments; an event of that trigger speaks it when every argument of the entry equals the one of the event (numbers and texts), every condition
// holds, it has not been spoken yet (once) and its cooldown is over. A condition is a short string, a leading "!" negates it. "speed:<a>-<b>" is a range of km/h read from the state;
// every other condition ("mission:M01:active", "passenger:ustad", "flag:x", "time:night", "gearbox:manual") is true when the game put it into State.Truths. Entries come back in file
// order; of several entries of one group only the first that passes is spoken (variants of one greeting).
#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

namespace HtsStory
{
	struct Entry
	{
		std::string Id, Mission, Speaker, Channel, Trigger, TextHi, TextEn, Group;
		std::map<std::string, std::string> Args;   // numbers are kept as the shortest text that reads back
		std::vector<std::string> Conditions, Tags;
		bool bOnce = false;
		double CooldownS = 0.0;
	};

	struct Event
	{
		std::string Trigger;
		std::map<std::string, double> Args;        // distance_m, kmh, index ...
		std::map<std::string, std::string> TextArgs;   // id, place ...
	};

	struct State
	{
		std::set<std::string> Truths;
		double SpeedKmh = 0.0;
	};

	class Player
	{
	public:
		/** Adds the entries of one file. False when the file is not usable (the reason in Problems); a condition the player cannot read is a problem too, but the file still loads (that line never plays). */
		bool Load(const std::string& Text, std::vector<std::string>& Problems);

		/** The lines spoken by this event now; they count as played. */
		std::vector<const Entry*> OnEvent(const Event& E, const State& S);

		/** Game time moves on (seconds): cooldowns run. */
		void Tick(double DeltaS) { Now += DeltaS; }
		bool HasPlayed(const std::string& Id) const { return Played.count(Id) != 0; }
		void ResetPlayed() { Played.clear(); LastAt.clear(); }
		size_t Count() const { return Entries.size(); }
		const Entry* Find(const std::string& Id) const;

	private:
		std::vector<Entry> Entries;
		std::set<std::string> Played;
		std::map<std::string, double> LastAt;
		double Now = 0.0;
	};
}
