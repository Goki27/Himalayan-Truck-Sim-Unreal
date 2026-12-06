// The look of the world map as an atlas, as plain C++ (no Unreal types, tested by Tests/UiCore/Test_Atlas.cpp): the hill shading and the rivers of a height grid, the colours of the land, the file that holds
// the baked relief of a region, the easing of the opening zoom, the pulse of the pins, the ornaments of a medallion and the simplifying of a polyline. The Slate painter (UI/SHtsWorldMapView) only draws what comes out of here.
// The relief is baked once by a tool (Test_Atlas Debug_BuildAtlas) from the real heights of the region and loaded as one small texture; nothing is computed per frame.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace HtsUi::Atlas
{
	struct Pt
	{
		double X = 0.0, Y = 0.0;
	};

	/** Heights in metres on a regular grid, row 0 in the north, column 0 in the west; CellM is the size of a cell in metres. */
	struct Grid
	{
		int W = 0, H = 0;
		double CellM = 1.0;
		std::vector<float> Z;
		bool IsValid() const { return W > 0 && H > 0 && CellM > 0.0 && Z.size() == static_cast<size_t>(W) * static_cast<size_t>(H); }
	};

	/** The light of a sun at Azimuth (degrees clockwise from north) and Altitude above the horizon on every cell, 0 .. 255 (a flat cell has 255 * sin(Altitude)). Empty when the grid is not valid. */
	std::vector<uint8_t> Hillshade(const Grid& G, double AzimuthDeg = 315.0, double AltitudeDeg = 42.0, double ZFactor = 1.0);

	/** How many cells drain through each cell (itself included): hollows are filled first (priority flood), every cell then flows to the neighbour it was reached from, the edge cells are the outlets. Empty when the grid is not valid. */
	std::vector<float> FlowAccumulation(const Grid& G);

	/** 0 below MinCells, then growing with the logarithm up to 255 for a river of 2000 times that. */
	uint8_t RiverByte(float Cells, float MinCells);
	uint8_t ElevationByte(float Z, float ZMin, float ZMax);

	struct Rgb
	{
		uint8_t R = 0, G = 0, B = 0;
	};

	/** The colour of the land at a relative height: green lowlands, ochre foothills, brown slopes, pale rock and snow. */
	Rgb Hypso(float T01);
	/** One texel of the relief: the hypsometric colour lit by the shade (170 is a flat cell), with the river laid over it in blue. */
	Rgb Texel(uint8_t Shade, uint8_t Elev, uint8_t River);

	/** How long the map takes to zoom from India to the home region when it opens. */
	constexpr double OpenZoomSeconds = 1.8;
	/** 0 at the start, 1 after Seconds >= Duration, smooth at both ends (the zoom from India to the region when the map opens). */
	double OpenZoom(double Seconds, double Duration = OpenZoomSeconds);
	/** A breath between 0 and 1 with the period in seconds (the pulse of a pin). */
	double Pulse(double Seconds, double Period = 1.6);
	/** Count points on a ring of Radius (the diamonds of a medallion); the first lies at Phase on the x axis. */
	std::vector<std::pair<double, double>> Ornaments(int Count, double Radius, double PhaseRad);

	/** Douglas-Peucker: the line with fewer points; no original point is further than Tolerance from the result. */
	std::vector<Pt> Simplify(const std::vector<Pt>& Line, double Tolerance);
	double MaxDistanceToPolyline(const std::vector<Pt>& Original, const std::vector<Pt>& Line);

	/** The baked relief of one region: three bytes per cell (shade, relative height, river) and the degrees the picture covers. */
	struct ReliefData
	{
		int W = 0, H = 0;
		double LatS = 0.0, LatN = 0.0, LonW = 0.0, LonE = 0.0;
		std::vector<uint8_t> Shade, Elev, River;
		bool IsValid() const
		{
			const size_t N = static_cast<size_t>(W > 0 ? W : 0) * static_cast<size_t>(H > 0 ? H : 0);
			return W > 0 && H > 0 && Shade.size() == N && Elev.size() == N && River.size() == N;
		}
	};

	std::string ReliefToBytes(const ReliefData& R);
	/** Reads the file; a damaged file (magic, sizes, length) gives false with the reason, never a crash. */
	bool ReliefFromBytes(std::string_view Bytes, ReliefData& Out, std::string& Error);
	/** The picture as B, G, R, A bytes for a texture (empty when the data is not valid). */
	std::vector<uint8_t> ReliefToBgra(const ReliefData& R);
	/** The height in metres at a point: the relative-height byte (0..255 of ZMax) read bilinearly between the four cells around it; -1 outside the picture, without a height range, or from a damaged picture. */
	double ElevationAt(const ReliefData& R, double Lat, double Lon, double ZMax);
	/** The ZMax that fits places of known altitude: pairs of (byte at the place, real altitude in metres); the median of Altitude * 255 / byte, so one wrong place does not move it. -1 with fewer than two usable places. */
	double FitZMax(const std::vector<std::pair<double, double>>& ByteAndAltitude);
}
