#pragma once

// Driver: one AI vehicle's mind. Moves in road coordinates (s along, d sideways; see Road). Port of the first brain's agent, without
// anything that belongs to a scene (colliders, audio, wheel nodes): the engine layer reads the state and draws it.
//
// How the driver thinks, every step:
//  1. Wanted speed: the vehicle's top speed x the driver's habit, cut for climbing power (loaded trucks crawl uphill), steep descents
//     (heavy vehicles hold a low gear), broken road, mud, night, single lane, the next bends (comfortable sideways grip, braking in
//     time) and what the driver can SEE: at a blind bend he slows so he could stop in half the visible distance.
//  2. Following: Intelligent Driver Model (Treiber 2000) to whatever is in front in his path. Keeps a personal time gap, brakes harder
//     the faster he closes. A place to stop (road end, give-way line, hairpin wait, hold point, the director's mark) is a vehicle
//     standing there for the same law.
//  3. Hill etiquette on narrow roads: the meeting director's plan when there is one; else the single-driver rules (the one going UP
//     has right of way; the one coming down pulls into the nearest wide spot or reverses to one behind, and waits).
//  4. Overtaking: only when held up longer than his patience, with enough clear sight for the whole move plus an unseen oncoming car.
//  5. Horn: before blind bends, when held up, when overtaking; a courteous driver makes room for the player's horn.
// Reaction time: strategic choices are re-thought every reaction-time seconds, not every step.

#include "HtsMeetingDirector.h"
#include "HtsRoad.h"
#include "HtsVehicle.h"

#include <functional>

namespace Hts
{
	enum class DriverState : uint8_t { Cruise, Follow, Overtake, Squeeze, YieldToSpot, YieldWait, Reverse, HoldPriority, WaitAtBend, Crashed };
	HTSTRAFFICCORE_API const char* ToString(DriverState State);

	/** Anything on the road a driver must respect: AI vehicles, the player's truck, wrecks, shadows of vehicles about to join. */
	struct Body
	{
		double S = 0.0, D = 0.0;
		double VAlong = 0.0; // speed along the road's own direction (+ with the road)
		double HalfLen = 0.0, HalfWidth = 0.0;
		double ShapeHalfWidth = 0.0; // the player's body before the bend allowance of RoadLocator::MakePlayerBody (0: not known, HalfWidth): the meetings take the
		                             // bend from the road themselves (the swept band), the old rules and the contact test use HalfWidth
		double ShapeD = 0.0;         // with ShapeHalfWidth: the d of the truck's own middle (a merged cover's middle is off it on a bend)
		double ShapeHalfLen = 0.0;   // with ShapeHalfWidth: the truck's own half length along the road (a merged cover's s stretches on a bend)
		int Dir = 1;         // direction of travel (+1 with the road); a stopped body keeps its facing
		bool bIsPlayer = false;
		int Road = -1;       // s and d only compare on the same road
		int AgentId = -1;    // the driver behind this body, -1 for the player, wrecks and shadows
		DriverState State = DriverState::Cruise; // of that driver
		bool bConvoy = false; // travelling as part of a convoy (army, escorted): nobody tries to overtake it, see Driver::TryOvertake
		int Indicator = 0;    // that driver's indicator (-1 left, +1 right): a slow vehicle's LEFT indicator is "come past" (never the right, Reg 14(7))

		bool bIsAgent() const { return AgentId >= 0; }
		bool bYielding() const { return State == DriverState::YieldToSpot || State == DriverState::YieldWait || State == DriverState::Reverse; }
	};

	struct DriverSettings
	{
		bool bUphillRightOfWay = true;
		double SqueezeSpeedKmh = 12.0;
		double PassClearance = 0.5;
	};

	/** How a driver uses his indicators (drawn once per driver, by the kind of vehicle): in time (the light leads the move), late (with the move), never. */
	enum class IndicatorHabit : uint8_t { InTime, Late, Never };
	const char* ToString(IndicatorHabit H);

	/** Something a driver did that the game should show or hear. */
	struct DriverEvent
	{
		enum class Kind : uint8_t { Honk, DoubleHonk, Flash };
		Kind What = Kind::Honk;
		int AgentId = -1;
		std::string Situation;
	};

	/** What a driver sees and may use in one step. */
	struct DriverEnv
	{
		const Road* TheRoad = nullptr;                   // the driver's own road
		const std::vector<Body>* Bodies = nullptr;       // every body in the world this step (the driver's own included, it is skipped)
		const MeetingDirector* Director = nullptr;       // for the driver's plan
		double Time = 0.0;
		bool bNight = false;
		/** Fog (or heavy rain/dust -- any atmosphere that shortens how far ahead a driver can really see, as opposed to
		 *  the road's own Sight() concept, which is about terrain blind corners): a flat caution slow-down plus a cap
		 *  on effective sight distance, so the existing stopping-distance speed cap (CurveSpeed's Sight term) does the
		 *  rest. Producer, 2026-10-24: "fog slows". */
		bool bFog = false;
		double FogVisibilityM = 60.0;
		/** Wet road film 0..1 (HtsEnv Wetness): the wanted speed falls by WetSpeedLoss at 1. NaN counts as dry. */
		double Wetness = 0.0;
		double Shoulder = 0.8;
		bool bHasPlayer = false;
		Body Player;
		bool bPlayerHonking = false;
		/** The player flashing headlights at traffic (day or night, "after you" / "I'm coming through" on a hill road): the same
		 *  courtesy trigger as a horn (Env.bPlayerHonking), a second way to ask. Producer, 2026-10-24: "give way when the player
		 *  signals". Tiny interface agreed with the driving-vehicles session: true for the tick(s) the player's headlight-flash
		 *  input is active (a momentary press reads as a short pulse, same as a horn tap). */
		bool bPlayerHeadlightFlash = false;
		/** The player's hazard lights are on: "I am not just slowing, something is wrong, go around me" -- shortens how long a
		 *  driver stuck behind the player waits before trying to pass, rather than waiting out its usual patience. Held true for
		 *  as long as the player has them switched on (unlike the horn/flash, which are momentary). */
		bool bPlayerHazards = false;
		DriverSettings Settings;
		/** A place the driver must stand at, given from outside: the distance from his front bumper to the mark (a junction stop line). NaN = none. */
		double ExternalStopIn = NoValue;
		/** The ends of the road are the world's business (a junction, a dead end that it handles): the driver does not stop short of the end of his road. */
		bool bEndsHandledOutside = false;
		/** Meetings with oncoming vehicles are the meeting director's (Phase 3, Docs/TRAFFIC_RIGHT_OF_WAY.md): the driver's own first-brain rules (squeeze to the shoulder, its own
		 *  yielding, the bend wait) stay out; it carries out the plan. Set by the world and the test worlds that run the director. */
		bool bMeetingsDirected = false;
		/** The vehicle ahead beyond the end of this road (on the next road or inside the junction), when there is one in range. */
		bool bHasVirtualLead = false;
		Body VirtualLead;           // S, D and Road of this body are not on the driver's road; only its speed and size count
		double VirtualLeadGap = 0.0; // bumper-to-bumper distance along the way
		/** An outer cap on the speed in m/s (the road's flow target, the speed of a turn); the driver's own habit scales it. Unlimited = none. */
		double SpeedLimit = Unlimited;
		/** No pass may be going on this close to the end of the road (where a junction is, vehicles side by side meet the same connector): none starts that cannot
		 *  be finished before it, and one under way that is not clear of the vehicle it passes drops back behind it. */
		double OvertakeEndMargin = 10.0;
		/** The turn the world has chosen for the end of this road (the connector's kind): -1 left, +1 right, 0 straight or not known; on a junction
		 *  path, the path's own kind. The driver signals it 2-3 s before TurnIn (metres from his nose to the turn) and through the path. */
		int TurnAhead = 0;
		double TurnIn = Unlimited;
		/** Shared horn budget: false = another horn sounded near the player lately. Null = always allowed. */
		std::function<bool(bool bUrgent)> HornSlot;
		std::vector<DriverEvent>* Events = nullptr;
		/** Fill Driver::DebugText every step (costs a string per driver per step: for tests and the inspector only). */
		bool bDebug = false;
	};

	class Driver
	{
	public:
		int Id = 0;
		const VehicleType* Type = nullptr;
		/** Geometry, mass and brakes of the vehicle (from Type at Init): what the meeting negotiation plans with. */
		VehicleEnvelope Envelope;
		Personality Pers;
		/** The one rule-breaking habit of this driver (drawn once in Init; tests may set it). */
		Quirk Habit = Quirk::None;
		/** The stored reason behind the habit, in words, for the inspector and the director's Why ("" when he has none). */
		const char* HabitWhy() const;
		/** A courteous driver of a small vehicle: waves a bus, truck or the player's truck through even with the law on his side (drawn once in Init
		 *  from the personality's courtesy; never for a heavy vehicle). */
		bool bDefersToBig = false;
		/** How this driver uses his indicators (drawn once in Init by the kind of vehicle; tests may set it). */
		IndicatorHabit Signalling = IndicatorHabit::InTime;
		double S = 0.0, D = 0.0, V = 0.0; // V: speed along Dir (negative = reversing)
		int Dir = 1;
		int RoadId = 0;
		DriverState State = DriverState::Cruise;
		double StoppedTime = 0.0;         // seconds standing still: a long stop with nobody to wait for is a deadlock
		double LastA = 0.0;               // acceleration of the last step, m/s2
		int Indicator = 0;                // -1 left, +1 right: towards a lane change of more than half a metre
		BrainRole PlanRole = BrainRole::None;
		double DbgTarget = 0.0, DbgRate = 0.0;
		/// What the driver was thinking in the last step (only when DriverEnv::bDebug is set).
		std::string DebugText;
		bool IsOvertaking() const { return bOvertaking; }
		/// Half length and width of the real body when the engine measured them; 0 = the type's numbers.
		double HalfLenReal = 0.0, HalfWidthReal = 0.0;

		/** QuirkScale: the producer's dial for the share of rule-breaking drivers (WorldParams::RuleBreakerScale; 0 = everybody obeys). */
		void Init(const VehicleType& InType, const Personality& InPers, double InS, double InD, int InDir, double InV, uint64_t Seed, double QuirkScale = 1.0);
		/** The speed the driver likes to cruise at on a free road (top speed x habit), m/s. */
		double CruiseSpeed() const { return Type != nullptr ? Type->MaxSpeedKmh / 3.6 * SpeedFactor : 0.0; }
		/** The acceleration this driver uses when the road is free, m/s2. */
		double Acceleration() const { return Type != nullptr ? Type->Acceleration * AccelFactor : 0.0; }
		/** The vehicle has been put on another road (a junction path, the next road): what only made sense on the old one is dropped. */
		void OnRoadChanged(int NewRoadId, double NewS, double NewD, int NewDir);
		double HalfLen() const { return HalfLenReal > 0.0 ? HalfLenReal : Type->Length * 0.5; }
		double HalfWidth() const { return HalfWidthReal > 0.0 ? HalfWidthReal : Type->Width * 0.5; }
		bool IsYielding() const { return State == DriverState::YieldToSpot || State == DriverState::YieldWait || State == DriverState::Reverse; }
		/** Who gives way to whom, judged on grade (uphill has priority -- restarting a heavy vehicle on a climb is the
		 *  harder case) first, then on size, then (for an exact tie) a fixed rule. Public so it is unit-testable on its
		 *  own, apart from the full meeting negotiation that calls it. */
		bool ShouldYield(const DriverEnv& Env, const Road& R, const Body& Onc) const;
		Body ToBody() const;
		/** The meeting director's view of this driver. */
		Participant ToParticipant(bool bVisible) const;
		/** One step. False = the director asked for this vehicle to be removed (nobody can see it and the meeting cannot be solved). */
		bool Tick(const DriverEnv& Env, double Dt);
		/** Sets a standing wreck: the driver stops thinking. */
		void Crash();
		/// When this driver next decides (its reaction clock); the D77 bench counts decisions against ticks.
		double NextThinkAt() const { return NextThink; }

	private:
		// habits (Personality), drawn once
		double SpeedFactor = 1.0, Headway = 1.5, Reaction = 1.0, Patience = 12.0, WanderPhase = 0.0;
		double StartDelay = 0.5, StandstillGap = 2.2, AccelFactor = 1.0, LaneBias = 0.0;
		double StartAt = -1.0;
		double StopGap = Unlimited;   // distance to the nearest place to stop this step (StopIn)
		double NextThink = 0.0, FollowTimer = 0.0, CourtesyTimer = 0.0, HonkCooldown = 0.0, WaitTimer = 0.0;
		/** Seconds a standing player has been the lead: after 3 s he is an obstacle like a wreck, not a driver briefly slowing (producer 1 Nov 2026:
		 *  traffic queued behind the parked truck and never went round it). */
		double StandingPlayerTimer = 0.0;
		double YieldSpot = NoValue;
		int LastBendHonk = -1;
		bool bOvertaking = false;
		double OvertakeTargetS = 0.0;
		bool bAborting = false;       // an overtake was given up while still beside the vehicle being passed: hold the line and fall in behind it
		int AbortFor = -1;            // that vehicle (agent id; -2 the player; -3 a standing body that is nobody: see AbortBodyS)
		double AbortBodyS = 0.0, AbortBodyHalfLen = 0.0; // where that standing body is and how long it is
		double DVel = 0.0;            // sideways speed (m/s, road +d): lane changes are steered, not slid
		bool bReverseAllowed = true;  // the director says 0 while the vehicle behind has not yet made room
		double ReverseSpeed = 1.6;    // m/s while backing up: the director's (walking pace, 1.0 heavy / 1.5 car), else the old 1.6
		int YieldFor = -1;            // whom the current yield is for (agent id; -2 the player)
		double SecondToot = -1.0;
		std::string HornSituation;
		int HornCount = 0;
		double HornNext = 0.0;
		double FlashCooldown = 0.0;
		// The player's horn or flash is a tap of a fraction of a second, and the driver thinks only every reaction time: he remembers
		// when he last heard one and answers it at his next think (late by his reaction time, never missed), once per horn.
		double HeardHornAt = -1.0e9, AnsweredHornAt = -1.0e9;
		double CautionTimer = 0.0;    // an oncoming horn from behind a blind bend: ease off and keep to the edge for a while
		double FollowedTimer = 0.0;   // seconds somebody has been sitting behind me (a slow heavy vehicle invites the pass after a while)
		double InviteCooldown = 0.0;  // ... and not again for a while once it has
		int FlashedGiveWayFor = -1;   // whom the parked yielder has already flashed "after you" (agent id; -2 the player)
		int FlashedComingIn = 0;      // the meeting in which the priority side has already flashed "I am coming" (night)
		// Indicators: an overtake that is decided waits PendingOvertakeAt with the right indicator on (the lead time, none in an emergency), the
		// indicator stays on for a moment after a move is complete (IndicatorOffAt); LeadTime and TurnLead are this driver's own seconds.
		double PendingOvertakeAt = -1.0, IndicatorOffAt = -1.0, LeadTime = 1.75, TurnLead = 2.5;
		int LastIndicator = 0;
		bool bBendWaitLatched = false; // decided to wait before the hairpin ahead for the big one coming: kept while he is still coming, whatever the window says now (D70)
		bool bNarrowsAhead = false;   // a single-lane stretch ahead (NarrowsAhead, looked for once per think), from NarrowsStartS to NarrowsEndS
		double NarrowsStartS = 0.0, NarrowsEndS = 0.0;
		Rng Random;

		void StopIn(double X) { StopGap = Min(StopGap, X); }
		double CurveSpeed(const Road& R, double B) const;
		double LaneCentre(const Road& R, double Hw, bool bSingle) const;
		double EdgeD(const Road& R, double AtS, double Shoulder) const;
		bool HairpinAhead(const Road& R, double Range, double& OutStart, double& OutLength) const;
		bool NarrowsAhead(const Road& R, const DriverEnv& Env, double Range, double& OutStart, double& OutLen) const;
		static double MinUsable(const Road& R, double From, double To, double Shoulder);
		double PassMargin(double PlanClearance) const;
		void FindAhead(const DriverEnv& Env, double AtD, double PlanClearance, double& OutGap, double& OutVL, Body& OutLead, bool& bOutHas) const;
		double BoxGap(const Road& R, const Body& O) const;
		bool NearestOncoming(const DriverEnv& Env, double Range, Body& OutOnc, double& OutGap) const;
		bool RearOccupied(const DriverEnv& Env, double Clear) const;
		bool BehindBlocked(const DriverEnv& Env, double Clear) const;
		/** Somebody driving my way sits behind me within Clear metres (bumper to bumper), in my band: he is held up by me. */
		bool FollowerBehind(const DriverEnv& Env, double Clear) const;
		bool ExecutePlan(const DriverEnv& Env, const Plan& P, double Dt, bool bThink, double& DTarget, double& VCap);
		bool StartYield(const DriverEnv& Env, const Road& R, double OncGap, double Need, bool bForce = false, double MaxReverse = 80.0);
		void YieldUpdate(const DriverEnv& Env, const Road& R, const Body& Onc, double OncGap, double& DTarget, double& VCap);
		/** bNow: an emergency (a blocked lane): the move starts at once, with no lead time for the indicator. */
		void TryOvertake(const DriverEnv& Env, const Road& R, const Body& Lead, double Gap, double VL, double V0, bool bNow);
		void OvertakeUpdate(const DriverEnv& Env, const Road& R, double& DTarget);
		void AbortUpdate(const DriverEnv& Env, double& DTarget, double& VCap);
		void Honk(const DriverEnv& Env, bool bDoubleToot, const char* Situation);
		/** A flash of the headlights (dipped and back): "I am here" before a bend at night, "after you" from a parked yielder, "I am coming" from the priority side. */
		void Flash(const DriverEnv& Env, const char* Situation);
		void HornSituationOver();
		void Toot(const DriverEnv& Env, bool bDouble);
	};

	/** Gap between two convex polygons in the plane, 0 when they touch or overlap. */
	double PolygonGap(const Vec2* A, int Na, const Vec2* B, int Nb);
	/** The four corners of a rectangle centred at C with its long axis along Fwd (a unit vector). */
	void RectCorners(const Vec2& C, const Vec2& Fwd, double HalfLen, double HalfWidth, Vec2* Out);
	/** How deep two rectangles (the corners RectCorners gives) overlap, by the separating axis test: the shortest push that would part them; negative or 0 when they do not touch. */
	double RectOverlapDepth(const Vec2* A, const Vec2* B);
}
