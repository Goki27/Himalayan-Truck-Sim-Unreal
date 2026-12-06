// The far terrain: a coarse mesh of the real (SRTM) heights out to the horizon, laid round the corridor's own landscape. Without it the sky atmosphere's planet (ground at z = 0) shows as a flat blue
// "sea" wherever the level has no ground (6 Dec 2026, frames claude_temp/cockpit_view/frames/sea_flags_*.png). Plain C++ (Tests/WorldCore, Test_FarTerrain.cpp): a grid of heights goes in, vertices,
// vertex colours and triangles come out; the editor task bakes the grid (Data/Map/<Map>/far_terrain.bin), the game builds the mesh from it (World/HtsFarTerrainActor).
// shortcut: colours come from height and slope only (no land-cover data), when the full-map land cover exists this takes its colours from it.
#pragma once

#include <cstdint>
#include <vector>

namespace HtsFar
{
	/** Heights (whole metres, above sea level) of a square grid: vertex (row r, column c) is at level metres (X0 + c * QuadM, Y0 + r * QuadM). */
	struct Grid
	{
		int N = 0;                      // vertices a side
		double QuadM = 0.0;
		double X0 = 0.0, Y0 = 0.0;
		std::vector<int16_t> Z;         // N * N, row after row
	};

	struct Options
	{
		bool bHole = false;             // no triangles where the corridor's own landscape lies (the cell's middle inside the rectangle)
		bool bCutHole = true;           // false: the triangles stay and the ground inside the rectangle is only sunk (a backup under a landscape that streams in cells)
		double HoleMinX = 0.0, HoleMaxX = 0.0, HoleMinY = 0.0, HoleMaxY = 0.0;
		double SinkM = 0.0;             // the ground next to the hole is lowered by up to this much, so the far mesh never shows through the real landscape
		double SinkFadeM = 1000.0;      // ... fading to nothing this far from the hole
	};

	struct Colour { uint8_t R = 0, G = 0, B = 0, A = 255; };

	struct Mesh
	{
		std::vector<float> Pos;         // x, y, z metres per vertex
		std::vector<float> Nrm;         // the ground's unit normal per vertex, from the slope of the heights (z always positive)
		std::vector<uint8_t> Col;       // r, g, b, a per vertex
		std::vector<uint32_t> Idx;      // triangles, counter-clockwise seen from above (x east, y up the page): the normal's z is positive
	};

	/** The land colour of a height (m) and a slope (rise over run): snow, rock, alpine scrub, pine forest, dry farmland. */
	Colour ColourFor(double HeightM, double Slope);

	/** The mesh of the grid; empty when the grid is broken (size mismatch, N under 2 or over 4096, a quad that is not a positive number). */
	Mesh BuildMesh(const Grid& G, const Options& O);

	/** The baked file: "HFT1", int32 N, double QuadM, X0, Y0, then N * N little-endian int16. */
	std::vector<uint8_t> Serialise(const Grid& G);
	bool Parse(const std::vector<uint8_t>& Bytes, Grid& Out);
}
