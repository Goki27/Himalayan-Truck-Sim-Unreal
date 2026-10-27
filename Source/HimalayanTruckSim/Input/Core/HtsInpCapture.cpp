#include "Input/Core/HtsInpCapture.h"

#include <algorithm>
#include <cmath>

namespace HtsInp
{
	void Capture::Start(CaptureKind Kind, double TimeoutS)
	{
		Kind_ = Kind;
		St = CaptureState::Baseline;
		Clock = 0.0;
		Timeout = std::isfinite(TimeoutS) && TimeoutS > 0.0 ? TimeoutS : 10.0;
		Tracks.clear();
		FoundKey.clear();
		FoundRest = FoundActive = 0.0;
	}

	void Capture::Cancel()
	{
		St = CaptureState::Idle;
		Tracks.clear();
	}

	void Capture::Feed(double Dt, const std::vector<KeyValue>& Samples)
	{
		if (St != CaptureState::Baseline && St != CaptureState::Waiting) return;
		if (!std::isfinite(Dt) || Dt < 0.0) Dt = 0.0;
		Clock += Dt;
		if (St == CaptureState::Baseline && Clock >= BaselineS) St = CaptureState::Waiting;

		for (const KeyValue& K : Samples)
		{
			if (!std::isfinite(K.Value) || K.Key.empty()) continue;
			auto It = Tracks.find(K.Key);
			if (It == Tracks.end())
			{
				Track T;
				T.Lo = T.Hi = T.Rest = T.Far = T.LastV = K.Value;
				T.SeenAt = Clock;
				It = Tracks.emplace(K.Key, T).first;
				continue;
			}
			Track& T = It->second;
			if (Kind_ == CaptureKind::Button)
			{
				if (K.Value >= 0.5 && T.Rest < 0.5)
				{
					St = CaptureState::Found;
					FoundKey = K.Key;
					FoundRest = T.Rest;
					FoundActive = K.Value;
					return;
				}
				continue;
			}
			if (Clock - T.SeenAt < BaselineS)               // this key is still learning its resting value
			{
				T.Lo = std::min(T.Lo, K.Value);
				T.Hi = std::max(T.Hi, K.Value);
				T.bNoisy = T.Hi - T.Lo > NoiseSpan;
				T.LastV = K.Value;
				continue;
			}
			if (T.bNoisy) continue;
			const double Delta = std::fabs(K.Value - T.Rest);
			if (Delta >= MoveDelta)
			{
				T.HeldS += Dt;
				if (Delta > std::fabs(T.Far - T.Rest)) T.Far = K.Value;
			}
			else
			{
				T.HeldS = 0.0;
				T.StillS = 0.0;
				T.Far = T.Rest;
			}
			T.StillS = std::fabs(K.Value - T.LastV) > 0.01 ? 0.0 : T.StillS + Dt;
			T.LastV = K.Value;
		}

		if (Kind_ == CaptureKind::Axis)
		{
			const std::string* Best = nullptr;
			double BestDelta = 0.0;
			for (const auto& P : Tracks)
			{
				const Track& T = P.second;
				if (T.bNoisy || T.HeldS < HoldS || T.StillS < HoldS) continue;
				const double D = std::fabs(T.Far - T.Rest);
				if (D > BestDelta) { BestDelta = D; Best = &P.first; }
			}
			if (Best)
			{
				const Track& T = Tracks[*Best];
				St = CaptureState::Found;
				FoundKey = *Best;
				FoundRest = T.Rest;
				FoundActive = T.Far;
				return;
			}
		}
		if (Clock >= Timeout) St = CaptureState::TimedOut;
	}
}
