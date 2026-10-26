#include "HtsSignals.h"

#include <cmath>

namespace Hts
{
	HornClass HornClassOf(VehicleCategory Category)
	{
		switch (Category)
		{
		case VehicleCategory::Motorbike: case VehicleCategory::Scooter: return HornClass::Bike;
		case VehicleCategory::ThreeWheeler: case VehicleCategory::Tractor: return HornClass::Small;
		case VehicleCategory::Bus: return HornClass::Bus;
		case VehicleCategory::Truck: case VehicleCategory::Tanker: case VehicleCategory::MiniTruck: return HornClass::Truck;
		default: return HornClass::Car;
		}
	}

	SignalShape ShapeOf(DriverEvent::Kind Kind)
	{
		SignalShape S;
		switch (Kind)
		{
		case DriverEvent::Kind::Honk: S.Taps = 1; S.TapSeconds = 0.4; break;
		case DriverEvent::Kind::DoubleHonk: S.Taps = 2; S.TapSeconds = 0.18; S.GapSeconds = 0.14; break; // "horn please": two short taps
		case DriverEvent::Kind::Flash: S.LampSeconds = 0.35; break;                                      // dipped and back
		}
		return S;
	}

	bool HornOn(const SignalShape& Shape, double At)
	{
		if (!IsFinite(At) || At < 0.0 || Shape.Taps <= 0 || !(Shape.TapSeconds > 0.0)) return false;
		const double Period = Shape.TapSeconds + Max(Shape.GapSeconds, 0.0);
		const double Tap = std::floor(At / Period);
		return Tap < Shape.Taps && At - Tap * Period < Shape.TapSeconds;
	}

	double SignalLength(const SignalShape& Shape)
	{
		const double Horn = Shape.Taps > 0 ? Shape.Taps * Shape.TapSeconds + (Shape.Taps - 1) * Max(Shape.GapSeconds, 0.0) : 0.0;
		return Max(Horn, Shape.LampSeconds);
	}

	bool IndicatorLampOn(double Time)
	{
		if (!IsFinite(Time)) return false;
		constexpr double Period = 60.0 / 90.0; // about 90 flashes a minute (CMVR rule 102: 60 to 120)
		const double Phase = Time / Period - std::floor(Time / Period);
		return Phase < 0.5;
	}
}

namespace Hts
{
	bool BrakeLampOn(double AccelMs2, double SpeedMs, bool bWasOn)
	{
		if (!IsFinite(AccelMs2) || !IsFinite(SpeedMs)) return false;
		if (std::fabs(SpeedMs) < 0.2 && AccelMs2 <= 0.05) return true; // standing: the foot on the brake
		return AccelMs2 < (bWasOn ? -0.3 : -0.6);
	}

	bool HeadlightsByLight(double Daylight01, double FogVisibilityM, unsigned DriverSeed, bool bWasOn)
	{
		if (IsFinite(FogVisibilityM) && FogVisibilityM < 300.0) return true;
		if (!IsFinite(Daylight01)) return bWasOn;
		const double Own = 0.25 + 0.2 * static_cast<double>((DriverSeed * 2654435761u) % 1000u) / 999.0; // his own switching level
		return Daylight01 < (bWasOn ? Own + 0.05 : Own);
	}
}
