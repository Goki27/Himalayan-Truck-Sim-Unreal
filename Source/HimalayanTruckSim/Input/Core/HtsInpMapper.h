// The mapper: every frame it reads the keys the profile names, calibrates them and gives the truck ONE DriveFrame (Contract: the physics session reads Throttle, Brake, Clutch, Steer, Handbrake and the
// shifter's gear request, the pawn merges them with the keyboard). Lost devices fade to neutral instead of snapping, a wheel does not need the key ramp (bSteerAbsolute), and the gear request is sent only
// while the lever and the truck disagree and the clutch allows it.
#pragma once

#include <climits>
#include <functional>
#include <string>

#include "Input/Core/HtsInpProfile.h"

namespace HtsInp
{
	/** What the truck tells the mapper back. */
	struct VehicleFeedback
	{
		int CurrentGear = 0;               // -1 R, 0 N, 1..
		double SpeedMs = 0.0;
		bool bClutchRequired = false;      // Pure real: a gear request is only sent while the clutch pedal is down (the driveline would refuse and grind otherwise)
		bool bClutchDown = false;          // the clutch is down by the key or the pad (a device clutch pedal over half way counts as well)
		bool bShifting = false;
	};

	struct DriveFrame
	{
		bool bHasThrottle = false, bHasBrake = false, bHasClutch = false, bHasSteer = false, bHasHandbrake = false;
		double Throttle = 0.0, Brake = 0.0, Clutch = 0.0, Steer = 0.0, Handbrake = 0.0;    // 0..1 (Steer -1..1, + = right; Clutch 1 = pedal down)
		bool bSteerAbsolute = false;       // the steering value is the wheel's angle: no key ramp, no extra speed lock
		int GearRequest = INT_MIN;         // absolute gear from the lever, INT_MIN = none this tick
		int LeverGear = INT_MIN;           // the lever's own position (HUD), INT_MIN = no shifter
		bool bShifterInvalid = false;      // two gates at once
		bool bDeviceLost = false;          // a bound device went away this frame (the glue shows a toast)
		bool bActivity = false;            // any bound axis moved noticeably: the help line switches to the wheel
	};

	/** Keyboard and device together: the larger of the two for the pedals (so a key still works with a wheel plugged in), the key when a steering key is held, else the wheel. */
	struct Merged
	{
		double Throttle = 0.0, Brake = 0.0, Clutch = 0.0, Steer = 0.0;
		bool bSteerAbsolute = false;
	};
	Merged Merge(const DriveFrame& F, double KeyThrottle, double KeyBrake, double KeyClutch, double KeySteerAxis);

	using Sampler = std::function<bool(const std::string& EngineKey, double& Value)>;   // false: that key has no device now

	class Mapper
	{
	public:
		void Reset();
		DriveFrame Update(double Dt, const InputProfile& P, const SlotTable& Slots, const Sampler& Sample, const VehicleFeedback& Feed);

		static constexpr double FadeRatePerS = 4.0;       // a lost axis returns to neutral at this rate
		static constexpr int LostAfterBadFrames = 30;     // NaN samples in a row before an axis counts as lost
		static constexpr double GearRepeatS = 0.2;        // a refused gear request is repeated this often
		static constexpr double ClutchBite = 0.7;         // the driveline refuses a gear below 0.65 of the clutch pedal and counts a grind (physics session, HtsVehClutch.h): ask only above this

	private:
		struct Chan
		{
			AxisState St;
			double Out = 0.0;
			bool bLive = false;       // had a good sample and has not been lost
			bool bLostReported = false;
			double Prev = 0.0;
		};
		Chan C[static_cast<int>(Role::Count)];
		ShifterTracker Shifter;
		double GearTimer = 0.0;
		int LastRequested = INT_MIN;
	};
}
