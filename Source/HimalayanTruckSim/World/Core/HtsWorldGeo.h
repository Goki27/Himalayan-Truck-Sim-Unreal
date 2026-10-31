// Geography of the world map core: latitude / longitude, the Lambert conformal conic projection of the India map, the game frame of a region (game metres <-> latitude / longitude),
// rings (inside tests, distances, ear-clipping triangulation for the filled outline) and the pixel view of the map. No Unreal types, doubles, degrees at the interface.
// Game axes (Docs/UTTARAKHAND_MAP.md): x east, y south, z up, game metres; a game metre is HScale real metres across and VScale real metres up (Data/Regions/regions.json).
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace HtsWorld
{
	constexpr double Pi = 3.14159265358979323846;
	constexpr double EarthRadiusM = 6371008.8;   // mean radius: the map is a picture of a few thousand kilometres, a sphere is exact enough

	inline double ToRad(double Degrees) { return Degrees * (Pi / 180.0); }
	inline double ToDeg(double Radians) { return Radians * (180.0 / Pi); }

	struct LatLon
	{
		double Lat = 0.0;   // degrees north
		double Lon = 0.0;   // degrees east
	};

	struct Vec2
	{
		double X = 0.0, Y = 0.0;
		constexpr Vec2() = default;
		constexpr Vec2(double InX, double InY) : X(InX), Y(InY) {}
		constexpr Vec2 operator+(const Vec2& O) const { return Vec2(X + O.X, Y + O.Y); }
		constexpr Vec2 operator-(const Vec2& O) const { return Vec2(X - O.X, Y - O.Y); }
		constexpr Vec2 operator*(double S) const { return Vec2(X * S, Y * S); }
		double Size() const { return std::sqrt(X * X + Y * Y); }
	};

	/** Great-circle distance in kilometres (haversine): for checks and labels on the world map, not for the game. */
	double DistanceKm(const LatLon& A, const LatLon& B);

	/** Lambert conformal conic projection on a sphere. The default is the one of the Survey of India's national grid (origin 24 N 80 E, standard parallels 12.472955 and 35.172805 N). The plane is in metres, X east, Y north. */
	class Lcc
	{
	public:
		Lcc() { Set(24.0, 80.0, 12.472955, 35.172805); }
		Lcc(double Lat0, double Lon0, double Lat1, double Lat2) { Set(Lat0, Lon0, Lat1, Lat2); }
		void Set(double Lat0, double Lon0, double Lat1, double Lat2);
		Vec2 Forward(const LatLon& P) const;
		LatLon Inverse(const Vec2& M) const;
		double OriginLon() const { return Lon0Deg; }

	private:
		double Lon0Deg = 80.0, Lon0Rad = 0.0, N = 0.0, F = 0.0, Rho0 = 0.0;
	};

	/** The game frame of one region: its centre, and the horizontal and vertical compression of the game (Data/Regions/regions.json: h_scale, v_scale). */
	struct RegionFrame
	{
		/** The region square reaches HalfExtentM real metres from its centre to every side (world_map.json half_extent_m; 154,432 m = the 1:19 maps' 8128 game metres x 19, so the
		 *  squares stay where they are at 1:1), which is HalfExtentM / HScale game metres. R1 (31 Oct 2026): at 1:1 the game metres are the real metres. */
		static constexpr double MetresPerDegLat = 110574.0;

		double Lat0 = 0.0, Lon0 = 0.0, HScale = 19.0, VScale = 10.0, HalfExtentM = 154432.0;

		double MetresPerDegLon() const { return 111320.0 * std::cos(ToRad(Lat0)); }
		/** Game metres (x east, y south) of a latitude / longitude. */
		Vec2 ToGame(const LatLon& P) const { return Vec2((P.Lon - Lon0) * MetresPerDegLon() / HScale, -(P.Lat - Lat0) * MetresPerDegLat / HScale); }
		LatLon ToLatLon(double X, double Y) const { return LatLon{ Lat0 - Y * HScale / MetresPerDegLat, Lon0 + X * HScale / MetresPerDegLon() }; }
		/** Real altitude in metres of a game height. */
		double AltitudeM(double Z) const { return Z * VScale; }
		/** The four corners of the landscape square: north-west, north-east, south-east, south-west. */
		std::array<LatLon, 4> Corners() const;
		/** The half extent in game metres (real metres over the compression; 8128 on the 1:19 maps, 154,432 at 1:1). */
		double HalfExtentGameM() const { return HalfExtentM / HScale; }
		bool Contains(double X, double Y) const { return std::fabs(X) <= HalfExtentGameM() && std::fabs(Y) <= HalfExtentGameM(); }
	};

	/** Compass bearing (degrees clockwise from north, 0..360) of a heading given as a yaw in degrees (0 = game +x = east, positive turns towards +y = south). */
	double BearingOfYaw(double YawDeg);

	struct Bounds2
	{
		Vec2 Min = Vec2(1e300, 1e300);
		Vec2 Max = Vec2(-1e300, -1e300);
		void Add(const Vec2& P)
		{
			if (P.X < Min.X) Min.X = P.X;
			if (P.Y < Min.Y) Min.Y = P.Y;
			if (P.X > Max.X) Max.X = P.X;
			if (P.Y > Max.Y) Max.Y = P.Y;
		}
		bool Valid() const { return Min.X <= Max.X && Min.Y <= Max.Y; }
		Vec2 Size() const { return Max - Min; }
		Vec2 Centre() const { return (Min + Max) * 0.5; }
	};

	/** Signed area of a ring: positive for counter-clockwise (Y up). A repeated last point is fine. */
	double SignedArea(const std::vector<Vec2>& Ring);
	/** Even-odd test; a point on the edge may fall either way. */
	bool PointInRing(const std::vector<Vec2>& Ring, const Vec2& P);
	/** Distance from P to the nearest edge of the ring (the ring is closed implicitly). */
	double DistanceToRing(const std::vector<Vec2>& Ring, const Vec2& P);
	/**
	 * Ear clipping of a simple ring without holes: corner indices, three per triangle, all counter-clockwise. A repeated last point is ignored.
	 * A grid over the corners keeps the "is another corner inside this ear" test local, so a coastline of ten thousand corners takes milliseconds.
	 * Empty when the ring has fewer than three distinct corners or crosses itself so that no ear is left.
	 */
	std::vector<uint32_t> Triangulate(const std::vector<Vec2>& Ring);
	/**
	 * Douglas-Peucker on a closed ring (no repeated last point in the result): every dropped corner lies within Tolerance of the simplified line.
	 * A ring that would shrink below four corners (an island smaller than the tolerance) is returned unchanged, so no island disappears.
	 */
	std::vector<Vec2> SimplifyRing(const std::vector<Vec2>& Ring, double Tolerance);

	/** The pixel view of the map: which plane point (metres) sits at the middle of the map area, and how many pixels one metre is. North is up. */
	struct MapView
	{
		Vec2 Centre;
		double PixelsPerMetre = 1e-3;
		Vec2 ScreenCentre;
		Vec2 ToScreen(const Vec2& Plane) const { return Vec2(ScreenCentre.X + (Plane.X - Centre.X) * PixelsPerMetre, ScreenCentre.Y - (Plane.Y - Centre.Y) * PixelsPerMetre); }
		Vec2 ToPlane(const Vec2& Screen) const { return Vec2(Centre.X + (Screen.X - ScreenCentre.X) / PixelsPerMetre, Centre.Y - (Screen.Y - ScreenCentre.Y) / PixelsPerMetre); }
		/** A blend of two views: the centre moves in a straight line, the scale changes by the same factor every instant (a steady zoom). */
		static MapView Blend(const MapView& A, const MapView& B, double T);
	};
}
