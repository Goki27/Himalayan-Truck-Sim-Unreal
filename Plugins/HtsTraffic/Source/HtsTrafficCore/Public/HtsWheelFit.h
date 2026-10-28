#pragma once

// How a traffic vehicle's wheels and body move on screen. The core says where a vehicle is, how fast and which way it turns; this says
// how far each wheel rolls (its own radius), which way the front wheels point (the turn read backwards through a one-track model, right in
// reverse too), and how the body and each wheel lie on the ground: a plane fitted through the traces under the wheels (exact on a grade,
// no lag), the body's pitch and roll lightly smoothed (a road mesh's triangles must not shake it), and a little suspension travel per wheel
// that keeps every tyre on the road under the smoothed body, over a stone or a kerb. Producer, 2026-10-26: "they move wrongly: tyres not
// rolling or steering properly".
// Vehicle frame: x forward, y right, z up, metres; a hub's z is its tyre's radius (the catalogue's rigging convention: ground z 0).

#include "HtsCoreTypes.h"

#include <vector>

namespace Hts
{
	/** A wheel's roll angle after Dt (radians, about its axle; positive = the top of the tyre forward), wrapped into [0, 2 pi). */
	HTSTRAFFICCORE_API double RollStep(double Angle, double SpeedMs, double RadiusM, double Dt);
	/** The front wheels' steering angle (radians, positive = right) for a heading that turns at YawRate (rad/s, positive = right) at a signed
	 *  speed: atan(yaw rate x wheelbase / speed), within the lock; 0 while (nearly) standing. */
	HTSTRAFFICCORE_API double SteerFromTurn(double YawRate, double SpeedMs, double WheelbaseM, double MaxSteer);

	struct WheelFitParams
	{
		double Travel = 0.08;      // each wheel's suspension, up and down from rest (m)
		double AngleRate = 10.0;   // how fast the body's pitch and roll follow the ground (1/s)
		double RecoverRate = 8.0;  // with no trace at all: how fast the body eases to the core's own height and level (1/s)
		double HoldSeconds = 0.5;  // ... after holding its last pose this long (one missed frame must not pop the car)
		// what is road: the core knows the road's own height under the vehicle (CoreZ at CoreAtX along the body, rising CoreGrade per metre forward; not
		// finite: see GradeSlack). A trace further off it than MaxStep (a kerb, a stone, a pothole) plus CrossFall per metre sideways and the grade's
		// own slack per metre along is a parapet's top, a wall or the valley past the edge (producer, 2026-10-28: cars climbing the parapet at a hairpin)
		double MaxStep = 0.45;
		double CrossFall = 0.10;
		double GradeSlack = 0.05;  // per metre along, the grade known (given, the last fitted pitch, or on a first frame the fore-aft slope of the traces: a wall lifts both wheels of a side alike)
		double CoreAtX = 0.0;
		double CoreGrade = NoValue;
		// the body never tilts past what a road and a kerb can do (rad): 21.8 deg either way (a 28 % grade, 15.6 deg, along or across it: a car turning
		// across a steep road; a 0.78 m parapet under one side of a 1.4 m track is 29 deg)
		double MaxRoll = 0.38;
		double MaxPitch = 0.38;
	};

	struct WheelFitState
	{
		bool bInit = false;
		double Z = 0.0;              // the body origin's height (on the ground under the body centre)
		double Pitch = 0.0;          // nose up positive (rad)
		double Roll = 0.0;           // left side up positive (rad)
		std::vector<double> Offset;  // each wheel's suspension: its hub up (+) or down (-) from rest, along the body's up (m)
		double MissFor = 0.0;        // seconds every trace has missed
		int Rejected = 0;            // the last frame: traces not taken as ground (off the core's road), and the highest of them over it (m)
		double RejectedHigh = 0.0;
	};

	/** One frame. Hubs: the vehicle's hubs; GroundZ: the world height traced under each (not finite = missed); CoreZ: the core's own height
	 *  for the vehicle, used when every trace missed. */
	// Radii: each tyre's own radius when it is not its hub's height (measured from the tyre mesh): the suspension takes the difference.
	HTSTRAFFICCORE_API void FitWheels(const std::vector<Vec3>& Hubs, const std::vector<double>& GroundZ, double CoreZ, double Dt, const WheelFitParams& Params, WheelFitState& State,
		const std::vector<double>* Radii = nullptr);
	/** Where a hub is (world height, and its x and y relative to the body origin) under the fitted body, its suspension included. */
	HTSTRAFFICCORE_API Vec3 WheelHubWorld(const Vec3& Hub, const WheelFitState& State, size_t Index);
	/** The ground under a wheel between two traces: the last traced height carried on along the grade of the last two traces, in the way the
	 *  wheel moved (at most 1:1; flat when it did not move). NaN without a last trace. */
	HTSTRAFFICCORE_API double GroundAhead(double LastZ, const Vec2& LastXY, double PrevZ, const Vec2& PrevXY, const Vec2& NowXY);
}
