#include "HtsMotion.h"

#include "HtsDriver.h"
#include "HtsNetwork.h"
#include "HtsRoad.h"
#include "HtsVehicle.h"
#include "HtsWorld.h"

#include <cmath>

namespace Hts
{
	namespace
	{
		constexpr double Deg = Pi / 180.0, MoGravity = 9.81; // (not G: a unity build shares this namespace with HtsNetwork.cpp and HtsRoad.cpp, which use G as a local)

		double Wrap(double A)
		{
			if (!IsFinite(A)) return 0.0;
			A = std::fmod(A + Pi, 2.0 * Pi);
			return A < 0.0 ? A + Pi : A - Pi;
		}

		Vec2 Dir(double Yaw) { return Vec2(std::cos(Yaw), std::sin(Yaw)); }

		/** A spring-damper body angle towards Target: natural frequency Hz, damping ratio Zeta (semi-implicit, stable for any Dt). */
		void Spring(double& X, double& V, double Target, double Hz, double Zeta, double Dt)
		{
			const double W = 2.0 * Pi * Hz;
			V += (W * W * (Target - X) - 2.0 * Zeta * W * V) * Dt;
			X += V * Dt;
			if (!IsFinite(X) || !IsFinite(V)) X = V = 0.0;
		}

		/** The stretch of the brain's line the front axle is smoothed over (half of it each side): 0.5 s of travel plus 0.6 of the
		 *  wheelbase. A driver starts turning that far before a bend (the steering leads), the wheel turns at his pace (a long vehicle
		 *  starts earlier), and the bend is cut by only about w^2 / 6R. */
		double SmoothingFor(double Speed, double Wheelbase) { return Clamp(0.5 * std::fabs(Speed) + 0.6 * Wheelbase, 0.5, 8.0); }

		/** The road's rise per metre at s on the line d, the way Dir drives: over 4 m (2 m each side, within the road). */
		double GradeAt(const Road& R, double S, double D, int Dir)
		{
			const double A = Clamp(S - 2.0, 0.0, R.Length()), B = Clamp(S + 2.0, 0.0, R.Length());
			if (B - A < 0.5) return 0.0;
			const double G0 = (R.Pos(B, D).Z - R.Pos(A, D).Z) / (B - A) * static_cast<double>(Dir);
			return IsFinite(G0) ? Clamp(G0, -1.0, 1.0) : 0.0;
		}

		constexpr double Taps[5] = { -1.0, -0.5, 0.0, 0.5, 1.0 }; // the smoothing's samples, in half-stretches

		/** The brain's line, drawn smooth: a cubic through the road's own samples with their own tangents, d metres to the right of it.
		 *  Road::Pos joins the samples with straight pieces: a 10 m bend from 1 m chords kinks 5.7 degrees at every sample, and a body
		 *  following that shivers (about 6 mm, five times a second at 5 m/s: several m/s2 of sideways jolt). Past the ends: straight on. */
		Vec2 SmoothPos(const Road& R, double S, double D)
		{
			if (!(S >= 0.0 && S <= R.Length()) || R.Count() < 3) return R.PosExtended(S, D);
			const double Sp = R.Spacing();
			const double F = Min(S / Sp, static_cast<double>(R.Count()) - 1.001);
			const double I = std::floor(F), T = F - I, T2 = T * T, T3 = T2 * T;
			const Vec2 P0 = R.Point(I * Sp).XY(), P1 = R.Point((I + 1.0) * Sp).XY();
			const Vec2 M0 = R.Tangent(I * Sp) * Sp, M1 = R.Tangent((I + 1.0) * Sp) * Sp;
			const Vec2 C = P0 * (2.0 * T3 - 3.0 * T2 + 1.0) + M0 * (T3 - 2.0 * T2 + T) + P1 * (-2.0 * T3 + 3.0 * T2) + M1 * (T3 - T2);
			return C + R.RightOf(S) * D;
		}
	}

	MotionClass MotionClassOf(const VehicleType& T)
	{
		// roll gradients: 5-7 deg/g for cars (TRAFFIC_MOTION_REFERENCE.md 5), softer for SUVs, vans, buses and lorries (design values);
		// pitch about half the roll; ride frequency: street cars 1.0-1.5 Hz, a laden coach 1.75-1.88 Hz (5; Indian hill buses and lorries
		// run laden); damping, steer rates and locks per class are design values (the list at the end of the reference)
		MotionClass C;
		using VC = VehicleCategory;
		switch (T.Category)
		{
		case VC::Hatchback: case VC::Mpv: C.RollDegPerG = 6.0; C.PitchDegPerG = 3.5; C.Hz = 1.4; C.Damping = 0.55; C.SteerRateDeg = 30.0; C.MaxSteerDeg = 35.0; break;
		case VC::Suv: case VC::Pickup: C.RollDegPerG = 7.5; C.PitchDegPerG = 4.0; C.Hz = 1.3; C.Damping = 0.55; C.SteerRateDeg = 30.0; C.MaxSteerDeg = 34.0; break;
		case VC::Van: case VC::MiniTruck: C.RollDegPerG = 8.0; C.PitchDegPerG = 4.0; C.Hz = 1.4; C.Damping = 0.5; C.SteerRateDeg = 28.0; C.MaxSteerDeg = 37.0; break;
		case VC::Truck: case VC::Tanker: C.RollDegPerG = 8.0; C.PitchDegPerG = 2.5; C.Hz = 1.8; C.Damping = 0.5; C.SteerRateDeg = 25.0; C.MaxSteerDeg = 45.0; C.Wander = 0.12; break;
		case VC::Bus: C.RollDegPerG = 9.0; C.PitchDegPerG = 3.0; C.Hz = 1.8; C.Damping = 0.5; C.SteerRateDeg = 25.0; C.MaxSteerDeg = 50.0; C.Wander = 0.12; break;
		case VC::ThreeWheeler: C.RollDegPerG = 6.0; C.PitchDegPerG = 3.0; C.Hz = 1.6; C.Damping = 0.5; C.SteerRateDeg = 35.0; C.MaxSteerDeg = 40.0; C.Wander = 0.2; break;
		case VC::Tractor: C.RollDegPerG = 1.0; C.PitchDegPerG = 0.5; C.Hz = 2.5; C.Damping = 0.7; C.SteerRateDeg = 15.0; C.MaxSteerDeg = 30.0; C.Wander = 0.05; break;
		case VC::Motorbike: case VC::Scooter: C.RollDegPerG = 0.0; C.PitchDegPerG = 2.0; C.Hz = 1.8; C.Damping = 0.55; C.SteerRateDeg = 40.0; C.MaxSteerDeg = 30.0; C.Wander = 0.2; C.bLean = true; break;
		}
		return C;
	}

	BrainSample SampleOf(const Road& R, const Driver& B, double Time)
	{
		BrainSample S;
		const double Front = B.S + B.Dir * 0.6 * B.HalfLen();
		const double W = SmoothingFor(B.V, 1.2 * B.HalfLen()) * 0.5;
		Vec2 Sum;
		for (const double T : Taps) Sum = Sum + SmoothPos(R, Front + B.Dir * W * T, B.D);
		S.FrontTarget = Vec3(Sum.X / 5.0, Sum.Y / 5.0, R.Pos(Front, B.D).Z);
		S.Grade = GradeAt(R, Front, B.D, B.Dir);
		S.Tangent = R.Tangent(Front) * static_cast<double>(B.Dir);
		S.Curvature = R.Curv(Front) * static_cast<double>(B.Dir);
		S.Speed = B.V;
		S.Accel = B.LastA;
		S.Time = Time;
		S.Road = B.RoadId;
		S.Dir = B.Dir;
		S.LeftD = -static_cast<double>(B.Dir) * B.D;
		S.bCruising = (B.State == DriverState::Cruise || B.State == DriverState::Follow) && B.Indicator == 0; // the brain sets its indicator for any sideways move of more than half a metre
		S.bValid = true;
		return S;
	}

	namespace
	{
		/** A point X metres along the vehicle's route from where it is (s, d on its road, driving Dir; X may be negative, behind it): past
		 *  the road's end onto the connector path it takes and the road after that (up to three hand-overs), else straight on. Out: its
		 *  position, its direction of travel and the curvature there (+ = the heading angle grows). */
		void AlongRoute(const TrafficWorld& W, const WorldVehicle& V, double X, Vec2& OutP, Vec2& OutDir, double& OutCurv)
		{
			const Network& N = W.Net();
			int RoadId = V.Brain.RoadId, Dir = V.Brain.Dir;
			double S = V.Brain.S, D = V.Brain.D;
			// behind the start of a junction path: on the road it came from, from where the vehicle is, not the path's own start tangent carried
			// backwards (a 0.3 m joint path's tangent can point well off the road: the smoothing taps behind the vehicle swung 1.2 m sideways at the
			// hand-over, 28 Oct, the editor's smooth-motion test)
			if (X < 0.0 && N.IsConnectorRoad(RoadId) && S + Dir * X < 0.0)
			{
				const NetConnector& C = N.Connector(N.ConnectorOfRoad(RoadId));
				if (C.FromRoad >= 0 && C.FromRoad < N.RoadCount())
				{
					const Road& F = N.RoadOf(C.FromRoad);
					const int FDir = C.FromEnd == 1 ? 1 : -1;
					const double FEnd = FDir > 0 ? F.Length() : 0.0;
					const Vec2 Here = N.RoadOf(RoadId).PosExtended(S, D), E = F.Point(FEnd).XY(), T = F.Tangent(FEnd);
					const double At = FEnd + (Here - E).Dot(T) + FDir * X, In = Clamp(At, 0.0, F.Length());
					OutP = SmoothPos(F, At, (Here - E).Dot(T.Right()));
					OutDir = F.Tangent(In) * static_cast<double>(FDir);
					OutCurv = F.Curv(In) * static_cast<double>(FDir);
					return;
				}
			}
			for (int Hop = 0; Hop < 3; ++Hop)
			{
				const Road& R = N.RoadOf(RoadId);
				const double Left = Dir > 0 ? R.Length() - S : S;
				int K = -1;
				if (X > Left)
				{
					if (N.IsConnectorRoad(RoadId)) K = N.ConnectorOfRoad(RoadId); // on a path: its own connector
					else K = Hop == 0 ? V.Connector : -1;                             // the connector the brain picked at the end of its road
				}
				if (X <= Left || K < 0 || K >= N.ConnectorCount())
				{
					const double At = S + Dir * X, In = Clamp(At, 0.0, R.Length());
					OutP = SmoothPos(R, At, D);
					OutDir = R.Tangent(In) * static_cast<double>(Dir);
					OutCurv = R.Curv(In) * static_cast<double>(Dir);
					return;
				}
				X -= Left;
				// the hand-overs exactly as TrafficWorld makes them (D81): on along this road's straight extension until the next road or path
				// begins (the graph's paths do not always start where a lane ends), then its position projected onto it with its true sideways
				// offset (at most 2.5 m); a gap of 6 m or more bridged the old way. The look-ahead crossing by another rule than the brain's made
				// the drawn line jump when the brain itself crossed (28 Oct, the editor's smooth-motion test, a hill bus at a 0.3 m joint path)
				const NetConnector& C = N.Connector(K);
				const double End = Dir > 0 ? R.Length() : 0.0;
				const bool bToPath = !N.IsConnectorRoad(RoadId);
				const int ToDir = bToPath ? 1 : (C.ToEnd == 0 ? 1 : -1);
				const Road& Next = N.RoadOf(bToPath ? C.PathRoadId : C.ToRoad);
				const double NextLen = Next.Length(), EntryS = ToDir > 0 ? 0.0 : NextLen;
				const Vec2 Entry = Next.Point(EntryS).XY(), In = Next.Tangent(EntryS) * static_cast<double>(ToDir);
				double Reach = -1.0; // metres past the end where the brain hands over (it checks every 0.05 s; to 0.1 m here)
				for (double O = 0.0; O < 6.0; O += 0.1)
					if ((R.PosExtended(End + Dir * O, D) - Entry).Dot(In) >= -0.05) { Reach = O; break; }
				if (Reach < 0.0) Reach = 6.0;
				if (X < Reach)
				{
					OutP = R.PosExtended(End + Dir * X, D);
					OutDir = R.Tangent(End) * static_cast<double>(Dir);
					OutCurv = 0.0;
					return;
				}
				const Vec2 Prev = R.PosExtended(End + Dir * Reach, D);
				double Sn = NoValue, Dn = NoValue;
				const bool bProject = Reach < 6.0;
				if (bProject) Next.Project(Prev, Sn, Dn);
				const bool bProjected = bProject && IsFinite(Sn) && IsFinite(Dn);
				if (bToPath)
				{
					const double Centre = N.LaneCoreD(RoadId, Dir, C.FromLane, End);
					S = bProjected ? Clamp(Sn, 0.0, C.Length) : Clamp(Reach, 0.0, C.Length);
					D = Clamp(bProjected ? Dn : Dir * (D - Centre), -2.5, 2.5);
					RoadId = C.PathRoadId; Dir = 1;
				}
				else
				{
					const double S2 = bProjected ? Clamp(Sn, 0.0, NextLen) : Clamp(ToDir > 0 ? Reach : NextLen - Reach, 0.0, NextLen);
					const double Centre = N.LaneCoreD(C.ToRoad, ToDir, C.ToLane, S2);
					D = Centre + Clamp(bProjected ? Dn - Centre : ToDir * D, -2.5, 2.5);
					RoadId = C.ToRoad; S = S2; Dir = ToDir;
				}
				X -= Reach;
			}
			const Road& R = N.RoadOf(RoadId);
			OutP = R.PosExtended(S + Dir * X, D);
			OutDir = R.Tangent(S) * static_cast<double>(Dir);
			OutCurv = 0.0;
		}
	}

	BrainSample SampleOf(const TrafficWorld& W, const WorldVehicle& V, double FrontAxleAhead, double Wheelbase)
	{
		const Driver& B = V.Brain;
		BrainSample S = SampleOf(W.Net().RoadOf(B.RoadId), B, W.Now());
		const double Front = IsFinite(FrontAxleAhead) && FrontAxleAhead > 0.0 && FrontAxleAhead < 30.0 ? FrontAxleAhead : 0.6 * B.HalfLen();
		const double L = IsFinite(Wheelbase) && Wheelbase > 0.3 && Wheelbase < 30.0 ? Wheelbase : 1.2 * B.HalfLen();
		const double Half = SmoothingFor(B.V, L) * 0.5;
		Vec2 Sum, SumDir, P, Dir;
		double Curv = 0.0;
		for (const double T : Taps)
		{
			AlongRoute(W, V, Front + Half * T, P, Dir, Curv);
			Sum = Sum + P;
			SumDir = SumDir + Dir;
		}
		AlongRoute(W, V, Front, P, Dir, S.Curvature);
		// the road's height and grade at the drawn model's own front axle (its trace check is made there); past the road's end the road's last
		const Road& R = W.Net().RoadOf(B.RoadId);
		const double AtS = B.S + B.Dir * Front;
		S.FrontTarget = Vec3(Sum.X / 5.0, Sum.Y / 5.0, R.Pos(Clamp(AtS, 0.0, R.Length()), B.D).Z);
		S.Grade = GradeAt(R, AtS, B.D, B.Dir);
		S.Tangent = SumDir.LengthSq() > 1e-9 ? SumDir.Normalized() : Dir; // the smoothed line's own direction (the target moves along it)
		return S;
	}

	void LinkSamples(const BrainSample& Previous, BrainSample& Next)
	{
		// from the brain's own sideways place (on the same road and way): the chord between two samples on a bend points half the turn off
		// the line, which read as a sideways move made a car on a bend wobble
		const double Dt = Next.Time - Previous.Time;
		const double Raw = Previous.bValid && Dt > 1e-6 && Next.Road == Previous.Road && Next.Dir == Previous.Dir ? (Next.LeftD - Previous.LeftD) / Dt : 0.0;
		// half the new rate, half the last: the brain's line moves sideways in millimetre steps, the curve should not show each one
		Next.LateralRate = IsFinite(Raw) ? 0.5 * Raw + 0.5 * (Previous.bValid ? Previous.LateralRate : Raw) : 0.0;
	}

	BrainSample OneStepBefore(const BrainSample& First, double Dt)
	{
		BrainSample S = First;
		const Vec2 T = First.Tangent.Normalized();
		const Vec2 Back = (T * First.Speed + T.Right() * -First.LateralRate) * (IsFinite(Dt) ? Dt : 0.0);
		S.FrontTarget = Vec3(First.FrontTarget.X - Back.X, First.FrontTarget.Y - Back.Y, First.FrontTarget.Z);
		S.Time = First.Time - Dt;
		return S;
	}

	BrainSample Interpolate(const BrainSample& A, const BrainSample& B, double T)
	{
		const double Span = B.Time - A.Time;
		if (!A.bValid || !(Span > 1e-6) || !(T < B.Time)) return B;
		if (T <= A.Time) return A;
		const Vec2 P0 = A.FrontTarget.XY(), P1 = B.FrontTarget.XY();
		if ((P1 - P0).Length() > 5.0) return B; // a respawn: not blended
		// cubic Hermite with the speeds as tangents: the target moves smoothly through the samples, at their speed (no 20 Hz steps)
		const double U = (T - A.Time) / Span, U2 = U * U, U3 = U2 * U;
		const double H00 = 2.0 * U3 - 3.0 * U2 + 1.0, H10 = U3 - 2.0 * U2 + U, H01 = -2.0 * U3 + 3.0 * U2, H11 = U3 - U2;
		// each end's direction: along the line, and sideways at its own rate (the same in the span before and after it); its length the
		// span's own chord, so the target moves at an even pace through the span (the brain's s runs at the lane's own pace on a bend: speed x
		// tick is not the distance, and a mismatch made the target surge and slow within every tick)
		const double Chord = (P1 - P0).Length();
		const auto Way = [](const BrainSample& X) { const Vec2 T = X.Tangent.Normalized(), V = T * X.Speed + T.Right() * -X.LateralRate; return V.LengthSq() > 1e-8 ? V.Normalized() : T; };
		const Vec2 M0 = Way(A) * Chord, M1 = Way(B) * Chord;
		BrainSample S = U < 0.5 ? A : B;
		const Vec2 P = P0 * H00 + M0 * H10 + P1 * H01 + M1 * H11;
		S.FrontTarget = Vec3(P.X, P.Y, Lerp(A.FrontTarget.Z, B.FrontTarget.Z, U));
		S.Grade = Lerp(A.Grade, B.Grade, U);
		S.Tangent = (A.Tangent * (1.0 - U) + B.Tangent * U).Normalized();
		S.Curvature = Lerp(A.Curvature, B.Curvature, U);
		S.Speed = Lerp(A.Speed, B.Speed, U);
		S.Accel = Lerp(A.Accel, B.Accel, U);
		S.Time = T;
		return S;
	}

	double DrawTime(double Drawn, double Now, double Step, double Dt)
	{
		return Clamp(Drawn < 0.0 ? Now - Step : Drawn + Dt, Now - Step, Now);
	}

	ShownPose MotionStep(const BrainSample& S, double Wheelbase, const MotionClass& C, unsigned Seed, double Dt, MotionState& St)
	{
		ShownPose P;
		const double L = Wheelbase > 0.3 && IsFinite(Wheelbase) ? Wheelbase : 2.5;
		const double H = IsFinite(Dt) ? Clamp(Dt, 0.0, 0.1) : 0.0;
		const Vec2 Target = S.FrontTarget.XY();
		const bool bSane = S.bValid && IsFinite(Target.X) && IsFinite(Target.Y) && std::fabs(Target.X) < 1.0e8 && std::fabs(Target.Y) < 1.0e8 &&
			IsFinite(S.Speed) && std::fabs(S.Speed) < 200.0 && IsFinite(S.Tangent.X) && IsFinite(S.Tangent.Y);
		const auto Shown = [&](double V)
		{
			P.FrontAxle = St.Front;
			P.RearAxle = St.Rear;
			P.Centre = Vec3((St.Front.X + St.Rear.X) * 0.5, (St.Front.Y + St.Rear.Y) * 0.5, St.Z);
			P.Forward = Dir(St.Yaw);
			P.Yaw = St.Yaw;
			P.Steer = St.Steer;
			P.Pitch = St.Pitch;
			P.Roll = St.Roll;
			P.Lean = St.Lean;
			P.Speed = V;
			return P;
		};
		if (!bSane) return Shown(0.0); // nothing usable this frame: show what was shown

		// a new vehicle, or one put somewhere else (a spawn, a respawn: 12 m away): it starts on the brain's line, at rest on its springs
		if (!St.bInit || (Target - St.Front).Length() > 12.0)
		{
			const Vec2 T = S.Tangent.Normalized(); // the way the vehicle faces (reversing too)
			St = MotionState();
			St.bInit = true;
			St.Yaw = std::atan2(T.Y, T.X);
			St.Front = Target;
			St.Rear = Target - T * L;
			St.Z = S.FrontTarget.Z;
			St.Phase = static_cast<double>(Seed % 9973u) * 0.618;
		}

		// ---- where the front axle goes: the brain's line, plus, only while cruising, the driver's own slow wander (SDLP 0.2-0.3 m) and
		// the way a driver on the left-hand side takes a bend (a left-hand one a little on the inside, a right-hand one a little wide:
		// both to the left, never into the oncoming half). The offsets move at a quarter of a metre a second at most
		const Vec2 PathDir = S.Tangent.Normalized(), Left = PathDir.Right() * -1.0;
		St.Phase += H;
		const bool bCruise = S.bCruising && std::fabs(S.Speed) > 3.0;
		const double Wander = C.Wander * (0.6 * std::sin(2.0 * Pi * St.Phase / 17.0 + Seed * 0.37) + 0.4 * std::sin(2.0 * Pi * St.Phase / 7.3 + Seed * 1.13));
		const double Bend = S.Curvature < 0.0 ? Min(2.5 * -S.Curvature, 0.25) : Min(2.0 * S.Curvature, 0.2);
		St.Offset = MoveTowards(St.Offset, bCruise ? Wander + Bend : 0.0, 0.25 * H);
		// standing, a vehicle cannot move sideways: what the brain's line does then is held, and made up only once it moves again (at
		// half its speed, a third of a metre a second at most)
		const Vec2 Line = Target + Left * St.Offset;
		if (std::fabs(S.Speed) < 0.05) St.Hold = St.Front - Line;
		else St.Hold = St.Hold.Length() > 1e-6 ? St.Hold.Normalized() * Max(0.0, St.Hold.Length() - Min(0.5 * std::fabs(S.Speed), 0.33) * H) : Vec2();
		if (St.Hold.Length() > 3.0) St.Hold = Vec2(); // a respawn-sized gap is no creep: never held
		// the front axle goes the way the brain drives (along the line at its speed, sideways at its own rate), give or take 0.6 m/s (a centimetre a frame): a
		// jump of the line beyond that (the brain picked its route late, re-planned) is no motion. It is kept and made up at half a metre a second
		St.Fix = St.Fix.Length() > 1e-6 ? St.Fix.Normalized() * Max(0.0, St.Fix.Length() - 0.5 * H) : Vec2();
		Vec2 NewFront = Line + St.Hold + St.Fix;
		const Vec2 Step = NewFront - St.Front;
		const Vec2 Expected = (PathDir * S.Speed + Left * S.LateralRate) * H;
		const Vec2 Dev = Step - Expected;
		const double Lim = 0.6 * H;
		if (Dev.Length() > Lim)
		{
			const Vec2 Excess = Dev - Dev.Normalized() * Lim;
			St.Fix = St.Fix - Excess;
			NewFront = NewFront - Excess;
		}
		if (St.Fix.Length() > 3.0) St.Fix = St.Fix.Normalized() * 3.0; // never more than a few metres behind the brain

		// ---- the rear axle after it without sliding sideways: it moves only along the body (u metres) and keeps the wheelbase, so
		// |front' - (rear + u h)| = L: u = L + dF.h - sqrt(L^2 - (dF.n)^2). The same for driving forwards or backwards
		const Vec2 Hd = (St.Front - St.Rear).Normalized(), Nd = Hd.Right();
		const Vec2 DF = NewFront - St.Front;
		const double A = DF.Dot(Hd), B = DF.Dot(Nd);
		const double U = std::fabs(B) < L ? L + A - std::sqrt(L * L - B * B) : A;
		St.Rear = St.Rear + Hd * U;
		St.Front = NewFront;
		St.Rear = St.Front - (St.Front - St.Rear).Normalized() * L; // rounding never stretches the wheelbase
		const double YawWas = St.Yaw;
		const Vec2 Body = St.Front - St.Rear;
		St.Yaw = std::atan2(Body.Y, Body.X);
		St.YawRate = H > 0.0 ? Wrap(St.Yaw - YawWas) / H : 0.0;
		St.Z = S.FrontTarget.Z;

		// ---- the steer: the angle between where the front axle went and where the body points (backwards: where it came from); standing,
		// the wheels stay where they were. Never shown past the lock
		const double Moved = DF.Length();
		const double V = H > 0.0 ? (A >= 0.0 ? 1.0 : -1.0) * Moved / H : 0.0;
		if (H > 0.0 && Moved > 0.3 * H)
		{
			// the shown wheel follows the geometry over 0.4 m of travel (one frame's direction is a millimetre or two of noise; the body is
			// not filtered)
			const Vec2 Way = A >= 0.0 ? DF : DF * -1.0;
			const double Geo = Wrap(std::atan2(Way.Y, Way.X) - St.Yaw);
			St.Steer += (Geo - St.Steer) * (1.0 - std::exp(-Moved / 0.4));
		}
		const double Lock = C.MaxSteerDeg * Deg;
		St.Steer = Clamp(St.Steer, -Lock, Lock);

		// ---- the body on its springs: dive and squat from the brain's acceleration, roll out of the bend; a bike leans into it
		const double Lat = std::fabs(S.Speed) * St.YawRate * (S.Speed < 0.0 ? -1.0 : 1.0); // + = towards the heading-growing side (the right)
		Spring(St.Pitch, St.PitchVel, C.PitchDegPerG * Deg * Clamp(S.Accel, -8.0, 4.0) / MoGravity, C.Hz, C.Damping, H);
		if (C.bLean)
		{
			St.Roll = St.RollVel = 0.0;
			St.Lean = MoveTowards(St.Lean, std::atan(Clamp(Lat, -8.0, 8.0) / MoGravity), 1.2 * H); // a rider tips in over a fraction of a second
		}
		else
		{
			Spring(St.Roll, St.RollVel, -C.RollDegPerG * Deg * Clamp(Lat, -8.0, 8.0) / MoGravity, C.Hz, C.Damping, H);
		}
		return Shown(std::fabs(S.Speed) < 0.01 ? 0.0 : V);
	}
}
