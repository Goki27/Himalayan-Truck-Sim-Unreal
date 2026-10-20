#pragma once

#include "CoreMinimal.h"

/**
 * Geo-reference of the game world: real lat / lon <-> game metres, and the landscape numbers.
 * Game axes = Unreal axes: +X east, +Y south, +Z up (metres here, Unreal uses cm). Game (0, 0) is real (Lat0, Lon0); 1 game metre = HScale real metres horizontally and
 * VScale real metres vertically. Same numbers as Tools/kumaon/geo.py + mapspec.py (the oracle of phase 1); one place, no copies.
 */
struct HTSWORLDGENCORE_API FHtsGeoRef
{
	double Lat0 = 29.60;
	double Lon0 = 79.88;
	double MetresPerDegLat = 110574.0;
	double MetresPerDegLon = 0.0;          // 111320 * cos(Lat0), set by Update()
	double HScale = 19.0;
	double VScale = 10.0;

	/** Landscape: VertsPerSide x VertsPerSide vertices QuadM apart, vertex (0, 0) at the north-west corner; world z (cm) = actorZ + (v - 32768) * zScale / 128. */
	int32 LandscapeVerts = 8129;
	double LandscapeQuadM = 2.0;
	double LandscapeActorZM = 400.0;
	double LandscapeZScale = 160.0;

	FHtsGeoRef() { Update(); }

	void Update() { MetresPerDegLon = 111320.0 * FMath::Cos(FMath::DegreesToRadians(Lat0)); }

	/** Real metres east / north of the map centre. */
	FVector2d LatLonToReal(double Lat, double Lon) const { return FVector2d((Lon - Lon0) * MetresPerDegLon, (Lat - Lat0) * MetresPerDegLat); }

	/** Game metres: x east, y south. */
	FVector2d LatLonToGame(double Lat, double Lon) const
	{
		const FVector2d R = LatLonToReal(Lat, Lon);
		return FVector2d(R.X / HScale, -R.Y / HScale);
	}

	/** (lat, lon) of a game position. */
	FVector2d GameToLatLon(const FVector2d& G) const { return FVector2d(Lat0 + (-G.Y * HScale) / MetresPerDegLat, Lon0 + (G.X * HScale) / MetresPerDegLon); }

	double RealAltToGameZ(double AltM) const { return AltM / VScale; }

	double LandscapeExtentM() const { return (LandscapeVerts - 1) * LandscapeQuadM; }
	double LandscapeCornerM() const { return -LandscapeExtentM() * 0.5; }

	/** Landscape height value (uint16) -> game height in metres. */
	double U16ToGameZ(double V) const { return LandscapeActorZM + (V - 32768.0) * LandscapeZScale / (100.0 * 128.0); }
};
