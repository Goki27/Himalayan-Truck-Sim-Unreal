#include "HtsTest.h"

#include <cmath>
#include <string>

#include "Jobs/Core/HtsJobsData.h"
#include "TestSupport.h"
#include "UI/Core/HtsUiAtlas.h"
#include "UI/Core/HtsUiJobMap.h"

using namespace HtsUi::JobMap;
using namespace HtsUiTest;

HTS_TEST(JobMap_ToUvCornersAndCentre)
{
	const Bounds B{ 28.0, 31.0, 78.0, 81.0 };
	const Uv NW = ToUv({ 31.0, 78.0 }, B), SE = ToUv({ 28.0, 81.0 }, B), C = ToUv({ 29.5, 79.5 }, B);
	HTS_CHECK_NEAR(NW.U, 0.0, 1e-9); HTS_CHECK_NEAR(NW.V, 0.0, 1e-9);   // north is the top row
	HTS_CHECK_NEAR(SE.U, 1.0, 1e-9); HTS_CHECK_NEAR(SE.V, 1.0, 1e-9);
	HTS_CHECK_NEAR(C.U, 0.5, 1e-9); HTS_CHECK_NEAR(C.V, 0.5, 1e-9);
	HTS_CHECK(Inside({ 29.0, 79.0 }, B));
	HTS_CHECK(!Inside({ 27.9, 79.0 }, B));
}

HTS_TEST(JobMap_DegenerateBoundsAreSafe)
{
	const Bounds Flat{ 29.0, 29.0, 79.0, 79.0 };
	const Uv U = ToUv({ 29.0, 79.0 }, Flat);
	HTS_CHECK(std::isfinite(U.U) && std::isfinite(U.V));
}

HTS_TEST(JobMap_DistanceIsRealKilometres)
{
	HTS_CHECK_NEAR(DistanceKm({ 0, 0 }, { 0, 1 }), 111.19, 0.2);               // one degree of the equator
	HTS_CHECK_NEAR(DistanceKm({ 29.2183, 79.5130 }, { 29.2183, 79.5130 }), 0.0, 1e-9);
}

HTS_TEST(JobMap_RevealCutsTheLineAtAFractionOfItsLength)
{
	const std::vector<LatLon> L{ { 0, 0 }, { 0, 1 }, { 0, 3 } };
	HTS_CHECK_EQ(Reveal(L, 0.0).size(), static_cast<size_t>(0));
	HTS_CHECK_EQ(Reveal(L, 1.0).size(), L.size());
	const std::vector<LatLon> Half = Reveal(L, 0.5);                            // half of 3 degrees = 1.5: past the first vertex
	HTS_REQUIRE(Half.size() == 3);
	HTS_CHECK_NEAR(Half.back().Lon, 1.5, 1e-6);
	HTS_CHECK_EQ(Reveal(L, 7.0).size(), L.size());                              // clamped
	HTS_CHECK_EQ(Reveal(L, -1.0).size(), static_cast<size_t>(0));
	HTS_CHECK_EQ(Reveal(std::vector<LatLon>(), 0.5).size(), static_cast<size_t>(0));
}

HTS_TEST(JobMap_HitPinPicksTheNearestWithinTheRadius)
{
	const std::vector<std::pair<double, double>> Px{ { 100, 100 }, { 130, 100 }, { 400, 400 } };
	HTS_CHECK_EQ(HitPin(Px, 104, 100, 20.0), 0);
	HTS_CHECK_EQ(HitPin(Px, 120, 100, 20.0), 1);                                // nearer to the second
	HTS_CHECK_EQ(HitPin(Px, 250, 250, 20.0), -1);
	HTS_CHECK_EQ(HitPin(std::vector<std::pair<double, double>>(), 0, 0, 20.0), -1);
}

HTS_TEST(JobMap_PinsCountTheJobsOfEachPlaceBothEnds)
{
	HtsJobs::JobData D; std::string Err;
	HTS_REQUIRE(D.LoadPlaces(MustReadProjectFile("Data/Jobs/places.json"), Err));
	HTS_REQUIRE(D.Places().size() >= 3);
	const std::string A = D.Places()[0].Id, B = D.Places()[1].Id;
	HtsJobs::Job J1; J1.Id = "j1"; J1.From = A; J1.To = B;
	HtsJobs::Job J2; J2.Id = "j2"; J2.From = A; J2.To = "ghost";                 // a place the data does not know: no pin for it, no crash
	const std::vector<Pin> Pins = PinsForJobs(D, { J1, J2 });
	int FromA = 0, FromB = 0;
	for (const Pin& P : Pins) { if (P.PlaceId == A) FromA = P.JobCount; if (P.PlaceId == B) FromB = P.JobCount; }
	HTS_CHECK_EQ(FromA, 2);
	HTS_CHECK_EQ(FromB, 1);
	HTS_CHECK_EQ(Pins.size(), static_cast<size_t>(2));
	HTS_CHECK(PinsForJobs(D, {}).empty());
}

HTS_TEST(JobMap_JobsAtPlaceFindsBothEndsInOrder)
{
	HtsJobs::Job J1; J1.Id = "j1"; J1.From = "a"; J1.To = "b";
	HtsJobs::Job J2; J2.Id = "j2"; J2.From = "c"; J2.To = "a";
	HtsJobs::Job J3; J3.Id = "j3"; J3.From = "c"; J3.To = "b";
	const std::vector<HtsJobs::Job> All{ J1, J2, J3 };
	const std::vector<size_t> At = JobsAtPlace(All, "a");
	HTS_REQUIRE(At.size() == 2);
	HTS_CHECK_EQ(At[0], static_cast<size_t>(0)); HTS_CHECK_EQ(At[1], static_cast<size_t>(1));
	HTS_CHECK(JobsAtPlace(All, "zzz").empty());
}

namespace
{
	const char* const TinyPaths = R"({"routes":[{"a":"x","b":"y","p":[[29.0,79.0],[29.1,79.1],[29.2,79.1]]},{"a":"x","b":"bad","p":[[29.0,79.0]]},{"a":"x","b":"z","p":[[29.0,79.0],["q",1]]}]})";

	HtsJobs::JobData TwoPlaces()
	{
		HtsJobs::JobData D; std::string Err;
		D.LoadPlaces(R"({"places":[{"id":"x","name":{"en":"X","hi":"x"},"lat":29.0,"lon":79.0,"size":1,"produces":{},"wants":{}},{"id":"y","name":{"en":"Y","hi":"y"},"lat":29.2,"lon":79.1,"size":1,"produces":{},"wants":{}},{"id":"w","name":{"en":"W","hi":"w"},"lat":30.0,"lon":80.0,"size":1,"produces":{},"wants":{}}]})", Err);
		return D;
	}
}

HTS_TEST(JobMap_PathsLoadFindAndReverse)
{
	RoutePaths P; std::string Err;
	HTS_REQUIRE(P.Load(TinyPaths, Err));
	HTS_CHECK_EQ(P.Count(), static_cast<size_t>(1));                              // the one-point and the non-numeric entries are skipped
	std::vector<LatLon> L;
	HTS_REQUIRE(P.Find("x", "y", L));
	HTS_CHECK_EQ(L.size(), static_cast<size_t>(3));
	HTS_CHECK_NEAR(L.front().Lat, 29.0, 1e-9);
	HTS_REQUIRE(P.Find("y", "x", L));                                             // read backwards
	HTS_CHECK_NEAR(L.front().Lat, 29.2, 1e-9); HTS_CHECK_NEAR(L.back().Lat, 29.0, 1e-9);
	HTS_CHECK(!P.Find("x", "ghost", L));
	HTS_CHECK(!P.Find("", "", L));
}

HTS_TEST(JobMap_PathsRejectGarbageAndStartEmpty)
{
	RoutePaths P; std::string Err;
	HTS_REQUIRE(P.Load(TinyPaths, Err));
	HTS_CHECK(!P.Load("not json", Err));
	HTS_CHECK_EQ(P.Count(), static_cast<size_t>(0));
	HTS_CHECK(!P.Load("{\"routes\":5}", Err));
	HTS_CHECK(!P.Load("", Err));
	HTS_CHECK(P.Load("{\"routes\":[]}", Err));
}

HTS_TEST(JobMap_RouteForJobUsesThePathOrAFlaggedStraightLine)
{
	RoutePaths P; std::string Err;
	HTS_REQUIRE(P.Load(TinyPaths, Err));
	const HtsJobs::JobData D = TwoPlaces();
	RouteResult R;
	HTS_REQUIRE(RouteForJob(P, D, "x", "y", R));
	HTS_CHECK(!R.bStraight);
	HTS_CHECK_EQ(R.Line.size(), static_cast<size_t>(3));
	HTS_REQUIRE(RouteForJob(P, D, "x", "w", R));                                  // no baked path: crow's flight, flagged
	HTS_CHECK(R.bStraight);
	HTS_CHECK_EQ(R.Line.size(), static_cast<size_t>(2));
	HTS_CHECK(!RouteForJob(P, D, "x", "ghost", R));
	HTS_CHECK(R.Line.empty());
	HTS_CHECK_NEAR(LengthKm({ { 0, 0 }, { 0, 1 }, { 0, 2 } }), 2 * 111.19, 0.5);
}

// the real thing: the baked paths (tool Debug_BuildJobRoutes) against the real places and the relief picture
HTS_TEST(JobMap_RealPathsJoinEveryRoutePairOnTheRoadsAndLieOnTheRelief)
{
	HtsJobs::JobData D; std::string Err;
	HTS_REQUIRE(D.LoadPlaces(MustReadProjectFile("Data/Jobs/places.json"), Err));
	HTS_REQUIRE(D.LoadRoutes(MustReadProjectFile("Data/Jobs/routes.json"), Err));
	RoutePaths P;
	HTS_REQUIRE(P.Load(MustReadProjectFile("Data/Ui/job_routes.json"), Err));
	HtsUi::Atlas::ReliefData Rel;
	HTS_REQUIRE(HtsUi::Atlas::ReliefFromBytes(MustReadProjectFile("Data/Ui/atlas_uttarakhand.bin"), Rel, Err));
	const Bounds B{ Rel.LatS, Rel.LatN, Rel.LonW, Rel.LonE };
	for (const HtsJobs::Place& Pl : D.Places()) HTS_CHECK_MSG(Inside({ Pl.Lat, Pl.Lon }, B), Pl.Id);
	int Missing = 0;
	for (const HtsJobs::Route& R : D.Routes())
	{
		std::vector<LatLon> L;
		if (!P.Find(R.A, R.B, L)) { ++Missing; continue; }
		const HtsJobs::Place* A = D.FindPlace(R.A);
		const HtsJobs::Place* Bp = D.FindPlace(R.B);
		HTS_REQUIRE(A && Bp);
		for (const LatLon& V : L) HTS_CHECK(Inside(V, B));
		HTS_CHECK_MSG(DistanceKm(L.front(), { A->Lat, A->Lon }) < 4.0, R.A + "|" + R.B);     // starts at its place (the place is snapped to a road within 2.5 real km)
		HTS_CHECK_MSG(DistanceKm(L.back(), { Bp->Lat, Bp->Lon }) < 4.0, R.A + "|" + R.B);
		const double Km = LengthKm(L);
		HTS_CHECK_MSG(Km >= DistanceKm({ A->Lat, A->Lon }, { Bp->Lat, Bp->Lon }) * 0.95 - 4.0, R.A + "|" + R.B);   // never shorter than the crow
		HTS_CHECK_MSG(Km <= R.Km * 2.0 + 4.0 && Km >= R.Km * 0.85 - 4.0, R.A + "|" + R.B + " drawn " + std::to_string(Km) + " km, measured " + std::to_string(R.Km));   // the line is the measured road: longer by the junction crossings the measured kilometres leave out (about 1.3 to 1.6 times on the 1:19 map), never shorter
	}
	HTS_CHECK_EQ(Missing, 0);
}

HTS_TEST(JobMap_TerrainBandsByAltitude)
{
	HTS_CHECK_EQ(TerrainBand(0.0), 0);
	HTS_CHECK_EQ(TerrainBand(434.0), 0);       // Haldwani
	HTS_CHECK_EQ(TerrainBand(TerrainPlainsMaxM), 1);
	HTS_CHECK_EQ(TerrainBand(1650.0), 2);      // the upper hills start at 1,500 m
	HTS_CHECK_EQ(TerrainBand(-50.0), 0);
	HTS_CHECK_EQ(TerrainBand(std::nan("")), 0);
}

HTS_TEST(JobMap_JobInTerrainTakesEitherEndAndAnyMatchesAll)
{
	HtsJobs::JobData D; std::string Err;
	HTS_REQUIRE(D.LoadPlaces(MustReadProjectFile("Data/Jobs/places.json"), Err));
	HTS_REQUIRE(D.LoadYards(MustReadProjectFile("Data/Jobs/yards.json"), Err));
	HtsJobs::Job J; J.From = "haldwani_mandi"; J.To = "kathgodam_yard";
	HTS_CHECK(JobInTerrain(D, J, -1));
	HTS_CHECK(JobInTerrain(D, J, 0));
	HTS_CHECK(!JobInTerrain(D, J, 2));
	HtsJobs::Job Ghost; Ghost.From = "ghost"; Ghost.To = "nowhere";
	HTS_CHECK(JobInTerrain(D, Ghost, -1));     // no filter: everything shows
	HTS_CHECK(!JobInTerrain(D, Ghost, 1));     // unknown altitude never matches a band
	// every band has places, so the filter never offers an empty choice
	int Count[3] = { 0, 0, 0 };
	for (const HtsJobs::Place& P : D.Places()) { if (const HtsJobs::Yard* Y = D.FindYard(P.Id)) ++Count[TerrainBand(Y->AltM)]; }
	HTS_CHECK(Count[0] > 0); HTS_CHECK(Count[1] > 0); HTS_CHECK(Count[2] > 0);
}

HTS_TEST(JobMap_AddKeepsWhatIsThereAndReplacesAPairOfTheSameName)
{
	RoutePaths P; std::string Err;
	HTS_REQUIRE(P.Load(TinyPaths, Err));
	HTS_REQUIRE(P.Add("{\"routes\":[{\"a\":\"u\",\"b\":\"v\",\"p\":[[1,1],[2,2]]},{\"a\":\"x\",\"b\":\"y\",\"p\":[[5,5],[6,6]]}]}", Err));
	HTS_CHECK_EQ(P.Count(), static_cast<size_t>(2));   // x|y was replaced, u|v joined
	std::vector<LatLon> L;
	HTS_REQUIRE(P.Find("x", "y", L));
	HTS_CHECK_NEAR(L.front().Lat, 5.0, 1e-9);
	HTS_CHECK(!P.Add("garbage", Err));
	HTS_CHECK_EQ(P.Count(), static_cast<size_t>(2));   // a bad second file takes nothing away
}

// the 1:1 corridor jobs (Data/Jobs/corridor.json): their road paths are baked from graph_v2.json by the tool Debug_BuildCorridorRoutes
HTS_TEST(JobMap_CorridorRoutesHaveARealRoadPathOfTheMeasuredLength)
{
	HtsJobs::JobData D; std::string Err;
	HTS_REQUIRE(D.LoadPlaces(MustReadProjectFile("Data/Jobs/places.json"), Err));
	HTS_REQUIRE(D.LoadRoutes(MustReadProjectFile("Data/Jobs/routes.json"), Err));
	HTS_REQUIRE(D.AddFullScale(MustReadProjectFile("Data/Jobs/corridor.json"), Err));
	RoutePaths P;
	HTS_REQUIRE(P.Load(MustReadProjectFile("Data/Ui/job_routes.json"), Err));
	HTS_REQUIRE(P.Add(MustReadProjectFile("Data/Ui/job_routes_corridor.json"), Err));
	int Seen = 0;
	for (const HtsJobs::Route& R : D.Routes())
	{
		const HtsJobs::Place* A = D.FindPlace(R.A);
		const HtsJobs::Place* Bp = D.FindPlace(R.B);
		if (!A || !Bp || !A->bFullScale) continue;
		++Seen;
		std::vector<LatLon> L;
		HTS_CHECK_MSG(P.Find(R.A, R.B, L), R.A + "|" + R.B);
		if (L.size() < 2) continue;
		HTS_CHECK_MSG(DistanceKm(L.front(), { A->Lat, A->Lon }) < 0.5, R.A + " start");      // the yard is on the road, the place lat/lon was read off the map: within 500 m
		HTS_CHECK_MSG(DistanceKm(L.back(), { Bp->Lat, Bp->Lon }) < 0.5, R.B + " end");
		const double Km = LengthKm(L);
		HTS_CHECK_MSG(Km >= R.Km * 0.9 && Km <= R.Km * 1.1, R.A + "|" + R.B + " drawn " + std::to_string(Km) + " km, measured " + std::to_string(R.Km));   // 1:1: the same road, measured the same way (simplifying cuts a few corners)
	}
	HTS_CHECK_EQ(Seen, 3);
}

// breaking it on purpose
HTS_TEST(JobMap_BreakAttempts_OddInputsNeverCrashOrLie)
{
	// reveal: nothing, one point, a NaN or out of range fraction
	HTS_CHECK(Reveal({}, 0.5).empty());
	HTS_CHECK(Reveal({ { 1, 1 } }, 0.5).size() <= 1);
	const std::vector<LatLon> Line = { { 0, 0 }, { 0, 1 }, { 0, 2 } };
	HTS_CHECK(Reveal(Line, std::nan("")).size() <= 1);                    // not a number reveals nothing, never garbage
	HTS_CHECK_EQ(Reveal(Line, 7.0).size(), Line.size());                  // more than all is all
	HTS_CHECK(Reveal(Line, -3.0).size() <= 1);
	// a line of identical points has no length: no division by zero
	const std::vector<LatLon> Same = { { 5, 5 }, { 5, 5 }, { 5, 5 } };
	const std::vector<LatLon> R = Reveal(Same, 0.5);
	for (const LatLon& P : R) { HTS_CHECK(std::isfinite(P.Lat) && std::isfinite(P.Lon)); }
	// pins: no points, NaN pointer position
	HTS_CHECK_EQ(HitPin({}, 1, 1, 20), -1);
	HTS_CHECK_EQ(HitPin({ { 0, 0 } }, std::nan(""), 0, 20), -1);
	// a number no double can hold refuses the whole file (found by this test: it never half-loads), and the board then draws flagged straight lines
	RoutePaths P; std::string Err;
	HTS_CHECK(!P.Load("{\"routes\":[{\"a\":\"a\",\"b\":\"b\",\"p\":[[1e999,2],[3,4]]}]}", Err));
	HTS_CHECK_EQ(P.Count(), static_cast<size_t>(0));
	// a null in a point skips that entry only
	HTS_REQUIRE(P.Load("{\"routes\":[{\"a\":\"a\",\"b\":\"b\",\"p\":[[1,2],[3,4]]},{\"a\":\"c\",\"b\":\"d\",\"p\":[[1,2],null]},{\"a\":\"e\",\"b\":\"f\",\"p\":[[1,2],[3,4]]}]}", Err));
	std::vector<LatLon> L;
	HTS_CHECK(P.Find("a", "b", L));
	HTS_CHECK(!P.Find("c", "d", L));
	HTS_CHECK(P.Find("e", "f", L));
}

// ---------------------------------------------------------------------------------------------- the names around the routes

HTS_TEST(JobMap_Labels_TheShippedFileLoadsWithBothLanguagesInsideTheRelief)
{
	std::vector<HtsUi::JobMap::Label> L;
	std::string Err;
	HTS_REQUIRE(HtsUi::JobMap::LoadLabels(MustReadProjectFile("Data/Ui/map_labels.json"), L, Err));
	HTS_CHECK(L.size() >= 14);
	int Peaks = 0;
	for (const HtsUi::JobMap::Label& X : L)
	{
		HTS_CHECK_MSG(!X.En.empty() && !X.Hi.empty(), X.En);
		HTS_CHECK_MSG(X.At.Lat > 28.55 && X.At.Lat < 31.35 && X.At.Lon > 77.7 && X.At.Lon < 80.9, X.En);   // inside the baked relief of Uttarakhand
		if (X.PeakM > 0.0) { ++Peaks; HTS_CHECK_MSG(X.PeakM > 3000.0 && X.PeakM < 8849.0, X.En); }
	}
	HTS_CHECK(Peaks >= 3);
}

HTS_TEST(JobMap_Labels_BreakAttempts_BadEntriesAreSkippedAndBadFilesRefused)
{
	std::vector<HtsUi::JobMap::Label> L;
	std::string Err;
	HTS_CHECK(!HtsUi::JobMap::LoadLabels("", L, Err));
	HTS_CHECK(!HtsUi::JobMap::LoadLabels("{\"labels\": 5}", L, Err));
	HTS_CHECK(!HtsUi::JobMap::LoadLabels("not json at all", L, Err));
	// a nameless one, one without coordinates, one outside the globe and one good: only the good one stays
	HTS_REQUIRE(HtsUi::JobMap::LoadLabels("{\"labels\":[{\"hi\":\"x\",\"lat\":29,\"lon\":79},{\"en\":\"A\",\"hi\":\"a\"},{\"en\":\"B\",\"hi\":\"b\",\"lat\":999,\"lon\":79},{\"en\":\"Good\",\"hi\":\"g\",\"lat\":29.5,\"lon\":79.5}]}", L, Err));
	HTS_CHECK_EQ(L.size(), static_cast<size_t>(1));
	HTS_CHECK(L.size() == 1 && L[0].En == "Good");
	HTS_CHECK(L.size() == 1 && L[0].PeakM == 0.0);
	// a missing Hindi name falls back to the English one: the label is never blank in Hindi
	HTS_REQUIRE(HtsUi::JobMap::LoadLabels("{\"labels\":[{\"en\":\"Only\",\"lat\":29.5,\"lon\":79.5}]}", L, Err));
	HTS_CHECK(L.size() == 1 && L[0].Hi == "Only");
}
