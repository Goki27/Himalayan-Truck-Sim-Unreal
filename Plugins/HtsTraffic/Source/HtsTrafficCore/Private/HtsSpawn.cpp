#include "HtsSpawn.h"

#include <algorithm>

namespace Hts
{
	SpawnProfile ProfileFor(QualityLevel Level)
	{
		SpawnProfile P;
		switch (Level)
		{
		case QualityLevel::Low:
			P = { { 150.0, 600.0, 1500.0 }, { 8, 24, 40 }, { 20.0, 5.0, 1.0 }, 0.5, 2.0 };
			break;
		case QualityLevel::Medium:
			P = { { 200.0, 900.0, 2500.0 }, { 16, 56, 90 }, { 30.0, 8.0, 2.0 }, 0.75, 4.0 };
			break;
		case QualityLevel::High:
			P = { { 250.0, 1200.0, 4000.0 }, { 28, 100, 200 }, { 30.0, 10.0, 2.0 }, 1.0, 6.0 };
			break;
		case QualityLevel::Epic:
			P = { { 300.0, 1600.0, 6000.0 }, { 40, 160, 320 }, { 30.0, 15.0, 4.0 }, 1.2, 8.0 };
			break;
		}
		return P;
	}

	int64_t SpawnPlanner::CellKey(double X, double Y)
	{
		return static_cast<int64_t>(std::floor(X / CellSize)) * 1000003 + static_cast<int64_t>(std::floor(Y / CellSize));
	}

	double SpawnPlanner::NearestObserver(const Vec2& P, const std::vector<SpawnObserver>& Observers)
	{
		double Best = Unlimited;
		for (const SpawnObserver& O : Observers) Best = Min(Best, (P - O.Position).Length());
		return Best;
	}

	void SpawnPlanner::Init(const Network& InNet, const SpawnParams& InParams)
	{
		Net = &InNet;
		Params = InParams;
		Random.Seed(Params.Seed, 29);
		Samples.clear();
		Grid.clear();
		Log.clear();
		StatsData = SpawnStats();
		Clock = Since = SpawnCredit = RemoveCredit = 0.0;
		const double Spacing = Max(Params.SampleSpacing, 5.0);
		for (int R = 0; R < InNet.GraphRoadCount(); ++R)
		{
			const Road& Rd = InNet.RoadOf(R);
			const double Len = Rd.Length();
			if (!(Len >= Params.MinRoadLength) || !IsFinite(Len)) continue;
			const double PerKm = Params.VehiclesPerKm[ClampInt(InNet.GraphRoadOf(R).Cls, 0, 5)];
			if (!(PerKm > 0.0)) continue;
			const int N = std::max(1, RoundToInt(Len / Spacing));
			const double Step = Len / N;
			for (int K = 0; K < N; ++K)
			{
				Sample S;
				S.Road = R;
				S.S = (K + 0.5) * Step;
				S.Where = Rd.Pos(S.S, 0.0).XY();
				S.PerSample = static_cast<float>(PerKm * Step / 1000.0);
				if (!IsFinite(S.Where.X) || !IsFinite(S.Where.Y)) continue;
				Grid[CellKey(S.Where.X, S.Where.Y)].push_back(static_cast<int>(Samples.size()));
				Samples.push_back(S);
			}
		}
	}

	void SpawnPlanner::Update(TrafficWorld& W, const std::vector<SpawnObserver>& Observers, double Dt, const std::function<bool(const Vec2&)>& IsVisible)
	{
		if (Net == nullptr || !IsFinite(Dt) || Dt <= 0.0) return;
		Clock += Dt;
		Since += Dt;
		if (Since < Params.PlanInterval) return;
		const double Interval = Since;
		Since = 0.0;
		Plan(W, Observers, Interval, false, IsVisible);
	}

	void SpawnPlanner::Prefill(TrafficWorld& W, const std::vector<SpawnObserver>& Observers, const std::function<bool(const Vec2&)>& IsVisible)
	{
		if (Net == nullptr) return;
		Plan(W, Observers, 0.0, true, IsVisible);
	}

	void SpawnPlanner::Plan(TrafficWorld& W, const std::vector<SpawnObserver>& Observers, double Interval, bool bPrefill, const std::function<bool(const Vec2&)>& IsVisible)
	{
		const SpawnProfile& Pf = Params.Profile;
		std::vector<SpawnObserver> Obs;
		for (const SpawnObserver& O : Observers)
			if (IsFinite(O.Position.X) && IsFinite(O.Position.Y)) Obs.push_back(O);
		if (Obs.empty()) return;
		W.Params.bNight = Params.bNight;
		const double Outer = Pf.Radius[2];
		const double Despawn = Outer + Params.DespawnMargin;
		const double Inner = bPrefill ? Params.PrefillInner : Params.RingInner;
		const double Factor = Pf.DensityScale * (Params.bNight ? Params.NightFactor : 1.0);
		const double CreditCap = Max(2.0, Pf.SpawnsPerSecond); // a second of credit at most: nothing pops in a crowd after a quiet spell
		const auto Seen = [&](const Vec2& P) { return IsVisible != nullptr && IsVisible(P); };

		// the vehicles there are: per tier, and the ones that are far and unseen
		int Count[3] = { 0, 0, 0 };
		std::vector<int> Gone;
		for (int I = 0; I < W.VehicleCount(); ++I)
		{
			const WorldVehicle& V = W.VehicleAt(I);
			const Vec2 P = W.PoseOf(V).Position.XY();
			const double D = NearestObserver(P, Obs);
			if (D > Despawn && !Seen(P)) Gone.push_back(V.Brain.Id);
			else ++Count[static_cast<int>(TierOf(D))];
		}
		RemoveCredit = bPrefill ? 1.0e9 : Min(RemoveCredit + Pf.SpawnsPerSecond * Interval, CreditCap);
		for (int Id : Gone)
		{
			if (RemoveCredit < 1.0) break;
			W.Remove(Id);
			++StatsData.Removed;
			RemoveCredit -= 1.0;
		}

		// the places a vehicle may be put, by tier, and the density they ask for
		std::vector<int> Cand[3];
		std::vector<double> Cum[3];
		double Expected[3] = { 0.0, 0.0, 0.0 };
		std::vector<char> Done(Samples.size(), 0);
		for (const SpawnObserver& O : Obs)
		{
			const int64_t Cx0 = static_cast<int64_t>(std::floor((O.Position.X - Outer) / CellSize)), Cx1 = static_cast<int64_t>(std::floor((O.Position.X + Outer) / CellSize));
			const int64_t Cy0 = static_cast<int64_t>(std::floor((O.Position.Y - Outer) / CellSize)), Cy1 = static_cast<int64_t>(std::floor((O.Position.Y + Outer) / CellSize));
			for (int64_t Cx = Cx0; Cx <= Cx1; ++Cx)
				for (int64_t Cy = Cy0; Cy <= Cy1; ++Cy)
				{
					const auto It = Grid.find(Cx * 1000003 + Cy);
					if (It == Grid.end()) continue;
					for (int K : It->second)
					{
						if (Done[static_cast<size_t>(K)] != 0) continue;
						Done[static_cast<size_t>(K)] = 1;
						const Sample& S = Samples[static_cast<size_t>(K)];
						const double D = NearestObserver(S.Where, Obs);
						if (D > Outer) continue;
						const int T = static_cast<int>(TierOf(D));
						Expected[T] += S.PerSample * Factor;
						if (D >= Inner)
						{
							Cand[T].push_back(K);
							Cum[T].push_back((Cum[T].empty() ? 0.0 : Cum[T].back()) + S.PerSample);
						}
					}
				}
		}
		int Deficit[3];
		for (int T = 0; T < 3; ++T)
		{
			const int Cap = RoundToInt(Pf.MaxVehicles[T] * Clamp(Params.TierScale[T], 0.0, 1.0));
			StatsData.TierTarget[T] = std::min(Cap, RoundToInt(Expected[T]));
			Deficit[T] = std::max(0, StatsData.TierTarget[T] - Count[T]);
		}

		// spawn, by the deficit of each tier, at the credit the rate allows
		SpawnCredit = bPrefill ? 1.0e9 : Min(SpawnCredit + Pf.SpawnsPerSecond * Interval, CreditCap);
		while (SpawnCredit >= 1.0)
		{
			const int Total = Deficit[0] + Deficit[1] + Deficit[2];
			if (Total <= 0) break;
			double X = Random.NextDouble() * Total;
			int T = 0;
			while (T < 2 && X >= Deficit[T])
			{
				X -= Deficit[T];
				++T;
			}
			if (Cand[T].empty())
			{
				Deficit[T] = 0;
				continue;
			}
			bool bPlaced = false;
			for (int Try = 0; Try < Params.MaxTriesPerSpawn && !bPlaced; ++Try)
			{
				const double Pick = Random.NextDouble() * Cum[T].back();
				const size_t K = static_cast<size_t>(std::lower_bound(Cum[T].begin(), Cum[T].end(), Pick) - Cum[T].begin());
				const Sample& S = Samples[Cand[T][std::min(K, Cand[T].size() - 1)]];
				const Road& Rd = Net->RoadOf(S.Road);
				const double Len = Rd.Length();
				const double At = Clamp(S.S + Random.Range(-0.5 * Params.SampleSpacing, 0.5 * Params.SampleSpacing), 8.0, Max(Len - 8.0, 8.0));
				const Vec2 P = Rd.Pos(At, 0.0).XY();
				const double D = NearestObserver(P, Obs);
				if (D < Inner || D > Outer || Seen(P)) continue;
				int Dir = Random.Chance(0.5) ? 1 : -1;
				if (!W.RoadAllowsDir(S.Road, Dir)) Dir = -Dir;
				if (!W.RoadAllowsDir(S.Road, Dir)) continue;
				const double Limit = Net->SpeedLimitMs(S.Road, At);
				const double V0 = Clamp(Params.FlowSpeedShare * (Limit > 0.0 ? Limit : 11.0), 2.0, 16.0);
				const int Id = W.SpawnRandom(S.Road, Dir, At, V0);
				if (Id <= 0)
				{
					++StatsData.Refused;
					continue;
				}
				bPlaced = true;
				++StatsData.Spawned;
				++Count[static_cast<int>(TierOf(D))];
				if (Log.size() < Params.LogLimit) Log.push_back({ Clock, Id, S.Road, Dir, At, V0, D, TierOf(D) });
			}
			--Deficit[T]; // this vehicle is placed, or the tier has no room that is free and out of sight
			if (bPlaced && !bPrefill) SpawnCredit -= 1.0;
		}
		for (int T = 0; T < 3; ++T) StatsData.TierCount[T] = Count[T];
		if (bPrefill) SpawnCredit = RemoveCredit = 0.0; // the unlimited credit of the prefill is not carried on
	}
}
