#include "HtsTest.h"

#include <cmath>

#include "Jobs/Core/HtsJobsData.h"
#include "Jobs/Core/HtsJobsGen.h"
#include "TestSupport.h"
#include "World/Core/HtsWorldJson.h"

using namespace HtsJobs;
using namespace HtsUiTest;

namespace
{
	JobData CorridorGameData()
	{
		JobData D;
		std::string E;
		const bool bOk = D.LoadCargo(MustReadProjectFile("Data/Jobs/cargo.json"), E) && D.LoadPlaces(MustReadProjectFile("Data/Jobs/places.json"), E) && D.LoadTrucks(MustReadProjectFile("Data/Jobs/trucks.json"), E)
			&& D.LoadEconomy(MustReadProjectFile("Data/Jobs/economy.json"), E) && D.LoadRoutes(MustReadProjectFile("Data/Jobs/routes.json"), E) && D.LoadYards(MustReadProjectFile("Data/Jobs/yards.json"), E)
			&& D.AddFullScale(MustReadProjectFile("Data/Jobs/corridor.json"), E);
		if (!bOk) { HtsTest::Report(__FILE__, __LINE__, "job data: " + E); throw HtsTest::Abort(); }
		return D;
	}
}

HTS_TEST(CorridorJobs_AlmoraStartsOnTheCorridorAndEveryJobStaysThere)
{
	const JobData D = CorridorGameData();
	HTS_CHECK(D.Problems().empty());
	const Place* Start = D.FindPlaceForArea("almora");
	HTS_REQUIRE(Start != nullptr);
	HTS_CHECK_EQ(Start->Id, std::string("almora_nh_depot"));
	HTS_CHECK_EQ(D.FindPlaceForArea("haldwani")->Id, std::string("haldwani_mandi"));
	int Total = 0;
	for (const Place& From : D.Places())
		for (int Day = 1; Day <= 5; ++Day)
		{
			JobRequest R;
			R.Origin = From.Id; R.Day = Day; R.Seed = 7; R.Count = 12; R.PresetId = "normal"; R.TruckIds = { "heavy_yak" };
			for (const Job& J : GenerateJobs(D, R))
			{
				const Place* To = D.FindPlace(J.To);
				HTS_REQUIRE(To != nullptr);
				HTS_CHECK_MSG(To->bFullScale == From.bFullScale, From.Id + " -> " + J.To + " crosses between the two maps");
				if (From.Id == "almora_nh_depot") ++Total;
			}
		}
	HTS_CHECK_MSG(Total > 0, "the corridor depot offers no job");
}

HTS_TEST(CorridorJobs_EveryYardIsOnACorridorRoad)
{
	const JobData D = CorridorGameData();
	HtsWorld::Json G;
	std::string E;
	HTS_REQUIRE(HtsWorld::ParseJson(MustReadProjectFile("Data/Map/AlmoraRanikhet/graph_v2.json"), G, E));
	const HtsWorld::Json* Roads = G.Find("roads");
	HTS_REQUIRE(Roads != nullptr);
	for (const Place& P : D.Places())
	{
		if (!P.bFullScale) continue;
		const Yard* Y = D.FindYard(P.Id);
		HTS_REQUIRE(Y != nullptr);
		double Best = 1e300, Z = 0.0;
		for (const HtsWorld::Json& R : Roads->Items)
			if (const HtsWorld::Json* S = R.Find("samples"))
				for (const HtsWorld::Json& Q : S->Items)
				{
					const double Dist = std::hypot(Q.NumberAt(1) - Y->X, Q.NumberAt(2) + Y->Y);   // level metres: grid x, -grid y
					if (Dist < Best) { Best = Dist; Z = Q.NumberAt(3); }
				}
		HTS_CHECK_MSG(Best <= 2.5, P.Id + ": the yard is " + std::to_string(Best) + " m from the road");
		HTS_CHECK_MSG(std::fabs(Z - Y->Z) < 1.0, P.Id + ": the yard height differs from the road");
	}
}

HTS_TEST(CorridorJobs_AnOldAlmoraCareerMovesToTheNewDepot)
{
	const JobData D = CorridorGameData();
	HTS_CHECK_EQ(D.PlaceForStart("almora_depot", "almora"), std::string("almora_nh_depot"));
	HTS_CHECK_EQ(D.PlaceForStart("kosi_bazaar_yard", "almora"), std::string("kosi_bazaar_yard"));
	HTS_CHECK_EQ(D.PlaceForStart("almora_depot", "haldwani"), std::string("almora_depot"));   // a Haldwani career that delivered there stays
	HTS_CHECK_EQ(D.PlaceForStart("almora_depot", ""), std::string("almora_depot"));
	HTS_CHECK_EQ(D.PlaceForStart("kosi_bazaar_yard", "haldwani"), std::string("haldwani_mandi"));
}

HTS_TEST(CorridorJobs_ABrokenFileChangesNothing)
{
	JobData D = CorridorGameData();
	const size_t N = D.Places().size(), Ry = D.Yards().size(), Rr = D.Routes().size();
	std::string E;
	const std::string Good = MustReadProjectFile("Data/Jobs/corridor.json");
	HTS_CHECK(!D.AddFullScale(Good, E));                                    // the same places twice
	HTS_CHECK(!D.AddFullScale("", E));
	HTS_CHECK(!D.AddFullScale("{\"version\":1}", E));
	HTS_CHECK(!D.AddFullScale(Good.substr(0, Good.size() / 2), E));
	HTS_CHECK_EQ(D.Places().size(), N);
	HTS_CHECK_EQ(D.Yards().size(), Ry);
	HTS_CHECK_EQ(D.Routes().size(), Rr);
}

HTS_TEST(CorridorJobs_AFileThatReachesOutOfItsLevelIsRefused)
{
	JobData D = CorridorGameData();
	const size_t N = D.Places().size();
	const auto File = [](const char* Yard, const char* RouteB) {
		return std::string("{\"version\":1,\"places\":[{\"id\":\"x_yard\",\"name\":{\"en\":\"X\",\"hi\":\"X\"},\"lat\":29.6,\"lon\":79.5,\"size\":1,\"produces\":{\"sand\":1},\"wants\":{\"water\":1}}],\"yards\":[{\"id\":\"")
			+ Yard + "\",\"x\":0,\"y\":0,\"z\":0,\"alt_m\":0,\"road_dist_m\":0}],\"routes\":[{\"a\":\"x_yard\",\"b\":\"" + RouteB + "\",\"km\":1,\"climb_up_m\":0,\"climb_down_m\":0,\"max_grade_pct\":0}]}";
	};
	std::string E;
	HTS_CHECK(!D.AddFullScale(File("other_yard", "x_yard"), E));            // its place has no yard
	HTS_CHECK(!D.AddFullScale(File("x_yard", "almora_depot"), E));          // a road to a place of the old map
	HTS_CHECK_EQ(D.Places().size(), N);
}

HTS_TEST(CorridorJobs_PumpOnlyPlacesAreNeverAJobEndpoint)
{
	const JobData D = CorridorGameData();
	int Pumps = 0;
	for (const Place& P : D.Places())
	{
		if (!P.bFullScale || !P.bFuel || !P.Produces.empty() || !P.Wants.empty()) continue;
		++Pumps;
		HTS_CHECK_MSG(D.FindYard(P.Id) != nullptr, P.Id + " has no yard");
	}
	HTS_CHECK_MSG(Pumps >= 3, "the corridor's roadside pumps are missing");
	for (const Place& From : D.Places())
		for (int Day = 1; Day <= 8; ++Day)
		{
			JobRequest R;
			R.Origin = From.Id; R.Day = Day; R.Seed = 11; R.Count = 12; R.PresetId = "normal"; R.TruckIds = { "heavy_yak" };
			for (const Job& J : GenerateJobs(D, R))
			{
				const Place* To = D.FindPlace(J.To);
				HTS_REQUIRE(To != nullptr);
				HTS_CHECK_MSG(To->bFuel == false || !To->Produces.empty() || !To->Wants.empty(), "a job ends at the pump " + J.To);
				HTS_CHECK_MSG(From.Produces.size() + From.Wants.size() > 0 || J.Id.empty(), "a job starts at the pump " + From.Id);
			}
		}
}
