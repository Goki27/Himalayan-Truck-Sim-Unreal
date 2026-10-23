// Plain maths for the vehicle core: no Unreal types, doubles, SI units (m, kg, N, s, rad). The Unreal glue (HtsVehicleSim) converts at the edge.
// Conventions: vehicle space X forward, Y right, Z up; a vector cross product is the ordinary one (the Chaos body uses it as is: omega x r is a velocity,
// r x F a torque, positive yaw turns +X towards +Y).
#pragma once

#include <algorithm>
#include <cmath>

namespace HtsVeh
{
	constexpr double Pi = 3.14159265358979323846;
	constexpr double TwoPi = 2.0 * Pi;
	constexpr double Gravity = 9.81;
	constexpr double AirDensity = 1.225;
	constexpr double RpmToRad = TwoPi / 60.0;

	struct V3
	{
		double X = 0.0, Y = 0.0, Z = 0.0;
		constexpr V3() = default;
		constexpr V3(double InX, double InY, double InZ) : X(InX), Y(InY), Z(InZ) {}
		constexpr V3 operator+(const V3& O) const { return V3(X + O.X, Y + O.Y, Z + O.Z); }
		constexpr V3 operator-(const V3& O) const { return V3(X - O.X, Y - O.Y, Z - O.Z); }
		constexpr V3 operator-() const { return V3(-X, -Y, -Z); }
		constexpr V3 operator*(double S) const { return V3(X * S, Y * S, Z * S); }
		constexpr V3 operator/(double S) const { return V3(X / S, Y / S, Z / S); }
		V3& operator+=(const V3& O) { X += O.X; Y += O.Y; Z += O.Z; return *this; }
		V3& operator-=(const V3& O) { X -= O.X; Y -= O.Y; Z -= O.Z; return *this; }
		V3& operator*=(double S) { X *= S; Y *= S; Z *= S; return *this; }
		double SizeSq() const { return X * X + Y * Y + Z * Z; }
		double Size() const { return std::sqrt(SizeSq()); }
		V3 Normalized() const { const double L = Size(); return L > 1e-12 ? *this / L : V3(0, 0, 0); }
	};

	inline V3 operator*(double S, const V3& V) { return V * S; }
	inline double Dot(const V3& A, const V3& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
	inline V3 Cross(const V3& A, const V3& B) { return V3(A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X); }
	/** V without its part along the unit vector N. */
	inline V3 ProjectOnPlane(const V3& V, const V3& N) { return V - N * Dot(V, N); }

	/** Rotation as its three columns: the vehicle's forward, right and up axes in world space. */
	struct Mat3
	{
		V3 Fwd = V3(1, 0, 0), Right = V3(0, 1, 0), Up = V3(0, 0, 1);
		/** Vehicle space -> world. */
		V3 Rotate(const V3& L) const { return Fwd * L.X + Right * L.Y + Up * L.Z; }
		/** World -> vehicle space. */
		V3 Unrotate(const V3& W) const { return V3(Dot(W, Fwd), Dot(W, Right), Dot(W, Up)); }
		/** Re-orthonormalises (Gram-Schmidt) after many integration steps. */
		void Orthonormalize()
		{
			Fwd = Fwd.Normalized();
			Up = ProjectOnPlane(Up, Fwd).Normalized();
			Right = Cross(Up, Fwd).Normalized();      // X x Y = Z, so Y = Z x X
		}
		/** Yaw (about world Z, positive turns +X towards +Y), pitch (nose up positive), roll (right side down positive), radians; for tests and logs. */
		void ToYawPitchRoll(double& Yaw, double& Pitch, double& Roll) const
		{
			Yaw = std::atan2(Fwd.Y, Fwd.X);
			Pitch = std::asin(std::clamp(Fwd.Z, -1.0, 1.0));
			Roll = std::asin(std::clamp(-Right.Z, -1.0, 1.0));
		}
		static Mat3 FromYaw(double YawRad)
		{
			Mat3 M;
			M.Fwd = V3(std::cos(YawRad), std::sin(YawRad), 0);
			M.Right = V3(-std::sin(YawRad), std::cos(YawRad), 0);
			M.Up = V3(0, 0, 1);
			return M;
		}
	};

	inline double Clamp(double V, double Lo, double Hi) { return std::min(std::max(V, Lo), Hi); }
	inline double Clamp01(double V) { return Clamp(V, 0.0, 1.0); }
	inline double Lerp(double A, double B, double T) { return A + (B - A) * T; }
	inline double Sign(double V) { return V > 0.0 ? 1.0 : (V < 0.0 ? -1.0 : 0.0); }
	inline double SmoothStep01(double A, double B, double X)
	{
		const double T = Clamp((X - A) / std::max(1e-9, B - A), 0.0, 1.0);
		return T * T * (3.0 - 2.0 * T);
	}
	inline double Deg2Rad(double D) { return D * Pi / 180.0; }
	inline double Rad2Deg(double R) { return R * 180.0 / Pi; }
	/** Moves Cur towards Target by at most MaxDelta. */
	inline double MoveToward(double Cur, double Target, double MaxDelta)
	{
		const double D = Target - Cur;
		return std::fabs(D) <= MaxDelta ? Target : Cur + Sign(D) * MaxDelta;
	}
}
