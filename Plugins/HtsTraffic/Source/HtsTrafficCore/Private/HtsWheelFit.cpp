#include "HtsWheelFit.h"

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

		// the ground plane z = A + B x + C y through the hits, least squares; without a left-right spread (a bike, a single front wheel line)
		// no cross fall is measured, without a fore-aft spread no grade
		double Sw = 0, Sx = 0, Sy = 0, Sz = 0, Sxx = 0, Syy = 0, Sxy = 0, Sxz = 0, Syz = 0;
		double MinX = Unlimited, MaxX = -Unlimited, MinY = Unlimited, MaxY = -Unlimited;
		for (size_t I = 0; I < N && I < GroundZ.size(); ++I)
		{
			const Vec3& H = Hubs[I];
			const double G = GroundZ[I];
			if (!IsFinite(G) || !IsFinite(H.X) || !IsFinite(H.Y)) continue;
			Sw += 1; Sx += H.X; Sy += H.Y; Sz += G; Sxx += H.X * H.X; Syy += H.Y * H.Y; Sxy += H.X * H.Y; Sxz += H.X * G; Syz += H.Y * G;
			MinX = Min(MinX, H.X); MaxX = Max(MaxX, H.X); MinY = Min(MinY, H.Y); MaxY = Max(MaxY, H.Y);
		}
		if (Sw < 1.0)
		{
			// every trace missed (a hole in the collision, a cell not streamed in): hold, then ease to the core's own height and level
			const double Target = IsFinite(CoreZ) ? CoreZ : S.Z;
			S.MissFor += Dt;
			if (!S.bInit) { S.Z = Target; S.Pitch = S.Roll = 0.0; S.bInit = true; }
			else if (S.MissFor > P.HoldSeconds) { S.Z = Ease(S.Z, Target, P.RecoverRate, Dt); S.Pitch = Ease(S.Pitch, 0.0, P.RecoverRate, Dt); S.Roll = Ease(S.Roll, 0.0, P.RecoverRate, Dt); }
			for (double& O : S.Offset) O = Ease(O, 0.0, P.RecoverRate, Dt);
			return;
		}
		S.MissFor = 0.0;
		const bool bFore = MaxX - MinX > 0.05, bSide = MaxY - MinY > 0.05;
		const double Mx = Sx / Sw, My = Sy / Sw, Mz = Sz / Sw;
		const double Vxx = Sxx / Sw - Mx * Mx, Vyy = Syy / Sw - My * My, Vxy = Sxy / Sw - Mx * My, Vxz = Sxz / Sw - Mx * Mz, Vyz = Syz / Sw - My * Mz;
		double B = 0.0, C = 0.0;
		const double Det = Vxx * Vyy - Vxy * Vxy;
		if (bFore && bSide && Det > 1e-9) { B = (Vxz * Vyy - Vyz * Vxy) / Det; C = (Vyz * Vxx - Vxz * Vxy) / Det; }
		else if (bFore && Vxx > 1e-9) B = Vxz / Vxx;
		else if (bSide && Vyy > 1e-9) C = Vyz / Vyy;
		const double A = Mz - B * Mx - C * My;
		const double PitchT = std::atan(B), RollT = std::atan(-C); // nose up on an uphill grade; left side up when the ground falls to the right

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
			const double Own = I < GroundZ.size() && IsFinite(GroundZ[I]) ? GroundZ[I] - (A + B * Hubs[I].X + C * Hubs[I].Y) : 0.0;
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
