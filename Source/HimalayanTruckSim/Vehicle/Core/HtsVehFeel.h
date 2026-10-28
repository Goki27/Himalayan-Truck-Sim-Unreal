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

	/** The steering lock the driver gets at a speed, as a fraction of the full lock: the road-wheel angle at which the lateral acceleration of the bend, v^2 tan(delta) / L, stays at MaxLatMs2 (default 0.4 g:
	 *  the most a laden truck can take without tipping on dry asphalt, measured by Robust_Player_Slams_The_Steering_At_Speed); full lock up to walking pace, 4 % of it at the highest speeds. The pawn multiplies the
	 *  key or the stick by it. A real driver does the same with the hands: a few degrees of the wheel at 80 km/h. */
	inline double SteerLimitFor(double SpeedMs, double WheelbaseM, double MaxSteerRad, double MaxLatMs2 = 3.9)
	{
		const double V2 = std::max(SpeedMs * SpeedMs, 1e-3);
		const double Delta = std::atan(std::max(0.1, WheelbaseM) * MaxLatMs2 / V2);
		return std::clamp(Delta / std::max(0.05, MaxSteerRad), 0.04, 1.0);
	}


	/** The lateral acceleration a driver takes a bend at with the keys held, m/s2, by speed: AASHTO's design side-friction factors ("based on driver comfort": 0.38 at 10 mph down to 0.12 at 60 mph,
	 *  Green Book Fig. 3-6 via FHWA-HRT-14-020), never above the static rollover threshold of a laden truck (0.35 g: FHWA, UMTRI); the steering lock of a held key follows from it (SteerLimitFor).
	 *  TRUCK_PHYSICS_REFERENCE.md section 11. */
	inline double ComfortLatMs2(double SpeedMs)
	{
		constexpr int N = 6;
		constexpr double Kmh[N] = { 16.1, 32.2, 48.3, 64.4, 80.5, 96.6 }, F[N] = { 0.38, 0.26, 0.20, 0.17, 0.14, 0.12 };
		const double K = std::isfinite(SpeedMs) ? std::fabs(SpeedMs) * 3.6 : 0.0;
		double Fs = F[N - 1];
		if (K <= Kmh[0]) Fs = F[0];
		else for (int I = 0; I < N - 1; ++I) if (K < Kmh[I + 1]) { Fs = F[I] + (F[I + 1] - F[I]) * (K - Kmh[I]) / (Kmh[I + 1] - Kmh[I]); break; }
		return std::min(Fs, 0.35) * 9.80665;
	}

	/** The steering a driver gets from the keys or the stick (the pawn's rules, moved here so that a test can pin them). A held key is the driver's hands turning the steering wheel: at HandRate degrees a second of
	 *  the steering wheel, slower as the speed rises, through the truck's steering ratio, up to the lock the speed allows for a comfortable bend (SteerLimitFor with ComfortLatMs2); let go, the hands unwind
	 *  it as fast, and the self-aligning torque of the loaded front tyres and the speed help, never an overshoot (power steering with its damper). The stick is not ramped by the hand; the road wheels follow
	 *  with a lag of 0.2 s (first order, rate 5 per second). The producer, 2026-10-28: "the steering is still moving very fast" (a held key used to take the road wheels to the full lock in 1.1 s whatever the
	 *  lock: 40 degrees a second of the road wheels, about 970 degrees a second of a truck's steering wheel, the rate of an emergency swerve). Numbers: TRUCK_PHYSICS_REFERENCE.md section 11. */
	class SteeringFeel
	{
	public:
		double SteerRatio = 24.2;          // steering-wheel degrees per road-wheel degree: the middle of a heavy truck's steering gear (Bosch Servocom 8098: 22.2-26.2), the linkage taken as 1
		double HandRateLow = 540.0;        // deg/s of the steering wheel, hand over hand at a walking pace: 1.5 turns a second (design value: no measured figure found; an emergency swerve holds 963 deg/s, NHTSA)
		double HandRateHigh = 90.0;        // deg/s at speed: brisk driving stays under 90 deg/s 99.5 % of the time (US patent 9,969,425)
		double HandSlowFromMs = 2.0, HandSlowToMs = 16.7;   // the hand slows between these speeds (7 and 60 km/h)
		double PadRate = 6.0, LagRate = 5.0;                                      // per second
		double AlignGain = 0.6;                                                   // extra return rate (x the hand's) at 2000 N m of self-aligning torque
		double SpeedGain = 0.5;                                                   // extra return rate (x the hand's) at 30 m/s

		/** The share of the lock a second the hands give at a speed (the key's rate). */
		double KeyRate(double SpeedMs, double MaxSteerRad) const
		{
			const double V = std::isfinite(SpeedMs) ? std::fabs(SpeedMs) : 0.0, LockDeg = std::isfinite(MaxSteerRad) ? MaxSteerRad * 57.29577951308232 : 0.0;
			const double Hand = HandRateLow + (HandRateHigh - HandRateLow) * std::clamp((V - HandSlowFromMs) / std::max(0.1, HandSlowToMs - HandSlowFromMs), 0.0, 1.0);
			return Hand / std::max(1.0, SteerRatio) / std::max(1.0, LockDeg);
		}

		/** One tick: Axis -1..1 (the keys or the stick), SpeedMs along the truck, SelfAligningNm of the steered axles (VehicleOut::SelfAligningNm). Returns the steering input for the vehicle, -1..1. */
		double Update(double Dt, double Axis, bool bPad, double SpeedMs, double SelfAligningNm, double WheelbaseM, double MaxSteerRad)
		{
			if (!(Dt > 0.0) || !std::isfinite(Dt)) return Lagged;
			const double Ax = std::isfinite(Axis) ? std::clamp(Axis, -1.0, 1.0) : 0.0;
			const double V = std::isfinite(SpeedMs) ? SpeedMs : 0.0;
			const double Lock = std::isfinite(MaxSteerRad) ? MaxSteerRad : 0.0;
			const double Target = Ax * SteerLimitFor(V, WheelbaseM, Lock, ComfortLatMs2(V));
			double Rate = bPad ? PadRate : KeyRate(V, Lock);
			if (!bPad && std::fabs(Ax) <= 0.01)
			{
				// let go: the wheel spins back through the palms at the walking-pace hand rate, quicker with the pull of the road and the speed (the hand only slows when it turns in at speed)
				const double Sa = std::isfinite(SelfAligningNm) ? std::fabs(SelfAligningNm) : 0.0;
				Rate = KeyRate(0.0, Lock) * (1.0 + AlignGain * std::clamp(Sa / 2000.0, 0.0, 1.0) + SpeedGain * std::clamp(std::fabs(V) / 30.0, 0.0, 1.0));
			}
			const double Step = Rate * Dt, D = Target - Smooth;
			Smooth = std::fabs(D) <= Step ? Target : Smooth + (D > 0.0 ? Step : -Step);
			Lagged += (Smooth - Lagged) * std::clamp(Dt * LagRate, 0.0, 1.0);
			return Lagged;
		}

		double SmoothValue() const { return Smooth; }
		double LaggedValue() const { return Lagged; }
		void Reset() { Smooth = Lagged = 0.0; }

	private:
		double Smooth = 0.0, Lagged = 0.0;
	};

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
