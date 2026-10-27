#include "HtsPassingPlaces.h"

#include <cstdio>
#include <deque>

namespace Hts
{
	std::vector<double> SlidingMin(const std::vector<double>& Src, int K)
	{
		const int N = static_cast<int>(Src.size());
		std::vector<double> Out(Src.size());
		if (K < 0) K = 0;
		std::deque<int> Window; // indices, values increasing from the front
		int Next = 0;
		for (int I = 0; I < N; ++I)
		{
			const int Right = I + K < N - 1 ? I + K : N - 1;
			while (Next <= Right)
			{
				while (!Window.empty() && Src[static_cast<size_t>(Window.back())] >= Src[static_cast<size_t>(Next)]) Window.pop_back();
				Window.push_back(Next);
				++Next;
			}
			while (Window.front() < I - K) Window.pop_front();
			Out[static_cast<size_t>(I)] = Src[static_cast<size_t>(Window.front())];
		}
		return Out;
	}

	PassingPlaces::PassingPlaces(const Road& InRoad, const PassingPlacesConfig& InConfig)
		: RoadPtr(&InRoad), Config(InConfig)
	{
		const int N = InRoad.Count();
		const size_t Cn = static_cast<size_t>(N);
		RoadLeft.resize(Cn);
		RoadRight.resize(Cn);
		LimitLeft.resize(Cn);
		LimitRight.resize(Cn);
		Lane.resize(Cn);
		CliffLeft.resize(Cn);
		CliffRight.resize(Cn);
		for (int I = 0; I < N; ++I)
		{
			const size_t K = static_cast<size_t>(I);
			const double Edge = InRoad.HalfWidthAtIndex(I) + Config.ShoulderUsable;
			Lane[K] = Edge;
			RoadLeft[K] = Edge + InRoad.BayLeftAtIndex(I);
			RoadRight[K] = Edge + InRoad.BayRightAtIndex(I);
			double ExtraL = InRoad.VergeLeftAtIndex(I), ExtraR = InRoad.VergeRightAtIndex(I);
			CliffLeft[K] = InRoad.DropLeftAtIndex(I) ? 1 : 0;
			CliffRight[K] = InRoad.DropRightAtIndex(I) ? 1 : 0;
			if (CliffLeft[K]) ExtraL = Min(ExtraL, Config.CliffVerge);
			if (CliffRight[K]) ExtraR = Min(ExtraR, Config.CliffVerge);
			ExtraL = Min(ExtraL, Max(0.0, Config.VergeUsableMax));
			ExtraR = Min(ExtraR, Max(0.0, Config.VergeUsableMax));
			LimitLeft[K] = RoadLeft[K] + ExtraL;
			LimitRight[K] = RoadRight[K] + ExtraR;
		}
	}

	int PassingPlaces::Bucket(double HalfLen) const
	{
		const double Sp = Spacing();
		const double V = std::ceil((HalfLen - Sp * 0.5) / Sp);
		if (!(V > 0.0)) return 0;
		return V > 1.0e6 ? 1000000 : static_cast<int>(V);
	}

	const std::vector<double>& PassingPlaces::Cached(Cache& Map, int K, const std::vector<double>& Src) const
	{
		const auto It = Map.find(K);
		if (It != Map.end()) return It->second;
		return Map.emplace(K, SlidingMin(Src, K)).first->second;
	}

	double PassingPlaces::LimitBody(double S, int Dir, double HalfLen) const
	{
		if (HalfLen <= 0.0) return Limit(S, Dir);
		const std::vector<double>& A = Dir > 0 ? Cached(LeftMin, Bucket(HalfLen), LimitLeft) : Cached(RightMin, Bucket(HalfLen), LimitRight);
		return A[static_cast<size_t>(At(S))];
	}

	double PassingPlaces::LaneLimitBody(double S, double HalfLen) const
	{
		if (HalfLen <= 0.0) return LaneLimit(S);
		return Cached(LaneMin, Bucket(HalfLen), Lane)[static_cast<size_t>(At(S))];
	}

	double PassingPlaces::MinLimit(double Sa, double Sb, int Dir) const
	{
		const double Lo = Min(Sa, Sb), Hi = Max(Sa, Sb);
		double M = Unlimited;
		for (double X = Lo; X <= Hi + 0.01; X += Spacing()) M = Min(M, Limit(X, Dir));
		return M == Unlimited ? Limit(Lo, Dir) : M;
	}

	double PassingPlaces::MinWidth(double Sa, double Sb, double Body) const
	{
		const double Lo = Min(Sa, Sb), Hi = Max(Sa, Sb);
		double M = Unlimited;
		const std::vector<double>& L = Body > 0.0 ? Cached(LeftMin, Bucket(Body), LimitLeft) : LimitLeft;
		const std::vector<double>& R = Body > 0.0 ? Cached(RightMin, Bucket(Body), LimitRight) : LimitRight;
		for (double X = Lo; X <= Hi + 0.01; X += Spacing())
		{
			const size_t I = static_cast<size_t>(At(X));
			M = Min(M, L[I] + R[I] - Sweep(X, Body));
		}
		return M == Unlimited ? Width(Lo) : M;
	}

	double PassingPlaces::Sweep(double X, double Body) const
	{
		return Body > 0.0 ? Min(1.6, Body * Body * RoadPtr->AbsCurvature(X)) : 0.0;
	}

	bool PassingPlaces::SpotFits(double S, int Dir, double HalfLen, double PasserHalfLen, double Need, double LeadIn, double ActualTuck) const
	{
		const double A = S - Dir * (HalfLen + PasserHalfLen);
		const double B = S + Dir * (HalfLen + PasserHalfLen + LeadIn);
		const double Lo = Min(A, B), Hi = Max(A, B);
		if (Lo < 1.0 || Hi > RoadPtr->Length() - 1.0) return false;
		// The stopped vehicle's outer edge: the AI tucks to the limit; the player stands where he stands (ActualTuck = his outer edge
		// from the centre line) - we cannot make him pull in, so a spot only counts if the passer gets past him on his current line.
		const double Tuck = IsNaN(ActualTuck) ? LimitBody(S, Dir, HalfLen) : ActualTuck;
		const std::vector<double>& Passer = Dir > 0 ? Cached(RightMin, Bucket(PasserHalfLen), LimitRight) : Cached(LeftMin, Bucket(PasserHalfLen), LimitLeft); // the passer's left is my right
		// the player's actual edge already holds his own truck's swing on a bend (RoadLocator::MakePlayerBody): only the passer's counts.
		// shortcut: a spot he is asked to back up to is judged with the swing where he stands now; upgrade if a playtest shows a pass
		// clipping him after he reversed onto a tighter bend
		const double Body = IsNaN(ActualTuck) ? Max(HalfLen, PasserHalfLen) : PasserHalfLen;
		for (double X = Lo; X <= Hi + 0.01; X += Spacing())
			if (Tuck + Passer[static_cast<size_t>(At(X))] - Sweep(X, Body) < Need) return false;
		return true;
	}

	double PassingPlaces::EdgeD(double S, int Dir, double HalfWidth, double Onto, double Margin, double HalfLen) const
	{
		const double Ln = LaneLimitBody(S, HalfLen), Lim = LimitBody(S, Dir, HalfLen);
		const double O = Clamp(Onto, 0.0, Max(0.0, Lim - Ln));
		return -static_cast<double>(Dir) * Max(0.0, Ln + O - HalfWidth - Margin);
	}

	std::string PassingPlaces::Stats() const
	{
		const int N = RoadPtr->Count();
		int Ok = 0, Runs = 0;
		bool bInRun = false;
		double RunLen = 0.0;
		for (int I = 0; I < N; ++I)
		{
			const bool bFits = LimitLeft[static_cast<size_t>(I)] + LimitRight[static_cast<size_t>(I)] >= 4.8;
			if (bFits)
			{
				++Ok;
				RunLen += Spacing();
				if (!bInRun)
				{
					++Runs;
					bInRun = true;
				}
			}
			else
			{
				bInRun = false;
			}
		}
		char Buf[160];
		std::snprintf(Buf, sizeof(Buf), "truck+car fit on %.0f%% of the road in %d places (avg %.0f m)", 100.0 * Ok / static_cast<double>(N > 0 ? N : 1), Runs,
			Runs > 0 ? RunLen / Runs : 0.0);
		return Buf;
	}
}
