// Force feedback and vibration as a pure model: from the numbers of the truck simulation (self-aligning torque of the front tyres, road roughness, engine speed, impacts) to the few numbers a device
// sink needs: a constant force on the steering axis, a centring spring, a damper, two vibrations (road, engine) and the two rumble motors of a pad. No Unreal types, no device calls: the sinks
// (DirectInput effects for wheels, the engine's rumble for pads) only copy FfbOut to the hardware. Safety lives here so every sink has it: a clamp the player cannot raise above 0.9 of the motor,
// a slew limit so the wheel is never kicked from one side to the other in one frame, NaN and stalls (a frame longer than 0.25 s) give zero force, and pause or an engine-off truck on the
// ground get no force at all except the centring spring.
#pragma once

#include <string>
#include <string_view>

namespace HtsInp
{
	/** The player's force feedback settings (Controls > Devices). All fields are 0..1 sliders unless noted. */
	struct FfbSettings
	{
		bool bEnabled = true;
		double Strength = 0.7;        // the overall slider: scales the constant force and the vibrations
		double SelfAlign = 1.0;       // 0 .. 2, the self-aligning torque (the heavy wheel in a bend)
		double Road = 0.4;            // road surface rumble
		double Engine = 0.2;          // engine vibration
		double Curb = 0.5;            // curb and pothole jolts
		double Collision = 0.7;       // impact jolts
		double Damping = 0.15;        // the damper that stops the wheel oscillating
		double Spring = 0.2;          // the centring spring at standstill and when nothing else acts
		double PadVibration = 1.0;    // gamepad rumble strength
		bool bInvert = false;         // the force pushes the wrong way on this wheel
		double MaxForce = 0.85;       // the safe clamp on the constant force: 0.2 .. 0.9 of the motor
	};

	constexpr double FfbHardCap = 0.9;            // no setting can push the constant force above this fraction of the motor
	constexpr double FfbSlewPerS = 15.0;          // largest change of the constant force per second (full reversal in 0.13 s)
	constexpr double FfbStallS = 0.25;            // a frame longer than this is a stall: the force is cut

	/** Clamps every field (NaN and infinity become the default); true when something was changed. */
	bool Sanitise(FfbSettings& S);

	struct FfbInput
	{
		double Dt = 0.0;                 // s
		double SpeedMs = 0.0;
		double SelfAligningNm = 0.0;     // VehicleOut::SelfAligningNm: + pulls towards a right turn, it opposes the steering
		double SatRefNm = 1500.0;        // the torque that is full force (design value: tune with real wheels; the vehicle may supply its own)
		double EngineRpm = 0.0;
		double IdleRpm = 600.0;
		bool bEngineRunning = false;
		double RoadRoughness = 0.0;      // 0 .. 1: how rough the surface under the wheels is (variance of the wheel loads over the last frames)
		double Curb = 0.0;               // 0 .. 1: a curb or pothole hit this frame (a one-frame pulse)
		double ImpactMs = 0.0;           // closing speed of a collision this frame, m/s (a one-frame pulse)
		bool bBrakeLock = false;         // a wheel is locked under braking
		bool bPaused = false;
		bool bOnGround = true;
	};

	struct Vibration { double Amp = 0.0, Hz = 0.0; };

	struct FfbOut
	{
		double Constant = 0.0;           // -1 .. 1 on the steering axis, + = pushes the wheel to the right
		double Spring = 0.0;             // 0 .. 1 centring spring coefficient
		double Damper = 0.0;             // 0 .. 1
		Vibration Road, Engine;          // sine vibrations on the axis, amplitude 0 .. 1, frequency in Hz
		double PadLow = 0.0, PadHigh = 0.0;   // 0 .. 1: the heavy and the light motor of a gamepad
		bool bClipped = false;           // the constant force hit the clamp this frame (the screen may show it)
	};

	class FfbModel
	{
	public:
		FfbOut Step(const FfbSettings& S, const FfbInput& In);
		void Reset();
		double Last() const { return LastConstant; }

	private:
		double LastConstant = 0.0;
		double JoltEnv = 0.0;
		double JoltSign = 1.0;
		double ImpactEnv = 0.0;
	};

	/** How rough the road is, from the wheel loads of the simulation step by step (FfbInput::RoadRoughness): each wheel's load against its own slow average (0.1 s), relative, averaged over the wheels,
	 *  a small dead band for the sway of the body, and a fast attack with a slower release. A hill or a slow roll of the body is not roughness; a wheel that leaves the ground and lands again is.
	 *  Shortcut: the scale (20 % fast load change = 1.0) is a design value; tune it with a real wheel. */
	class RoughnessEstimator
	{
	public:
		static constexpr int MaxWheels = 32;
		/** Loads in N, one per wheel (NaN, negative and absurd values count as 0 and 1e7). A bad Dt keeps the last value. */
		double Update(double Dt, const double* Loads, int Count);
		double Value() const { return Smooth; }

	private:
		double Low[MaxWheels] = {};
		int N = 0;
		double Smooth = 0.0;
	};

	/** "Engine vibration" frequency of a 6-cylinder four-stroke at this speed: three firings per revolution, limited to what a wheel motor can show (20 .. 60 Hz). */
	double EngineVibrationHz(double Rpm);
}
