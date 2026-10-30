#pragma once

// Inputs of the sign stage besides the road network: the region (centre, projection), the OSM place nodes with their importance, the overrides file, the Hindi words and the OSM road refs.
// Port of the first half of Tools/roads/gen_sign_manifest.py. Plain C++ (no engine types).

#include "HtsSigns.h"
#include "HtsSignsJson.h"
#include "HtsSignsNet.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace HtsSigns
{
	/** Equirectangular projection around the region centre (Tools/kumaon/geo.py): game x east, y south, 19 real metres per game metre. */
	struct Region
	{
		std::string Id;
		double Lat0 = 0, Lon0 = 0, H = 19.0, V = 10.0, KmScale = 1.0, MLat = 110574.0, MLon = 0.0, Half = 8128.0;
		std::unordered_set<std::string> Districts;      // folded names

		void Update();
		void ToGame(double Lat, double Lon, double& X, double& Y) const;
		bool Inside(double X, double Y, double Margin) const { return std::fabs(X) <= Half - Margin && std::fabs(Y) <= Half - Margin; }
	};

	bool LoadRegion(const Options& O, Region& R, std::string& Error);

	/** OSM files written one element per line (Tools/osm/pbf_extract.py): Fn gets every element whose raw line passes Prefilter (null: all). Other layouts are parsed whole. */
	bool ForEachElement(const std::string& Path, const std::function<bool(const char*, size_t)>& Prefilter, const std::function<void(const JValue&)>& Fn, std::string& Error);

	struct Place
	{
		int64_t Id = 0;
		std::string Name, Hi, Type, Ele;
		bool HaveEle = false;
		long long Pop = 0;
		bool Hq = false;
		double X = 0, Y = 0;
		int Importance = 4;              // 1 district HQ / big city ... 3 village that may appear, 4 never a destination
	};

	struct Overrides
	{
		std::unordered_map<std::string, int> Imp;
		std::unordered_map<std::string, std::string> Hindi;
		std::unordered_set<std::string> Skip;
	};

	void LoadOverrides(const std::string& File, Overrides& O);

	/** The place nodes of OsmDir/places.json inside the map, named in Latin letters, with importance (type, population, district HQ, overrides), one place per name within 3 km, most important first. */
	bool LoadPlaces(const Options& Opt, const Region& Rg, const Overrides& Ov, std::vector<Place>& Out, std::string& Error);

	/** Key of a Hindi word: the place name (letters and digits, at most 20) + four hex digits of the SHA-1 of the NFC text. */
	std::string HindiKey(const std::string& Latin, const std::string& Hindi);

	/** Shapes the words that the cache lacks (hindi_outlines.ps1 with Windows' text engine) and merges them into Cache and the cache file. */
	void ShapeMissing(const std::vector<std::pair<std::string, std::string>>& Texts, const std::string& CachePath, const std::string& Script, JValue& Cache, const LogFn& Log);

	/** Gives the NH / SH pieces of the network that carry no ref the ref of the nearest OSM way of OsmDir/roads.json (a vote along the road). */
	void MatchRefs(const Options& Opt, const Region& Rg, Net& N, const LogFn& Log);

	std::string Sprintf1(const char* Format, double V);
}
