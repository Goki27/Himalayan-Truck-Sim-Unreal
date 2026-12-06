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

	bool RoadLocator::Nearest(const Vec3& P, double MaxM, RoadLocation& Out, Vec3& OutPos) const
	{
		if (Net == nullptr || !IsFinite(P.X) || !IsFinite(P.Y) || !IsFinite(P.Z) || !IsFinite(MaxM) || !(MaxM > 0.0)) return false;
		if (MaxM > 5000.0 || std::fabs(P.X) > 1.0e9 || std::fabs(P.Y) > 1.0e9) return false; // a broken transform (the cell index would overflow), or a map-wide sweep
		// every cell that can hold a centre-line sample within MaxM on the map (one extra: a segment can reach in from a cell outside the box)
		const int64_t Cx0 = static_cast<int64_t>(std::floor((P.X - MaxM) / CellSize)) - 1, Cx1 = static_cast<int64_t>(std::floor((P.X + MaxM) / CellSize)) + 1;
		const int64_t Cy0 = static_cast<int64_t>(std::floor((P.Y - MaxM) / CellSize)) - 1, Cy1 = static_cast<int64_t>(std::floor((P.Y + MaxM) / CellSize)) + 1;
		const double ReachSq = MaxM * MaxM;
		double Best3Sq = Unlimited, BestS = 0.0;
		int BestRoad = -1;
		for (int64_t Cx = Cx0; Cx <= Cx1; ++Cx)
			for (int64_t Cy = Cy0; Cy <= Cy1; ++Cy)
			{
				const auto It = Grid.find(CellKey(Cx, Cy));
				if (It == Grid.end()) continue;
				for (int R : It->second)
				{
					// the whole centre line, segment by segment (the query runs once on a key press, and an off-road point can lie beside any
					// part of a road in the cell: Road::NearestIndex's coarse skip is not accurate enough for the distance that picks the road)
					const Road& Rd = Net->RoadOf(R);
					if (Rd.Count() < 2) continue;
					const double Step = Rd.Spacing();
					for (int J = 0; J + 1 < Rd.Count(); ++J)
					{
						const Vec3 A = Rd.PointAtIndex(J), B = Rd.PointAtIndex(J + 1);
						const Vec2 Ab = B.XY() - A.XY();
						const double LenSq = Ab.LengthSq();
						if (!(LenSq > 1e-12)) continue;
						const double U = Clamp((P.XY() - A.XY()).Dot(Ab) / LenSq, 0.0, 1.0);
						const double H2 = (P.XY() - (A.XY() + Ab * U)).LengthSq();
						if (H2 > ReachSq) continue; // not within MaxM of this road on the map: not a candidate, however high or low the truck is
						const double Dz = P.Z - (A.Z + (B.Z - A.Z) * U);
						const double D3 = H2 + Dz * Dz;
						if (D3 >= Best3Sq) continue;
						Best3Sq = D3;
						BestRoad = R;
						BestS = (static_cast<double>(J) + U) * Step;
					}
				}
			}
		if (BestRoad < 0) return false;
		Out.Road = BestRoad;
		Out.S = BestS;
		Out.D = 0.0; // the middle of the road: wholly on the carriageway, not on the edge it went over
		OutPos = Net->RoadOf(BestRoad).Pos(BestS, 0.0);
		return true;
	}

	bool RoadLocator::NearestRoadHeading(int Road, double S, const Vec2& Facing, double& OutYawRad, double& OutPitchRad) const
	{
		if (Net == nullptr || Road < 0 || Road >= Net->RoadCount() || !IsFinite(S) || !IsFinite(Facing.X) || !IsFinite(Facing.Y)) return false;
		const Hts::Road& Rd = Net->RoadOf(Road);
		if (Rd.Count() < 2 || !(Rd.Length() > 0.0)) return false;
		S = Clamp(S, 0.0, Rd.Length());
		const Vec2 T = Rd.Tangent(S);
		int Dir = (Facing.LengthSq() > 1e-12 && T.Dot(Facing) < 0.0) ? -1 : 1;
		if (!Net->AllowsDir(Road, Dir)) Dir = -Dir; // a one-way road: its allowed way wins over the way the truck pointed
		if (!Net->AllowsDir(Road, Dir)) Dir = 1;
		OutYawRad = HeadingOf(T * static_cast<double>(Dir));
		OutPitchRad = std::atan(Rd.Grade(S, Dir));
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
		B.ShapeHalfWidth = B.HalfWidth;
		B.ShapeD = B.D;
		B.ShapeHalfLen = B.HalfLen;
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

	int RoadLocator::MakePlayerParts(const Vec2& P, double Height, const Vec2& Forward, const Vec2& Velocity, double HalfLen, double HalfWidth, int HintRoad, std::vector<Body>& Out) const
	{
		Out.clear();
		if (!IsFinite(HalfLen) || HalfLen <= 0.0 || !IsFinite(Forward.X) || !IsFinite(Forward.Y)) return 0;
		const Vec2 F = Forward.Normalized();
		const double Half = 0.5 * HalfLen;
		const Vec2 Rt = F.Right();
		// the shape the meetings use: the whole truck turned against the road at its middle (a half's own turn against the arc on a bend is the bend,
		// which the meetings take from the road themselves)
		Body Whole;
		const double Shape = MakePlayerBody(P, Height, Forward, Velocity, HalfLen, HalfWidth, HintRoad, Whole) ? Whole.ShapeHalfWidth : 0.0;
		for (const double Side : { 1.0, -1.0 })
		{
			const Vec2 C = P + F * (Side * Half);
			Body B;
			if (!MakePlayerBody(C, Height, Forward, Velocity, Half, HalfWidth, HintRoad, B)) continue;
			B.ShapeHalfWidth = Whole.Road == B.Road ? Shape : 0.0; // across a junction's mouth (two roads): not known, the cover is used
			B.ShapeD = Whole.D;
			B.ShapeHalfLen = Whole.HalfLen;
			// the half's own cover on its road: its outline every 0.4 m projected, exact on a bend (a box's s stretches on the inside of the
			// bend, its edges bulge out of the lane arc: the one box's yaw and swing terms missed up to 1.6 m of s on a 10 m hairpin)
			const Road& Rd = Net->RoadOf(B.Road);
			double S0 = Unlimited, S1 = -Unlimited, D0 = Unlimited, D1 = -Unlimited;
			const auto Add = [&](const Vec2& Q)
			{
				double S = 0.0, D = 0.0;
				Rd.Project(Q, S, D);
				if (!IsFinite(S) || !IsFinite(D)) return;
				S0 = std::min(S0, S); S1 = std::max(S1, S); D0 = std::min(D0, D); D1 = std::max(D1, D);
			};
			const int NL = std::max(2, static_cast<int>(std::ceil(2.0 * Half / 0.4))), NW = std::max(2, static_cast<int>(std::ceil(2.0 * HalfWidth / 0.4)));
			for (int I = 0; I <= NL; ++I)
			{
				const double X = -Half + 2.0 * Half * I / NL;
				Add(C + F * X + Rt * HalfWidth);
				Add(C + F * X - Rt * HalfWidth);
			}
			for (int J = 0; J <= NW; ++J)
			{
				const double Y = -HalfWidth + 2.0 * HalfWidth * J / NW;
				Add(C + F * Half + Rt * Y);
				Add(C - F * Half + Rt * Y);
			}
			if (S1 >= S0 && D1 >= D0)
			{
				B.S = 0.5 * (S0 + S1);
				B.HalfLen = 0.5 * (S1 - S0);
				B.D = 0.5 * (D0 + D1);
				B.HalfWidth = 0.5 * (D1 - D0);
				// and the bend allowance of a half's length, as MakePlayerBody's for the whole (taken as if on the inside): a long vehicle's own
				// corners swing beside the truck on a bend, which the traffic's s / d boxes do not hold (an oncoming bus clipped the exact cover
				// by 0.13 m on the 10 m hairpin, Player_TheHalvesKeepEveryHairpinMeetingSafe)
				const double K = Rd.AbsCurvature(B.S);
				if (K > 1.0e-4)
				{
					const double Rw = std::max(1.0, 1.0 / K - std::fabs(B.D)) + HalfWidth;
					B.HalfWidth += std::sqrt(Rw * Rw + Half * Half) - Rw;
				}
			}
			Out.push_back(B);
		}
		return static_cast<int>(Out.size());
	}

	bool RoadLocator::MergePlayerParts(const std::vector<Body>& Parts, Body& Out) const
	{
		if (Net == nullptr || Parts.empty()) return false;
		const Body& First = Parts[0];
		const Road& Rd = Net->RoadOf(First.Road);
		double S0 = First.S - First.HalfLen, S1 = First.S + First.HalfLen, D0 = First.D - First.HalfWidth, D1 = First.D + First.HalfWidth;
		double VSum = First.VAlong;
		for (size_t I = 1; I < Parts.size(); ++I)
		{
			const Body& B = Parts[I];
			VSum += B.VAlong; // each half's speed along its own tangent: their mean is the truck's middle's
			double S = B.S, D = B.D;
			if (B.Road != First.Road)
			{
				// a half on the arm while the front is on the path (a junction's mouth): taken onto this road by its centre; past an end of
				// this road (Road::Project holds s there, which made a 9.6 m truck 7.7 m long and 2.5 m wide) carried on along the end's tangent
				const Vec2 Q = Net->RoadOf(B.Road).Pos(B.S, B.D).XY();
				Rd.Project(Q, S, D);
				if (S <= 1e-6 || S >= Rd.Length() - 1e-6)
				{
					const double End = S <= 1e-6 ? 0.0 : Rd.Length();
					const Vec2 E = Rd.Pos(End, 0.0).XY(), T = Rd.Tangent(End);
					S = End + (Q - E).Dot(T);
					D = (Q - E).Dot(T.Right());
				}
			}
			S0 = std::min(S0, S - B.HalfLen); S1 = std::max(S1, S + B.HalfLen);
			D0 = std::min(D0, D - B.HalfWidth); D1 = std::max(D1, D + B.HalfWidth);
		}
		Out = First;
		Out.S = 0.5 * (S0 + S1);
		Out.HalfLen = 0.5 * (S1 - S0);
		Out.D = 0.5 * (D0 + D1);
		Out.HalfWidth = 0.5 * (D1 - D0);
		Out.VAlong = VSum / static_cast<double>(Parts.size());
		return true;
	}
}
