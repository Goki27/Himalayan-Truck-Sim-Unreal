// The sign conventions and small rules of the feel layer of the truck, in plain C++ so that a test can pin them (producer's rule 2026-10-24: write a check that measures the direction of the steering wheel and the sway).
// Unreal conventions used by the pawn: vehicle axes X forward, Y right, Z up; a POSITIVE ROLL puts the right side DOWN, a POSITIVE PITCH puts the nose UP.
// The pawn logs the real engine rotation of a test vector once (CONVENTION line of the key test log) so that this stays checked in the editor too.
#pragma once

#include <algorithm>
#include <cmath>

namespace HtsVeh
{
	struct SwayTarget
	{
		double RollDeg = 0.0;
		double PitchDeg = 0.0;
	};

	/** The body leans OUT of a bend and DIVES under braking: a left bend (acceleration to the left, AccLat < 0) gives a positive roll (right side down); braking (AccLong < 0) a negative pitch (nose down). */
	inline SwayTarget SwayTargetFor(double AccLongMs2, double AccLatMs2, double RollGainDegPerMs2, double PitchGainDegPerMs2, double LimitDeg)
	{
		SwayTarget T;
		T.RollDeg = std::clamp(-RollGainDegPerMs2 * AccLatMs2, -LimitDeg, LimitDeg);
		T.PitchDeg = std::clamp(PitchGainDegPerMs2 * AccLongMs2, -LimitDeg, LimitDeg);
		return T;
	}

	/** Angle of the steering wheel about the column axis that points FORWARD (vehicle +X), in the engine's rotation sense (FQuat about +X: positive turns counter-clockwise for the driver who looks forward).
	 *  A right turn (road wheels turned right, SteerRad > 0) turns the wheel clockwise for the driver: a NEGATIVE angle. 450 degrees at the full lock of 36 degrees: the ratio 12.5. */
	inline double SteeringWheelAngle(double RoadWheelSteerRad, double Ratio = 12.5, double MaxRad = 7.853981633974483)
	{
		return std::clamp(-RoadWheelSteerRad * Ratio, -MaxRad, MaxRad);
	}

	/** The state of the engine as the driver sees it: off at the start, E cranks it (the starter, no fuel) for CrankSeconds, then it runs; E while it runs stops it, E while it cranks does nothing. */
	struct EngineStarter
	{
		enum class State { Off, Cranking, Running };
		State S = State::Off;
		double T = 0.0;
		double CrankSeconds = 1.5;

		void Toggle()
		{
			if (S == State::Off) { S = State::Cranking; T = 0.0; }
			else if (S == State::Running) S = State::Off;
		}
		void Update(double Dt)
		{
			if (S == State::Cranking) { T += Dt; if (T >= CrankSeconds) S = State::Running; }
		}
		bool Starter() const { return S == State::Cranking; }
		bool Ignition() const { return S == State::Running; }
	};
}
