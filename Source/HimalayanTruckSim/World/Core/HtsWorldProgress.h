// Progress of a career and the rules that open regions and start areas (Data/World/progress_rules.json). No Unreal types.
// A rule is a list of stat minimums that must all hold (reputation, licence level, money ...); regions and start areas name the rule that opens them ("open" has no requirement).
// Once a region or area is open it stays open (the id is remembered in the progress), whatever the stats do later. The career code feeds the stats; nothing here is hard-coded to a number.
#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "World/Core/HtsWorldData.h"

namespace HtsWorld
{
	struct StatDef
	{
		std::string Id, Label, Unit;
		double Start = 0.0;   // value in a new career
	};

	struct Requirement
	{
		std::string Stat;
		double Min = 0.0;
	};

	struct Rule
	{
		std::string Id;
		std::vector<Requirement> All;   // every one must hold; empty = open from the start
	};

	/** What a career has reached and chosen. Saved as one JSON text (UHtsProgressSave keeps it). */
	struct ProgressState
	{
		static constexpr int CurrentVersion = 1;

		int Version = CurrentVersion;
		std::map<std::string, double> Stats;
		std::vector<std::string> Unlocked;   // ids of regions and start areas that are open for good
		std::string SelectedStart;           // start area id, empty until the player has chosen
		std::string CurrentRegion;           // region id of the level the player drives in
		bool bHasLastPosition = false;
		std::string LastRegion;
		std::string LastLevel;               // the start area's own level (StartArea::Map) the position was taken on, empty = the region's
		double LastX = 0.0, LastY = 0.0, LastZ = 0.0, LastYawDeg = 0.0;   // game metres and degrees in the frame of LastRegion

		bool IsUnlocked(std::string_view Id) const;
		/** True when the id was not in the list yet. */
		bool AddUnlocked(std::string_view Id);
		double Stat(std::string_view Id) const;

		std::string ToJson() const;
		/** Reads a save. Unknown members are ignored and missing ones keep their defaults; false (and Out untouched) when the text is not a progress. */
		static bool FromJson(std::string_view Text, ProgressState& Out, std::string& Error);
	};

	bool operator==(const ProgressState& A, const ProgressState& B);

	class RuleBook
	{
	public:
		std::vector<StatDef> Stats;
		std::vector<Rule> Rules;

		/** progress_rules.json. False with Error when the file is unusable (bad JSON, a rule that names an unknown stat, a repeated id). */
		bool Load(std::string_view Text, std::string& Error);
		const Rule* Find(std::string_view Id) const;
		const StatDef* FindStat(std::string_view Id) const;
		/** A new career: every stat at its start value, nothing chosen. */
		ProgressState NewState() const;
	};

	/** True when every requirement of the rule holds for the stats of the progress. */
	bool RuleMet(const Rule& R, const ProgressState& S);
	/** "Reputation 150 (you have 20), Licence level 2 (you have 1)": only the requirements that are not met yet; empty when the rule is met. */
	std::string DescribeMissing(const Rule& R, const RuleBook& Book, const ProgressState& S);
	/** Problems of the world data against the rules (empty = fine): a region or area that names a rule that does not exist. */
	std::vector<std::string> ValidateRules(const WorldMap& World, const RuleBook& Book);

	struct UnlockStatus
	{
		bool bUnlocked = false;   // the rules (or an earlier unlock) open it
		bool bAvailable = false;  // unlocked and the map of its region exists: it can be chosen
		std::string Why;          // for the player when it is not available: what is missing
	};

	UnlockStatus RegionStatus(const WorldMap& World, const RuleBook& Book, const ProgressState& S, int RegionIndex);
	/** An area is open when its region is and its own rule is met. */
	UnlockStatus AreaStatus(const WorldMap& World, const RuleBook& Book, const ProgressState& S, int AreaIndex);
	/** Remembers every region and area that the rules open now; returns the ids that are new. */
	std::vector<std::string> RefreshUnlocks(const WorldMap& World, const RuleBook& Book, ProgressState& S);
}
