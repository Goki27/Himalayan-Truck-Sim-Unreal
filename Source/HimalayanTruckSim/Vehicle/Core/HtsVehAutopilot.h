// Autopilot of the vehicle core: drives a route (a polyline of lane centre points) the way the pawn's route test does (pure pursuit on a point ahead, a speed plan from the bends and the
// end of the route), and watches what a driver would feel (DriveMonitor: jolts, wheels in the air, roll, pitch against the road grade, stuck, off the road, a fall). Plain C++.
// Used by the standalone harness (Tests/VehicleCore: synthetic roads, the lane graph of the whole map) and, later, by the pawn's route test so that both run the same driver.
#pragma once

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
	};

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

		void Build(const std::vector<V2>& Pts, const std::vector<double>& SpeedLimit, const AutopilotParams& A)
		{
			P = Pts;
			const size_t N = P.size();
			S.assign(N, 0.0);
			for (size_t I = 1; I < N; ++I) S[I] = S[I - 1] + std::hypot(P[I].X - P[I - 1].X, P[I].Y - P[I - 1].Y);
			Total = N ? S.back() : 0.0;
			Speed.assign(N, A.RouteSpeed);
			// the line a driver reads: the route smoothed over about the wheelbase (three passes of a +- 3 m mean). A splice of the route builder (a 5 m sideways step where one road piece
			// hands over to the next, a corner of a junction connector) is no bend a truck drives, but the raw polyline made the plan crawl at the bend minimum through it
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
			// bends: curvature from the turn over +- 3 m (a window that is short enough not to wrap round a 3 m radius hairpin), the worst of the stations within 5 m
			std::vector<double> Kap(N, 0.0);
			for (size_t I = 0; I < N && N > 1; ++I)
			{
				const V2 A0 = AtSm(S[I] - 3.0), A1 = AtSm(S[I]), A2 = AtSm(S[I] + 3.0);
				const double H0 = std::atan2(A1.Y - A0.Y, A1.X - A0.X), H1 = std::atan2(A2.Y - A1.Y, A2.X - A1.X);
				double D = H1 - H0;
				while (D > Pi) D -= TwoPi;
				while (D < -Pi) D += TwoPi;
				Kap[I] = std::fabs(D) / 6.0;
			}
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
		bool bDone = false;

		void Start(const std::vector<V2>& Pts, const std::vector<double>& SpeedLimit, const AutopilotParams& Params)
		{
			A = Params;
			R.Build(Pts, SpeedLimit, A);
			Progress = 0.0; Idx = 0; Steer = 0.0; Locks = LockAid(); ThrInteg = 0.0; bDone = false; Lateral = 0.0;
		}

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
			// pure pursuit
			const double Ld = Clamp(4.5 + 0.6 * std::max(Speed, 0.0), 6.0, 26.0);
			const V2 Tgt = R.At(Progress + Ld);
			double Tx = Tgt.X - X, Ty = Tgt.Y - Y;
			const double TLen = std::max(std::hypot(Tx, Ty), 1.0);
			Tx /= TLen; Ty /= TLen;
			const double FL = std::max(std::hypot(FwdX, FwdY), 1e-9);
			const double Fx = FwdX / FL, Fy = FwdY / FL;
			const double Alpha = std::atan2(Fx * Ty - Fy * Tx, Fx * Tx + Fy * Ty);          // + = the target is on the right
			const double Delta = std::atan(2.0 * A.Wheelbase * std::sin(Alpha) / TLen);
			Steer = MoveToward(Steer, Clamp(Delta / A.MaxSteerRad, -1.0, 1.0), A.SteerRate * Dt);
			In.Steer = Steer;
			// speed from the plan a little ahead
			TargetSpeed = R.SpeedAt(Progress + 0.5 * std::max(Speed, 2.0));
			// off its line (run wide at a bend tighter than the truck turns): a driver finds the road again at a walking pace; the plan's speed from there sent the truck at full throttle and full
			// lock down the fall-away beside the hero road and rolled it (Hero_Route_Descent_Brakes_Stay_Cool)
			if (Lateral > 3.0) TargetSpeed = std::min(TargetSpeed, 2.5);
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
			// traction aid: the driver's lock aid (LockAid: a spinning or hanging driven wheel at crawl speed with the pedal down)
			if (A.bTractionAid) In.bDiffLock = In.bInterAxleLock = Locks.Update(Dt, Speed, In.Throttle, bWheelspin, Grounded, Wheels, EngineRpm);
			return In;
		}

	private:
		int Idx = 0;
		double Steer = 0.0;
		LockAid Locks;
		double ThrInteg = 0.0;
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
