#include "HtsTest.h"

#include <cmath>
#include <set>

#include "TestSupport.h"
#include "TollTestKit.h"
#include "World/Core/HtsWorldJson.h"

using namespace HtsToll;
using namespace TollTest;

namespace
{
	std::string ManifestText() { return HtsUiTest::MustReadProjectFile("Data/Regions/uttarakhand/infra_manifest.json"); }
	std::string RatesText() { return HtsUiTest::MustReadProjectFile("Data/Toll/plazas.json"); }

	void Load(std::vector<Plaza>& Out, std::vector<std::string>& Skipped)
	{
		HtsWorld::Json M, R; std::string E;
		HTS_REQUIRE(HtsWorld::ParseJson(ManifestText(), M, E));
		HTS_REQUIRE(HtsWorld::ParseJson(RatesText(), R, E));
		HTS_REQUIRE(ParsePlazas(M, R, Out, Skipped, E));
	}
}

HTS_TEST(plaza_frame_round_trip_and_the_stage_arithmetic)
{
	const Plaza P = MakePlaza(4, -5870.341, -1243.849, -96.293);
	for (int K = 0; K < 4; ++K)
		for (double S : { -40.0, -1.5, 0.0, 2.2, 17.3 })
			for (double Off : { -1.0, 0.0, 0.7 })
			{
				double X, Y;
				LaneToWorld(P, K, S, Off, X, Y);
				const Frame F = ToPlaza(P, X, Y);
				const HtsToll::Lane& L = P.Lanes[static_cast<size_t>(K)];
				HTS_CHECK(std::fabs(F.U - L.Dir * S) < 1e-6 && std::fabs(F.V - (L.CentreV + Off)) < 1e-6);
				HTS_CHECK(LaneAt(P, F.V) == K || std::fabs(Off) > 0.0);
			}
	// the plaza origin and the heading: one metre ahead is one metre of u
	double Hx, Hy; Heading(P, Hx, Hy);
	const Frame A = ToPlaza(P, P.X + Hx, P.Y + Hy);
	HTS_CHECK(std::fabs(A.U - 1.0) < 1e-9 && std::fabs(A.V) < 1e-9);
	HTS_CHECK(LaneAt(P, 0.0) >= 0);                                        // the centre line is the boundary of two lanes: one of them wins
	HTS_CHECK(LaneAt(P, 40.0) == -1 && LaneAt(P, -40.0) == -1);
	(void)LaneAt(P, std::nan(""));                                        // not a crash
}

HTS_TEST(plaza_real_manifest_gives_all_six_plazas_ready_to_run)
{
	std::vector<Plaza> Ps; std::vector<std::string> Skipped;
	Load(Ps, Skipped);
	HTS_CHECK_MSG(Skipped.empty(), Skipped.empty() ? "" : Skipped[0]);
	HTS_CHECK(Ps.size() == 6);                                  // 2026-10-28: 6 since the road under the aprons must be level (LipM)
	std::set<std::string> Ids;
	for (const Plaza& P : Ps)
	{
		HTS_CHECK(Ids.insert(P.Id).second);                                // unique ids
		HTS_CHECK(P.Lanes.size() >= 2 && P.Lanes.size() == P.Barriers.size());
		HTS_CHECK(std::fabs(P.Pitch - (P.LaneClear + P.Island)) < 1e-6);
		HTS_CHECK(P.CarRs >= 40.0 && P.CarRs <= 150.0);                      // inside the range of notified car fees
		HTS_CHECK(!P.Name.empty() && !P.NameHi.empty());
		int Dir[2] = { 0, 0 };
		for (const HtsToll::Lane& L : P.Lanes)
		{
			Dir[L.Dir > 0 ? 1 : 0]++;
			HTS_CHECK(L.Dir == (L.CentreV >= -1e-9 ? 1 : -1));
			HTS_CHECK(L.ArmS > 1.5 && L.ArmS < 6.0);                         // the arm is behind the booth, in the driving direction
			HTS_CHECK(L.BarrierIndex >= 0 && P.Barriers[static_cast<size_t>(L.BarrierIndex)].Lane == L.Index);
			// the hinge of the arm in game metres equals its kit position pushed through the same arithmetic
			const Barrier& B = P.Barriers[static_cast<size_t>(L.BarrierIndex)];
			const Frame F = ToPlaza(P, B.X, B.Y);
			HTS_CHECK_MSG(std::fabs(F.U - B.XKit) < 0.02 && std::fabs(F.V - B.YKit) < 0.02, P.Id + " lane " + std::to_string(L.Index));
			HTS_CHECK(std::fabs(B.Z - (P.Z + 0.2 + 1.0)) < 0.01);              // island 0.20 + hinge 1.0
			HTS_CHECK(LaneAt(P, F.V) == L.Index || std::fabs(F.V - L.CentreV) <= P.Pitch);   // the hinge is on the island beside its lane
		}
		HTS_CHECK(Dir[0] == Dir[1]);                                         // as many lanes each way
	}
}

HTS_TEST(plaza_real_lanes_clear_the_widest_vehicle_with_margin)
{
	std::vector<Plaza> Ps; std::vector<std::string> Skipped;
	Load(Ps, Skipped);
	HtsWorld::Json Cat; std::string E;
	HTS_REQUIRE(HtsWorld::ParseJson(HtsUiTest::MustReadProjectFile("Data/Vehicles/catalogue.json"), Cat, E));
	const HtsWorld::Json* Vs = Cat.Find("vehicles");
	HTS_REQUIRE(Vs && Vs->IsArray());
	double Widest = 0, Longest = 0;
	int Drivable = 0;
	for (const HtsWorld::Json& V : Vs->Items)
	{
		const std::string Role = V.StringOr("role");
		if (Role != "PlayerTruck" && Role != "Tractor") continue;
		const HtsWorld::Json* Size = V.Find("size_m");
		HTS_REQUIRE(Size && Size->Size() == 3);
		Widest = std::max(Widest, Size->NumberAt(1)); Longest = std::max(Longest, Size->NumberAt(0));
		++Drivable;
	}
	HTS_CHECK(Drivable >= 7);                                             // the player trucks and the tractor (the catalogue grows)
	HTS_CHECK_MSG(Widest > 2.5 && Widest < 3.2, std::to_string(Widest));  // the mesh including the mirrors (the data, not an assumption)
	for (const Plaza& P : Ps)
	{
		HTS_CHECK(P.LaneClear >= 4.0);                                     // producer 2026-10-27: at least 4 m clear
		HTS_CHECK_MSG(P.LaneClear - Widest >= 0.9, P.Id + ": " + std::to_string(P.LaneClear - Widest) + " m to spare in all");   // 0.45 m each side of the widest truck, mirrors included
		HTS_CHECK(P.LaneClear - 2.6 >= 1.4);                               // a 2.6 m body: 0.7 m each side
	}
	HTS_CHECK(Longest < 14.0);
}

HTS_TEST(plaza_refusals_name_the_reason_and_leave_the_others)
{
	HtsWorld::Json M, R; std::string E;
	HTS_REQUIRE(HtsWorld::ParseJson(ManifestText(), M, E));
	HTS_REQUIRE(HtsWorld::ParseJson(RatesText(), R, E));
	std::vector<Plaza> Out; std::vector<std::string> Skipped;
	HtsWorld::Json Bad;
	HTS_CHECK(HtsWorld::ParseJson("[1,2]", Bad, E));
	HTS_CHECK(!ParsePlazas(Bad, R, Out, Skipped, E) && E.find("toll") != std::string::npos);
	HTS_CHECK(HtsWorld::ParseJson("{\"toll\": 5}", Bad, E) && !ParsePlazas(Bad, R, Out, Skipped, E));
	// an older manifest (no lane geometry, no barriers): every plaza is left out with the reason
	std::string Old = ManifestText();
	for (size_t At; (At = Old.find("\"barriers\"")) != std::string::npos;) Old.replace(At, 10, "\"barriersX\"");
	HtsWorld::Json OldJ;
	HTS_REQUIRE(HtsWorld::ParseJson(Old, OldJ, E));
	Skipped.clear();
	HTS_CHECK(ParsePlazas(OldJ, R, Out, Skipped, E) && Out.empty() && Skipped.size() == 6);
	HTS_CHECK(Skipped[0].find("barrier") != std::string::npos);
	// no rates file: the road class defaults are used; an empty rates file: no fee is invented
	HtsWorld::Json Empty;
	HTS_CHECK(HtsWorld::ParseJson("{}", Empty, E));
	Skipped.clear();
	HTS_CHECK(ParsePlazas(M, Empty, Out, Skipped, E) && Out.empty() && Skipped.size() == 6 && Skipped[0].find("car fee") != std::string::npos);
	HtsWorld::Json Defaults;
	HTS_CHECK(HtsWorld::ParseJson(R"({"default_car_rs": {"0": 95, "2": 55}})", Defaults, E));
	Skipped.clear();
	HTS_CHECK(ParsePlazas(M, Defaults, Out, Skipped, E));
	HTS_CHECK_MSG(Out.size() == 6 || (Out.size() >= 5 && Skipped.size() <= 1), std::to_string(Out.size()));   // class 0 and 2 plazas have defaults
	for (const Plaza& P : Out) HTS_CHECK(P.CarRs == 95.0 || P.CarRs == 55.0);
	for (const Plaza& P : Out) HTS_CHECK(P.Name.find("Toll plaza") == 0);   // a generic name, never empty
	// a hostile row: not finite coordinates, a lane count that does not agree
	std::string Nan = ManifestText();
	const size_t X = Nan.find("\"x\": ");
	HTS_REQUIRE(X != std::string::npos);
	HtsWorld::Json Mix;
	HTS_CHECK(HtsWorld::ParseJson(R"({"toll": [{"id": "A", "x": 1, "y": 2, "z": 3, "psi": 4, "pitch": 5.9, "lane_clear": 4, "lanes": 2, "lane_paths": [], "barriers": []}, {"id": "", "x": 1}, 7]})", Mix, E));
	Skipped.clear();
	HTS_CHECK(ParsePlazas(Mix, R, Out, Skipped, E) && Out.empty() && Skipped.size() == 3);
}

// 7 Dec 2026: the plaza of the Almora - Ranikhet corridor (Data/Map/AlmoraRanikhet/toll_manifest.json)
HTS_TEST(plaza_the_corridor_has_one_stop_and_pay_plaza_with_a_name_and_a_fee)
{
	HtsWorld::Json M, R; std::string E;
	HTS_REQUIRE(HtsWorld::ParseJson(HtsUiTest::MustReadProjectFile("Data/Map/AlmoraRanikhet/toll_manifest.json"), M, E));
	HTS_REQUIRE(HtsWorld::ParseJson(RatesText(), R, E));
	std::vector<Plaza> Ps; std::vector<std::string> Skipped;
	HTS_REQUIRE(ParsePlazas(M, R, Ps, Skipped, E));
	HTS_REQUIRE(Ps.size() == 1 && Skipped.empty());
	const Plaza& P = Ps[0];
	HTS_CHECK(P.Name == "Deodar Ridge Toll Plaza" && !P.NameHi.empty() && P.CarRs == 70.0);
	HTS_REQUIRE(P.Lanes.size() == 2);
	HTS_CHECK(P.Lanes[0].Type == LaneType::All && P.Lanes[1].Type == LaneType::All && P.Lanes[0].Dir != P.Lanes[1].Dir);
	HTS_CHECK(std::fabs(std::fabs(P.Lanes[0].CentreV) - 2.95) < 0.01);       // traffic's booth lane offset (HtsTollSubsystem)
}
