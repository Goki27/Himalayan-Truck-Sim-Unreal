#pragma once

// Synthetic roads for the tests, built like the road builder of the first brain's self-test: a straight road along +x (s is x),
// a constant half width, lay-bys on the road's left, verges and cliffs given by functions of s. A Road and the PassingPlaces made
// from it live together, so the pointer between them stays valid.

#include "HtsPassingPlaces.h"
#include "HtsRoad.h"

#include <functional>
#include <memory>

namespace HtsTestUtil
{
	using namespace Hts;

	struct VergeAt
	{
		double L = 0.0, R = 0.0;
		bool DL = false, DR = false;
	};

	struct TestRoad
	{
		Road TheRoad;
		PassingPlaces Places;

		TestRoad(RoadSamples Samples, const PassingPlacesConfig& Config) : TheRoad(std::move(Samples)), Places(TheRoad, Config) {}
		TestRoad(const TestRoad&) = delete;
		TestRoad& operator=(const TestRoad&) = delete;
	};

	/**
	 * A straight road of the given length (2 m spacing), constant half width Hw, climbing with Grade. Bay(s) is the lay-by width on the
	 * road's left, Verge(s) the usable ground beyond the lane edge on each side as the first brain's verge map gave it (it counts the
	 * lay-by too, so the part beyond the lay-by is what is left after taking the bay off the left value) and whether it ends in a drop.
	 */
	inline std::unique_ptr<TestRoad> MakeRoadFn(double Length, const std::function<double(double)>& HwAt, double Grade = 0.0, const std::function<double(double)>& Bay = nullptr,
		const std::function<VergeAt(double)>& Verge = nullptr, const PassingPlacesConfig& Config = PassingPlacesConfig())
	{
		RoadSamples S;
		S.Spacing = 2.0;
		const int N = RoundToInt(Length / 2.0) + 1;
		for (int I = 0; I < N; ++I)
		{
			const double Sd = I * 2.0;
			S.Points.push_back(Vec3(Sd, 0.0, Sd * Grade));
			S.LaneHalfWidth.push_back(HwAt(Sd));
			S.Flags.push_back(RoadFlag::None);
		}
		if (Bay)
		{
			S.BayLeft.resize(static_cast<size_t>(N));
			for (int I = 0; I < N; ++I) S.BayLeft[static_cast<size_t>(I)] = Bay(I * 2.0);
		}
		if (Verge)
		{
			S.VergeLeft.resize(static_cast<size_t>(N));
			S.VergeRight.resize(static_cast<size_t>(N));
			S.DropLeft.resize(static_cast<size_t>(N));
			S.DropRight.resize(static_cast<size_t>(N));
			for (int I = 0; I < N; ++I)
			{
				const size_t K = static_cast<size_t>(I);
				const VergeAt V = Verge(I * 2.0);
				const double Bay0 = Bay ? Bay(I * 2.0) : 0.0;
				S.VergeLeft[K] = Max(0.0, V.L - Bay0);
				S.VergeRight[K] = Max(0.0, V.R);
				S.DropLeft[K] = V.DL ? 1 : 0;
				S.DropRight[K] = V.DR ? 1 : 0;
			}
		}
		return std::make_unique<TestRoad>(std::move(S), Config);
	}

	/** The same with one constant half width. */
	inline std::unique_ptr<TestRoad> MakeRoad(double Length, double Hw, double Grade = 0.0, const std::function<double(double)>& Bay = nullptr,
		const std::function<VergeAt(double)>& Verge = nullptr, const PassingPlacesConfig& Config = PassingPlacesConfig())
	{
		return MakeRoadFn(Length, [Hw](double) { return Hw; }, Grade, Bay, Verge, Config);
	}

	/** A straight run, then an arc turning right (positive sweep) or left (negative), then a straight run again; 2 m spacing, constant half width. */
	inline std::unique_ptr<TestRoad> MakeBendRoad(double StraightBefore, double Radius, double Sweep, double StraightAfter, double Hw, bool bDeriveHairpins = true,
		const PassingPlacesConfig& Config = PassingPlacesConfig())
	{
		RoadSamples S;
		S.Spacing = 2.0;
		S.bDeriveHairpins = bDeriveHairpins;
		Vec2 P(0.0, 0.0);
		double Heading = 0.0;
		auto Push = [&]()
		{
			S.Points.push_back(Vec3(P.X, P.Y, 0.0));
			S.LaneHalfWidth.push_back(Hw);
		};
		const int Nb = RoundToInt(StraightBefore / 2.0);
		for (int I = 0; I < Nb; ++I)
		{
			Push();
			P = P + DirOfHeading(Heading) * 2.0;
		}
		const double Len = std::fabs(Sweep) * Radius;
		const int Na = static_cast<int>(Len / 2.0);
		const double Turn = (Sweep >= 0.0 ? 1.0 : -1.0) * 2.0 / Radius;
		for (int I = 0; I < Na; ++I)
		{
			Push();
			// advance 2 m along the arc: the chord leaves at the mean heading of the step
			const double H1 = Heading + Turn;
			P = P + DirOfHeading((Heading + H1) * 0.5) * 2.0;
			Heading = H1;
		}
		const int Nc = RoundToInt(StraightAfter / 2.0) + 1;
		for (int I = 0; I < Nc; ++I)
		{
			Push();
			P = P + DirOfHeading(Heading) * 2.0;
		}
		return std::make_unique<TestRoad>(std::move(S), Config);
	}

	struct BayRange
	{
		double From, To, W;
	};

	inline std::function<double(double)> Bays(std::vector<BayRange> List)
	{
		return [List](double S)
		{
			for (const BayRange& B : List)
				if (S >= B.From && S <= B.To) return B.W;
			return 0.0;
		};
	}
}
