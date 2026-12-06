#include "World/Core/HtsDebris.h"

#include <cmath>

namespace HtsDebris
{
	Budget::Budget(int MaxP, double LifeS, double RangeM)
		: MaxPieces(MaxP >= 1 ? MaxP : 64), Lifetime(std::isfinite(LifeS) && LifeS > 0.0 ? LifeS : 30.0), Range(std::isfinite(RangeM) && RangeM > 0.0 ? RangeM : 150.0) {}

	bool Budget::Wants(double DistanceM) const { return std::isfinite(DistanceM) && DistanceM >= 0.0 && DistanceM <= Range; }

	std::vector<int> Budget::Add(int Id, double NowS, double DistanceM)
	{
		std::vector<int> Gone;
		if (!Wants(DistanceM)) { Gone.push_back(Id); return Gone; }   // too far: retired at birth, the glue shows it static or not at all
		Pieces.push_back({ Id, std::isfinite(NowS) ? NowS : 0.0 });
		while (static_cast<int>(Pieces.size()) > MaxPieces) { Gone.push_back(Pieces.front().Id); Pieces.pop_front(); }
		return Gone;
	}

	std::vector<int> Budget::Expire(double NowS)
	{
		std::vector<int> Gone;
		if (!std::isfinite(NowS)) return Gone;
		while (!Pieces.empty() && NowS - Pieces.front().Born >= Lifetime) { Gone.push_back(Pieces.front().Id); Pieces.pop_front(); }
		return Gone;
	}
}
