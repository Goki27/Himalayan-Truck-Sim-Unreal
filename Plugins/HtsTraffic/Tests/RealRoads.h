#pragma once

// Synthetic roads at REAL widths for the Phase 3 tests, until the 1:1 Almora corridor exists: straights and arcs chained at 1 m spacing, a width
// function, separately recorded passing bays (IRC:73: about 3.75 m wide, 30 m long), a constant or piecewise grade, drops and structures.
// Nothing here widens anything: a test states the width it drives on, and Scenario captures read it back from the Road.

#include "HtsManoeuvre.h"

#include <functional>
#include <vector>

namespace HtsTestUtil
{
	using namespace Hts;

	struct Piece
	{
		double Length = 0.0;     // straight length, or arc length when Radius > 0
		double Radius = 0.0;     // 0 = straight
		bool bRight = true;      // arc turns right (heading grows)
	};

	struct Bay
	{
		double S0 = 0.0, S1 = 0.0;
		int Side = -1;           // -1 on the road's left, +1 right
		double Width = 3.75;     // IRC:73 passing place width (beyond the carriageway)
		double Taper = 25.0;     // the bay widens over this length before S0 and narrows over it after S1 (IRC:73: tapers of 20 and 30 m)
	};

	/** Width WIn on [S0, S1], WOut beyond, linear over T metres each side: real roads change width gradually. */
	inline double Taper(double S, double S0, double S1, double WIn, double WOut, double T = 15.0)
	{
		if (S >= S0 && S <= S1) return WIn;
		const double Out = S < S0 ? S0 - S : S - S1;
		return Out >= T ? WOut : WIn + (WOut - WIn) * Out / T;
	}

	struct RealRoad
	{
		std::vector<Piece> Pieces;
		std::function<double(double)> Width = [](double) { return 3.5; }; // carriageway width at s
		std::function<double(double)> Height = [](double) { return 0.0; };
		std::vector<Bay> Bays;
		bool bDropLeft = false, bDropRight = false;
		double S0Structure = -1.0, S1Structure = -1.0; // one-vehicle bridge/tunnel stretch
		double Spacing = 1.0;

		RoadSamples Samples() const
		{
			RoadSamples Out;
			Out.Spacing = Spacing;
			Out.bDeriveHairpins = true; // bends of 20 m radius and less: no stopping (Reg 22)
			Vec2 P(0.0, 0.0);
			double H = 0.0, S = 0.0;
			auto Push = [&]()
			{
				Out.Points.push_back(Vec3(P.X, P.Y, Height(S)));
				Out.LaneHalfWidth.push_back(Width(S) * 0.5);
				double L = 0.0, R = 0.0;
				for (const Bay& B : Bays)
				{
					const double W = Taper(S, B.S0, B.S1, B.Width, 0.0, B.Taper);
					double& Side = B.Side < 0 ? L : R;
					Side = Side > W ? Side : W;
				}
				Out.BayLeft.push_back(L);
				Out.BayRight.push_back(R);
				Out.DropLeft.push_back(bDropLeft ? 1 : 0);
				Out.DropRight.push_back(bDropRight ? 1 : 0);
			};
			Push();
			for (const Piece& Pc : Pieces)
			{
				const int N = static_cast<int>(std::lround(Pc.Length / Spacing));
				for (int I = 0; I < N; ++I)
				{
					if (Pc.Radius > 0.0)
					{
						// exact chord step on the arc: advance half the turn, step Spacing (chord ~ arc at R >> 1 m), advance the other half
						const double Dh = (Pc.bRight ? 1.0 : -1.0) * Spacing / Pc.Radius;
						H += Dh * 0.5;
						P = P + DirOfHeading(H) * (2.0 * Pc.Radius * std::sin(Spacing / (2.0 * Pc.Radius)));
						H += Dh * 0.5;
					}
					else P = P + DirOfHeading(H) * Spacing;
					S += Spacing;
					Push();
				}
			}
			return Out;
		}

		std::vector<uint8_t> StructureMask(int Count) const
		{
			std::vector<uint8_t> M(static_cast<size_t>(Count), 0);
			for (int I = 0; I < Count; ++I)
			{
				const double S = I * Spacing;
				if (S >= S0Structure && S <= S1Structure) M[static_cast<size_t>(I)] = 1;
			}
			return M;
		}
	};
}
