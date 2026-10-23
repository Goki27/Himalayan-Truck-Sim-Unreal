#pragma once

// Random hill-road scenarios for the whole brain: real Drivers (types, personalities, the single-driver rules) plus the meeting
// director, on roads with random widths, lay-bys, verges and cliffs. Seed and run number decide everything.

#include "DriveSim.h"
#include "HtsRandom.h"

namespace HtsTestUtil
{
	struct DriverScenario
	{
		std::unique_ptr<DriveSim> World;
		std::string Description;
		double Length = 0.0;
		int Up = 0, Down = 0;
		std::vector<std::pair<int, int>> Pairs; // (id going up, id coming down) that have to get past each other
		bool bPlayer = false;
	};

	inline DriverScenario MakeDriverRun(int Run, int Seed, bool bAllowPlayer)
	{
		DriverScenario Out;
		Rng Rn(static_cast<uint64_t>(Seed) * 7919ULL + static_cast<uint64_t>(Run), 91);
		auto R = [&](double A, double B) { return A + Rn.NextDouble() * (B - A); };
		const double Length = R(700.0, 1500.0);
		const int Segs = Rn.RangeInt(2, 5);
		std::vector<double> SegHw(static_cast<size_t>(Segs));
		for (double& H : SegHw) H = R(1.4, 2.4);
		auto HwAt = [=](double S) { return SegHw[static_cast<size_t>(ClampInt(static_cast<int>(S / Length * Segs), 0, Segs - 1))]; };
		const int Nb = Rn.RangeInt(0, 4);
		std::vector<BayRange> BayList;
		for (int I = 0; I < Nb; ++I)
		{
			const double F = R(40.0, Length - 90.0);
			BayList.push_back({ F, F + R(10.0, 45.0), R(2.0, 3.5) });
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
		auto W = std::make_unique<DriveSim>(MakeRoadFn(Length, HwAt, Grade, Bays(BayList), VergeAtFn));
		const int NA = Rn.RangeInt(1, 3), NB = Rn.RangeInt(1, 3);
		const double SA = R(60.0, Length * 0.35);
		const double SB = SA + R(80.0, 200.0);
		auto Pick = [&](double S, int Dir)
		{
			const int Kind = Rn.RangeInt(0, 9);
			const char* Type = Kind < 3 ? "Hatchback" : Kind < 5 ? "Sedan" : Kind < 7 ? "Medium truck" : Kind < 9 ? "Hill bus" : "Motorbike";
			const Personality* P = PickPersonality(W->Personalities, Rn);
			const bool bSingle = W->MainRoad().TheRoad.SingleLane(S);
			const VehicleType* T = W->TypeNamed(Type);
			const double V0 = Min(T->MaxSpeedKmh / 3.6 * 0.6, bSingle ? 6.0 : 10.0);
			const double Hw = W->MainRoad().TheRoad.HalfWidth(S);
			const double D0 = bSingle ? -Dir * 0.5 : -Dir * Min(Hw * 0.5, Hw - T->Width * 0.5 - 0.15);
			return &W->Add(Type, P->Name.c_str(), S, Dir, V0, D0, 0, Rn.NextU32() | 1u);
		};
		double Cur = SA, PrevHl = 0.0;
		std::vector<int> UpIds, DownIds;
		for (int I = 0; I < NA; ++I)
		{
			Driver* D = Pick(Cur, +1);
			if (I > 0)
			{
				Cur -= PrevHl + D->HalfLen() + R(4.0, 20.0);
				D->S = Cur;
			}
			PrevHl = D->HalfLen();
			UpIds.push_back(D->Id);
		}
		Cur = SB;
		PrevHl = 0.0;
		for (int I = 0; I < NB; ++I)
		{
			Driver* D = Pick(Cur, -1);
			if (I > 0)
			{
				Cur += PrevHl + D->HalfLen() + R(4.0, 20.0);
				D->S = Cur;
			}
			PrevHl = D->HalfLen();
			DownIds.push_back(D->Id);
		}
		if (Cur > Length - 30.0)
		{
			Out.Length = Length;
			return Out;
		}
		for (int A : UpIds)
			for (int B : DownIds) Out.Pairs.push_back({ A, B });
		std::string Bd;
		for (const BayRange& B : BayList) Bd += Fmt("[%.0f-%.0f +%.1f] ", B.From, B.To, B.W);
		std::string Vd;
		for (int I = 0; I < VSegs; ++I)
		{
			const size_t K = static_cast<size_t>(I);
			Vd += Fmt("%.1f%s/%.1f%s ", Vl[K], Dl[K] ? "!" : "", Vr[K], Dr[K] ? "!" : "");
		}
		std::string Veh;
		for (const auto& D : W->Drivers) Veh += Fmt("#%d %s/%s s%.0f %s; ", D->Id, D->Type->Name.c_str(), D->Pers.Name.c_str(), D->S, D->Dir > 0 ? "up" : "down");
		Out.Description = Fmt("run %d seed %d: road %.0f m, lane %.1f m (segments %d), bays %s, verges L/R (! = cliff) %s, grade %.2f\n  vehicles: %s", Run, Seed, Length, 2.0 * HwAt(SB), Segs, Bd.c_str(), Vd.c_str(),
			Grade, Veh.c_str());
		Out.Length = Length;
		Out.Up = NA;
		Out.Down = NB;
		Out.World = std::move(W);
		(void)bAllowPlayer;
		return Out;
	}
}
