#pragma once

// A synthetic world for the meeting director: a few roads, vehicles, and a minimal mover that executes the director's plans (drive
// to the spot, reverse when there is room behind, never into anyone). Port of the Sim class of the first brain's self-test; the
// cases and the fuzz run use it.

#include "HtsMeetingDirector.h"
#include "HtsRandom.h"
#include "RoadBuilders.h"

#include <memory>
#include <unordered_map>
#include <unordered_set>

namespace HtsTestUtil
{
	using namespace Hts;

	struct Sim
	{
		std::vector<std::unique_ptr<TestRoad>> Roads; // the index is the road id
		std::vector<Participant> Ps;
		MeetingDirector Dir;
		double Time = 0.0;
		int Collisions = 0;
		bool bPlayerDrives = true, bPlayerObeys = false;
		std::unordered_set<int> Frozen;
		std::unordered_map<int, double> FirstReverse;

		explicit Sim(std::unique_ptr<TestRoad> Main) { Roads.push_back(std::move(Main)); }

		int AddRoad(std::unique_ptr<TestRoad> R)
		{
			Roads.push_back(std::move(R));
			return static_cast<int>(Roads.size()) - 1;
		}
		TestRoad& Main() { return *Roads[0]; }
		const PassingPlaces* PlacesOf(int RoadId) const
		{
			if (RoadId < 0 || RoadId >= static_cast<int>(Roads.size())) return nullptr;
			return &Roads[static_cast<size_t>(RoadId)]->Places;
		}
		Participant P(int Id) const
		{
			for (const Participant& X : Ps)
				if (X.Id == Id) return X;
			return Participant();
		}
		bool Has(int Id) const
		{
			for (const Participant& X : Ps)
				if (X.Id == Id) return true;
			return false;
		}
		Plan PlanOf(int Id) const { return Dir.PlanFor(Id); }
		bool Passed(int A, int B) const
		{
			const Participant PA = P(A), PB = P(B);
			return PA.S - PA.HalfLen > PB.S + PB.HalfLen;
		}
		bool Resolved(int A, int B) const { return Dir.Meetings().empty() && Passed(A, B); }
		int IndexOf(int Id) const
		{
			for (size_t I = 0; I < Ps.size(); ++I)
				if (Ps[I].Id == Id) return static_cast<int>(I);
			return -1;
		}

		void Run(double Seconds, double Dt = 0.1)
		{
			const int N = RoundToInt(Seconds / Dt);
			for (int I = 0; I < N; ++I) Step(Dt);
		}

		void Step(double Dt)
		{
			Dir.Step(Ps, [this](int RoadId) { return PlacesOf(RoadId); }, Time);
			for (size_t I = 0; I < Ps.size(); ++I)
			{
				Participant Pt = Ps[I];
				const Plan Pl = Dir.PlanFor(Pt.Id);
				if (Pl.Role == BrainRole::Respawn)
				{
					Ps.erase(Ps.begin() + static_cast<std::ptrdiff_t>(I));
					--I;
					continue;
				}
				double Want;
				const bool bFree = Pl.Role == BrainRole::None || Pl.Role == BrainRole::Pass || Pl.Role == BrainRole::Hold || Pl.Role == BrainRole::Squeeze || Pl.Role == BrainRole::Crawl;
				if (Pt.bIsPlayer && !bPlayerDrives && Pl.Role != BrainRole::PlayerReverse)
				{
					Want = 0.0;
				}
				else if (bFree)
				{
					Want = Min(8.0, Pl.SpeedCap);
					if (!IsNaN(Pl.StopAtS))
					{
						const double StopIn = (Pl.StopAtS - Pt.S) * Pt.Dir - Pt.HalfLen; // the front stops at StopAtS
						Want = StopIn > 0.2 ? Min(Want, std::sqrt(2.0 * 2.5 * StopIn)) : 0.0;
					}
				}
				else if (Pl.Role == BrainRole::PullAhead)
				{
					const double To = (Pl.TargetS - Pt.S) * Pt.Dir;
					Want = To > 0.3 ? Min(6.0, std::sqrt(2.0 * 2.5 * To)) : 0.0;
				}
				else if (Pl.Role == BrainRole::Reverse || (Pl.Role == BrainRole::PlayerReverse && bPlayerObeys))
				{
					const double To = (Pt.S - Pl.TargetS) * Pt.Dir;
					Want = To > 0.3 && Pl.SpeedCap > 0.0 ? -1.6 : 0.0;
				}
				else
				{
					Want = 0.0;
				}
				if (Frozen.count(Pt.Id) != 0) Want = 0.0;
				// never into anyone: a body in my lateral path closer than 2 m stops me (ahead, or behind when reversing)
				if (Want > 0.0)
				{
					const double G = GapAlong(Pt, +1);
					Want = G < 2.0 ? 0.0 : Min(Want, G - 2.0);
				}
				if (Want < 0.0 && GapAlong(Pt, -1) < 2.0) Want = 0.0;
				if (Want < 0.0 && FirstReverse.count(Pt.Id) == 0) FirstReverse[Pt.Id] = Time;
				Pt.V = Want;
				Pt.S += Pt.Dir * Want * Dt;
				if (!IsNaN(Pl.DTarget)) Pt.D = MoveTowards(Pt.D, Pl.DTarget, 1.2 * Dt);
				Ps[I] = Pt;
			}
			for (size_t I = 0; I < Ps.size(); ++I)
				for (size_t J = I + 1; J < Ps.size(); ++J)
				{
					const Participant& A = Ps[I];
					const Participant& B = Ps[J];
					if (A.Road == B.Road && std::fabs(A.D - B.D) < A.HalfWidth + B.HalfWidth && std::fabs(A.S - B.S) < A.HalfLen + B.HalfLen) ++Collisions;
				}
			Time += Dt;
		}

		double GapAlong(const Participant& Pt, int Sign) const
		{
			double Best = Unlimited;
			for (const Participant& O : Ps)
			{
				if (O.Id == Pt.Id || O.Road != Pt.Road || std::fabs(O.D - Pt.D) >= O.HalfWidth + Pt.HalfWidth + 0.05) continue;
				const double Ds = (O.S - Pt.S) * Pt.Dir * Sign;
				if (Ds <= 0.0) continue;
				Best = Min(Best, Ds - O.HalfLen - Pt.HalfLen);
			}
			return Best;
		}
	};

	// every vehicle starts rolling (v 8 m/s): a meeting begins between moving vehicles, never between parked ones
	inline Participant Car(int Id, double S, int Dir, int Road = 0)
	{
		Participant P;
		P.Id = Id;
		P.Road = Road;
		P.S = S;
		P.Dir = Dir;
		P.HalfLen = 2.1;
		P.HalfWidth = 0.9;
		P.bVisible = true;
		P.D = -Dir * 0.5;
		P.V = 8.0;
		return P;
	}
	inline Participant Truck(int Id, double S, int Dir, int Road = 0)
	{
		Participant P = Car(Id, S, Dir, Road);
		P.HalfLen = 4.5;
		P.HalfWidth = 1.25;
		P.bHeavy = true;
		return P;
	}
	inline Participant Bus(int Id, double S, int Dir, int Road = 0)
	{
		Participant P = Car(Id, S, Dir, Road);
		P.HalfLen = 5.5;
		P.HalfWidth = 1.25;
		P.bHeavy = true;
		return P;
	}
	inline Participant Bike(int Id, double S, int Dir, int Road = 0)
	{
		Participant P = Car(Id, S, Dir, Road);
		P.HalfLen = 1.0;
		P.HalfWidth = 0.4;
		P.bTwoWheeler = true;
		P.D = -Dir * 0.8;
		return P;
	}

	/** The standard narrow hill road: 800 m, 3.2 m lane, climbing with the road (grade 0.06). */
	inline std::unique_ptr<Sim> Narrow(const std::vector<BayRange>& BayList = {})
	{
		return std::make_unique<Sim>(MakeRoad(800.0, 1.6, 0.06, BayList.empty() ? std::function<double(double)>() : Bays(BayList)));
	}

	constexpr double RoadEdge = 1.6 + 0.32 - 0.9 - 0.15; // a car's centre with its wheels on the standard road's edge: 0.87
}
