#include "HtsTest.h"

#include <chrono>
#include <cmath>
#include <cstdio>

#include "TestSupport.h"
#include "World/Core/HtsWorldJson.h"
#include "World/Core/HtsWorldMapModel.h"

using namespace HtsWorld;
using namespace HtsWorldTest;

namespace
{
	const char* const RawOutlinePath = "Data/Raw/world/ne_10m_admin_0_countries_ind.geojson";

	double Elapsed(std::chrono::steady_clock::time_point From)
	{
		return std::chrono::duration<double>(std::chrono::steady_clock::now() - From).count();
	}

	size_t PointCount(const std::vector<Polygon>& Polys)
	{
		size_t N = 0;
		for (const Polygon& P : Polys)
		{
			N += P.Outer.size();
			for (const Ring& H : P.Holes) N += H.size();
		}
		return N;
	}

	double Round4(double V)
	{
		return std::round(V * 1e4) / 1e4;
	}

	void WriteRing(JsonWriter& W, const Ring& R)
	{
		W.BeginArray();
		for (const LatLon& P : R) W.BeginArray().Num(Round4(P.Lon)).Num(Round4(P.Lat)).EndArray();
		W.EndArray();
	}
}

/**
 * Makes Data/World/outline_ne10m_ind.geojson, the cut of the Natural Earth India point-of-view file that the game reads (India and its neighbours, coordinates to 1e-4 degree = 11 m; the 13 MB file with its 248 countries
 * is only the master). --filter Debug_BuildOutline --set build_outline=1 [--set src=<other copy of the file>]
 */
HTS_TEST(Debug_BuildOutline)
{
	if (HtsTest::Setting("build_outline").empty()) return;
	WorldMap W;
	std::string Error;
	HTS_REQUIRE(LoadWorldMap(MustReadProjectFile("Data/World/world_map.json"), W, Error));
	const std::string Src = HtsTest::Setting("src", ProjectFile(RawOutlinePath));
	std::string Raw;
	HTS_REQUIRE(ReadWholeFile(Src, Raw));
	std::vector<std::string> Names = { W.OutlineCountry };
	for (const std::string& N : W.NeighbourNames) Names.push_back(N);
	std::vector<CountryPolygons> Countries;
	HTS_REQUIRE(LoadGeoJsonCountries(Raw, Names, Countries, Error));

	std::string Out = "{\"type\":\"FeatureCollection\",\"name\":\"ne_10m_admin_0_countries_ind, cut to India and its neighbours (Natural Earth, public domain, made with Natural Earth)\",\"features\":[\n";
	size_t Points = 0;
	for (size_t I = 0; I < Countries.size(); ++I)
	{
		JsonWriter F;
		F.BeginObject().Key("type").Str("Feature").Key("properties").BeginObject().Key("ADMIN").Str(Countries[I].Name).EndObject();
		F.Key("geometry").BeginObject().Key("type").Str("MultiPolygon").Key("coordinates").BeginArray();
		for (const Polygon& P : Countries[I].Polys)
		{
			F.BeginArray();
			WriteRing(F, P.Outer);
			for (const Ring& Hole : P.Holes) WriteRing(F, Hole);
			F.EndArray();
		}
		F.EndArray().EndObject().EndObject();
		Out += F.Output() + (I + 1 < Countries.size() ? ",\n" : "\n");
		Points += PointCount(Countries[I].Polys);
	}
	Out += "]}\n";
	const std::string Path = ProjectFile(W.OutlineFile);
	std::FILE* File = std::fopen(Path.c_str(), "wb");
	HTS_REQUIRE(File != nullptr);
	std::fwrite(Out.data(), 1, Out.size(), File);
	std::fclose(File);
	std::printf("    wrote %s: %zu countries, %zu points, %.0f kB\n", Path.c_str(), Countries.size(), Points, static_cast<double>(Out.size()) / 1000.0);
}

HTS_TEST(Outline_TheNaturalEarthFileIsTheOneThatWasChecked)
{
	// the file of the producer's download (the main session verified its sha1): India has 35 polygons and 8,474 points between 68.14 and 97.36 E and 6.75 and 37.05 N; it is read here as data only
	std::string Raw;
	if (!ReadWholeFile(ProjectFile(RawOutlinePath), Raw))
	{
		std::printf("    (no %s here: skipped)\n", RawOutlinePath);
		return;
	}
	HTS_CHECK_EQ(Raw.size(), size_t(13242091));
	const auto T0 = std::chrono::steady_clock::now();
	std::vector<CountryPolygons> C;
	std::string Error;
	HTS_REQUIRE(LoadGeoJsonCountries(Raw, { "India", "Nepal", "Bhutan", "Bangladesh", "Pakistan", "China", "Myanmar", "Afghanistan", "Sri Lanka" }, C, Error));
	std::printf("    13 MB parsed and 9 countries picked in %.2f s\n", Elapsed(T0));
	HTS_CHECK_MSG(Elapsed(T0) < 20.0, "the 13 MB file takes too long to read");
	HTS_CHECK_EQ(C[0].Polys.size(), size_t(35));
	HTS_CHECK_EQ(PointCount(C[0].Polys), size_t(8474));
	Bounds2 B;
	for (const Polygon& P : C[0].Polys)
		for (const LatLon& L : P.Outer) B.Add(Vec2(L.Lon, L.Lat));
	HTS_CHECK_NEAR(B.Min.X, 68.14, 0.01);
	HTS_CHECK_NEAR(B.Max.X, 97.36, 0.01);
	HTS_CHECK_NEAR(B.Min.Y, 6.75, 0.01);
	HTS_CHECK_NEAR(B.Max.Y, 37.05, 0.01);
	HTS_CHECK_EQ(C[1].Polys.size(), size_t(1));   // Nepal
	HTS_CHECK_EQ(C[1].Polys[0].Outer.size(), size_t(1021));
}

HTS_TEST(Outline_TheCutIsTheSameLandAsTheMasterFile)
{
	// every polygon and every point of India and the neighbours, to the 1e-4 degree the cut is written with
	std::string Raw;
	if (!ReadWholeFile(ProjectFile(RawOutlinePath), Raw))
	{
		std::printf("    (no %s here: skipped)\n", RawOutlinePath);
		return;
	}
	const LoadedWorld L = MustLoadWorld();
	std::vector<std::string> Names = { L.World.OutlineCountry };
	for (const std::string& N : L.World.NeighbourNames) Names.push_back(N);
	std::vector<CountryPolygons> Master;
	std::string Error;
	HTS_REQUIRE(LoadGeoJsonCountries(Raw, Names, Master, Error));
	auto Compare = [](const std::string& Who, const std::vector<Polygon>& A, const std::vector<Polygon>& B)
	{
		HTS_CHECK_MSG(A.size() == B.size(), Who + ": the number of polygons differs");
		for (size_t I = 0; I < std::min(A.size(), B.size()); ++I)
		{
			HTS_CHECK_MSG(A[I].Outer.size() == B[I].Outer.size() && A[I].Holes.size() == B[I].Holes.size(), Who + ": a polygon has another number of points");
			if (A[I].Outer.size() != B[I].Outer.size()) continue;
			for (size_t K = 0; K < A[I].Outer.size(); ++K)
				if (std::fabs(A[I].Outer[K].Lon - B[I].Outer[K].Lon) > 6e-5 || std::fabs(A[I].Outer[K].Lat - B[I].Outer[K].Lat) > 6e-5)
				{
					HTS_FAIL(Who + ": a point differs from the master file");
					break;
				}
		}
	};
	Compare(L.World.OutlineCountry, L.World.Outline, Master[0].Polys);
	HTS_REQUIRE(L.World.Neighbours.size() == L.World.NeighbourNames.size());
	for (size_t N = 0; N < L.World.Neighbours.size(); ++N) Compare(L.World.Neighbours[N].Name, L.World.Neighbours[N].Polys, Master[N + 1].Polys);
}

HTS_TEST(Outline_TheGameReadsIndiaAndItsNeighbours)
{
	const LoadedWorld L = MustLoadWorld();
	const WorldMap& W = L.World;
	HTS_CHECK_EQ(W.OutlineCountry, std::string("India"));
	HTS_CHECK_EQ(W.OutlineCredit, std::string("Made with Natural Earth"));
	HTS_CHECK(!W.Credits.empty() && W.Credits[0].find("Natural Earth") != std::string::npos);
	HTS_CHECK_EQ(W.Outline.size(), size_t(35));   // the mainland, the islands of the Andamans, Nicobars and Lakshadweep, and the small ones: none is left out
	HTS_CHECK_EQ(PointCount(W.Outline), size_t(8474));
	const char* const Expected[] = { "Nepal", "Bhutan", "Bangladesh", "Pakistan", "China", "Myanmar", "Afghanistan", "Sri Lanka" };
	HTS_REQUIRE(W.Neighbours.size() == 8);
	for (size_t I = 0; I < 8; ++I)
	{
		HTS_CHECK_EQ(W.Neighbours[I].Name, std::string(Expected[I]));
		HTS_CHECK(!W.Neighbours[I].Polys.empty());
	}
	for (const std::string& P : ValidateOutline(W)) HTS_FAIL(P);
	// the land of India: Ladakh and Arunachal Pradesh as the Survey of India draws them lie inside this outline
	const Vec2 Leh = W.Projection.Forward(LatLon{ 34.1526, 77.5771 }), Tawang = W.Projection.Forward(LatLon{ 27.5860, 91.8590 }), Gilgit = W.Projection.Forward(LatLon{ 35.9208, 74.3080 });
	const Vec2 AksaiChin = W.Projection.Forward(LatLon{ 35.0, 79.5 });
	for (const Vec2& P : { Leh, Tawang, Gilgit, AksaiChin })
	{
		bool bInside = false;
		for (const Polygon& Poly : W.Outline)
		{
			std::vector<Vec2> R;
			for (const LatLon& Ll : Poly.Outer) R.push_back(W.Projection.Forward(Ll));
			if (PointInRing(R, P)) bInside = true;
		}
		HTS_CHECK(bInside);
	}
}

HTS_TEST(Outline_TheModelDrawsItAtEveryZoom)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	const auto T0 = std::chrono::steady_clock::now();
	M.Init(L.World);
	std::printf("    the model of 8,474 + %zu neighbour points built in %.0f ms\n", PointCount(L.World.Neighbours.empty() ? std::vector<Polygon>() : L.World.Neighbours[0].Polys), Elapsed(T0) * 1000.0);
	M.SetMapRect(Vec2(0, 0), Vec2(1540, 900));
	size_t IndiaRings = 0, Filled = 0;
	for (const MapRing& R : M.Rings)
	{
		HTS_REQUIRE(!R.Levels.empty());
		if (R.Neighbour < 0) ++IndiaRings;
		for (size_t K = 1; K < R.Levels.size(); ++K)
		{
			HTS_CHECK(R.Levels[K].Points.size() < R.Levels[K - 1].Points.size());   // every coarser level has fewer corners
			HTS_CHECK(R.Levels[K].ToleranceM > R.Levels[K - 1].ToleranceM);
		}
		// every level is a ring that can be filled; the tiny islands keep their one level
		for (size_t K = 0; K < R.Levels.size(); ++K)
		{
			const MapRing::Level& Lv = R.Levels[K];
			HTS_CHECK_MSG(Lv.Points.size() < 12 || !Lv.Triangles.empty(),
				"ring " + std::to_string(&R - &M.Rings[0]) + " of " + (R.Neighbour < 0 ? std::string("India") : L.World.Neighbours[static_cast<size_t>(R.Neighbour)].Name) + ", level " + std::to_string(K) + " (tolerance " + std::to_string(Lv.ToleranceM) +
				" m, " + std::to_string(Lv.Points.size()) + " corners) has no fill");
			Filled += Lv.Triangles.empty() ? 0 : 1;
		}
	}
	HTS_CHECK_EQ(IndiaRings, size_t(35));   // no island is dropped at any level
	HTS_CHECK(Filled > 35);
	// the mainland at the three zooms: far out it uses a coarse level, close up the data itself
	const MapRing& Mainland = M.Rings[0];
	HTS_REQUIRE(Mainland.Levels.size() >= 3);
	M.SetView(M.ViewOfWorld());
	const size_t FarLevel = M.LevelFor(Mainland);
	M.SetView(M.ViewOfRegion(0));
	const size_t MidLevel = M.LevelFor(Mainland);
	MapView Close = M.View();
	Close.PixelsPerMetre = M.ViewOfWorld().PixelsPerMetre * 30.0;
	M.SetView(Close);
	HTS_CHECK(FarLevel > 0);
	HTS_CHECK(MidLevel <= FarLevel);
	HTS_CHECK_EQ(M.LevelFor(Mainland), size_t(0));
}
