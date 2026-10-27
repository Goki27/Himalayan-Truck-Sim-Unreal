// The look of the mini map: palette and widths of the roads, clipping to the rectangular panel, the scale bar, the chevrons along the route, the smooth heading, the tilt. Plain C++ (no Unreal), tests in
// Tests/VehicleCore/Test_MapStyle.cpp. Producer 2026-10-27: "easy but not attractive": ETS2 / GPS-like, a dark rounded panel, roads with casing, highways orange and thick, the route a bright line with arrows.
#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "Vehicle/Core/HtsVehCluster.h"

namespace HtsVeh
{
	namespace MapStyle
	{
		using Cluster::P2;

		struct Rgb { double R = 0, G = 0, B = 0; };
		struct RoadLook { Rgb Fill; Rgb Casing; double WidthScale = 1.0; bool bCasing = false; };

		/** The look of a road class (0 = highway ... 5 = track): highways orange with a dark casing, main roads light grey with a casing, small roads thin grey without one. A class out of range gets the smallest look. */
		inline RoadLook RoadLookFor(int Cls)
		{
			static const RoadLook Table[6] = {
				{ Rgb{ 1.00, 0.62, 0.10 }, Rgb{ 0.45, 0.22, 0.04 }, 1.00, true },
				{ Rgb{ 1.00, 0.62, 0.10 }, Rgb{ 0.45, 0.22, 0.04 }, 0.95, true },
				{ Rgb{ 0.70, 0.72, 0.76 }, Rgb{ 0.16, 0.17, 0.20 }, 0.70, true },
				{ Rgb{ 0.70, 0.72, 0.76 }, Rgb{ 0.16, 0.17, 0.20 }, 0.62, true },
				{ Rgb{ 0.42, 0.44, 0.48 }, Rgb{ 0.10, 0.10, 0.12 }, 0.45, false },
				{ Rgb{ 0.42, 0.44, 0.48 }, Rgb{ 0.10, 0.10, 0.12 }, 0.40, false } };
			return Table[Cls < 0 ? 0 : (Cls > 5 ? 5 : Cls)];
		}

		/** The job route: bright cyan with a dark teal casing, brighter than any road. */
		inline Rgb RouteColour() { return Rgb{ 0.10, 0.92, 1.00 }; }
		inline Rgb RouteCasing() { return Rgb{ 0.00, 0.28, 0.38 }; }

		/** The part of the segment AB inside the rectangle (X0, Y0)-(X1, Y1) (Liang-Barsky); false when none, for an empty rectangle or for numbers that are not finite. */
		inline bool ClipToRect(const P2& A, const P2& B, double X0, double Y0, double X1, double Y1, P2& OutA, P2& OutB)
		{
			for (double V : { A.X, A.Y, B.X, B.Y, X0, Y0, X1, Y1 }) if (!std::isfinite(V)) return false;
			if (!(X1 > X0) || !(Y1 > Y0)) return false;
			const double Dx = B.X - A.X, Dy = B.Y - A.Y;
			double T0 = 0.0, T1 = 1.0;
			const double P[4] = { -Dx, Dx, -Dy, Dy };
			const double Q[4] = { A.X - X0, X1 - A.X, A.Y - Y0, Y1 - A.Y };
			for (int I = 0; I < 4; ++I)
			{
				if (P[I] == 0.0) { if (Q[I] < 0.0) return false; continue; }
				const double T = Q[I] / P[I];
				if (P[I] < 0.0) { if (T > T1) return false; T0 = std::max(T0, T); }
				else { if (T < T0) return false; T1 = std::min(T1, T); }
			}
			OutA = P2{ A.X + T0 * Dx, A.Y + T0 * Dy };
			OutB = P2{ A.X + T1 * Dx, A.Y + T1 * Dy };
			return true;
		}

		struct ScaleBar { double LengthM = 0.0; double Px = 0.0; std::string Label; };

		/** The scale bar: the longest round length (1, 2, 5, 10 ... 50 000 m) that is at most MaxPx wide at PxPerM pixels per metre. No bar (length 0) for numbers that are not usable. */
		inline ScaleBar ScaleBarFor(double PxPerM, double MaxPx)
		{
			ScaleBar B;
			if (!std::isfinite(PxPerM) || !std::isfinite(MaxPx) || !(PxPerM > 0.0) || !(MaxPx > 0.0)) return B;
			static const double Steps[] = { 1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000 };
			double Best = 0.0;
			for (const double S : Steps) if (S * PxPerM <= MaxPx) Best = S;
			if (Best <= 0.0) return B;
			B.LengthM = Best;
			B.Px = Best * PxPerM;
			B.Label = Best >= 1000.0 ? std::to_string(static_cast<int>(Best / 1000.0)) + " km" : std::to_string(static_cast<int>(Best)) + " m";
			return B;
		}

		struct Chevron { double X = 0, Y = 0, AngleRad = 0; };

		/** Arrow chevrons along a route polyline (screen px): one every SpacingPx, the first at Phase (wrapped into one spacing: a changing phase makes them flow), pointing the way of the segment they sit on
		 *  (atan2 of the screen direction); at most MaxCount. A route with fewer than two points, zero length or a point that is not a number gives none. */
		inline std::vector<Chevron> ChevronsAlong(const std::vector<P2>& Pts, double SpacingPx, double Phase, int MaxCount)
		{
			std::vector<Chevron> Out;
			if (Pts.size() < 2 || !std::isfinite(SpacingPx) || !(SpacingPx > 0.0) || !std::isfinite(Phase) || MaxCount < 1) return Out;
			for (const P2& P : Pts) if (!std::isfinite(P.X) || !std::isfinite(P.Y)) return Out;
			double Next = std::fmod(Phase, SpacingPx);
			if (Next < 0.0) Next += SpacingPx;
			double Start = 0.0;                                           // the arc length at the start of the current segment
			for (size_t I = 1; I < Pts.size(); ++I)
			{
				const double Dx = Pts[I].X - Pts[I - 1].X, Dy = Pts[I].Y - Pts[I - 1].Y;
				const double Len = std::sqrt(Dx * Dx + Dy * Dy);
				if (!(Len > 1e-9)) continue;
				const double Ang = std::atan2(Dy, Dx);
				while (Next <= Start + Len + 1e-9 && static_cast<int>(Out.size()) < MaxCount)
				{
					const double T = std::min(1.0, std::max(0.0, (Next - Start) / Len));
					Out.push_back(Chevron{ Pts[I - 1].X + Dx * T, Pts[I - 1].Y + Dy * T, Ang });
					Next += SpacingPx;
				}
				Start += Len;
				if (static_cast<int>(Out.size()) >= MaxCount) break;
			}
			return Out;
		}

		/** The heading the map turns to: an exponential follower (0.12 s) of the truck's heading, the short way round the circle, exact for any frame time. */
		class HeadingFilter
		{
		public:
			void Reset(double Deg) { if (std::isfinite(Deg)) H = Norm(Deg); }
			double Update(double TargetDeg, double Dt)
			{
				if (!std::isfinite(TargetDeg) || !std::isfinite(Dt) || !(Dt > 0.0)) return H;
				if (Dt > 0.25) Dt = 0.25;
				double D = std::fmod(TargetDeg - H, 360.0);
				if (D > 180.0) D -= 360.0;
				if (D < -180.0) D += 360.0;
				H = Norm(H + D * (1.0 - std::exp(-Dt / 0.12)));
				return H;
			}
			double Value() const { return H; }
		private:
			static double Norm(double Deg) { double R = std::fmod(Deg, 360.0); if (R < 0.0) R += 360.0; return R >= 360.0 ? 0.0 : R; }
			double H = 0.0;
		};

		/** The optional 3D tilt: the screen y of a map point squashed toward the vehicle's y (CyPx): the far ahead is closer, like a camera looking down at an angle. */
		inline double TiltY(double YPx, double CyPx, double Factor) { return CyPx + (YPx - CyPx) * Factor; }
		inline double TiltFactor(bool bOn) { return bOn ? 0.72 : 1.0; }
	}
}
