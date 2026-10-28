#include "HtsWheelFit.h"

#include <algorithm>
#include <cmath>

namespace Hts
{
	namespace
	{
		/** A point of the body frame turned by the body's roll (about x, left side up positive) and then its pitch (about y, nose up positive). */
		Vec3 Turn(const Vec3& P, double Pitch, double Roll)
		{
			const double Cr = std::cos(Roll), Sr = std::sin(Roll), Cp = std::cos(Pitch), Sp = std::sin(Pitch);
			const double Y = P.Y * Cr + P.Z * Sr, Z1 = P.Z * Cr - P.Y * Sr;
			return Vec3(P.X * Cp - Z1 * Sp, Y, P.X * Sp + Z1 * Cp);
		}
		double Ease(double From, double To, double Rate, double Dt) { return From + (To - From) * (1.0 - std::exp(-Rate * Dt)); }

		/** The ground plane z = A + B x + C y through the traces (not finite: not counted), least squares; without a left-right spread (a bike,
		 *  a single front wheel line) no cross fall is measured, without a fore-aft spread no grade. Count 0: no trace. */
		struct Plane { double A = 0.0, B = 0.0, C = 0.0; int Count = 0; };
		Plane FitPlane(const std::vector<Vec3>& Hubs, const std::vector<double>& Gz)
		{
			double Sw = 0, Sx = 0, Sy = 0, Sz = 0, Sxx = 0, Syy = 0, Sxy = 0, Sxz = 0, Syz = 0;
			double MinX = Unlimited, MaxX = -Unlimited, MinY = Unlimited, MaxY = -Unlimited;
			for (size_t I = 0; I < Hubs.size() && I < Gz.size(); ++I)
			{
				const Vec3& H = Hubs[I];
				const double Zi = Gz[I];
				if (!IsFinite(Zi) || !IsFinite(H.X) || !IsFinite(H.Y)) continue;
				Sw += 1; Sx += H.X; Sy += H.Y; Sz += Zi; Sxx += H.X * H.X; Syy += H.Y * H.Y; Sxy += H.X * H.Y; Sxz += H.X * Zi; Syz += H.Y * Zi;
				MinX = Min(MinX, H.X); MaxX = Max(MaxX, H.X); MinY = Min(MinY, H.Y); MaxY = Max(MaxY, H.Y);
			}
			Plane Pl;
			Pl.Count = static_cast<int>(Sw);
			if (Sw < 1.0) return Pl;
			const bool bFore = MaxX - MinX > 0.05, bSide = MaxY - MinY > 0.05;
			const double Mx = Sx / Sw, My = Sy / Sw, Mz = Sz / Sw;
			const double Vxx = Sxx / Sw - Mx * Mx, Vyy = Syy / Sw - My * My, Vxy = Sxy / Sw - Mx * My, Vxz = Sxz / Sw - Mx * Mz, Vyz = Syz / Sw - My * Mz;
			const double Det = Vxx * Vyy - Vxy * Vxy;
			if (bFore && bSide && Det > 1e-9) { Pl.B = (Vxz * Vyy - Vyz * Vxy) / Det; Pl.C = (Vyz * Vxx - Vxz * Vxy) / Det; }
			else if (bFore && Vxx > 1e-9) Pl.B = Vxz / Vxx;
			else if (bSide && Vyy > 1e-9) Pl.C = Vyz / Vyy;
			Pl.A = Mz - Pl.B * Mx - Pl.C * My;
			return Pl;
		}

		/** A plane a road can be: no steeper than the caps either way, no trace further off it than a kerb (MaxStep). */
		bool IsRoadPlane(const Plane& Pl, const std::vector<Vec3>& Hubs, const std::vector<double>& Gz, const WheelFitParams& P)
		{
			if (Pl.Count == 0) return true;
			if (std::fabs(std::atan(Pl.B)) > P.MaxPitch + 1e-9 || std::fabs(std::atan(Pl.C)) > P.MaxRoll + 1e-9) return false;
			for (size_t I = 0; I < Hubs.size() && I < Gz.size(); ++I)
				if (IsFinite(Gz[I]) && std::fabs(Gz[I] - (Pl.A + Pl.B * Hubs[I].X + Pl.C * Hubs[I].Y)) > P.MaxStep) return false;
			return true;
		}
	}

	double RollStep(double Angle, double SpeedMs, double RadiusM, double Dt)
	{
		if (!IsFinite(Angle)) Angle = 0.0;
		if (!IsFinite(SpeedMs) || !IsFinite(RadiusM) || !IsFinite(Dt) || RadiusM < 0.01 || Dt <= 0.0) return Angle;
		const double A = std::fmod(Angle + SpeedMs / RadiusM * Dt, 2.0 * Pi);
		return A < 0.0 ? A + 2.0 * Pi : A;
	}

	double SteerFromTurn(double YawRate, double SpeedMs, double WheelbaseM, double MaxSteer)
	{
		if (!IsFinite(YawRate) || !IsFinite(SpeedMs) || !IsFinite(WheelbaseM) || !IsFinite(MaxSteer) || WheelbaseM <= 0.0) return 0.0;
		if (std::fabs(SpeedMs) < 0.5) return 0.0; // a heading change while (nearly) standing is noise, not a turn
		// signed speed: backing round a bend that turns the heading right takes the front wheels to the left
		return Clamp(std::atan(YawRate * WheelbaseM / SpeedMs), -MaxSteer, MaxSteer);
	}

	void FitWheels(const std::vector<Vec3>& Hubs, const std::vector<double>& GroundZ, double CoreZ, double Dt, const WheelFitParams& P, WheelFitState& S, const std::vector<double>* Radii)
	{
		const size_t N = Hubs.size();
		S.Offset.resize(N, 0.0);
		if (!IsFinite(Dt) || Dt < 0.0) Dt = 0.0;
		S.Rejected = 0;
		S.RejectedHigh = 0.0;
		std::vector<double> Gz(N, NoValue);
		for (size_t I = 0; I < N && I < GroundZ.size(); ++I) Gz[I] = IsFinite(Hubs[I].X) && IsFinite(Hubs[I].Y) ? GroundZ[I] : NoValue;

		// what is road (the producer's hairpin, 2026-10-28: tucked to the edge, the outer wheels traced the parapet's top and the car stood on
		// it, 35-45 deg). First the core's own road under the vehicle, when a trace agrees with it: one far off it is a parapet's top, a wall or
		// the valley past the edge. Not when every wheel is traced off it alike on a plane a road can be: then the core's height is off the mesh
		// (the graph and the road mesh disagree by metres in places: Hts.Traffic.TyresOnTheGroundOnFlatAndSteepRoads), not the traces.
		std::vector<double> Off(N, NoValue);
		const auto Drop = [&](size_t I, double Above)
		{
			Gz[I] = NoValue;
			++S.Rejected;
			S.RejectedHigh = Max(S.RejectedHigh, Above);
		};
		bool bCoreTrusted = false;
		if (IsFinite(CoreZ))
		{
			double Grade = P.CoreGrade;
			if (!IsFinite(Grade) && S.bInit) Grade = std::tan(S.Pitch);
			if (!IsFinite(Grade))
			{
				// a first frame: the traces' own fore-aft slope (a wall lifts both wheels of its side alike, the slope stays the road's)
				double W = 0, Ax = 0, Az = 0, Axx = 0, Axz = 0;
				for (size_t I = 0; I < N; ++I)
					if (IsFinite(Gz[I])) { W += 1; Ax += Hubs[I].X; Az += Gz[I]; Axx += Hubs[I].X * Hubs[I].X; Axz += Hubs[I].X * Gz[I]; }
				const double Var = W > 0 ? Axx / W - Square(Ax / W) : 0.0;
				Grade = Var > 1e-6 ? Clamp((Axz / W - Ax / W * Az / W) / Var, -1.0, 1.0) : 0.0;
			}
			const auto Within = [&](size_t I)
			{
				const double Dx = Hubs[I].X - P.CoreAtX;
				return std::fabs(Off[I]) <= P.MaxStep + P.CrossFall * std::fabs(Hubs[I].Y) + P.GradeSlack * std::fabs(Dx);
			};
			int NHit = 0, NOk = 0;
			for (size_t I = 0; I < N; ++I)
			{
				if (!IsFinite(Gz[I])) continue;
				Off[I] = Gz[I] - (CoreZ + Grade * (Hubs[I].X - P.CoreAtX));
				++NHit;
				if (Within(I)) ++NOk;
			}
			bCoreTrusted = !(NOk == 0 && NHit >= 2 && NHit == static_cast<int>(N) && IsRoadPlane(FitPlane(Hubs, Gz), Hubs, Gz, P));
			if (bCoreTrusted)
				for (size_t I = 0; I < N; ++I)
					if (IsFinite(Off[I]) && !Within(I)) Drop(I, Off[I]);
		}
		// then the traces among themselves: a plane no road can be (a wall under one side), or a trace far off it, loses its worst trace (the
		// furthest off the core's road, else off the middle trace; of a tie the higher: a wall stands up) until the rest can be a road
		for (;;)
		{
			const Plane Pl = FitPlane(Hubs, Gz);
			if (Pl.Count <= 1 || IsRoadPlane(Pl, Hubs, Gz, P)) break;
			std::vector<double> Live;
			for (const double Zi : Gz) if (IsFinite(Zi)) Live.push_back(Zi);
			std::nth_element(Live.begin(), Live.begin() + (Live.size() - 1) / 2, Live.end());
			const double Mid = Live[(Live.size() - 1) / 2]; // the lower middle of an even count: a wall stands up, the road is the lower
			size_t Worst = 0;
			double WorstBad = -1.0;
			for (size_t I = 0; I < N; ++I)
			{
				if (!IsFinite(Gz[I])) continue;
				const double Bad = (bCoreTrusted ? std::fabs(Off[I]) : std::fabs(Gz[I] - Mid)) + 1e-6 * (Gz[I] - Mid);
				if (Bad > WorstBad) { WorstBad = Bad; Worst = I; }
			}
			Drop(Worst, bCoreTrusted ? Off[Worst] : Gz[Worst] - Mid);
		}

		const Plane Pl = FitPlane(Hubs, Gz);
		if (Pl.Count == 0)
		{
			// every trace missed (a hole in the collision, a cell not streamed in) or none was road: hold, then ease to the core's own height and level
			const double Target = IsFinite(CoreZ) ? CoreZ : S.Z;
			S.MissFor += Dt;
			if (!S.bInit) { S.Z = Target; S.Pitch = S.Roll = 0.0; S.bInit = true; }
			else if (S.MissFor > P.HoldSeconds) { S.Z = Ease(S.Z, Target, P.RecoverRate, Dt); S.Pitch = Ease(S.Pitch, 0.0, P.RecoverRate, Dt); S.Roll = Ease(S.Roll, 0.0, P.RecoverRate, Dt); }
			for (double& O : S.Offset) O = Ease(O, 0.0, P.RecoverRate, Dt);
			return;
		}
		S.MissFor = 0.0;
		const double A = Pl.A, B = Pl.B, C = Pl.C;
		// nose up on an uphill grade; left side up when the ground falls to the right; never past what a road and a kerb can tilt a body
		const double PitchT = Clamp(std::atan(B), -P.MaxPitch, P.MaxPitch), RollT = Clamp(std::atan(-C), -P.MaxRoll, P.MaxRoll);

		// the body's angles follow the ground smoothly; its height is exact (a grade must not leave the car trailing above or below the road)
		if (!S.bInit) { S.Pitch = PitchT; S.Roll = RollT; S.bInit = true; }
		else { S.Pitch = Ease(S.Pitch, PitchT, P.AngleRate, Dt); S.Roll = Ease(S.Roll, RollT, P.AngleRate, Dt); }
		S.Z = A;

		// each wheel's suspension keeps its tyre on the ground under the smoothed body: the hub one radius from the ground along the ground's
		// normal, where the hub really is; the ground there is the plane plus what this wheel's own trace has on top (a stone)
		const double Norm = std::sqrt(1.0 + B * B + C * C);
		double Lift = 0.0;
		std::vector<double> Need(N, 0.0);
		for (size_t I = 0; I < N; ++I)
		{
			const Vec3 At = Turn(Hubs[I], S.Pitch, S.Roll);
			const double Own = IsFinite(Gz[I]) ? Gz[I] - (A + B * Hubs[I].X + C * Hubs[I].Y) : 0.0;
			const double R = Radii && I < Radii->size() && IsFinite((*Radii)[I]) && (*Radii)[I] > 0.01 ? (*Radii)[I] : Hubs[I].Z; // the tyre's own radius
			const double Wanted = A + B * At.X + C * At.Y + Own + R * Norm;
			Need[I] = (Wanted - (S.Z + At.Z)) / Max(std::cos(S.Pitch) * std::cos(S.Roll), 0.2); // along the body's up
			Lift = Max(Lift, Need[I] - P.Travel); // a kerb higher than the travel lifts the body: a tyre is never pushed into it
		}
		if (Lift > 0.0) S.Z += Lift * std::cos(S.Pitch) * std::cos(S.Roll); // the lift is along the body's up, like the travel
		for (size_t I = 0; I < N; ++I) S.Offset[I] = Clamp(Need[I] - Lift, -P.Travel, P.Travel);
	}

	Vec3 WheelHubWorld(const Vec3& Hub, const WheelFitState& S, size_t Index)
	{
		const double O = Index < S.Offset.size() ? S.Offset[Index] : 0.0;
		const Vec3 At = Turn(Vec3(Hub.X, Hub.Y, Hub.Z + O), S.Pitch, S.Roll);
		return Vec3(At.X, At.Y, S.Z + At.Z);
	}
}

namespace Hts
{
	double GroundAhead(double LastZ, const Vec2& LastXY, double PrevZ, const Vec2& PrevXY, const Vec2& NowXY)
	{
		if (!IsFinite(LastZ)) return NoValue;
		const Vec2 Moved = LastXY - PrevXY;
		const double Run = Moved.Length();
		if (!IsFinite(PrevZ) || !(Run > 0.05)) return LastZ;
		const double Slope = Clamp((LastZ - PrevZ) / Run, -1.0, 1.0);
		return LastZ + Slope * (NowXY - LastXY).Dot(Moved * (1.0 / Run));
	}
}
