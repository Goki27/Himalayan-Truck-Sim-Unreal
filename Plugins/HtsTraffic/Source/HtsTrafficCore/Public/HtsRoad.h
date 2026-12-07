#pragma once

// Road: what a driver knows about one road, precomputed once. Works in road coordinates: s = metres along the road (0 at the
// start), d = metres sideways from the centre line, positive to the RIGHT of the road's own direction. India drives on the LEFT,
// so a vehicle going with the road (dir +1) keeps to negative d, one going against it (dir -1) keeps to positive d.
// "Left" and "right" of a road always mean the road's own left and right (looking along increasing s); the road graph file uses
// the same sides but counts d positive to the left (see Docs/ROAD_GRAPH_SCHEMA.md), the conversion happens in MakeRoadSamples.
// Per sample: curvature, sight distance in each direction (how far a driver can see before a bend or crest hides the road), the
// width of the lanes, lay-bys, the usable verge beyond the road and whether the verge ends in a drop.

#include "HtsCoreTypes.h"
#include "HtsGraph.h"

namespace Hts
{
	/** Bit flags of a road sample. */
	namespace RoadFlag
	{
		constexpr uint8_t None = 0;
		constexpr uint8_t SingleLane = 1;
		constexpr uint8_t Damaged = 2;
		constexpr uint8_t Hairpin = 4;
		constexpr uint8_t Yard = 8;
		constexpr uint8_t Mud = 16;
		constexpr uint8_t RestStop = 32;
		constexpr uint8_t Junction = 64;
		constexpr uint8_t Shortcut = 128;
	}

	/** Everything a Road is built from, at uniform spacing. Empty arrays mean "none"; arrays of a wrong length are repaired by the Road. */
	struct RoadSamples
	{
		double Spacing = 2.0;
		std::vector<Vec3> Points;          // x east, y south, z up (height)
		std::vector<double> LaneHalfWidth; // half the width of the lanes (both directions together)
		std::vector<double> BayLeft;       // lay-by width beyond the lanes on the road's left
		std::vector<double> BayRight;      // ... on the road's right
		std::vector<double> VergeLeft;     // usable ground beyond the road's drivable edge, left (never counts a bay twice)
		std::vector<double> VergeRight;
		std::vector<uint8_t> DropLeft;     // the ground falls away beside the road on the left (a cliff): never drive there
		std::vector<uint8_t> DropRight;
		std::vector<uint8_t> Flags;        // RoadFlag bits
		std::vector<double> SightFwd;      // sight along increasing s; empty = computed from the points
		std::vector<double> SightBack;     // sight along decreasing s; empty = computed from the points
		/** Mark hairpins (a run of bend tighter than 20 m radius that turns by 70 degrees or more) in Flags from the geometry. */
		bool bDeriveHairpins = false;
	};

	/** A stretch where the road splits into booth lanes round an island (a toll plaza): drivers slow to SpeedMps, keep OffsetD from the centre line on their own side and do not overtake. */
	struct LaneZone
	{
		double S = 0.0;          // the middle of the zone
		double FullHalf = 12.0;  // fully in the booth lane this far each side of S
		double BlendHalf = 40.0; // the move out and back begins and ends this far from S
		double OffsetD = 2.95;
		double SpeedMps = 3.0;
	};

	class Road
	{
	public:
		static constexpr double MaxSight = 300.0;

		explicit Road(RoadSamples InSamples);

		/** True when the samples had to be repaired (wrong array lengths, fewer than two points, spacing not positive). */
		bool bRepaired() const { return bWasRepaired; }

		double Spacing() const { return Step; }
		int Count() const { return static_cast<int>(Pts.size()); }
		double Length() const { return Step * static_cast<double>(Count() - 1); }
		/** Toll plazas on this road; the world adds them. */
		std::vector<LaneZone> Zones;
		/** Where the road is closed (a barricade); traffic going that way stops before it. Defaults to the length. */
		double EndS = 0.0;
		/** Lanes in each direction over the road's WHOLE length (the road graph's own field is one count per road, not per
		 *  sample -- a lane that ends is a different, narrower road joined at a junction, not a mid-road change here).
		 *  1 unless the loader/a test sets it: every existing road keeps today's one-lane-each-way behaviour unchanged. */
		int LanesFwd = 1, LanesBwd = 1;
		int LanesInDir(int Dir) const { return Dir > 0 ? LanesFwd : LanesBwd; }

		// ---- by sample index
		const Vec3& PointAtIndex(int I) const { return Pts[static_cast<size_t>(ClampInt(I, 0, Count() - 1))]; }
		/** Unit direction of the road at a sample (horizontal): central difference of the neighbours. */
		Vec2 TangentAtIndex(int I) const;
		double HalfWidthAtIndex(int I) const { return Hw[static_cast<size_t>(ClampInt(I, 0, Count() - 1))]; }
		double BayLeftAtIndex(int I) const { return BayL[static_cast<size_t>(ClampInt(I, 0, Count() - 1))]; }
		double BayRightAtIndex(int I) const { return BayR[static_cast<size_t>(ClampInt(I, 0, Count() - 1))]; }
		double VergeLeftAtIndex(int I) const { return VergeL[static_cast<size_t>(ClampInt(I, 0, Count() - 1))]; }
		double VergeRightAtIndex(int I) const { return VergeR[static_cast<size_t>(ClampInt(I, 0, Count() - 1))]; }
		bool DropLeftAtIndex(int I) const { return DropL[static_cast<size_t>(ClampInt(I, 0, Count() - 1))] != 0; }
		bool DropRightAtIndex(int I) const { return DropR[static_cast<size_t>(ClampInt(I, 0, Count() - 1))] != 0; }

		// ---- by distance s
		int Index(double S) const { return ClampInt(RoundToInt(S / Step), 0, Count() - 1); }
		Vec3 Point(double S) const;
		/** Unit direction at s, horizontal, along the road's own direction; interpolated between the samples so a heading sweeps through a bend. */
		Vec2 Tangent(double S) const;
		Vec2 RightOf(double S) const { return Tangent(S).Right(); }
		double Curv(double S) const;
		/** World position of the point d metres to the right of the centre line at s (a hair above the road inside a lay-by). */
		Vec3 Pos(double S, double D) const;
		/** The same on the plane, and also for s before the start or beyond the end: there the road is carried on straight along its end direction. */
		Vec2 PosExtended(double S, double D) const;
		double HalfWidth(double S) const { return Hw[static_cast<size_t>(Index(S))]; }
		double BayLeftAt(double S) const { return BayL[static_cast<size_t>(Index(S))]; }
		double BayRightAt(double S) const { return BayR[static_cast<size_t>(Index(S))]; }
		uint8_t FlagsAt(double S) const { return Fl[static_cast<size_t>(Index(S))]; }
		bool SingleLane(double S) const { return (FlagsAt(S) & RoadFlag::SingleLane) != 0 || HalfWidth(S) < 3.0; }
		/** Signed curvature at s (1/m) when driving dir: positive turns right. */
		double Curvature(double S, int Dir) const { return Curv(S) * Dir; }
		double AbsCurvature(double S) const { return std::fabs(Curv(S)); }
		/** Metres of lane per metre of centre line at s, d metres right of the middle: below 1 on the inside of a bend, above 1 outside. */
		double LaneScale(double S, double D) const { return Clamp(1.0 - Curv(S) * D, 0.4, 1.8); }
		/** Real length of the line d metres right of the centre line between s0 and s1. */
		double LaneLength(double S0, double S1, double D) const;
		double Sight(double S, int Dir) const { return Dir > 0 ? SightF[static_cast<size_t>(Index(S))] : SightB[static_cast<size_t>(Index(S))]; }
		/** Rise per metre when driving in direction dir (positive is uphill), over an 8 m window. */
		double Grade(double S, int Dir) const;
		/** Usable width at s from edge to edge, including the shoulders and any lay-by on the left. */
		double UsableWidth(double S, double Shoulder) const { return 2.0 * HalfWidth(S) + BayLeftAt(S) + 2.0 * Shoulder * 0.4; }
		/** Road coordinates of a world position (horizontal): s clamped to the road, d positive to the right. */
		void Project(const Vec2& P, double& OutS, double& OutD) const;
		/** Index of the centre-line sample nearest to a horizontal position. */
		int NearestIndex(const Vec2& P) const;

		/** How far a driver at sample I can see towards Dir before a bend, crest or hillside hides the road (the geometric rule of the first brain). */
		double ComputeSight(int I, int Dir) const;

	private:
		void DeriveHairpinFlags();

		double Step = 2.0;
		bool bWasRepaired = false;
		std::vector<Vec3> Pts;
		std::vector<double> Hw, BayL, BayR, VergeL, VergeR, SightF, SightB, CurvAt;
		std::vector<uint8_t> DropL, DropR, Fl;
	};

	// ---- road from the road graph ---------------------------------------------------------------------------------------------------

	struct RoadFromGraphOptions
	{
		/** Target spacing of the uniform grid the traffic works on; the road gets between half this and this (the end points are kept). */
		double Spacing = 2.0;
		/** The centre line moved this far sideways (d: positive to the right of +s); the outer edges stay, so the lay-bys change by it (D76). */
		double LateralOffset = 0.0;
	};

	/** Resamples a graph road onto a uniform grid. Widths, verges and sight are taken as the narrowest or shortest of the stations a grid cell covers. */
	RoadSamples MakeRoadSamples(const GraphRoad& Source, const RoadFromGraphOptions& Options = RoadFromGraphOptions());
}
