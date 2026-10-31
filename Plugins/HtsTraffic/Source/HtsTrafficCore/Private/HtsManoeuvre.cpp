#include "HtsManoeuvre.h"

#include <cstdio>

namespace Hts
{
	namespace
	{
		bool ManFinite(const Vec2& V) { return std::isfinite(V.X) && std::isfinite(V.Y); }
		/** Body middle ahead of the rear axle. */
		double ManBodyMidX(const VehicleEnvelope& E) { return (E.Wheelbase + E.FrontOverhang - E.RearOverhang) * 0.5; }

		double ManPointSegment(const Vec2& P, const Vec2& A, const Vec2& B)
		{
			const Vec2 Ab = B - A;
			const double T = Clamp01((P - A).Dot(Ab) / Max(Ab.LengthSq(), 1e-12));
			return (A + Ab * T - P).Length();
		}

		void ManCorners(const Obb& B, Vec2 Out[4])
		{
			const Vec2 Rt = B.Ax.Right();
			Out[0] = B.C + B.Ax * B.HalfL + Rt * B.HalfW;
			Out[1] = B.C + B.Ax * B.HalfL - Rt * B.HalfW;
			Out[2] = B.C - B.Ax * B.HalfL - Rt * B.HalfW;
			Out[3] = B.C - B.Ax * B.HalfL + Rt * B.HalfW;
		}

		std::string ManFmt(const char* F, double A, double B = 0.0)
		{
			char Buf[200];
			std::snprintf(Buf, sizeof(Buf), F, A, B);
			return Buf;
		}
	}

	Obb BodyBox(const VehicleEnvelope& E, const Pose& Rear, bool bMirrors)
	{
		Obb B;
		B.Ax = Rear.Fwd();
		B.HalfL = E.Length() * 0.5;
		B.HalfW = (bMirrors ? E.MirrorWidth : E.Width) * 0.5;
		B.C = Rear.P + B.Ax * ManBodyMidX(E);
		return B;
	}

	Vec2 FrontAxle(const VehicleEnvelope& E, const Pose& Rear) { return Rear.P + Rear.Fwd() * E.Wheelbase; }

	void Outline(const Obb& B, double Spacing, std::vector<Vec2>& Out)
	{
		Vec2 C[4];
		ManCorners(B, C);
		const double Sp = Spacing > 0.01 ? Spacing : 0.01;
		for (int I = 0; I < 4; ++I)
		{
			const Vec2 A = C[I], Bb = C[(I + 1) % 4];
			const double L = (Bb - A).Length();
			const int N = Max(1.0, std::ceil(L / Sp)) < 1.0e6 ? static_cast<int>(Max(1.0, std::ceil(L / Sp))) : 1;
			for (int K = 0; K < N; ++K) Out.push_back(A + (Bb - A) * (static_cast<double>(K) / N));
		}
	}

	bool Overlap(const Obb& A, const Obb& B)
	{
		const Vec2 Axes[4] = { A.Ax, A.Ax.Right(), B.Ax, B.Ax.Right() };
		const Vec2 D = B.C - A.C;
		for (const Vec2& N : Axes)
		{
			const double Ra = A.HalfL * std::fabs(A.Ax.Dot(N)) + A.HalfW * std::fabs(A.Ax.Right().Dot(N));
			const double Rb = B.HalfL * std::fabs(B.Ax.Dot(N)) + B.HalfW * std::fabs(B.Ax.Right().Dot(N));
			if (std::fabs(D.Dot(N)) > Ra + Rb) return false;
		}
		return true;
	}

	double Distance(const Obb& A, const Obb& B)
	{
		if (Overlap(A, B)) return 0.0;
		Vec2 Ca[4], Cb[4];
		ManCorners(A, Ca);
		ManCorners(B, Cb);
		double Best = Unlimited;
		for (int I = 0; I < 4; ++I)
			for (int J = 0; J < 4; ++J)
			{
				Best = Min(Best, ManPointSegment(Ca[I], Cb[J], Cb[(J + 1) % 4]));
				Best = Min(Best, ManPointSegment(Cb[I], Ca[J], Ca[(J + 1) % 4]));
			}
		return Best;
	}

	// ---- corridor ---------------------------------------------------------------------------------------------------------------------

	bool Corridor::Blocked(double S, int Side) const
	{
		for (const Block& B : Blocks)
			if (B.Side == Side && S >= B.S0 && S <= B.S1) return true;
		return false;
	}

	namespace
	{
		double ManBlockedLimit(const Corridor& C, double S, int Side, double Limit)
		{
			for (const Corridor::Block& B : C.Blocks)
				if (B.Side == Side && S >= B.S0 && S <= B.S1) Limit = Min(Limit, C.R->HalfWidth(S) - B.Depth);
			return Limit;
		}
	}

	double Corridor::LeftLimit(double S) const { return ManBlockedLimit(*this, S, -1, R->HalfWidth(S) + R->BayLeftAt(S)); }
	double Corridor::RightLimit(double S) const { return ManBlockedLimit(*this, S, 1, R->HalfWidth(S) + R->BayRightAt(S)); }
	double Corridor::LaneLimit(double S, int Side) const { return ManBlockedLimit(*this, S, Side, R->HalfWidth(S)); }

	double Corridor::ClampLine(double S0, double S1, double D, double LeftExt, double RightExt, double Margin) const
	{
		double L = Unlimited, Rt = Unlimited;
		const double Lo = Min(S0, S1), Hi = Max(S0, S1);
		for (double X = Lo; X <= Hi + 1e-9; X += 1.0)
		{
			L = Min(L, LeftLimit(X));
			Rt = Min(Rt, RightLimit(X));
		}
		const double Lo2 = -(L - LeftExt - Margin), Hi2 = Rt - RightExt - Margin;
		if (Lo2 > Hi2) return 0.5 * (Lo2 + Hi2); // too narrow for the margin: the middle
		return Clamp(D, Lo2, Hi2);
	}

	bool Corridor::IsStructure(double S) const
	{
		if (Structure.empty()) return false;
		const size_t I = static_cast<size_t>(R->Index(S));
		return I < Structure.size() && Structure[I] != 0;
	}

	bool Corridor::IsNoStop(double S) const
	{
		if (IsStructure(S)) return true;
		if (!NoStop.empty())
		{
			const size_t I = static_cast<size_t>(R->Index(S));
			return I < NoStop.size() && NoStop[I] != 0;
		}
		return (R->FlagsAt(S) & (RoadFlag::Hairpin | RoadFlag::Junction)) != 0;
	}

	bool Corridor::Project(const Vec2& P, double SHint, double Window, double& OutS, double& OutD) const
	{
		if (!Valid() || !ManFinite(P)) return false;
		const double Step = R->Spacing();
		const int N = R->Count();
		const double H = std::isfinite(SHint) ? SHint : 0.0;
		const double W = std::isfinite(Window) && Window > 0.0 ? Window : 20.0;
		const int Lo = ClampInt(static_cast<int>(std::floor((H - W) / Step)), 0, N - 2);
		const int Hi = ClampInt(static_cast<int>(std::ceil((H + W) / Step)), Lo, N - 2);
		double Best = Unlimited;
		for (int I = Lo; I <= Hi; ++I)
		{
			const Vec2 A = R->Point(I * Step).XY(), B = R->Point((I + 1) * Step).XY();
			const Vec2 Ab = B - A;
			const double Len2 = Max(Ab.LengthSq(), 1e-12);
			const double Traw = (P - A).Dot(Ab) / Len2;
			const double T = Clamp01(Traw);
			const Vec2 Q = A + Ab * T;
			const double Dist = (P - Q).Length();
			if (Dist < Best)
			{
				Best = Dist;
				// beyond either end of the road the along distance carries on (so a point past the end is outside, not "at the end")
				const double Ext = (I == 0 && Traw < 0.0) || (I == N - 2 && Traw > 1.0) ? Traw : T;
				OutS = (I + Ext) * Step;
				OutD = (P - Q).Dot(Ab.Normalized().Right());
			}
		}
		return Best < Unlimited;
	}

	double Corridor::Inside(const Vec2& P, double SHint, double& OutS, int* OutSide, double Window) const
	{
		double D = 0.0;
		if (!Project(P, SHint, Window, OutS, D))
		{
			if (OutSide != nullptr) *OutSide = 0;
			return -Unlimited;
		}
		const double Len = R->Length();
		if (OutS < 0.0 || OutS > Len)
		{
			if (OutSide != nullptr) *OutSide = 0;
			return -(OutS < 0.0 ? -OutS : OutS - Len);
		}
		const double L = LeftLimit(OutS) + D, Rt = RightLimit(OutS) - D;
		if (OutSide != nullptr) *OutSide = L < Rt ? -1 : 1;
		return Min(L, Rt);
	}

	double Corridor::Radius(double S) const
	{
		const double K = R->AbsCurvature(S);
		return K < 1e-6 ? Unlimited : 1.0 / K;
	}

	double Corridor::Sight(double S, int Dir, double EyeHeight, double MaxDist) const
	{
		if (!Valid() || !std::isfinite(S)) return 0.0;
		const double Lim = std::isfinite(MaxDist) && MaxDist > 0.0 ? MaxDist : 300.0;
		if (!LineOfSight) return Min(R->Sight(S, Dir), Lim);
		const Vec3 Eye = R->Pos(S, 0.0) + Vec3(0.0, 0.0, EyeHeight);
		const int D = Dir >= 0 ? 1 : -1;
		for (double X = 1.0; X <= Lim; X += 1.0)
		{
			const double T = S + D * X;
			if (T < 0.0 || T > R->Length()) return X;
			if (!LineOfSight(Eye, R->Pos(T, 0.0) + Vec3(0.0, 0.0, 1.0))) return X;
		}
		return Lim;
	}

	bool Corridor::CanSee(double Sa, double Da, double EyeA, double Sb, double Db, double Hb) const
	{
		if (!Valid() || !std::isfinite(Sa) || !std::isfinite(Sb)) return false;
		if (std::fabs(Sb - Sa) > 300.0) return false;
		if (!LineOfSight) return std::fabs(Sb - Sa) <= R->Sight(Sa, Sb >= Sa ? 1 : -1);
		return LineOfSight(R->Pos(Sa, Da) + Vec3(0.0, 0.0, EyeA), R->Pos(Sb, Db) + Vec3(0.0, 0.0, Hb));
	}

	// ---- body -------------------------------------------------------------------------------------------------------------------------

	void KinematicBody::Step(double Dt, double VWanted, double SteerWanted, double Grade, double Mu)
	{
		if (Env == nullptr || !(Dt > 0.0) || !std::isfinite(Dt)) return;
		const VehicleEnvelope& E = *Env;
		const double Lock = MaxSteer();
		const double Want = std::isfinite(SteerWanted) ? Clamp(SteerWanted, -Lock, Lock) : Steer;
		Steer = MoveTowards(Steer, Want, DegToRad(E.SteerRateDegS) * Dt);
		const double Vw = std::isfinite(VWanted) ? VWanted : 0.0;
		const double G = std::isfinite(Grade) ? Grade : 0.0;
		const double M = std::isfinite(Mu) && Mu > 0.0 ? Mu : 0.0;
		const double Sm = V != 0.0 ? Sign(V) : (Vw != 0.0 ? Sign(Vw) : 1.0); // sign of the motion
		const double Gm = G * Sm;                                            // rise along the motion
		const double Th = std::atan(Gm);
		const double Speed = std::fabs(V);
		const bool bSpeedUp = Vw * Sm > Speed + 1e-9; // wants more speed in the direction it already moves (or starts)
		double NewSpeed;
		if (bSpeedUp)
		{
			const double Power = E.PowerKW * 1000.0 * E.DriveEfficiency / (E.MassKg() * Max(Speed, 1.0));
			const double Traction = M * Gravity * std::cos(Th) * E.DrivenShare();
			const double Resist = Gravity * (std::sin(Th) + E.RollingResistance * std::cos(Th));
			const double A = Min(Power, Traction) - Resist;
			NewSpeed = A > 0.0 ? Min(Speed + A * Dt, Vw * Sm) : Max(0.0, Speed + A * Dt);
		}
		else
		{
			const double Target = Vw * Sm > 0.0 ? Vw * Sm : 0.0; // a wish in the other direction: stop first
			const double A = BrakingDecel(E, Gm, M);
			if (A > 0.0) NewSpeed = Max(Target, Speed - A * Dt);
			else NewSpeed = Speed - A * Dt; // the slope beats the tyres: it slides on
		}
		const double NewV = NewSpeed * Sm;
		const double Vm = 0.5 * (V + NewV);
		const double H0 = Rear.Heading;
		Rear.Heading += Vm * std::tan(Steer) / E.Wheelbase * Dt;
		Rear.P = Rear.P + DirOfHeading(0.5 * (H0 + Rear.Heading)) * (Vm * Dt);
		Odometer += std::fabs(Vm) * Dt;
		V = NewV;
	}

	double SteerForward(const Corridor& C, const KinematicBody& B, int Dir, double TargetD, double SHint)
	{
		if (B.Env == nullptr || !C.Valid()) return 0.0;
		const VehicleEnvelope& E = *B.Env;
		double Sf = 0.0, Df = 0.0;
		if (!C.Project(B.FrontAxlePos(), SHint + Dir * (E.Wheelbase - ManBodyMidX(E)), 15.0, Sf, Df)) return B.Steer;
		double Own = 0.0, Other = 0.0;
		SweptExtents(C, E, Sf, Dir, Own, Other);
		// and the band its own steering sweeps right now (a sideways move into a bay or round a block off-tracks too)
		if (std::fabs(B.Steer) > DegToRad(1.0))
		{
			const SweptBand Sb = SweptOnArc(E, E.Wheelbase / std::sin(std::fabs(B.Steer)));
			if (Sb.bFeasible)
			{
				const bool bLeftTurn = B.Steer < 0.0;
				Own = Max(Own, bLeftTurn ? Sb.Inner : Sb.Outer);
				Other = Max(Other, bLeftTurn ? Sb.Outer : Sb.Inner);
			}
		}
		TargetD = C.ClampLine(Sf - Dir * (E.Wheelbase + E.RearOverhang), Sf + Dir * (E.FrontOverhang + 3.0 + 2.5 * std::fabs(B.V)), TargetD, Dir > 0 ? Own : Other, Dir > 0 ? Other : Own, ControlEdgeMargin);
		const double HPath = HeadingOf(C.R->Tangent(Sf)) + (Dir < 0 ? Pi : 0.0);
		const double He = AngleDelta(HPath, B.Rear.Heading);
		// the cross-track demand is bounded: a line metres away (pulling out of a bay) is approached gradually, never by a full-lock swerve at speed
		// (and gently at walking pace too: a sharp lock pulling out swings a long rear overhang out over the edge)
		const double ERight = Clamp((TargetD - Df) * Dir, -1.0, 1.0);
		return He + std::atan2(1.5 * ERight, std::fabs(B.V) + 2.0);
	}

	double SteerReverse(const Corridor& C, const KinematicBody& B, int Dir, double TargetD, double SHint)
	{
		if (B.Env == nullptr || !C.Valid()) return 0.0;
		const VehicleEnvelope& E = *B.Env;
		double Sr = 0.0, Dr = 0.0;
		if (!C.Project(B.Rear.P, SHint - Dir * ManBodyMidX(E), 15.0, Sr, Dr)) return B.Steer;
		const double Ld = Max(3.0, 0.9 * E.Wheelbase);
		const double Sg = Sr - Dir * Ld;
		TargetD = C.ClampLine(Sg - Dir * E.RearOverhang, Sg + Dir * (E.Wheelbase + E.FrontOverhang), TargetD, E.Width * 0.5, ControlEdgeMargin);
		const Vec2 G = C.R->PosExtended(Sg, TargetD);
		const Vec2 Rel = G - B.Rear.P;
		const double X = Rel.Dot(B.Rear.Fwd()), Y = Rel.Dot(B.Rear.Fwd().Right());
		const double K = 2.0 * Y / Max(X * X + Y * Y, 1e-6);
		return std::atan(E.Wheelbase * K);
	}

	void SweptExtents(const Corridor& C, const VehicleEnvelope& E, double S, int Dir, double& OutOwn, double& OutOther)
	{
		const double Hw = E.Width * 0.5;
		OutOwn = Hw;
		OutOther = Hw;
		if (!C.Valid()) return;
		const double R = C.Radius(S);
		if (R >= Unlimited) return;
		const SweptBand B = SweptOnArc(E, Max(E.MinTurnRadius() * 1.0001, R - C.Width(S) * 0.25));
		if (!B.bFeasible)
		{
			OutOwn = OutOther = Hw + 5.0;
			return;
		}
		const bool bLeftTurn = C.R->Curvature(S, Dir) < 0.0;
		OutOwn = bLeftTurn ? B.Inner : B.Outer;
		OutOther = bLeftTurn ? B.Outer : B.Inner;
	}

	Pose PoseOnRoad(const Corridor& C, const VehicleEnvelope& E, double S, double D, int Dir)
	{
		Pose P;
		if (!C.Valid()) return P;
		const int Dr = Dir >= 0 ? 1 : -1;
		const double Sr = S - Dr * ManBodyMidX(E);
		P.P = C.R->PosExtended(Sr, D);
		const Vec2 F = C.R->PosExtended(Sr + Dr * E.Wheelbase, D);
		P.Heading = HeadingOf(F - P.P);
		return P;
	}

	double BodyS(const Corridor& C, const VehicleEnvelope& E, const Pose& Rear, double SHint)
	{
		double S = SHint, D = 0.0;
		if (!C.Project(Rear.P + Rear.Fwd() * ManBodyMidX(E), SHint, 30.0, S, D)) return SHint;
		return S;
	}

	double BodyEdgeMargin(const Corridor& C, const VehicleEnvelope& E, const Pose& Rear, double SHint, double EdgeMargin, double DropMargin, double* OutWhere, int* OutSide)
	{
		std::vector<Vec2> Pts;
		Pts.reserve(64);
		Outline(BodyBox(E, Rear, false), 0.5, Pts);
		double Worst = Unlimited;
		for (const Vec2& Q : Pts)
		{
			double S = 0.0;
			int Side = 0;
			const double Raw = C.Inside(Q, SHint, S, &Side, E.Length() * 0.5 + 4.0);
			const bool bDrop = Side < 0 ? C.R->DropLeftAtIndex(C.R->Index(S)) : Side > 0 ? C.R->DropRightAtIndex(C.R->Index(S)) : true;
			const double M = Raw - (bDrop ? DropMargin : EdgeMargin);
			if (M < Worst)
			{
				Worst = M;
				if (OutWhere != nullptr) *OutWhere = S;
				if (OutSide != nullptr) *OutSide = Side;
			}
		}
		return Worst;
	}

	// ---- reverse planner --------------------------------------------------------------------------------------------------------------

	namespace
	{
		ReverseResult ManReverseAlong(const Corridor& C, const ReverseRequest& Q, double Line)
		{
			ReverseResult Out;
			const VehicleEnvelope& E = Q.Env;
			KinematicBody B;
			B.Env = &E;
			B.Rear = Q.Start;
			double S = BodyS(C, E, B.Rear, Q.TargetS + Q.Dir * 10.0);
			{
				double S0 = 0.0, D0 = 0.0;
				if (C.Project(B.Rear.P + B.Rear.Fwd() * ManBodyMidX(E), C.R->Length() * 0.5, C.R->Length(), S0, D0)) S = S0;
			}
			const double MaxSteps = (Q.MaxDistance / Q.Speed / Q.Dt) * 3.0 + 2000.0;
			double NextCheck = 0.0, NextSample = 0.0;
			double StartM = NoValue; // bStartOverhang: the margin where it stood
			std::vector<double> StartGaps; // and the gap to each obstacle there
			for (int I = 0; I < MaxSteps; ++I)
			{
				const bool bArrived = (S - Q.TargetS) * Q.Dir <= 0.05;
				if (B.Odometer >= NextCheck || bArrived)
				{
					NextCheck = B.Odometer + 0.2;
					double Where = S;
					int Side = 0;
					const double M = BodyEdgeMargin(C, E, B.Rear, S, Q.EdgeMargin, Q.DropMargin, &Where, &Side);
					Out.MinEdgeMargin = Min(Out.MinEdgeMargin, M);
					if (IsNaN(StartM)) StartM = M;
					// retracing its own way for the first body length, an overhanging start may not get worse than it was (by 5 cm), then the margins rule
					const double Floor = Q.bStartOverhang && B.Odometer < E.Length() ? Min(0.0, StartM - 0.05) : 0.0;
					if (M < Floor)
					{
						Out.Reason = std::string("envelope leaves the road edge on the ") + (Side < 0 ? "left" : Side > 0 ? "right" : "end") + ManFmt(" at s %.1f (margin %.2f m)", Where, M);
						Out.FailS = Where;
						return Out;
					}
					const Obb Me = BodyBox(E, B.Rear, true);
					if (StartGaps.empty()) for (const Obb& O : Q.Obstacles) StartGaps.push_back(Distance(Me, O));
					for (const Obb& O : Q.Obstacles)
					{
						const double Gap = Distance(Me, O);
						Out.MinObstacleGap = Min(Out.MinObstacleGap, Gap);
						// bStartOverhang: one already closer than the gap may not come closer than it was (it backs away from it) for the first body length
						const double GapFloor = Q.bStartOverhang && B.Odometer < E.Length() ? Min(Q.ObstacleGap, StartGaps[static_cast<size_t>(&O - Q.Obstacles.data())] - 0.02) : Q.ObstacleGap;
						if (Gap < GapFloor)
						{
							Out.Reason = ManFmt("rear obstruction: vehicle %.0f within %.2f m", static_cast<double>(O.Owner), Gap);
							Out.FailS = S;
							return Out;
						}
					}
				}
				if (B.Odometer >= NextSample)
				{
					NextSample = B.Odometer + 0.5;
					Out.Path.push_back(B.Rear);
				}
				if (bArrived)
				{
					Out.bFeasible = true;
					Out.Reason = "ok";
					Out.Distance = B.Odometer;
					Out.Line = Line;
					Out.End = B.Rear;
					Out.Path.push_back(B.Rear);
					return Out;
				}
				if (B.Odometer > Q.MaxDistance)
				{
					Out.Reason = ManFmt("beyond the reversing limit of %.0f m (game policy, Reg 18)", Q.MaxDistance);
					Out.FailS = S;
					return Out;
				}
				const double Steer = SteerReverse(C, B, Q.Dir, Line, S);
				B.Step(Q.Dt, -Q.Speed, Steer, C.R->Grade(S, Q.Dir), C.Mu);
				S = BodyS(C, E, B.Rear, S);
			}
			Out.Reason = "no progress while reversing (cannot climb or blocked)";
			Out.FailS = S;
			return Out;
		}
	}

	ReverseResult PlanReverse(const Corridor& C, const ReverseRequest& Q)
	{
		ReverseResult Bad;
		if (!C.Valid()) { Bad.Reason = "invalid request: no road"; return Bad; }
		if (!Q.Env.IsValid()) { Bad.Reason = "invalid request: vehicle envelope"; return Bad; }
		if (!ManFinite(Q.Start.P) || !std::isfinite(Q.Start.Heading) || !std::isfinite(Q.TargetS) || !std::isfinite(Q.TargetD) || (Q.Dir != 1 && Q.Dir != -1) ||
			!(Q.Speed > 0.0) || !std::isfinite(Q.Speed) || !(Q.Dt > 0.0) || Q.Dt > 0.5 || !(Q.MaxDistance > 0.0) || !std::isfinite(Q.MaxDistance) || !std::isfinite(Q.EdgeMargin) ||
			!std::isfinite(Q.DropMargin) || !std::isfinite(Q.ObstacleGap))
		{
			Bad.Reason = "invalid request: numbers";
			return Bad;
		}
		if (Q.TargetS < 0.0 || Q.TargetS > C.R->Length()) { Bad.Reason = "target off the road"; return Bad; }
		// the start must itself be on the road: a plan from off the road is no plan
		{
			double S0 = 0.0, D0 = 0.0;
			if (!C.Project(Q.Start.P + Q.Start.Fwd() * ManBodyMidX(Q.Env), C.R->Length() * 0.5, C.R->Length(), S0, D0)) { Bad.Reason = "start off the road"; return Bad; }
			if ((S0 - Q.TargetS) * Q.Dir < 0.0) { Bad.Reason = "target is not behind"; return Bad; }
			if (!Q.bStartOverhang && BodyEdgeMargin(C, Q.Env, Q.Start, S0, 0.0, 0.0) < 0.0) { Bad.Reason = "start off the road"; return Bad; }
		}
		// the line asked for first, then lines either side of it: the AI reverses in one continuous move (no shunting), on whichever line keeps the
		// whole envelope inside. Margins are never reduced to find one.
		ReverseResult First = ManReverseAlong(C, Q, Q.TargetD);
		if (First.bFeasible || First.Reason.find("road edge") == std::string::npos) return First;
		// the line it stands on now (a wide truck on a single lane cannot afford a sideways shift while backing), then lines either side
		double S0 = 0.0, D0 = 0.0;
		C.Project(Q.Start.P + Q.Start.Fwd() * ManBodyMidX(Q.Env), Q.TargetS, C.R->Length(), S0, D0);
		for (double Line : { D0, Q.TargetD + 0.5, Q.TargetD - 0.5, Q.TargetD + 1.0, Q.TargetD - 1.0, Q.TargetD + 1.5, Q.TargetD - 1.5 })
		{
			const ReverseResult R = ManReverseAlong(C, Q, Line);
			if (R.bFeasible) return R;
		}
		First.Reason += " (no line of 8 fits)";
		return First;
	}
}
