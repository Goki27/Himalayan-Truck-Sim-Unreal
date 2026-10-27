#pragma once

// A graph, its network and a traffic world, built together (the network points into the graph, the world into the network).

#include "GraphBuilders.h"
#include "HtsWorld.h"

namespace HtsTestUtil
{
	using namespace Hts;

	/** The half length of the long vehicle whose swing the stop marks allow for: HTS_SWING=5.5 in the environment (experiments); the default of the network otherwise. */
	inline double SwingHalfLenForTests()
	{
		const char* S = std::getenv("HTS_SWING");
		return S != nullptr ? std::atof(S) : NetworkOptions().SwingHalfLen;
	}

	struct WorldRig
	{
		RoadGraph G;
		Network Net;
		FaultList Faults;
		TrafficWorld W;

		explicit WorldRig(RoadGraph Graph, const WorldParams& Params = WorldParams(), NetworkOptions NO = NetworkOptions()) : G(std::move(Graph))
		{
			NO.SwingHalfLen = SwingHalfLenForTests();
			Net.Build(G, NO, Faults);
			W.Init(Net, Params);
		}
		WorldRig(const WorldRig&) = delete;
		WorldRig& operator=(const WorldRig&) = delete;

		/** The connector from one road to another (the first found), or -1. */
		int Conn(int FromRoad, int ToRoad) const
		{
			for (size_t K = 0; K < G.Connectors.size(); ++K)
				if (G.Connectors[K].FromRoad == FromRoad && G.Connectors[K].ToRoad == ToRoad) return static_cast<int>(K);
			return -1;
		}
		int Type(const char* Name) const
		{
			for (size_t I = 0; I < W.Types.size(); ++I)
				if (W.Types[I].Name == Name) return static_cast<int>(I);
			return -1;
		}
		int Pers(const char* Name) const
		{
			for (size_t I = 0; I < W.Personalities.size(); ++I)
				if (W.Personalities[I].Name == Name) return static_cast<int>(I);
			return -1;
		}
		void Run(double Seconds, double Dt = 0.05)
		{
			const int N = RoundToInt(Seconds / Dt);
			for (int I = 0; I < N; ++I) W.Step(Dt);
		}
	};

	/** Traffic from outside: at every road end that is a dead end, vehicles come in at the given rate (per hour and entry), when there is room. */
	inline int FeedEntries(WorldRig& R, Rng& Rn, double VehiclesPerHourPerEntry, double Dt)
	{
		int Added = 0;
		for (const TrafficWorld::Entry& E : R.W.Entries())
		{
			if (!E.bCanEnter || !Rn.Chance(VehiclesPerHourPerEntry * Dt / 3600.0)) continue;
			const double Len = R.Net.RoadOf(E.Road).Length();
			const double S = E.End == 0 ? 8.0 : Len - 8.0;
			if (!R.W.IsFree(E.Road, E.Dir, S, 3.0, 14.0)) continue;
			if (R.W.SpawnRandom(E.Road, E.Dir, S, 8.0) > 0) ++Added;
		}
		return Added;
	}

	/** The real gap between the bodies of two vehicles in the world (0 when they touch or overlap). */
	inline double BodyGap(const TrafficWorld& W, const WorldVehicle& A, const WorldVehicle& B)
	{
		Vec2 Pa[4], Pb[4];
		const VehiclePose Qa = W.PoseOf(A), Qb = W.PoseOf(B);
		RectCorners(Qa.Position.XY(), Qa.Forward, A.Brain.HalfLen(), A.Brain.HalfWidth(), Pa);
		RectCorners(Qb.Position.XY(), Qb.Forward, B.Brain.HalfLen(), B.Brain.HalfWidth(), Pb);
		return PolygonGap(Pa, 4, Pb, 4);
	}

	/** A driver who never overtakes (he waits behind whatever is in front of him). */
	inline Personality PatientDriver()
	{
		Personality P;
		P.Name = "Patient";
		P.Weight = 0.0;
		P.Patience = Range(1.0e9, 1.0e9);
		return P;
	}
}
