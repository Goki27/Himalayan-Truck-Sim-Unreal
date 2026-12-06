#pragma once

// The vertical scale of a map, in ONE place: real altitude in metres = game height in metres x the map's AltitudeScale. The weather core's altitude, the
// sky's cloud base, the truck's thin-air power loss and its wind all read it through UHtsWorldStateSubsystem::GetAltitudeScale(); nothing keeps a factor
// of its own (30 Oct 2026: the 1:1 corridor ran with the Kumaon factor 10, so the 1,600 m route was 16,000 m: -21 C, 10 m/s wind and a truck at 44 %
// power in October noon). Kumaon (the 1:19 x 1:10 compressed map) stays 10 until it is retired; the corridor is real size, 1. A map that is not in the
// table is NOT given a silent default: the caller logs a warning and uses 1 (the project's direction).
// Plain C++ (no Unreal): Tests/WorldCore/Test_WorldScale.cpp.

#include <string>

namespace HtsEnv
{
	/** Real altitude in metres of a point GameZCm centimetres up (Unreal units), on a map with this AltitudeScale. */
	inline double RealAltitudeM(double GameZCm, double AltitudeScale) { return GameZCm * 0.01 * AltitudeScale; }

	/** The aerial perspective (haze) factor of a map: the legacy factor made for the 1:19 compressed map only where the map is compressed (AltitudeScale of 2 or more), 1 on a real size map and for any broken number. */
	inline double AerialPerspectiveFactor(double AltitudeScale, double LegacyFactor)
	{
		const bool bCompressed = AltitudeScale == AltitudeScale && AltitudeScale >= 2.0 && AltitudeScale < 1.0e6;
		return bCompressed && LegacyFactor == LegacyFactor && LegacyFactor > 0.0 && LegacyFactor < 1.0e6 ? LegacyFactor : 1.0;
	}

	/** A map's short name without the editor's play-in-editor prefix ("UEDPIE_0_Kumaon" -> "Kumaon"); a name without the prefix is returned as it is. */
	std::string StripPlayPrefix(const std::string& MapName);

	/** The AltitudeScale of a listed map (any case, play-in-editor prefix allowed): true and Out; for an unlisted or empty name false and Out = 1. */
	bool AltitudeScaleForMap(const std::string& MapName, double& Out);
}
