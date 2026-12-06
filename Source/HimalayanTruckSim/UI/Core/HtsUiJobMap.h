// The map of the job board as plain C++ (no Unreal types, tested by Tests/UiCore/Test_JobMap.cpp): where a place sits on the baked relief picture, the road path of a pair of places (baked from the real road network
// by Tests/UiCore Debug_BuildJobRoutes into Data/Ui/job_routes.json: the atlas roads are simplified and not joined, so they cannot be routed over), the pins (one per place that has jobs), which job belongs to which pin
// and the glow that draws a route in. The Slate painter (UI/SHtsJobMap) only draws what comes out of here. A pair without a baked path is a straight line that says so: it is never passed off as a road.
#pragma once

#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Jobs/Core/HtsJobsData.h"
#include "Jobs/Core/HtsJobsGen.h"

namespace HtsUi::JobMap
{
	struct LatLon
	{
		double Lat = 0.0, Lon = 0.0;
	};

	/** The degrees a picture covers; row 0 is the north edge (like the baked relief). */
	struct Bounds
	{
		double LatS = 0.0, LatN = 0.0, LonW = 0.0, LonE = 0.0;
	};

	struct Uv
	{
		double U = 0.0, V = 0.0;
	};

	/** 0..1 across the picture, V down from the north edge. A degenerate (zero-size) box gives the centre, never NaN. */
	Uv ToUv(const LatLon& P, const Bounds& B);
	bool Inside(const LatLon& P, const Bounds& B);
	/** Great-circle distance in real kilometres (haversine, mean Earth radius 6371.0088 km, IUGG). */
	double DistanceKm(const LatLon& A, const LatLon& B);
	double LengthKm(const std::vector<LatLon>& Line);

	struct RouteResult
	{
		std::vector<LatLon> Line;
		bool bStraight = false;   // true: no baked road path for this pair, the line is the crow's flight (drawn dashed)
	};

	/** The road paths between the freight places: {"routes":[{"a","b","p":[[lat,lon],...]}]}, one entry per pair, from a to b. */
	class RoutePaths
	{
	public:
		/** False with the reason when the text is not that (the paths are empty then). An entry with fewer than two points or a non-finite one is skipped. */
		bool Load(std::string_view Text, std::string& Error);
		/** Like Load, but keeps what is there: a second file (the 1:1 corridor) joins the first; a pair of the same name is replaced. */
		bool Add(std::string_view Text, std::string& Error);
		/** The path from A to B (read backwards when it is stored b to a); false when the pair has none. */
		bool Find(const std::string& A, const std::string& B, std::vector<LatLon>& Out) const;
		size_t Count() const { return Items.size(); }

	private:
		std::unordered_map<std::string, std::vector<LatLon>> Items;   // "a|b"
	};

	/** A name written on the map (a town or a peak): both languages, the place, and for a peak its published height in metres (0 for a town). */
	struct Label
	{
		std::string En, Hi;
		LatLon At;
		double PeakM = 0.0;
	};
	/** {"labels":[{"en","hi","lat","lon","peak_m"?}]}: false with the reason when the text is not that. An entry without a name or with a point off the globe is skipped; a missing Hindi name is the English one. */
	bool LoadLabels(std::string_view Text, std::vector<Label>& Out, std::string& Error);

	/** The route of a job: the baked road path, or a flagged straight line between the two places. False when a place is unknown to the data. */
	bool RouteForJob(const RoutePaths& Paths, const HtsJobs::JobData& Data, const std::string& From, const std::string& To, RouteResult& Out);

	/** The altitude bands of the Region filter: 0 plains (Terai and Bhabar, below 600 m), 1 lower hills (to 1,500 m), 2 upper hills (design values; Kumaon runs from Haldwani at 434 m to Nainital at 1,938 m). Unknown or negative = 0. */
	constexpr double TerrainPlainsMaxM = 600.0, TerrainLowerMaxM = 1500.0;
	int TerrainBand(double AltM);
	/** A job is in a band when either end is (the altitude is that of the place on the road, Data/Jobs/yards.json); Band < 0 = no filter, everything matches; a place without altitude matches no band. */
	bool JobInTerrain(const HtsJobs::JobData& Data, const HtsJobs::Job& J, int Band);

	/** The first Fraction (0..1) of the line's length, cut inside a segment: the route drawn in by the glow. */
	std::vector<LatLon> Reveal(const std::vector<LatLon>& Line, double Fraction);

	/** The nearest point of Px (x, y) within Radius of (X, Y), or -1. */
	int HitPin(const std::vector<std::pair<double, double>>& Px, double X, double Y, double Radius);

	struct Pin
	{
		std::string PlaceId;
		LatLon At;
		int JobCount = 0;   // jobs that start or end here
	};

	/** One pin per place that a job starts or ends at; a place the data does not know gets none. Order: first appearance. */
	std::vector<Pin> PinsForJobs(const HtsJobs::JobData& Data, const std::vector<HtsJobs::Job>& Jobs);
	/** Indexes into Jobs of those that start or end at the place, in order. */
	std::vector<size_t> JobsAtPlace(const std::vector<HtsJobs::Job>& Jobs, const std::string& PlaceId);
}
