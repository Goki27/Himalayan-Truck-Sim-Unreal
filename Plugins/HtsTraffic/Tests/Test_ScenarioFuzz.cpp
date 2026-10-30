#include "HtsTest.h"

#include "HtsRandom.h"
#include "ScenarioSim.h"

// Break tests for Phase 3: random real-width roads (3.75 / 4.5 / 5.5 m, a bend of 25-80 m, real bays with tapers, grades to 8 %, dry / wet / snow grip),
// random classes facing each other, sometimes a follower. What must never happen, whatever the seed: contact, any part of a body off the road, a
// non-finite position, flip-flopping (the event log stays short). Whether everybody gets through is counted and reported, not required: a road can
// genuinely have no refuge, and then Blocked with its reason is the correct outcome.

using namespace Hts;
using namespace HtsTestUtil;
using HtsTest::Show;

HTS_TEST(ScenarioFuzz_NoContactNoEdgeNoFlipFlop)
{
	const int Runs = 16 * HtsTest::G.Scale;
	int Through = 0, Blocked = 0;
	std::string Failures;
	// HTS_FUZZ_ONLY=n replays one run with its capture (fuzz_n.csv/txt under HTS_SCENARIO_OUT) to look at a failure
	const char* Only = std::getenv("HTS_FUZZ_ONLY");
	for (int Run = 0; Run < Runs; ++Run)
	{
		if (Only != nullptr && *Only != 0 && std::atoi(Only) != Run) continue;
		Rng R(HtsTest::G.Seed + 9000 + static_cast<uint64_t>(Run));
		RealRoad Road;
		const double Radius = R.Range(25.0, 80.0), Angle = R.Range(0.5, 1.6);
		Road.Pieces = { Piece{ 150.0, 0.0, true }, Piece{ Radius * Angle, Radius, R.Chance(0.5) }, Piece{ 350.0 - Radius * Angle, 0.0, true } };
		const double Widths[] = { 3.75, 4.5, 5.5 };
		const double W = Widths[R.RangeInt(0, 2)];
		Road.Width = [W](double) { return W; };
		const double G = R.Range(-0.08, 0.08);
		Road.Height = [G](double S) { return 50.0 + G * S; };
		const int NBays = R.RangeInt(0, 2);
		for (int B = 0; B < NBays; ++B)
		{
			const double S0 = R.Range(60.0, 400.0);
			Road.Bays.push_back(Bay{ S0, S0 + 40.0, R.Chance(0.5) ? -1 : 1, 3.75 });
		}
		Scenario Sc(Only != nullptr && *Only != 0 ? "fuzz_" + std::to_string(Run) : std::string("fuzz"), Road);
		const double Mus[] = { 0.8, 0.52, 0.3 };
		Sc.C.Mu = Mus[R.RangeInt(0, 2)];
		const VehicleClass Classes[] = { VehicleClass::Car, VehicleClass::Suv, VehicleClass::Lcv, VehicleClass::Bus, VehicleClass::RigidTruck, VehicleClass::Tanker };
		auto Pick = [&]()
		{
			VehicleEnvelope E = ClassEnvelope(Classes[R.RangeInt(0, 5)]);
			E.Load = R.NextDouble();
			return E;
		};
		Sc.Add(1, "a", Pick(), R.Range(30.0, 80.0), 1, R.Range(0.0, 8.0), R.Range(6.0, 13.0), 490.0);
		Sc.Add(2, "b", Pick(), R.Range(420.0, 470.0), -1, R.Range(0.0, 8.0), R.Range(6.0, 13.0), 10.0);
		if (R.Chance(0.4)) Sc.Add(3, "a2", Pick(), Sc.Agents[0].S - 18.0, 1, Sc.Agents[0].Body.V, Sc.Agents[0].Cruise, 490.0);
		const bool bOk = Sc.Run(400.0);
		(bOk ? Through : Blocked) += 1;
		bool bFinite = true;
		for (const SimAgent& A : Sc.Agents) bFinite &= IsFinite(A.Body.Rear.P.X) && IsFinite(A.Body.Rear.P.Y) && IsFinite(A.Body.V);
		const std::string Tag = "run " + std::to_string(Run) + " w " + Show(W) + " r " + Show(Radius) + " g " + Show(G) + " mu " + Show(Sc.C.Mu) + ": ";
		if (Sc.Collisions != 0) Failures += Tag + Sc.FirstCollision + "\n";
		if (Sc.OffRoad != 0) Failures += Tag + Sc.FirstOffRoad + "\n";
		if (!bFinite) Failures += Tag + "non-finite state\n";
		if (Sc.N.Events().size() > 80u) Failures += Tag + "event log " + std::to_string(Sc.N.Events().size()) + " (flip-flop?)\n";
		HTS_CHECK(Sc.Collisions == 0);
		HTS_CHECK(Sc.OffRoad == 0);
		HTS_CHECK(bFinite);
		HTS_CHECK(Sc.N.Events().size() <= 80u);
		if (HtsTest::G.bVerbose && (!bOk || Sc.Collisions != 0 || Sc.OffRoad != 0)) std::printf("%s%s\n", Tag.c_str(), Sc.Report().c_str());
	}
	std::printf("    fuzz: %d runs, %d through, %d not through (blocked or out of time)\n%s", Runs, Through, Blocked, Failures.c_str());
}
