#pragma once

// Rigid-body manoeuvres on a real-width road (directive 29 Oct, Part 3.2, 3.6, 3.8): a kinematic single-track vehicle with steering lock and steering rate,
// its envelope's outline in the world, the road corridor it must stay inside (carriageway + separately recorded bays; never the verge, never past a
// wall or a drop), terrain-aware sight, and the reverse planner that answers "can this vehicle back up to that spot, and if not, why".
// Pure logic; the meeting negotiation and the scenario tests use exactly these bodies, so a plan and its execution see the same geometry.

#include "HtsEnvelope.h"
#include "HtsRoad.h"

#include <functional>

namespace Hts
{
	/** Pose of a vehicle: P is the middle of the rear axle (the reference point of a single-track model), Heading of the body (HeadingOf convention). */
	struct Pose
	{
		Vec2 P;
		double Heading = 0.0;
		Vec2 Fwd() const { return DirOfHeading(Heading); }
	};

	/** Oriented rectangle: centre, forward axis (unit), half length, half width. */
	struct Obb
	{
		Vec2 C;
		Vec2 Ax{ 1.0, 0.0 };
		double HalfL = 1.0, HalfW = 1.0;
		int Owner = -1; // vehicle id, -1 = a fixed obstacle
	};

	/** The body (or the body over the mirrors) of a vehicle at a pose. */
	HTSTRAFFICCORE_API Obb BodyBox(const VehicleEnvelope& E, const Pose& Rear, bool bMirrors);
	/** Middle of the front axle. */
	HTSTRAFFICCORE_API Vec2 FrontAxle(const VehicleEnvelope& E, const Pose& Rear);
	/** Points along the outline of a box, at most Spacing apart (corners included). */
	HTSTRAFFICCORE_API void Outline(const Obb& B, double Spacing, std::vector<Vec2>& Out);
	/** Do two boxes overlap (separating axis test)? */
	HTSTRAFFICCORE_API bool Overlap(const Obb& A, const Obb& B);
	/** Smallest distance between two boxes (0 when they overlap). */
	HTSTRAFFICCORE_API double Distance(const Obb& A, const Obb& B);

	/** A road as the hard corridor of a vehicle: road coordinates (s, d), d + to the right of increasing s. */
	struct Corridor
	{
		const Road* R = nullptr;
		/** Per sample: 1 = stopping or waiting is not allowed here (bridge, tunnel, junction box, sharp bend: Reg 22). Empty = derived from the flags. */
		std::vector<uint8_t> NoStop;
		/** Per sample: 1 = a structure (bridge or tunnel) of one-vehicle width where nobody enters while someone is coming. */
		std::vector<uint8_t> Structure;
		/** Something standing in the road (debris, a broken-down truck): from S0 to S1 it takes Depth metres of the carriageway from the edge on Side (-1 left, +1 right). */
		struct Block
		{
			double S0 = 0.0, S1 = 0.0;
			int Side = -1;
			double Depth = 0.0;
		};
		std::vector<Block> Blocks;
		/** Friction of the surface now (dry asphalt 0.8; the grip/weather session owns the real value). */
		double Mu = 0.8;
		/** Line of sight between two points over the terrain (true = clear). Empty: the corridor proxy of Road::Sight. */
		std::function<bool(const Vec3&, const Vec3&)> LineOfSight;

		bool Valid() const { return R != nullptr && R->Count() >= 2; }
		/** Road's left and right hard limits at s: lanes + the bay recorded on that side. Verges never count (D75, T-12). */
		double LeftLimit(double S) const;
		double RightLimit(double S) const;
		double Width(double S) const { return LeftLimit(S) + RightLimit(S); }
		/** The carriageway itself on one side (no bay), less any block: the edge of the normal driving line. */
		double LaneLimit(double S, int Side) const;
		/** D clamped so a body of half width HalfW keeps Margin inside both limits over the whole stretch [S0, S1] (a line into a bay only once the body is in it). */
		double ClampLine(double S0, double S1, double D, double HalfW, double Margin) const { return ClampLine(S0, S1, D, HalfW, HalfW, Margin); }
		/** The same with the extents of the body to the road's left and right of the line (a swept band on a bend is not symmetric). */
		double ClampLine(double S0, double S1, double D, double LeftExt, double RightExt, double Margin) const;
		/** Is a block on this side at s? */
		bool Blocked(double S, int Side) const;
		bool IsNoStop(double S) const;
		bool IsStructure(double S) const;
		/** Projection of a point near a known s (searches +-Window metres of road around SHint): safe on hairpins where another leg lies close. */
		bool Project(const Vec2& P, double SHint, double Window, double& OutS, double& OutD) const;
		/** Signed margin of a point inside the corridor (negative = outside), metres; also which side is nearest (-1 left, +1 right). */
		double Inside(const Vec2& P, double SHint, double& OutS, int* OutSide = nullptr, double Window = 25.0) const;
		/** Radius of the road's centreline at s (Unlimited on a straight). */
		double Radius(double S) const;
		/** Sight along the road from s driving Dir: the first road point (1.0 m above it) not visible from an eye EyeHeight above s, over the terrain. */
		double Sight(double S, int Dir, double EyeHeight = 1.2, double MaxDist = 300.0) const;
		/** Can a vehicle at Sa (eye EyeA) see one at Sb (target height Hb)? Both on this road. */
		bool CanSee(double Sa, double Da, double EyeA, double Sb, double Db, double Hb) const;
	};

	/** A vehicle moving as a kinematic single-track body: the rear axle's middle moves along the heading; heading rate = V tan(steer) / wheelbase.
	 *  Steering is limited by the lock and the steering rate, acceleration by power, traction and the brakes (HtsEnvelope physics). */
	struct KinematicBody
	{
		const VehicleEnvelope* Env = nullptr;
		Pose Rear;
		double V = 0.0;     // along the heading (negative = reversing)
		double Steer = 0.0; // road wheel angle, rad, + = right
		double Odometer = 0.0;

		/** One step: steer towards SteerWanted, speed towards VWanted (capped by what the vehicle can do on Grade with Mu). */
		void Step(double Dt, double VWanted, double SteerWanted, double Grade, double Mu);
		Obb Box(bool bMirrors) const { return BodyBox(*Env, Rear, bMirrors); }
		Vec2 FrontAxlePos() const { return FrontAxle(*Env, Rear); }
		double MaxSteer() const { return DegToRad(Env->MaxSteerDeg); }
	};

	/** Extents of the swept band to the driver's own left (OutOwn) and right (OutOther) of the front axle's line at s, driving Dir: the bend's inside
	 *  takes the off-tracking (SweptOnArc on the inner-lane radius); half the body width on a straight; far too wide where the bend is tighter than the lock. */
	HTSTRAFFICCORE_API void SweptExtents(const Corridor& C, const VehicleEnvelope& E, double S, int Dir, double& OutOwn, double& OutOther);

	/** The line a controller aims at keeps this far from an edge: the 0.15 m that is checked plus 0.05 m for its own tracking error. */
	constexpr double ControlEdgeMargin = 0.20;

	/** Steering that makes the FRONT axle follow the line (s, d) of the corridor going Dir (forward driving; the swept band of SweptOnArc assumes this).
	 *  Curvature feed-forward + heading and cross-track feedback. */
	HTSTRAFFICCORE_API double SteerForward(const Corridor& C, const KinematicBody& B, int Dir, double TargetD, double SHint);
	/** Steering that makes the REAR axle follow the line (s, d) backwards (Dir is the vehicle's facing direction; it moves towards -Dir). */
	HTSTRAFFICCORE_API double SteerReverse(const Corridor& C, const KinematicBody& B, int Dir, double TargetD, double SHint);

	/** Pose of a vehicle standing on the corridor with the middle of its body at (s, d), facing Dir. */
	HTSTRAFFICCORE_API Pose PoseOnRoad(const Corridor& C, const VehicleEnvelope& E, double S, double D, int Dir);
	/** s of the middle of the body of a vehicle at a pose (projected near SHint). */
	HTSTRAFFICCORE_API double BodyS(const Corridor& C, const VehicleEnvelope& E, const Pose& Rear, double SHint);

	/** Smallest margin of the body's outline inside the corridor after keeping EdgeMargin from a plain edge and DropMargin from a drop (negative: too close
	 *  or off the road); OutWhere = s of the worst point, OutSide -1 left / +1 right. */
	HTSTRAFFICCORE_API double BodyEdgeMargin(const Corridor& C, const VehicleEnvelope& E, const Pose& Rear, double SHint, double EdgeMargin = 0.0, double DropMargin = 0.0,
		double* OutWhere = nullptr, int* OutSide = nullptr);

	struct ReverseRequest
	{
		VehicleEnvelope Env;
		Pose Start;
		int Dir = 1;                 // the way the vehicle faces along the road; reversing moves towards -Dir
		double TargetS = 0.0;        // middle of the body at the end
		double TargetD = 0.0;        // line the rear axle follows
		double MaxDistance = 100.0;  // game policy: Reg 18 allows reversing only as far as needed
		double Speed = 1.0;          // m/s, walking pace (game policy)
		double EdgeMargin = 0.15;    // wheels and body this far inside a plain edge
		double DropMargin = 0.30;    // and this far from a drop (game policy: the outer edge of a hill road crumbles)
		double ObstacleGap = 0.5;    // to anything behind
		/** The start pose may already overhang the edge (a long vehicle on a tight bend): it is accepted, and for the first body length the body may not get
		 *  worse than it started (it retraces its own way); the margins rule from there on. Off: a start off the road is no plan. */
		bool bStartOverhang = false;
		double Dt = 0.05;
		std::vector<Obb> Obstacles;  // other vehicles (their boxes over the mirrors), fixed obstacles
	};

	struct ReverseResult
	{
		bool bFeasible = false;
		std::string Reason;               // why not (or "ok")
		double Distance = 0.0;            // driven backwards (of the rear axle)
		double MinEdgeMargin = Unlimited; // smallest margin to the corridor edge along the way
		double MinObstacleGap = Unlimited;
		double Line = NoValue;            // the line the rear axle followed (the one asked for or a neighbour)
		double FailS = NoValue;           // where it failed
		std::vector<Pose> Path;           // sampled every ~0.5 m
		Pose End;
	};

	/** Simulates the reverse with the vehicle's own steering limits and checks every outline point against the corridor and the obstacles at
	 *  every step. Never shortens a margin to make it fit. */
	HTSTRAFFICCORE_API ReverseResult PlanReverse(const Corridor& C, const ReverseRequest& Q);
}
