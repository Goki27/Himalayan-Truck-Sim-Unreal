// Drive-through of the lanes of a road graph with the vehicle core: every lane (or a sample) is driven by the autopilot at real speed, what a driver would feel is counted
// (jolts, wheels in the air, roll, pitch against the grade, stuck, off the road, a fall) and listed with road key, position and the local grade and bend radius.
//   lane_drive.exe --lanes <file.hln> [--cls 0,1,2,3,4,5] [--minlen 120] [--maxlen 0] [--limit N] [--stride K] [--threads 3] [--cargo 0] [--start-speed 6]
//                  [--csv out.csv] [--top 30] [--skip-tunnel] [--uid U --dir D] [--trace]
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "LaneDrive.h"

using namespace HtsVeh;

namespace
{
	struct Row
	{
		const Lane* L = nullptr;
		DriveResult R;
	};

	std::vector<int> ParseList(const std::string& S)
	{
		std::vector<int> Out;
		size_t P = 0;
		while (P < S.size())
		{
			const size_t E = S.find(',', P);
			Out.push_back(std::atoi(S.substr(P, E == std::string::npos ? std::string::npos : E - P).c_str()));
			if (E == std::string::npos) break;
			P = E + 1;
		}
		return Out;
	}

	/** Steepest grade (%) and tightest bend radius (m) within +- 20 m of arc length s. */
	void LocalFacts(const Lane& L, double S, double& GradePct, double& MinRadius)
	{
		GradePct = 0.0;
		MinRadius = 1e9;
		double Acc = 0.0;
		for (size_t I = 1; I < L.N(); ++I)
		{
			const double Ds = std::max(1e-3, std::hypot(double(L.X[I] - L.X[I - 1]), double(L.Y[I] - L.Y[I - 1])));
			Acc += Ds;
			if (std::fabs(Acc - S) > 20.0) continue;
			GradePct = std::max(GradePct, std::fabs((L.Z[I] - L.Z[I - 1]) / Ds) * 100.0);
			if (std::fabs(L.Curv[I]) > 1e-4) MinRadius = std::min(MinRadius, 1.0 / std::fabs(double(L.Curv[I])));
		}
	}
}

int main(int Argc, char** Argv)
{
	std::string Path, Csv;
	std::vector<int> Cls = { 0, 1, 2, 3, 4, 5 };
	double MinLen = 120.0, MaxLen = 0.0, Cargo = 0.0, StartSpeed = 6.0;
	int Limit = 0, Stride = 1, Threads = 3, Top = 30, OnlyUid = -1, OnlyDir = 0;
	bool SkipTunnel = false, bAid = true, bTc = true, bEb = true, bFeel = true;
	double HeatScale = 1.0, UnsprungKg = 0.0;
	for (int I = 1; I < Argc; ++I)
	{
		const std::string A = Argv[I];
		auto Next = [&]() -> std::string { return I + 1 < Argc ? std::string(Argv[++I]) : std::string(); };
		if (A == "--lanes") Path = Next();
		else if (A == "--cls") Cls = ParseList(Next());
		else if (A == "--minlen") MinLen = std::atof(Next().c_str());
		else if (A == "--maxlen") MaxLen = std::atof(Next().c_str());
		else if (A == "--limit") Limit = std::atoi(Next().c_str());
		else if (A == "--stride") Stride = std::max(1, std::atoi(Next().c_str()));
		else if (A == "--threads") Threads = std::max(1, std::atoi(Next().c_str()));
		else if (A == "--cargo") Cargo = std::atof(Next().c_str());
		else if (A == "--start-speed") StartSpeed = std::atof(Next().c_str());
		else if (A == "--csv") Csv = Next();
		else if (A == "--top") Top = std::atoi(Next().c_str());
		else if (A == "--skip-tunnel") SkipTunnel = true;
		else if (A == "--uid") OnlyUid = std::atoi(Next().c_str());
		else if (A == "--dir") OnlyDir = std::atoi(Next().c_str());
		else if (A == "--trace") _putenv("HTS_DRIVE_TRACE=1");
		else if (A == "--no-aid") bAid = false;
		else if (A == "--no-tc") bTc = false;
		else if (A == "--no-feel") bFeel = false;
		else if (A == "--no-engine-brake") bEb = false;
		else if (A == "--heat-scale") HeatScale = std::atof(Next().c_str());
		else if (A == "--hop") UnsprungKg = std::atof(Next().c_str());       // wheel hop: the unsprung mass of a single wheel in kg (320 = a truck front wheel)
		else { std::printf("unknown argument %s\n", A.c_str()); return 2; }
	}
	if (Path.empty()) { std::printf("usage: lane_drive --lanes <file.hln> [options]\n"); return 2; }

	std::vector<Lane> All;
	if (!ReadLanes(Path, All)) { std::printf("cannot read %s\n", Path.c_str()); return 1; }
	std::vector<const Lane*> Pick;
	size_t Seen = 0;
	for (const Lane& L : All)
	{
		if (OnlyUid >= 0 && (L.Uid != OnlyUid || (OnlyDir != 0 && L.Dir != OnlyDir))) continue;
		if (std::find(Cls.begin(), Cls.end(), L.Cls) == Cls.end()) continue;
		if (SkipTunnel && L.Structure == 2) continue;
		const double Len = L.Length();
		if (Len < MinLen || (MaxLen > 0.0 && Len > MaxLen)) continue;
		if ((Seen++ % Stride) != 0) continue;
		Pick.push_back(&L);
		if (Limit && static_cast<int>(Pick.size()) >= Limit) break;
	}
	std::printf("%zu lanes in the file, %zu to drive (min length %.0f m, stride %d), %d threads, cargo %.1f t, start speed %.1f m/s\n", All.size(), Pick.size(), MinLen, Stride, Threads, Cargo, StartSpeed);

	std::vector<Row> Rows(Pick.size());
	std::atomic<size_t> Next{ 0 };
	std::atomic<size_t> Done{ 0 };
	std::mutex Lock;
	const auto T0 = std::chrono::steady_clock::now();
	auto Worker = [&]()
	{
		for (;;)
		{
			const size_t I = Next.fetch_add(1);
			if (I >= Pick.size()) break;
			const Lane& L = *Pick[I];
			RibbonTerrain T(L);
			DriveOptions O;
			O.CargoT = Cargo;
			O.StartSpeed = StartSpeed;
			O.bTractionAid = bAid;
			O.bTractionControl = bTc;
			O.bEngineBrake = bEb;
			O.HeatScale = HeatScale;
			O.UnsprungKg = UnsprungKg;
			O.bFeel = bFeel;
			O.RouteSpeed = 16.0;
			O.MaxSeconds = std::max(120.0, L.Length() / 1.2);
			Rows[I].L = &L;
			Rows[I].R = DriveRoute(T, L, O);
			const size_t D = Done.fetch_add(1) + 1;
			if (D % 200 == 0)
			{
				std::lock_guard<std::mutex> G(Lock);
				std::printf("  %zu / %zu lanes, %.0f s\n", D, Pick.size(), std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count());
			}
		}
	};
	std::vector<std::thread> Pool;
	for (int I = 0; I < Threads; ++I) Pool.emplace_back(Worker);
	for (std::thread& T : Pool) T.join();

	// ---- totals by class
	struct Tot { int Lanes = 0, Finished = 0, Teleports = 0; double Km = 0, Secs = 0; int Cnt[DriveMonitor::KindCount] = {}; };
	std::map<int, Tot> ByCls;
	Tot Sum;
	double StepUs = 0.0;
	int64_t Steps = 0;
	for (const Row& R : Rows)
	{
		Tot& T = ByCls[R.L->Cls];
		for (Tot* X : { &T, &Sum })
		{
			++X->Lanes;
			X->Finished += R.R.bFinished ? 1 : 0;
			X->Teleports += R.R.Teleports;
			X->Km += R.R.Length / 1000.0;
			X->Secs += R.R.Seconds;
			for (int K = 0; K < DriveMonitor::KindCount; ++K) X->Cnt[K] += R.R.Mon.K[K].Count;
		}
		StepUs += R.R.StepMicros * static_cast<double>(R.R.Steps);
		Steps += R.R.Steps;
	}
	static const char* ClsName[] = { "NH", "SH", "MDR", "ODR", "VIL", "TRK" };
	std::printf("\nclass   lanes  finished  km driven  hours  teleports |");
	for (int K = 0; K < DriveMonitor::KindCount; ++K) std::printf(" %8s", DriveMonitor::Name(K));
	std::printf("   (events: one per kind and 2 s)\n");
	auto Line = [&](const char* Name, const Tot& T)
	{
		std::printf("%-6s %6d %8d %10.1f %6.1f %9d |", Name, T.Lanes, T.Finished, T.Km, T.Secs / 3600.0, T.Teleports);
		for (int K = 0; K < DriveMonitor::KindCount; ++K) std::printf(" %8d", T.Cnt[K]);
		std::printf("\n");
	};
	for (const auto& KV : ByCls) Line(KV.first >= 0 && KV.first < 6 ? ClsName[KV.first] : "?", KV.second);
	Line("all", Sum);
	std::printf("mean cost %.1f us per physics step (%lld steps), wall time %.0f s\n", Steps ? StepUs / static_cast<double>(Steps) : 0.0, static_cast<long long>(Steps),
		std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count());

	// ---- the places: stuck / off road / fall first (the lane cannot be driven there), then the worst of the others
	struct Spot { double Score; const Lane* L; int Kind; DriveAnomaly A; };
	std::vector<Spot> Spots;
	for (const Row& R : Rows)
		for (int K = 0; K < DriveMonitor::KindCount; ++K)
			if (R.R.Mon.K[K].Count > 0) Spots.push_back(Spot{ (K >= DriveMonitor::Stuck ? 1e6 : 0.0) + std::fabs(R.R.Mon.K[K].Worst) * 100.0 + R.R.Mon.K[K].Count, R.L, K, R.R.Mon.K[K] });
	std::sort(Spots.begin(), Spots.end(), [](const Spot& A, const Spot& B) { return A.Score > B.Score; });
	// ---- why the lane could not be driven: a bend tighter than the turning circle, a grade past the traction, or something the driver / the model must explain
	{
		int Cause[3] = { 0, 0, 0 };
		std::vector<Spot> Unexplained;
		for (const Spot& Sp : Spots)
		{
			if (Sp.Kind < DriveMonitor::Stuck) continue;
			double G, Rad;
			LocalFacts(*Sp.L, Sp.A.AtS, G, Rad);
			const int C = Rad < 9.0 ? 0 : (G > 25.0 ? 1 : 2);
			Cause[C] += Sp.A.Count;
			if (C == 2) Unexplained.push_back(Sp);
		}
		std::printf("\ncauses of stuck / off the line / fall events: bend tighter than 9 m radius %d, grade over 25 %% %d, unexplained (driver or model) %d\n", Cause[0], Cause[1], Cause[2]);
		for (size_t I = 0; I < Unexplained.size() && I < static_cast<size_t>(Top); ++I)
		{
			const Spot& Sp = Unexplained[I];
			double G, Rad;
			LocalFacts(*Sp.L, Sp.A.AtS, G, Rad);
			const std::string RadS = Rad > 1e8 ? std::string("straight") : std::to_string(static_cast<int>(Rad));
			std::printf("  unexplained %-8s %-40s cls%d dir%d at s %5.0f (%9.1f, %9.1f) grade %4.1f %% bend %s m\n", DriveMonitor::Name(Sp.Kind), Sp.L->Key.c_str(), Sp.L->Cls, Sp.L->Dir, Sp.A.AtS, Sp.A.AtX, Sp.A.AtY, G, RadS.c_str());
		}
	}
	std::printf("\nplaces (lane cannot be driven: stuck / off the line / fall first), %d listed of %zu\n", std::min<int>(Top, static_cast<int>(Spots.size())), Spots.size());
	std::printf("kind      count   worst  lane (road key, class, direction)             length  at s       x         y      grade%%  bend radius m\n");
	for (int I = 0; I < Top && I < static_cast<int>(Spots.size()); ++I)
	{
		const Spot& S = Spots[I];
		double G, Rad;
		LocalFacts(*S.L, S.A.AtS, G, Rad);
		const std::string Name = S.L->Key + " cls" + std::to_string(S.L->Cls) + " dir" + std::to_string(S.L->Dir);
		const std::string RadS = Rad > 1e8 ? std::string("straight") : std::to_string(static_cast<int>(Rad));
		std::printf("%-8s %6d %7.1f  %-44s %6.0f %6.0f %9.1f %9.1f   %5.1f   %s\n", DriveMonitor::Name(S.Kind), S.A.Count, S.A.Worst, Name.c_str(), S.L->Length(), S.A.AtS, S.A.AtX, S.A.AtY, G, RadS.c_str());
	}
	{
		// shaking of the body on smooth ground: the model's own oscillation or a kink in the road geometry; worst RMS of the fast pitch + roll first
		std::vector<Spot> Shake;
		for (const Spot& Sp : Spots) if (Sp.Kind == DriveMonitor::Chatter) Shake.push_back(Sp);
		std::sort(Shake.begin(), Shake.end(), [](const Spot& A, const Spot& B) { return A.A.Worst > B.A.Worst; });
		std::printf("\nchatter (fast pitch + roll RMS above %.1f deg): %zu lanes, worst first\n", DriveMonitor().ChatterDeg, Shake.size());
		for (size_t I = 0; I < Shake.size() && I < static_cast<size_t>(Top); ++I)
		{
			const Spot& S = Shake[I];
			double G, Rad;
			LocalFacts(*S.L, S.A.AtS, G, Rad);
			const std::string RadS = Rad > 1e8 ? std::string("straight") : std::to_string(static_cast<int>(Rad));
			std::printf("  %5.2f deg x%-3d %-40s cls%d dir%d at s %5.0f (%9.1f, %9.1f) grade %4.1f %% bend %s m\n", S.A.Worst, S.A.Count, S.L->Key.c_str(), S.L->Cls, S.L->Dir, S.A.AtS, S.A.AtX, S.A.AtY, G, RadS.c_str());
		}
	}
	if (!Csv.empty())
	{
		std::FILE* F = std::fopen(Csv.c_str(), "wb");
		if (F)
		{
			std::fprintf(F, "uid,key,cls,dir,structure,length,seconds,finished,teleports");
			for (int K = 0; K < DriveMonitor::KindCount; ++K) std::fprintf(F, ",%s", DriveMonitor::Name(K));
			std::fprintf(F, ",fail_kind,fail_s,fail_x,fail_y,max_grade_pct,max_lateral,max_brake_c,min_brake_eff\n");
			for (const Row& R : Rows)
			{
				// the place of the failure: the failure kind (stuck, off the line, fall) with the most events
				int Fk = -1;
				for (int K = DriveMonitor::Stuck; K < DriveMonitor::KindCount; ++K)
					if (R.R.Mon.K[K].Count > 0 && (Fk < 0 || R.R.Mon.K[K].Count > R.R.Mon.K[Fk].Count)) Fk = K;
				const DriveAnomaly Fa = Fk >= 0 ? R.R.Mon.K[Fk] : DriveAnomaly();
				std::fprintf(F, "%d,%s,%d,%d,%d,%.0f,%.0f,%d,%d", R.L->Uid, R.L->Key.c_str(), R.L->Cls, R.L->Dir, R.L->Structure, R.R.Length, R.R.Seconds, R.R.bFinished ? 1 : 0, R.R.Teleports);
				for (int K = 0; K < DriveMonitor::KindCount; ++K) std::fprintf(F, ",%d", R.R.Mon.K[K].Count);
				std::fprintf(F, ",%s,%.0f,%.1f,%.1f,%.1f,%.1f,%.0f,%.2f\n", Fk >= 0 ? DriveMonitor::Name(Fk) : "-", Fa.AtS, Fa.AtX, Fa.AtY, R.R.MaxGradePct, R.R.MaxLateral, R.R.MaxBrakeTemp, R.R.MinBrakeEff);
			}
			std::fclose(F);
			std::printf("\nwrote %s\n", Csv.c_str());
		}
	}
	return 0;
}
