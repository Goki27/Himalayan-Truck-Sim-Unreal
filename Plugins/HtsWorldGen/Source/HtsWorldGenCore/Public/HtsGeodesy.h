#pragma once

#include "CoreMinimal.h"

/**
 * Real-scale geodesy for the 1:1 corridor (producer directive of 2026-10-29, Part 2.2): a transverse Mercator projection on the WGS 84 ellipsoid (Krueger series to n^6, as in
 * C. F. F. Karney, "Transverse Mercator with an accuracy of a few nanometres", J. Geodesy 85 (2011): the series are good to 5 nm within 3900 km of the central meridian), the point
 * scale factor of it, and the geodesic distance on the ellipsoid (T. Vincenty, Survey Review 23 (176), 1975) as an independent check of the projection's distortion.
 * No game scale anywhere: metres in, metres out. The 19:1 map keeps its own FHtsGeoRef.
 */
namespace HtsGeodesy
{
	struct FEllipsoid
	{
		double A = 6378137.0;                 // WGS 84 semi-major axis, m
		double F = 1.0 / 298.257223563;       // WGS 84 flattening
	};

	/** A transverse Mercator grid: x east, y north, metres. */
	struct HTSWORLDGENCORE_API FTransverseMercator
	{
		double Lat0Deg = 0.0;                 // latitude of the grid origin (its y is FalseNorthing)
		double Lon0Deg = 0.0;                 // central meridian
		double K0 = 1.0;                      // scale factor on the central meridian
		double FalseEasting = 0.0, FalseNorthing = 0.0;
		FEllipsoid E;

		/** (lat, lon) degrees -> (x east, y north) metres. */
		FVector2d Forward(double LatDeg, double LonDeg) const;

		/** (x east, y north) metres -> (lat, lon) degrees. */
		FVector2d Inverse(double X, double Y) const;

		/** The point scale factor at (lat, lon): grid distance / ellipsoid distance for a short line there. */
		double ScaleFactor(double LatDeg, double LonDeg) const;
	};

	/** UTM zone 1..60, northern or southern hemisphere (EPSG:326zz / 327zz). */
	HTSWORLDGENCORE_API FTransverseMercator Utm(int32 Zone, bool bNorth);

	/**
	 * A low-distortion grid for a bounded area: central meridian and origin at the area's centre, scale factor 1 + h / R so that grid distances equal distances on the ground at the
	 * mean height h above the ellipsoid (the height factor R / (R + h) and the projection's scale cancel at the centre). R is the Gaussian mean radius at the centre latitude.
	 */
	HTSWORLDGENCORE_API FTransverseMercator GroundGrid(double CentreLatDeg, double CentreLonDeg, double MeanHeightM);

	/** Gaussian mean radius of curvature at a latitude (sqrt(M N)), metres. */
	HTSWORLDGENCORE_API double MeanRadius(const FEllipsoid& E, double LatDeg);

	/** Geodesic distance on the ellipsoid (Vincenty's inverse method). Returns -1 when the iteration does not converge (nearly antipodal points). Az1Deg gets the forward azimuth at point 1. */
	HTSWORLDGENCORE_API double GeodesicDistance(const FEllipsoid& E, double Lat1Deg, double Lon1Deg, double Lat2Deg, double Lon2Deg, double* Az1Deg = nullptr);

	/**
	 * The combined factor of a short grid line at height h: grid distance / ground distance = ScaleFactor * R / (R + h). 1 means the grid is true to the ground there (1:1). The
	 * corridor's acceptance test bounds |factor - 1| over every node.
	 */
	HTSWORLDGENCORE_API double CombinedFactor(const FTransverseMercator& Grid, double LatDeg, double LonDeg, double HeightM);
}
