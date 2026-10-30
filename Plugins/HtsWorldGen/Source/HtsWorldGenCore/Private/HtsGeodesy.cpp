#include "HtsGeodesy.h"

#include <cmath>

namespace
{
	/** The Krueger series coefficients of one ellipsoid (Karney 2011, eqs. 35-36, to n^6) and the rectifying radius A. */
	struct FGeoKrueger
	{
		double N = 0.0, A = 0.0;
		double Alpha[7] = {}, Beta[7] = {};          // index 1..6
		explicit FGeoKrueger(const HtsGeodesy::FEllipsoid& E)
		{
			N = E.F / (2.0 - E.F);
			const double n = N, n2 = n * n, n3 = n2 * n, n4 = n3 * n, n5 = n4 * n, n6 = n5 * n;
			A = E.A / (1.0 + n) * (1.0 + n2 / 4.0 + n4 / 64.0 + n6 / 256.0);
			Alpha[1] = n / 2 - 2 * n2 / 3 + 5 * n3 / 16 + 41 * n4 / 180 - 127 * n5 / 288 + 7891 * n6 / 37800;
			Alpha[2] = 13 * n2 / 48 - 3 * n3 / 5 + 557 * n4 / 1440 + 281 * n5 / 630 - 1983433 * n6 / 1935360;
			Alpha[3] = 61 * n3 / 240 - 103 * n4 / 140 + 15061 * n5 / 26880 + 167603 * n6 / 181440;
			Alpha[4] = 49561 * n4 / 161280 - 179 * n5 / 168 + 6601661 * n6 / 7257600;
			Alpha[5] = 34729 * n5 / 80640 - 3418889 * n6 / 1995840;
			Alpha[6] = 212378941 * n6 / 319334400;
			Beta[1] = n / 2 - 2 * n2 / 3 + 37 * n3 / 96 - n4 / 360 - 81 * n5 / 512 + 96199 * n6 / 604800;
			Beta[2] = n2 / 48 + n3 / 15 - 437 * n4 / 1440 + 46 * n5 / 105 - 1118711 * n6 / 3870720;
			Beta[3] = 17 * n3 / 480 - 37 * n4 / 840 - 209 * n5 / 4480 + 5569 * n6 / 90720;
			Beta[4] = 4397 * n4 / 161280 - 11 * n5 / 504 - 830251 * n6 / 7257600;
			Beta[5] = 4583 * n5 / 161280 - 108847 * n6 / 3991680;
			Beta[6] = 20648693 * n6 / 638668800;
		}
	};

	/** Conformal latitude: tan(chi) from tan(phi) (Karney 2011, eqs. 7-9). */
	double GeoTauPrime(double Tau, double E)
	{
		const double Tau1 = FMath::Sqrt(1.0 + Tau * Tau);
		const double Sig = FMath::Sinh(E * std::atanh(E * Tau / Tau1));
		return Tau * FMath::Sqrt(1.0 + Sig * Sig) - Sig * Tau1;
	}

	/** tan(phi) from tan(chi), Newton (Karney 2011, eqs. 19-21): 2-3 iterations reach double precision. */
	double GeoTauFromPrime(double TauP, double E)
	{
		const double E2m = 1.0 - E * E;
		double Tau = TauP;
		for (int32 i = 0; i < 8; ++i)
		{
			const double Tp = GeoTauPrime(Tau, E);
			const double D = (TauP - Tp) / FMath::Sqrt(1.0 + Tp * Tp) * (1.0 + E2m * Tau * Tau) / (E2m * FMath::Sqrt(1.0 + Tau * Tau));
			Tau += D;
			if (!(FMath::Abs(D) > 1e-15 * FMath::Max(1.0, FMath::Abs(Tau)))) break;
		}
		return Tau;
	}

	/** (xi, eta) on the unit sphere-like plane and the scale terms, for a point dLon from the central meridian. */
	struct FGeoXiEta { double Xi = 0, Eta = 0, XiP = 0, EtaP = 0, TauP = 0, Lam = 0; };

	FGeoXiEta GeoToXiEta(const FGeoKrueger& K, double E, double LatRad, double DLonRad)
	{
		FGeoXiEta R;
		const double Tau = FMath::Tan(LatRad);
		R.TauP = GeoTauPrime(Tau, E);
		R.Lam = DLonRad;
		R.XiP = FMath::Atan2(R.TauP, FMath::Cos(DLonRad));
		R.EtaP = std::asinh(FMath::Sin(DLonRad) / FMath::Sqrt(R.TauP * R.TauP + FMath::Square(FMath::Cos(DLonRad))));
		R.Xi = R.XiP; R.Eta = R.EtaP;
		for (int32 j = 1; j <= 6; ++j)
		{
			R.Xi += K.Alpha[j] * FMath::Sin(2 * j * R.XiP) * FMath::Cosh(2 * j * R.EtaP);
			R.Eta += K.Alpha[j] * FMath::Cos(2 * j * R.XiP) * FMath::Sinh(2 * j * R.EtaP);
		}
		return R;
	}

	double GeoEcc(const HtsGeodesy::FEllipsoid& E) { return FMath::Sqrt(E.F * (2.0 - E.F)); }
}

FVector2d HtsGeodesy::FTransverseMercator::Forward(double LatDeg, double LonDeg) const
{
	const FGeoKrueger K(E);
	const double Ec = GeoEcc(E);
	const FGeoXiEta P = GeoToXiEta(K, Ec, FMath::DegreesToRadians(LatDeg), FMath::DegreesToRadians(LonDeg - Lon0Deg));
	const FGeoXiEta O = GeoToXiEta(K, Ec, FMath::DegreesToRadians(Lat0Deg), 0.0);
	return FVector2d(FalseEasting + K0 * K.A * P.Eta, FalseNorthing + K0 * K.A * (P.Xi - O.Xi));
}

FVector2d HtsGeodesy::FTransverseMercator::Inverse(double X, double Y) const
{
	const FGeoKrueger K(E);
	const double Ec = GeoEcc(E);
	const FGeoXiEta O = GeoToXiEta(K, Ec, FMath::DegreesToRadians(Lat0Deg), 0.0);
	const double Xi = (Y - FalseNorthing) / (K0 * K.A) + O.Xi, Eta = (X - FalseEasting) / (K0 * K.A);
	double XiP = Xi, EtaP = Eta;
	for (int32 j = 1; j <= 6; ++j)
	{
		XiP -= K.Beta[j] * FMath::Sin(2 * j * Xi) * FMath::Cosh(2 * j * Eta);
		EtaP -= K.Beta[j] * FMath::Cos(2 * j * Xi) * FMath::Sinh(2 * j * Eta);
	}
	const double SinhEta = FMath::Sinh(EtaP), SinXi = FMath::Sin(XiP), CosXi = FMath::Cos(XiP);
	const double TauP = SinXi / FMath::Sqrt(SinhEta * SinhEta + CosXi * CosXi);
	const double Lat = FMath::Atan(GeoTauFromPrime(TauP, Ec));
	const double Lam = FMath::Atan2(SinhEta, CosXi);
	return FVector2d(FMath::RadiansToDegrees(Lat), Lon0Deg + FMath::RadiansToDegrees(Lam));
}

double HtsGeodesy::FTransverseMercator::ScaleFactor(double LatDeg, double LonDeg) const
{
	// Karney 2011, eqs. 25-28: k = k0 (A / a) sqrt(1 + (1 - e^2) tan^2 phi) sqrt((sigma^2 + tau^2) / (tau'^2 + cos^2 lambda))
	const FGeoKrueger K(E);
	const double Ec = GeoEcc(E);
	const double Lat = FMath::DegreesToRadians(LatDeg);
	const FGeoXiEta P = GeoToXiEta(K, Ec, Lat, FMath::DegreesToRadians(LonDeg - Lon0Deg));
	double Sigma = 1.0, Tau = 0.0;
	for (int32 j = 1; j <= 6; ++j)
	{
		Sigma += 2 * j * K.Alpha[j] * FMath::Cos(2 * j * P.XiP) * FMath::Cosh(2 * j * P.EtaP);
		Tau += 2 * j * K.Alpha[j] * FMath::Sin(2 * j * P.XiP) * FMath::Sinh(2 * j * P.EtaP);
	}
	const double T = FMath::Tan(Lat);
	return K0 * (K.A / E.A) * FMath::Sqrt(1.0 + (1.0 - Ec * Ec) * T * T) * FMath::Sqrt((Sigma * Sigma + Tau * Tau) / (P.TauP * P.TauP + FMath::Square(FMath::Cos(P.Lam))));
}

HtsGeodesy::FTransverseMercator HtsGeodesy::Utm(int32 Zone, bool bNorth)
{
	FTransverseMercator G;
	G.Lon0Deg = -183.0 + 6.0 * Zone;
	G.K0 = 0.9996;
	G.FalseEasting = 500000.0;
	G.FalseNorthing = bNorth ? 0.0 : 10000000.0;
	return G;
}

double HtsGeodesy::MeanRadius(const FEllipsoid& E, double LatDeg)
{
	const double E2 = E.F * (2.0 - E.F);
	const double S = FMath::Sin(FMath::DegreesToRadians(LatDeg));
	const double W2 = 1.0 - E2 * S * S;
	return E.A * FMath::Sqrt(1.0 - E2) / W2;           // sqrt(M N) = a sqrt(1 - e^2) / (1 - e^2 sin^2 phi)
}

HtsGeodesy::FTransverseMercator HtsGeodesy::GroundGrid(double CentreLatDeg, double CentreLonDeg, double MeanHeightM)
{
	FTransverseMercator G;
	G.Lat0Deg = CentreLatDeg;
	G.Lon0Deg = CentreLonDeg;
	const double R = MeanRadius(G.E, CentreLatDeg);
	G.K0 = (R + MeanHeightM) / R;
	return G;
}

double HtsGeodesy::CombinedFactor(const FTransverseMercator& Grid, double LatDeg, double LonDeg, double HeightM)
{
	const double R = MeanRadius(Grid.E, LatDeg);
	return Grid.ScaleFactor(LatDeg, LonDeg) * R / (R + HeightM);
}

double HtsGeodesy::GeodesicDistance(const FEllipsoid& E, double Lat1Deg, double Lon1Deg, double Lat2Deg, double Lon2Deg, double* Az1Deg)
{
	// Vincenty 1975, inverse
	const double a = E.A, f = E.F, b = a * (1.0 - f);
	const double L = FMath::DegreesToRadians(Lon2Deg - Lon1Deg);
	const double U1 = FMath::Atan((1.0 - f) * FMath::Tan(FMath::DegreesToRadians(Lat1Deg)));
	const double U2 = FMath::Atan((1.0 - f) * FMath::Tan(FMath::DegreesToRadians(Lat2Deg)));
	const double SinU1 = FMath::Sin(U1), CosU1 = FMath::Cos(U1), SinU2 = FMath::Sin(U2), CosU2 = FMath::Cos(U2);
	double Lam = L, LamPrev = 0.0;
	double SinSig = 0, CosSig = 0, Sig = 0, Cos2Alpha = 0, Cos2SigM = 0, SinLam = 0, CosLam = 0;
	int32 Iter = 0;
	do
	{
		SinLam = FMath::Sin(Lam); CosLam = FMath::Cos(Lam);
		SinSig = FMath::Sqrt(FMath::Square(CosU2 * SinLam) + FMath::Square(CosU1 * SinU2 - SinU1 * CosU2 * CosLam));
		if (SinSig == 0.0) { if (Az1Deg) *Az1Deg = 0.0; return 0.0; }       // the same point
		CosSig = SinU1 * SinU2 + CosU1 * CosU2 * CosLam;
		Sig = FMath::Atan2(SinSig, CosSig);
		const double SinAlpha = CosU1 * CosU2 * SinLam / SinSig;
		Cos2Alpha = 1.0 - SinAlpha * SinAlpha;
		Cos2SigM = Cos2Alpha != 0.0 ? CosSig - 2.0 * SinU1 * SinU2 / Cos2Alpha : 0.0;   // on the equator
		const double C = f / 16.0 * Cos2Alpha * (4.0 + f * (4.0 - 3.0 * Cos2Alpha));
		LamPrev = Lam;
		Lam = L + (1.0 - C) * f * SinAlpha * (Sig + C * SinSig * (Cos2SigM + C * CosSig * (-1.0 + 2.0 * Cos2SigM * Cos2SigM)));
		if (!FMath::IsFinite(Lam)) return -1.0;
	} while (FMath::Abs(Lam - LamPrev) > 1e-12 && ++Iter < 200);
	if (Iter >= 200) return -1.0;
	const double U2s = Cos2Alpha * (a * a - b * b) / (b * b);
	const double BigA = 1.0 + U2s / 16384.0 * (4096.0 + U2s * (-768.0 + U2s * (320.0 - 175.0 * U2s)));
	const double BigB = U2s / 1024.0 * (256.0 + U2s * (-128.0 + U2s * (74.0 - 47.0 * U2s)));
	const double DSig = BigB * SinSig * (Cos2SigM + BigB / 4.0 * (CosSig * (-1.0 + 2.0 * Cos2SigM * Cos2SigM) - BigB / 6.0 * Cos2SigM * (-3.0 + 4.0 * SinSig * SinSig) * (-3.0 + 4.0 * Cos2SigM * Cos2SigM)));
	if (Az1Deg)
	{
		double Az = FMath::RadiansToDegrees(FMath::Atan2(CosU2 * SinLam, CosU1 * SinU2 - SinU1 * CosU2 * CosLam));
		if (Az < 0.0) Az += 360.0;
		*Az1Deg = Az;
	}
	return b * BigA * (Sig - DSig);
}
