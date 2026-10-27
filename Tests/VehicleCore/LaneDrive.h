// Drive-through harness: lanes of the road graph (Tests/VehicleCore/run_lane_export.bat) as a ribbon of ground around the lane's centre line, the autopilot of the core driving a
// truck over it at real speed through the vehicle core, and the report of what a driver would feel. Also builds synthetic lanes (straight, arc, climb, hairpin) for the tests.
// The ground is the lane's own heights: flat across the drivable width, falling away beyond it. It does not know the mesh seams, potholes or the carve of the real level:
// it shows what the GEOMETRY of the graph asks of a truck (bends tighter than the turning circle, grades past the traction, steps in height between stations).
#pragma once

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "Harness.h"
#include "Vehicle/Core/HtsVehAutopilot.h"

namespace HtsVeh
{
	struct Lane
	{
		int32_t Uid = 0, Cls = 0, Structure = 0, Dir = 1;
		float SpeedKmh = 50.f, LaneWidth = 3.f;
		std::string Key;
		// stations, in the order of travel
		std::vector<float> X, Y, Z, EL, ER, VL, VR, BL, BR, DL, DR, Curv, Grade;
		size_t N() const { return X.size(); }
		double Length() const
		{
			double L = 0.0;
			for (size_t I = 1; I < X.size(); ++I) L += std::hypot(double(X[I] - X[I - 1]), double(Y[I] - Y[I - 1]));
			return L;
		}
	};

	inline bool ReadLanes(const std::string& Path, std::vector<Lane>& Out, const std::function<bool(int32_t Cls, int32_t Structure)>& Keep = nullptr)
	{
		std::FILE* F = std::fopen(Path.c_str(), "rb");
		if (!F) return false;
		char Magic[4];
		int32_t Count = 0;
		if (std::fread(Magic, 1, 4, F) != 4 || std::memcmp(Magic, "HLN1", 4) != 0 || std::fread(&Count, 4, 1, F) != 1) { std::fclose(F); return false; }
		Out.reserve(Count);
		for (int32_t I = 0; I < Count; ++I)
		{
			Lane L;
			int32_t KeyLen = 0, N = 0;
			if (std::fread(&L.Uid, 4, 1, F) != 1) break;
			std::fread(&L.Cls, 4, 1, F); std::fread(&L.Structure, 4, 1, F); std::fread(&L.Dir, 4, 1, F);
			std::fread(&L.SpeedKmh, 4, 1, F); std::fread(&L.LaneWidth, 4, 1, F); std::fread(&KeyLen, 4, 1, F);
			L.Key.resize(KeyLen);
			if (KeyLen > 0) std::fread(&L.Key[0], 1, KeyLen, F);
			std::fread(&N, 4, 1, F);
			std::vector<float>* Cols[] = { &L.X, &L.Y, &L.Z, &L.EL, &L.ER, &L.VL, &L.VR, &L.BL, &L.BR, &L.DL, &L.DR, &L.Curv, &L.Grade };
			for (std::vector<float>* C : Cols) { C->resize(N); if (N > 0) std::fread(C->data(), 4, N, F); }
			if (!Keep || Keep(L.Cls, L.Structure)) Out.push_back(std::move(L));
		}
		std::fclose(F);
		return true;
	}

	/** Ground around a lane: the lane's heights across the drivable width, then falling away. */
	class RibbonTerrain : public Terrain
	{
	public:
		explicit RibbonTerrain(const Lane& InLane) : L(InLane)
		{
			for (size_t I = 0; I + 1 < L.N(); ++I)
			{
				const double X0 = std::min(L.X[I], L.X[I + 1]), X1 = std::max(L.X[I], L.X[I + 1]), Y0 = std::min(L.Y[I], L.Y[I + 1]), Y1 = std::max(L.Y[I], L.Y[I + 1]);
				for (int Cx = Cell(X0); Cx <= Cell(X1); ++Cx)
					for (int Cy = Cell(Y0); Cy <= Cell(Y1); ++Cy) Grid[Key(Cx, Cy)].push_back(static_cast<int>(I));
			}
			const Surface Surf0 = SurfaceOfRoadClass(L.Cls, L.Structure == 5);
			Surf = [Surf0](double, double) { return Surf0; };
			Height = [this](double X, double Y) { return Eval(X, Y).Z; };
		}

		struct Eval_t { double Z = -1000.0; double Lateral = 0.0; double T = 0.0; int Seg = -1; };

		Eval_t Eval(double X, double Y) const
		{
			Eval_t Best;
			double BestD = 1e18;
			const int Cx = Cell(X), Cy = Cell(Y);
			for (int Ring = 0; Ring <= 4 && Best.Seg < 0; ++Ring)
			{
				for (int Dx = -Ring; Dx <= Ring; ++Dx)
					for (int Dy = -Ring; Dy <= Ring; ++Dy)
					{
						if (std::max(std::abs(Dx), std::abs(Dy)) != Ring) continue;
						const auto It = Grid.find(Key(Cx + Dx, Cy + Dy));
						if (It == Grid.end()) continue;
						for (const int I : It->second)
						{
							const double Ax = L.X[I], Ay = L.Y[I], Bx = L.X[I + 1], By = L.Y[I + 1];
							const double Sx = Bx - Ax, Sy = By - Ay;
							const double Len2 = std::max(Sx * Sx + Sy * Sy, 1e-9);
							const double TRaw = ((X - Ax) * Sx + (Y - Ay) * Sy) / Len2;
							// beyond the two ends of the lane the ground goes on along the end segment (the truck stands partly behind the first station at the start)
							const double T = (I == 0 && TRaw < 0.0) || (I + 2 == static_cast<int>(L.N()) && TRaw > 1.0) ? TRaw : Clamp(TRaw, 0.0, 1.0);
							const double Px = Ax + Sx * T, Py = Ay + Sy * T;
							const double D = std::hypot(X - Px, Y - Py);
							if (D < BestD)
							{
								BestD = D;
								Best.Seg = I; Best.T = T;
								const double Len = std::sqrt(Len2);
								Best.Lateral = ((X - Ax) * Sy - (Y - Ay) * Sx) / Len;          // + = left of travel (the schema's left of (dx, dy) is (dy, -dx))
							}
						}
					}
			}
			if (Best.Seg < 0) return Best;
			const int I = Best.Seg;
			const double T = Best.T;
			const double Zc = L.Z[I] + (L.Z[I + 1] - L.Z[I]) * T;
			// height: a Gaussian blend (sigma 2.2 m by distance) of what every segment within reach says at its own nearest point, so that the ground has no step where the nearest segment of a
			// bend jumps to the other leg of the lane (the inside of a bend folds a plain nearest-segment ribbon into a wall 0.7 m high); a segment says the height at ITS point, so the blend
			// has no bias on a slope or at the ends of the lane
			double WSum = 0.0, ZSum = 0.0;
			int Seen[48], NSeen = 0;
			for (int Dx = -1; Dx <= 1; ++Dx)
				for (int Dy = -1; Dy <= 1; ++Dy)
				{
					const auto It = Grid.find(Key(Cx + Dx, Cy + Dy));
					if (It == Grid.end()) continue;
					for (const int J : It->second)
					{
						bool bDup = false;
						for (int K = 0; K < NSeen; ++K) if (Seen[K] == J) { bDup = true; break; }
						if (bDup) continue;
						if (NSeen < 48) Seen[NSeen++] = J;
						const double Ax = L.X[J], Ay = L.Y[J], Sx = L.X[J + 1] - Ax, Sy = L.Y[J + 1] - Ay;
						const double Len2 = std::max(Sx * Sx + Sy * Sy, 1e-9);
						const double TRaw = ((X - Ax) * Sx + (Y - Ay) * Sy) / Len2;
						const double Tj = (J == 0 && TRaw < 0.0) || (J + 2 == static_cast<int>(L.N()) && TRaw > 1.0) ? TRaw : Clamp(TRaw, 0.0, 1.0);
						const double D2 = (X - Ax - Sx * Tj) * (X - Ax - Sx * Tj) + (Y - Ay - Sy * Tj) * (Y - Ay - Sy * Tj);
						if (D2 > 64.0) continue;
						const double W = std::exp(-D2 / (2.0 * 2.2 * 2.2));
						WSum += W; ZSum += W * (L.Z[J] + (L.Z[J + 1] - L.Z[J]) * Tj);
					}
				}
			const double ZBlend = WSum > 1e-6 ? ZSum / WSum : Zc;
			// the drivable surface is the wide side's half width; beyond it the ground falls away from the nearest point
			const double Edge = std::max(Lerp(L.EL[I], L.EL[I + 1], T), Lerp(L.ER[I], L.ER[I + 1], T));
			const double Out = std::fabs(Best.Lateral) - Edge;
			Best.Z = Out <= 0.0 ? ZBlend : ZBlend - std::min(0.30 * Out, 12.0);
			return Best;
		}

		bool Ray(const V3& From, const V3& To, GroundHit& Out) const override
		{
			// the suspension traces are near vertical: three secant steps on z(x, y) along the segment
			const V3 D = To - From;
			double T = 0.5;
			for (int It = 0; It < 4; ++It)
			{
				const V3 P = From + D * T;
				const double Zg = Height(P.X, P.Y);
				const double Dz = D.Z;
				if (std::fabs(Dz) < 1e-9) return false;
				T = (Zg - From.Z) / Dz;
				if (T < -0.05 || T > 1.05) { if (It >= 2) return false; T = Clamp(T, 0.0, 1.0); }
			}
			if (T < 0.0 || T > 1.0) return false;
			const V3 P = From + D * T;
			Out.Dist = D.Size() * T;
			Out.Point = V3(P.X, P.Y, Height(P.X, P.Y));
			Out.Normal = NormalAt(P.X, P.Y);
			Out.Mu = Mu(P.X, P.Y) * SurfaceOf(Surf(P.X, P.Y)).Mu;
			Out.RollMul = SurfaceOf(Surf(P.X, P.Y)).RollMul;
			return true;
		}

	private:
		const Lane& L;
		std::unordered_map<int64_t, std::vector<int>> Grid;
		static constexpr double CellM = 8.0;
		static int Cell(double V) { return static_cast<int>(std::floor(V / CellM)); }
		static int64_t Key(int Cx, int Cy) { return (static_cast<int64_t>(Cx) << 32) ^ static_cast<int64_t>(static_cast<uint32_t>(Cy)); }
	};

	// ------------------------------------------------------------------------------------------------ synthetic lanes
	/** A lane from a polyline with a height function of the arc length; stations every 2.5 m, 7 m of drivable width each side. */
	inline Lane MakeLane(const std::vector<V2>& Pts, const std::function<double(double)>& ZOfS, int Cls = 1, double Edge = 3.5)
	{
		Lane L;
		L.Cls = Cls; L.Key = "synthetic"; L.SpeedKmh = 50.f;
		double S = 0.0;
		V2 Prev = Pts.front();
		for (size_t I = 0; I < Pts.size(); ++I)
		{
			S += std::hypot(Pts[I].X - Prev.X, Pts[I].Y - Prev.Y);
			Prev = Pts[I];
			L.X.push_back(static_cast<float>(Pts[I].X)); L.Y.push_back(static_cast<float>(Pts[I].Y)); L.Z.push_back(static_cast<float>(ZOfS(S)));
			L.EL.push_back(static_cast<float>(Edge)); L.ER.push_back(static_cast<float>(Edge)); L.VL.push_back(0.f); L.VR.push_back(0.f);
			L.BL.push_back(0.f); L.BR.push_back(0.f); L.DL.push_back(0.f); L.DR.push_back(0.f); L.Curv.push_back(0.f); L.Grade.push_back(0.f);
		}
		return L;
	}

	inline std::vector<V2> StraightPts(double Len, double Step = 2.5)
	{
		std::vector<V2> P;
		for (double S = 0.0; S <= Len + 1e-9; S += Step) P.push_back(V2{ S, 0.0 });
		return P;
	}

	/** A lead-in straight, an arc of Radius turning TurnDeg to the right (+) or left (-), a lead-out straight. */
	inline std::vector<V2> ArcPts(double Lead, double Radius, double TurnDeg, double Out, double Step = 2.5)
	{
		std::vector<V2> P;
		for (double S = 0.0; S < Lead; S += Step) P.push_back(V2{ S, 0.0 });
		const double Sign_ = TurnDeg >= 0 ? 1.0 : -1.0;
		const double Ang = std::fabs(Deg2Rad(TurnDeg));
		const double Cx = Lead, Cy = Sign_ * Radius;                               // centre of the arc (right turn: +y)
		const int N = std::max(2, static_cast<int>(Radius * Ang / Step));
		for (int I = 0; I <= N; ++I)
		{
			const double A = Ang * I / N;
			P.push_back(V2{ Cx + Radius * std::sin(A), Cy - Sign_ * Radius * std::cos(A) });
		}
		const double Hx = std::cos(Sign_ * Ang), Hy = std::sin(Sign_ * Ang);
		const V2 E = P.back();
		for (double S = Step; S <= Out; S += Step) P.push_back(V2{ E.X + Hx * S, E.Y + Hy * S });
		return P;
	}

	// ------------------------------------------------------------------------------------------------ the drive
	struct DriveOptions
	{
		double CargoT = 0.0;
		bool bSlip = true;
		double StartSpeed = 0.0;            // m/s along the first segment (0 = standing start)
		double MaxSeconds = 1800.0;
		double RouteSpeed = 14.0;           // m/s cap
		bool bTractionAid = true;           // the autopilot locks the differentials on a spinning climb
		bool bTractionControl = true;       // the vehicle cuts the throttle while the driven wheels spin (ASR)
		bool bEngineBrake = true;           // the autopilot uses the exhaust brake on steep descents
		double HeatScale = 1.0;             // Spec::BrakeHeatScale (the game uses 10: 1:10 vertical scale)
		bool bFeel = true;                  // the ride and gearbox numbers of the game (FeelProfile: 0.28 m travel, damping, slow shift); false = the proof-sprint numbers
		bool bTeleport = true;              // put the truck back on the route 12 m ahead after a stuck / off-road / fall
		double Wetness = 0.0;
		double UnsprungKg = 0.0;            // Spec::UnsprungMassKg (wheel hop; 0 = the massless wheel of the game today)
		std::vector<std::pair<double, double>> ExcusedS;    // route stretches (s from, s to) known to be undrivable by the geometry (a route bend tighter than the turning circle): what happens there goes to DriveResult::Excused
		double LaneOffset = 0.0;            // AutopilotParams::LaneOffsetM: the truck keeps this far left of the route line (the routes are the road's centre line; India keeps left: 1.75 = half a lane)
		std::vector<AutopilotObstacle> Obstacles;    // traffic standing or moving on the road (moved on its velocity): given to the autopilot every update and checked against the truck's footprint
		double ObstacleUntil = 1e9;         // s after the start when the obstacles leave the road (the truck must pull away again)
		double ObstacleStopAfter = 1e9;     // s after the start when the moving obstacles stop where they are (a car that pulls up and waits)
		double FootFront = 4.7, FootRear = 4.9, FootHalfWidth = 1.25;   // the truck's footprint around its origin, m (the Yak 6x4: 9.6 x 2.5 m)
		std::vector<std::pair<double, double>> LaneExcusedS;    // route stretches where the road is too tight for the truck to keep its lane (a bend of the inside lane tighter than its turning circle): left out of the lane measures, as ExcusedS is
		double RouteShift = 0.0;            // the route handed to the autopilot moved this far left of the road's centre line (a route that is already a lane line: the hill-traffic films moved theirs 1.0 m left for the old autopilot); the ground and the measures stay on the road
		std::pair<double, double> LineWindowS{ -1.0, -1.0 };    // route stations where the truck's line is measured (DriveResult::MinCentreLat, MaxBoxWidth)
	};

	struct DriveResult
	{
		bool bFinished = false;
		double Seconds = 0.0, Distance = 0.0, Length = 0.0;
		double MaxSpeed = 0.0, MeanSpeed = 0.0, MaxGradePct = 0.0, MaxLateral = 0.0;
		int Teleports = 0;
		double MaxBrakeTemp = 0.0, MinBrakeEff = 1.0;
		DriveMonitor Mon;
		DriveMonitor Excused;            // the events inside DriveOptions::ExcusedS
		double StepMicros = 0.0;
		int64_t Steps = 0;
		int Upshifts = 0, Downshifts = 0;
		int QuickReversals = 0;          // a shift the other way within 4 s of the last one (up-down-up: the box hunts)
		int SteadyReversals = 0;         // of them, the ones where the driver did not brake, the planned speed stayed within 1 m/s and the grade within 3 % of what they were at the last shift: the box hunts on its own (a bend that asks to slow down and speed up again is a legitimate down-up)
		std::vector<double> TeleportS;   // route progress of every put-back
		double ExcusedSeconds = 0.0;     // time spent in DriveOptions::ExcusedS and the 2 s after a put-back
		double SecondsInFirstAtRedline = 0.0;   // first gear held near the redline while the plan wants more speed and second gear was within reach (the box cannot get out of it)
		double MinObstacleGap = 1e9;     // the closest the footprint came to an obstacle (m; 0 = they touched)
		bool bObstacleContact = false;
		double HeldCreep = 0.0;          // how far the truck moved after it first stopped for an obstacle, while the obstacle stood (m)
		bool bStoppedForObstacle = false;
		double MaxNoseOncoming = 0.0, NoseOncomingS = 0.0;   // the front corners past the route line into the oncoming lane (m) and the route s of the worst (outside DriveOptions::ExcusedS)
		double MaxBodyOncoming = 0.0, BodyOncomingS = 0.0;   // any corner of the footprint
		double MaxPastEdge = 0.0, PastEdgeS = 0.0;           // any corner past the edge of the drivable road (the wider of Lane::EL / ER, as the ribbon ground has it), either side
		double MinCentreLat = 1e9, MaxCentreLat = -1e9, MaxBoxWidth = 0.0, MinBodyLat = 1e9;   // in DriveOptions::LineWindowS: the truck's origin left of the centre line (m; the lane line is +1.75), its footprint's width across the road, its right-most corner
	};

	inline DriveResult DriveRoute(const Terrain& T, const Lane& Ln, const DriveOptions& O)
	{
		DriveResult Res;
		const size_t N = Ln.N();
		if (N < 3) return Res;
		std::vector<V2> Pts(N);
		std::vector<double> Lim(N);
		for (size_t I = 0; I < N; ++I) { Pts[I] = V2{ Ln.X[I], Ln.Y[I] }; Lim[I] = std::min<double>(O.RouteSpeed, Ln.SpeedKmh / 3.6 * 1.0 + 2.0); }
		Spec Sp = MakeYakSpec(O.bSlip);
		Sp.bTractionControl = O.bTractionControl;
		Sp.BrakeHeatScale = O.HeatScale;
		if (O.bFeel) ApplyFeel(Sp, FeelProfile());
		Sp.UnsprungMassKg = O.UnsprungKg;
		Sp.BrakeRefMass = YakMassKg(YakCargoT);                                                  // the brakes of the game are sized for the laden truck (ToCoreSpec: kerb + max cargo)
		if (std::getenv("HTS_NOHILL")) Sp.bHillStartAssist = false;                 // debug: the lane drive without the hill-start hold
		AutopilotParams AP;
		AP.MaxSteerRad = Deg2Rad(Sp.Axles[0].MaxSteerDeg);
		AP.Wheelbase = Sp.SteerWheelbase;
		AP.RouteSpeed = O.RouteSpeed;
		AP.bTractionAid = O.bTractionAid;
		AP.bEngineBrake = O.bEngineBrake;
		AP.LaneOffsetM = O.LaneOffset;
		AP.FrontAxleM = Sp.Axles[0].X;
		AP.FrontM = O.FootFront; AP.RearM = O.FootRear; AP.HalfWidthM = O.FootHalfWidth;
		Autopilot Pilot;
		Pilot.Start(O.RouteShift != 0.0 ? OffsetLeft(Pts, O.RouteShift) : Pts, Lim, AP);
		Res.Length = Pilot.R.Total;
		Rig R;
		const V2 P0 = Pilot.R.P[0], P1 = Pilot.R.P[1];                       // the start of the lane the truck keeps (the route itself without a lane offset)
		const double Yaw0 = std::atan2(P1.Y - P0.Y, P1.X - P0.X);
		{
			const V3 Cog0 = YakCog(Sp);
			double Mass = YakMassKg();
			V3 Cog = Cog0;
			if (O.CargoT > 0.0) { Cog = (Cog0 * YakKerbT + YakCargoAt() * O.CargoT) / (YakKerbT + O.CargoT); Mass += O.CargoT * 1000.0; }
			R.Init(Sp, Mass, Cog, T, P0.X, P0.Y, Yaw0, 0.15);
			R.Dt = 1.0 / 120.0;
		}
		// the road's centre line (the route smoothed as the autopilot reads it: a splice of the route builder, a 5 m sideways step or a 1.8 m stub out and back, is no part of the road) with its
		// stations and the road's left edge, for where the truck's corners are (the oncoming lane is right of the line)
		Route Centre;
		{
			AutopilotParams A0 = AP;
			A0.LaneOffsetM = 0.0;
			Centre.Build(Pts, Lim, A0);
		}
		const std::vector<V2>& CP = Centre.P;
		int CIdx = 0;
		auto ToRoad = [&](double Qx, double Qy, double& Lat, double& Edge, double& Sq)
		{
			double Best = 1e12;
			for (int J = std::max(CIdx - 30, 0); J <= std::min(CIdx + 60, static_cast<int>(N) - 2); ++J)
			{
				const double Dx = CP[J + 1].X - CP[J].X, Dy = CP[J + 1].Y - CP[J].Y, L2 = std::max(Dx * Dx + Dy * Dy, 1e-9);
				const double Tq = Clamp(((Qx - CP[J].X) * Dx + (Qy - CP[J].Y) * Dy) / L2, 0.0, 1.0);
				const double Px = CP[J].X + Dx * Tq, Py = CP[J].Y + Dy * Tq;
				const double D = std::hypot(Qx - Px, Qy - Py);
				if (D < Best && L2 > 1e-6) { Best = D; Lat = ((Qx - Px) * Dy - (Qy - Py) * Dx) / std::sqrt(L2); Edge = std::max(Lerp(Ln.EL[J], Ln.EL[J + 1], Tq), Lerp(Ln.ER[J], Ln.ER[J + 1], Tq)); Sq = Centre.S[J] + (Centre.S[J + 1] - Centre.S[J]) * Tq; }
			}
			return Best;
		};
		// the distance between two turned rectangles on the plane (0 when they overlap): the nearest corner of either to the other
		auto RectGap = [](const V2& Ca, const V2& Fa, double La, double Wa, const V2& Cb, const V2& Fb, double Lb, double Wb)
		{
			if (RectsOverlap(Ca, Fa, La, Wa, Cb, Fb, Lb, Wb)) return 0.0;
			auto PointToRect = [](const V2& Q, const V2& C, const V2& F, double L, double W)
			{
				const double Dx = Q.X - C.X, Dy = Q.Y - C.Y;
				const double U = std::fabs(Dx * F.X + Dy * F.Y) - L, Vv = std::fabs(-Dx * F.Y + Dy * F.X) - W;
				return std::hypot(std::max(U, 0.0), std::max(Vv, 0.0));
			};
			double G = 1e12;
			for (int K = 0; K < 4; ++K)
			{
				const double Sl = (K & 1) ? 1.0 : -1.0, Sw = (K & 2) ? 1.0 : -1.0;
				const V2 Qa{ Ca.X + Fa.X * La * Sl - Fa.Y * Wa * Sw, Ca.Y + Fa.Y * La * Sl + Fa.X * Wa * Sw };
				const V2 Qb{ Cb.X + Fb.X * Lb * Sl - Fb.Y * Wb * Sw, Cb.Y + Fb.Y * Lb * Sl + Fb.X * Wb * Sw };
				G = std::min({ G, PointToRect(Qa, Cb, Fb, Lb, Wb), PointToRect(Qb, Ca, Fa, La, Wa) });
			}
			return G;
		};
		V2 HeldAt;
		R.In.bParkingBrake = true;
		R.Run(1.5);                                                        // settle on the springs
		R.In.bParkingBrake = false;
		if (O.StartSpeed > 0.0)
		{
			R.B.V = R.B.R.Fwd * O.StartSpeed;
			for (int I = 0; I < 10; ++I) { R.In.Throttle = 0.4; R.Step(); }
		}
		const bool Trace = std::getenv("HTS_DRIVE_TRACE") != nullptr;
		double PrevVz = R.B.V.Z, SumV = 0.0;
		int64_t Ticks = 0;
		const auto T0 = std::chrono::steady_clock::now();
		const double TStart = R.Time;
		V3 Last = R.B.Origin;
		int32_t PrevGear = 0, LastDir = 0;
		double LastShiftT = -100.0, TargetAtShift = 0.0, GradeAtShift = 0.0;
		bool bBrakedSinceShift = false;
		double ExcuseUntil = -1.0;
		bool bExcusedAtShift = false;
		for (int64_t Step = 0; R.Time - TStart < O.MaxSeconds; ++Step)
		{
			const VehicleOut& Out = R.Veh->Output();
			const double Tn = R.Time - TStart;
			std::vector<AutopilotObstacle> Obs;
			if (Tn < O.ObstacleUntil)
				for (AutopilotObstacle Ob : O.Obstacles)
				{
					const double Tm = std::min(Tn, O.ObstacleStopAfter);
					Ob.Centre = V2{ Ob.Centre.X + Ob.Velocity.X * Tm, Ob.Centre.Y + Ob.Velocity.Y * Tm };
					if (Tn >= O.ObstacleStopAfter) Ob.Velocity = V2();
					Obs.push_back(Ob);
				}
			if ((Step & 1) == 0)
			{
				Pilot.SetObstacles(Obs);
				const DriverInput D = Pilot.Update(R.B.Origin.X, R.B.Origin.Y, R.B.R.Fwd.X, R.B.R.Fwd.Y, Out.SpeedMs, 2.0 * R.Dt, Out.bWheelspin, Out.GradePct);
				const int32_t Gear = R.In.ForceGear;
				R.In = D;
				R.In.ForceGear = Gear;
			}
			R.Step();
			++Res.Steps;
			const VehicleOut& O2 = R.Veh->Output();
			bool bExNow = R.Time < ExcuseUntil;
			for (const std::pair<double, double>& Z : O.ExcusedS) bExNow |= Pilot.Progress >= Z.first && Pilot.Progress <= Z.second;
			if (PrevGear > 0 && O2.Gear > 0 && O2.Gear != PrevGear)
			{
				const int Dir = O2.Gear > PrevGear ? 1 : -1;
				(Dir > 0 ? Res.Upshifts : Res.Downshifts)++;
				if (LastDir != 0 && Dir != LastDir && R.Time - LastShiftT < 4.0)
				{
					++Res.QuickReversals;
					if (!bBrakedSinceShift && !bExNow && !bExcusedAtShift && std::fabs(Pilot.TargetSpeed - TargetAtShift) < 1.0 && std::fabs(O2.GradePct - GradeAtShift) < 3.0)
					{
						++Res.SteadyReversals;
						if (Trace) std::printf("      STEADY REVERSAL t %.1f s %.0f gear %d -> %d after %.1f s, v %.2f target %.2f grade %.1f rpm %.0f thr %.2f steer %.2f\n", R.Time - TStart, Pilot.Progress, PrevGear, O2.Gear, R.Time - LastShiftT, O2.SpeedMs, Pilot.TargetSpeed, O2.GradePct, O2.EngineRpm, R.In.Throttle, R.In.Steer);
					}
				}
				LastDir = Dir; LastShiftT = R.Time; TargetAtShift = Pilot.TargetSpeed; GradeAtShift = O2.GradePct; bBrakedSinceShift = false; bExcusedAtShift = bExNow;
			}
			bBrakedSinceShift |= R.In.Brake > 0.05;
			PrevGear = O2.Gear;
			if (O2.Gear == 1 && O2.EngineRpm > 0.9 * R.S.RedlineRpm && Pilot.TargetSpeed > O2.SpeedMs + 1.0 && R.S.GearRatios.size() > 1 && O2.SpeedMs > 0.5)
			{
				// counted only while second gear was within reach: the speed left after the torque gap (the truck slows by the grade and the rolling for the gap and the clutch's closing) lands the engine above
				// 1.4 x the idle, or second gear is one the box would pull away in on this grade (then the clutch closes after the gap as in a pull-away). Only where neither holds (a laden truck on
				// 20 %) is first gear at the redline right; the old count left out the steep pitches and missed an empty truck crawling at 7.5 km/h in first up 24 % (the editor drive of 2026-10-26)
				const double VAfter = O2.SpeedMs - Gravity * (std::max(0.0, O2.GradePct) * 0.01 + R.S.RollingResistance) * ((R.S.AutoShiftTime > 0.0 ? R.S.AutoShiftTime : R.S.ShiftTime) + 0.15);
				const double Gr = std::max(0.0, O2.GradePct) * 0.01;
				const double Load = R.MassKg * Gravity * (Gr / std::sqrt(1.0 + Gr * Gr) + R.S.RollingResistance);
				if (O2.EngineRpm * R.S.GearRatios[1] / R.S.GearRatios[0] * VAfter / O2.SpeedMs > 1.4 * R.S.IdleRpm || (VAfter > 0.3 && R.Veh->LaunchGear(Load, R.MassKg) >= 2)) Res.SecondsInFirstAtRedline += R.Dt;
			}
			const double Az = (R.B.V.Z - PrevVz) / R.Dt;
			PrevVz = R.B.V.Z;
			double Yw, Pt, Rl;
			R.B.R.ToYawPitchRoll(Yw, Pt, Rl);
			const double GradeDeg = Rad2Deg(std::atan(O2.GradePct * 0.01));
			if (Trace && (Step % 60) == 0)
				std::printf("      t %5.1f s %6.1f v %5.2f target %5.2f gear %d rpm %4.0f thr %.2f brk %.2f steer %5.2f lat %4.1f grounded %d grade %5.1f drive %6.0f hf %.2f slip %.0f dslip %.1f tc %.2f\n", R.Time - TStart, Pilot.Progress, O2.SpeedMs, Pilot.TargetSpeed, O2.Gear, O2.EngineRpm,
					R.In.Throttle, R.In.Brake, R.In.Steer, Pilot.Lateral, O2.GroundedWheels, O2.GradePct, O2.DriveN, Res.Mon.HfDeg(), O2.ClutchSlipRpm, O2.DrivenSlip, O2.TractionControl);
			Res.MaxSpeed = std::max(Res.MaxSpeed, O2.SpeedMs);
			Res.MaxGradePct = std::max(Res.MaxGradePct, std::fabs(O2.GradePct));
			Res.MaxLateral = std::max(Res.MaxLateral, Pilot.Lateral);
			SumV += std::fabs(O2.SpeedMs); ++Ticks;
			Res.Distance += (R.B.Origin - Last).Size(); Last = R.B.Origin;
			bool bExcused = false;
			for (const std::pair<double, double>& Z : O.ExcusedS) bExcused |= Pilot.Progress >= Z.first && Pilot.Progress <= Z.second;
			bExcused |= R.Time < ExcuseUntil;          // the first 2 s after a put-back: the truck is set down 0.25 m above the road (the harness's own landing)
			if (bExcused) Res.ExcusedSeconds += R.Dt;
			// the footprint: against the obstacles, and where its corners are on the road
			{
				const double Fl = std::max(std::hypot(R.B.R.Fwd.X, R.B.R.Fwd.Y), 1e-9);
				const V2 F{ R.B.R.Fwd.X / Fl, R.B.R.Fwd.Y / Fl };
				const double Mid = 0.5 * (O.FootFront - O.FootRear), HalfL = 0.5 * (O.FootFront + O.FootRear);
				const V2 C{ R.B.Origin.X + F.X * Mid, R.B.Origin.Y + F.Y * Mid };
				for (const AutopilotObstacle& Ob : Obs)
				{
					const double G = RectGap(C, F, HalfL, O.FootHalfWidth, Ob.Centre, Ob.Forward, Ob.HalfLen, Ob.HalfWidth);
					Res.MinObstacleGap = std::min(Res.MinObstacleGap, G);
					Res.bObstacleContact |= G <= 0.0;
				}
				if (!Obs.empty() && std::fabs(O2.SpeedMs) < 0.05 && Pilot.ObstacleGap < 1e8)
				{
					if (!Res.bStoppedForObstacle) { Res.bStoppedForObstacle = true; HeldAt = V2{ R.B.Origin.X, R.B.Origin.Y }; }
				}
				if (Res.bStoppedForObstacle && !Obs.empty()) Res.HeldCreep = std::max(Res.HeldCreep, std::hypot(R.B.Origin.X - HeldAt.X, R.B.Origin.Y - HeldAt.Y));
				{
					// follow the truck along the route line (the window search of ToRoad starts here)
					double Best = 1e12;
					for (int J = std::max(CIdx - 30, 0); J <= std::min(CIdx + 60, static_cast<int>(N) - 2); ++J)
					{
						const double D = std::hypot(R.B.Origin.X - CP[J].X, R.B.Origin.Y - CP[J].Y);
						if (D < Best) { Best = D; CIdx = J; }
					}
				}
				{
					// the truck's line in DriveOptions::LineWindowS: where its origin is across the road, and how wide its footprint is across it (yawed, it sweeps more)
					double Lat = 0.0, Edge = 0.0, Sq = 0.0;
					ToRoad(R.B.Origin.X, R.B.Origin.Y, Lat, Edge, Sq);
					if (Sq >= O.LineWindowS.first && Sq <= O.LineWindowS.second)
					{
						Res.MinCentreLat = std::min(Res.MinCentreLat, Lat);
						Res.MaxCentreLat = std::max(Res.MaxCentreLat, Lat);
						double Lo = 1e9, Hi = -1e9;
						for (int K = 0; K < 4; ++K)
						{
							const double Along = K < 2 ? O.FootFront : -O.FootRear, Side = (K & 1) ? O.FootHalfWidth : -O.FootHalfWidth;
							double CLat = 0.0, CEdge = 0.0, CSq = 0.0;
							ToRoad(R.B.Origin.X + F.X * Along - F.Y * Side, R.B.Origin.Y + F.Y * Along + F.X * Side, CLat, CEdge, CSq);
							Lo = std::min(Lo, CLat); Hi = std::max(Hi, CLat);
						}
						Res.MaxBoxWidth = std::max(Res.MaxBoxWidth, Hi - Lo);
						Res.MinBodyLat = std::min(Res.MinBodyLat, Lo);
					}
				}
				if (!bExcused)
					for (int K = 0; K < 4; ++K)
					{
						const bool bFront = K < 2;
						const double Along = bFront ? O.FootFront : -O.FootRear, Side = (K & 1) ? O.FootHalfWidth : -O.FootHalfWidth;
						const double Qx = R.B.Origin.X + F.X * Along - F.Y * Side, Qy = R.B.Origin.Y + F.Y * Along + F.X * Side;
						double Lat = 0.0, Edge = 0.0, Sq = 0.0;
						ToRoad(Qx, Qy, Lat, Edge, Sq);
						bool bSkip = false;
						for (const std::vector<std::pair<double, double>>* Zs : { &O.ExcusedS, &O.LaneExcusedS })
							for (const std::pair<double, double>& Z : *Zs) bSkip |= (Sq >= Z.first && Sq <= Z.second) || (Pilot.Progress >= Z.first && Pilot.Progress <= Z.second);
						if (bSkip) continue;
						const double In = -Lat;                                    // right of the line: the oncoming lane
						if (bFront && In > Res.MaxNoseOncoming) { Res.MaxNoseOncoming = In; Res.NoseOncomingS = Sq; }
						if (In > Res.MaxBodyOncoming) { Res.MaxBodyOncoming = In; Res.BodyOncomingS = Sq; }
						if (std::fabs(Lat) - Edge > Res.MaxPastEdge) { Res.MaxPastEdge = std::fabs(Lat) - Edge; Res.PastEdgeS = Sq; }
					}
			}
			const int Ev = (bExcused ? Res.Excused : Res.Mon).Tick(R.Dt, R.Time - TStart, Az, O2.GroundedWheels, R.Veh->NumWheels(), Rad2Deg(Rl), Rad2Deg(Pt) - GradeDeg, O2.SpeedMs, Pilot.TargetSpeed,
				Pilot.Lateral, Pilot.Progress, R.B.Origin.X, R.B.Origin.Y, O2.BrakeEffectiveness, O2.BrakeTempMax, R.In.Brake);
			Res.MaxBrakeTemp = std::max(Res.MaxBrakeTemp, O2.BrakeTempMax);
			Res.MinBrakeEff = std::min(Res.MinBrakeEff, O2.BrakeEffectiveness);
			if (!std::isfinite(R.B.Com.X) || !std::isfinite(R.B.V.Size())) { Res.Mon.K[DriveMonitor::Fall].Count++; break; }
			if (Ev >= 0 && O.bTeleport)
			{
				// put the truck back on the route 12 m ahead, upright, at rest
				const double S = std::min(Pilot.Progress + 12.0, Pilot.R.Total - 1.0);
				const V2 P = Pilot.R.At(S), P2 = Pilot.R.At(S + 2.0);
				const double Yw2 = std::atan2(P2.Y - P.Y, P2.X - P.X);
				const V3 Nrm = T.NormalAt(P.X, P.Y);
				Mat3 Rm;
				Rm.Up = Nrm;
				Rm.Fwd = ProjectOnPlane(V3(std::cos(Yw2), std::sin(Yw2), 0), Nrm).Normalized();
				Rm.Right = Cross(Rm.Up, Rm.Fwd).Normalized();
				R.B.R = Rm;
				R.B.Origin = V3(P.X, P.Y, T.Height(P.X, P.Y)) + Nrm * 0.25;
				R.B.V = V3(); R.B.W = V3();
				R.UpdateCom();
				R.Veh->OnTeleport();
				PrevVz = 0.0; Last = R.B.Origin; Res.Mon.Reseed(); Res.Excused.Reseed(); ExcuseUntil = R.Time + 2.0;
				Res.TeleportS.push_back(Pilot.Progress);
				++Res.Teleports;
			}
			if (Pilot.bDone && std::fabs(O2.SpeedMs) < 0.3) { Res.bFinished = true; break; }
		}
		Res.Seconds = R.Time - TStart;
		Res.MeanSpeed = Ticks ? SumV / Ticks : 0.0;
		const double Us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - T0).count();
		Res.StepMicros = Res.Steps ? Us / Res.Steps : 0.0;
		return Res;
	}
}
