// The cab mirrors: where the tile of a mirror goes on the screen and how often each is rendered. Plain C++ (no Unreal), tests in Tests/VehicleCore/Test_Mirrors.cpp. The pawn places one scene capture at each
// mirror of the model; the HUD draws the render target over the projected glass, flipped (a mirror image).
#pragma once

#include <algorithm>
#include <cmath>

namespace HtsVeh
{
	namespace Mirrors
	{
		constexpr int Width = 320, Height = 192;      // render target of one mirror (px): small, the mirror is a small part of the picture
		constexpr double FovDeg = 45.0;               // what a flat side mirror shows
		constexpr double OutwardDeg = 22.0;           // the camera looks this far outward from straight back: the field (45 degrees) then ends at the truck's own side, no body in the tile (the first filmed tiles at 8 degrees were 55 % dark body)
		constexpr double CaptureOffsetM = 0.4;        // and sits this far outward of the housing centre ...
		constexpr double CapturePitchDeg = -3.0;      // ... a little down: the road, not the sky
		constexpr double RateHz = 20.0;               // each visible mirror is rendered this often
		constexpr double InsetFraction = 0.12;        // the glass is this much smaller than the projected housing on every side
		constexpr double MinSidePx = 24.0;            // a mirror smaller than this on the screen is not drawn or rendered
		constexpr double MaxScreenShare = 0.4;        // a "mirror" wider than this share of the screen is the eye inside the housing

		struct Pt { double X = 0, Y = 0; };
		struct Rect { double X0 = 0, Y0 = 0, X1 = 0, Y1 = 0; };

		/** The tile of a mirror from the projected corners of its model (screen px; NaN = behind the camera): the box of the points, inset, clipped to the screen. False when there is nothing to draw. */
		inline bool TileFor(const Pt* P, int N, double ScreenW, double ScreenH, Rect& Out)
		{
			if (!P || N < 1 || !(ScreenW > 1.0) || !(ScreenH > 1.0)) return false;
			double X0 = 1e30, Y0 = 1e30, X1 = -1e30, Y1 = -1e30;
			for (int I = 0; I < N; ++I)
			{
				if (!std::isfinite(P[I].X) || !std::isfinite(P[I].Y)) return false;
				X0 = std::min(X0, P[I].X); X1 = std::max(X1, P[I].X); Y0 = std::min(Y0, P[I].Y); Y1 = std::max(Y1, P[I].Y);
			}
			const double W = X1 - X0, H = Y1 - Y0;
			if (W > MaxScreenShare * ScreenW || H > MaxScreenShare * ScreenH * 1.5) return false;
			X0 += W * InsetFraction; X1 -= W * InsetFraction; Y0 += H * InsetFraction; Y1 -= H * InsetFraction;
			X0 = std::max(X0, 0.0); Y0 = std::max(Y0, 0.0); X1 = std::min(X1, ScreenW); Y1 = std::min(Y1, ScreenH);
			if (X1 - X0 < MinSidePx || Y1 - Y0 < MinSidePx) return false;
			Out = Rect{ X0, Y0, X1, Y1 };
			return true;
		}

		constexpr double DockWidthShare = 0.16;       // a docked tile is this share of the screen width (at most 24 % of its height) ...
		constexpr double DockMarginShare = 0.012;     // ... this far from its side edge ...
		constexpr double DockTopShare = 0.46;         // ... with its top at this share of the height: below the cargo panel, above the mini map and the key help

		/** The tile a mirror gets when its model is not in the picture (the cab view at the default 89 degrees looks straight ahead: the housings are outside it): at the left or right edge, in the shape of the
		 *  render target. False for a screen that is not a size or too small for a MinSidePx mirror. */
		inline bool DockedTile(bool bLeft, double ScreenW, double ScreenH, Rect& Out)
		{
			if (!std::isfinite(ScreenW) || !std::isfinite(ScreenH) || !(ScreenW > 1.0) || !(ScreenH > 1.0)) return false;
			double W = ScreenW * DockWidthShare, H = W * Height / Width;
			if (H > 0.24 * ScreenH) { H = 0.24 * ScreenH; W = H * Width / Height; }
			if (W < MinSidePx || H < MinSidePx) return false;
			const double X0 = bLeft ? ScreenW * DockMarginShare : ScreenW - ScreenW * DockMarginShare - W, Y0 = ScreenH * DockTopShare;
			Out = Rect{ X0, Y0, X0 + W, Y0 + H };
			return true;
		}

		/** The lateral place of a capture camera relative to its housing, vehicle Y (right positive): outward, left = -Y. */
		inline double CaptureOffsetY(bool bLeft) { return bLeft ? -CaptureOffsetM : CaptureOffsetM; }

		/** The share (0 .. 1) of the horizontal field a flat body side fills, for a camera that looks OutwardDeg outward of straight back with a field of FovDeg, LateralM from the side of a body that is BodyLengthM
		 *  long behind it: the rays that turn inward by an angle whose tangent is at least LateralM / BodyLengthM hit the body before its end. 0 for bad numbers. */
		inline double BodyShareOfView(double OutwardDeg_, double FovDeg_, double LateralM, double BodyLengthM)
		{
			if (!std::isfinite(OutwardDeg_) || !std::isfinite(FovDeg_) || !std::isfinite(LateralM) || !std::isfinite(BodyLengthM) || !(FovDeg_ > 0.0) || !(BodyLengthM > 0.0) || LateralM < 0.0) return 0.0;
			const double Rad = 180.0 / 3.14159265358979323846;
			const double InnerEdge = 0.5 * FovDeg_ - OutwardDeg_;                         // how far the field reaches toward the body, degrees
			const double Hit = std::atan(LateralM / BodyLengthM) * Rad;                   // where the body's end is, degrees
			return std::clamp((InnerEdge - Hit) / FovDeg_, 0.0, 1.0);
		}

		/** The yaw (degrees, in the vehicle's frame) a mirror's capture camera looks: back, turned outward. */
		inline double LookYawDeg(bool bLeft) { return bLeft ? 180.0 - OutwardDeg : -180.0 + OutwardDeg; }

		/** Which mirror to render this frame (-1: none): the visible one that has waited longest, when it has waited 1 / RateHz; one a frame at most. A mirror that was hidden is rendered at once when it shows. */
		class Scheduler
		{
		public:
			int Next(double Dt, const bool* Visible, int N)
			{
				if (!std::isfinite(Dt) || !(Dt > 0.0) || !Visible || N < 1) return -1;
				if (N > Max) N = Max;
				if (Dt > 0.25) Dt = 0.25;
				int Best = -1;
				for (int I = 0; I < N; ++I)
				{
					Age[I] = std::min(Age[I] + Dt, 2.0 / RateHz);          // a long wait never queues more than two renders
					if (Visible[I] && Age[I] >= 1.0 / RateHz && (Best < 0 || Age[I] > Age[Best])) Best = I;
				}
				if (Best >= 0) Age[Best] -= 1.0 / RateHz;               // the remainder is kept: the rate holds at any frame time
				return Best;
			}
		private:
			static constexpr int Max = 4;
			double Age[Max] = { 1.0, 1.0, 1.0, 1.0 };
		};
	}
}
