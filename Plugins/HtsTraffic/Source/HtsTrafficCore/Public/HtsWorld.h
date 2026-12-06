#pragma once

// TrafficWorld: the vehicles of one road network, driving. A vehicle lives on one "road" at a time: a graph road or the path of a junction
// connector (see Network); the driver is the same code on both. The world does what lies between the roads:
//   route      : on the way to a junction a vehicle picks the connector it will take (a random walk weighted by the kind of turn, or the next
//                step of the plan it was given);
//   control    : every vehicle approaching a junction gets the junction control's verdict, a stop line or go;
//   handover   : a vehicle whose centre passes the end of its road goes on along the connector path and, from the end of that, along the next
//                road, its sideways offset from the lane centre carried over;
//   vision     : the vehicle ahead beyond the end of the road (inside the junction, on the next road) is a virtual lead for the driver;
//   contact    : bodies are rectangles in the world; two that overlap are a collision, counted once per contact;
//   ends       : a dead end is an exit (the vehicle is removed there) or a place to stand.
// Plain C++, no engine types: the engine layer feeds the player in and reads the poses out.

#include "HtsDriver.h"
#include "HtsJunction.h"
#include "HtsNetwork.h"

#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace Hts
{
	struct WorldParams
	{
		uint64_t Seed = 1;
		JunctionParams Junction;
		/** The meeting director's parameters (narrow-road meetings, stand-offs). */
		MeetingParams Director;
		/** The producer's dial for the share of weird drivers (Quirk: does not give way, tailgates, passes on bends): 1 = the personalities' own shares, 0 = everybody obeys. */
		double RuleBreakerScale = 1.0;
		/** Metres before the end of its road at which a vehicle picks the way through the next junction. */
		double RouteLookAhead = 150.0;
		/** How far beyond the end of its road a driver sees the vehicle ahead, metres. */
		double LeadRange = 80.0;
		/** A vehicle that reaches a dead end leaves the world (else it stops there). */
		bool bDeadEndsAreExits = true;
		/** Edge of a cell of the grid that finds touching bodies, metres (more than the longest vehicle). */
		double ContactCell = 16.0;
		/** Vehicles that touch stop as wrecks (the tests count each contact once either way). */
		bool bWreckOnContact = false;
		/** Two bodies are in contact when they overlap by more than this, metres (the width of a wing mirror: the boxes are the vehicles' bodies, not their mirrors). */
		double ContactTolerance = 0.3;
		bool bNight = false;
		/** Fog (or similar: heavy rain, dust) -- see DriverEnv::bFog for what it does. */
		bool bFog = false;
		double FogVisibilityM = 60.0;
		/** Wet road film 0..1 for every driver (DriverEnv::Wetness). */
		double Wetness = 0.0;
		double Shoulder = 0.8;
		/** A vehicle never drives a loop road round a second time: a connector that takes it from the end of a loop road onto the start of the same road is not on its list. */
		bool bAvoidRings = true;
		/** Shares of the turns at a junction: going straight on, turning, turning back. */
		double StraightWeight = 6.0, TurnWeight = 2.0, UTurnWeight = 0.05;
		/** Fill Driver::DebugText every step (for tests and the inspector). */
		bool bDebug = false;
		/** With bDebug: only this vehicle's driver (-1 = every driver). */
		int DebugVehicleId = -1;
		/** A vehicle nearer than this to the player counts as seen by him (the meeting director never takes a seen vehicle out of the world). Without a player nobody is seen. */
		double VisibleRange = 120.0;
		/** Tests: every vehicle counts as in view, so nothing is ever taken out unseen (the stand-off and jam rules for vehicles in view are what is measured). */
		bool bAllVisible = false;
		/** A vehicle also asks the junction after the next road for its stop mark (and the vehicles there make room for it). */
		bool bChainStops = true;
		/** Section reservation at the entry (head decision 30 Oct 2026, game policy): a vehicle does not drive into the next road while somebody coming the
		 *  other way is on it and the two could pass nowhere between (no width, no refuge): it waits at its junction, as drivers do who see someone coming. */
		bool bReserveEntry = true;
		/** The entry check runs only this close to the end of the road (front to the end, metres), and every EntryRecheck seconds per vehicle. */
		double EntryLookahead = 40.0;
		double EntryRecheck = 0.5;
		/** Junction metering (head decision 30 Oct 2026, game policy, built on SetRoadClosed): at a junction with an arm that is one-way for two of the widest heavy
		 *  vehicles, while heavy vehicles come in, only one arm at a time carries inbound traffic: the other arms are closed for inbound at their far ends (spawns
		 *  obey closures) and their heavy vehicles wait at the stop line; so a heavy vehicle always leaves into arms without inbound heavies. One window per arm,
		 *  in arrival order. */
		bool bMeterJunctions = true;
		double MeterWindow = 30.0;
		/** A vehicle that has stood this long (seconds) stops asking the next junction: waiting for a junction that waits for this one is a lock. */
		double ChainPatience = 20.0;
		/** A vehicle also stays before its junction when the next one would only make it wait for the traffic that has the priority there (a prediction of a gap
		 *  some seconds away); by default it stays only when the next junction is occupied, blocked or closed. */
		bool bChainHoldOnPriority = false;
		/** A vehicle nobody can see that has stood this long (seconds) is taken out of the world: a jam the rules did not solve (counted in WorldStats::JamRemovals). */
		double JamRemoveAfter = 150.0;
		/** No overtaking within this distance of a junction at the end of the road (see DriverEnv::OvertakeEndMargin). */
		double OvertakeEndMargin = 40.0;
		/** A vehicle that goes through another (see BrainRole::PhaseThrough) is no body to anybody, and sees none, for this many metres. */
		double PhaseDistance = 35.0;
		/** The last line of defence: a vehicle that moves near a junction stops short of a body that is in its way and closer than it can stop for (see TrafficWorld::ComputeGuard). */
		bool bCollisionGuard = true;
		double GuardNear = 30.0; // metres from the end (or from the start) of a road within which the guard is on, and on every junction path
		double GuardMinSpeed = 0.3; // a vehicle that moves slower than this (m/s) is not driven ahead by the guard, and counts as standing for the others
		double GuardDepth = 0.02;   // an overlap deeper than this (metres) in the predicted drive makes the guard act
		double GuardCreepSpeed = 0.6; // a vehicle the guard is holding is driven ahead at this speed (at least) while it is held: else the hold would end when it has stopped, and it would creep on, a few centimetres at a time, into the body it was stopped for (0 = off)
		double GuardPatience = 15.0;   // a vehicle the guard has held this many seconds is let go on (the body it waits for may be waiting for it) ...
		double GuardGrace = 8.0;       // ... and is not held again for this many seconds
		/** Two bodies whose roads are more than this far apart in height do not touch whatever the plan says (the squeeze stacks road legs, decks and hairpins above each other). */
		double ContactDz = 3.0;
		/** A vehicle counts as standing until it has made this many metres of progress: one that creeps a few centimetres at a time (a hold that opens for a step
		 *  and closes again) is as stuck as one that does not move. */
		double StallProgress = 1.5;
		/** Retired in Phase 3 (no effect): nobody drives through anybody any more; a jam nobody sees ends by JamRemoveAfter, one in view waits. Removed with the test port. */
		double JamPhaseAfter = 100.0;
	};

	/** One AI vehicle: the driver and what the world keeps about its trip. */
	struct WorldVehicle
	{
		Driver Brain;               // road id (a graph road or a connector path), s, d, dir, v
		int Connector = -1;         // the connector it takes at the end of its road (-1 = not chosen yet)
		int NextConnector = -1;     // the connector it takes at the end of the road beyond the one it is about to drive (junctions close together are one story)
		int Lane = 0;
		double Travelled = 0.0;     // metres driven since it was put in the world
		double Age = 0.0;
		double StandFor = 0.0;      // seconds it has been standing now (or creeping less than WorldParams::StallProgress metres since it began to stand)
		double StallAnchor = 0.0;   // metres driven when it began to stand
		double NonSignalStand = 0.0; // seconds it has stood for any reason but a red light (the jam rule counts these)
		double LongestStand = 0.0;
		double ChainHeldFor = 0.0;  // seconds it has been standing now because of the junction after the next road (not its own)
		double GuardHeldFor = 0.0;  // seconds it has been standing now because of the collision guard
		double GuardExemptUntil = -1.0; // the guard does not hold it until then (see WorldParams::GuardPatience)
		bool bPhantom = false;      // a stand-off in view ended by driving through the other vehicle: nobody sees it as a body for PhaseDistance metres
		bool bJamPhantom = false;   // ... and the phantom is also nobody to the junction control (it waits for nobody, nobody waits for it)
		double PhantomTravel = 0.0; // metres driven as a phantom
		bool bPhantomEncountered = false; // it has actually overlapped somebody while a phantom: "nobody is overlapping me" is also true before it has ever
		                                   // reached whoever it was meant to pass -- only counts as clear, and so eligible to end the phantom early, once it really did
		int LeadAgent = -1;         // the vehicle ahead beyond the end of its road that it follows this step (-1: none, or a wreck or obstacle)
		bool bConvoy = false;       // set by the caller (see TrafficWorld::SetVehicleConvoy): nobody tries to overtake it
		int Junctions = 0;          // junctions it has driven through
		std::vector<int> Plan;      // connectors still to take, next first (the world picks when the plan is empty or does not fit)
		bool bRemove = false;
		double EntryCheckAt = -1.0e9; // when the entry reservation was last checked, and its answer (cached for WorldParams::EntryRecheck)
		bool bEntryHeld = false;
	};

	struct VehiclePose
	{
		Vec3 Position;
		Vec2 Forward;               // unit direction the vehicle faces (horizontal)
		double Heading = 0.0;       // atan2(forward.y, forward.x)
		double Speed = 0.0;         // m/s along Forward (negative while reversing)
	};

	struct WorldStats
	{
		int Spawned = 0;
		int Exited = 0;             // left at a dead end
		int RemovedByDirector = 0;  // the meeting director asked for the vehicle to go (nobody could see it and the meeting was stuck)
		int JamRemovals = 0;        // vehicles nobody could see that had stood for a very long time and were taken out
		int TokenEngagements = 0;   // times a junction began metering its arms (one arm at a time carries inbound traffic: arms one-way for the pairs present)
		int Contacts = 0;           // collisions, each pair counted once per contact
		double DeepestContact = 0.0; // the deepest overlap of any two bodies seen, metres
		int ContactSteps = 0;       // steps in which any two bodies overlapped
		int ContactClass[3] = { 0, 0, 0 }; // contacts by how fast the two were: both over 1 m/s, one of them standing (under 0.3 m/s), both crawling
		int ContactLong = 0;        // contacts with a long vehicle in them (half length 3.5 m or more)
		int ContactInJunction = 0;  // contacts with somebody on a junction path
		int JunctionPasses = 0;     // vehicles that drove through a junction
		int RedLightRuns = 0;       // vehicles that entered a junction on a light that had been red for a second and could have stopped
		int CommittedRedRuns = 0;   // ... and that could not stop any more
		int LongStands = 0;         // vehicles that stood still for more than a minute (a long red light counts)
		double Distance = 0.0;      // metres driven by all vehicles together
		double WorstStand = 0.0;    // the longest time any vehicle stood still, seconds
		double ChainHeldSeconds = 0.0; // vehicle-seconds spent standing because of the junction after the next road
		double WorstChainHold = 0.0;   // the longest any vehicle stood for that reason
		int PhaseThroughs = 0;         // vehicles that ended a stand-off in view by driving through the other one
		int ContactPlace[3] = { 0, 0, 0 }; // contacts: both on roads, one on a road and one in a junction, both in junctions
		int ContactPeakBins[4] = { 0, 0, 0, 0 }; // how deep each pair that touched went at its worst: 0.3-0.5, 0.5-1, 1-1.5 and over 1.5 m (see FlushContactStats)
		int ContactAtLine = 0;         // ... of those with one on a road: the one on the road stood within 12 m of the end of it (at its line)
		int JamPhantoms = 0;           // vehicles in view that went on through the bodies in their way after standing for WorldParams::JamPhaseAfter seconds (a jam no rule solved)
		int GuardBrakings = 0;         // vehicle-steps in which the collision guard set the stop mark
		double GuardHeldSeconds = 0.0; // vehicle-seconds spent standing because of it
		// where a step's time goes, milliseconds summed over the steps since Init (D77 bench): snapshot and bodies, the collision guard, the meeting director,
		// the junction control (route choice, verdicts, phantoms), the drivers (environment, lead, think, move), handover and contacts
		double PhaseMs[6] = { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };
		int Thinks = 0, Ticks = 0; // driver thinks (decisions) and driver ticks (every vehicle every step) since Init
		double WorstGuardHold = 0.0;
		double ChainHeldBy[8] = {};    // ... by what the next junction said (JunctionVerdict::Reason as the index), vehicle-seconds
		int ChainHoldBins[5] = { 0, 0, 0, 0, 0 }; // how many times a vehicle was held that way, for under 2 s, 2-5 s, 5-10 s, 10-19 s and until its patience ran out
		std::string FirstContact;   // who touched whom, where, when (for the failure message of a test)
		std::vector<std::string> ContactLog; // the first thirty contacts, one line each
		/** Every time a junction starts or stops metering, with the junction and the reason (the latest 200): for the corridor drives, to see where it happens. */
		std::vector<std::string> MeterLog;
		std::vector<std::string> RemovalLog; // the first thirty vehicles taken out unseen, with why (a Blocked meeting's reasons when it was one)
	};

	class TrafficWorld
	{
	public:
		std::vector<VehicleType> Types = DefaultVehicleTypes();
		std::vector<Personality> Personalities = DefaultPersonalities();
		WorldParams Params;
		DriverSettings Settings;
		/** What the drivers did in the last Step (horns, headlight flashes, with the agent id and the situation): read them after Step, Step empties the list first. */
		std::vector<DriverEvent> Events;

		HTSTRAFFICCORE_API void Init(const Network& InNet, const WorldParams& InParams = WorldParams());
		const Network& Net() const { return *NetPtr; }
		/** The id the player's vehicle is given in the junction control (see SetPlayer): an AI vehicle gives way to it like to any other, but it is never asked
		 *  for a verdict of its own (the player's driving comes from outside). Negative and far from any id a vehicle or a ghost can have. */
		static constexpr int PlayerJunctionId = -1000000;
		/** The clock of a stand: it runs while the speed is under 0.3 m/s, goes on while the vehicle creeps less than Progress metres (Travelled - Anchor) after it began
		 *  to stand, and starts again from zero once it has made that progress. */
		static void AdvanceStall(double& StandFor, double& Anchor, double Travelled, double Speed, double Dt, double Progress);

		// ---- putting vehicles in and out ----
		/** Puts a vehicle on a graph road. Returns its id, or -1 when the arguments make no sense or the place is not free. */
		HTSTRAFFICCORE_API int Spawn(int RoadId, int Dir, double S, int TypeIndex, int PersonalityIndex, double V0, int Lane = 0, const std::vector<int>& Plan = std::vector<int>());
		/** The same with a random type and driver (by the world's own random numbers). */
		int SpawnRandom(int RoadId, int Dir, double S, double V0);
		/** True when a vehicle of this half length fits at s on the road with Gap metres clear to the nearest body ahead and behind. */
		bool IsFree(int RoadId, int Dir, double S, double HalfLen, double Gap) const;
		HTSTRAFFICCORE_API void Remove(int VehicleId);
		/** Standing obstacles and wrecks (they are bodies on a road like any other). */
		HTSTRAFFICCORE_API void AddObstacle(const Body& B);
		HTSTRAFFICCORE_API void ClearObstacles();
		/** Closes a graph road to one direction (Dir = +1 or -1) or both (Dir = 0) at once: nobody is given a route through it from here on (a route already
		 *  chosen is not revoked, so nothing already on the closed stretch is turned back there); a vehicle that finds every way out of a junction closed
		 *  stops and queues before it, exactly as it would at a dead end. Debris, a washout, a gate or a one-way window are all this, plus a reason to tell
		 *  the engine layer. Reopen with bClosed = false for the same Dir (0 reopens both). */
		void SetRoadClosed(int RoadId, int Dir, bool bClosed);
		/** Marks a vehicle as travelling in a convoy (army, escorted): other drivers never try to overtake it (see Driver::TryOvertake); it still follows and
		 *  gives way exactly as any vehicle of its type would. Pair with a closure of the opposite direction (SetRoadClosed) for a convoy's own window on a
		 *  road it needs alone. Does nothing for an unknown id. */
		void SetVehicleConvoy(int VehicleId, bool bConvoy);
		/** True while any direction of RoadId is closed. */
		bool IsRoadClosed(int RoadId) const;
		/** True when RoadId may be driven in Dir right now: the graph's own one-way flag and no runtime closure. */
		bool RoadAllowsDir(int RoadId, int Dir) const;
		/** True when a vehicle of this type (index into Types) can climb and hold the steepest station grade of the graph road on dry asphalt (HtsEnvelope ClimbSpeed
		 *  and BrakingDecel, mu 0.8, the grip CheckTraversable assumes): spawns and turns keep every vehicle off a road it cannot climb (the 1:1 corridor has a
		 *  10 m service link at 79 %, way 484273039). False for a bad index. */
		HTSTRAFFICCORE_API bool CanClimb(int RoadId, int TypeIndex) const;
		void ClearAllClosures() { RoadClosure.clear(); }
		HTSTRAFFICCORE_API void SetPlayer(const Body& B);
		HTSTRAFFICCORE_API void ClearPlayer();
		/** The player's truck as several bodies (D80): Parts[0] is the front; a single part is SetPlayer. The lead scan, the per-road bodies and the
		 *  collision guard see every part; the meeting director, the junction control and the drivers' Env see their union (one box over all of them on
		 *  the front's road). An empty list is ClearPlayer. */
		HTSTRAFFICCORE_API void SetPlayerParts(const std::vector<Body>& Parts);
		bool HasPlayer() const { return bHasPlayer; }
		const Body& PlayerBody() const { return Player; }
		const std::vector<Body>& PlayerParts() const { return PlayerPartList; }
		/** The player's horn/headlight-flash/hazards this tick (see Hts::DriverEnv for what each does); the game side calls this
		 *  once per tick, before Step, from whatever reads the player vehicle's own input state. bHeadlightFlash is momentary:
		 *  the caller is expected to pass true for exactly the tick(s) the flash happened (an edge, not a held state) -- this
		 *  class does no debouncing of its own. */
		HTSTRAFFICCORE_API void SetPlayerSignals(bool bHonking, bool bHeadlightFlash, bool bHazards);

		// ---- time ----
		HTSTRAFFICCORE_API void Step(double Dt);
		/** Puts the pairs that are still touching into WorldStats::ContactPeakBins (call it before reading the stats at the end of a run). */
		void FlushContactStats();
		double Now() const { return Time; }

		// ---- queries ----
		int VehicleCount() const { return static_cast<int>(Vehicles.size()); }
		const WorldVehicle& VehicleAt(int Index) const { return *Vehicles[static_cast<size_t>(Index)]; }
		HTSTRAFFICCORE_API const WorldVehicle* Find(int VehicleId) const;
		/** A vehicle that has stood for a long time, for the engine layer (to fade it out and put it back elsewhere, or to look at it in the inspector). */
		struct StuckInfo
		{
			int Id = 0;
			int Road = -1;
			double S = 0.0;
			double StandFor = 0.0;                 // seconds it has stood
			DriverState State = DriverState::Cruise;
			JunctionVerdict::Reason Why = JunctionVerdict::Reason::None; // what the junction control says about it (None: nothing, it is held by bodies or by the meeting rules)
			bool bInView = false;                  // near the player: popping it out of the world would be seen
			int LeadAgent = -1;                   // the vehicle ahead (across a junction) that it follows, -1 when none: who it waits for
			bool bPhantom = false;
		};
		/** Every vehicle that has stood for at least MinStand seconds, longest first. */
		std::vector<StuckInfo> StuckVehicles(double MinStand) const;
		/** True when the vehicle is near enough to the player to be seen (nothing is removed or respawned in view). */
		bool InView(int VehicleId) const { const WorldVehicle* V = Find(VehicleId); return V != nullptr && IsVisibleToPlayer(*V); }
		/** For tests and the inspector: where the collision guard wants this vehicle to stop this step (metres from its front bumper), Unlimited when it does not. */
		double GuardStopOf(int VehicleId) const { const auto It = IndexOfId.find(VehicleId); return It != IndexOfId.end() && It->second < GuardStopIn.size() ? GuardStopIn[It->second] : Unlimited; }
		/** Where a vehicle is and which way it faces: its two axles (0.6 of its length apart, centred on it) follow its lane, the body lies along the line between them. */
		HTSTRAFFICCORE_API VehiclePose PoseOf(const WorldVehicle& V) const;
		const WorldStats& Stats() const { return StatsData; }
		const JunctionControl& Junctions() const { return Control; }
		/** For tests and the inspector: the junction control writes what it weighed about this vehicle into Junctions().DebugText every step (-1 = none). */
		void WatchJunctionVerdict(int VehicleId) { Control.DebugId = VehicleId; }
		const MeetingDirector& Director() const { return Meetings; }
		/** The HUD's hint for the player (PlayerReverse): where to move his truck so that a meeting nobody else can solve ends; bActive false = none. */
		const MeetingDirector::PlayerHint& MeetingHint() const { return Meetings.Hint(); }
		/** Road ends where traffic may come in or go out of the world: a road end with no connector. */
		struct Entry
		{
			int Road = -1;
			int End = 0;      // 0 start of the road, 1 end
			int Dir = 1;      // direction of the vehicles that come in there (+1 at the start, -1 at the end)
			bool bCanEnter = false, bCanLeave = false;
		};
		const std::vector<Entry>& Entries() const { return EntryList; }

	private:
		struct Snap
		{
			int Road = -1;
			double S = 0.0, D = 0.0, V = 0.0;
			int Dir = 1;
			double HalfLen = 0.0, HalfWidth = 0.0;
			int Id = 0;
			bool bWreck = false;
		};

		/** Would the vehicle at index I meet somebody it can pass nowhere if it drove into road NextRoad going NextDir now? */
		bool EntryReserved(size_t I, int NextRoad, int NextDir) const;
		/** Would a vehicle Mine at FromS on Road going Dir meet somebody already on it coming the other way that it can pass nowhere (no width, no refuge)? */
		bool StretchReserved(int Road, int Dir, double FromS, const VehicleEnvelope& Mine, int SkipId) const;
		struct JunctionMeter
		{
			std::vector<std::pair<int, int>> Arms; // road, the direction that comes in to the junction
			bool bCapable = false, bOn = false;
			bool bChecked = false;  // bCapable is known (checked the first time a heavy vehicle comes near: the whole map at once stalled the first step 1-5 s)
			std::string WhyCapable; // which arm is one-way for which pair
			int Active = -1, EmptyWindows = 0;
			double WindowStart = 0.0;
			uint64_t TallyStep = 0; // the step whose heavy-vehicle tally this junction has (TallyIndex into that step's tallies)
			int TallyIndex = -1;
			int Order = -1;      // its place in the iteration order of Meters (fixed once built): the windows are decided in that order, as when every meter was visited
		};
		std::unordered_map<int, JunctionMeter> Meters;
		/** Every metered arm (road, inbound direction): its junction and its index there (a road end belongs to one junction). */
		std::map<std::pair<int, int>, std::pair<int, int>> ArmJunction;
		uint64_t MeterStep = 0;
		std::unordered_set<int> MetersOn; // the junctions whose metering is on
		std::vector<double> RoadMaxGrade; // per graph road: the steepest station grade, unsigned (CanClimb)
		bool TypeCanClimb(int RoadId, const VehicleType& T) const;
		/** Spawn rule by road class and climb: no heavy vehicle on a TRK road (service roads and tracks), nobody on a road the type cannot climb. */
		bool TypeMaySpawnOn(int RoadId, const VehicleType& T) const;
		/** Arms (road, inbound direction) closed to heavy vehicles by an engaged meter: only trucks and buses are one-way with each other there, cars still pass. */
		std::set<std::pair<int, int>> HeavyClosed;
		bool bMetersBuilt = false;
		void UpdateMeters();
		void ApplyMeter(JunctionMeter& M, bool bActiveOpen);
		/** Must a heavy vehicle coming in on Road (going Dir) wait at the stop line of this junction (another arm has the window)? */
		bool MeterHolds(int Junction, int Road, int Dir) const;
		/** The pair test of the reservation: Mine from FromS going Dir, Theirs at TheirS coming the other way. */
		bool PairBlocked(int Road, int Dir, double FromS, const VehicleEnvelope& Mine, const VehicleEnvelope& Theirs, double TheirS) const;

		mutable std::unordered_map<int, std::pair<double, double>> RoadGeom; // road -> narrowest carriageway, tightest bend (EntryReserved)
		/** One road, one direction, one pair of shapes: the moving margin every metre and the refuges every 5 m, computed once (the geometry does not change). */
		struct PairProfile
		{
			std::vector<double> Margin;  // carriageway minus what the pair needs side by side at s = i metres (-1 on a one-vehicle structure)
			std::vector<int> NextRefuge; // at s = 5 k metres: the first k' >= k where one of them can stand aside for the other (size + 1 = none)
		};
		mutable std::unordered_map<std::string, PairProfile> PairProfiles;
		/** The same profiles by the exact bits of the shapes (building the text key above cost ~5 us a call, hundreds of calls a step on narrow roads). */
		struct PairBits
		{
			int Road = 0, Dir = 0;
			uint64_t Bits[18] = {};
			std::string NameA, NameB;
			bool operator==(const PairBits& O) const;
		};
		struct PairBitsHash
		{
			size_t operator()(const PairBits& K) const;
		};
		mutable std::unordered_map<PairBits, const PairProfile*, PairBitsHash> PairProfileByBits;
		const Network* NetPtr = nullptr;
		std::vector<std::unique_ptr<WorldVehicle>> Vehicles;
		std::unordered_map<int, size_t> IndexOfId;
		std::vector<Body> Obstacles;
		std::unordered_map<int, std::pair<bool, bool>> RoadClosure; // graph road -> (the +1 direction closed, the -1 direction closed); absent = open both ways
		bool bHasPlayer = false;
		Body Player;
		std::vector<Body> PlayerPartList; // the parts as given (front first); Player is their union on the front's road
		bool bPlayerHonking = false;
		bool bPlayerHeadlightFlash = false;
		bool bPlayerHazards = false;
		MeetingDirector Meetings;
		JunctionControl Control;
		WorldStats StatsData;
		std::vector<Entry> EntryList;
		Rng Random;
		double Time = 0.0;
		int NextId = 1;

		// scratch, rebuilt every step
		std::vector<std::vector<int>> OnRoad;     // road id -> indices of the vehicles on it
		std::vector<std::vector<Body>> BodiesOf;  // road id -> bodies on it (vehicles, obstacles, the player)
		std::vector<int> ActiveRoads;
		std::vector<Snap> Snaps;                  // by vehicle index, as at the start of the step
		std::vector<JunctionVehicle> JunctionVehicles;
		std::unordered_set<uint64_t> ContactNow, ContactBefore;
		std::unordered_map<uint64_t, double> PairPeak;  // the deepest each pair that is touching now has overlapped (binned when it parts)
		std::unordered_map<uint64_t, double> PairDepth; // the deepest each pair that touched has overlapped so far (for the log of contacts that deepen)

		double RoadLength(int RoadId) const { return NetPtr->RoadOf(RoadId).Length(); }
		void BuildSnapshot();
		void ComputeGuard();
		/** True when the vehicle with this index, already past its phantom distance, would materialise inside another body. */
		bool OverlapsOthers(size_t Index) const;
		std::vector<double> GuardStopIn; // by vehicle index: from the front bumper to the place the guard wants it to stop, Unlimited = none
		std::vector<char> GuardByPlayer; // by vehicle index: that stop is for the player's truck (patience never lets a vehicle go on into the player)
		void ChooseRoute(WorldVehicle& W, const Snap& Me);
		/** The connector a vehicle takes at the end of a road it is on (or will be on) travelling in Dir: its plan, else a random pick by the kind of turn; -1 at a dead end. */
		int PickConnector(WorldVehicle& W, int RoadId, int Dir, size_t PlanSkip = 0);
		bool NextFits(const NetConnector& From, int NextK) const;
		bool IsVisibleToPlayer(const WorldVehicle& W) const;
		/** True when RoadId has at least one connector leaving it in Dir and every one of them is currently closed (RoadAllowsDir false): not a true dead
		 *  end, just nowhere open to go right now. */
		bool EveryExitClosed(int RoadId, int Dir) const;
		static constexpr int VirtualOffset = 1 << 28; // the id a vehicle has at the junction after the one it is about to drive: Id + VirtualOffset
		bool FindLead(size_t Index, Body& OutLead, double& OutGap) const;
		int LikelyConnector(int RoadId, int Dir) const;
		void Handover(WorldVehicle& W);
		void NoteChainHold(WorldVehicle& W);
		void DetectContacts();
		void RemoveMarked();
		static uint64_t PairKey(int A, int B) { return A < B ? (static_cast<uint64_t>(static_cast<uint32_t>(A)) << 32) | static_cast<uint32_t>(B) : (static_cast<uint64_t>(static_cast<uint32_t>(B)) << 32) | static_cast<uint32_t>(A); }
	};
}
