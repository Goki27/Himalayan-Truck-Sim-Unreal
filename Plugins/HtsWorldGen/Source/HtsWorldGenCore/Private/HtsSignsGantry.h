#pragma once

// Overhead gantries: the placement rules and the road chain of Tools/roads/gantry_core.py, in C++ (the Python stays the reference). Plain C++ (no engine types).
// A gantry = two legs, one on each verge, and a truss over the carriageway with one or two boards. Frame of the placement: pivot on the ROAD CENTRE LINE, yaw = direction the board face points to
// = atan2(dy, dx) in game axes, the face points back at the approaching traffic, t = -f is the travel direction, left = (t_y, -t_x), legs at pivot -+ left * span / 2.

#include "HtsSignsNet.h"

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace HtsSigns
{
	namespace Gantry
	{
		// ---- the rules (gantry_core.py header)
		constexpr double CLEAR_EDGE_LEG = 3.0;      // every point of a leg footprint stays this far from the edge of ANY road
		constexpr double LEG_HALF = 0.30;           // leg footprint = a square of 2 * LEG_HALF
		constexpr double LEG_OFFSET = 3.5;          // leg axis = road half width (incl. shoulder) + this
		constexpr double SPAN_STEP = 0.5;
		constexpr double AHEAD_LO = 150.0, AHEAD_HI = 260.0, AHEAD_PREF = 200.0;
		constexpr double STRAIGHT_PLACE = 13.0;     // the road turns less than this over STRAIGHT_LEN
		constexpr double STRAIGHT_LEN = 40.0;
		constexpr double OTHER_CLEAR = 15.0;        // no other road edge, junction pad or sign within this of the span
		constexpr double STRUCT_CLEAR = 12.0;       // no bridge / tunnel within this of the gantry
		constexpr double UPSTREAM_MIN = 150.0;      // the approach road continues at least this far behind the gantry
		constexpr double SIGHT_DEG = 40.0;
		constexpr double LOS_BACK = 80.0;
		constexpr double TOUCH_M = 2.5;             // a road end this close to the end of the chain continues it
		constexpr double LEG_SINK = 2.0;
		constexpr double LEG_BURY = 0.4;
		constexpr double LEG_RING = 0.8;
		constexpr double ROAD_SINK = 0.45;
		constexpr double BOARD_BOTTOM = 6.1;
		constexpr double TRUSS_H = 0.85;
		constexpr double HANG = 0.14;
		constexpr double H_CAR_EYE = 2.3;
		constexpr double BETWEEN_SKIP = 45.0;

		/** numpy's sum of a contiguous float64 array (pairwise summation, blocks of 8), which is not the same number as a plain loop. */
		double NpSum(const double* A, size_t N);

		/** Python's / numpy's x % y for floats (the sign of y). */
		double PyMod(double X, double Y);

		/** numpy.linspace(Start, Stop, Num) (endpoint included). */
		std::vector<double> LinSpace(double Start, double Stop, int Num);

		/** Leg axis to leg axis distance (m) for a road whose edge is Half m from the centre line (half = width / 2 + shoulder). */
		double SpanFor(double Half);

		/** Distance from the segment P-Q to the segment A-B (2D); crossing segments give 0. */
		double SegSegDist(const double P[2], const double Q[2], const double A[2], const double B[2]);

		/** Distance from the point (X, Y) to the segment P-Q. */
		double DistPtSeg(double X, double Y, const double P[2], const double Q[2]);

		/** A chain with its coordinates as separate arrays (for np.interp). */
		struct XYChain
		{
			const Chain* C;
			std::vector<double> X, Y, Z;
			explicit XYChain(const Chain& Ch);
			std::array<double, 2> At(double U) const;         // position at station U (linear interpolation)
		};

		/** Largest heading difference (deg) between any two chords of Length / Parts m inside [U0 - Length / 2, U0 + Length / 2]. */
		double TurnDeg(const XYChain& G, double U0, double Length = STRAIGHT_LEN, int Parts = 4);

		/** The ends of every NH / SH road, for the chain: (x, y) and (road index, side), all first ends then all last ends. */
		struct EndIndex
		{
			std::vector<std::array<double, 2>> Xy;
			std::vector<std::pair<int, int>> Ids;
			explicit EndIndex(const Net& N);
		};

		/** Walk from the junction arm, continued through NH / SH road ends that touch the end of the chain (< 2.5 m) and carry on within 40 degrees. */
		std::vector<Piece> ExtendedWalk(const Net& N, const EndIndex& E, const Arm& A, double MaxLen);

		/** The approach road of an arm as one polyline in travel order, ending at the junction centre. Empty when there is no road. */
		Chain BuildChain(const Net& N, const EndIndex& E, int J, const Arm& A, double MaxLen);

		/** Sum of the class weights of the arms. */
		double JunctionSize(const Net& N, int J);

		struct SignPos { double X, Y, HalfW; };      // an existing roadside sign: where it stands, how far its board reaches

		struct Spot
		{
			double X = 0, Y = 0, Z = 0, ZRoad = 0, Yaw = 0, S = 0, Half = 0;
			std::array<double, 2> T{}, Left{}, PL{}, PR{};
			double ZL = 0, ZR = 0, U = 0, Turn = 0, Before = 0, Cost = 0;
			int I = 0;
			int64_t Uid = 0;
		};

		class Placer
		{
		public:
			Placer(const Net& N, const Ground& G, const std::vector<SignPos>& Signs, const Water& W);
			FailCounter Fail;
			std::vector<std::array<double, 2>> Placed;
			double Spacing = 250.0;                       // two gantries keep this distance
			double BetweenR = -1.0;                       // < 0: rule off. Else a junction with >= 3 arms and a pad radius >= this may not lie on the road between the gantry and its junction
			void SetObstacles(const std::vector<std::array<double, 2>>& Xy, double Radius);
			bool Eval(const XYChain& G, int I, Spot& Out);
			bool Search(const XYChain& G, Spot& Out);
		private:
			bool LosClear(const XYChain& G, double Ui, const double Q[2], const double Left[2], double Half) const;
			bool BigJunctionBetween(const XYChain& G, double Ui);
			bool NearObstacle(const std::vector<std::array<double, 2>>& Pts) const;
			const Net& Nt;
			const Ground& Gr;
			const Water& Wa;
			std::vector<SignPos> Signs;
			std::vector<char> StructSeg;
			std::vector<std::array<double, 2>> Big; std::vector<double> BigR; double BigFor = -2.0;
			std::vector<std::array<double, 2>> Obst; std::unordered_map<int64_t, std::vector<int>> ObstCells; double ObstR = 0.0; bool HaveObst = false;
		};
	}
}
