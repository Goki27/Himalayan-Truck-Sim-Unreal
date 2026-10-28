#include "HtsRoadLocator.h"

#include <cmath>

namespace Hts
{
	namespace
	{
		struct Candidate
		{
			int Road = -1;
			double S = 0.0, D = 0.0, Edge = Unlimited;
		};
	}

	void RoadLocator::Build(const Network& InNet)
	{
		Net = &InNet;
		Grid.clear();
		for (int R = 0; R < InNet.RoadCount(); ++R)
		{
			const Road& Rd = InNet.RoadOf(R);
			const double Len = Rd.Length();
			if (!IsFinite(Len) || Rd.Count() < 2) continue;
			const int N = std::max(1, static_cast<int>(std::ceil(Len / SampleStep)));
			int64_t LastKey = INT64_MIN;
			for (int K = 0; K <= N; ++K)
			{
				const Vec2 P = Rd.Point(Len * K / N).XY();
				if (!IsFinite(P.X) || !IsFinite(P.Y)) continue;
				const int64_t Key = CellKey(static_cast<int64_t>(std::floor(P.X / CellSize)), static_cast<int64_t>(std::floor(P.Y / CellSize)));
				if (Key == LastKey) continue;
				LastKey = Key;
				std::vector<int>& Cell = Grid[Key];
				if (Cell.empty() || Cell.back() != R) Cell.push_back(R); // a road that leaves a cell and comes back may still be listed twice: Locate does not mind
			}
		}
	}

	bool RoadLocator::Locate(const Vec2& P, double Height, int HintRoad, RoadLocation& Out, const Vec2& Forward) const
	{
		if (Net == nullptr || !IsFinite(P.X) || !IsFinite(P.Y) || !IsFinite(Height)) return false;
		if (std::fabs(P.X) > 1.0e9 || std::fabs(P.Y) > 1.0e9) return false; // a broken transform; the cell index would overflow
		const int64_t Cx0 = static_cast<int64_t>(std::floor((P.X - QueryReach) / CellSize)), Cx1 = static_cast<int64_t>(std::floor((P.X + QueryReach) / CellSize));
		const int64_t Cy0 = static_cast<int64_t>(std::floor((P.Y - QueryReach) / CellSize)), Cy1 = static_cast<int64_t>(std::floor((P.Y + QueryReach) / CellSize));

		const bool bFacing = IsFinite(Forward.X) && IsFinite(Forward.Y) && Forward.LengthSq() > 1e-12;
		const Vec2 F = bFacing ? Forward.Normalized() : Vec2();
		Candidate Best;
		bool bBestIsHint = false;
		for (int64_t Cx = Cx0; Cx <= Cx1; ++Cx)
			for (int64_t Cy = Cy0; Cy <= Cy1; ++Cy)
			{
				const auto It = Grid.find(CellKey(Cx, Cy));
				if (It == Grid.end()) continue;
				for (int R : It->second)
				{
					const Road& Rd = Net->RoadOf(R);
					// the nearest point of the centre polyline, segment by segment around the sample Road::NearestIndex picks; Road::Project
					// alone clamps s to the ends, so a point beyond the end of a road would look as if it were beside it
					const int I = Rd.NearestIndex(P);
					const double Step = Rd.Spacing();
					double BestDistSq = Unlimited, S = 0.0, D = 0.0;
					bool bOutside = false;
					for (int J = std::max(0, I - 2); J <= std::min(Rd.Count() - 2, I + 1); ++J)
					{
						const Vec2 A = Rd.PointAtIndex(J).XY(), B = Rd.PointAtIndex(J + 1).XY();
						const Vec2 Ab = B - A;
						const double SegLen = Ab.Length();
						if (!(SegLen > 1e-9)) continue;
						const Vec2 T = Ab * (1.0 / SegLen);
						const double Along = (P - A).Dot(T);
						const double U = Clamp(Along / SegLen, 0.0, 1.0);
						const double DistSq = (P - (A + Ab * U)).LengthSq();
						if (DistSq >= BestDistSq) continue;
						BestDistSq = DistSq;
						S = (J + U) * Step;
						D = (P - A).Dot(T.Right());
						bOutside = (J == 0 && Along < -0.25) || (J == Rd.Count() - 2 && Along > SegLen + 0.25);
					}
					if (bOutside || BestDistSq == Unlimited) continue;
					const double Edge = std::max(0.0, std::fabs(D) - Rd.HalfWidth(S));
					if (Edge > Verge) continue;
					if (std::fabs(Rd.Point(S).Z - Height) > HeightTolerance) continue;
					const bool bHint = R == HintRoad;
					// a junction path runs one way: one against the way the truck faces counts WrongWayEdge further off (D79: the truck stood on the oncoming
					// path through a hairpin junction, every car on it stopped nose to nose); the road it was on keeps its way until clearly wrong, so a
					// truck square across both does not flip from frame to frame
					const double Rank = Edge + (bFacing && Net->IsConnectorRoad(R) && Rd.Tangent(S).Dot(F) < (bHint ? -0.3 : 0.0) ? WrongWayEdge : 0.0);
					// the nearest edge wins; within a centimetre (on the surface of two roads, e.g. two paths through one pad) the hint, then the nearer centre line
					const bool bBetter = Best.Road < 0 || Rank < Best.Edge - 0.01 ||
						(std::fabs(Rank - Best.Edge) <= 0.01 && ((bHint && !bBestIsHint) || (bHint == bBestIsHint && std::fabs(D) < std::fabs(Best.D))));
					if (!bBetter) continue;
					Best.Road = R;
					Best.S = S;
					Best.D = D;
					Best.Edge = Rank;
					bBestIsHint = bHint;
				}
			}
		if (Best.Road < 0) return false;
		Out.Road = Best.Road;
		Out.S = Best.S;
		Out.D = Best.D;
		return true;
	}

	bool RoadLocator::MakePlayerBody(const Vec2& P, double Height, const Vec2& Forward, const Vec2& Velocity, double HalfLen, double HalfWidth, int HintRoad, Body& Out) const
	{
		if (!IsFinite(HalfLen) || !IsFinite(HalfWidth) || HalfLen <= 0.0 || HalfWidth <= 0.0) return false;
		if (!IsFinite(Forward.X) || !IsFinite(Forward.Y) || !IsFinite(Velocity.X) || !IsFinite(Velocity.Y)) return false;
		RoadLocation Loc;
		if (!Locate(P, Height, HintRoad, Loc, Forward)) return false;
		const Vec2 T = Net->RoadOf(Loc.Road).Tangent(Loc.S);
		const Vec2 F = Forward.Normalized(); // a zero facing becomes east: never a NaN, the body still lands on the road
		const double Cos = std::fabs(F.Dot(T)), Sin = std::fabs(F.Cross(T));
		Body B;
		B.Road = Loc.Road;
		B.S = Loc.S;
		B.D = Loc.D;
		B.Dir = F.Dot(T) >= 0.0 ? 1 : -1;
		B.VAlong = Velocity.Dot(T);
		B.HalfLen = HalfLen * Cos + HalfWidth * Sin; // the footprint of the turned box along and across the road
		B.HalfWidth = HalfLen * Sin + HalfWidth * Cos;
		// on a bend the straight truck's front and rear corners stand out of its lane arc by sqrt((r + w)^2 + L^2) - (r + w): taken as if
		// it were on the inside (r = the lane radius there), where they swing into the other lane. A bus and the player's truck overlapped
		// on a hairpin while the road frame said they cleared (playtest 2026-10-26, nainital_kainchi s09)
		const double K = Net->RoadOf(Loc.Road).AbsCurvature(Loc.S);
		if (K > 1.0e-4)
		{
			const double Rw = std::max(1.0, 1.0 / K - std::fabs(B.D)) + B.HalfWidth;
			B.HalfWidth += std::sqrt(Rw * Rw + B.HalfLen * B.HalfLen) - Rw;
		}
		B.bIsPlayer = true;
		B.AgentId = -1;
		Out = B;
		return true;
	}
}
