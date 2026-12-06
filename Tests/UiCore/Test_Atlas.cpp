#include "HtsTest.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "Jobs/Core/HtsJobsRoutes.h"
#include "TestSupport.h"
#include "UI/Core/HtsUiAtlas.h"
#include "World/Core/HtsWorldGeo.h"
#include "World/Core/HtsWorldJson.h"

using namespace HtsUi::Atlas;

namespace
{
	Grid Plane(int W, int H, double CellM, double Dx, double Dy)
	{
		Grid G;
		G.W = W; G.H = H; G.CellM = CellM;
		G.Z.resize(static_cast<size_t>(W) * H);
		for (int Y = 0; Y < H; ++Y)
			for (int X = 0; X < W; ++X) G.Z[static_cast<size_t>(Y) * W + X] = static_cast<float>(100.0 + Dx * X + Dy * Y);
		return G;
	}
}

HTS_TEST(Atlas_HillshadeFlatIsOneEvenTone)
{
	const Grid G = Plane(16, 16, 30.0, 0.0, 0.0);
	const std::vector<uint8_t> S = Hillshade(G);
	HTS_CHECK_EQ(S.size(), static_cast<size_t>(256));
	for (const uint8_t V : S) HTS_CHECK_EQ(static_cast<int>(V), static_cast<int>(S[0]));
	HTS_CHECK(S[0] > 100 && S[0] < 200);                       // a flat field is lit by the sun's height: mid tone, never black or white
}

HTS_TEST(Atlas_HillshadeSlopesFacingTheSunAreBrighter)
{
	// the sun in the north-west (315 degrees); y runs south down the rows, x east along the columns
	const Grid Flat = Plane(16, 16, 30.0, 0.0, 0.0);
	const Grid Toward = Plane(16, 16, 30.0, 15.0, 15.0);       // rises to the south-east: its slope faces the north-west, to the sun
	const Grid Away = Plane(16, 16, 30.0, -15.0, -15.0);       // rises to the north-west: faces away
	const int F = Hillshade(Flat)[8 * 16 + 8], T = Hillshade(Toward)[8 * 16 + 8], A = Hillshade(Away)[8 * 16 + 8];
	HTS_CHECK(T > F);
	HTS_CHECK(A < F);
}

HTS_TEST(Atlas_HillshadeTinyOrEmptyGridsAreSafe)
{
	HTS_CHECK(Hillshade(Grid()).empty());
	Grid One; One.W = 1; One.H = 1; One.CellM = 10; One.Z = { 5.f };
	HTS_CHECK_EQ(Hillshade(One).size(), static_cast<size_t>(1));
	Grid Bad; Bad.W = 4; Bad.H = 4; Bad.CellM = 10; Bad.Z.assign(3, 1.f);   // the size does not fit
	HTS_CHECK(Hillshade(Bad).empty());
	Grid Nan = Plane(8, 8, 30.0, 1.0, 1.0); Nan.Z[20] = std::nanf("");
	for (const uint8_t V : Hillshade(Nan)) { (void)V; }                      // no crash, no hang
}

HTS_TEST(Atlas_RiversGatherWhereTheLandDrains)
{
	// a trough that falls to the south: the water of both slopes gathers in the middle on the way to the edge
	Grid G = Plane(8, 8, 30.0, 0.0, -10.0);
	for (int Y = 0; Y < 8; ++Y)
		for (int X = 0; X < 8; ++X) G.Z[static_cast<size_t>(Y) * 8 + X] += static_cast<float>(20.0 * std::fabs(X - 3.5));
	std::vector<float> A = FlowAccumulation(G);
	HTS_CHECK_EQ(A.size(), static_cast<size_t>(64));
	float Max = 0.f;
	for (const float V : A) Max = std::max(Max, V);
	HTS_CHECK(Max >= 12.f);                                     // some cell carries the water of many
	// water is kept: the edge cells together carry every cell once
	double Edge = 0.0;
	for (int X = 0; X < 8; ++X) { Edge += A[X]; Edge += A[static_cast<size_t>(7) * 8 + X]; }
	for (int Y = 1; Y < 7; ++Y) { Edge += A[static_cast<size_t>(Y) * 8]; Edge += A[static_cast<size_t>(Y) * 8 + 7]; }
	HTS_CHECK_NEAR(Edge, 64.0, 1e-6);
}

HTS_TEST(Atlas_APitIsFilledAndDrains)
{
	Grid G = Plane(9, 9, 30.0, 0.0, -5.0);
	G.Z[4 * 9 + 4] -= 500.f;                                   // a deep hole in the middle
	const std::vector<float> A = FlowAccumulation(G);
	float Max = 0.f;
	for (const float V : A) Max = std::max(Max, V);
	HTS_CHECK(Max < 82.f);                                     // nothing is counted twice
	// every cell has a downstream path to the edge: the cells of the grid edge together carry all the water
	double Edge = 0.0;
	for (int X = 0; X < 9; ++X) { Edge += A[X]; Edge += A[static_cast<size_t>(8) * 9 + X]; }
	for (int Y = 1; Y < 8; ++Y) { Edge += A[static_cast<size_t>(Y) * 9]; Edge += A[static_cast<size_t>(Y) * 9 + 8]; }
	HTS_CHECK(Edge >= 81.0 - 1e-6);
}

HTS_TEST(Atlas_RiverAndElevationBytes)
{
	HTS_CHECK_EQ(static_cast<int>(RiverByte(1.f, 50.f)), 0);
	HTS_CHECK_EQ(static_cast<int>(RiverByte(49.f, 50.f)), 0);
	int Last = 0;
	for (float A = 50.f; A < 1e7f; A *= 1.7f)
	{
		const int V = RiverByte(A, 50.f);
		HTS_CHECK(V >= Last);
		Last = V;
	}
	HTS_CHECK_EQ(Last, 255);                                   // a big river is full strength
	HTS_CHECK_EQ(static_cast<int>(ElevationByte(0.f, 0.f, 1000.f)), 0);
	HTS_CHECK_EQ(static_cast<int>(ElevationByte(1000.f, 0.f, 1000.f)), 255);
	HTS_CHECK_EQ(static_cast<int>(ElevationByte(-50.f, 0.f, 1000.f)), 0);
	HTS_CHECK_EQ(static_cast<int>(ElevationByte(5.f, 7.f, 7.f)), 0);   // no range: no crash
}

HTS_TEST(Atlas_ColoursGoFromGreenLowlandsToPaleRock)
{
	const Rgb Low = Hypso(0.f), Mid = Hypso(0.5f), High = Hypso(1.f);
	HTS_CHECK(Low.G >= Low.R && Low.G >= Low.B);              // lowlands: green-leaning
	HTS_CHECK(High.R + High.G + High.B > Low.R + Low.G + Low.B);   // the heights are paler
	HTS_CHECK(Mid.R > Low.R);                                  // the foothills turn ochre
	// the texel: a river is blue over any land, a shaded slope is darker than a lit one
	const Rgb Wet = Texel(128, 100, 255), Dry = Texel(128, 100, 0);
	HTS_CHECK(Wet.B > Dry.B);
	HTS_CHECK(Texel(60, 100, 0).G < Texel(200, 100, 0).G);
}

HTS_TEST(Atlas_TheOpeningZoomEasesFromZeroToOne)
{
	HTS_CHECK_NEAR(OpenZoom(0.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(OpenZoom(-3.0), 0.0, 1e-12);
	HTS_CHECK_NEAR(OpenZoom(1e9), 1.0, 1e-12);
	double Last = -1.0;
	for (double T = 0.0; T <= 2.0; T += 0.05)
	{
		const double V = OpenZoom(T, 1.8);
		HTS_CHECK(V >= Last - 1e-12);
		Last = V;
	}
	HTS_CHECK(OpenZoom(0.05, 1.8) < 0.01);                    // it starts gently
	HTS_CHECK(OpenZoom(1.75, 1.8) > 0.99);                    // and ends gently
	HTS_CHECK_NEAR(OpenZoom(5.0, 0.0), 1.0, 1e-12);           // no duration: already open
}

HTS_TEST(Atlas_ThePulseBreathesBetweenZeroAndOne)
{
	double Lo = 2.0, Hi = -1.0;
	for (double T = 0.0; T < 3.2; T += 0.01) { const double V = Pulse(T, 1.6); Lo = std::min(Lo, V); Hi = std::max(Hi, V); }
	HTS_CHECK(Lo >= 0.0 && Lo < 0.05);
	HTS_CHECK(Hi <= 1.0 && Hi > 0.95);
	HTS_CHECK_NEAR(Pulse(0.3, 1.6), Pulse(1.9, 1.6), 1e-9);   // periodic
	HTS_CHECK(std::isfinite(Pulse(1.0, 0.0)));                 // no period: no crash
}

HTS_TEST(Atlas_MedallionOrnamentsSitOnTheRing)
{
	const auto O = Ornaments(8, 10.0, 0.0);
	HTS_CHECK_EQ(O.size(), static_cast<size_t>(8));
	for (const auto& P : O) HTS_CHECK_NEAR(std::hypot(P.first, P.second), 10.0, 1e-9);
	HTS_CHECK_NEAR(O[0].first, 10.0, 1e-9);
	HTS_CHECK_NEAR(O[2].second, 10.0, 1e-9);                   // a quarter turn after two of eight
	HTS_CHECK(Ornaments(0, 10.0, 0.0).empty());
	HTS_CHECK(Ornaments(-4, 10.0, 0.0).empty());
}

HTS_TEST(Atlas_SimplifyKeepsTheShapeWithinTheTolerance)
{
	// a straight run loses its middle points
	std::vector<Pt> Line;
	for (int I = 0; I <= 20; ++I) Line.push_back({ I * 1.0, 0.0 });
	HTS_CHECK_EQ(Simplify(Line, 0.1).size(), static_cast<size_t>(2));
	// a bend stays
	std::vector<Pt> Bend = { { 0, 0 }, { 5, 0 }, { 10, 0 }, { 10, 5 }, { 10, 10 } };
	const auto S = Simplify(Bend, 0.1);
	HTS_CHECK_EQ(S.size(), static_cast<size_t>(3));
	HTS_CHECK(S.front().X == 0 && S.back().Y == 10);
	// the error never exceeds the tolerance, on a wobbly line
	std::vector<Pt> Wob;
	for (int I = 0; I < 400; ++I) Wob.push_back({ I * 0.5, 3.0 * std::sin(I * 0.07) + 0.4 * std::sin(I * 1.3) });
	const auto W = Simplify(Wob, 0.5);
	HTS_CHECK(W.size() < Wob.size() / 2);
	HTS_CHECK(MaxDistanceToPolyline(Wob, W) <= 0.5 + 1e-9);
	HTS_CHECK_EQ(Simplify({}, 1.0).size(), static_cast<size_t>(0));
	HTS_CHECK_EQ(Simplify({ { 1, 1 } }, 1.0).size(), static_cast<size_t>(1));
}

HTS_TEST(Atlas_TheReliefFileRoundTripsAndRefusesDamage)
{
	ReliefData R;
	R.W = 6; R.H = 4; R.LatS = 28.5; R.LatN = 31.3; R.LonW = 77.7; R.LonE = 80.9;
	for (int I = 0; I < 24; ++I) { R.Shade.push_back(static_cast<uint8_t>(I * 9)); R.Elev.push_back(static_cast<uint8_t>(255 - I * 9)); R.River.push_back(static_cast<uint8_t>(I % 3 ? 0 : 200)); }
	const std::string Bytes = ReliefToBytes(R);
	ReliefData Back; std::string Err;
	HTS_REQUIRE(ReliefFromBytes(Bytes, Back, Err));
	HTS_CHECK_EQ(Back.W, 6); HTS_CHECK_EQ(Back.H, 4);
	HTS_CHECK_NEAR(Back.LatN, 31.3, 1e-9); HTS_CHECK_NEAR(Back.LonW, 77.7, 1e-9);
	HTS_CHECK(Back.Shade == R.Shade && Back.Elev == R.Elev && Back.River == R.River);
	// damage: truncated, wrong magic, absurd size, empty
	HTS_CHECK(!ReliefFromBytes(Bytes.substr(0, Bytes.size() - 5), Back, Err));
	HTS_CHECK(!Err.empty());
	std::string Wrong = Bytes; Wrong[0] = 'X';
	HTS_CHECK(!ReliefFromBytes(Wrong, Back, Err));
	std::string Huge = Bytes; Huge[8] = static_cast<char>(0xFF); Huge[9] = static_cast<char>(0xFF); Huge[10] = static_cast<char>(0xFF); Huge[11] = static_cast<char>(0x7F);   // width 2 billion
	HTS_CHECK(!ReliefFromBytes(Huge, Back, Err));
	HTS_CHECK(!ReliefFromBytes("", Back, Err));
	HTS_CHECK(!ReliefFromBytes("HTSATLAS", Back, Err));
}

HTS_TEST(Atlas_TheTexelsOfAGridAreOneRgbaPerCell)
{
	ReliefData R;
	R.W = 3; R.H = 2; R.LatS = 0; R.LatN = 1; R.LonW = 0; R.LonE = 1;
	R.Shade.assign(6, 128); R.Elev.assign(6, 100); R.River.assign(6, 0);
	const std::vector<uint8_t> Px = ReliefToBgra(R);
	HTS_CHECK_EQ(Px.size(), static_cast<size_t>(24));
	for (size_t I = 3; I < Px.size(); I += 4) HTS_CHECK_EQ(static_cast<int>(Px[I]), 255);   // opaque
	ReliefData Bad = R; Bad.Shade.pop_back();
	HTS_CHECK(ReliefToBgra(Bad).empty());                                                   // sizes that do not fit give nothing
}

/** A tool: bakes the atlas files of a region from its real data (run once, the results are in the project): the relief (hill shade, height, rivers from the heights) into Data/Ui/atlas_<region>.bin and the main roads into
 *  Data/Ui/atlas_roads_<region>.json. Run: run_tests.bat --filter Debug_BuildAtlas --set build_atlas=1 [--set region=uttarakhand] [--set dir=<Data/Generated/uttarakhand>] [--set step=8]: cells of step x step height samples; 4 gives a picture twice as sharp (the river threshold scales with it) */
HTS_TEST(Debug_BuildAtlas)
{
	if (HtsTest::Setting("build_atlas") != "1") return;
	using namespace HtsUiTest;
	const std::string Region = HtsTest::Setting("region", "uttarakhand");
	const std::string Dir = HtsTest::Setting("dir", ProjectFile("Data/Generated/" + Region));
	std::string Err;
	// the frame of the region: its centre and scales
	std::string BaseText;
	if (!ReadWholeFile(Dir + "/kumaon_base.json", BaseText)) { HTS_FAIL("cannot read " + Dir + "/kumaon_base.json"); return; }
	HtsWorld::Json Base;
	if (!HtsWorld::ParseJson(BaseText, Base, Err)) { HTS_FAIL("kumaon_base.json: " + Err); return; }
	HtsWorld::RegionFrame Frame;
	Frame.Lat0 = Base.NumberOr("lat0", 0.0); Frame.Lon0 = Base.NumberOr("lon0", 0.0); Frame.HScale = Base.NumberOr("h_scale", 19.0); Frame.VScale = Base.NumberOr("v_scale", 10.0);
	const int Size = static_cast<int>(Base.NumberOr("size", 0.0));
	const double QuadM = Base.NumberOr("quad_m", 2.0);
	const std::string ZPath = Dir + "/kumaon_base_z.npy";

	// the heights: a float32 array of Size x Size game metres (numpy file), every 8th vertex averaged into one cell
	std::FILE* F = std::fopen(ZPath.c_str(), "rb");
	if (!F) { HTS_FAIL("cannot read " + ZPath); return; }
	unsigned char Head[10];
	if (std::fread(Head, 1, 10, F) != 10 || std::memcmp(Head, "\x93NUMPY", 6) != 0) { std::fclose(F); HTS_FAIL("not a numpy file"); return; }
	const size_t HeaderLen = Head[6] == 1 ? static_cast<size_t>(Head[8]) | (static_cast<size_t>(Head[9]) << 8) : 0;
	if (HeaderLen == 0) { std::fclose(F); HTS_FAIL("numpy version not handled"); return; }
	std::fseek(F, static_cast<long>(10 + HeaderLen), SEEK_SET);
	const int Step = std::max(2, std::atoi(HtsTest::Setting("step", "8").c_str()));
	const int Cells = Size / Step;
	if (Size <= 0 || Cells < 16) { std::fclose(F); HTS_FAIL("bad size"); return; }
	HtsUi::Atlas::Grid G;
	G.W = Cells; G.H = Cells; G.CellM = QuadM * Step * Frame.HScale;   // real metres across one cell
	G.Z.assign(static_cast<size_t>(Cells) * Cells, 0.f);
	std::vector<float> Row(static_cast<size_t>(Size));
	std::vector<double> Sum(static_cast<size_t>(Cells));
	float ZMin = 1e9f, ZMax = -1e9f;
	for (int Y = 0; Y < Cells * Step; ++Y)
	{
		if (std::fread(Row.data(), sizeof(float), static_cast<size_t>(Size), F) != static_cast<size_t>(Size)) { std::fclose(F); HTS_FAIL("the height file is cut short"); return; }
		if (Y % Step == 0) std::fill(Sum.begin(), Sum.end(), 0.0);
		for (int X = 0; X < Cells * Step; ++X) Sum[static_cast<size_t>(X / Step)] += Row[static_cast<size_t>(X)];
		if (Y % Step == Step - 1)
			for (int C = 0; C < Cells; ++C)
			{
				const float Z = static_cast<float>(Sum[static_cast<size_t>(C)] / (Step * Step)) * static_cast<float>(Frame.VScale);   // real metres
				G.Z[static_cast<size_t>(Y / Step) * Cells + C] = Z;
				ZMin = std::min(ZMin, Z); ZMax = std::max(ZMax, Z);
			}
	}
	std::fclose(F);
	std::printf("heights %d x %d cells of %.0f m, %.0f .. %.0f m\n", Cells, Cells, G.CellM, ZMin, ZMax);

	HtsUi::Atlas::ReliefData R;
	R.W = Cells; R.H = Cells;
	const HtsWorld::LatLon NW = Frame.ToLatLon(-QuadM * Step * Cells * 0.5, -QuadM * Step * Cells * 0.5), SE = Frame.ToLatLon(QuadM * Step * Cells * 0.5, QuadM * Step * Cells * 0.5);
	R.LatN = NW.Lat; R.LonW = NW.Lon; R.LatS = SE.Lat; R.LonE = SE.Lon;
	R.Shade = HtsUi::Atlas::Hillshade(G, 315.0, 42.0, 2.0);   // the relief is shown twice as steep as it is: it is a picture to look at
	const std::vector<float> Acc = HtsUi::Atlas::FlowAccumulation(G);
	R.Elev.resize(G.Z.size()); R.River.resize(G.Z.size());
	size_t RiverCells = 0;
	for (size_t I = 0; I < G.Z.size(); ++I)
	{
		R.Elev[I] = HtsUi::Atlas::ElevationByte(G.Z[I], 0.f, ZMax);
		R.River[I] = HtsUi::Atlas::RiverByte(Acc[I], 350.f * static_cast<float>(Step * Step) / 64.f);
		if (R.River[I]) ++RiverCells;
	}
	const std::string Bytes = HtsUi::Atlas::ReliefToBytes(R);
	const std::string OutRelief = ProjectFile("Data/Ui/atlas_" + Region + ".bin");
	std::FILE* O = std::fopen(OutRelief.c_str(), "wb");
	if (!O) { HTS_FAIL("cannot write " + OutRelief); return; }
	std::fwrite(Bytes.data(), 1, Bytes.size(), O);
	std::fclose(O);
	std::printf("relief %s: %zu bytes, %zu river cells, %.3f..%.3f N, %.3f..%.3f E\n", OutRelief.c_str(), Bytes.size(), RiverCells, R.LatS, R.LatN, R.LonW, R.LonE);

	// the roads: the main classes of the road graph, simplified, as degrees
	std::string GraphText;
	if (!ReadWholeFile(Dir + "/road_graph.json", GraphText)) { HTS_FAIL("cannot read the road graph"); return; }
	HtsJobs::RoadGraph Graph;
	if (!HtsJobs::LoadRoadGraph(GraphText, Graph, Err)) { HTS_FAIL("road graph: " + Err); return; }
	GraphText.clear(); GraphText.shrink_to_fit();
	HtsWorld::JsonWriter W;
	W.BeginObject().Key("version").Int(1).Key("region").Str(Region).Key("source").Str("road_graph.json, classes 0 to 2, simplified to about 230 m").Key("roads").BeginArray();
	size_t Roads = 0, Points = 0;
	for (const HtsJobs::RoadGraph::Road& Rd : Graph.Roads)
	{
		if (Rd.Cls > 2 || Rd.X.size() < 2) continue;
		std::vector<HtsUi::Atlas::Pt> Line;
		for (size_t I = 0; I < Rd.X.size(); ++I) Line.push_back({ Rd.X[I], Rd.Y[I] });
		const std::vector<HtsUi::Atlas::Pt> Slim = HtsUi::Atlas::Simplify(Line, 12.0);   // game metres: 12 m = 228 m across
		if (Slim.size() < 2) continue;
		W.BeginObject().Key("c").Int(Rd.Cls).Key("p").BeginArray();
		for (const HtsUi::Atlas::Pt& P : Slim)
		{
			const HtsWorld::LatLon L = Frame.ToLatLon(P.X, P.Y);
			W.BeginArray().Num(std::round(L.Lat * 1e4) / 1e4).Num(std::round(L.Lon * 1e4) / 1e4).EndArray();
		}
		W.EndArray().EndObject();
		++Roads; Points += Slim.size();
	}
	W.EndArray().EndObject();
	const std::string OutRoads = ProjectFile("Data/Ui/atlas_roads_" + Region + ".json");
	O = std::fopen(OutRoads.c_str(), "wb");
	if (!O) { HTS_FAIL("cannot write " + OutRoads); return; }
	std::fwrite(W.Output().data(), 1, W.Output().size(), O);
	std::fclose(O);
	std::printf("roads %s: %zu roads, %zu points, %zu bytes\n", OutRoads.c_str(), Roads, Points, W.Output().size());
}

// ---------------------------------------------------------------------------------------------- reading heights off the relief (the map's hover and the route profile)

namespace
{
	HtsUi::Atlas::ReliefData UiTestRamp()
	{
		// 3 x 3 cells, 10 N .. 8 N and 70 E .. 72 E; the byte is the column: 0, 100, 200 (west to east), so the height rises to the east
		HtsUi::Atlas::ReliefData R;
		R.W = 3; R.H = 3; R.LatN = 10.0; R.LatS = 8.0; R.LonW = 70.0; R.LonE = 72.0;
		R.Shade.assign(9, 0); R.River.assign(9, 0); R.Elev.assign(9, 0);
		for (int Y = 0; Y < 3; ++Y) for (int X = 0; X < 3; ++X) R.Elev[Y * 3 + X] = static_cast<uint8_t>(X * 100);
		return R;
	}
}

HTS_TEST(Atlas_ElevationAt_ReadsTheByteScaledByZMaxAndBlendsBetweenCells)
{
	using namespace HtsUi::Atlas;
	const ReliefData R = UiTestRamp();
	HTS_CHECK_NEAR(ElevationAt(R, 9.0, 70.0, 2550.0), 0.0, 1e-6);       // west edge: byte 0
	HTS_CHECK_NEAR(ElevationAt(R, 9.0, 71.0, 2550.0), 1000.0, 1e-6);    // the middle column: byte 100 of 255 of 2550 m
	HTS_CHECK_NEAR(ElevationAt(R, 9.0, 72.0, 2550.0), 2000.0, 1e-6);
	HTS_CHECK_NEAR(ElevationAt(R, 9.0, 70.5, 2550.0), 500.0, 1e-6);     // half a cell: halfway
	HTS_CHECK_NEAR(ElevationAt(R, 8.0, 72.0, 2550.0), 2000.0, 1e-6);    // the corners are inside
}

HTS_TEST(Atlas_ElevationAt_RefusesWhatItCannotKnow)
{
	using namespace HtsUi::Atlas;
	const ReliefData R = UiTestRamp();
	HTS_CHECK(ElevationAt(R, 11.0, 71.0, 2550.0) < 0.0);                // north of the picture
	HTS_CHECK(ElevationAt(R, 9.0, 73.0, 2550.0) < 0.0);                 // east of it
	HTS_CHECK(ElevationAt(R, 9.0, 71.0, 0.0) < 0.0);                    // no height range yet
	HTS_CHECK(ElevationAt(R, 9.0, 71.0, -5.0) < 0.0);
	HTS_CHECK(ElevationAt(R, std::nan(""), 71.0, 2550.0) < 0.0);        // not a number
	HTS_CHECK(ElevationAt(ReliefData(), 9.0, 71.0, 2550.0) < 0.0);      // an empty picture
	ReliefData Torn = R; Torn.Elev.resize(4);                           // a damaged picture
	HTS_CHECK(ElevationAt(Torn, 9.0, 71.0, 2550.0) < 0.0);
}

HTS_TEST(Atlas_FitZMax_TakesTheMedianOfTheKnownPlaces)
{
	using namespace HtsUi::Atlas;
	// three places whose bytes and real altitudes agree on 7650 m, plus one far off: the median ignores it
	std::vector<std::pair<double, double>> P = { { 51.0, 1530.0 }, { 60.0, 1800.0 }, { 100.0, 3000.0 }, { 40.0, 5000.0 } };
	HTS_CHECK_NEAR(FitZMax(P), 7650.0, 1.0);
	HTS_CHECK(FitZMax({ { 51.0, 1530.0 } }) < 0.0);                     // one place is not enough to trust
	HTS_CHECK(FitZMax({}) < 0.0);
	HTS_CHECK(FitZMax({ { 0.0, 1500.0 }, { 4.0, 1500.0 } }) < 0.0);     // bytes near zero say nothing
	HTS_CHECK(FitZMax({ { 50.0, -1.0 }, { 60.0, 0.0 } }) < 0.0);        // unknown altitudes
}
