#include "Input/Core/HtsInpSteer.h"

#include <algorithm>
#include <cmath>

namespace HtsInp
{
	bool Sanitise(SteerConfig& C)
	{
		bool bChanged = false;
		auto Fix = [&](double& V, double Default, double Lo, double Hi)
		{
			const double Old = V;
			V = std::isfinite(V) ? std::clamp(V, Lo, Hi) : Default;
			if (V != Old) bChanged = true;
		};
		Fix(C.LockToLockDeg, 900.0, 180.0, 1080.0);
		Fix(C.DeviceRangeDeg, 900.0, 90.0, 2520.0);
		return bChanged;
	}

	double SpeedScale(double SpeedMs)
	{
		if (!std::isfinite(SpeedMs) || SpeedMs <= 5.0) return 1.0;
		if (SpeedMs >= 20.0) return 1.0 / 3.0;
		const double T = (SpeedMs - 5.0) / 15.0;
		return 1.0 - (2.0 / 3.0) * (T * T * (3.0 - 2.0 * T));
	}

	double WheelToSteer(const SteerConfig& Config, double Cal, double SpeedMs)
	{
		if (!std::isfinite(Cal)) return 0.0;
		SteerConfig C = Config;
		Sanitise(C);
		const double AngleDeg = std::clamp(Cal, -1.0, 1.0) * C.DeviceRangeDeg * 0.5;
		double V = std::clamp(AngleDeg / (C.LockToLockDeg * 0.5), -1.0, 1.0);
		if (C.bSpeedSensitive) V *= SpeedScale(SpeedMs);
		return V;
	}
}
