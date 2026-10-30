#include "World/Core/HtsWorldScale.h"

#include <cctype>

namespace HtsEnv
{
	namespace
	{
		struct MapScaleEntry { const char* Map; double Scale; };
		// the maps of the project that have a vertical scale; Showroom has no terrain (1 changes nothing there)
		const MapScaleEntry MapScaleTable[] = {
			{ "Kumaon", 10.0 },           // the compressed map: h_scale 19, v_scale 10 (Data/Regions/regions.json)
			{ "AlmoraRanikhet", 1.0 },    // the 1:1 corridor (Maps/Corridor)
			{ "Showroom", 1.0 },
		};

		bool MapNameEqualNoCase(const std::string& A, const char* B)
		{
			size_t I = 0;
			for (; I < A.size() && B[I]; ++I)
				if (std::tolower(static_cast<unsigned char>(A[I])) != std::tolower(static_cast<unsigned char>(B[I]))) return false;
			return I == A.size() && !B[I];
		}
	}

	std::string StripPlayPrefix(const std::string& MapName)
	{
		static const char Prefix[] = "UEDPIE_";
		const size_t PrefixLen = sizeof(Prefix) - 1;
		if (MapName.compare(0, PrefixLen, Prefix) != 0) return MapName;
		size_t I = PrefixLen;
		while (I < MapName.size() && std::isdigit(static_cast<unsigned char>(MapName[I]))) ++I;
		if (I == PrefixLen || I >= MapName.size() || MapName[I] != '_') return MapName;     // "UEDPIE_" without a number and an underscore is not the prefix
		return MapName.substr(I + 1);
	}

	bool AltitudeScaleForMap(const std::string& MapName, double& Out)
	{
		const std::string Name = StripPlayPrefix(MapName);
		for (const MapScaleEntry& E : MapScaleTable)
			if (MapNameEqualNoCase(Name, E.Map)) { Out = E.Scale; return true; }
		Out = 1.0;
		return false;
	}
}
