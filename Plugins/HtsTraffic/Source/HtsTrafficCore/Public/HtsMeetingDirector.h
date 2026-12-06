#pragma once

// MeetingDirector: decides how two lines of traffic facing each other on a narrow hill road get past. Since Phase 3 (30 Oct 2026) the decision is the
// state-based negotiation of HtsNegotiation (one Negotiator per road): both swept envelopes against the actual width, real refuges only, reverse
// only when the planner proves it, the documented right-of-way order (Docs/TRAFFIC_RIGHT_OF_WAY.md), release only when the room is verified, Blocked
// with logged reasons. The director keeps its interface (Participants in, a Plan per vehicle out, read by HtsDriver through DriverEnv::Director) and
// translates the negotiation's commands into the roles the drivers execute. Nothing is respawned and nobody drives through anybody any more: the old
// escalation ladder (tighter squeeze, crawl, respawn, phase-through) is retired (defects T-01..T-03 of the Phase 3 audit).
// Pure logic: no scene objects.

#include "HtsNegotiation.h"
#include "HtsPassingPlaces.h"

#include <functional>
#include <map>
#include <unordered_map>

namespace Hts
{
	enum class BrainRole : uint8_t
	{
		None,          // not in a meeting: drive normally
		Pass,          // go: the other side makes room, or both fit (SpeedCap by the spare width, DTarget the passing line)
		Squeeze,       // (retired: no longer produced; kept so recorded logs and old saves still name it)
		Crawl,         // (retired)
		PullAhead,     // drive on to TargetS (a refuge where the other line passes you), tuck in to DTarget and wait there
		Reverse,       // back up to TargetS along DTarget at SpeedCap; SpeedCap 0 = not yet
		Wait,          // parked in the refuge: stay until the meeting is over
		Hold,          // stop at StopAtS (short of the other vehicle, never on a no-stopping stretch) and wait
		PlayerReverse, // (not produced by the negotiation: the player is never commanded; kept for the HUD hint)
		Respawn,       // (retired: never produced)
		PhaseThrough,  // (retired: never produced)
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
		/** The vehicle's envelope (geometry, mass, brakes). Null: one is made from the class flags and the size above. */
		const VehicleEnvelope* Env = nullptr;
		bool bIsPlayer = false, bHeavy = false, bTwoWheeler = false, bVisible = false, bWaitingForOther = false;
		bool bPushy = false;       // (not used by the negotiation: a driver's habit does not change who physically can make room)
		bool bDefersToBig = false; // (not used by the negotiation)
		bool bFlashing = false;    // (not used by the negotiation)

		double Width() const { return HalfWidth * 2.0; }
		/** Position along my own direction (ahead = larger). */
		double U() const { return S * Dir; }
	};

	struct Plan
	{
		BrainRole Role = BrainRole::None;
		double TargetS = NoValue;  // PullAhead / Reverse: the spot (middle of the body)
		double DTarget = NoValue;  // sideways line to hold (NaN = the driver's own choice)
		double StopAtS = NoValue;  // Hold: the front must not pass this s (NaN = none)
		double SpeedCap = Unlimited; // m/s (Unlimited = none; 0 = stand still)
		/// The gap kept to the other vehicle while passing, by speed (HtsNegotiation::PassingClearance). NaN = not in a meeting.
		double Clearance = NoValue;
		int Stage = 0;
		int Meeting = 0;
		bool bHonk = false;
		bool bBlocked = false;     // no feasible manoeuvre for anybody: standing, logged; the world may take it out only where nobody sees it
		std::string Why;
	};

	struct MeetingParams
	{
		/** The negotiation's own parameters (margins, horizons, reversing limits, section reservation). */
		NegParams Negotiation;
		/** Absolute tyre-road friction the negotiation plans with (dry asphalt 0.8; the world sets it from the weather). */
		double Mu = 0.8;
		/** Build the human-readable reasons (Plan::Why, Meeting::Why). */
		bool bExplain = true;
		/** Retired with the phase-through (no effect); removed with the test port. */
		double PhaseAfter = 60.0;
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
			bool bBackward = false, bFits = false, bBlocked = false;
			int Replans = 0;
			int Stage = 0, Swaps = 0; // (the retired escalation ladder: always 0)
			double Started = 0.0;
			std::unordered_map<int, double> Targets;
			double Gap = 0.0;         // bumper to bumper between the leads
			double Width = 0.0, Need = 0.0, Margin = 0.0; // narrowest width, what both need there, the difference (the fit check)
			std::string Why;

			bool Has(int Id2) const;
		};

		using PlacesFn = std::function<const PassingPlaces*(int RoadId)>;

		MeetingParams Params;

		/** One tick: every participant, road by road, through that road's negotiation; a Plan for each vehicle in a meeting. */
		void Step(const std::vector<Participant>& All, const PlacesFn& PlacesOf, double Time);

		/** The plan of a participant this tick (Role None when it is in no meeting). */
		const Plan& PlanFor(int Id) const;
		const std::unordered_map<int, Plan>& Plans() const { return PlanMap; }
		const std::vector<Meeting>& Meetings() const { return MeetingList; }
		/** The HUD's hint for the player (PlayerReverse): a meeting nobody the AI commands can solve, which he can by moving his truck to a refuge. */
		struct PlayerHint
		{
			bool bActive = false;
			int Meeting = 0, Road = -1;
			double TargetS = NoValue; // where the middle of his truck has to go, on Road
			bool bReverse = false;    // he backs up to it (else he pulls ahead into it)
			double Distance = 0.0;    // how far, metres along the road
			bool bBlocked = false;    // nobody can make room and no passing place is in reach: the player is told so (back up wherever it is wide enough)
			bool bWait = false;       // nothing to move: the other side is making room for him, he waits (no TargetS)
			bool bOtherHeavy = false, bOtherBus = false, bOtherTwoWheeler = false; // what is coming, for the prompt's words
			std::string Why;
		};
		const PlayerHint& Hint() const { return HintNow; }
		/** Meetings that ended with everybody past each other. */
		int Resolved() const { return ResolvedCount; }
		/** Re-plans that changed nothing about who makes room (the negotiation latches its decision): kept for the panels, always 0. */
		int Swaps() const { return 0; }
		/** Retired: always 0. */
		int Respawns() const { return 0; }
		/** Retired: always 0. */
		int PhaseThroughs() const { return 0; }
		/** Meetings that ended in Blocked at least once. */
		int Blocks() const { return BlockedCount; }
		/** Participants the last Step ignored because their numbers made no sense (not finite, Dir not +1 or -1, a repeated id). */
		int SkippedLastStep() const { return Skipped; }
		/** The latest state changes of the negotiation (at most 256), oldest first: for logs and panels. */
		const std::vector<NegEvent>& RecentEvents() const { return Recent; }
		/** QA line for panels and tests. */
		std::string Stats() const;

	private:
		Plan ToPlan(const Corridor& C, const Negotiator& N, const NegAgent& A) const;

		std::map<int, Negotiator> Negotiators;              // per road
		std::unordered_map<int, VehicleEnvelope> MadeEnvs;  // envelopes made from size for participants that bring none
		std::unordered_map<int, Plan> PlanMap;
		std::vector<Meeting> MeetingList;
		std::vector<NegEvent> Recent;
		int ResolvedCount = 0, BlockedCount = 0, Skipped = 0;
		PlayerHint HintNow;
		int NextMeetingId = 1; // one counter for the meetings of every road (Negotiator::IdSource)
	};

	/** An envelope for a vehicle known only by its size and class flags: the class preset scaled to that length and width. */
	VehicleEnvelope EnvelopeFromSize(double Length, double Width, bool bHeavy, bool bTwoWheeler);

	/** printf into a std::string. */
	std::string Fmt(const char* Format, ...);
}
