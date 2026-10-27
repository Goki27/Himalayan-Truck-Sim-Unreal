#include "Jobs/Core/HtsJobsRoutes.h"

#include <algorithm>
#include <cmath>
#include <queue>

#include "World/Core/HtsWorldJson.h"

namespace HtsJobs
{
	bool LoadRoadGraph(std::string_view Text, RoadGraph& Out, std::string& Error)
	{
		Out = RoadGraph();
		HtsWorld::Json Root;
		if (!HtsWorld::ParseJson(Text, Root, Error)) return false;
		const HtsWorld::Json* Roads = Root.IsObject() ? Root.Find("roads") : nullptr;
		if (!Roads || !Roads->IsArray() || Roads->Items.empty())
		{
			Error = "the file needs a non-empty \"roads\" array";
			return false;
		}
		const HtsWorld::Json* Junctions = Root.Find("junctions");
		RoadGraph G;
		G.Junctions = (Junctions && Junctions->IsArray()) ? static_cast<int>(Junctions->Size()) : -1;
		int MaxJ = -1;
		for (size_t I = 0; I < Roads->Items.size(); ++I)
		{
			const HtsWorld::Json& J = Roads->Items[I];
			const std::string Where = "roads[" + std::to_string(I) + "]";
			if (!J.IsObject()) { Error = Where + " is not an object"; return false; }
			RoadGraph::Road R;
			R.FromJ = static_cast<int>(J.NumberOr("from_j", -1.0));
			R.ToJ = static_cast<int>(J.NumberOr("to_j", -1.0));
			R.Cls = static_cast<int>(J.NumberOr("cls", 4.0));
			const int N = static_cast<int>(J.NumberOr("n", 0.0));
			if (N < 2) { Error = Where + ": a road needs at least two stations"; return false; }
			const char* Names[4] = { "s", "x", "y", "z" };
			std::vector<double>* Targets[4] = { &R.S, &R.X, &R.Y, &R.Z };
			for (int K = 0; K < 4; ++K)
			{
				const HtsWorld::Json* A = J.Find(Names[K]);
				if (!A || !A->IsArray() || static_cast<int>(A->Size()) != N) { Error = Where + ": \"" + Names[K] + "\" must have exactly n = " + std::to_string(N) + " numbers"; return false; }
				Targets[K]->resize(static_cast<size_t>(N));
				for (int P = 0; P < N; ++P)
				{
					const double V = A->NumberAt(static_cast<size_t>(P), std::nan(""));
					if (!std::isfinite(V)) { Error = Where + ": \"" + Names[K] + "\"[" + std::to_string(P) + "] is not a finite number"; return false; }
					(*Targets[K])[static_cast<size_t>(P)] = V;
				}
			}
			for (int P = 1; P < N; ++P) if (!(R.S[static_cast<size_t>(P)] > R.S[static_cast<size_t>(P) - 1])) { Error = Where + ": \"s\" must increase"; return false; }
			if (R.FromJ < -1 || R.ToJ < -1) { Error = Where + ": a junction index below -1"; return false; }
			MaxJ = std::max(MaxJ, std::max(R.FromJ, R.ToJ));
			R.CumUp.assign(static_cast<size_t>(N), 0.0);
			R.CumDown.assign(static_cast<size_t>(N), 0.0);
			for (int P = 1; P < N; ++P)
			{
				const size_t A = static_cast<size_t>(P);
				const double Dz = R.Z[A] - R.Z[A - 1];
				R.CumUp[A] = R.CumUp[A - 1] + std::max(0.0, Dz);
				R.CumDown[A] = R.CumDown[A - 1] + std::max(0.0, -Dz);
				R.MaxGrade = std::max(R.MaxGrade, std::fabs(Dz) / (R.S[A] - R.S[A - 1]));
			}
			G.Roads.push_back(std::move(R));
		}
		if (G.Junctions < 0) G.Junctions = MaxJ + 1;
		if (MaxJ >= G.Junctions) { Error = "a road names junction " + std::to_string(MaxJ) + " but there are only " + std::to_string(G.Junctions); return false; }
		Out = std::move(G);
		return true;
	}

	Snap SnapToRoad(const RoadGraph& G, double X, double Y, double MaxDistM)
	{
		Snap Best;
		if (!std::isfinite(X) || !std::isfinite(Y) || !std::isfinite(MaxDistM) || MaxDistM < 0.0) return Best;
		double BestSq = MaxDistM * MaxDistM;
		for (size_t R = 0; R < G.Roads.size(); ++R)
		{
			const RoadGraph::Road& Road = G.Roads[R];
			for (size_t K = 0; K < Road.X.size(); ++K)
			{
				const double Dx = Road.X[K] - X, Dy = Road.Y[K] - Y;
				const double Sq = Dx * Dx + Dy * Dy;
				if (Sq <= BestSq) { BestSq = Sq; Best.Road = static_cast<int>(R); Best.Station = static_cast<int>(K); Best.DistM = std::sqrt(Sq); }
			}
		}
		return Best;
	}

	namespace
	{
		struct JobsNode
		{
			double Len = 1e300, Up = 0.0, Down = 0.0, Grade = 0.0;
			bool bDone = false;
		};

		struct JobsEdge
		{
			int To;
			double Len, Up, Down, Grade;
		};

		/** What lies between a point of a road and one of its two ends. */
		void JobsToEnd(const RoadGraph::Road& R, int Station, bool bToStart, double& Len, double& Up, double& Down)
		{
			const size_t K = static_cast<size_t>(Station), Last = R.S.size() - 1;
			if (bToStart) { Len = R.S[K]; Up = R.CumDown[K]; Down = R.CumUp[K]; }                                    // backwards: a descent of the road is a climb of the drive
			else { Len = R.S[Last] - R.S[K]; Up = R.CumUp[Last] - R.CumUp[K]; Down = R.CumDown[Last] - R.CumDown[K]; }
		}
	}

	std::vector<PathCost> ShortestPaths(const RoadGraph& G, const Snap& From, const std::vector<Snap>& To)
	{
		std::vector<PathCost> Out(To.size());
		if (To.empty() || !From.IsValid() || From.Road >= static_cast<int>(G.Roads.size())) return Out;

		// the graph of junctions
		std::vector<std::vector<JobsEdge>> Adj(static_cast<size_t>(std::max(0, G.Junctions)));
		for (const RoadGraph::Road& R : G.Roads)
		{
			if (R.FromJ < 0 || R.ToJ < 0 || R.FromJ == R.ToJ) continue;
			const size_t Last = R.S.size() - 1;
			Adj[static_cast<size_t>(R.FromJ)].push_back({ R.ToJ, R.S[Last], R.CumUp[Last], R.CumDown[Last], R.MaxGrade });
			Adj[static_cast<size_t>(R.ToJ)].push_back({ R.FromJ, R.S[Last], R.CumDown[Last], R.CumUp[Last], R.MaxGrade });
		}
		std::vector<JobsNode> Node(Adj.size());
		using Item = std::pair<double, int>;
		std::priority_queue<Item, std::vector<Item>, std::greater<Item>> Queue;
		const RoadGraph::Road& Start = G.Roads[static_cast<size_t>(From.Road)];
		for (const bool bToStart : { true, false })
		{
			const int J = bToStart ? Start.FromJ : Start.ToJ;
			if (J < 0) continue;
			double Len, Up, Down;
			JobsToEnd(Start, From.Station, bToStart, Len, Up, Down);
			JobsNode& N = Node[static_cast<size_t>(J)];
			if (Len < N.Len) { N.Len = Len; N.Up = Up; N.Down = Down; N.Grade = Start.MaxGrade; Queue.push({ Len, J }); }
		}
		while (!Queue.empty())
		{
			const auto [D, U] = Queue.top();
			Queue.pop();
			JobsNode& Cur = Node[static_cast<size_t>(U)];
			if (Cur.bDone || D > Cur.Len) continue;
			Cur.bDone = true;
			for (const JobsEdge& E : Adj[static_cast<size_t>(U)])
			{
				JobsNode& Next = Node[static_cast<size_t>(E.To)];
				if (Next.bDone || Cur.Len + E.Len >= Next.Len) continue;
				Next.Len = Cur.Len + E.Len;
				Next.Up = Cur.Up + E.Up;
				Next.Down = Cur.Down + E.Down;
				Next.Grade = std::max(Cur.Grade, E.Grade);
				Queue.push({ Next.Len, E.To });
			}
		}

		for (size_t I = 0; I < To.size(); ++I)
		{
			const Snap& T = To[I];
			if (!T.IsValid() || T.Road >= static_cast<int>(G.Roads.size())) continue;
			const RoadGraph::Road& R = G.Roads[static_cast<size_t>(T.Road)];
			PathCost Best;
			const auto Offer = [&Best](double Len, double Up, double Down, double Grade)
			{
				if (!Best.bFound || Len < Best.LengthM) { Best.bFound = true; Best.LengthM = Len; Best.UpM = Up; Best.DownM = Down; Best.MaxGrade = Grade; }
			};
			if (T.Road == From.Road)   // on the same road: along it
			{
				const size_t A = static_cast<size_t>(From.Station), B = static_cast<size_t>(T.Station);
				if (B >= A) Offer(R.S[B] - R.S[A], R.CumUp[B] - R.CumUp[A], R.CumDown[B] - R.CumDown[A], R.MaxGrade);
				else Offer(R.S[A] - R.S[B], R.CumDown[A] - R.CumDown[B], R.CumUp[A] - R.CumUp[B], R.MaxGrade);
			}
			for (const bool bFromStart : { true, false })
			{
				const int J = bFromStart ? R.FromJ : R.ToJ;
				if (J < 0 || !Node[static_cast<size_t>(J)].bDone) continue;
				const JobsNode& N = Node[static_cast<size_t>(J)];
				double Len, Up, Down;
				JobsToEnd(R, T.Station, bFromStart, Len, Up, Down);   // the part between the end and the target, driven from the end towards the target: swap climb and descent
				Offer(N.Len + Len, N.Up + Down, N.Down + Up, std::max(N.Grade, R.MaxGrade));
			}
			Out[I] = Best;
		}
		return Out;
	}

	Route ToRealRoute(const std::string& A, const std::string& B, const PathCost& P, double HScale, double VScale)
	{
		Route R;
		R.A = A;
		R.B = B;
		R.Km = P.LengthM * HScale / 1000.0;
		R.ClimbUpM = P.UpM * VScale;
		R.ClimbDownM = P.DownM * VScale;
		R.MaxGradePct = P.MaxGrade * (VScale / HScale) * 100.0;
		return R;
	}
}
