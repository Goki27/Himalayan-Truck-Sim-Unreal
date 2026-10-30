// The driver's head in the cab view (key 1): where the eye sits, how it lifts when the driver looks down at the instruments, how it bobs with the body. Plain C++ (no Unreal), tests in
// Tests/VehicleCore/Test_Cockpit.cpp. Producer hand test 2026-10-27: "the cockpit view is very bad, it should be like ETS". Vehicle space: x forward, y right, z up, metres.
#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "Vehicle/Core/HtsVehCluster.h"
#include "Vehicle/Core/HtsVehView.h"

namespace HtsVeh
{
	namespace Cockpit
	{
		constexpr double FovDeg = 89.0;               // 88-90 horizontal (QA of the steer film: 70 made everything look zoomed and the road hard to see); the setting "cab field of view" 60-110 overrides it
		constexpr double LookReturnDelayS = 1.5;      // free look swings back to straight ahead after this many seconds without input
		constexpr double BackFromWheelM = 0.93;       // the eye is this far back along the steering column from the wheel centre: ETS2 sits 30-40 cm behind the rim, the wheel in the lower 25-30 % of the picture (QA: 0.63 put the rim in the lower half)
		constexpr double UpFromWheelM = 0.30;         // ... and this much higher (producer: "the cockpit looks too low": with the default pitch below, the wheel rim sits in the lower third)
		constexpr double HubY = 0.93;                 // the hub of the wheel shows this far down the picture (0 top, 1 bottom): the wheel fills the lower quarter with the hub still in view
		constexpr double DefaultPitchDeg = -8.0;      // the head looks a little down (ETS): the horizon moves up to about the upper third of the picture
		constexpr double MaxEyeShiftM = 1.5;          // a derived eye further than this from the authored one is a wrong mesh: the authored eye stays
		constexpr double LookDownStartDeg = 4.0;      // looking down less than this moves nothing
		constexpr double LookDownFullDeg = 30.0;      // at this angle down the lift is complete
		constexpr double LiftUpM = 0.10, LiftFwdM = 0.065;   // ETS-style: 8-12 cm up and 5-8 cm forward at a full look down
		constexpr double LiftTauS = 0.12;             // the head follows in about a tenth of a second
		constexpr double BobGainM = 0.004;            // metres of head travel per m/s2 of body acceleration
		constexpr double MaxBobM = 0.04;
		constexpr double CabLightDefaultCd = 1500.0, MaxCabLightCd = 20000.0;   // a soft fill light inside the cab (candela), so the dash is readable in shade; the console variable hts.CabLight tunes it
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

	/** Where a point of the cab shows on the screen, as a fraction of the picture height from the top (0 top, 1 bottom): ForwardM ahead of the eye and UpM above it, the camera pitched PitchDeg (negative = down),
	 *  HFovDeg the horizontal field of view, Aspect = width / height. NaN when a number is not usable or the point is behind the camera. */
	inline double ScreenYFraction(double ForwardM, double UpM, double PitchDeg, double HFovDeg, double Aspect)
	{
		const double Nan = std::nan("");
		if (!std::isfinite(ForwardM) || !std::isfinite(UpM) || !std::isfinite(PitchDeg) || !std::isfinite(HFovDeg) || !std::isfinite(Aspect) || !(Aspect > 0.0) || !(ForwardM > 0.0) || !(HFovDeg > 1.0 && HFovDeg < 179.0)) return Nan;
		const double Rad = 3.14159265358979323846 / 180.0;
		const double TanV = std::tan(0.5 * HFovDeg * Rad) / Aspect;
		const double Rel = std::atan2(UpM, ForwardM) - PitchDeg * Rad;
		return 0.5 - 0.5 * std::tan(Rel) / TanV;
	}

	/** The eye placed by the wheel: 0.63 m back along the column like EyeFromWheel, and as high as it must be for the HUB of the wheel to show at HubY of the picture height (16:9, the default pitch, the cab's
	 *  field of view), whatever the tilt of the column: the hub and the upper half of the rim are in view, the horizon is in the upper third. An axis that is not usable gives EyeFromWheel. */
	inline Vec3 EyeForHub(const Vec3& WheelM, const Vec3& AxisFwd)
	{
		const Vec3 Plain = EyeFromWheel(WheelM, AxisFwd);
		const double L = std::sqrt(AxisFwd.X * AxisFwd.X + AxisFwd.Y * AxisFwd.Y + AxisFwd.Z * AxisFwd.Z);
		if (!(std::isfinite(L) && L > 1e-6 && std::fabs(AxisFwd.Z / L) < 0.9)) return Plain;
		const Vec3 A{ AxisFwd.X / L, AxisFwd.Y / L, AxisFwd.Z / L };
		const double Ex = WheelM.X - A.X * Cockpit::BackFromWheelM, Ey = WheelM.Y - A.Y * Cockpit::BackFromWheelM;
		const double F = WheelM.X - Ex;
		if (!(F > 0.1)) return Plain;
		const double Rad = 3.14159265358979323846 / 180.0;
		const double TanV = std::tan(0.5 * Cockpit::FovDeg * Rad) / (16.0 / 9.0);
		const double Elev = std::atan((0.5 - Cockpit::HubY) * 2.0 * TanV) + Cockpit::DefaultPitchDeg * Rad;
		const double Z = std::clamp(WheelM.Z - F * std::tan(Elev), WheelM.Z + 0.1, WheelM.Z + 0.75);
		return Vec3{ Ex, Ey, Z };
	}


	/** How much of the cab light the daylight allows (0..1): all of it by day, going out in the dusk (about 3.5 times as fast as the HUD dims), nothing at night; an hour that is not known: nothing. The night
	 *  exposure of the eye adapts up, a fixed light would turn the whole cab white (QA, MonsoonDusk). */
	inline double CabLightDayFactor(double Hour)
	{
		if (!std::isfinite(Hour)) return 0.0;
		const double Dark = (1.0 - Cluster::NightBrightness(Hour)) / 0.45;
		return std::clamp(1.0 - 3.5 * Dark, 0.0, 1.0);
	}

	/** The intensity of the cab's fill light (candela): the setting times the day factor in the cab view, nothing in every other view (the light sits inside the cab; it must not light the truck from within when
	 *  seen from outside), nothing for a setting or factor that is not a positive number, at most MaxCabLightCd. */
	inline double CabLightCandela(int View, double Setting, double DayFactor = 1.0)
	{
		if (View != 1 || !std::isfinite(Setting) || !(Setting > 0.0) || !std::isfinite(DayFactor) || !(DayFactor > 0.0)) return 0.0;
		return std::min(Setting * std::min(DayFactor, 1.0), Cockpit::MaxCabLightCd);
	}


	/** Which side of the cab the driver sits: India drives on the left of the road and the driver sits on the RIGHT of the cab (producer order 2026-10-28). The models of the first purchase were built left-hand drive; until the cabs
	 *  are rebuilt the eye of the cab view is put on the wanted side by data (Data/Vehicles/cab_side.json), a rebuilt right-hand cab already has its wheel and eye there and the rule changes nothing. */
	enum class DriverSide { Left = -1, Right = 1 };
	inline DriverSide DriverSideFromName(const std::string& Name, DriverSide Fallback)
	{
		std::string S;
		for (const char C : Name) S += static_cast<char>(C >= 'A' && C <= 'Z' ? C - 'A' + 'a' : C);
		if (S == "right" || S == "rhd" || S == "r") return DriverSide::Right;
		if (S == "left" || S == "lhd" || S == "l") return DriverSide::Left;
		return Fallback;
	}

	/** The eye with its lateral place (Y, right positive) on the wanted side of the centre line: the same distance from it. An eye on the centre line (under 5 cm off) or with a Y that is not a number stays as it is. */
	inline Vec3 EyeOnSide(const Vec3& Eye, DriverSide Side)
	{
		if (!std::isfinite(Eye.Y) || std::fabs(Eye.Y) < 0.05) return Eye;
		return Vec3{ Eye.X, static_cast<double>(static_cast<int>(Side)) * std::fabs(Eye.Y), Eye.Z };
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

	/** The plane of a disc-shaped mesh (the steering wheel) from its vertices: Normal is the axis the wheel must turn about (the column), Centre the hub, found as the centre of the oriented box of the points,
	 *  not of the axis-aligned one. The old axis (the thinnest side of the mesh's own bounding box) was only right when the wheel stood square in the mesh; the cab's wheel is tilted, so it swung. False for fewer
	 *  than 8 points, a point that is not a number, a line or a ball. The sign of Normal is arbitrary. */
	struct DiscFit { bool bOk = false; Vec3 Centre; Vec3 Normal; };
	inline DiscFit FitDisc(const std::vector<Vec3>& P)
	{
		DiscFit Out;
		const size_t N = P.size();
		if (N < 8) return Out;
		double M[3] = { 0, 0, 0 };
		for (const Vec3& Q : P) { if (!std::isfinite(Q.X) || !std::isfinite(Q.Y) || !std::isfinite(Q.Z)) return Out; M[0] += Q.X; M[1] += Q.Y; M[2] += Q.Z; }
		for (double& V : M) V /= static_cast<double>(N);
		double C[3][3] = { { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 } };
		for (const Vec3& Q : P)
		{
			const double D[3] = { Q.X - M[0], Q.Y - M[1], Q.Z - M[2] };
			for (int I = 0; I < 3; ++I) for (int J = 0; J < 3; ++J) C[I][J] += D[I] * D[J];
		}
		for (auto& Row : C) for (double& V : Row) V /= static_cast<double>(N);
		// Jacobi rotations: eigenvalues on the diagonal of A, eigenvectors in the columns of E
		double A[3][3], E[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
		for (int I = 0; I < 3; ++I) for (int J = 0; J < 3; ++J) A[I][J] = C[I][J];
		for (int Sweep = 0; Sweep < 60; ++Sweep)
		{
			const double Off = std::fabs(A[0][1]) + std::fabs(A[0][2]) + std::fabs(A[1][2]);
			if (Off < 1e-18) break;
			for (int Pp = 0; Pp < 2; ++Pp)
				for (int Qq = Pp + 1; Qq < 3; ++Qq)
				{
					if (std::fabs(A[Pp][Qq]) < 1e-30) continue;
					const double Theta = (A[Qq][Qq] - A[Pp][Pp]) / (2.0 * A[Pp][Qq]);
					const double T = (Theta >= 0.0 ? 1.0 : -1.0) / (std::fabs(Theta) + std::sqrt(Theta * Theta + 1.0));
					const double Cs = 1.0 / std::sqrt(T * T + 1.0), Sn = T * Cs;
					for (int K = 0; K < 3; ++K) { const double Akp = A[K][Pp], Akq = A[K][Qq]; A[K][Pp] = Cs * Akp - Sn * Akq; A[K][Qq] = Sn * Akp + Cs * Akq; }
					for (int K = 0; K < 3; ++K) { const double Apk = A[Pp][K], Aqk = A[Qq][K]; A[Pp][K] = Cs * Apk - Sn * Aqk; A[Qq][K] = Sn * Apk + Cs * Aqk; }
					for (int K = 0; K < 3; ++K) { const double Ekp = E[K][Pp], Ekq = E[K][Qq]; E[K][Pp] = Cs * Ekp - Sn * Ekq; E[K][Qq] = Sn * Ekp + Cs * Ekq; }
				}
		}
		int Idx[3] = { 0, 1, 2 };
		std::sort(Idx, Idx + 3, [&](int L, int R) { return A[L][L] < A[R][R]; });
		const double L0 = A[Idx[0]][Idx[0]], L1 = A[Idx[1]][Idx[1]], L2 = A[Idx[2]][Idx[2]];
		if (!std::isfinite(L2) || !(L2 > 1e-9) || !(L1 >= 0.1 * L2) || !(L0 <= 0.25 * L1)) return Out;        // a point, a line (no second direction) or a ball (no thin one)
		double Ax[3][3];
		for (int K = 0; K < 3; ++K) for (int R = 0; R < 3; ++R) Ax[K][R] = E[R][Idx[K]];                       // Ax[0] = the normal
		double Lo[3] = { 1e30, 1e30, 1e30 }, Hi[3] = { -1e30, -1e30, -1e30 };
		for (const Vec3& Q : P)
			for (int K = 0; K < 3; ++K) { const double D = Q.X * Ax[K][0] + Q.Y * Ax[K][1] + Q.Z * Ax[K][2]; Lo[K] = std::min(Lo[K], D); Hi[K] = std::max(Hi[K], D); }
		Out.Centre = Vec3{ 0, 0, 0 };
		for (int K = 0; K < 3; ++K) { const double Mid = 0.5 * (Lo[K] + Hi[K]); Out.Centre.X += Ax[K][0] * Mid; Out.Centre.Y += Ax[K][1] * Mid; Out.Centre.Z += Ax[K][2] * Mid; }
		Out.Normal = Vec3{ Ax[0][0], Ax[0][1], Ax[0][2] };
		Out.bOk = true;
		return Out;
	}

	/** Which way the driver sees the wheel turn for a wheel angle (radians about the forward column axis, the sense of SteeringWheelAngle: a right turn is negative = clockwise). */
	enum class WheelTurn { None, Clockwise, CounterClockwise };
	inline WheelTurn TurnsDriverWheel(double AngleRad)
	{
		if (!std::isfinite(AngleRad) || std::fabs(AngleRad) < 1e-9) return WheelTurn::None;
		return AngleRad < 0.0 ? WheelTurn::Clockwise : WheelTurn::CounterClockwise;
	}

	/** The steering wheel as the driver sees it: the sim's road wheel angle (radians, unwrapped, 450 degrees at full lock) shown within a few hundredths of a second (the wanted speed is 40 per second of the
	 *  angle still to go: 25 ms behind a ramp), never faster than a hand can turn a wheel: 1200 degrees a second, between an emergency swerve's sustained 963 and its peak 1819 (NHTSA DOT HS 809 875,
	 *  TRUCK_PHYSICS_REFERENCE.md section 11), speeding up and slowing down at 30000 degrees a second squared so that it stops without swinging past (24 degrees to stop from the top speed, braking starts at 30).
	 *  History: 240 deg/s (producer 2026-10-28, "the steering is still moving very fast") made the picture trail the steering by 0.6-0.8 s; producer 2026-10-30: "the response is very late"
	 *  (Test_Steering.cpp, Steering_Latency_Budget...). If the wheel looks too fast, the key ramp is too fast (SteeringFeel), not the picture. The angle stays unwrapped (turn the mesh by
	 *  FQuat(axis, angle), never slerp between wrapped values); exact for any frame time (sub-steps of 1 / 240 s). */
	class WheelFollower
	{
	public:
		static constexpr double MaxRateRadS = 1200.0 * 3.14159265358979323846 / 180.0;
		static constexpr double AccelRadS2 = 30000.0 * 3.14159265358979323846 / 180.0;
		static constexpr double GainPerS = 40.0;
		double Update(double TargetRad, double Dt)
		{
			if (!std::isfinite(TargetRad) || !std::isfinite(Dt) || !(Dt > 0.0)) return A;
			if (Dt > 0.25) Dt = 0.25;
			const double Cap = 20.0 * 3.14159265358979323846;         // ten turns each way: a runaway target is no reason to spin for ever
			TargetRad = std::clamp(TargetRad, -Cap, Cap);
			const int N = std::max(1, static_cast<int>(std::ceil(Dt * 240.0)));
			const double H = Dt / N;
			for (int I = 0; I < N; ++I)
			{
				const double Wanted = std::clamp(GainPerS * (TargetRad - A), -MaxRateRadS, MaxRateRadS);
				V += std::clamp(Wanted - V, -AccelRadS2 * H, AccelRadS2 * H);
				A += V * H;
			}
			return A;
		}
		double Value() const { return A; }
	private:
		double A = 0.0, V = 0.0;
	};

	/** The look of the head (degrees) as it is shown: the raw mouse / stick look is the target and the picture follows it at 6 per second (k = 1 - exp(-6 dt), a time constant of 0.17 s: the Unity cockpit's Slerp
	 *  of the eye rotation, which the producer found smooth); exact for any frame time. Snap sets it at once (a view change, the test hooks). */
	class LookSmoother
	{
	public:
		static constexpr double RatePerS = 6.0;
		double Update(double Target, double Dt)
		{
			if (!std::isfinite(Target) || !std::isfinite(Dt) || !(Dt > 0.0)) return V;
			V += (Target - V) * (1.0 - std::exp(-RatePerS * std::min(Dt, 1.0)));
			return V;
		}
		void Snap(double Value) { if (std::isfinite(Value)) V = Value; }
		double Value() const { return V; }
	private:
		double V = 0.0;
	};

	/** What the head turns toward ahead of the truck (ETS-style): the yaw offset and the pitch offset in degrees. */
	struct LookOffset { double YawDeg = 0.0; double PitchDeg = 0.0; };

	/** The yaw the head wants for a road wheel angle (degrees, right = positive): a quarter of it, at most 12 degrees either way; nothing for a number that is not usable. */
	inline double LookAheadTargetYawDeg(double RoadWheelDeg) { return std::isfinite(RoadWheelDeg) ? std::clamp(0.25 * RoadWheelDeg, -12.0, 12.0) : 0.0; }

	/** The pitch the head wants on a grade (percent, negative = downhill): a little down on a descent (0.15 degrees a percent, at most 4), nothing on the level or a climb. */
	inline double LookAheadTargetPitchDeg(double GradePct) { return std::isfinite(GradePct) && GradePct < 0.0 ? std::clamp(0.15 * GradePct, -4.0, 0.0) : 0.0; }

	/** The head's look-ahead, smoothed (an exponential of 0.4 s, exact for any frame time); with bEnabled false (the setting "Look into turns" off) it is zero. */
	class LookAhead
	{
	public:
		LookOffset Update(double RoadWheelDeg, double GradePct, double Dt, bool bEnabled = true)
		{
			if (!bEnabled) { O = LookOffset{}; return O; }
			if (!std::isfinite(Dt) || !(Dt > 0.0)) return O;
			if (Dt > 0.25) Dt = 0.25;
			const double K = 1.0 - std::exp(-Dt / 0.4);
			O.YawDeg += (LookAheadTargetYawDeg(RoadWheelDeg) - O.YawDeg) * K;
			O.PitchDeg += (LookAheadTargetPitchDeg(GradePct) - O.PitchDeg) * K;
			return O;
		}
	private:
		LookOffset O;
	};

	/** The cab's field of view from the setting (60 to 110 degrees horizontal); a number that is not usable gives the default. */
	inline double ClampFovDeg(double Deg) { return std::isfinite(Deg) ? std::clamp(Deg, 60.0, 110.0) : Cockpit::FovDeg; }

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
