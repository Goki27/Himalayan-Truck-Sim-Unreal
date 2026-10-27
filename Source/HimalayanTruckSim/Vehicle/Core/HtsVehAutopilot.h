// Autopilot of the vehicle core: drives a route (a polyline of the road's centre) the way the pawn's route test does (the steered axle on the lane LaneOffsetM to the left of the smoothed
// route, swung out in tight bends to the right; a speed plan from the bends and the end of the route; a stop short of traffic standing or moving in its path), and watches what a driver would
// feel (DriveMonitor: jolts, wheels in the air, roll, pitch against the road grade, stuck, off the road, a fall). Plain C++.
// Used by the standalone harness (Tests/VehicleCore: synthetic roads, the lane graph of the whole map) and, later, by the pawn's route test so that both run the same driver.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include "Vehicle/Core/HtsVehTypes.h"

namespace HtsVeh
{
	struct V2
	{
		double X = 0.0, Y = 0.0;
	};

	struct AutopilotParams
	{
		double MaxSteerRad = 0.6;       // lock of the steered axle (inner wheel), rad
		double Wheelbase = 5.6;         // steered axle to the middle of the driven axles, m
		double LatAccel = 2.2;          // m/s^2 the speed plan allows sideways
		double BrakeDecel = 1.5;        // m/s^2 the speed plan brakes with
		double RouteSpeed = 12.0;       // m/s
		double EndMargin = 8.0;         // m before the end where the route counts as finished
		double SteerRate = 2.5;         // steering units per second
		double MinBendSpeed = 3.0;      // m/s
		double SmoothM = 3.0;           // m, half window of the smoothing of the route the speed plan reads its bends from (0 = the raw polyline)
		bool bTractionAid = true;       // lock the differentials while a driven wheel spins on a climb (what a driver does on a steep gravel road)
		bool bEngineBrake = true;       // the exhaust brake on descents steeper than 6 %
		double LaneOffsetM = 0.0;       // drive this far to the left of the route: the routes of the game are the road's centre line, India keeps left (half a 3.5 m lane: 1.75)
		double FrontAxleM = 3.39;       // the steered axle ahead of the point the autopilot is given (the body's origin), m: the axle the steering makes follow the lane
		double FrontM = 4.7, RearM = 4.9, HalfWidthM = 1.25;   // the footprint around that point: the bumpers ahead and behind, half the width (the Yak 6x4)
		double ObstacleDecel = 2.5;     // m/s^2 the truck slows with for something standing in its way (a firm stop of a loaded truck, half of what its brakes give)
		double ObstacleStopM = 3.0;     // it comes to rest this far short of it
		double ObstacleMarginM = 0.4;   // sideways room it keeps past it
		double MaxSwingM = 1.5;         // how far out of its lane's middle the line may move in a tight bend (a design value), and never past what RoadHalfWidthM leaves
		double RoadHalfWidthM = 3.6;    // the road's edge from its centre line, m: the truck's body (HalfWidthM and 0.2 m for the tyres) stays inside it when the line moves (road 1004 of the hill-traffic films, as the traffic measures it)
	};

	/** Something on the road the truck must not hit (a traffic vehicle, a wreck): a box on the plane in world metres, its facing (unit), half length, half width and velocity. */
	struct AutopilotObstacle
	{
		V2 Centre, Forward{ 1.0, 0.0 };
		double HalfLen = 2.0, HalfWidth = 1.0;
		V2 Velocity;
	};

	/** Whether two turned rectangles on the plane overlap (separating axes); centre, facing (unit), half length, half width each. */
	inline bool RectsOverlap(const V2& Ca, const V2& Fa, double La, double Wa, const V2& Cb, const V2& Fb, double Lb, double Wb)
	{
		const V2 Axes[4] = { Fa, V2{ -Fa.Y, Fa.X }, Fb, V2{ -Fb.Y, Fb.X } };
		const double Dx = Cb.X - Ca.X, Dy = Cb.Y - Ca.Y;
		for (const V2& Ax : Axes)
		{
			auto Extent = [&](const V2& F, double L, double W) { return L * std::fabs(F.X * Ax.X + F.Y * Ax.Y) + W * std::fabs(-F.Y * Ax.X + F.X * Ax.Y); };
			if (std::fabs(Dx * Ax.X + Dy * Ax.Y) > Extent(Fa, La, Wa) + Extent(Fb, Lb, Wb)) return false;
		}
		return true;
	}

	/** The polyline moved Offset metres to the left of its direction (right of heading (x, y) is (-y, x)), one point for every point; the direction at a point is read over +- Half metres, so a
	 *  sharp corner of the route does not fold the offset line back on itself. */
	inline std::vector<V2> OffsetLeft(const std::vector<V2>& P, const std::vector<double>& Offset, double Half = 3.0)
	{
		const size_t N = P.size();
		if (N < 2 || Offset.size() != N) return P;
		std::vector<double> S(N, 0.0);
		for (size_t I = 1; I < N; ++I) S[I] = S[I - 1] + std::hypot(P[I].X - P[I - 1].X, P[I].Y - P[I - 1].Y);
		auto At = [&](double Sq)
		{
			Sq = std::min(std::max(Sq, 0.0), S.back());
			size_t Lo = 0, Hi = N - 1;
			while (Hi - Lo > 1) { const size_t M = (Lo + Hi) / 2; if (S[M] <= Sq) Lo = M; else Hi = M; }
			const double T = (Sq - S[Lo]) / std::max(S[Lo + 1] - S[Lo], 1e-9);
			return V2{ P[Lo].X + (P[Lo + 1].X - P[Lo].X) * T, P[Lo].Y + (P[Lo + 1].Y - P[Lo].Y) * T };
		};
		std::vector<V2> Out;
		Out.reserve(N);
		for (size_t I = 0; I < N; ++I)
		{
			const V2 A0 = At(S[I] - Half), A1 = At(S[I] + Half);
			const double Dx = A1.X - A0.X, Dy = A1.Y - A0.Y, L = std::max(std::hypot(Dx, Dy), 1e-9);
			const V2 Q{ P[I].X + Dy / L * Offset[I], P[I].Y - Dx / L * Offset[I] };
			// a point that would step back against the way of the route (the inside of a corner tighter than the offset) stays where the last one is
			Out.push_back(!Out.empty() && (Q.X - Out.back().X) * Dx + (Q.Y - Out.back().Y) * Dy <= 0.0 ? Out.back() : Q);
		}
		return Out;
	}
	inline std::vector<V2> OffsetLeft(const std::vector<V2>& P, double Offset, double Half = 3.0) { return Offset == 0.0 ? P : OffsetLeft(P, std::vector<double>(P.size(), Offset), Half); }

	/** The driver's differential-lock aid (the player's lock aid of the pawn, the route drive and the scripted drive, the offline autopilot): a driven wheel that spins, or a wheel that hangs while the engine
	 *  revs, at crawl speed with the pedal down puts both locks in for at least 3 s; they come out when the truck rolls above 5 m/s (a lock in a bend at speed makes the truck push straight on). */
	struct LockAid
	{
		double T = 0.0;
		/** Speed along the body (m/s), throttle 0..1, a driven wheel spins, wheels on the ground of all, engine rpm; true: both locks asked for. */
		bool Update(double Dt, double Speed, double Throttle, bool bWheelspin, int32_t Grounded, int32_t Wheels, double EngineRpm)
		{
			if (!std::isfinite(Speed) || !std::isfinite(Throttle) || !(Dt > 0.0)) { T = 0.0; return false; }
			const double V = std::fabs(Speed);
			const bool bHanging = Wheels > 0 && Grounded < Wheels && V < 0.5 && EngineRpm > 1400.0;
			if ((bWheelspin || bHanging) && V < 4.0 && Throttle > 0.5) T = 3.0;
			else T = V > 5.0 ? 0.0 : std::max(0.0, T - Dt);
			return T > 0.0;
		}
	};

	/** The route with its arc length and a speed plan (limit, bends, braking for the end). */
	class Route
	{
	public:
		std::vector<V2> P;
		std::vector<double> S;          // arc length of every point
		std::vector<double> Speed;      // planned speed at every point, m/s
		double Total = 0.0;

		/** Pts: the route (the road's centre line); S stays its arc length (the station of every point), P becomes the line the truck drives: the route smoothed, LaneOffsetM to its left. */
		void Build(const std::vector<V2>& Pts, const std::vector<double>& SpeedLimit, const AutopilotParams& A)
		{
			P = Pts;
			const size_t N = P.size();
			S.assign(N, 0.0);
			for (size_t I = 1; I < N; ++I) S[I] = S[I - 1] + std::hypot(P[I].X - P[I - 1].X, P[I].Y - P[I - 1].Y);
			Total = N ? S.back() : 0.0;
			Speed.assign(N, A.RouteSpeed);
			// the line a driver reads: the route smoothed over about the wheelbase (three passes of a +- 3 m mean). A splice of the route builder (a 5 m sideways step where one road piece
			// hands over to the next, a 1.8 m stub out and back at a junction connector: the hero road has 20 of them) is no bend a truck drives, but the raw polyline made the plan crawl at the
			// bend minimum through it, and the steering of the front axle swung the nose 3-6 m into the oncoming lane at them
			std::vector<V2> Sm = P;
			if (A.SmoothM > 0.0)
			{
				for (int Pass = 0; Pass < 3; ++Pass)
				{
					std::vector<V2> Nx = Sm;
					size_t Lo = 0, Hi = 0;
					double Sx = 0.0, Sy = 0.0;
					for (size_t I = 0; I < N; ++I)
					{
						while (Hi < N && S[Hi] <= S[I] + A.SmoothM) { Sx += Sm[Hi].X; Sy += Sm[Hi].Y; ++Hi; }
						while (Lo < Hi && S[Lo] < S[I] - A.SmoothM) { Sx -= Sm[Lo].X; Sy -= Sm[Lo].Y; ++Lo; }
						const double Cn = static_cast<double>(Hi - Lo);
						if (Cn > 0.0 && I > 0 && I + 1 < N) Nx[I] = V2{ Sx / Cn, Sy / Cn };
					}
					Sm = Nx;
				}
			}
			auto AtSm = [&](double Sq)
			{
				Sq = std::min(std::max(Sq, 0.0), Total);
				size_t Lo = 0, Hi = N - 1;
				while (Hi - Lo > 1) { const size_t M = (Lo + Hi) / 2; if (S[M] <= Sq) Lo = M; else Hi = M; }
				const double T = (Sq - S[Lo]) / std::max(S[Lo + 1] - S[Lo], 1e-9);
				return V2{ Sm[Lo].X + (Sm[Lo + 1].X - Sm[Lo].X) * T, Sm[Lo].Y + (Sm[Lo + 1].Y - Sm[Lo].Y) * T };
			};
			// bends: curvature from the turn between the chords of +- 3 m (a window that is short enough not to wrap round a 3 m radius hairpin), the worst of the stations within 5 m. The turn is
			// between the chords' middles, 3 m apart: the old divisor of 6 m halved the curvature and planned every bend sqrt(2) too fast (4.4 m/s2 sideways, not LatAccel: a laden truck rolls over
			// near 3.5 m/s2), which the old steering hid by cutting the bend
			std::vector<double> Kap(N, 0.0), KapRight(N, 0.0);
			for (size_t I = 0; I < N && N > 1; ++I)
			{
				const V2 A0 = AtSm(S[I] - 3.0), A1 = AtSm(S[I]), A2 = AtSm(S[I] + 3.0);
				const double H0 = std::atan2(A1.Y - A0.Y, A1.X - A0.X), H1 = std::atan2(A2.Y - A1.Y, A2.X - A1.X);
				double D = H1 - H0;
				while (D > Pi) D -= TwoPi;
				while (D < -Pi) D += TwoPi;
				Kap[I] = std::fabs(D) / 3.0;
				KapRight[I] = std::max(D, 0.0) / 3.0;
			}
			// the line the truck drives: the smoothed route LaneOffsetM to its left, and in a bend to the right (keeping left, the oncoming lane is on its inside) the front axle swung out so far
			// that the tandem, which runs inside the front axle (by about Wheelbase^2 / 2R), keeps to its own side of the centre line: the front axle on sqrt((R + HalfWidthM + 0.5)^2 + Wheelbase^2)
			// (0.5 m for the tyres' slip and the steering's lag), what a driver of a long rigid truck does. In a bend to the left the lane is the inside one and the line moves in: the steering
			// pursues the line from the body's origin, which runs on it, so the front axle runs outside it by (Wheelbase^2 - (Wheelbase - FrontAxleM)^2) / 2R, towards the oncoming lane (the nose
			// 0.37 m over the centre line at the exit of the take-3 hairpin); moved in by that, the front axle keeps the lane and the tandem uses the verge. Both from 10 m before the bend to 10 m
			// after it, eased in and out over about 8 m, at most MaxSwingM and what the road's edge leaves (RoadHalfWidthM)
			std::vector<double> Off(N, A.LaneOffsetM);
			if (A.LaneOffsetM > 0.0 && A.MaxSwingM > 0.0)
			{
				std::vector<double> Sw(N, 0.0), Mx(N, 0.0);
				const double Rear = A.Wheelbase - A.FrontAxleM;
				// on a two-lane hill road of 7.2 m the truck's lane leaves 0.4 m to the edge (the films' road 1004: a line moved 1 m out put the left wheels over it, 450 roll and airborne lines)
				const double MaxMove = Clamp(A.RoadHalfWidthM - A.LaneOffsetM - A.HalfWidthM - 0.2, 0.0, A.MaxSwingM);
				for (size_t I = 0; I < N; ++I)
					if (KapRight[I] > 1e-3)
					{
						const double Rc = 1.0 / KapRight[I], Ri = Rc + A.HalfWidthM + 0.5;
						Sw[I] = Clamp(std::sqrt(Ri * Ri + A.Wheelbase * A.Wheelbase) - (Rc + A.LaneOffsetM), 0.0, MaxMove);
					}
					else if (Kap[I] > 1e-3)
					{
						// never in past the tightest the front axle turns (Wheelbase / sin(lock): 11.1 m for the Yak): the inside lane of a bend tighter than that is out of reach anyway, and the
						// move made the 8.5 m bend of the hero road's descent 5.3 m (full lock into the dip below it: a roll)
						const double Rl = 1.0 / Kap[I] - A.LaneOffsetM, RMin = A.Wheelbase / std::max(std::sin(A.MaxSteerRad), 0.1);
						Sw[I] = Clamp(std::min((A.Wheelbase * A.Wheelbase - Rear * Rear) / (2.0 * std::max(Rl, 1.0)), Rl - RMin), 0.0, MaxMove);
					}
				for (size_t I = 0; I < N; ++I)
				{
					for (size_t J = I; J < N && S[J] - S[I] <= 10.0; ++J) Mx[I] = std::max(Mx[I], Sw[J]);
					for (size_t J = I; J-- > 0 && S[I] - S[J] <= 10.0;) Mx[I] = std::max(Mx[I], Sw[J]);
				}
				for (int Pass = 0; Pass < 2; ++Pass)
				{
					std::vector<double> Nx = Mx;
					for (size_t I = 0; I < N; ++I)
					{
						double Sum = Mx[I]; int Cn = 1;
						for (size_t J = I + 1; J < N && S[J] - S[I] <= 4.0; ++J) { Sum += Mx[J]; ++Cn; }
						for (size_t J = I; J-- > 0 && S[I] - S[J] <= 4.0;) { Sum += Mx[J]; ++Cn; }
						Nx[I] = Sum / Cn;
					}
					Mx = Nx;
				}
				for (size_t I = 0; I < N; ++I) Off[I] += Mx[I];
			}
			P = OffsetLeft(Sm, Off);
			// the speeds, from the bends of the line the truck drives: the lane on the inside of a bend is tighter than the centre line (a left-hand hairpin of 8.5 m is 6.75 m in the left
			// lane), the one on the outside wider
			for (size_t I = 0; I < N; ++I) Kap[I] /= std::max(1.0 + (KapRight[I] > 0.0 ? 1.0 : -1.0) * Off[I] * Kap[I], 0.2);
			for (size_t I = 0; I < N; ++I)
			{
				double Kappa = 0.0;
				for (size_t J = I; J < N && S[J] - S[I] <= 5.0; ++J) Kappa = std::max(Kappa, Kap[J]);
				for (size_t J = I; J-- > 0 && S[I] - S[J] <= 5.0;) Kappa = std::max(Kappa, Kap[J]);
				double V = I < SpeedLimit.size() ? std::min(A.RouteSpeed, SpeedLimit[I]) : A.RouteSpeed;
				if (Kappa > 1e-4) V = std::min(V, std::max(A.MinBendSpeed, std::sqrt(A.LatAccel / Kappa)));
				Speed[I] = V;
			}
			if (N) Speed[N - 1] = 0.0;
			// braking: no point may be faster than the next one lets it be
			for (size_t I = N; I-- > 1;)
			{
				const double Ds = S[I] - S[I - 1];
				Speed[I - 1] = std::min(Speed[I - 1], std::sqrt(Speed[I] * Speed[I] + 2.0 * A.BrakeDecel * Ds));
			}
		}

		/** Point at arc length s (clamped). */
		V2 At(double Sq) const
		{
			if (P.empty()) return V2();
			Sq = std::min(std::max(Sq, 0.0), Total);
			size_t Lo = 0, Hi = P.size() - 1;
			while (Hi - Lo > 1) { const size_t M = (Lo + Hi) / 2; if (S[M] <= Sq) Lo = M; else Hi = M; }
			const double Len = std::max(S[Lo + 1] - S[Lo], 1e-9);
			const double T = (Sq - S[Lo]) / Len;
			return V2{ P[Lo].X + (P[Lo + 1].X - P[Lo].X) * T, P[Lo].Y + (P[Lo + 1].Y - P[Lo].Y) * T };
		}

		double SpeedAt(double Sq) const
		{
			if (P.empty()) return 0.0;
			Sq = std::min(std::max(Sq, 0.0), Total);
			size_t Lo = 0, Hi = P.size() - 1;
			while (Hi - Lo > 1) { const size_t M = (Lo + Hi) / 2; if (S[M] <= Sq) Lo = M; else Hi = M; }
			const double Len = std::max(S[Lo + 1] - S[Lo], 1e-9);
			return Lerp(Speed[Lo], Speed[Lo + 1], (Sq - S[Lo]) / Len);
		}
	};

	class Autopilot
	{
	public:
		AutopilotParams A;
		Route R;
		double Progress = 0.0;          // arc length of the truck's nearest route point
		double Lateral = 0.0;           // distance to the route, m
		double TargetSpeed = 0.0;
		double ObstacleGap = 1e9;       // how far the truck can still go before its footprint meets something in its way (m; 1e9: nothing), for the logs and the tests
		bool bDone = false;

		/** The route (a polyline of the road's centre: the lane is LaneOffsetM to its left) and the speed limit of every point. */
		void Start(const std::vector<V2>& Pts, const std::vector<double>& SpeedLimit, const AutopilotParams& Params)
		{
			A = Params;
			R.Build(Pts, SpeedLimit, A);
			Progress = 0.0; Idx = 0; Steer = 0.0; Locks = LockAid(); ThrInteg = 0.0; bDone = false; Lateral = 0.0; ObstacleGap = 1e9;
		}

		/** What stands or moves on the road near the truck (the traffic's vehicles), world metres; kept until the next call. */
		void SetObstacles(std::vector<AutopilotObstacle> Obs) { Obstacles = std::move(Obs); }

		/** Where the truck is (x, y m), its heading (unit x, y) and speed along it, whether a driven wheel spins and the road grade under it (% , + = uphill); returns the driver input. */
		DriverInput Update(double X, double Y, double FwdX, double FwdY, double Speed, double Dt, bool bWheelspin = false, double GradePct = 0.0, int32_t Grounded = -1, int32_t Wheels = -1, double EngineRpm = 0.0)
		{
			DriverInput In;
			In.bParkingBrake = false;
			if (R.P.size() < 2) return In;
			// nearest point of the route in a window of segments (the whole route when the thread is lost)
			auto Nearest = [&](int From, int To, double& OutDist, double& OutProg, int& OutIdx)
			{
				OutDist = 1e12;
				for (int J = std::max(From, 0); J <= std::min(To, static_cast<int>(R.P.size()) - 2); ++J)
				{
					const V2 A0 = R.P[J], B = R.P[J + 1];
					const double Dx = B.X - A0.X, Dy = B.Y - A0.Y;
					const double L2 = std::max(Dx * Dx + Dy * Dy, 1e-9);
					const double T = Clamp(((X - A0.X) * Dx + (Y - A0.Y) * Dy) / L2, 0.0, 1.0);
					const double D = std::hypot(X - (A0.X + Dx * T), Y - (A0.Y + Dy * T));
					if (D < OutDist) { OutDist = D; OutProg = R.S[J] + T * std::sqrt(L2); OutIdx = J; }
				}
			};
			double Dist = 0.0, Prog = Progress;
			int I2 = Idx;
			Nearest(Idx - 4, Idx + 80, Dist, Prog, I2);
			if (Dist > 30.0) Nearest(0, static_cast<int>(R.P.size()) - 2, Dist, Prog, I2);
			Idx = I2; Progress = std::max(Prog, Progress - 5.0); Lateral = Dist;
			if (bDone || Progress > R.Total - A.EndMargin)
			{
				bDone = true;
				In.Throttle = 0.0; In.Brake = 1.0; In.Steer = 0.0; In.bParkingBrake = std::fabs(Speed) < 0.5;
				return In;
			}
			// the steering: pure pursuit of a point of the lane ahead (6-26 m with the speed) from the body's origin. The lane is the route smoothed, kept left and swung out in tight bends to
			// the right (Route::Build): pursuit cuts a bend by about Ld^2 / 8R, the swing and the lane's own offset keep the nose out of the oncoming lane. A Stanley controller on the front
			// axle tried here (2026-10-27) tracked the lane closer but met a hairpin tighter than the truck turns too late (it ran 2.5 m wide and off the road of Drive_Arc_R40_And_R12), and
			// fought the crab of the body on a leaning slope (Drive_Gravel_Climb_Needs_The_Locks: stuck)
			const double FL = std::max(std::hypot(FwdX, FwdY), 1e-9);
			const double Fx = FwdX / FL, Fy = FwdY / FL;
			const double Ld = Clamp(4.5 + 0.6 * std::max(Speed, 0.0), 6.0, 26.0);
			const V2 Tgt = R.At(Progress + Ld);
			double Tx = Tgt.X - X, Ty = Tgt.Y - Y;
			const double TLen = std::max(std::hypot(Tx, Ty), 1.0);
			Tx /= TLen; Ty /= TLen;
			const double Alpha = std::atan2(Fx * Ty - Fy * Tx, Fx * Tx + Fy * Ty);          // + = the target is on the right
			const double Delta = std::atan(2.0 * A.Wheelbase * std::sin(Alpha) / TLen);
			Steer = MoveToward(Steer, Clamp(Delta / A.MaxSteerRad, -1.0, 1.0), A.SteerRate * Dt);
			In.Steer = Steer;
			// speed from the plan a little ahead
			TargetSpeed = R.SpeedAt(Progress + 0.5 * std::max(Speed, 2.0));
			// off its line (run wide at a bend tighter than the truck turns): a driver finds the road again at a walking pace; the plan's speed from there sent the truck at full throttle and full
			// lock down the fall-away beside the hero road and rolled it (Hero_Route_Descent_Brakes_Stay_Cool)
			if (Lateral > 3.0) TargetSpeed = std::min(TargetSpeed, 2.5);
			// and no faster than the bend the wheels are steering lets it go at LatAccel (curvature tan(steer) / wheelbase): a driver still on full lock out of a hairpin does not floor it because the
			// road ahead is straight (the descent of the hero road: full throttle at full lock out of its 8.5 m bend)
			TargetSpeed = std::min(TargetSpeed, std::sqrt(A.LatAccel * A.Wheelbase / std::max(std::tan(std::fabs(Steer) * A.MaxSteerRad), 1e-3)));
			// something standing or moving in the truck's way (the traffic's vehicles): it slows to stop ObstacleStopM short of it, at ObstacleDecel, and holds on the brake there. Twice: with
			// every vehicle moved on its velocity to when the truck gets there (a car coming the other way, one crossing), and where they are now with the speed of the first one in the path
			// (a lorry ahead driving away from the truck: the truck may go as fast as stops behind it if it stops too, and keeps a second of its speed more; seen only where it will be, the
			// lorry drew the truck to 1.8 m of its tail)
			double Lead = 0.0;
			const double GapNow = FreeDistance(X, Y, Fx, Fy, Speed, false, &Lead);
			const double GapAhead = FreeDistance(X, Y, Fx, Fy, Speed, true, nullptr);
			Lead = std::max(Lead, 0.0);
			ObstacleGap = std::min(GapNow, GapAhead);
			const bool bBlocked = ObstacleGap < 1e8;
			if (bBlocked)
			{
				TargetSpeed = std::min(TargetSpeed, std::sqrt(2.0 * A.ObstacleDecel * std::max(0.0, GapAhead - A.ObstacleStopM)));
				TargetSpeed = std::min(TargetSpeed, std::sqrt(Lead * Lead + 2.0 * A.ObstacleDecel * std::max(0.0, GapNow - A.ObstacleStopM - 1.0 * Lead)));
			}
			const double Err = TargetSpeed - Speed;
			// the pedal of a driver who holds a speed: what the grade asks for (feed-forward) plus the error, plus what it took so far (the integral; it does not wind up while the pedal is at an end).
			// The old rule (error only) gave no throttle at the target speed, so on a 12 % climb the truck fell back below it, the box changed down, the truck surged and the box went up again
			const double Ff = Clamp(0.25 + 3.5 * GradePct * 0.01, 0.0, 0.85);
			const double Raw = Ff + 0.45 * Err + ThrInteg;
			if (!((Raw >= 1.0 && Err > 0.0) || (Raw <= 0.0 && Err < 0.0))) ThrInteg = Clamp(ThrInteg + 0.12 * Err * Dt, -0.6, 0.6);
			In.Throttle = Err < -0.4 ? 0.0 : Clamp(Ff + 0.45 * Err + ThrInteg, 0.0, 1.0);
			In.Brake = Err < -0.4 ? Clamp(-Err * 0.5, 0.0, 0.9) : 0.0;
			if (In.Brake > 0.0) ThrInteg = std::min(ThrInteg, 0.0);
			// a long steep descent: the exhaust brake carries the truck (what a driver does before the service brakes fade); full level when it is picking up speed, level 2 otherwise
			if (A.bEngineBrake && GradePct < -6.0 && Speed > 1.5)
				In.EngineBrakeLevel = (Err < 0.5 || GradePct < -12.0) ? 3 : 2;
			// something in the way: no creeping up to it (the pedal's feed-forward would roll a stopped truck), and the full pedal when the brakes must give more than a firm stop: the stop in
			// the room left plus the slope pulling the truck down it (on a 20 % descent 2 m/s2 of the brakes go to holding the truck: the laden Yak stopped 1.7 m short of a coach there)
			if (bBlocked)
			{
				if (TargetSpeed < 0.3) { In.Throttle = 0.0; In.Brake = std::max(In.Brake, std::fabs(Speed) < 0.3 ? 0.5 : 0.9); ThrInteg = 0.0; }
				const double V2s = Speed * Speed;
				const double Need = std::max(V2s / (2.0 * std::max(GapAhead - A.ObstacleStopM, 0.1)), std::max(0.0, V2s - Lead * Lead) / (2.0 * std::max(GapNow - A.ObstacleStopM, 0.1)))
				                  + Gravity * std::max(0.0, -GradePct * 0.01);
				if (Speed > 0.5 && Need > 1.2 * A.ObstacleDecel) { In.Throttle = 0.0; In.Brake = 1.0; ThrInteg = 0.0; }
			}
			// traction aid: the driver's lock aid (LockAid: a spinning or hanging driven wheel at crawl speed with the pedal down)
			if (A.bTractionAid) In.bDiffLock = In.bInterAxleLock = Locks.Update(Dt, Speed, In.Throttle, bWheelspin, Grounded, Wheels, EngineRpm);
			return In;
		}

		/** How far the truck can go along its lane before its footprint (FrontM / RearM / HalfWidthM around the body's origin, the steered axle on the lane, the body along the chord to the lane a
		 *  wheelbase behind) meets an obstacle: each where it is now, or (bPredict) moved on its velocity to when the truck gets there (at most 4 s ahead); 1e9 when nothing is in the way within
		 *  a firm stop and 15 m. OutLeadSpeed: the speed of the obstacle met along the truck's heading. */
		double FreeDistance(double X, double Y, double Fx, double Fy, double Speed, bool bPredict = true, double* OutLeadSpeed = nullptr) const
		{
			if (OutLeadSpeed) *OutLeadSpeed = 0.0;
			if (Obstacles.empty()) return 1e9;
			const double V = std::max(Speed, 0.0);
			const double Look = Clamp(V * V / (2.0 * A.ObstacleDecel) + A.ObstacleStopM + 15.0, 25.0, 90.0);
			const double HalfLen = 0.5 * (A.FrontM + A.RearM), HalfW = A.HalfWidthM + A.ObstacleMarginM;
			const double Mid = 0.5 * (A.FrontM - A.RearM);                     // the footprint's centre ahead of the origin
			const double SFa = Progress + A.FrontAxleM;
			// what is behind the truck's origin (a car that ran into its tail, one it has passed) is not in its way
			std::vector<const AutopilotObstacle*> Ahead;
			for (const AutopilotObstacle& O : Obstacles)
				if (std::isfinite(O.Centre.X) && std::isfinite(O.Centre.Y) && std::isfinite(O.Velocity.X) && std::isfinite(O.Velocity.Y) && (O.Centre.X - X) * Fx + (O.Centre.Y - Y) * Fy > 0.0)
					Ahead.push_back(&O);
			if (Ahead.empty()) return 1e9;
			auto Hits = [&](double D)
			{
				V2 C, F;
				if (D <= 0.0) { C = V2{ X + Fx * Mid, Y + Fy * Mid }; F = V2{ Fx, Fy }; }          // where it stands now
				else
				{
					const V2 Pf = R.At(SFa + D), Pr = R.At(SFa + D - A.Wheelbase);
					double Hx = Pf.X - Pr.X, Hy = Pf.Y - Pr.Y;
					const double HL = std::hypot(Hx, Hy);
					if (HL < 1e-6) { Hx = Fx; Hy = Fy; } else { Hx /= HL; Hy /= HL; }
					C = V2{ Pf.X - Hx * (A.FrontAxleM - Mid), Pf.Y - Hy * (A.FrontAxleM - Mid) };
					// the path starts from where the truck is: on the arc its wheels steer now (the rear axle on a circle of Wheelbase / tan(steer), the wheels take time to turn), joining the
					// path on the line over 10 m. The take-5 film: 0.9 m off its line at a switchback's exit and yawed 20 deg more, the truck's body swept a standing SUV that a path on the line
					// passed 2 m clear. Take 6: drawn straight on, a nose yawed across the centre line in the switchback ran into the waiting SUV, where the real path curves away from it
					const double W = std::max(0.0, 1.0 - D / 10.0);
					if (W > 0.0)
					{
						const double K = std::tan(Clamp(Steer, -1.0, 1.0) * A.MaxSteerRad) / std::max(A.Wheelbase, 0.5);      // + = to the right
						const double Th = Clamp(K * D, -0.5 * Pi, 0.5 * Pi), Back = A.Wheelbase - A.FrontAxleM;               // the origin's lead on the rear axle
						const double Along = std::fabs(K) > 1e-6 ? std::sin(Th) / K : D, Across = std::fabs(K) > 1e-6 ? (1.0 - std::cos(Th)) / K : 0.0;
						const double Ax = std::cos(Th) * Fx - std::sin(Th) * Fy, Ay = std::sin(Th) * Fx + std::cos(Th) * Fy;  // the heading after the arc (the right of (x, y) is (-y, x))
						const double Rx = X - Fx * Back + Fx * Along - Fy * Across, Ry = Y - Fy * Back + Fy * Along + Fx * Across;
						C = V2{ W * (Rx + Ax * (Back + Mid)) + (1.0 - W) * C.X, W * (Ry + Ay * (Back + Mid)) + (1.0 - W) * C.Y };
						Hx = W * Ax + (1.0 - W) * Hx; Hy = W * Ay + (1.0 - W) * Hy;
						const double Hn = std::max(std::hypot(Hx, Hy), 1e-9);
						Hx /= Hn; Hy /= Hn;
					}
					F = V2{ Hx, Hy };
				}
				// the others moved on their velocity to when the truck gets there: along the truck's path up to 4 s, across it 1 s at most. Traffic keeps its lane: an SUV coming down out of a
				// bend in its own lane, its nose a few degrees towards the truck's, drawn straight on for 4 s, stopped the truck for a car that passed it with 3.8 m of air (take 5)
				const double T = bPredict ? std::min(D / std::max(V, 1.0), 4.0) : 0.0, Tn = std::min(T, 1.0);
				for (const AutopilotObstacle* O : Ahead)
				{
					const double Va = O->Velocity.X * F.X + O->Velocity.Y * F.Y, Vn = -O->Velocity.X * F.Y + O->Velocity.Y * F.X;
					const V2 Oc{ O->Centre.X + F.X * Va * T - F.Y * Vn * Tn, O->Centre.Y + F.Y * Va * T + F.X * Vn * Tn };
					if (RectsOverlap(C, F, HalfLen, HalfW, Oc, O->Forward, O->HalfLen, O->HalfWidth)) return O;
				}
				return static_cast<const AutopilotObstacle*>(nullptr);
			};
			auto Met = [&](double D, const AutopilotObstacle* O) { if (OutLeadSpeed) *OutLeadSpeed = O->Velocity.X * Fx + O->Velocity.Y * Fy; return D; };
			if (const AutopilotObstacle* O = Hits(0.0)) return Met(0.0, O);
			for (double D = 1.0; D <= Look; D += 1.0)
			{
				const AutopilotObstacle* O = Hits(D);
				if (!O) continue;
				double Lo = D - 1.0, Hi = D;                                         // to a few cm: the stop is planned from it
				for (int K = 0; K < 5; ++K) { const double M = 0.5 * (Lo + Hi); (Hits(M) ? Hi : Lo) = M; }
				return Met(Lo, O);
			}
			return 1e9;
		}

	private:
		int Idx = 0;
		double Steer = 0.0;
		LockAid Locks;
		double ThrInteg = 0.0;
		std::vector<AutopilotObstacle> Obstacles;
	};

	/** What a driver would feel on the way: counts per kind, the worst value and where. */
	struct DriveAnomaly
	{
		int Count = 0;
		double Worst = 0.0;
		double AtS = 0.0;               // route arc length of the worst one
		double AtX = 0.0, AtY = 0.0;
	};

	class DriveMonitor
	{
	public:
		enum Kind { Jolt, Airborne, Roll, Pitch, Chatter, Fade, Runaway, Stuck, OffRoad, Fall, KindCount };
		DriveAnomaly K[KindCount];
		double ChatterDeg = 0.3;            // smallest swing (degrees, from the slow part to the peak) of a pitch or roll oscillation that counts as shaking
		/** After the truck was put somewhere else: forget the slow part of the pitch and roll. */
		void Reseed() { Pitch_.Reset(); Roll_.Reset(); HfAmp = 0.0; }
		double HfDeg() const { return HfAmp; }
		static const char* Name(int Kd) { static const char* N[] = { "jolt", "airborne", "roll", "pitch", "chatter", "fade", "runaway", "stuck", "offroad", "fall" }; return N[Kd]; }

		/** One tick. Az: vertical acceleration of the body (m/s^2), Grounded wheels of Total, roll / pitch in degrees (pitch against the road grade), Speed along the body, Target planned speed,
		 *  Lateral the distance to the route, S route progress, X / Y position, BrakeEff the effectiveness of the most faded axle, BrakeTempC the hottest drum, BrakeCmd the pedal. Returns the kind of an event that needs the truck put back on the route (Stuck, OffRoad, Fall) or -1. */
		int Tick(double Dt, double T, double Az, int Grounded, int Total, double RollDeg, double PitchRelDeg, double Speed, double Target, double Lateral, double S, double X, double Y,
			double BrakeEff = 1.0, double BrakeTempC = 0.0, double BrakeCmd = 0.0)
		{
			// chatter: the body shaking at 3 Hz or more where the road is smooth (pitch or roll crossing their own slow part five times within 0.8 s, every swing above ChatterDeg); a step of the
			// road or a brake application is a transient and crosses once. The road of the harness has no roughness, so this is the model's own oscillation (a damper or tyre loop that is not
			// stable) or a kink of the road geometry
			HfAmp = std::max(Pitch_.Update(PitchRelDeg, T, Dt, ChatterDeg), Roll_.Update(RollDeg, T, Dt, ChatterDeg));
			if (T < 3.0) return -1;
			// one event per kind and 2 s of simulated time (a roll of 3 s is one roll, not 360 ticks); the worst value and its place are kept
			auto Note = [&](int Kd, double V)
			{
				DriveAnomaly& A = K[Kd];
				if (T - LastT[Kd] > 2.0 || A.Count == 0) ++A.Count;
				LastT[Kd] = T;
				if (A.Count == 1 && A.Worst == 0.0 && A.AtX == 0.0 && A.AtY == 0.0) { A.Worst = V; A.AtS = S; A.AtX = X; A.AtY = Y; }
				else if (std::fabs(V) > std::fabs(A.Worst)) { A.Worst = V; A.AtS = S; A.AtX = X; A.AtY = Y; }
			};
			if (T > 6.0 && std::fabs(Speed) > 1.0 && HfAmp > 0.0) Note(Chatter, HfAmp);
			// brakes: fade = the hottest axle brakes at less than 85 % (the worst value kept is the drum temperature); runaway = more than 4 m/s over the planned speed on full brakes for 3 s
			if (BrakeEff < 0.85) Note(Fade, BrakeTempC);
			RunT = (Speed > Target + 4.0 && Speed > 4.0 && BrakeCmd > 0.8) ? RunT + Dt : 0.0;
			if (RunT > 3.0) Note(Runaway, Speed - Target);
			if (std::fabs(Az) > 14.0) Note(Jolt, Az);
			AirT = Grounded <= Total / 2 ? AirT + Dt : 0.0;
			if (AirT > 0.35) Note(Airborne, Grounded);
			if (std::fabs(RollDeg) > 9.0) Note(Roll, RollDeg);
			if (std::fabs(PitchRelDeg) > 12.0) Note(Pitch, PitchRelDeg);
			StuckT = (Speed < 0.35 && Target > 2.0) ? StuckT + Dt : 0.0;
			OffT = Lateral > 7.0 ? OffT + Dt : 0.0;
			FallT = Grounded == 0 ? FallT + Dt : 0.0;
			if (StuckT > 5.0) { Note(Stuck, Target); StuckT = 0.0; return Stuck; }
			if (OffT > 3.0) { Note(OffRoad, Lateral); OffT = 0.0; return OffRoad; }
			if (FallT > 1.5) { Note(Fall, 0.0); FallT = 0.0; return Fall; }
			return -1;
		}

	private:
		double AirT = 0.0, StuckT = 0.0, OffT = 0.0, FallT = 0.0, RunT = 0.0;
		double LastT[KindCount] = { -100, -100, -100, -100, -100, -100, -100, -100, -100, -100 };
		double HfAmp = 0.0;

		/** Zero crossings of a signal about its own slow part (time constant 0.4 s). */
		struct Osc
		{
			double Ema = 0.0, Peak = 0.0;
			int Sign = 0, N = 0;
			double CrossT[5] = {}, CrossPeak[5] = {};
			bool bInit = false;
			void Reset() { bInit = false; Sign = 0; N = 0; Peak = 0.0; }
			/** Returns the mean swing when the last five crossings lie within 0.8 s and every swing between them is above MinSwing, else 0. */
			double Update(double V, double T, double Dt, double MinSwing)
			{
				if (!bInit) { Ema = V; bInit = true; }
				Ema += (V - Ema) * std::min(Dt / 0.4, 1.0);
				const double H = V - Ema;
				Peak = std::max(Peak, std::fabs(H));
				const int Sg = H > 0.05 * MinSwing ? 1 : (H < -0.05 * MinSwing ? -1 : 0);
				if (Sg == 0 || Sg == Sign) return Last(T, MinSwing);
				if (Sign != 0)
				{
					for (int I = 0; I < 4; ++I) { CrossT[I] = CrossT[I + 1]; CrossPeak[I] = CrossPeak[I + 1]; }
					CrossT[4] = T; CrossPeak[4] = Peak; N = std::min(N + 1, 5);
					Peak = 0.0;
				}
				Sign = Sg;
				return Last(T, MinSwing);
			}
			double Last(double T, double MinSwing) const
			{
				if (N < 5 || CrossT[4] - CrossT[0] > 0.8 || T - CrossT[4] > 0.3) return 0.0;
				double Sum = 0.0;
				for (int I = 1; I < 5; ++I) { if (CrossPeak[I] < MinSwing) return 0.0; Sum += CrossPeak[I]; }
				return Sum / 4.0;
			}
		} Pitch_, Roll_;
	};
}
