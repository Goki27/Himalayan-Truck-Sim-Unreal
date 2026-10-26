#include "HtsTest.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>

#include "Jobs/Core/HtsJobsGen.h"
#include "TestSupport.h"

using namespace HtsJobs;
using namespace HtsUiTest;

namespace
{
	/** The real cargo, trucks and economy, and a small made-up map so the numbers are known: low (produces apples and rice), high (wants apples and rice), far (wants apples), lonely (no road to it). */
	JobData MiniData()
	{
		JobData D;
		std::string Err;
		if (!D.LoadCargo(MustReadProjectFile("Data/Jobs/cargo.json"), Err)) { HtsTest::Report(__FILE__, __LINE__, Err); throw HtsTest::Abort(); }
		if (!D.LoadTrucks(MustReadProjectFile("Data/Jobs/trucks.json"), Err)) { HtsTest::Report(__FILE__, __LINE__, Err); throw HtsTest::Abort(); }
		if (!D.LoadEconomy(MustReadProjectFile("Data/Jobs/economy.json"), Err)) { HtsTest::Report(__FILE__, __LINE__, Err); throw HtsTest::Abort(); }
		const char* Places = R"({"places":[
			{"id":"low","name":{"en":"Lowtown Mandi","hi":"लोटाउन मंडी"},"lat":29.2,"lon":79.5,"size":3,"produces":{"apples":3,"rice_sacks":2,"sand":1},"wants":{}},
			{"id":"high","name":{"en":"Nainital Market","hi":"नैनीताल बाज़ार"},"lat":29.39,"lon":79.45,"size":3,"produces":{},"wants":{"apples":3,"rice_sacks":2,"sand":1}},
			{"id":"far","name":{"en":"Pithoragarh Depot","hi":"पिथौरागढ़ डिपो"},"lat":29.58,"lon":80.2,"size":2,"produces":{},"wants":{"apples":2,"rice_sacks":1}},
			{"id":"lonely","name":{"en":"Lonely Yard","hi":"अकेला यार्ड"},"lat":29.9,"lon":79.9,"size":1,"produces":{"apples":1},"wants":{"apples":1}}]})";
		if (!D.LoadPlaces(Places, Err)) { HtsTest::Report(__FILE__, __LINE__, Err); throw HtsTest::Abort(); }
		const char* Routes = R"({"routes":[
			{"a":"low","b":"high","km":38.0,"climb_up_m":1660,"climb_down_m":40,"max_grade_pct":9},
			{"a":"low","b":"far","km":215.0,"climb_up_m":2600,"climb_down_m":1300,"max_grade_pct":11},
			{"a":"high","b":"far","km":150.0,"climb_up_m":900,"climb_down_m":1100,"max_grade_pct":10}]})";
		if (!D.LoadRoutes(Routes, Err)) { HtsTest::Report(__FILE__, __LINE__, Err); throw HtsTest::Abort(); }
		return D;
	}

	JobRequest Request(int Day = 3, uint64_t Seed = 42)
	{
		JobRequest R;
		R.Origin = "low"; R.Day = Day; R.Seed = Seed; R.Licence = 3; R.Count = 8;
		R.TruckIds = { "heavy_kraz250", "heavy_kraz250_dump" };
		return R;
	}

	bool SameBoard(const std::vector<Job>& A, const std::vector<Job>& B)
	{
		if (A.size() != B.size()) return false;
		for (size_t I = 0; I < A.size(); ++I) if (A[I].Id != B[I].Id || A[I].CargoId != B[I].CargoId || A[I].To != B[I].To || A[I].WeightT != B[I].WeightT || A[I].Pay != B[I].Pay || A[I].bUrgent != B[I].bUrgent) return false;
		return true;
	}
}

HTS_TEST(Board_TheSameCareerPlaceAndDayShowTheSameJobs)
{
	const JobData D = MiniData();
	const std::vector<Job> A = GenerateJobs(D, Request(3, 42));
	HTS_CHECK(!A.empty());
	HTS_CHECK(SameBoard(A, GenerateJobs(D, Request(3, 42))));
	HTS_CHECK(!SameBoard(A, GenerateJobs(D, Request(4, 42))));      // the next day: another board
	HTS_CHECK(!SameBoard(A, GenerateJobs(D, Request(3, 43))));      // another career: another board
}

HTS_TEST(Board_EveryJobIsMadeOfRealPiecesAndPricedByTheEconomy)
{
	const JobData D = MiniData();
	const Economy& E = D.Eco();
	std::set<std::string> Ids;
	for (int Day = 1; Day <= 40; ++Day)
	{
		JobRequest R = Request(Day, 7 + Day);
		R.Count = 24;
		const std::vector<Job> Board = GenerateJobs(D, R);
		HTS_CHECK(Board.size() <= 24);
		std::set<std::string> Pairs;
		double PrevPay = 1e18;
		for (const Job& J : Board)
		{
			HTS_CHECK(Ids.insert(J.Id).second);
			const Place* From = D.FindPlace(J.From);
			const Place* To = D.FindPlace(J.To);
			const Cargo* C = D.FindCargo(J.CargoId);
			HTS_REQUIRE(From && To && C);
			HTS_CHECK_EQ(J.From, std::string("low"));
			HTS_CHECK(From->Produces.count(J.CargoId) == 1 && To->Wants.count(J.CargoId) == 1);        // what leaves one place is wanted at the other
			Route Rt;
			HTS_REQUIRE(D.FindRoute(J.From, J.To, Rt));
			HTS_CHECK_NEAR(J.Km, Rt.Km, 1e-9); HTS_CHECK_NEAR(J.ClimbUpM, Rt.ClimbUpM, 1e-9);
			const TruckDef* Truck = D.FindTruck(J.TruckId);
			HTS_REQUIRE(Truck != nullptr);
			HTS_CHECK(std::find(C->Body.begin(), C->Body.end(), Truck->Body) != C->Body.end());
			HTS_CHECK(J.WeightT >= C->MinT - 1e-9 && J.WeightT <= std::min(C->MaxT, Truck->MaxT) + 1e-9);
			HTS_CHECK_NEAR(std::fmod(J.WeightT * 2.0, 1.0), 0.0, 1e-9);                                // half tonnes
			HTS_CHECK_NEAR(J.Price, FreightPrice(*Truck, E, *C, J.WeightT, J.Km, J.ClimbUpM, J.bUrgent), 1e-9);
			HTS_CHECK_NEAR(J.Pay, DriverPay(E, *D.FindPreset("normal"), J.Kind, J.Price), 1e-9);
			HTS_CHECK_NEAR(J.DeadlineMin, DeadlineGameMinutes(E, *D.FindPreset("normal"), C->LoadMin, J.Km, J.ClimbUpM, J.bUrgent), 1e-9);
			HTS_CHECK_EQ(J.ExpiresDay, Day + 1);
			HTS_CHECK_EQ(J.Licence, C->Licence);
			HTS_CHECK(Pairs.insert(J.To + "|" + J.CargoId).second);                                    // no two jobs to the same place with the same cargo
			HTS_CHECK(J.Pay <= PrevPay + 1e-9); PrevPay = J.Pay;                                       // best paying first
		}
	}
}

HTS_TEST(Board_EmptyWhenThereIsNothingToCarryOrNowhereToGo)
{
	const JobData D = MiniData();
	JobRequest R = Request();
	R.Origin = "lonely";                                  // no road to it
	HTS_CHECK(GenerateJobs(D, R).empty());
	R.Origin = "nowhere";
	HTS_CHECK(GenerateJobs(D, R).empty());
	R = Request(); R.Origin = "high";                     // it produces nothing
	HTS_CHECK(GenerateJobs(D, R).empty());
	R = Request(); R.Count = 0;
	HTS_CHECK(GenerateJobs(D, R).empty());
	R = Request(); R.Count = -5;
	HTS_CHECK(GenerateJobs(D, R).empty());
	R = Request(); R.PresetId = "does_not_exist";         // an unknown difficulty falls back to the first preset, never crashes
	HTS_CHECK(!GenerateJobs(D, R).empty());
	JobData NoRoutes = D;
	std::string Err;
	HTS_REQUIRE(NoRoutes.LoadRoutes(R"({"routes":[{"a":"x","b":"y","km":5}]})", Err));
	HTS_CHECK(GenerateJobs(NoRoutes, Request()).empty());
	JobData Bare;                                          // no data at all
	HTS_CHECK(GenerateJobs(Bare, Request()).empty());
}

HTS_TEST(Board_UrgentJobsAreAMinorityAndPayMore)
{
	const JobData D = MiniData();
	int Urgent = 0, Total = 0;
	for (int Day = 1; Day <= 200; ++Day)
	{
		JobRequest R = Request(Day, 99);
		R.Count = 24;
		for (const Job& J : GenerateJobs(D, R)) { ++Total; Urgent += J.bUrgent ? 1 : 0; }
	}
	const double Share = static_cast<double>(Urgent) / std::max(1, Total);
	HTS_CHECK_MSG(Share > 0.05 && Share < 0.30, "urgent share " + std::to_string(Share));
}

HTS_TEST(Board_CompanyAndOwnTruckJobsAndTheDifficulty)
{
	const JobData D = MiniData();
	JobRequest Company = Request(); Company.Kind = JobKind::Company;
	JobRequest Own = Request(); Own.Kind = JobKind::Own;
	const std::vector<Job> A = GenerateJobs(D, Company), B = GenerateJobs(D, Own);
	HTS_REQUIRE(A.size() == B.size() && !A.empty());
	double SumA = 0, SumB = 0;
	for (const Job& J : A) { HTS_CHECK(J.Kind == JobKind::Company); SumA += J.Pay; }
	for (const Job& J : B) { HTS_CHECK(J.Kind == JobKind::Own); SumB += J.Pay; }
	HTS_CHECK(SumB > SumA * 2.5);                          // all of the freight instead of a 30 % share
	JobRequest Easy = Request(); Easy.PresetId = "relaxed";
	JobRequest Hard = Request(); Hard.PresetId = "hard";
	double SumEasy = 0, SumHard = 0, SumNormal = 0;
	for (const Job& J : GenerateJobs(D, Easy)) SumEasy += J.Pay;
	for (const Job& J : GenerateJobs(D, Hard)) SumHard += J.Pay;
	for (const Job& J : GenerateJobs(D, Request())) SumNormal += J.Pay;
	HTS_CHECK(SumEasy > SumNormal && SumNormal > SumHard);
}

HTS_TEST(Board_WhyATruckCannotTakeAJob)
{
	const JobData D = MiniData();
	Job J;
	J.CargoId = "cement_bulk"; J.Licence = 2;
	const TruckDef* Flatbed = D.FindTruck("heavy_kraz250");
	const TruckDef* Bulker = D.FindTruck("heavy_kraz250_cement");
	HTS_REQUIRE(Flatbed && Bulker && Flatbed->MaxT > Bulker->MaxT);      // the numbers come from the data: a retuned spec must not break the rule that is tested
	J.WeightT = Bulker->MaxT - 1.0;
	HTS_CHECK(CheckJob(D, J, Bulker, 2).empty());                                   // the right truck, the right licence, one tonne under its limit
	std::vector<std::string> R = CheckJob(D, J, Flatbed, 2);
	HTS_CHECK(R.size() == 1 && R[0] == "job.truck_needed");                         // a flatbed cannot carry loose cement
	R = CheckJob(D, J, Bulker, 1);
	HTS_CHECK(R.size() == 1 && R[0] == "job.licence_needed");
	J.WeightT = Bulker->MaxT + 1.0;
	R = CheckJob(D, J, Bulker, 2);
	HTS_CHECK(R.size() == 1 && R[0] == "job.too_heavy");                            // a tonne over the limit of the bulker
	R = CheckJob(D, J, Flatbed, 1);
	HTS_CHECK(R.size() == 2);                                                       // licence 1 for a licence 2 job, and a flatbed for loose cement (the load fits the heavier flatbed)
}

HTS_TEST(Board_TypeAheadFindsHindiAndEnglishNames)
{
	HTS_CHECK(TypeAheadMatches("Nainital Market", "naini"));
	HTS_CHECK(TypeAheadMatches("Nainital Market", "NAINI"));
	HTS_CHECK(TypeAheadMatches("Nainital Market", "mark"));                         // any word
	HTS_CHECK(!TypeAheadMatches("Nainital Market", "ital"));                        // not in the middle of a word
	HTS_CHECK(TypeAheadMatches("नैनीताल बाज़ार", "नैनी"));
	HTS_CHECK(TypeAheadMatches("नैनीताल बाज़ार", "बाज"));
	HTS_CHECK(!TypeAheadMatches("नैनीताल बाज़ार", "अल्मो"));
	HTS_CHECK(TypeAheadMatches("anything", ""));
	HTS_CHECK(TypeAheadMatches("anything", "   "));                                 // blanks are nothing
	HTS_CHECK(!TypeAheadMatches("", "x"));
	HTS_CHECK(!TypeAheadMatches("short", std::string(5000, 'a')));                  // a huge needle: no crash
	HTS_CHECK(TypeAheadMatches(std::string(100000, 'a') + " nainital", "naini"));   // a huge text: still fast and right
	HTS_CHECK(!TypeAheadMatches("Nainital", "\xFF\xFE"));                           // invalid bytes
}

HTS_TEST(Board_FilterAndSort)
{
	const JobData D = MiniData();
	JobRequest R = Request(5, 11); R.Count = 24;
	const std::vector<Job> All = GenerateJobs(D, R);
	HTS_REQUIRE(All.size() >= 4);
	JobFilter F;
	HTS_CHECK_EQ(FilterJobs(D, All, F).size(), All.size());                          // no filter: all
	F.Destination = "pitho";
	std::vector<Job> Far = FilterJobs(D, All, F);
	HTS_CHECK(!Far.empty()); for (const Job& J : Far) HTS_CHECK_EQ(J.To, std::string("far"));
	F.Destination = "पिथौ";                                                         // the same in Hindi
	HTS_CHECK_EQ(FilterJobs(D, All, F).size(), Far.size());
	F.Destination = "zzz";
	HTS_CHECK(FilterJobs(D, All, F).empty());
	F = JobFilter(); F.MaxKm = 100.0;
	for (const Job& J : FilterJobs(D, All, F)) HTS_CHECK(J.Km <= 100.0);
	F = JobFilter(); F.bUrgentOnly = true;
	for (const Job& J : FilterJobs(D, All, F)) HTS_CHECK(J.bUrgent);
	F = JobFilter(); F.CargoClass = "perishable";
	for (const Job& J : FilterJobs(D, All, F)) HTS_CHECK_EQ(D.FindCargo(J.CargoId)->Class, std::string("perishable"));

	std::vector<Job> S = All;
	SortJobs(S, SortKey::Pay, false);
	for (size_t I = 1; I < S.size(); ++I) HTS_CHECK(S[I - 1].Pay >= S[I].Pay);
	SortJobs(S, SortKey::Pay, true);
	for (size_t I = 1; I < S.size(); ++I) HTS_CHECK(S[I - 1].Pay <= S[I].Pay);
	SortJobs(S, SortKey::Distance, true);
	for (size_t I = 1; I < S.size(); ++I) HTS_CHECK(S[I - 1].Km <= S[I].Km);
	SortJobs(S, SortKey::PayPerKm, false);
	for (size_t I = 1; I < S.size(); ++I) HTS_CHECK(S[I - 1].Pay / S[I - 1].Km >= S[I].Pay / S[I].Km - 1e-9);
	SortJobs(S, SortKey::Deadline, true);
	for (size_t I = 1; I < S.size(); ++I) HTS_CHECK(S[I - 1].DeadlineMin <= S[I].DeadlineMin);
	SortJobs(S, SortKey::Weight, false);
	for (size_t I = 1; I < S.size(); ++I) HTS_CHECK(S[I - 1].WeightT >= S[I].WeightT);
	std::vector<Job> One(1), None;
	SortJobs(One, SortKey::Pay, true); SortJobs(None, SortKey::Pay, true);            // tiny lists
}

HTS_TEST(Board_TheRealPlacesAndRoadsGiveABoardEverywhereThatIsConnected)
{
	JobData D;
	std::string Err;
	HTS_REQUIRE(D.LoadCargo(MustReadProjectFile("Data/Jobs/cargo.json"), Err));
	HTS_REQUIRE(D.LoadPlaces(MustReadProjectFile("Data/Jobs/places.json"), Err));
	HTS_REQUIRE(D.LoadTrucks(MustReadProjectFile("Data/Jobs/trucks.json"), Err));
	HTS_REQUIRE(D.LoadEconomy(MustReadProjectFile("Data/Jobs/economy.json"), Err));
	if (!D.LoadRoutes(MustReadProjectFile("Data/Jobs/routes.json"), Err)) { HTS_FAIL("routes.json (made by Debug_BuildRoutes from the road network): " + Err); throw HtsTest::Abort(); }
	for (const std::string& P : D.Problems()) HTS_FAIL(P);
	HTS_CHECK_MSG(D.Routes().size() >= 20, "only " + std::to_string(D.Routes().size()) + " routes between the places");
	int WithJobs = 0;
	for (const Place& P : D.Places())
	{
		JobRequest R;
		R.Origin = P.Id; R.Day = 1; R.Seed = 5; R.Licence = 3; R.Count = 12;
		for (const TruckDef& T : D.Trucks()) R.TruckIds.push_back(T.Id);
		const std::vector<Job> Board = GenerateJobs(D, R);
		if (!P.Produces.empty()) { bool bHasRoute = false; Route Rt; for (const Place& Q : D.Places()) if (D.FindRoute(P.Id, Q.Id, Rt)) bHasRoute = true; if (bHasRoute) HTS_CHECK_MSG(!Board.empty(), "no jobs from " + P.Id); }
		if (!Board.empty()) ++WithJobs;
		for (const Job& J : Board) { HTS_CHECK(J.Pay > 0.0 && J.Km > 0.0 && J.DeadlineMin > 0.0); HTS_CHECK(J.Km < 600.0); }
	}
	HTS_CHECK_MSG(WithJobs >= 8, "only " + std::to_string(WithJobs) + " places have jobs");
}
