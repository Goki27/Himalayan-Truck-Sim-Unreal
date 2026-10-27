// "Press the pedal you want for the clutch": finds the control the player moved. The glue feeds it every frame with the value of every key of every device (HtsDev0_Axis3, Gamepad_LeftX,
// RacingWheel_Brake ...), it learns the resting value of each during the first moments, and answers with the one that moved most and held there. A key that jitters on its own is never the answer.
#pragma once

#include <string>
#include <unordered_map>
#include <vector>

namespace HtsInp
{
	struct KeyValue
	{
		std::string Key;
		double Value = 0.0;
	};

	enum class CaptureKind : int { Axis = 0, Button = 1 };
	enum class CaptureState : int { Idle, Baseline, Waiting, Found, TimedOut };

	class Capture
	{
	public:
		/** Starts a capture. TimeoutS: give up after this long (the screen then says nothing was pressed). */
		void Start(CaptureKind Kind, double TimeoutS = 10.0);
		void Cancel();
		/** One frame. Samples may list any subset of keys; NaN values are skipped. */
		void Feed(double Dt, const std::vector<KeyValue>& Samples);

		CaptureState State() const { return St; }
		CaptureKind Kind() const { return Kind_; }
		bool Done() const { return St == CaptureState::Found || St == CaptureState::TimedOut; }
		const std::string& Key() const { return FoundKey; }
		/** Axis capture: the resting value before the move and the value it moved to (the far end the player reached). */
		double Rest() const { return FoundRest; }
		double Active() const { return FoundActive; }

		static constexpr double BaselineS = 0.30;      // quiet time at the start in which the resting values are learned
		static constexpr double HoldS = 0.15;          // the winner must stay moved this long
		static constexpr double MoveDelta = 0.30;      // how far an axis must travel from rest (raw units)
		static constexpr double NoiseSpan = 0.10;      // an axis that wanders more than this while the player does nothing is ignored

	private:
		struct Track
		{
			double Lo = 0.0, Hi = 0.0, Rest = 0.0, Far = 0.0, LastV = 0.0, HeldS = 0.0, StillS = 0.0, SeenAt = 0.0;
			bool bNoisy = false;
		};
		CaptureKind Kind_ = CaptureKind::Axis;
		CaptureState St = CaptureState::Idle;
		double Clock = 0.0, Timeout = 10.0;
		std::unordered_map<std::string, Track> Tracks;
		std::string FoundKey;
		double FoundRest = 0.0, FoundActive = 0.0;
	};
}
