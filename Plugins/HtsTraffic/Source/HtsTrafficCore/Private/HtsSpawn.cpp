#include "HtsSpawn.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace Hts
{
	double HourDensityFactor(double Hour)
	{
		static const double Table[24] = { 0.30, 0.22, 0.18, 0.16, 0.22, 0.40, 0.75, 0.95, 1.20, 1.20, 1.10, 1.00,
			0.95, 0.90, 0.90, 1.00, 1.10, 1.20, 1.20, 0.90, 0.65, 0.50, 0.40, 0.34 };
		if (!(Hour == Hour) || Hour > 1.0e9 || Hour < -1.0e9) Hour = 12.0;
		double H = std::fmod(Hour, 24.0);
		if (H < 0.0) H += 24.0;
		const int I = static_cast<int>(H) % 24;
		const double T = H - std::floor(H);
		return Table[I] + (Table[(I + 1) % 24] - Table[I]) * T;
	}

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

	int LoadTownHotspots(std::string_view Text, std::vector<SpawnHotspot>& Out)
	{
		// a scan of the places file, not a JSON parser: each place is an object with "type" before its "x" and "y" (the world build writes them in
		// that order); the kind decides the radius and the factor, everything else is skipped (shortcut: a key order the build does not write is
		// read as "no x", upgrade to the graph loader's parser if the file ever changes shape)
		const auto NumberAfter = [&Text](size_t From, size_t Until, const char* Key, double& Value) -> bool
		{
			const size_t K = Text.find(Key, From);
			if (K == std::string_view::npos || K >= Until) return false;
			size_t P = Text.find(':', K);
			if (P == std::string_view::npos || P >= Until) return false;
			++P;
			while (P < Until && (Text[P] == ' ' || Text[P] == '\t' || Text[P] == '\n' || Text[P] == '\r')) ++P;
			if (P >= Until) return false;
			const std::string Num(Text.substr(P, std::min<size_t>(32, Until - P)));
			char* End = nullptr;
			Value = std::strtod(Num.c_str(), &End);
			return End != Num.c_str() && IsFinite(Value);
		};
		int Added = 0;
		size_t Pos = Text.find("\"type\"");
		while (Pos != std::string_view::npos)
		{
			const size_t Next = Text.find("\"type\"", Pos + 6);
			const size_t Until = Next == std::string_view::npos ? Text.size() : Next;
			const size_t Q0 = Text.find('"', Text.find(':', Pos) + 1);
			const size_t Q1 = Q0 == std::string_view::npos ? std::string_view::npos : Text.find('"', Q0 + 1);
			if (Q0 != std::string_view::npos && Q1 != std::string_view::npos && Q1 < Until)
			{
				const std::string_view Kind = Text.substr(Q0 + 1, Q1 - Q0 - 1);
				SpawnHotspot H;
				bool bTown = true;
				if (Kind == "city") { H.Radius = 1500.0; H.Factor = 2.0; }
				else if (Kind == "town") { H.Radius = 700.0; H.Factor = 1.6; }
				else if (Kind == "suburb") { H.Radius = 500.0; H.Factor = 1.4; }
				else bTown = false;
				double X = 0.0, Y = 0.0;
				if (bTown && NumberAfter(Q1, Until, "\"x\"", X) && NumberAfter(Q1, Until, "\"y\"", Y))
				{
					H.Position = Vec2(X, Y);
					Out.push_back(H);
					++Added;
				}
			}
			Pos = Next;
		}
		return Added;
	}

	int SpawnPlanner::Welcome(TrafficWorld& W, const SpawnObserver& Observer, int OwnRoad, int Count, double Radius, double MinGap)
	{
		if (Net == nullptr || Count <= 0 || !IsFinite(Observer.Position.X) || !IsFinite(Observer.Position.Y)) return 0;
		// the samples within reach, nearest first; his own road is the one named, else the road of the nearest sample
		struct Pick
		{
			int Sample;
			double Dist;
		};
		std::vector<Pick> Near;
		const int64_t Cx0 = static_cast<int64_t>(std::floor((Observer.Position.X - Radius) / CellSize)), Cx1 = static_cast<int64_t>(std::floor((Observer.Position.X + Radius) / CellSize));
		const int64_t Cy0 = static_cast<int64_t>(std::floor((Observer.Position.Y - Radius) / CellSize)), Cy1 = static_cast<int64_t>(std::floor((Observer.Position.Y + Radius) / CellSize));
		for (int64_t Cx = Cx0; Cx <= Cx1; ++Cx)
			for (int64_t Cy = Cy0; Cy <= Cy1; ++Cy)
			{
				const auto It = Grid.find(Cx * 1000003 + Cy);
				if (It == Grid.end()) continue;
				for (int K : It->second)
				{
					const double D = (Samples[static_cast<size_t>(K)].Where - Observer.Position).Length();
					if (D <= Radius) Near.push_back({ K, D });
				}
			}
		if (Near.empty()) return 0;
		std::sort(Near.begin(), Near.end(), [](const Pick& A, const Pick& B) { return A.Dist < B.Dist; });
		if (OwnRoad < 0) OwnRoad = Samples[static_cast<size_t>(Near.front().Sample)].Road;
		double S0 = Unlimited;
		for (const Pick& P : Near)
			if (Samples[static_cast<size_t>(P.Sample)].Road == OwnRoad) { S0 = Samples[static_cast<size_t>(P.Sample)].S; break; }
		// behind him and ahead of him in turn, on his road first; a sample on another road only when his own has no place left on that side
		std::vector<Pick> Side[2];
		for (const Pick& P : Near)
		{
			const Sample& S = Samples[static_cast<size_t>(P.Sample)];
			if (P.Dist < MinGap) continue;
			const bool bOwn = S.Road == OwnRoad;
			const int Which = bOwn ? (S.S < S0 ? 0 : 1) : (Side[0].size() <= Side[1].size() ? 0 : 1);
			Side[Which].push_back({ P.Sample, bOwn ? P.Dist : P.Dist + Radius }); // other roads sort after his own
		}
		for (std::vector<Pick>& V : Side) std::sort(V.begin(), V.end(), [](const Pick& A, const Pick& B) { return A.Dist < B.Dist; });
		std::vector<Vec2> Placed;
		int Put = 0, Turn = 0;
		size_t Cursor[2] = { 0, 0 };
		while (Put < Count && (Cursor[0] < Side[0].size() || Cursor[1] < Side[1].size()))
		{
			const int Which = Cursor[Turn] < Side[Turn].size() ? Turn : 1 - Turn;
			Turn = 1 - Turn;
			const Sample& S = Samples[static_cast<size_t>(Side[Which][Cursor[Which]++].Sample)];
			bool bTooNear = false;
			for (const Vec2& P : Placed) bTooNear |= (P - S.Where).Length() < MinGap;
			if (bTooNear) continue;
			const Road& Rd = Net->RoadOf(S.Road);
			const double Len = Rd.Length();
			const double At = Clamp(S.S, 8.0, Max(Len - 8.0, 8.0));
			int Dir = (Put % 2 == 0) ? 1 : -1; // some go his way, some come at him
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
			++Put;
			++StatsData.Spawned;
			Placed.push_back(S.Where);
			const double D = (S.Where - Observer.Position).Length();
			if (Log.size() < Params.LogLimit) Log.push_back({ Clock, Id, S.Road, Dir, At, V0, D, TierOf(D) });
		}
		return Put;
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
				if ((Rd.FlagsAt(S.S) & RoadFlag::Hairpin) != 0) continue; // nothing is born inside a switchback (D79): the bend wait is judged on the way in
				S.Where = Rd.Pos(S.S, 0.0).XY();
				S.PerSample = static_cast<float>(PerKm * Step / 1000.0);
				if (!IsFinite(S.Where.X) || !IsFinite(S.Where.Y)) continue;
				// in a town the road is busier: the strongest hotspot the sample lies in (shortcut: every sample against every hotspot, about 200 towns
				// on the whole map and 0.1 s at load; a grid when the places file grows)
				double Factor = 1.0;
				for (const SpawnHotspot& H : Params.Hotspots)
					if (H.Factor > Factor && (S.Where - H.Position).Length() <= H.Radius) Factor = H.Factor;
				S.PerSample = static_cast<float>(S.PerSample * Factor);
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
		const double TimeFactor = Params.HourOfDay >= 0.0 ? HourDensityFactor(Params.HourOfDay) : (Params.bNight ? Params.NightFactor : 1.0);
		const double Factor = Pf.DensityScale * TimeFactor;
		const double CreditCap = Max(2.0, Pf.SpawnsPerSecond); // a second of credit at most: nothing pops in a crowd after a quiet spell
		const auto Seen = [&](const Vec2& P) { return IsVisible != nullptr && NearestObserver(P, Obs) < Params.VisibleSpawnLimit && IsVisible(P); };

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
		// the caps are one cap (D77): vehicles that drive inward empty the outer tiers, which would refill while the inner one overflows (375 vehicles on a
		// 328 profile in the producer's Play), so no spawn past the sum of the capped targets, whatever a tier's own deficit says
		int Room = 0;
		for (int T = 0; T < 3; ++T) Room += StatsData.TierTarget[T] - Count[T];

		// spawn, by the deficit of each tier, at the credit the rate allows
		SpawnCredit = bPrefill ? 1.0e9 : Min(SpawnCredit + Pf.SpawnsPerSecond * Interval, CreditCap);
		while (SpawnCredit >= 1.0 && Room > 0)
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
				if ((Rd.FlagsAt(At) & RoadFlag::Hairpin) != 0) continue; // the jitter never lands a vehicle inside a switchback either (D79)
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
				--Room;
				if (Log.size() < Params.LogLimit) Log.push_back({ Clock, Id, S.Road, Dir, At, V0, D, TierOf(D) });
			}
			--Deficit[T]; // this vehicle is placed, or the tier has no room that is free and out of sight
			if (bPlaced && !bPrefill) SpawnCredit -= 1.0;
		}
		for (int T = 0; T < 3; ++T) StatsData.TierCount[T] = Count[T];
		if (bPrefill) SpawnCredit = RemoveCredit = 0.0; // the unlimited credit of the prefill is not carried on
	}
}
