#pragma once

// JunctionControl: who may enter a junction when. Every vehicle that is heading for a junction (within its look-ahead) or inside one is
// seen here; the control gives each approaching vehicle a verdict: go, or stand at the stop line (the driver brakes for the line like for a
// vehicle standing there). The rules, in order:
//   signal    : red stops; amber stops a vehicle that can still stop comfortably.
//   stop sign : a full stop first.
//   zones     : two paths conflict where they come closer than the two vehicles need between their centre lines (half their widths, a margin,
//               the swing of their ends in a bend); the stretch of each path where that happens is the zone. Straight lanes side by side do not
//               conflict, big vehicles in a tight turn do.
//   inside    : never into a zone while a vehicle inside the junction is in its own zone of that conflict and has not cleared it.
//   priority  : the vehicle that has to give way needs a time gap: it is out of its zone before the other gets to his, or gets to its zone after
//               the other has left his. Movements of a lower rank number go first; at equal rank the one that stood at its line first, then the
//               one that arrives first, then the one coming from the right, then the lower id (a total order: two vehicles never wait for each other).
//   queues    : only the vehicle at the head of an approach competes. One queued behind a vehicle that has to wait cannot get there first, so
//               the others do not wait for it (four arms each waiting for the second car of the next would never move).
//   keep clear: never enter when the road beyond cannot take the whole vehicle (no standing in a junction).
//   held      : a vehicle the world holds at its line (JunctionVehicle::bHeld) is nobody's rival while it can still stop.
//   committed : a vehicle that can no longer stop goes on, and the others make room for it whatever their priority.
//   patience  : after a long wait the gap and keep-clear rules relax step by step, so a junction never locks for ever.
// Every arrival time is reckoned the same way for every vehicle, its own included: accelerating from its speed towards the speed it may carry.

#include "HtsNetwork.h"

#include <string>
#include <unordered_map>
#include <unordered_set>

namespace Hts
{
	enum class SignalColor : uint8_t { Green, Amber, Red };

	/** A vehicle as the junction control sees it. */
	struct JunctionVehicle
	{
		int Id = 0;
		int RoadId = -1;     // the graph road it is on, or the road id of the connector it is inside
		int Dir = 1;         // travelling with (+1) or against (-1) the road's own direction (+1 on a connector)
		double S = 0.0;      // its centre on that road
		double V = 0.0;
		double HalfLen = 2.0, HalfWidth = 0.9;
		int Connector = -1;  // the connector it takes next (approaching) or is inside
		double MaxBrake = 6.0, ComfortBrake = 2.5, Accel = 2.0;
		/** The speed the driver would like to carry through the junction (NaN = as fast as the connector allows). The control reckons every vehicle,
		 *  its own and the others', as accelerating towards it, so that nobody relies on a speed another does not reach. */
		double VWanted = NoValue;
		/** A ghost gets a verdict (what would the control say if it were there now?) but is not seen by anybody else: it does not hold up the vehicles that are
		 *  really there. Used for a vehicle that is still some way from this junction. */
		bool bGhost = false;
		/** The world holds it at its line for a rule this control does not know (junction metering, the entry reservation): it gets a verdict, but nobody
		 *  gives way to it while it can still stop. Giving way to it is a circle: the one it waits for may be the one giving way. */
		bool bHeld = false;
		/** Seconds somebody has stood waiting for this vehicle's road to clear (the entry reservation of a one-lane road). Its own wait counts as at least that
		 *  long: the queue that keeps him out must not wait for its turn from the start, vehicle by vehicle. */
		double HoldsUpFor = 0.0;
		/** For a ghost: seconds the vehicle it stands for has been standing (0 when it is rolling). First come, first served counts that time, so two vehicles that each
		 *  hold the other's junction (they stand before their own for the one beyond) do not wait for each other for ever: the one that has stood longer goes first. */
		double StoodFor = 0.0;
		/** The vehicle this entry stands for (-1: the entry's own Id). A vehicle can meet itself at a junction (a short loop road brings it back, or its ghost
		 *  asks about a road it is standing on): it is never its own rival. */
		int Owner = -1;
		int Who() const { return Owner >= 0 ? Owner : Id; }
		};

	struct JunctionVerdict
	{
		enum class Reason : uint8_t { None, Signal, StopSign, Occupied, Priority, ExitBlocked, Committed };
		bool bStop = false;
		double StopIn = NoValue; // from the vehicle's front bumper to the point where it must stand
		Reason Why = Reason::None;
	};
	const char* ToString(JunctionVerdict::Reason R);

	struct JunctionParams
	{
		double LookAhead = 140.0;         // a junction is watched from this far
		double StopMargin = 0.6;          // the front stops this far before the end of the road
		double MinTimeGap = 1.8;          // seconds a vehicle yielding to a priority stream needs between it and the stream
		double EqualTimeGap = 0.9;        // the same between streams of equal rank
		double ClearMargin = 1.0;         // metres behind a zone before a vehicle inside counts as clear of it
		double StartUpDelay = 0.8;        // seconds a standing vehicle needs before it moves
		double ArrivalTie = 0.4;          // arrival times closer than this are a tie
		double PatienceStart = 20.0;      // seconds of waiting before the rules relax
		double PatienceFull = 45.0;       // ... and after which keep-clear is ignored too
		double ExitSlowSpeed = 3.0;       // a vehicle slower than this near the mouth of the road ahead blocks it
		double PassMargin = 0.3;          // clearance two vehicles keep between their sides where their paths run close
		double ApproachMargin = 1.5;      // a vehicle inside counts as being in its zone this far before it
		double MaxSwing = 2.5;            // the most the ends of a long vehicle are reckoned to swing out in a bend, metres
		double ClaimTime = 12.0;          // seconds a vehicle let through by the patience rule keeps the right of way (it needs time to get there)
		double GhostSeenSpeed = 3.0;      // a ghost that rolls at least this fast is seen by the vehicles at the junction it is asked about: it will be there when it says
		double HardBlock = 1.5;           // free road in metres between the mouth of the road beyond and the rear of a slow vehicle below which nobody goes on, whatever the patience
		double BehindSkipDistance = 6.0;  // a vehicle on the road a movement feeds, ahead of whoever comes out of it, does not wait for that one until it is this close (front to line) to its own line
	};

	class JunctionControl
	{
	public:
		void Init(const Network& InNet, const JunctionParams& InParams = JunctionParams());
		const JunctionParams& Parameters() const { return Params; }

		/** One tick: reads every vehicle, works out the verdicts. Vehicles that are not near a junction get none. */
		void Step(double Time, const std::vector<JunctionVehicle>& Vehicles);

		/** The verdict of a vehicle this tick (go, with no reason, when it has none). */
		const JunctionVerdict& VerdictFor(int VehicleId) const;
		SignalColor ColorOf(int Connector, double Time) const;
		/** True when the connector belongs to a signal that is not green for it now. */
		bool IsSignalised(int Connector) const;
		/** The zone of two movements for two particular vehicles: where their paths come close enough for the vehicles to touch. */
		NetZone ZoneFor(const JunctionVehicle& A, int ConnectorA, const JunctionVehicle& B, int ConnectorB) const;

		/** For tests and the inspector: with an id set, what the control weighed about that vehicle in the last step is written to DebugText. */
		int DebugId = -1;
		std::string DebugText;

		// statistics
		int StopsIssued() const { return StopCount; }
		/** The longest wait at a line seen so far, seconds. */
		double LongestWait() const { return LongestWaitSeen; }

	private:
		struct Wait
		{
			double Since = -1.0;     // first seen close to the line
			double BlockedSince = -1.0;
			bool bStopped = false;   // has stood at the line (stop signs)
			double StoppedAt = -1.0;
			double LastSeen = 0.0;
			bool bGranted = false;
			double ClaimUntil = -1.0; // the vehicle was let through by the patience rule and keeps the right of way until then
			int ExitBlockedBy = -1;   // who stands in the road this vehicle must leave by, while that is what holds it (nobody gives way to a vehicle that waits for him)
		};

		const Network* Net = nullptr;
		JunctionParams Params;
		std::unordered_map<int, JunctionVerdict> Verdicts;
		std::unordered_map<int, Wait> Waits;
		std::unordered_map<int, std::vector<int>> Inside;       // connector -> indices of the vehicles inside
		std::unordered_map<int, std::vector<int>> ApproachingTo; // connector -> indices of the vehicles heading for it
		std::unordered_map<int, std::vector<int>> RoadVehicles;  // graph road -> indices of the vehicles on it
		std::unordered_map<int, std::pair<double, int>> Senior;  // junction -> (time waited, id) of the head vehicle that has waited longest
		std::unordered_map<int, std::pair<double, int>> Claim;   // junction -> (until when, id) of the vehicle that was let through by the patience rule
		std::vector<int> LeaderOf;                              // vehicle index -> index of the vehicle ahead of it on the same approach, -1 for the head
		std::vector<int> SignalOf;                              // connector -> signal index or -1
		std::vector<int> PhaseOf;                               // connector -> phase index within that signal
		const std::vector<JunctionVehicle>* Vs = nullptr;
		double Now = 0.0;
		int StepCount = 0;
		int StopCount = 0;
		double LongestWaitSeen = 0.0;
		JunctionVerdict NoVerdict;

		double ToEndOf(const JunctionVehicle& V) const;
		JunctionVerdict Decide(const JunctionVehicle& X);
		bool Beats(const JunctionVehicle& Z, const NetConnector& ZC, const JunctionVehicle& X, const NetConnector& XC) const;
		/** The moment (absolute time) a vehicle is at its stop mark: when it stopped there, or when it will get there. First come, first served is by this. */
		double LineTime(const JunctionVehicle& V, const NetConnector& C) const;
		static double TravelTime(double Dist, double V, double A, double VMax);
		static double ThroughSpeed(const JunctionVehicle& V, const NetConnector& C);
		/** True when the vehicle can no longer stop at its line, even braking as hard as it can: it goes on and the others must make room. */
		/** The connector's setback when the vehicle can still stop short of it, else 0 (it stops at the line: it cannot keep out of the swing any more). */
		double EffectiveSetback(const JunctionVehicle& V, const NetConnector& C) const;
		bool IsCommitted(const JunctionVehicle& V) const;
		/** True while a vehicle that the patience rule let through still has the right of way. */
		bool IsClaimed(const JunctionVehicle& V) const;
		/** True when a vehicle ahead of this one on its approach has to wait (it cannot get to the junction before that one moves on), or when
		 *  Except is among the vehicles ahead of it: a vehicle never gives way to one queued behind itself. */
		bool IsBlocked(int VehicleIndex, int ExceptId) const;
		/** True when X drives or stands on the road that FC feeds, the way FC feeds it, and is still some way from his own line: whoever comes out of FC comes out
		 *  behind him (on a loop road he is the one who must not wait for the vehicle behind him). */
		bool IsAheadOnTheExitRoad(const JunctionVehicle& X, const NetConnector& FC) const;
		/** Seconds until the front of an approaching vehicle is Arc metres into its connector, accelerating towards the speed it may carry. */
		double ArrivalEta(const JunctionVehicle& V, const NetConnector& C, double Arc) const;
		/** The same for a vehicle that is already inside the connector C. */
		double InsideEta(const JunctionVehicle& V, const NetConnector& C, double Arc) const;
		/** The latest the vehicle can be Arc metres into its connector: at the speed it has now (slow vehicles are held up by something we cannot see). What
		 *  another vehicle may rely on when it counts on this one being out of the way. */
		double LatestEta(const JunctionVehicle& V, double Dist) const;
	};
}
