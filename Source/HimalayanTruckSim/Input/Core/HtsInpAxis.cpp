#include "Input/Core/HtsInpAxis.h"

#include <algorithm>
#include <cmath>

namespace HtsInp
{
	namespace
	{
		double AxClamp(double V, double Lo, double Hi) { return V < Lo ? Lo : (V > Hi ? Hi : V); }

		/** Saturation, deadzone and curve on a magnitude 0..1. */
		double Shape(const AxisCal& C, double Mag)
		{
			const double Sat = AxClamp(std::isfinite(C.Saturation) ? C.Saturation : 1.0, 0.5, 1.0);
			const double Dz = AxClamp(std::isfinite(C.Deadzone) ? C.Deadzone : 0.0, 0.0, 0.5);
			const double Curve = AxClamp(std::isfinite(C.Curve) ? C.Curve : 1.0, 0.3, 3.0);
			Mag = std::min(1.0, Mag / Sat);
			Mag = Mag <= Dz ? 0.0 : (Mag - Dz) / (1.0 - Dz);
			return AxClamp(std::pow(Mag, Curve), 0.0, 1.0);
		}
	}

	bool Sanitise(AxisCal& C)
	{
		bool bChanged = false;
		auto Fix = [&](double& V, double Default, double Lo, double Hi)
		{
			const double Old = V;
			V = std::isfinite(V) ? AxClamp(V, Lo, Hi) : Default;
			if (V != Old && !(std::isnan(Old) && std::isnan(V))) bChanged = true;
		};
		Fix(C.RawMin, -1.0, -1.0e6, 1.0e6);
		Fix(C.RawMax, 1.0, -1.0e6, 1.0e6);
		if (!std::isfinite(C.RawCentre)) { C.RawCentre = 0.0; C.bCentreSet = false; bChanged = true; }
		Fix(C.Deadzone, 0.0, 0.0, 0.5);
		Fix(C.Saturation, 1.0, 0.5, 1.0);
		Fix(C.Curve, 1.0, 0.3, 3.0);
		if (C.Mode != AxisMode::Pedal && C.Mode != AxisMode::Bipolar) { C.Mode = AxisMode::Bipolar; bChanged = true; }
		return bChanged;
	}

	double Normalise(const AxisCal& C, double Raw)
	{
		if (!std::isfinite(Raw) || !std::isfinite(C.RawMin) || !std::isfinite(C.RawMax)) return 0.0;
		if (C.Mode == AxisMode::Pedal)
		{
			const double Span = C.RawMax - C.RawMin;
			if (std::fabs(Span) < 1.0e-9) return 0.0;
			double T = AxClamp((Raw - C.RawMin) / Span, 0.0, 1.0);
			if (C.bInvert) T = 1.0 - T;
			return Shape(C, T);
		}
		const double Lo = std::min(C.RawMin, C.RawMax), Hi = std::max(C.RawMin, C.RawMax);
		double Centre = C.bCentreSet && std::isfinite(C.RawCentre) ? C.RawCentre : (C.RawMin + C.RawMax) * 0.5;
		Centre = AxClamp(Centre, Lo, Hi);
		const double D = Raw - Centre, PlusEnd = C.RawMax - Centre, MinusEnd = C.RawMin - Centre;
		double V = 0.0;
		if (D * PlusEnd > 0.0) V = D / PlusEnd;
		else if (D * MinusEnd > 0.0) V = -D / MinusEnd;
		V = AxClamp(V, -1.0, 1.0);
		if (C.bInvert) V = -V;
		const double Mag = Shape(C, std::fabs(V));
		return V < 0.0 ? -Mag : Mag;
	}

	double Apply(const AxisCal& C, AxisState& S, double Raw)
	{
		if (!std::isfinite(Raw))
		{
			++S.BadFrames;
			return S.Out;
		}
		S.BadFrames = 0;
		double V = Normalise(C, Raw);
		const double Mag = std::fabs(V);
		if (Mag < NoiseEps) V = 0.0;                           // the ends are reached, not held away by the jitter filter
		else if (Mag > 1.0 - NoiseEps) V = V < 0.0 ? -1.0 : 1.0;
		else if (S.bValid && std::fabs(V - S.Out) < NoiseEps) V = S.Out;
		S.bValid = true;
		S.Out = V;
		return V;
	}

	void RangeLearner::Begin()
	{
		*this = RangeLearner();
	}

	void RangeLearner::Observe(double Raw)
	{
		if (!std::isfinite(Raw)) return;
		if (N == 0)
		{
			First = Prev = Lo = Hi = Raw;
		}
		else
		{
			Hi = std::max(Hi, std::min(Raw, Prev));            // an end counts when two samples in a row reached it
			Lo = std::min(Lo, std::max(Raw, Prev));
			bEnds = true;
		}
		Prev = Raw;
		++N;
	}

	bool RangeLearner::Moved(double MinSpan) const
	{
		return N >= 2 && Hi - Lo >= MinSpan;
	}

	bool RangeLearner::Result(const AxisCal& Base, AxisCal& Out) const
	{
		if (!Moved()) return false;
		AxisCal R = Base;
		if (Base.Mode == AxisMode::Pedal)
		{
			R.RawMin = First;
			R.RawMax = std::fabs(Hi - First) >= std::fabs(Lo - First) ? Hi : Lo;
			R.bCentreSet = false;
		}
		else
		{
			R.RawMin = Lo;
			R.RawMax = Hi;
			const double Mid = (Lo + Hi) * 0.5, Half = (Hi - Lo) * 0.2;
			R.bCentreSet = std::fabs(First - Mid) <= Half;
			R.RawCentre = R.bCentreSet ? First : 0.0;
		}
		Out = R;
		return true;
	}

	PedalPair SplitCombined(double V, bool bThrottleIsPositive)
	{
		PedalPair P;
		if (!std::isfinite(V)) return P;
		V = AxClamp(V, -1.0, 1.0);
		const double Pos = std::max(0.0, V), Neg = std::max(0.0, -V);
		P.Throttle = bThrottleIsPositive ? Pos : Neg;
		P.Brake = bThrottleIsPositive ? Neg : Pos;
		return P;
	}
}
