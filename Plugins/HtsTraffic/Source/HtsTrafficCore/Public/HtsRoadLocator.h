#pragma once

// RoadLocator: turns a world position (the player's truck) into road coordinates, so TrafficWorld::SetPlayer can be given a Body.
// The network has no spatial lookup of its own (the spawn planner keeps a private sample grid), and the traffic needs the player's
// body on the road the truck is on every frame: a coarse grid of road samples finds the few roads near a point, Road::Project does
// the exact work on them. Graph roads and junction paths both count, so a truck inside a junction is on its connector.

#include "HtsDriver.h"
#include "HtsNetwork.h"

#include <unordered_map>

namespace Hts
{
	struct RoadLocation
	{
		int Road = -1;
		double S = 0.0;
		double D = 0.0; // positive to the right of the road's own direction
	};

	class RoadLocator
	{
	public:
		/** Indexes every road and junction path of the network (the network must outlive the locator). */
		HTSTRAFFICCORE_API void Build(const Network& InNet);

		/** The road whose surface holds P (horizontal position, Height = the truck's ground contact, so a road above or below is not taken):
		 *  within the road's half width plus Verge sideways, within HeightTolerance vertically, and not beyond a road end. The nearest edge
		 *  wins; on a tie HintRoad (the road it was on last frame) does. Forward (the way the truck faces; not finite: none): a junction path
		 *  runs one way, and one that runs against it counts WrongWayEdge metres further off (D79: the truck stood on the oncoming path).
		 *  False when the point is on no road. */
		HTSTRAFFICCORE_API bool Locate(const Vec2& P, double Height, int HintRoad, RoadLocation& Out, const Vec2& Forward = Vec2(NoValue, NoValue)) const;

		/** The player's Body for a box of HalfLen x HalfWidth (metres) centred at P, facing Forward, moving with Velocity. Dir is the way it
		 *  faces along the road (a reversing truck keeps its facing, VAlong goes negative); the half sizes are those of the box's footprint
		 *  along and across the road, so a truck turned across the lane takes the room it really takes. False when the truck is on no road. */
		HTSTRAFFICCORE_API bool MakePlayerBody(const Vec2& P, double Height, const Vec2& Forward, const Vec2& Velocity, double HalfLen, double HalfWidth, int HintRoad, Body& Out) const;
		/** The same truck as two Bodies, its front and rear halves, each on the road under it with its own s, d and yaw: on a bend each half
		 *  lies along the road, where one straight box turned against the tangent at its middle (plus its bend swing) made a 9.6 m truck 5-10.5 m
		 *  wide in a hairpin (D79: a wall across both lanes). Out: the halves found on a road, the front first; returns how many (0..2). */
		HTSTRAFFICCORE_API int MakePlayerParts(const Vec2& P, double Height, const Vec2& Forward, const Vec2& Velocity, double HalfLen, double HalfWidth, int HintRoad, std::vector<Body>& Out) const;
		/** One Body covering the parts, for a core that takes one player Body: their s / d cover on the first part's road (a part on another
		 *  road is taken onto it by its centre). False without parts. */
		HTSTRAFFICCORE_API bool MergePlayerParts(const std::vector<Body>& Parts, Body& Out) const;

		double Verge = 3.0;
		double HeightTolerance = 3.0;
		double WrongWayEdge = 3.0;

		size_t CellCount() const { return Grid.size(); }

	private:
		static constexpr double CellSize = 48.0;
		static constexpr double SampleStep = 8.0;
		static constexpr double QueryReach = 20.0; // a road centre line at most this far from P puts a sample in a cell the query visits
		static int64_t CellKey(int64_t Cx, int64_t Cy) { return Cx * 1000003 + Cy; }

		const Network* Net = nullptr;
		std::unordered_map<int64_t, std::vector<int>> Grid; // cell -> roads with a sample in it
	};
}
