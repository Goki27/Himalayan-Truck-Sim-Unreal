// Budget for the loose pieces of broken props (Docs/DESTRUCTION_PLAN.md step 4). Plain C++: the engine glue asks Wants() before it simulates a piece, hands every piece to Add() and retires
// the ids that come back (oldest first when the world holds too many, and every piece after its lifetime). The numbers (max pieces, lifetime, simulate range) are DESIGN VALUES until measured
// on the laptop (Docs/PERFORMANCE.md).
#pragma once

#include <deque>
#include <vector>

namespace HtsDebris
{
	class Budget
	{
	public:
		Budget(int MaxPieces, double LifetimeS, double SimulateRangeM = 150.0);
		int Max() const { return MaxPieces; }
		double LifetimeS() const { return Lifetime; }
		size_t Alive() const { return Pieces.size(); }
		bool Wants(double DistanceM) const;
		/** Registers a piece born at NowS; returns the ids that must be retired now (oldest first). */
		std::vector<int> Add(int Id, double NowS, double DistanceM);
		/** Ids whose lifetime is over at NowS. */
		std::vector<int> Expire(double NowS);

	private:
		struct Item { int Id; double Born; };
		int MaxPieces; double Lifetime, Range;
		std::deque<Item> Pieces;                 // oldest at the front
	};
}
