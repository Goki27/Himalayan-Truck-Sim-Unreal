// The cost of one world step (head order 31 Oct 2026, perf regression P1): the Phase 3 wiring took the core step on the real map from 1.8 ms to 20-26 ms
// with ~317 vehicles, because the heavy-vehicle junction metering visited every metered junction of the map and every vehicle for each of them, every
// step, and built the passing profile of every arm of the map in the first step (5 s). The budget below is a DESIGN VALUE (no source: what perf measured
// on bae8c4417 on this laptop class, 1.8-2.0 ms, plus a margin), not a measured requirement; the machine is shared, so the median is checked, not the worst.
#include "HtsTest.h"

#include "WorldRig.h"

#include <algorithm>
#include <chrono>
#include <vector>

using namespace Hts;
using namespace HtsTestUtil;
using HtsTest::Show;

namespace
{
	constexpr double StepBudgetMs = 2.5;      // design value: median step with ~317 vehicles (bae8c4417: 1.8-2.0 ms on the real map)
	constexpr double FirstStepBudgetMs = 250.0; // design value: the first step (the meters' set-up) must not stall the game for seconds

	double Ms(std::chrono::steady_clock::time_point T0) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count(); }

	/** A 40 x 40 town of 3.6 m roads: 1,600 junctions, every one of them metered (one-way for two trucks), and about 317 vehicles, a third of them heavy. */
	struct CostWorld
	{
		WorldRig R;
		int Spawned = 0;
		CostWorld() : R(MakeTownGrid(40, 40, 110.0, 10.0, 120.0, 1.8))
		{
			const int Car = R.Type("Hatchback"), Truck = R.Type("Goods truck"), Bus = R.Type("Hill bus"), Pers = std::max(0, R.Pers("Normal"));
			for (int Rd = 0; Rd < R.Net.GraphRoadCount() && Spawned < 317; ++Rd)
			{
				const int T = Spawned % 3 == 0 ? (Spawned % 6 == 0 ? Truck : Bus) : Car;
				if (T < 0) break;
				const double L = R.Net.RoadOf(Rd).Length();
				if (R.W.Spawn(Rd, Rd % 2 == 0 ? 1 : -1, L * 0.5, T, Pers, 8.0) > 0) ++Spawned;
			}
		}
	};
}

HTS_TEST(StepCost_A317VehicleTownStepsWithinItsBudget)
{
	CostWorld C;
	HTS_CHECK_MSG(C.Spawned >= 300, "only " + Show(C.Spawned) + " vehicles");
	auto T0 = std::chrono::steady_clock::now();
	C.R.W.Step(0.05);
	const double First = Ms(T0);
	for (int I = 0; I < 40; ++I) C.R.W.Step(0.05);
	std::vector<double> Each, Medians;
	double Phase0[6];
	for (int K = 0; K < 6; ++K) Phase0[K] = C.R.W.Stats().PhaseMs[K];
	// three batches of 100 steps, the best batch median counts: other jobs on the shared machine slow a batch, not the code
	for (int Batch = 0; Batch < 3; ++Batch)
	{
		std::vector<double> One;
		for (int I = 0; I < 100; ++I)
		{
			T0 = std::chrono::steady_clock::now();
			C.R.W.Step(0.05);
			One.push_back(Ms(T0));
		}
		Each.insert(Each.end(), One.begin(), One.end());
		std::sort(One.begin(), One.end());
		Medians.push_back(One[One.size() / 2]);
	}
	std::sort(Each.begin(), Each.end());
	const double Median = *std::min_element(Medians.begin(), Medians.end());
	std::printf("    %d vehicles (%d now), first step %.1f ms, best batch median %.3f ms (batches %.3f %.3f %.3f), 95th %.3f ms\n", C.Spawned, C.R.W.VehicleCount(), First, Median,
		Medians[0], Medians[1], Medians[2], Each[Each.size() * 95 / 100]);
	const double* P = C.R.W.Stats().PhaseMs;
	const double Nst = static_cast<double>(Each.size());
	std::printf("    by phase (ms a step): snapshot %.3f, guard and meters %.3f, meetings %.3f, junctions %.3f, drivers %.3f, contacts %.3f\n", (P[0] - Phase0[0]) / Nst,
		(P[1] - Phase0[1]) / Nst, (P[2] - Phase0[2]) / Nst, (P[3] - Phase0[3]) / Nst, (P[4] - Phase0[4]) / Nst, (P[5] - Phase0[5]) / Nst);
#ifndef __SANITIZE_ADDRESS__ // the address sanitizer runs about ten times slower: no timing there
	HTS_CHECK_MSG(Median <= StepBudgetMs, "median step " + Show(Median) + " ms over the " + Show(StepBudgetMs) + " ms budget");
	HTS_CHECK_MSG(First <= FirstStepBudgetMs, "first step " + Show(First) + " ms over " + Show(FirstStepBudgetMs) + " ms");
#endif
}
