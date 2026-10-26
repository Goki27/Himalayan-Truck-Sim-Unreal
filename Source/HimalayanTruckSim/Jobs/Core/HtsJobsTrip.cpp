#include "Jobs/Core/HtsJobsTrip.h"

#include <cmath>

namespace HtsJobs
{
	TripMeter::TripMeter(double InHScale, double InVScale, double InJumpM, double InBandM)
		: HScale(InHScale), VScale(InVScale), JumpM(InJumpM), BandM(InBandM)
	{
	}

	void TripMeter::Reset()
	{
		bHave = false;
		Km = 0.0;
		Climb = 0.0;
	}

	TripMeter::Step TripMeter::Feed(double X, double Y, double Z)
	{
		Step S;
		if (!std::isfinite(X) || !std::isfinite(Y) || !std::isfinite(Z)) return S;
		if (!bHave)
		{
			bHave = true;
			LastX = X; LastY = Y; RefZ = Z;
			return S;
		}
		const double Dist = std::hypot(X - LastX, Y - LastY);
		LastX = X; LastY = Y;
		if (Dist > JumpM)
		{
			RefZ = Z;
			S.bJumped = true;
			return S;
		}
		S.Km = Dist * HScale / 1000.0;
		if (Z > RefZ + BandM) { S.ClimbUpM = (Z - RefZ) * VScale; RefZ = Z; }
		else if (Z < RefZ - BandM) RefZ = Z;   // a descent only moves the reference down: climbing back up the same height later counts again
		Km += S.Km;
		Climb += S.ClimbUpM;
		return S;
	}
}
