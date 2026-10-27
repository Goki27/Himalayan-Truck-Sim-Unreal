// One analogue axis of a pedal, wheel, stick or trigger turned into a clean 0..1 (pedal) or -1..1 (wheel) value: the calibration the player makes in Controls > Devices.
// Plain C++ (no Unreal types): the same code runs in the game and in Tests/InputCore. Raw values are what the platform delivers (-1..1 or 0..1); nothing here trusts them:
// NaN and infinity are ignored, a range the player never moved is refused, reversed ranges (a pedal that reads 1 at rest) work, and a jittering axis does not twitch the output.
#pragma once

#include <string>
#include <vector>

namespace HtsInp
{
	enum class AxisMode : int { Pedal = 0, Bipolar = 1 };

	/** The calibration of one axis. RawMin is the raw value at "released" (pedal) or "full left" (wheel), RawMax at "pressed" or "full right"; RawMin > RawMax is allowed (a reversed axis). */
	struct AxisCal
	{
		AxisMode Mode = AxisMode::Bipolar;
		double RawMin = -1.0, RawMax = 1.0;
		double RawCentre = 0.0;       // bipolar only: the raw value of the straight-ahead wheel (the middle of the range unless the learner found it elsewhere)
		bool bCentreSet = false;      // false: the centre is the middle of the range
		double Deadzone = 0.0;        // 0 .. 0.5 of the travel: at the released end of a pedal, on each side of the centre of a wheel
		double Saturation = 1.0;      // 0.5 .. 1: this fraction of the travel already counts as full
		double Curve = 1.0;           // 0.3 .. 3: exponent on the magnitude (above 1 = softer start)
		bool bInvert = false;         // the player's inversion on top of a reversed range
	};

	/** What the filter remembers between frames of one axis. */
	struct AxisState
	{
		double Out = 0.0;             // the last output
		bool bValid = false;          // a good sample has been seen
		int BadFrames = 0;            // consecutive samples that were NaN or infinite
	};

	constexpr double NoiseEps = 0.0015;     // a change of the output smaller than this is jitter and is held

	/** Brings every field into its range (NaN and infinity become the default); true when something had to be changed. */
	bool Sanitise(AxisCal& C);

	/** The value of one raw sample without filtering: Pedal 0..1, Bipolar -1..1. A sample that is not a finite number gives 0; a range with no width gives 0. */
	double Normalise(const AxisCal& C, double Raw);

	/** Normalise plus the memory: a NaN / infinite sample keeps the last output (BadFrames counts them), a change smaller than NoiseEps is held (the ends 0 and 1 are never held away). */
	double Apply(const AxisCal& C, AxisState& S, double Raw);

	/** Finds the travel of an axis while the player moves it (full left / right, pedal to the floor and back). A lone sample at the end (a one-frame glitch of a worn pot) does not count: an end is
	 *  the value two consecutive samples reached. */
	class RangeLearner
	{
	public:
		void Begin();
		void Observe(double Raw);
		bool Moved(double MinSpan = 0.15) const;
		/** The calibration with the travel found, Mode and the other fields from Base. A pedal keeps its first sample as the released end (so a pedal that reads 1 at rest is reversed by itself),
		 *  a wheel takes its first sample as the centre when that lies in the middle 40 % of the travel. False (Out untouched) when the axis did not move MinSpan. */
		bool Result(const AxisCal& Base, AxisCal& Out) const;
		int Samples() const { return N; }

	private:
		int N = 0;
		double First = 0.0, Prev = 0.0;
		double Lo = 0.0, Hi = 0.0;     // the ends two consecutive samples reached
		bool bEnds = false;
	};

	/** Combined pedals: one axis, throttle on one side of the rest position and brake on the other (old racing wheels). V is the calibrated bipolar value; bThrottleIsPositive tells the side. */
	struct PedalPair { double Throttle = 0.0, Brake = 0.0; };
	PedalPair SplitCombined(double V, bool bThrottleIsPositive);
}
