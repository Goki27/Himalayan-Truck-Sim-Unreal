// Route builder: the shortest driving route between two points on a road graph (roads as polylines between junction numbers, all two-way), as one polyline.
// Plain C++ (no Unreal, no graph reader): the tool RouteMain.cpp converts a road_graph.json into RoadLite records, Test_Route.cpp tests this with small graphs.
// The route follows the road centre lines; the start and end are snapped to the nearest road (the distances are reported, a limit rejects a start that lies far from every road).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <queue>
#include <utility>
#include <vector>

namespace RouteBuild
{
	struct RoadLite
	{
		int Uid = 0;
		int FromJ = -1, ToJ = -1;
		std::vector<double> X, Y;           // the polyline of the road centre line, from FromJ to ToJ
	};

	/** A junction turn of the graph: from the end FromEnd (0 start, 1 end) of road FromUid into the end ToEnd of road ToUid; its curve, sampled every few metres. */
	struct ConnLite
	{
		int FromUid = -1, FromEnd = 0, ToUid = -1, ToEnd = 0;
		std::vector<double> X, Y;
	};

	struct RouteResult
	{
		bool bOk = false;
		std::vector<double> X, Y;
		std::vector<int> Uids;              // the roads of the route in driving order
		double Length = 0.0;
		double SnapStart = 0.0, SnapEnd = 0.0;
	};

	namespace Detail
	{
		struct Snap
		{
			int Road = -1;
			double S = 0.0;                 // arc length from the start of the road
			double Dist = 1e300;            // distance from the query point to the road
		};

		inline double PolyLength(const RoadLite& R)
		{
			double L = 0.0;
			for (size_t I = 1; I < R.X.size(); ++I) L += std::hypot(R.X[I] - R.X[I - 1], R.Y[I] - R.Y[I - 1]);
			return L;
		}

		inline Snap Nearest(const std::vector<RoadLite>& Roads, double X, double Y)
		{
			Snap Best;
			for (size_t Ri = 0; Ri < Roads.size(); ++Ri)
			{
				const RoadLite& R = Roads[Ri];
				if (R.X.size() < 2 || R.X.size() != R.Y.size()) continue;
				double Run = 0.0;
				for (size_t I = 1; I < R.X.size(); ++I)
				{
					const double Ax = R.X[I - 1], Ay = R.Y[I - 1], Bx = R.X[I], By = R.Y[I];
					const double Dx = Bx - Ax, Dy = By - Ay, L2 = Dx * Dx + Dy * Dy, L = std::sqrt(L2);
					const double T = L2 > 1e-12 ? std::clamp(((X - Ax) * Dx + (Y - Ay) * Dy) / L2, 0.0, 1.0) : 0.0;
					const double D = std::hypot(X - (Ax + Dx * T), Y - (Ay + Dy * T));
					if (D < Best.Dist) { Best.Dist = D; Best.Road = static_cast<int>(Ri); Best.S = Run + T * L; }
					Run += L;
				}
			}
			return Best;
		}

		/** The points of a road between two arc lengths, in driving order (S0 -> S1, backwards when S1 < S0), the end points exact. */
		inline void Piece(const RoadLite& R, double S0, double S1, std::vector<double>& X, std::vector<double>& Y)
		{
			std::vector<double> Cs{ 0.0 };
			for (size_t I = 1; I < R.X.size(); ++I) Cs.push_back(Cs.back() + std::hypot(R.X[I] - R.X[I - 1], R.Y[I] - R.Y[I - 1]));
			auto At = [&](double S, double& Px, double& Py)
			{
				S = std::clamp(S, 0.0, Cs.back());
				size_t I = 1;
				while (I + 1 < Cs.size() && Cs[I] < S) ++I;
				const double L = Cs[I] - Cs[I - 1], T = L > 1e-12 ? (S - Cs[I - 1]) / L : 0.0;
				Px = R.X[I - 1] + (R.X[I] - R.X[I - 1]) * T; Py = R.Y[I - 1] + (R.Y[I] - R.Y[I - 1]) * T;
			};
			double Px, Py;
			At(S0, Px, Py); X.push_back(Px); Y.push_back(Py);
			if (S1 >= S0) { for (size_t I = 0; I < Cs.size(); ++I) if (Cs[I] > S0 && Cs[I] < S1) { X.push_back(R.X[I]); Y.push_back(R.Y[I]); } }
			else { for (size_t I = Cs.size(); I-- > 0;) if (Cs[I] < S0 && Cs[I] > S1) { X.push_back(R.X[I]); Y.push_back(R.Y[I]); } }
			At(S1, Px, Py); X.push_back(Px); Y.push_back(Py);
		}
	}

	/** The shortest route from (X0, Y0) to (X1, Y1). bOk is false when there is no road, the start or end lies farther than MaxSnap from every road, a coordinate is not a number, or the two lie on separate islands. */
	inline RouteResult BuildRoute(const std::vector<RoadLite>& Roads, double X0, double Y0, double X1, double Y1, double MaxSnap = 1e9, const std::vector<ConnLite>& Conns = {})
	{
		using namespace Detail;
		RouteResult Out;
		if (!std::isfinite(X0) || !std::isfinite(Y0) || !std::isfinite(X1) || !std::isfinite(Y1)) return Out;
		const Snap A = Nearest(Roads, X0, Y0), B = Nearest(Roads, X1, Y1);
		if (A.Road < 0 || B.Road < 0 || A.Dist > MaxSnap || B.Dist > MaxSnap) return Out;
		Out.SnapStart = A.Dist; Out.SnapEnd = B.Dist;
		const RoadLite& RA = Roads[static_cast<size_t>(A.Road)];
		const RoadLite& RB = Roads[static_cast<size_t>(B.Road)];

		// nodes: the junction numbers, plus two virtual nodes for the start and the end
		int MaxJ = -1;
		for (const RoadLite& R : Roads) MaxJ = std::max({ MaxJ, R.FromJ, R.ToJ });
		const int NodeS = MaxJ + 1, NodeE = MaxJ + 2, N = MaxJ + 3;
		struct Edge { int To; double Cost; int Road; int Kind; };      // Kind: 0 whole road forward (FromJ -> ToJ), 1 whole road backward, 2 start piece, 3 end piece
		std::vector<std::vector<Edge>> Adj(static_cast<size_t>(N));
		std::vector<double> Len(Roads.size());
		for (size_t I = 0; I < Roads.size(); ++I)
		{
			Len[I] = PolyLength(Roads[I]);
			const RoadLite& R = Roads[I];
			if (R.X.size() < 2 || R.FromJ < 0 || R.ToJ < 0) continue;
			Adj[static_cast<size_t>(R.FromJ)].push_back({ R.ToJ, Len[I], static_cast<int>(I), 0 });
			Adj[static_cast<size_t>(R.ToJ)].push_back({ R.FromJ, Len[I], static_cast<int>(I), 1 });
		}
		auto Link = [&](int Node, const Snap& P, const RoadLite& R, int Kind, bool bFromPoint)
		{
			if (R.FromJ < 0 || R.ToJ < 0) return;
			// the virtual node reaches the two ends of its road (and is reached from them): along the road, S metres to the start, Len - S to the end
			const double ToStart = P.S, ToEnd = Len[static_cast<size_t>(P.Road)] - P.S;
			if (bFromPoint) { Adj[static_cast<size_t>(Node)].push_back({ R.FromJ, ToStart, P.Road, Kind }); Adj[static_cast<size_t>(Node)].push_back({ R.ToJ, ToEnd, P.Road, Kind + 10 }); }
			else { Adj[static_cast<size_t>(R.FromJ)].push_back({ Node, ToStart, P.Road, Kind }); Adj[static_cast<size_t>(R.ToJ)].push_back({ Node, ToEnd, P.Road, Kind + 10 }); }
		};
		Link(NodeS, A, RA, 2, true);
		Link(NodeE, B, RB, 3, false);

		// the same road: the piece between the two points is a candidate of its own
		const bool bSameRoad = A.Road == B.Road;
		const double Direct = bSameRoad ? std::fabs(B.S - A.S) : std::numeric_limits<double>::infinity();

		std::vector<double> Dist(static_cast<size_t>(N), std::numeric_limits<double>::infinity());
		std::vector<int> ParentNode(static_cast<size_t>(N), -1), ParentEdge(static_cast<size_t>(N), -1);
		using Item = std::pair<double, int>;
		std::priority_queue<Item, std::vector<Item>, std::greater<Item>> Q;
		Dist[static_cast<size_t>(NodeS)] = 0.0;
		Q.push({ 0.0, NodeS });
		while (!Q.empty())
		{
			const Item Top = Q.top(); Q.pop();
			if (Top.first > Dist[static_cast<size_t>(Top.second)]) continue;
			for (size_t Ei = 0; Ei < Adj[static_cast<size_t>(Top.second)].size(); ++Ei)
			{
				const Edge& E = Adj[static_cast<size_t>(Top.second)][Ei];
				const double D = Top.first + E.Cost;
				if (D < Dist[static_cast<size_t>(E.To)]) { Dist[static_cast<size_t>(E.To)] = D; ParentNode[static_cast<size_t>(E.To)] = Top.second; ParentEdge[static_cast<size_t>(E.To)] = static_cast<int>(Ei); Q.push({ D, E.To }); }
			}
		}
		const double Via = Dist[static_cast<size_t>(NodeE)];
		if (!std::isfinite(Direct) && !std::isfinite(Via)) return Out;

		if (Direct <= Via)
		{
			Piece(RA, A.S, B.S, Out.X, Out.Y);
			Out.Uids.push_back(RA.Uid);
			Out.Length = Direct;
		}
		else
		{
			// walk back from the end node to the start node, then assemble in driving order
			std::vector<std::pair<int, int>> Steps;                                  // (node, edge index in that node's list) from the end back
			for (int Node = NodeE; Node != NodeS; Node = ParentNode[static_cast<size_t>(Node)])
				Steps.push_back({ ParentNode[static_cast<size_t>(Node)], ParentEdge[static_cast<size_t>(Node)] });
			std::reverse(Steps.begin(), Steps.end());
			int PrevUid = -1, PrevLeaveEnd = 0;
			for (const auto& St : Steps)
			{
				const Edge& E = Adj[static_cast<size_t>(St.first)][static_cast<size_t>(St.second)];
				const RoadLite& R = Roads[static_cast<size_t>(E.Road)];
				const double L = Len[static_cast<size_t>(E.Road)];
				std::vector<double> X, Y;
				if (E.Kind == 0) Piece(R, 0.0, L, X, Y);
				else if (E.Kind == 1) Piece(R, L, 0.0, X, Y);
				else if (E.Kind == 2) Piece(R, A.S, 0.0, X, Y);                      // from the start point back to the road start
				else if (E.Kind == 12) Piece(R, A.S, L, X, Y);                       // from the start point on to the road end
				else if (E.Kind == 3) Piece(R, 0.0, B.S, X, Y);                      // from the road start to the end point
				else Piece(R, L, B.S, X, Y);                                         // from the road end back to the end point
				// the junction between the previous road and this one: the connector curve of that turn, when the graph has one (the roads stop at the edge of the junction pad)
				const bool bThisEnterEnd1 = E.Kind == 1 || E.Kind == 13 || E.Kind == 4;
				const int EnterEnd = bThisEnterEnd1 ? 1 : 0;
				if (PrevUid >= 0 && E.Kind != 2 && E.Kind != 12)
					for (const ConnLite& C : Conns)
						if (C.FromUid == PrevUid && C.FromEnd == PrevLeaveEnd && C.ToUid == R.Uid && C.ToEnd == EnterEnd)
						{
							for (size_t I = 0; I < C.X.size(); ++I)
								if (Out.X.empty() || std::hypot(C.X[I] - Out.X.back(), C.Y[I] - Out.Y.back()) > 1e-6) { Out.X.push_back(C.X[I]); Out.Y.push_back(C.Y[I]); }
							break;
						}
				PrevUid = R.Uid;
				PrevLeaveEnd = (E.Kind == 0 || E.Kind == 12 || E.Kind == 3) ? 1 : 0;
				for (size_t I = 0; I < X.size(); ++I)
					if (Out.X.empty() || std::hypot(X[I] - Out.X.back(), Y[I] - Out.Y.back()) > 1e-6) { Out.X.push_back(X[I]); Out.Y.push_back(Y[I]); }
				if (Out.Uids.empty() || Out.Uids.back() != R.Uid) Out.Uids.push_back(R.Uid);
			}
		}
		// the length of the polyline itself (the connector curves included), not the road lengths the search used
		Out.Length = 0.0;
		for (size_t I = 1; I < Out.X.size(); ++I) Out.Length += std::hypot(Out.X[I] - Out.X[I - 1], Out.Y[I] - Out.Y[I - 1]);
		Out.bOk = !Out.X.empty();
		return Out;
	}
}
