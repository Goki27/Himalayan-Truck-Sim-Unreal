#pragma once

// HtsTrafficCore: plain C++ (no engine headers) so that the same code builds inside the engine module and as a standalone
// test executable (Plugins/HtsTraffic/Tests, seconds per run). Coordinates are game metres, x east, y south, z up.
// Road coordinates (s along the road, d sideways, d positive to the RIGHT of the direction of increasing s) are the ones of
// the earlier Unity brain; a vehicle driving with the road (dir +1) keeps to negative d because India drives on the left.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

// UBT defines this (dllexport building HtsTrafficCore itself, dllimport for a module that depends on it); the standalone
// test executable (Tests/run_tests.bat) links everything into one binary and never defines it, so it falls back to nothing.
#ifndef HTSTRAFFICCORE_API
#define HTSTRAFFICCORE_API
#endif
// UBT's _API macros expand to the bare tokens DLLEXPORT/DLLIMPORT, normally defined by Platform.h (via CoreMinimal.h); this
// header takes no engine include, so when it is the first thing a translation unit sees (any HtsTrafficCore .cpp, which are
// plain C++ too), those tokens are still undefined. Engine TUs include CoreMinimal.h first and already have them.
#ifndef DLLEXPORT
#define DLLEXPORT __declspec(dllexport)
#endif
#ifndef DLLIMPORT
#define DLLIMPORT __declspec(dllimport)
#endif

namespace Hts
{
	constexpr double Pi = 3.14159265358979323846;
	constexpr double NoValue = std::numeric_limits<double>::quiet_NaN();
	constexpr double Unlimited = std::numeric_limits<double>::max();

	inline bool IsNaN(double V) { return V != V; }
	inline bool IsFinite(double V) { return std::isfinite(V); }
	inline double Square(double V) { return V * V; }
	/** Clamp to [Lo, Hi]; not a number gives Lo, so an index computed from it can never leave its array. */
	inline double Clamp(double V, double Lo, double Hi) { return !(V >= Lo) ? Lo : (V > Hi ? Hi : V); }
	inline double Clamp01(double V) { return Clamp(V, 0.0, 1.0); }
	inline int ClampInt(int V, int Lo, int Hi) { return V < Lo ? Lo : (V > Hi ? Hi : V); }
	inline double Lerp(double A, double B, double T) { return A + (B - A) * T; }
	/** Where V lies between A and B as a fraction, clamped to 0..1 (A = B gives 0). */
	inline double InverseLerp(double A, double B, double V) { return A == B ? 0.0 : Clamp((V - A) / (B - A), 0.0, 1.0); }
	inline double Sign(double V) { return V < 0.0 ? -1.0 : 1.0; }
	/** Round half to even, like the engine the first version of the brain ran in: sample indices must agree with its tests. Saturates instead of overflowing; NaN gives 0. */
	inline int RoundToInt(double V)
	{
		if (!(V == V)) return 0;
		if (V >= 2147483647.0) return 2147483647;
		if (V <= -2147483648.0) return -2147483647 - 1;
		return static_cast<int>(std::nearbyint(V));
	}
	inline double Min(double A, double B) { return A < B ? A : B; }
	inline double Max(double A, double B) { return A > B ? A : B; }
	inline double MoveTowards(double Current, double Target, double MaxDelta)
	{
		if (std::fabs(Target - Current) <= MaxDelta) return Target;
		return Current + Sign(Target - Current) * MaxDelta;
	}
	inline double DegToRad(double D) { return D * (Pi / 180.0); }
	inline double RadToDeg(double R) { return R * (180.0 / Pi); }
	/** Angle difference A - B wrapped to [-Pi, Pi]. */
	inline double AngleDelta(double A, double B)
	{
		double D = std::fmod(A - B, 2.0 * Pi);
		if (D > Pi) D -= 2.0 * Pi;
		if (D < -Pi) D += 2.0 * Pi;
		return D;
	}

	struct Vec2
	{
		double X = 0.0, Y = 0.0;
		Vec2() = default;
		Vec2(double InX, double InY) : X(InX), Y(InY) {}
		Vec2 operator+(const Vec2& O) const { return Vec2(X + O.X, Y + O.Y); }
		Vec2 operator-(const Vec2& O) const { return Vec2(X - O.X, Y - O.Y); }
		Vec2 operator*(double S) const { return Vec2(X * S, Y * S); }
		double Dot(const Vec2& O) const { return X * O.X + Y * O.Y; }
		double Cross(const Vec2& O) const { return X * O.Y - Y * O.X; }
		double Length() const { return std::sqrt(X * X + Y * Y); }
		double LengthSq() const { return X * X + Y * Y; }
		Vec2 Normalized() const { const double L = Length(); return L > 1e-12 ? Vec2(X / L, Y / L) : Vec2(1.0, 0.0); }
		/** Left of this direction, in the x east / y south frame (facing east the left hand points north, y -1). */
		Vec2 Left() const { return Vec2(Y, -X); }
		/** Right of this direction (facing east the right hand points south, y +1). */
		Vec2 Right() const { return Vec2(-Y, X); }
	};

	struct Vec3
	{
		double X = 0.0, Y = 0.0, Z = 0.0;
		Vec3() = default;
		Vec3(double InX, double InY, double InZ) : X(InX), Y(InY), Z(InZ) {}
		Vec3 operator+(const Vec3& O) const { return Vec3(X + O.X, Y + O.Y, Z + O.Z); }
		Vec3 operator-(const Vec3& O) const { return Vec3(X - O.X, Y - O.Y, Z - O.Z); }
		Vec3 operator*(double S) const { return Vec3(X * S, Y * S, Z * S); }
		Vec2 XY() const { return Vec2(X, Y); }
		double Length() const { return std::sqrt(X * X + Y * Y + Z * Z); }
	};

	/** Heading of a direction: atan2(dy, dx); grows when the road turns right (clockwise on the map). */
	inline double HeadingOf(const Vec2& Dir) { return std::atan2(Dir.Y, Dir.X); }
	inline Vec2 DirOfHeading(double Hdg) { return Vec2(std::cos(Hdg), std::sin(Hdg)); }
}
