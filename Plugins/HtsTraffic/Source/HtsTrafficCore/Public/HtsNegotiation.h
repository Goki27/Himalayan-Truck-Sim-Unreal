#pragma once

// Meeting negotiation on a real-width road (directive 29 Oct, Part 3.3-3.5, 3.10; right-of-way model in Docs/TRAFFIC_RIGHT_OF_WAY.md).
// It replaces the defective parts of MeetingDirector (T-01 shrinking clearance, T-02 respawn, T-03 phase-through, T-04 swept cap, T-06 folklore):
//   detect (same road, facing each other, in sight over the terrain) -> assess (full envelopes + swept path of both, actual width, bays) ->
//   pass if both fit, else find each side's options (a refuge ahead it can stop in, or a feasible reverse to one behind) -> choose the yielder by
//   the documented model -> stop positions -> execute -> verify clearance every tick -> resume; recover (re-plan, never teleport, never drive
//   through anyone) or hold as Blocked with the reason. Every state change is logged with its reason; the decision is latched (no oscillation).
// Pure logic: it reads agents (pose, speed, envelope) and writes commands; the vehicles (scenario bodies today, HtsDriver after integration) execute.

#include "HtsManoeuvre.h"

#include <map>
#include <set>
#include <string>
#include <vector>

namespace Hts
{
	enum class NegState : uint8_t
	{
		Drive,   // not in a meeting
		Approach,// a meeting is being assessed: keep to the stop line
		Hold,    // stand short of the other vehicle / the narrow stretch until it is clear
		PullIn,  // drive forward to the refuge and tuck in
		Reverse, // back up along the planned line to the refuge
		Refuge,  // parked in the refuge, waiting for the other to pass
		Pass,    // go past: the other has made room, or both fit
		Recover, // a plan became infeasible: stand while re-planning
		Blocked, // no feasible manoeuvre for anyone: stand, logged, wait for the world to change
	};
	HTSTRAFFICCORE_API const char* ToString(NegState S);

	/** Lateral clearance two vehicles keep when passing, metres, by the passing speed: 0.3 m at walking pace (2 m/s and less, game policy from
	 *  mirror-to-mirror practice) to 1.0 m at 40 km/h (IRC:73 two-lane 7.0 m with two 2.5 m vehicles leaves 2.0 m: ~1.0 m between, 0.5 m to each edge).
	 *  Fixed by the speed, never by how long a meeting has waited. */
	HTSTRAFFICCORE_API double PassingClearance(double V);
	/** The fastest passing speed that a given clearance allows (0 below 0.3 m: no pass). */
	HTSTRAFFICCORE_API double PassingSpeedFor(double Clearance);

	struct NegAgent
	{
		int Id = 0;
		const VehicleEnvelope* Env = nullptr;
		Pose Rear;
		double S = 0.0, D = 0.0; // middle of the body in road coordinates
		int Dir = 1;             // +1 with the road, -1 against it
		double V = 0.0;          // along the heading
		bool bPlayer = false;    // never commanded; the AI treats the player's actual position as fixed
		double Front() const { return S + Dir * (Env != nullptr ? Env->Length() * 0.5 : 0.0); }
		double Back() const { return S - Dir * (Env != nullptr ? Env->Length() * 0.5 : 0.0); }
		double HalfLen() const { return Env != nullptr ? Env->Length() * 0.5 : 0.0; }
	};

	struct NegCommand
	{
		NegState State = NegState::Drive;
		double SpeedCap = Unlimited; // m/s
		double StopAtS = NoValue;    // the front bumper must not pass this s (Hold, Approach, Pass behind a moving yielder)
		double TargetS = NoValue;    // PullIn / Reverse: where the middle of the body ends
		double TargetD = NoValue;    // line: the tucked line in a refuge, the reverse line, the passing line
		int Meeting = 0;
		bool bHonk = false;
		bool bUseRefuges = false;    // Pass: the line may use a bay or wider part on the own side (passing a stopped yielder: "wait opposite a passing place")
		std::string Why;
	};

	struct NegEvent
	{
		double Time = 0.0;
		int Id = 0;
		NegState From = NegState::Drive, To = NegState::Drive;
		std::string Why;
	};

	struct NegParams
	{
		double EdgeMargin = 0.15;     // wheels and body inside a plain edge (game policy, the old EdgeMargin): what is checked
		double TrackAllowance = 0.05; // lines aim this much further in, for the controller's own tracking error (ControlEdgeMargin)
		double DropMargin = 0.30;     // from a drop (game policy)
		/** Past a vehicle that STANDS (|V| < 0.3) the passer's body keeps this from the standing body, and the body keeps `StandingEdgeMargin`
		 *  inside the far edge; its mirrors may hang over the edge (the catalogue's widest mirror overhang is 0.2 m a side), and the two vehicles'
		 *  mirrors keep `StandingMirrorClearance` apart. A moving vehicle keeps the mirror-to-mirror rule (NeedAt). Head decision 2 Nov 2026:
		 *  the producer's parked truck on road 208, and a driver's own rule is `Hw - HalfWidth - 0.1`. */
		double StandingBodyClearance = 0.30;
		double StandingEdgeMargin = 0.10;
		double StandingMirrorClearance = 0.10;
		double RefugeEdgeMargin = 0.50; // a vehicle parked in a refuge keeps this from the edge: room for its overhangs to swing pulling in and out (game policy)
		double BlockMargin = 0.50;    // debris or a broken-down vehicle is passed this far off (game policy)
		double Horizon = 150.0;       // a facing vehicle closer than this (bumper to bumper) and in sight starts a meeting
		double ColumnGap = 25.0;      // same-direction vehicles this close behind a lead belong to its column
		double ComfortSpare = 1.0;    // a fit with this much width to spare needs nothing from anybody: both drive on as usual (the IRC two-lane case)
		double HoldGap = 6.0;         // the passer holds this far short of the yielder's zone
		double SpotGap = 3.0;         // bumper gap between the spots of one column
		double AlertReaction = 1.5;   // s: a driver already in a meeting reacts faster than the 2.5 s design value (game policy)
		double MaxReverseCar = 150.0, MaxReverseHeavy = 100.0; // game policy under Reg 18 ("only as far as needed")
		double MaxReverseRecover = 300.0;                       // in recovery only (Blocked otherwise): game policy
		double ReverseSpeedCar = 1.5, ReverseSpeedHeavy = 1.0;  // walking pace, game policy
		double FlatGrade = 0.02;      // below this the road counts as level for Reg 21 (game policy)
		double TimeRatio = 2.0;       // Reg 21 decides between options of one kind unless one takes more than this many times the other's time (game policy)
		double OppositePenalty = 10.0; // s added to an option whose refuge needs the passer to swing into a passing place on its side: a bay on the own side is preferred (game policy)
		double ProgressTimeout = 30.0;// s without progress -> Recover (re-plan)
		int MaxReplans = 3;           // then Blocked (reasons logged), re-checked every BlockedRecheck s
		double BlockedRecheck = 10.0;
		/** Deadlock breaker (head decision 31 Oct 2026: a permanent stand-off is never acceptable). A meeting Blocked this long (s) is planned again with the
		 *  breaker margins below, kept for the rest of that meeting, and the reverse may start from a pose that already overhangs the edge (it retraces the
		 *  way it came, ReverseRequest::bStartOverhang). DESIGN VALUES (no source; real drivers on 1:1 hill roads put the wheels on the edge line and pass
		 *  mirror to mirror at a crawl); risk: a wheel on a crumbling drop edge, mirrors closer than drivers like. */
		double BreakerAfter = 15.0;
		double BreakerEdgeMargin = 0.0, BreakerDropMargin = 0.15, BreakerTrackAllowance = 0.0, BreakerRefugeEdgeMargin = 0.15;
		double BreakerMaxReverse = 400.0;  // m: further back than the recovery limit to the last place two can pass (Reg 18: "as far as reasonably necessary"; design value)
		double BreakerRecheck = 2.0;       // s: a breaker meeting that is still blocked plans again at most this often (each plan simulates reverses that long)
		/** Section reservation (head decision 30 Oct, game policy): two facing vehicles that cannot see each other yet start their meeting anyway when no
		 *  refuge lies between them within this distance, so one of them waits at the last refuge instead of both entering a stretch nobody can pass in. */
		double ReserveHorizon = 400.0;
		bool bReserveSections = true;
	};

	/** The assessment of one meeting (kept for the log and the scenario captures). */
	struct MeetingRecord
	{
		int Id = 0;
		int LeadA = 0, LeadB = 0;               // A drives +1, B -1
		std::vector<int> ColA, ColB;
		double Started = 0.0, Ended = NoValue;
		bool bFits = false;                     // both pass without anyone stopping
		double FitMargin = NoValue;             // width minus need over the stretch (the worst point)
		int YieldSide = -1;                     // 0 = column A makes room, 1 = B, -1 = nobody needs to
		std::string Rule;                       // which rule of the model chose the yielder
		std::string OptionA, OptionB;           // what each side could do (or why not)
		bool bReverse = false;                  // the yielder reverses
		ReverseResult Rev;                      // its plan (when reversing)
		double RefugeS = NoValue;               // the yielder lead's spot
		int Replans = 0;
		bool bBlocked = false;
		bool bReserved = false;                 // started before they could see each other: no refuge between them (section reservation, game policy)
		std::string Outcome;                    // "passed", "blocked: ...", ...
		double MinClearance = Unlimited;        // smallest box-to-box distance while alongside (mirrors counted)
		// the player's hint: nobody else can make room, but he could (the same refuge and reverse rules as for an AI driver): where the middle of his
		// truck has to go and whether he has to back up to get there. 0 = no hint
		int HintPlayer = 0;
		double HintS = NoValue;
		bool bHintReverse = false;
	};

	class Negotiator
	{
	public:
		NegParams Params;
		/** Where meeting ids come from: a director with many corridors gives them one counter, so an id names one meeting of the whole world. */
		int* IdSource = nullptr;

		/** One tick for every agent on this corridor. */
		void Step(const Corridor& C, const std::vector<NegAgent>& Agents, double Time);
		const NegCommand& CommandFor(int Id) const;
		const std::vector<NegEvent>& Events() const { return EventList; }
		const std::vector<MeetingRecord>& Records() const { return RecordList; }
		/** Finished meetings, then the ones still running. */
		std::vector<MeetingRecord> AllRecords() const;
		/** Hands over the events logged since the last call and forgets them (a long session must not grow the log without end). */
		std::vector<NegEvent> TakeEvents();
		/** Forgets the finished meetings (their records were read). */
		void ClearFinished() { RecordList.clear(); }
		/** Agents skipped in the last step (no envelope, numbers not finite, Dir not +-1, repeated id). */
		int Skipped() const { return SkippedCount; }

		// ---- the geometry the decision rests on (public for the tests) ----
		/** Lateral room two vehicles need side by side at s at walking pace: both swept bands on the bend there (mirrors where they meet), the
		 *  clearance and an edge margin each side. Unlimited where one of them cannot take the bend at all. */
		double NeedAt(const Corridor& C, const VehicleEnvelope& A, const VehicleEnvelope& B, double S) const;
		/** Width minus need, worst point over [S0, S1] (negative: they cannot pass there). */
		double StretchMargin(const Corridor& C, const VehicleEnvelope& A, const VehicleEnvelope& B, double S0, double S1, bool bBays = true) const;
		/** Room the yielder Y, standing where it actually stands, leaves for Passer (negative: not enough): the check before a passer is let through. */
		double RoomLeft(const Corridor& C, const NegAgent& Y, const VehicleEnvelope& Passer) const;
		/** Can Passer get past Stopped standing tucked in with the middle of its body at s, facing Dir? Also false where stopping is not allowed. With bPasserBay the passer may swing into a passing place on its own side ("wait opposite"). */
		bool SpotFits(const Corridor& C, const VehicleEnvelope& Stopped, double S, int Dir, const VehicleEnvelope& Passer, double* OutMargin = nullptr, bool bPasserBay = true) const;
		/** The tucked line of a vehicle standing at s facing Dir (its own left edge, bays included, margin kept). */
		double TuckLine(const Corridor& C, const VehicleEnvelope& E, double S, int Dir) const;
		/** The normal driving line: keep left, 0.5 m inside the carriageway's own left edge when there is room (Reg 4(4); no bay, blocks avoided). */
		double DriveLine(const Corridor& C, const VehicleEnvelope& E, double S, int Dir) const;
		/** The passing line: hard against the own edge of the carriageway (no bay), looking ahead so a narrowing is steered for before it comes. */
		double PassLine(const Corridor& C, const VehicleEnvelope& E, double S, int Dir, bool bBays = false) const;

	private:
		/** Line over [S - Back, S + Ahead] (along Dir): KeepOff metres inside the own edge (0 = hard against it), swept band and edge margins kept. */
		double LineFor(const Corridor& C, const VehicleEnvelope& E, double S, int Dir, double Back, double Ahead, bool bBays, double KeepOff) const;

		struct Live
		{
			MeetingRecord Rec;
			std::vector<int> Yielders, Passers;     // in column order (lead first)
			std::map<int, double> Spot;             // yielder id -> refuge s
			std::map<int, double> Line;             // yielder id -> line
			std::map<int, bool> bReversing;
			double LastProgress = 0.0, Metric = Unlimited, BlockedAt = NoValue, LastReplan = -1.0e9;
			double FirstBlockedAt = NoValue; // when this meeting first became Blocked (the breaker's clock)
			bool bBreaker = false;           // planned and run with the breaker margins
			bool bCreep = false;             // the breaker's creep past: the passer keeps the line it stands on
			bool bDone = false;
		};

		void StartMeetings(const Corridor& C, double Time);
		void Plan(const Corridor& C, Live& M, double Time, bool bRecover);
		void Run(const Corridor& C, Live& M, double Time);
		bool SideOption(const Corridor& C, const std::vector<int>& Col, const std::vector<int>& Other, bool bRecover, Live& M, std::map<int, double>& Spots,
			std::map<int, double>& Lines, bool& bReverse, std::set<int>& Reversers, double& Cost, std::string& Why, ReverseResult& Rev, bool bAsIfAI = false) const;
		void Set(int Id, NegState To, const NegCommand& Cmd, double Time);
		const NegAgent* Find(int Id) const;
		/** Is there any spot between the two where one could stand and let the other by? */
		bool RefugeBetween(const Corridor& C, const NegAgent& A, const NegAgent& B) const;
		std::vector<int> Column(const NegAgent& Lead) const;

		/** True while a breaker meeting is planned or run: the reverse planner may start from an overhanging pose. */
		bool bBreakerNow = false;
		/** Half width for passing: over the mirrors where they meet the other's body (PassingHalfWidth); a breaker meeting passes with the mirrors folded
		 *  (the body, design value: drivers fold them for a tight pass; risk: none on the body, the mirrors are what is given up). */
		double Phw(const VehicleEnvelope& Me, const VehicleEnvelope& Other) const { return bBreakerNow ? Me.Width * 0.5 : PassingHalfWidth(Me, Other); }
		std::vector<NegAgent> AgentList;
		std::map<int, size_t> Index;
		std::map<int, NegCommand> Commands;
		std::vector<Live> LiveList;
		std::vector<MeetingRecord> RecordList;
		std::vector<NegEvent> EventList;
		int NextMeeting = 1, SkippedCount = 0;
	};
}
