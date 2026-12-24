#pragma once

// How a traffic vehicle is SHOWN moving, between the brain's targets (HtsDriver: s, d, speed on its road) and the screen. The brain
// stays as it is; this layer makes the drawn vehicle drive like a vehicle (Docs/Research/TRAFFIC_MOTION_REFERENCE.md):
// - the front axle runs on the brain's line (smoothed over a short stretch, so it starts turning a moment before a bend), the rear axle
//   follows it without ever sliding sideways (the exact no-slip constraint: a tractrix): the body yaws into a lane change instead of
//   sliding sideways, and a long vehicle's rear runs inside its front on a bend (off-tracking, R - sqrt(R^2 - L^2));
// - the steer angle is the geometry's own: the angle between where the front axle goes and where the body points;
// - pitch and roll on springs per vehicle class (dive under braking, squat pulling away, roll out of a bend); two-wheelers lean;
// - small, slow wander and the way a driver on the left takes a bend, only while the brain is just cruising.
// Samples from the brain come at the simulation rate; Interpolate gives the one for any render time in between.

#include "HtsCoreTypes.h"

namespace Hts
{
	class Road;
	class Driver;
	class TrafficWorld;
	struct VehicleType;
	struct WorldVehicle;

	/** The brain's state at one simulation tick, in world space. */
	struct BrainSample
	{
		Vec3 FrontTarget;          // where the front axle should be: the brain's line 0.6 half lengths ahead of its s, smoothed over a stretch
		double Grade = 0.0;        // the road's rise per metre there, the way it drives (the drawing's check of each wheel's trace, Hts::FitWheels)
		Vec2 Tangent;              // the line's direction there (the way the vehicle drives)
		double Curvature = 0.0;    // of the line there, 1/m: + = the heading angle grows (atan2 of the forward), - = the other way
		double LateralRate = 0.0;  // m/s the target moves to the left of the line (a lane change, a pull-in): LinkSamples sets it
		double LeftD = 0.0;        // the brain's own sideways place, metres to its left of the road's centre line (for LateralRate)
		int Dir = 1;               // the way it drives its road (LateralRate only between samples on the same road and way)
		double Speed = 0.0;        // m/s, signed (negative reversing)
		double Accel = 0.0;        // m/s2 along the way it drives
		double Time = 0.0;         // seconds (the world's clock)
		int Road = -1;
		bool bCruising = false;    // the brain is only following its lane: wander and the bend line may show
		bool bValid = false;
	};

	/** Per vehicle class: how its body moves on its springs. Roll and pitch in degrees per g; the springs' natural frequency (Hz) and
	 *  damping ratio; the front wheels' lock (the shown steer never goes past it) and the rate a driver of the class turns them at (the
	 *  line's smoothing is sized so the geometry stays within it; Test_Motion checks that, nothing clamps it). */
	struct MotionClass
	{
		double RollDegPerG = 5.0, PitchDegPerG = 3.0, Hz = 1.4, Damping = 0.6;
		double SteerRateDeg = 25.0, MaxSteerDeg = 35.0;
		double Wander = 0.15;      // metres, the slow sideways wander's amplitude while cruising
		bool bLean = false;        // a two-wheeler: leans into bends instead of rolling out of them
	};

	HTSTRAFFICCORE_API MotionClass MotionClassOf(const VehicleType& T);

	struct MotionState
	{
		bool bInit = false;
		Vec2 Front, Rear;          // the axles, world xy
		double Z = 0.0;
		double Steer = 0.0;        // radians, + = the way the heading angle grows (as Curvature)
		double Pitch = 0.0, PitchVel = 0.0, Roll = 0.0, RollVel = 0.0;
		double Lean = 0.0;
		double Yaw = 0.0, YawRate = 0.0;
		double Phase = 0.0;        // the wander's own clock
		double Offset = 0.0;       // the wander + bend line shown now, metres to the left of the brain's line
		Vec2 Hold;                 // standing: how far the shown front axle is from the brain's line (a sideways creep it cannot make)
		Vec2 Fix;                  // a jump of the brain's line no vehicle could drive (a route picked late, a re-plan), still being made up
	};

	/** What to draw. Forward is the body's direction; Centre the middle between the axles (as TrafficWorld::PoseOf). */
	struct ShownPose
	{
		Vec3 Centre;
		Vec2 Forward;
		Vec2 FrontAxle, RearAxle;
		double Yaw = 0.0, Steer = 0.0, Pitch = 0.0, Roll = 0.0, Lean = 0.0, Speed = 0.0;
	};

	/** The brain's sample of a driver on its road now (past the road's end the line runs straight on). */
	HTSTRAFFICCORE_API BrainSample SampleOf(const Road& R, const Driver& B, double Time);
	/** The same along the vehicle's own route: past the end of its road the line follows the connector it takes and the road after it.
	 *  FrontAxleAhead (m ahead of the brain's s) and Wheelbase: the drawn model's own (its hubs); anything not positive and finite: the
	 *  brain's own figures (0.6 and 1.2 half lengths). */
	HTSTRAFFICCORE_API BrainSample SampleOf(const TrafficWorld& W, const WorldVehicle& V, double FrontAxleAhead = -1.0, double Wheelbase = -1.0);
	/** Links a new sample to the one before it (its sideways rate, from the two): the curve Interpolate draws then runs on through every
	 *  sample without a kink. */
	HTSTRAFFICCORE_API void LinkSamples(const BrainSample& Previous, BrainSample& Next);
	/** A first sample's own past: the same Dt seconds earlier, wound back along its own velocity (so a vehicle drawn from its first sample
	 *  moves at once, instead of standing still until the second one). */
	HTSTRAFFICCORE_API BrainSample OneStepBefore(const BrainSample& First, double Dt);
	/** The sample at time T between A (earlier) and B (later): the front target on a cubic through both at their speeds, the rest
	 *  blended. Outside [A.Time, B.Time] it holds the nearer one; two samples more than 5 m apart (a respawn) are not blended. */
	HTSTRAFFICCORE_API BrainSample Interpolate(const BrainSample& A, const BrainSample& B, double T);
	/** The time the vehicles are drawn at this frame, Dt after the last one (Drawn; negative = the first frame): a step behind the newest
	 *  sample (Now). Only one step is kept to draw in, so it stays within it: further back every vehicle would stand still between steps. */
	HTSTRAFFICCORE_API double DrawTime(double Drawn, double Now, double Step, double Dt);
	/** One render frame: the front axle to the sample, the rear after it, the body on its springs, Dt seconds. Wheelbase in metres; Seed
	 *  per vehicle (the wander's own phase). A target more than 12 m from the shown front axle (a spawn, a respawn) starts it afresh. */
	HTSTRAFFICCORE_API ShownPose MotionStep(const BrainSample& S, double Wheelbase, const MotionClass& C, unsigned Seed, double Dt, MotionState& State);
}
