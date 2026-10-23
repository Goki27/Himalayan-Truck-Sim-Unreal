#pragma once

// Random meeting scenarios shared by the fuzz and robustness tests: random roads (width in segments, lay-bys, verges with cliffs),
// random columns (1-4 vehicles each way, a player in a third of the runs). Seed and run number decide everything.

#include "MeetingSim.h"

namespace HtsTestUtil
{
	struct FuzzScenario
	{
		std::unique_ptr<Sim> World;
		std::string Description;
		int CarsUp = 0, CarsDown = 0;
		bool bPlayer = false;
	};

	/** One reproducible random scenario. World is empty when the vehicles would start off the road. */
	inline FuzzScenario MakeFuzzRun(int Run, int Seed)
	{
		FuzzScenario Out;
		Rng Rn(static_cast<uint64_t>(Seed) * 100003ULL + static_cast<uint64_t>(Run), 77);
		auto R = [&](double A, double B) { return A + Rn.NextDouble() * (B - A); };
		const double Length = R(600.0, 1400.0);
		// lane width in segments; lay-bys; verges with cliffs on the right in places
		const int Segs = Rn.RangeInt(2, 5);
		std::vector<double> SegHw(static_cast<size_t>(Segs));
		for (double& H : SegHw) H = R(1.35, 2.3);
		auto HwAt = [=](double S) { return SegHw[static_cast<size_t>(ClampInt(static_cast<int>(S / Length * Segs), 0, Segs - 1))]; };
		const int Nb = Rn.RangeInt(0, 4);
		std::vector<BayRange> BayList;
		for (int I = 0; I < Nb; ++I)
		{
			const double F = R(40.0, Length - 80.0);
			BayList.push_back({ F, F + R(8.0, 45.0), R(2.0, 3.5) });
		}
		const int VSegs = Rn.RangeInt(3, 8);
		std::vector<double> Vl(static_cast<size_t>(VSegs)), Vr(static_cast<size_t>(VSegs));
		std::vector<char> Dl(static_cast<size_t>(VSegs)), Dr(static_cast<size_t>(VSegs));
		for (int I = 0; I < VSegs; ++I)
		{
			const size_t K = static_cast<size_t>(I);
			Vl[K] = R(0.0, 2.5);
			Vr[K] = R(0.0, 2.5);
			Dl[K] = Rn.Chance(0.25) ? 1 : 0;
			Dr[K] = Rn.Chance(0.4) ? 1 : 0;
		}
		auto VergeAtFn = [=](double S)
		{
			const size_t K = static_cast<size_t>(ClampInt(static_cast<int>(S / Length * VSegs), 0, VSegs - 1));
			VergeAt V;
			V.L = Vl[K];
			V.R = Vr[K];
			V.DL = Dl[K] != 0;
			V.DR = Dr[K] != 0;
			return V;
		};
		const double Grade = R(-0.08, 0.08);
		auto W = std::make_unique<Sim>(MakeRoadFn(Length, HwAt, Grade, Bays(BayList), VergeAtFn));
		W->bPlayerObeys = true; // the fuzz player does what the HUD asks (a refusing player is his own choice, not the brain's)
		// vehicles: a climbing column low on the road, a descending one higher up, 60-140 m apart
		const int NA = Rn.RangeInt(1, 4), NB = Rn.RangeInt(1, 4);
		const double SA = R(60.0, Length * 0.4);
		const double SB = SA + R(60.0, 140.0);
		int Id = 1;
		const bool bPlayer = Rn.NextDouble() < 0.33;
		auto Make = [&](double S, int Dir)
		{
			const int Kind = Rn.RangeInt(0, 9);
			Participant P = Kind < 5 ? Car(Id, S, Dir) : Kind < 7 ? Truck(Id, S, Dir) : Kind < 9 ? Bus(Id, S, Dir) : Bike(Id, S, Dir);
			P.bVisible = Rn.NextDouble() < 0.6;
			++Id;
			return P;
		};
		double Cur = SA, PrevHl = 0.0;
		const int PlayerAt = bPlayer && NA > 1 && Rn.NextDouble() < 0.5 ? 1 : 0; // half the time the player sits BEHIND an AI vehicle (he is the wall a reversing column must respect)
		for (int I = 0; I < NA; ++I)
		{
			Participant P = Make(0.0, +1);
			Cur -= I == 0 ? 0.0 : PrevHl + P.HalfLen + R(3.0, 20.0);
			P.S = Cur;
			PrevHl = P.HalfLen;
			if (bPlayer && I == PlayerAt)
			{
				P.bIsPlayer = true;
				P.bVisible = true;
			}
			W->Ps.push_back(P);
		}
		Cur = SB;
		PrevHl = 0.0;
		for (int I = 0; I < NB; ++I)
		{
			Participant P = Make(0.0, -1);
			Cur += I == 0 ? 0.0 : PrevHl + P.HalfLen + R(3.0, 20.0);
			P.S = Cur;
			PrevHl = P.HalfLen;
			W->Ps.push_back(P);
		}
		std::string Bd;
		for (const BayRange& B : BayList) Bd += Fmt("[%.0f-%.0f +%.1f] ", B.From, B.To, B.W);
		std::string Vd;
		for (int I = 0; I < VSegs; ++I)
		{
			const size_t K = static_cast<size_t>(I);
			Vd += Fmt("%.1f%s/%.1f%s ", Vl[K], Dl[K] ? "!" : "", Vr[K], Dr[K] ? "!" : "");
		}
		std::string Veh;
		for (const Participant& P : W->Ps)
			Veh += Fmt("#%d%s %s s%.0f %s%s; ", P.Id, P.bIsPlayer ? "P" : "", P.HalfLen > 5.0 ? "bus" : P.HalfLen > 4.0 ? "truck" : P.HalfLen > 1.5 ? "car" : "bike", P.S, P.Dir > 0 ? "up" : "down",
				P.bVisible ? "" : " unseen");
		Out.Description = Fmt("run %d seed %d: road %.0f m, lane %.1f m (segments %d), bays %s, verges L/R per segment (! = cliff) %s, grade %.2f\n  vehicles: %s", Run, Seed, Length, 2.0 * HwAt(SB), Segs,
			Bd.c_str(), Vd.c_str(), Grade, Veh.c_str());
		Out.CarsUp = NA;
		Out.CarsDown = NB;
		Out.bPlayer = bPlayer;
		if (Cur > Length - 20.0 || W->Ps.back().S > Length - 20.0) return Out; // off the road: no world
		Out.World = std::move(W);
		return Out;
	}
}
