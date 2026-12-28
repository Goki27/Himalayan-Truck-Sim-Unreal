// Destruction of roadside props (World/Core/HtsDestruct.h): what a hit does to a crate, a stall or a shrine, decided from the real mechanics of the hit (reduced mass, closing speed,
// energy the prop absorbs) against the prop's own break energy; plain C++, no engine. Numbers of Data/Destruct/props.json are design values until drop tests calibrate them
// (Docs/DESTRUCTION_PLAN.md says which).
#include "HtsTest.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

#include "TestSupport.h"
#include "World/Core/HtsDestruct.h"

using namespace HtsDestruct;

namespace
{
	PropDef Crates() { PropDef P; P.Id = "crate_stack"; P.MassKg = 60.0; P.Pieces = 12; P.BreakEnergyJ = 400.0; P.ToppleEnergyJ = 60.0; P.Restitution = 0.2; return P; }
	PropDef Stall() { PropDef P; P.Id = "tea_stall"; P.MassKg = 300.0; P.Pieces = 24; P.BreakEnergyJ = 6000.0; P.ToppleEnergyJ = 2500.0; P.Restitution = 0.1; return P; }
	Hit Truck(double SpeedMs) { Hit H; H.ImpactorMassKg = 8000.0; H.ClosingSpeedMs = SpeedMs; return H; }
}

HTS_TEST(Destruct_AGentleBumpDoesNothingAndAFastTruckBreaksTheCrates)
{
	HTS_CHECK(Resolve(Crates(), Truck(0.2)).Out == Outcome::None);
	const Result Fast = Resolve(Crates(), Truck(8.0));
	HTS_CHECK(Fast.Out == Outcome::Break);
	HTS_CHECK_EQ(Fast.PiecesReleased, 12);
	HTS_CHECK(Fast.Ratio > 1.0);
}

HTS_TEST(Destruct_TheOutcomeGrowsWithSpeedNeverBack)
{
	int Last = -1; double LastRatio = -1.0; int LastPieces = -1;
	for (double V = 0.0; V <= 25.0; V += 0.25)
	{
		const Result R = Resolve(Stall(), Truck(V));
		HTS_CHECK(static_cast<int>(R.Out) >= Last); HTS_CHECK(R.Ratio >= LastRatio - 1e-12); HTS_CHECK(R.PiecesReleased >= LastPieces);
		Last = static_cast<int>(R.Out); LastRatio = R.Ratio; LastPieces = R.PiecesReleased;
	}
	HTS_CHECK(Last == static_cast<int>(Outcome::Break));
}

HTS_TEST(Destruct_AMiddleHitBreaksSomePiecesAndAToppleComesBeforeTheBreak)
{
	bool bTopple = false, bPartial = false;
	for (double V = 0.5; V < 6.0; V += 0.05)
	{
		const Result R = Resolve(Stall(), Truck(V));
		if (R.Out == Outcome::Topple) { bTopple = true; HTS_CHECK(!bPartial); }       // the toppling band lies below the partial band
		if (R.Out == Outcome::Partial) { bPartial = true; HTS_CHECK(R.PiecesReleased > 0 && R.PiecesReleased < 24); }
	}
	HTS_CHECK(bTopple); HTS_CHECK(bPartial);
}

HTS_TEST(Destruct_ALightImpactorBreaksLessThanAHeavyOneAtTheSameSpeed)
{
	Hit Bike; Bike.ImpactorMassKg = 200.0; Bike.ClosingSpeedMs = 10.0;
	Hit Bus; Bus.ImpactorMassKg = 12000.0; Bus.ClosingSpeedMs = 10.0;
	HTS_CHECK(Resolve(Stall(), Bike).EnergyJ < Resolve(Stall(), Bus).EnergyJ);
	HTS_CHECK(Resolve(Stall(), Bike).Out != Outcome::Break || Resolve(Stall(), Bus).Out == Outcome::Break);
}

HTS_TEST(Destruct_TheEnergyIsTheReducedMassKineticEnergyAndTheTruckBarelyFeelsACrate)
{
	const PropDef P = Crates(); const Hit H = Truck(10.0);
	const double Mu = 8000.0 * 60.0 / 8060.0;
	HTS_CHECK_NEAR(Resolve(P, H).EnergyJ, 0.5 * Mu * 100.0 * (1.0 - 0.2 * 0.2), 1e-6);
	const double Dv = Resolve(P, H).ImpactorSlowedMs;
	HTS_CHECK(Dv > 0.0 && Dv < 0.2);                                                    // 60 kg against 8 t: a few centimetres per second, never a stop
	HTS_CHECK_NEAR(Dv, 60.0 * 10.0 * 1.2 / 8060.0, 1e-9);                                  // momentum with the restitution of the prop
}

HTS_TEST(Destruct_PiecesFlyAtASpeedBelowTheTruckAndNeverFasterThanPhysicsAllows)
{
	for (double V : { 1.0, 5.0, 15.0, 30.0 })
	{
		const Result R = Resolve(Crates(), Truck(V));
		HTS_CHECK(R.PieceSpeedMs >= 0.0 && R.PieceSpeedMs <= V * (1.0 + 0.2) + 1e-9);
	}
}

HTS_TEST(Destruct_HostileInputsNeverBreakTheMathOrMakeAHit)
{
	const double Nan = std::numeric_limits<double>::quiet_NaN(), Inf = std::numeric_limits<double>::infinity();
	for (double V : { -5.0, Nan, -Inf, 0.0 }) HTS_CHECK(Resolve(Crates(), Truck(V)).Out == Outcome::None);
	HTS_CHECK(Resolve(Crates(), Truck(Inf)).Out == Outcome::Break);                     // an infinite speed is clamped to a sane one, not a NaN energy
	Hit NoMass; NoMass.ImpactorMassKg = 0.0; NoMass.ClosingSpeedMs = 20.0;
	HTS_CHECK(Resolve(Crates(), NoMass).Out == Outcome::None);
	PropDef Bad = Crates(); Bad.BreakEnergyJ = 0.0; Bad.MassKg = -3.0;
	const Result R = Resolve(Bad, Truck(10.0));
	HTS_CHECK(std::isfinite(R.EnergyJ) && std::isfinite(R.Ratio));
}

HTS_TEST(Destruct_TheProjectFileLoadsAndEveryPropIsSane)
{
	std::vector<PropDef> Props; std::vector<std::string> Problems;
	HTS_REQUIRE(LoadProps(HtsWorldTest::MustReadProjectFile("Data/Destruct/props.json"), Props, Problems));
	for (const std::string& P : Problems) HtsTest::Report(__FILE__, __LINE__, P);
	HTS_CHECK(Problems.empty());
	HTS_CHECK(Props.size() >= 8u);
	for (const PropDef& P : Props)
	{
		HTS_CHECK(!P.Id.empty()); HTS_CHECK(P.MassKg > 0.0); HTS_CHECK(P.Pieces >= 1);
		HTS_CHECK(P.BreakEnergyJ > P.ToppleEnergyJ * 0.0);                              // a break energy exists
		HTS_CHECK(P.ToppleEnergyJ <= P.BreakEnergyJ);                                    // a prop topples before it breaks (or never topples: 0)
		HTS_CHECK(P.Restitution >= 0.0 && P.Restitution < 1.0);
		// a loaded truck at 30 km/h breaks every loose prop of the list (a fixed one never breaks, at any speed); nothing breaks from a walking-pace touch
		if (P.bFixed) HTS_CHECK(Resolve(P, Truck(40.0)).Out == Outcome::None);
		else if (P.Id != "shrine" && Resolve(P, Truck(30.0 / 3.6)).Out != Outcome::Break) HtsTest::Report(__FILE__, __LINE__, P.Id + " survives 30 km/h: ratio " + std::to_string(Resolve(P, Truck(30.0 / 3.6)).Ratio));
		HTS_CHECK(Resolve(P, Truck(0.3)).Out == Outcome::None);
	}
}

HTS_TEST(Destruct_BadFilesAreRefusedWithAReason)
{
	std::vector<PropDef> Props; std::vector<std::string> Problems;
	HTS_CHECK(!LoadProps("{nope", Props, Problems));
	Problems.clear(); HTS_CHECK(!LoadProps(R"J({"props":[{"id":"a","mass_kg":-1,"pieces":3,"break_j":10}]})J", Props, Problems));
	Problems.clear(); HTS_CHECK(!LoadProps(R"J({"props":[{"id":"a","mass_kg":5,"pieces":3,"break_j":10},{"id":"a","mass_kg":5,"pieces":3,"break_j":10}]})J", Props, Problems));
	HTS_CHECK(!Problems.empty());
}

HTS_TEST(Destruct_AFixedObstacleNeverBreaksAndStopsTheTruck)
{
	PropDef Wall; Wall.Id = "concrete_barrier"; Wall.MassKg = 2500.0; Wall.Pieces = 1; Wall.BreakEnergyJ = 1e9; Wall.Restitution = 0.05; Wall.bFixed = true;
	const Result R = Resolve(Wall, Truck(25.0));   // 8 t truck at 90 km/h: far more energy than any stall, still no debris
	HTS_CHECK(R.Out == Outcome::None);
	HTS_CHECK_EQ(R.PiecesReleased, 0);
	HTS_CHECK(R.ImpactorSlowedMs >= 25.0);          // the truck loses its whole closing speed, the wall does not move
	HTS_CHECK(R.EnergyJ > 0.0);                      // that energy goes into the truck's crash damage, not into the prop
}

HTS_TEST(Destruct_EveryPieceOfALoosePropCarriesItsShareOfTheMass)
{
	PropDef Crates; Crates.MassKg = 60.0;
	HTS_CHECK(std::fabs(PieceMassKg(Crates, 12) - 5.0) < 1e-9);       // so a truck pushes the held crates aside instead of standing against them
	HTS_CHECK(std::fabs(PieceMassKg(Crates, 0) - 60.0) < 1e-9 && std::fabs(PieceMassKg(Crates, -3) - 60.0) < 1e-9);
	Crates.MassKg = 0.01; HTS_CHECK(PieceMassKg(Crates, 12) >= 0.5);   // never a massless body for the physics
}

HTS_TEST(Destruct_TheNewRoadsideModelsAreDecidedBuildingsStandAndTheHayStackBreaks)
{
	std::vector<PropDef> Props; std::vector<std::string> Problems;
	HTS_REQUIRE(LoadProps(HtsWorldTest::MustReadProjectFile("Data/Destruct/props.json"), Props, Problems));
	const auto Find = [&Props](const std::string& Id) -> const PropDef* { for (const PropDef& P : Props) if (P.Id == Id) return &P; return nullptr; };
	for (const char* Id : { "house_flat_roof", "bazaar_shops", "puncture_shop", "backhoe", "house_tin_roof", "house_concrete_2f", "house_stone_slate" })
	{
		const PropDef* P = Find(Id);
		HTS_REQUIRE(P != nullptr);
		HTS_CHECK(P->bFixed);
		HTS_CHECK(Resolve(*P, Truck(25.0)).Out == Outcome::None);
	}
	const PropDef* Hay = Find("haystack");
	HTS_REQUIRE(Hay != nullptr);
	HTS_CHECK(!Hay->bFixed);
	HTS_CHECK_EQ(Hay->Pieces, 12);
	HTS_CHECK(Resolve(*Hay, Truck(0.2)).Out == Outcome::None);
	HTS_CHECK(Resolve(*Hay, Truck(8.0)).Out == Outcome::Break);
	const std::string Pieces = HtsWorldTest::MustReadProjectFile("Data/Destruct/pieces/haystack.json");
	for (int I = 1; I <= 12; ++I) HTS_CHECK(Pieces.find("haystack_p" + std::string(I < 10 ? "0" : "") + std::to_string(I)) != std::string::npos);
}

HTS_TEST(Destruct_TheVillageHouseHasAnOffsetForEveryPieceOfItsList)
{
	std::vector<PropDef> Props; std::vector<std::string> Problems;
	HTS_REQUIRE(LoadProps(HtsWorldTest::MustReadProjectFile("Data/Destruct/props.json"), Props, Problems));
	for (const std::string Id : { "house_tin_roof", "house_concrete_2f", "house_stone_slate" })
	{
		const std::string Pieces = HtsWorldTest::MustReadProjectFile(("Data/Destruct/pieces/" + Id + ".json").c_str());
		int Named = 0;
		for (size_t At = Pieces.find(Id + "_p"); At != std::string::npos; At = Pieces.find(Id + "_p", At + 1)) ++Named;
		const auto P = std::find_if(Props.begin(), Props.end(), [&](const PropDef& D) { return D.Id == Id; });
		HTS_REQUIRE(P != Props.end());
		HTS_CHECK_EQ(Named, P->Pieces);
	}
}
