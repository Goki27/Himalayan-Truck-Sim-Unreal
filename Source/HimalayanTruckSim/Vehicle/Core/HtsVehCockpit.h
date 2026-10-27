// The driver's head in the cab view (key 1): where the eye sits, how it lifts when the driver looks down at the instruments, how it bobs with the body. Plain C++ (no Unreal), tests in
// Tests/VehicleCore/Test_Cockpit.cpp. Producer hand test 2026-10-27: "the cockpit view is very bad, it should be like ETS". Vehicle space: x forward, y right, z up, metres.
#pragma once

#include <algorithm>
#include <cmath>
#include <string>

#include "Vehicle/Core/HtsVehView.h"

namespace HtsVeh
{
	namespace Cockpit
	{
		constexpr double FovDeg = 85.0;               // a real cab view (80-90); the old 80 felt like a tunnel
		constexpr double BackFromWheelM = 0.63;       // the eye is this far back along the steering column from the wheel centre (QA 2026-10-27: 0.50 sat right at the wheel, ETS has it about 60 cm) ...
		constexpr double UpFromWheelM = 0.20;         // ... and this much higher (the wheel should fill only the lower third of the picture)
		constexpr double MaxEyeShiftM = 1.5;          // a derived eye further than this from the authored one is a wrong mesh: the authored eye stays
		constexpr double LookDownStartDeg = 4.0;      // looking down less than this moves nothing
		constexpr double LookDownFullDeg = 30.0;      // at this angle down the lift is complete
		constexpr double LiftUpM = 0.10, LiftFwdM = 0.065;   // ETS-style: 8-12 cm up and 5-8 cm forward at a full look down
		constexpr double LiftTauS = 0.12;             // the head follows in about a tenth of a second
		constexpr double BobGainM = 0.004;            // metres of head travel per m/s2 of body acceleration
		constexpr double MaxBobM = 0.04;
		constexpr double BobHz = 2.5, BobDamping = 0.55;
	}

	/** The driver's eye from the steering wheel: AxisFwd is the column's direction toward the windscreen. Unusable axes (zero, not a number, near vertical) mean straight ahead. The eye follows the wheel's side,
	 *  so a right-hand-drive cab gets its eye on the right without any setting. */
	inline Vec3 EyeFromWheel(const Vec3& WheelM, const Vec3& AxisFwd)
	{
		double L = std::sqrt(AxisFwd.X * AxisFwd.X + AxisFwd.Y * AxisFwd.Y + AxisFwd.Z * AxisFwd.Z);
		Vec3 A{ 1.0, 0.0, 0.0 };
		if (std::isfinite(L) && L > 1e-6 && std::fabs(AxisFwd.Z / L) < 0.9) A = Vec3{ AxisFwd.X / L, AxisFwd.Y / L, AxisFwd.Z / L };
		return Vec3{ WheelM.X - A.X * Cockpit::BackFromWheelM, WheelM.Y - A.Y * Cockpit::BackFromWheelM, WheelM.Z - A.Z * Cockpit::BackFromWheelM + Cockpit::UpFromWheelM };
	}

	/** Is a derived eye usable: a real number and not more than 1.5 m from the eye of the data asset? */
	inline bool EyeIsPlausible(const Vec3& Eye, const Vec3& Authored)
	{
		const double D = std::sqrt((Eye.X - Authored.X) * (Eye.X - Authored.X) + (Eye.Y - Authored.Y) * (Eye.Y - Authored.Y) + (Eye.Z - Authored.Z) * (Eye.Z - Authored.Z));
		return std::isfinite(D) && D <= Cockpit::MaxEyeShiftM;
	}

	/** The turn of a needle of the cab's own gauges (degrees about the dial normal, positive = clockwise as the driver sees it), Docs/TRUCK_GAUGES.md: SweepDeg * clamp01((Value - Min) / (Max - Min)); the rest
	 *  pose as imported is the value Min; a negative sweep turns the other way. A value, a range or a sweep that is not usable gives the rest pose (0). */
	inline double NeedleAngleDeg(double Value, double Min, double Max, double SweepDeg)
	{
		if (!std::isfinite(Value) || !std::isfinite(Min) || !std::isfinite(Max) || !std::isfinite(SweepDeg) || !(Max > Min)) return 0.0;
		return SweepDeg * std::clamp((Value - Min) / (Max - Min), 0.0, 1.0);
	}


	/** What a needle shows: the data file names it ("speed_kmh", "rpm", "air_bar", "fuel_frac", "coolant_c", "oil_bar", "volts"); an unknown name leaves the needle at rest. */
	enum class GaugeSource { None, Speed, Rpm, Air, Fuel, Coolant, Oil, Volts };
	inline GaugeSource GaugeSourceFromName(const std::string& Name)
	{
		if (Name == "speed_kmh") return GaugeSource::Speed;
		if (Name == "rpm") return GaugeSource::Rpm;
		if (Name == "air_bar") return GaugeSource::Air;
		if (Name == "fuel_frac") return GaugeSource::Fuel;
		if (Name == "coolant_c") return GaugeSource::Coolant;
		if (Name == "oil_bar") return GaugeSource::Oil;
		if (Name == "volts") return GaugeSource::Volts;
		return GaugeSource::None;
	}

	struct Lift { double UpM = 0.0; double FwdM = 0.0; };

	/** The head's lift for a look pitch (degrees, negative = down): nothing up to 4 degrees down, the full 10 cm up and 6.5 cm forward at 30 degrees, a smooth step between; looking up or a bad number: nothing. */
	inline Lift LookDownLift(double PitchDeg)
	{
		if (!std::isfinite(PitchDeg)) return Lift{};
		const double X = std::clamp((-PitchDeg - Cockpit::LookDownStartDeg) / (Cockpit::LookDownFullDeg - Cockpit::LookDownStartDeg), 0.0, 1.0);
		const double S = X * X * (3.0 - 2.0 * X);
		return Lift{ Cockpit::LiftUpM * S, Cockpit::LiftFwdM * S };
	}

	/** The lift, smoothed: an exact exponential, the same for any frame rate, no overshoot. */
	class HeadLift
	{
	public:
		Lift Update(double PitchDeg, double Dt)
		{
			if (!std::isfinite(Dt) || !(Dt > 0.0)) return Cur;
			if (Dt > 0.25) Dt = 0.25;
			const Lift T = LookDownLift(PitchDeg);
			const double A = 1.0 - std::exp(-Dt / Cockpit::LiftTauS);
			Cur.UpM += (T.UpM - Cur.UpM) * A;
			Cur.FwdM += (T.FwdM - Cur.FwdM) * A;
			return Cur;
		}
	private:
		Lift Cur;
	};

	/** The head's travel with the body's acceleration (m/s2, vehicle axes: x forward, y right): it goes back when the truck pulls away and left in a right turn; a damped spring (2.5 Hz), at most 4 cm. */
	class HeadBob
	{
	public:
		Vec3 Update(double AxMs2, double AyMs2, double Dt)
		{
			if (!std::isfinite(Dt) || !(Dt > 0.0)) return Vec3{ X[0], X[1], 0.0 };
			if (Dt > 0.25) Dt = 0.25;
			if (std::isfinite(AxMs2)) Target[0] = std::clamp(-Cockpit::BobGainM * AxMs2, -Cockpit::MaxBobM, Cockpit::MaxBobM);
			if (std::isfinite(AyMs2)) Target[1] = std::clamp(-Cockpit::BobGainM * AyMs2, -Cockpit::MaxBobM, Cockpit::MaxBobM);
			const double W = 2.0 * 3.14159265358979323846 * Cockpit::BobHz;
			const int N = std::max(1, static_cast<int>(std::ceil(Dt * 240.0)));
			const double H = Dt / N;
			for (int I = 0; I < N; ++I)
				for (int K = 0; K < 2; ++K)
				{
					V[K] += (W * W * (Target[K] - X[K]) - 2.0 * Cockpit::BobDamping * W * V[K]) * H;
					X[K] += V[K] * H;
				}
			return Vec3{ X[0], X[1], 0.0 };
		}
	private:
		double X[2] = { 0.0, 0.0 }, V[2] = { 0.0, 0.0 }, Target[2] = { 0.0, 0.0 };
	};
}
