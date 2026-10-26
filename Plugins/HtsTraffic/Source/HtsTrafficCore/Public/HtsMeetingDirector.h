#pragma once

// MeetingDirector: decides how two lines of traffic facing each other on a narrow hill road get past. It looks at the WHOLE
// meeting - both columns, the road and the verge between them (PassingPlaces), every spot ahead and behind - and picks the
// cheapest way through:
//   - squeeze: each hugs its left, the one with a usable verge goes onto the dirt (the cliff side never), or
//   - one column makes room: pulls ahead into spots before the meeting, or the whole line reverses together (last vehicle
//     first), each vehicle to a spot where the other line gets past it.
// The uphill rule is the tie-breaker (the column with right of way only moves when that is clearly cheaper); the player is
// treated like any other driver until he blocks everybody, then the AI gives way (and the HUD can ask him to back up). A meeting
// stays alive across ticks (the decision does not flip), progress is measured, and when nothing moves an escalation ladder
// climbs: honk -> tighter squeeze -> the other side gives way -> crawl through -> respawn out of sight. A watchdog catches
// "A waits for B, B waits for A".
// Pure logic: no scene objects. The manager feeds Participants each tick, each vehicle reads PlanFor(id) and executes the role
// with its own speed and steering code. Port of the first brain's director, with its 31 cases in Tests/Test_Meeting.cpp.

#include "HtsPassingPlaces.h"

#include <functional>
#include <map>
#include <unordered_map>
#include <unordered_set>

namespace Hts
{
	enum class BrainRole : uint8_t
	{
		None,          // not in a meeting: drive normally
		Pass,          // go: the other side makes room (StopAtS = hold line while they are still moving, SpeedCap near them)
		Squeeze,       // both get past at walking pace on the lines given (DTarget), verge included
		Crawl,         // last resort squeeze: minimum clearance, crawling speed
		PullAhead,     // drive on to TargetS (a spot where the other line passes you) and wait there
		Reverse,       // back up to TargetS; SpeedCap 0 while the vehicle behind has not yet made room
		Wait,          // parked at the spot: stay until the meeting is over
		Hold,          // stand-off: stop at StopAtS (short of the other vehicle) and wait
		PlayerReverse, // the player: he should back up to TargetS (HUD hint); AI vehicles behind him get Reverse
		Respawn,       // nothing works and nobody can see this vehicle: remove it and respawn elsewhere
		PhaseThrough,  // nothing works and the vehicle is in view: it drives on through the other column (the world takes it out of everybody's way for a stretch)
	};
	const char* ToString(BrainRole Role);

	/** A road user as the director sees it (built by the manager each tick). */
	struct Participant
	{
		int Id = 0;
		int Road = -1;      // road id (the key the places function understands); negative = on no road
		double S = 0.0, D = 0.0, V = 0.0; // V: speed along Dir (negative = reversing)
		int Dir = 1;        // +1 with the road, -1 against it
		double HalfLen = 0.0, HalfWidth = 0.0;
		bool bIsPlayer = false, bHeavy = false, bTwoWheeler = false, bVisible = false, bWaitingForOther = false;
		bool bPushy = false;       // a driver who does not give way (Quirk::NoYield): he takes the road, the other column makes room
		bool bDefersToBig = false; // a courteous driver of a small vehicle: waves a bus, truck or the player's truck through even with the law on his side
		bool bFlashing = false;    // the player, flashing his headlights at the meeting ("I am coming through"): a courteous AI lead yields at once

		double Width() const { return HalfWidth * 2.0; }
		/** Position along my own direction (ahead = larger). */
		double U() const { return S * Dir; }
	};

	struct Plan
	{
		BrainRole Role = BrainRole::None;
		double TargetS = NoValue;  // PullAhead / Reverse / PlayerReverse: the spot
		double DTarget = NoValue;  // sideways line to hold (NaN = the driver's own choice)
		double StopAtS = NoValue;  // Pass / Hold: do not let the front pass this s (NaN = none)
		double SpeedCap = Unlimited; // m/s (Unlimited = none; 0 = stand still)
		/// The gap the director plans to leave between two passing vehicles (it shrinks as the meeting escalates, halves for two-wheelers). The driver's own
		/// "keep clear of his actual band" rule uses it, so the two never disagree about whether a squeeze fits. NaN = not in a meeting.
		double Clearance = NoValue;
		int Stage = 0;
		int Meeting = 0;
		bool bHonk = false;
		std::string Why;
	};

	struct MeetingParams
	{
		/** Oncoming vehicles closer than this (bumper to bumper) start a meeting. */
		double Horizon = 120.0;
		/** Same-direction vehicles closer than this behind a lead belong to its column. */
		double ColumnGap = 25.0;
		/** A stopped or crawling vehicle this far behind the line still belongs to it (queued). */
		double QueuedGap = 120.0;
		/** Gap left between two vehicles passing each other (half of it when one is a two-wheeler). */
		double Clearance = 0.5;
		/** Gap when the player is one of the two: a human does not thread a 50 cm slot, and his mirrors are not in his outline. */
		double PlayerClearance = 0.6;
		/** How far inside the road edge a vehicle keeps its wheels (bikes and crawling: 0.05). */
		double EdgeMargin = 0.15;
		double MaxReverse = 400.0, MaxAhead = 150.0;
		/** The passing line holds this far short of a vehicle that is still making room. */
		double HoldGap = 8.0;
		/** Bumper gap between the spots of one column. */
		double SpotSpacing = 3.0;
		/** A vehicle backs up only while at least this much is free behind it (must be less than SpotSpacing). */
		double ReverseRoom = 2.0;
		/** A metre reversed costs this many metres driven forward. */
		double ReverseCost = 3.0;
		/** Braking a driver plans with when he is given a spot, m/s2: a moving vehicle rolls on this far before it can stand. */
		double PlanBrake = 2.0;
		/** The column with right of way moves only when the other side's cost is more than this many times its own (+ TieBand). */
		double PriorityCost = 3.0;
		double TieBand = 20.0;
		/** Extra cost when the player himself would have to move (we prefer the AI to). */
		double PlayerCost = 1.5;
		bool bUphillRightOfWay = true;
		/** Seconds without progress before stage 1..5: honk, tighter, swap sides, crawl, respawn. */
		double StageAfter[5] = { 4.0, 8.0, 15.0, 40.0, 90.0 };
		/** Seconds without progress after which a stand-off that both sides stand in view of is ended by one column going through the other (PhaseThrough). */
		double PhaseAfter = 60.0;
		// D47 (2026-10-24): PassSpeedNearParked was 15 km/h -- faster than SqueezeSpeed (12) and CrawlSpeed (4), even though
		// this is the ONLY speed FitsPlans::Assign's passing column ever gets once a yield was genuinely needed (FitsPlans's
		// own comfortable "fits" case uses no cap at all; this one only fires after that already failed), and despite its own
		// comment above ("passes it at walking pace"). At 15 km/h the margin between PassLine's own max-tuck line and the
		// driver's independent lateral-clearance check can be too close to react to in time on an exceptionally narrow
		// stretch -- a genuine contact (see DECISIONS.md). Walking pace, literally: ~6 km/h.
		double SqueezeSpeed = 12.0 / 3.6, CrawlSpeed = 4.0 / 3.6, PassSpeedNearParked = 6.0 / 3.6;
		/** Build the human-readable reasons (Plan::Why, Meeting::Why). Off in shipping builds: it only costs time. */
		bool bExplain = true;
	};

	class MeetingDirector
	{
	public:
		struct Meeting
		{
			int Id = 0;
			int Road = -1;
			int LeadA = 0, LeadB = 0; // A drives +1 (lower s), B drives -1
			std::vector<int> ColA, ColB;
			int Yielding = -1;        // 0 = column A makes room, 1 = B, -1 = nobody (fits, or nobody can)
			bool bBackward = false, bFits = false, bSwapWanted = false, bRespawned = false, bPhased = false;
			int Stage = 0, Swaps = 0;
			double Started = 0.0, LastProgress = 0.0, Metric = Unlimited, NextPlan = 0.0;
			std::unordered_map<int, double> Targets;
			double Gap = 0.0, Width = 0.0, Need = 0.0;
			std::string Why;

			bool Has(int Id2) const;
		};

		using PlacesFn = std::function<const PassingPlaces*(int RoadId)>;

		MeetingParams Params;

		/** One tick: reads every participant, keeps the meetings that are running, starts new ones, and makes a Plan for each member. */
		void Step(const std::vector<Participant>& All, const PlacesFn& PlacesOf, double Time);

		/** The plan of a participant this tick (Role None when it is in no meeting). */
		const Plan& PlanFor(int Id) const;
		const std::unordered_map<int, Plan>& Plans() const { return PlanMap; }
		const std::vector<Meeting>& Meetings() const { return MeetingList; }
		int Resolved() const { return ResolvedCount; }
		int Swaps() const { return SwapCount; }
		int Respawns() const { return RespawnCount; }
		/** Stand-offs in view that were ended by one column going through the other. */
		int PhaseThroughs() const { return PhaseCount; }
		/** Participants the last Step ignored because their numbers made no sense (not finite, Dir not +1 or -1, a repeated id). */
		int SkippedLastStep() const { return Skipped; }
		/** QA line for panels and tests. */
		std::string Stats() const;

	private:
		bool ElectLeads(Meeting& M) const;
		void BuildColumns(const std::vector<Participant>& List, const Participant& A, const Participant& B, Meeting& M);
		bool Done() const;
		void Run(Meeting& M, const PassingPlaces& PP, double Time);
		bool AllParked(const Meeting& M, const PassingPlaces& PP) const;
		bool IsParked(const Participant& P, double T, const PassingPlaces& PP, double Margin) const;
		double FitsPlans(Meeting& M, const PassingPlaces& PP, double WA, double WB, double HlA, double HlB, double Clear, double Margin);
		double SqueezeLine(const PassingPlaces& PP, const Participant& P, double OtherW, double OtherHl, double Clear, double Margin) const;
		double YieldPlans(Meeting& M, const PassingPlaces& PP, double WA, double WB, double HlA, double HlB, double Clear, double Margin, const Participant& A, const Participant& B,
			double Time);
		double ParkedLine(const PassingPlaces& PP, const Participant& P, double Spot, double Margin) const;
		double PassLine(const PassingPlaces& PP, const Participant& P, const std::vector<Participant>& Y, const Meeting& M, double Clear, double Margin) const;
		double HoldPlans(Meeting& M, const PassingPlaces& PP, const Participant& A, const Participant& B, double Clear, double Margin);
		void RespawnPlans(Meeting& M, const Participant& A, const Participant& B, const PassingPlaces& PP);
		void PhasePlans(Meeting& M, const Participant& A, const Participant& B, const PassingPlaces& PP);
		bool Assign(const std::vector<Participant>& Col, bool bBackward, const Participant& Other, const PassingPlaces& PP, double MaxRev, double BehindS, double WOther, double HlOther,
			double Extra, const std::unordered_map<int, double>& Existing, int Stage, double& OutCost, std::unordered_map<int, double>& Result, std::string& OutWhy) const;
		bool FindBehind(const PassingPlaces& PP, const Participant& P, double BehindS, double HlOther, double Need, double MaxRev, double& OutSpot) const;
		static double PlayerTuck(const Participant& P) { return P.HalfWidth - P.Dir * P.D; }
		/** 0 = column A has right of way, 1 = B; OutWhy (optional) says why, with the letter of the side it is about ("B pushes through ...", "A waves ...");
		 *  OutReason (optional): 0 the law, 1 a pusher takes it, 2 a courteous driver waves the other through. */
		int Priority(const Participant& A, const Participant& B, const Road& TheRoad, std::string* OutWhy = nullptr, int* OutReason = nullptr) const;
		static void CopyTargets(const std::unordered_map<int, double>& From, std::unordered_map<int, double>& To);

		std::unordered_map<int, Plan> PlanMap;
		std::vector<Meeting> MeetingList;
		int ResolvedCount = 0, SwapCount = 0, RespawnCount = 0, PhaseCount = 0, Skipped = 0;
		int NextId = 1;
		double PlayerFlashAt = -1.0e9; // when the player last flashed his headlights (Participant::bFlashing is an edge; a flash counts for a few seconds)

		// scratch
		std::map<int, std::vector<Participant>> ByRoad;
		std::unordered_map<int, Participant> ById;
		std::unordered_set<int> Taken;
		std::vector<Participant> ColA, ColB;
		std::unordered_map<int, double> TmpTargets, BestTargets, NoTargets;
		std::vector<std::pair<Participant, double>> Unparked;
		double BehindA = NoValue, BehindB = NoValue; // near bumper of the first body behind each column (NaN = none)
		bool bSettled = false;
		double PlayerEdgeForA = NoValue, PlayerEdgeForB = NoValue; // the player's edge on the other column's side (NaN = no player there)
		Participant PlayerAll;
		bool bHasPlayerAll = false;
	};

	/** printf into a std::string. */
	std::string Fmt(const char* Format, ...);
}
