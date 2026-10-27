// Wheel steering: the angle of a real steering wheel (lock to lock, 180 .. 1080 degrees as the player sets it) to the fraction of full road-wheel lock the truck gets. Speed sensitivity is OFF by
// default for wheels (a wheel has its own feel; the keyboard and the pad get theirs in SteeringFeel) and the same curve as the keys when on: full lock at walking pace, a third of it at 20 m/s.
#pragma once

namespace HtsInp
{
	struct SteerConfig
	{
		double LockToLockDeg = 900.0;    // 180 .. 1080: the turn of the steering wheel (end to end) that gives full road-wheel lock
		double DeviceRangeDeg = 900.0;   // 90 .. 2520: the turn of the real wheel from end stop to end stop (the axis covers this)
		bool bSpeedSensitive = false;
	};

	bool Sanitise(SteerConfig& C);

	/** Cal is the calibrated wheel axis (-1..1 over the whole range of the device). Returns -1..1 of full road-wheel lock (+ = right), already scaled for the speed when the config asks for it. */
	double WheelToSteer(const SteerConfig& C, double Cal, double SpeedMs);

	/** 1 at walking pace down to 1/3 at 20 m/s (the keyboard curve), smooth in between. */
	double SpeedScale(double SpeedMs);
}
