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

	/** The steering a driver gets from the keys or the stick (the pawn's rules, moved here so that a test can pin them). A held key ramps the steering like ETS: fast at first, easing into the lock (the ramp
	 *  x = 1 - (1 - t / PressS)^Ease: about 35 % of the lock in the first quarter second, the full lock at a walking pace in PressS), a smaller angle sooner; let go, it comes back in about ReturnS, quicker with
	 *  the self-aligning torque of the loaded front tyres and the speed, never an overshoot. The lock of a held key: the whole lock up to the speed of a hairpin, from there the comfortable bend
	 *  (SteerLimitFor with ComfortLatMs2). The stick is not eased (a rate of PadRate); the road wheels follow with the lag of the power steering. History: D-STEER1 (2026-10-28 noon) slowed the key to a hand
	 *  on a truck wheel (2.0 s to the lock); the producer the same evening: "too slow and not responsive now", the head: an ETS-like ramp (D-STEER2). Numbers: TRUCK_PHYSICS_REFERENCE.md section 11. */
	class SteeringFeel
	{
	public:
		double PressS = 1.15;              // s of the ramp from the centre to the full lock with a key held at a walking pace (the head: ETS-like 1.0-1.2 s)
		double ReturnS = 0.4;              // s of the ramp from the full lock back to the centre when the key is let go at a walking pace (the road wheels are under 1 deg after about 0.5 s: the head's 0.5 s)
		double Ease = 3.0;                 // the shape of the ramp: 1 = a straight ramp, more = faster at first and easing into the lock (3: about 35 % of the lock at the road wheels in 0.25 s)
		double PadRate = 6.0, LagRate = 8.0;                                      // per second; the road wheels lag 0.12 s behind (hydraulic power steering: 0.1-0.2 s)
		double AlignGain = 0.6;                                                   // the return is quicker by this share at 2000 N m of self-aligning torque ...
		double SpeedGain = 0.5;                                                   // ... and by this share at 30 m/s
		double HairpinFullKmh = 20.0, HairpinFadeKmh = 30.0;                      // the whole lock up to 20 km/h (a hairpin), the comfortable bend's lock from 30 km/h
		// D-STEER3 (producer 2026-11-01, "turning left or right it is not moving"): the comfortable bend alone kept a held key out of a hill road's bends (55 m at 40 km/h). A key held past
		// TightenAfterS widens the lock over TightenS to the bend at LimitLatMs2, the laden truck's static rollover threshold (0.35 g: FHWA, UMTRI; the cap of ComfortLatMs2 too). The two
		// times are design values (risk: feel, judged by the producer); a tap stays the comfortable correction.
		double TightenAfterS = 0.4, TightenS = 1.0, LimitLatMs2 = 0.35 * 9.80665;

		/** The share of the lock a key may reach at a speed after being held HeldS seconds: the whole lock at a hairpin's speed, from there the comfortable bend, widening to the truck's
		 *  limit while the key stays held (never less than the comfortable bend or the hairpin). */
		double LockFor(double SpeedMs, double WheelbaseM, double MaxSteerRad, double HeldForS = 0.0) const
		{
			const double V = std::isfinite(SpeedMs) ? std::fabs(SpeedMs) : 0.0;
			const double Hairpin = 1.0 - std::clamp((V * 3.6 - HairpinFullKmh) / std::max(0.1, HairpinFadeKmh - HairpinFullKmh), 0.0, 1.0);
			const double Comfort = ComfortLatMs2(V);
			const double Grow = std::clamp(((std::isfinite(HeldForS) ? HeldForS : 0.0) - TightenAfterS) / std::max(0.05, TightenS), 0.0, 1.0);
			const double Lat = Comfort + (std::max(Comfort, LimitLatMs2) - Comfort) * Grow;
			return std::max(SteerLimitFor(V, WheelbaseM, std::isfinite(MaxSteerRad) ? MaxSteerRad : 0.0, Lat), Hairpin);
		}

		/** One tick: Axis -1..1 (the keys or the stick), SpeedMs along the truck, SelfAligningNm of the steered axles (VehicleOut::SelfAligningNm). Returns the steering input for the vehicle, -1..1. */
		double Update(double Dt, double Axis, bool bPad, double SpeedMs, double SelfAligningNm, double WheelbaseM, double MaxSteerRad)
		{
			if (!(Dt > 0.0) || !std::isfinite(Dt)) return Lagged;
			const double Ax = std::isfinite(Axis) ? std::clamp(Axis, -1.0, 1.0) : 0.0;
			const double V = std::isfinite(SpeedMs) ? SpeedMs : 0.0;
			// how long the key (or the stick) has been held to one side: a held key widens the lock (LockFor); let go or the other side starts gentle again
			const double Side = std::fabs(Ax) > 0.01 ? (Ax > 0.0 ? 1.0 : -1.0) : 0.0;
			HeldS = Side != 0.0 && Side == HeldSide ? std::min(HeldS + Dt, 10.0) : (Side != 0.0 ? std::min(Dt, 10.0) : 0.0);
			HeldSide = Side;
			const double Target = Ax * LockFor(V, WheelbaseM, MaxSteerRad, HeldS);
			const double D = Target - Smooth;
			double Rate = PadRate;
			if (!bPad)
			{
				// the ease-out ramp dx/dt = Ease / T x |D|^((Ease - 1) / Ease) (shares of the whole lock): from the centre the whole lock takes T, a smaller angle less, the last of it eases in
				double T = PressS;
				if (std::fabs(Ax) <= 0.01)
				{
					const double Sa = std::isfinite(SelfAligningNm) ? std::fabs(SelfAligningNm) : 0.0;
					T = ReturnS / (1.0 + AlignGain * std::clamp(Sa / 2000.0, 0.0, 1.0) + SpeedGain * std::clamp(std::fabs(V) / 30.0, 0.0, 1.0));
				}
				const double E = std::max(1.0, Ease);
				Rate = E / std::max(0.05, T) * std::pow(std::max(std::fabs(D), 1e-3), (E - 1.0) / E);
			}
			const double Step = Rate * Dt;
			Smooth = std::fabs(D) <= Step ? Target : Smooth + (D > 0.0 ? Step : -Step);
			Lagged += (Smooth - Lagged) * std::clamp(Dt * LagRate, 0.0, 1.0);
			return Lagged;
		}

		double SmoothValue() const { return Smooth; }
		double LaggedValue() const { return Lagged; }
		void Reset() { Smooth = Lagged = HeldS = HeldSide = 0.0; }
		/** An absolute device (a steering wheel) steers meanwhile: the keys take over from its angle (a share of the lock), not from where they last left the wheels. */
		void Hold(double Share) { Smooth = Lagged = std::isfinite(Share) ? std::clamp(Share, -1.0, 1.0) : 0.0; HeldS = HeldSide = 0.0; }

	private:
		double Smooth = 0.0, Lagged = 0.0;
		double HeldS = 0.0, HeldSide = 0.0;                                       // seconds the key has been held to one side, and which side (-1, 0, 1)
	};

	/** The service-brake pedal a driver gets from the brake key (the pawn's rule; the head, 2026-10-28: an ETS-like S key, "fast onset then easing"): the foot goes down fast and eases onto the full
	 *  pedal, x = 1 - (1 - t / PressS)^Ease (a tap of 0.15 s gives a light brake of about half the pedal, held it is full after about 0.45 s); let go, the foot comes off in ReleaseS. A pad's trigger or a
	 *  pedal (bAnalogue) is the position itself. The air in the chambers follows the pedal by itself (Vehicle::Step, FMVSS 121 / R13). Test_BrakeFeel.cpp. */
	class BrakePedalFeel
	{
	public:
		double PressS = 0.55, Ease = 2.0, ReleaseS = 0.12;

		double Update(double Dt, double Key, bool bAnalogue)
		{
			if (!(Dt > 0.0) || !std::isfinite(Dt)) return Pedal;
			Dt = std::min(Dt, 0.25);
			const double Want = std::isfinite(Key) ? std::clamp(Key, 0.0, 1.0) : 0.0;
			if (bAnalogue) { Pedal = Want; return Pedal; }
			const double D = Want - Pedal;
			// down: the ease-out dx/dt = Ease / PressS x (Want - x)^((Ease - 1) / Ease); up: straight off
			const double E = std::max(1.0, Ease);
			const double Rate = D > 0.0 ? E / std::max(0.05, PressS) * std::pow(std::max(D, 1e-3), (E - 1.0) / E) : 1.0 / std::max(0.02, ReleaseS);
			const double Step = Rate * Dt;
			Pedal = std::fabs(D) <= Step ? Want : Pedal + (D > 0.0 ? Step : -Step);
			return Pedal;
		}
		double Value() const { return Pedal; }
		void Reset() { Pedal = 0.0; }
	private:
		double Pedal = 0.0;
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
