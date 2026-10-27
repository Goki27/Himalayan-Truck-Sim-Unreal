#pragma once

// PassingPlaces: where two vehicles can get past each other on a road, from the road's own width (lanes, shoulders, lay-bys) plus
// the drivable ground beside it. One per Road, built with it. Everything is in road coordinates (s along, d sideways, positive to
// the road's right). It answers:
//   - how far from the centre line a wheel may go on each side at s (on a cliff side only the road itself counts),
//   - the same for a rigid body of some length (the narrowest point along it: a vehicle cannot use a widening its tail is not in
//     yet) - sliding-window minima cached per body length, so every query is one array read,
//   - whether a vehicle standing at s leaves room for another to pass (SpotFits),
//   - the sideways line a vehicle should hold to leave the most room, on the road or partly onto the verge.
// The caches are filled lazily: one thread at a time per object.

#include "HtsRoad.h"

#include <unordered_map>

namespace Hts
{
	struct PassingPlacesConfig
	{
		/** Usable width of the shoulder beside the lanes, each side (the first usable part of a ragged shoulder: 0.4 of 0.8 m in the first brain). */
		double ShoulderUsable = 0.32;
		/** How much verge counts beyond a drop: nothing by default. */
		double CliffVerge = 0.0;
		/** The most of the road graph's usable verge (vl/vr) that counts as a place to yield or pass, metres beyond the lay-by; a lay-by always counts in
		 *  full. Unlimited by default (the verge map is trusted); the game sets 0 (D75: the drawn verges are bushes 0.45 m below the road, a vehicle
		 *  sent there stood tilted 20 degrees). */
		double VergeUsableMax = Unlimited;
	};

	class PassingPlaces
	{
	public:
		PassingPlaces(const Road& InRoad, const PassingPlacesConfig& InConfig = PassingPlacesConfig());

		const Road& GetRoad() const { return *RoadPtr; }
		double Spacing() const { return RoadPtr->Spacing(); }

		/** My left-hand limit when driving dir (+1 with the road: the road's left; -1: the road's right): the road itself, lay-by included, no verge. */
		double RoadLimit(double S, int Dir) const { return Dir > 0 ? RoadLeft[At(S)] : RoadRight[At(S)]; }
		/** The same including the usable verge (a cliff side counts only CliffVerge of it). */
		double Limit(double S, int Dir) const { return Dir > 0 ? LimitLeft[At(S)] : LimitRight[At(S)]; }
		bool Cliff(double S, int Dir) const { return (Dir > 0 ? CliffLeft[At(S)] : CliffRight[At(S)]) != 0; }
		/** The lane itself with its usable shoulder, without lay-by or verge: the normal driving line's edge. */
		double LaneLimit(double S) const { return Lane[At(S)]; }
		/** Everything usable edge to edge at s, verge included. */
		double Width(double S) const { return LimitLeft[At(S)] + LimitRight[At(S)]; }
		double RoadWidth(double S) const { return RoadLeft[At(S)] + RoadRight[At(S)]; }

		/** Left-hand limit for a rigid body of half length HalfLen centred at s, driving Dir. */
		double LimitBody(double S, int Dir, double HalfLen) const;
		double LaneLimitBody(double S, double HalfLen) const;
		/** Smallest left-hand limit for a vehicle driving Dir over a stretch. */
		double MinLimit(double Sa, double Sb, int Dir) const;
		/** Narrowest usable width over a stretch; with Body > 0 each side's limit is the minimum along a body of that length. */
		double MinWidth(double Sa, double Sb, double Body = 0.0) const;
		/** Extra width two long bodies take side by side on a bend (an 11 m bus beside a truck on a 12 m hairpin: 1.5 m). */
		double Sweep(double X, double Body) const;
		/**
		 * Room for the passer to get past a vehicle that stops at s facing Dir: Need metres edge to edge for every position of the
		 * passer's centre while the two are alongside. Both are rigid. ActualTuck (NaN = the stopped vehicle tucks to the limit) is
		 * the outer edge of a vehicle that cannot be moved, such as the player's.
		 */
		bool SpotFits(double S, int Dir, double HalfLen, double PasserHalfLen, double Need, double LeadIn = 6.0, double ActualTuck = NoValue) const;
		/** Centre line (d) for a vehicle driving Dir with its left side Margin inside the lane edge, pushed Onto metres out into a lay-by or verge (clamped to what is there). */
		double EdgeD(double S, int Dir, double HalfWidth, double Onto = 0.0, double Margin = 0.15, double HalfLen = 0.0) const;
		/** Summary for logs: how much of the road lets a truck and a car pass (4.8 m) and in how many separate places. */
		std::string Stats() const;

		// raw arrays by sample (read-only)
		const std::vector<double>& RoadLeftArray() const { return RoadLeft; }
		const std::vector<double>& RoadRightArray() const { return RoadRight; }
		const std::vector<double>& LimitLeftArray() const { return LimitLeft; }
		const std::vector<double>& LimitRightArray() const { return LimitRight; }

	private:
		using Cache = std::unordered_map<int, std::vector<double>>;
		int At(double S) const { return RoadPtr->Index(S); }
		int Bucket(double HalfLen) const;
		const std::vector<double>& Cached(Cache& Map, int K, const std::vector<double>& Src) const;

		const Road* RoadPtr;
		PassingPlacesConfig Config;
		std::vector<double> RoadLeft, RoadRight, LimitLeft, LimitRight, Lane;
		std::vector<uint8_t> CliffLeft, CliffRight;
		mutable Cache LeftMin, RightMin, LaneMin;
	};

	/** Sliding-window minimum: Out[i] = min of Src over [i - K, i + K], clamped to the array. */
	std::vector<double> SlidingMin(const std::vector<double>& Src, int K);
}
