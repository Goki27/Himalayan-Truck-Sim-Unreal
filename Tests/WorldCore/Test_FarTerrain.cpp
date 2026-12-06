// The far terrain (World/Core/HtsFarTerrain.h): a coarse mesh of the real heights out to the horizon, so the sky atmosphere's planet (the blue "sea" seen from Almora start) is never what lies
// beyond the corridor's own landscape. Plain C++: a grid of heights in -> vertices, vertex colours and triangles out, with a hole where the real landscape is.
#include "HtsTest.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <limits>
#include <vector>

#include "World/Core/HtsFarTerrain.h"

using namespace HtsFar;

namespace
{
	Grid Flat(int N, double Quad, int16_t Z)
	{
		Grid G;
		G.N = N; G.QuadM = Quad; G.X0 = -0.5 * (N - 1) * Quad; G.Y0 = -0.5 * (N - 1) * Quad;
		G.Z.assign(static_cast<size_t>(N) * N, Z);
		return G;
	}
	double NormalZ(const Mesh& M, size_t T)
	{
		const uint32_t A = M.Idx[3 * T], B = M.Idx[3 * T + 1], C = M.Idx[3 * T + 2];
		const float* P = M.Pos.data();
		const double Ux = P[3 * B] - P[3 * A], Uy = P[3 * B + 1] - P[3 * A + 1], Vx = P[3 * C] - P[3 * A], Vy = P[3 * C + 1] - P[3 * A + 1];
		return Ux * Vy - Uy * Vx;
	}
}

HTS_TEST(FarTerrain_FlatGridMakesTwoTrianglesPerCellAllFacingTheSameWay)
{
	const Grid G = Flat(5, 100.0, 1500);
	const Mesh M = BuildMesh(G, Options());
	HTS_CHECK_EQ(M.Pos.size(), static_cast<size_t>(25 * 3));
	HTS_CHECK_EQ(M.Col.size(), static_cast<size_t>(25 * 4));
	HTS_CHECK_EQ(M.Idx.size(), static_cast<size_t>(32 * 3));
	for (size_t T = 0; T < M.Idx.size() / 3; ++T) HTS_CHECK(NormalZ(M, T) > 0.0);
	for (size_t V = 0; V < 25; ++V) HTS_CHECK_NEAR(M.Pos[3 * V + 2], 1500.0, 1e-3);
	for (uint32_t I : M.Idx) HTS_CHECK(I < 25);
}

HTS_TEST(FarTerrain_TheHoleHasNoTrianglesAndTheRestKeepsThem)
{
	const Grid G = Flat(9, 100.0, 1000);                    // x, y from -400 to 400
	Options O;
	O.bHole = true; O.HoleMinX = -200; O.HoleMaxX = 200; O.HoleMinY = -200; O.HoleMaxY = 200;   // 4 x 4 cells
	const Mesh M = BuildMesh(G, O);
	HTS_CHECK_EQ(M.Idx.size(), static_cast<size_t>(2 * (64 - 16) * 3));
	// a cell that only touches the hole's edge is kept (its middle is outside)
	O.HoleMinX = -150; O.HoleMaxX = 150; O.HoleMinY = -150; O.HoleMaxY = 150;
	HTS_CHECK(BuildMesh(G, O).Idx.size() > 2 * 48 * 3 - 1);
}

HTS_TEST(FarTerrain_TheEdgeOfTheHoleSinksSoItNeverPokesThroughTheRealLandscape)
{
	const Grid G = Flat(41, 100.0, 1000);                   // -2000 .. 2000
	Options O;
	O.bHole = true; O.HoleMinX = -500; O.HoleMaxX = 500; O.HoleMinY = -500; O.HoleMaxY = 500;
	O.SinkM = 40.0; O.SinkFadeM = 1000.0;
	const Mesh M = BuildMesh(G, O);
	// the vertex at (600, 0) is 100 m outside the hole: sunk by 40 * (1 - 100/1000) = 36 m; the one at (2000, 0) is 1500 m away: not sunk
	double Near = 1e9, Far = 1e9;
	for (size_t V = 0; V < M.Pos.size() / 3; ++V)
	{
		if (std::fabs(M.Pos[3 * V] - 600.0) < 1e-3 && std::fabs(M.Pos[3 * V + 1]) < 1e-3) Near = M.Pos[3 * V + 2];
		if (std::fabs(M.Pos[3 * V] - 2000.0) < 1e-3 && std::fabs(M.Pos[3 * V + 1]) < 1e-3) Far = M.Pos[3 * V + 2];
	}
	HTS_CHECK_NEAR(Near, 1000.0 - 36.0, 1e-3);
	HTS_CHECK_NEAR(Far, 1000.0, 1e-3);
}

HTS_TEST(FarTerrain_ColoursFollowHeightAndSlope)
{
	const Colour Valley = ColourFor(900.0, 0.05), Pine = ColourFor(2200.0, 0.2), Alpine = ColourFor(3600.0, 0.1), Snow = ColourFor(5200.0, 0.1), Cliff = ColourFor(2000.0, 1.2);
	HTS_CHECK(Snow.R > 200 && Snow.G > 200 && Snow.B > 200);                // snow is white
	HTS_CHECK(Valley.G > Valley.B && Valley.G > Valley.R - 40);             // green-brown, never blue
	HTS_CHECK(Pine.G >= Pine.R && Pine.G > Pine.B);
	HTS_CHECK(Cliff.R > Cliff.G - 5 && Cliff.R < 170);                      // grey-brown rock
	HTS_CHECK(Alpine.R != Pine.R || Alpine.G != Pine.G);
	for (const Colour& C : { Valley, Pine, Alpine, Snow, Cliff }) HTS_CHECK_EQ(static_cast<int>(C.A), 255);
	// the same input gives the same colour; a NaN falls back to a plain land colour
	HTS_CHECK(ColourFor(2200.0, 0.2).G == Pine.G);
	const Colour N = ColourFor(std::nan(""), std::nan(""));
	HTS_CHECK(N.G > 0 && N.A == 255);
}

HTS_TEST(FarTerrain_BrokenInputsGiveAnEmptyMeshNotACrash)
{
	Grid G = Flat(5, 100.0, 1000);
	G.Z.pop_back();                                         // the heights do not fill the grid
	HTS_CHECK(BuildMesh(G, Options()).Idx.empty());
	Grid Z0; HTS_CHECK(BuildMesh(Z0, Options()).Idx.empty());
	Grid One = Flat(1, 100.0, 5); HTS_CHECK(BuildMesh(One, Options()).Idx.empty());
	Grid Nan = Flat(5, std::nan(""), 5); HTS_CHECK(BuildMesh(Nan, Options()).Idx.empty());
	Grid Neg = Flat(5, -100.0, 5); HTS_CHECK(BuildMesh(Neg, Options()).Idx.empty());
	Grid Huge; Huge.N = 100000; Huge.QuadM = 1.0; HTS_CHECK(BuildMesh(Huge, Options()).Idx.empty());   // N * N would overflow: refused, nothing allocated
	// extreme heights and a hole that covers everything
	Grid Ext = Flat(4, 100.0, std::numeric_limits<int16_t>::max());
	HTS_CHECK_EQ(BuildMesh(Ext, Options()).Idx.size(), static_cast<size_t>(2 * 9 * 3));
	Options All; All.bHole = true; All.HoleMinX = -1e9; All.HoleMaxX = 1e9; All.HoleMinY = -1e9; All.HoleMaxY = 1e9;
	HTS_CHECK(BuildMesh(Ext, All).Idx.empty());
	Options Bad; Bad.bHole = true; Bad.HoleMinX = std::nan(""); Bad.SinkM = std::nan("");
	HTS_CHECK_EQ(BuildMesh(Ext, Bad).Idx.size(), static_cast<size_t>(2 * 9 * 3));      // a NaN hole is no hole
}

HTS_TEST(FarTerrain_BinFileRoundTripsAndRefusesDamage)
{
	Grid G = Flat(6, 250.0, 0);
	for (size_t I = 0; I < G.Z.size(); ++I) G.Z[I] = static_cast<int16_t>(static_cast<int>(I) * 37 - 300);
	G.X0 = -1234.5; G.Y0 = 987.25;
	const std::vector<uint8_t> B = Serialise(G);
	Grid R;
	HTS_CHECK(Parse(B, R));
	HTS_CHECK_EQ(R.N, 6);
	HTS_CHECK_NEAR(R.QuadM, 250.0, 1e-9);
	HTS_CHECK_NEAR(R.X0, -1234.5, 1e-9);
	HTS_CHECK_NEAR(R.Y0, 987.25, 1e-9);
	HTS_CHECK(R.Z == G.Z);
	// damage: truncated, wrong magic, wrong count, empty
	std::vector<uint8_t> T(B.begin(), B.end() - 3); Grid X; HTS_CHECK(!Parse(T, X));
	std::vector<uint8_t> M = B; M[0] ^= 0xFF; HTS_CHECK(!Parse(M, X));
	HTS_CHECK(!Parse(std::vector<uint8_t>(), X));
	std::vector<uint8_t> C = B; C[4] = 0xFF; C[5] = 0xFF; C[6] = 0xFF; C[7] = 0x7F; HTS_CHECK(!Parse(C, X));   // a grid size of 2 billion
}

#include "TestSupport.h"

HTS_TEST(FarTerrain_TheBakedFileOfTheCorridorMapIsTheRealHimalaya)
{
	// Data/Map/AlmoraRanikhet/far_terrain.bin, baked by -Task=FarTerrain from the SRTM tiles (160 km a side at 250 m, centred on the corridor grid's origin)
	const std::string Text = HtsWorldTest::MustReadProjectFile("Data/Map/AlmoraRanikhet/far_terrain.bin");
	const std::vector<uint8_t> Bytes(Text.begin(), Text.end());
	Grid G;
	HTS_REQUIRE(Parse(Bytes, G));
	HTS_CHECK_EQ(G.N, 641);
	HTS_CHECK_NEAR(G.QuadM, 250.0, 1e-9);
	HTS_CHECK_NEAR(G.X0, -80000.0, 1e-6);
	const int16_t Centre = G.Z[static_cast<size_t>(320) * 641 + 320];
	HTS_CHECK_MSG(Centre > 1000 && Centre < 2200, "the grid origin (Almora, about 1,500 m) reads " + std::to_string(Centre) + " m");
	int16_t Lo = 32767, Hi = -32768;
	for (const int16_t V : G.Z) { Lo = std::min(Lo, V); Hi = std::max(Hi, V); }
	HTS_CHECK_MSG(Hi > 6000, "the high Himalaya (Nanda Devi 7,816 m is inside) tops at " + std::to_string(Hi));
	HTS_CHECK_MSG(Lo < 500, "the plains (Terai, about 200 m) bottom at " + std::to_string(Lo));
	// the whole mesh builds with the hole of the corridor's own landscape (+-16.2 km) and every triangle faces up
	Options O; O.bHole = true; O.HoleMinX = -16200; O.HoleMaxX = 16200; O.HoleMinY = -16200; O.HoleMaxY = 16200; O.SinkM = 30; O.SinkFadeM = 3000;
	const Mesh M = BuildMesh(G, O);
	HTS_CHECK(M.Idx.size() > 1000000);
	HTS_CHECK(M.Idx.size() < 640u * 640u * 6u);
	for (size_t T = 0; T < M.Idx.size() / 3; T += 997) HTS_CHECK(NormalZ(M, T) > 0.0);
}

HTS_TEST(FarTerrain_NormalsAreTheSlopesOfTheGroundAndPointUp)
{
	Grid G = Flat(5, 100.0, 0);
	for (int R = 0; R < 5; ++R) for (int C = 0; C < 5; ++C) G.Z[static_cast<size_t>(R) * 5 + C] = static_cast<int16_t>(C * 50);   // z = 0.5 x
	const Mesh M = BuildMesh(G, Options());
	HTS_REQUIRE(M.Nrm.size() == M.Pos.size());
	const size_t V = 2 * 5 + 2;                              // the middle
	const double L = std::sqrt(0.25 + 1.0);
	HTS_CHECK_NEAR(M.Nrm[3 * V], -0.5 / L, 1e-5);
	HTS_CHECK_NEAR(M.Nrm[3 * V + 1], 0.0, 1e-5);
	HTS_CHECK_NEAR(M.Nrm[3 * V + 2], 1.0 / L, 1e-5);
	for (size_t I = 0; I < M.Nrm.size() / 3; ++I)
	{
		const double Len = std::sqrt(double(M.Nrm[3 * I]) * M.Nrm[3 * I] + double(M.Nrm[3 * I + 1]) * M.Nrm[3 * I + 1] + double(M.Nrm[3 * I + 2]) * M.Nrm[3 * I + 2]);
		HTS_CHECK_NEAR(Len, 1.0, 1e-5);
		HTS_CHECK(M.Nrm[3 * I + 2] > 0.0f);
	}
}

HTS_TEST(FarTerrain_WithoutACutTheMeshStaysUnderTheRealLandscapeAsABackup)
{
	// the corridor's landscape streams in cells: where a cell is not loaded the far mesh must still be the ground (else the planet's blue shows), 120 m under the real ground so it never shows through it
	const Grid G = Flat(41, 100.0, 1000);                   // -2000 .. 2000
	Options O;
	O.bHole = true; O.bCutHole = false; O.HoleMinX = -500; O.HoleMaxX = 500; O.HoleMinY = -500; O.HoleMaxY = 500; O.SinkM = 120.0; O.SinkFadeM = 1000.0;
	const Mesh M = BuildMesh(G, O);
	HTS_CHECK_EQ(M.Idx.size(), static_cast<size_t>(2 * 40 * 40 * 3));        // every cell kept
	for (size_t V = 0; V < M.Pos.size() / 3; ++V)
	{
		if (std::fabs(M.Pos[3 * V]) < 1e-3 && std::fabs(M.Pos[3 * V + 1]) < 1e-3) HTS_CHECK_NEAR(M.Pos[3 * V + 2], 1000.0 - 120.0, 1e-3);      // inside: fully sunk
		if (std::fabs(M.Pos[3 * V] - 2000.0) < 1e-3 && std::fabs(M.Pos[3 * V + 1]) < 1e-3) HTS_CHECK_NEAR(M.Pos[3 * V + 2], 1000.0, 1e-3);     // far out: as it is
	}
}
