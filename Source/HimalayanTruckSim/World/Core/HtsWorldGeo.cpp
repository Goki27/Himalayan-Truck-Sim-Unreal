#include "World/Core/HtsWorldGeo.h"

#include <algorithm>

namespace HtsWorld
{
	namespace
	{
		double GeoCross(const Vec2& A, const Vec2& B, const Vec2& C)
		{
			return (B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X);
		}

		bool GeoSamePoint(const Vec2& A, const Vec2& B)
		{
			return A.X == B.X && A.Y == B.Y;
		}

		/** P inside or on the edge of the counter-clockwise triangle A B C. */
		bool GeoInTriangle(const Vec2& A, const Vec2& B, const Vec2& C, const Vec2& P)
		{
			return GeoCross(A, B, P) >= 0.0 && GeoCross(B, C, P) >= 0.0 && GeoCross(C, A, P) >= 0.0;
		}

		double GeoSegmentDistance(const Vec2& A, const Vec2& B, const Vec2& P)
		{
			const Vec2 D = B - A;
			const double L2 = D.X * D.X + D.Y * D.Y;
			double T = L2 > 0.0 ? ((P.X - A.X) * D.X + (P.Y - A.Y) * D.Y) / L2 : 0.0;
			T = std::clamp(T, 0.0, 1.0);
			return (A + D * T - P).Size();
		}
	}

	double DistanceKm(const LatLon& A, const LatLon& B)
	{
		const double P1 = ToRad(A.Lat), P2 = ToRad(B.Lat);
		const double Dp = P2 - P1, Dl = ToRad(B.Lon - A.Lon);
		const double S = std::sin(Dp / 2) * std::sin(Dp / 2) + std::cos(P1) * std::cos(P2) * std::sin(Dl / 2) * std::sin(Dl / 2);
		return 2.0 * EarthRadiusM * std::asin(std::min(1.0, std::sqrt(S))) / 1000.0;
	}

	void Lcc::Set(double Lat0, double Lon0, double Lat1, double Lat2)
	{
		const double P0 = ToRad(Lat0), P1 = ToRad(Lat1), P2 = ToRad(Lat2);
		Lon0Deg = Lon0;
		Lon0Rad = ToRad(Lon0);
		if (std::fabs(P1 - P2) < 1e-10) N = std::sin(P1);
		else N = std::log(std::cos(P1) / std::cos(P2)) / std::log(std::tan(Pi / 4 + P2 / 2) / std::tan(Pi / 4 + P1 / 2));
		F = std::cos(P1) * std::pow(std::tan(Pi / 4 + P1 / 2), N) / N;
		Rho0 = EarthRadiusM * F / std::pow(std::tan(Pi / 4 + P0 / 2), N);
	}

	Vec2 Lcc::Forward(const LatLon& P) const
	{
		const double Rho = EarthRadiusM * F / std::pow(std::tan(Pi / 4 + ToRad(P.Lat) / 2), N);
		const double Theta = N * (ToRad(P.Lon) - Lon0Rad);
		return Vec2(Rho * std::sin(Theta), Rho0 - Rho * std::cos(Theta));
	}

	LatLon Lcc::Inverse(const Vec2& M) const
	{
		const double Sign = N >= 0.0 ? 1.0 : -1.0;
		const double Dy = Rho0 - M.Y;
		const double Rho = Sign * std::sqrt(M.X * M.X + Dy * Dy);
		const double Theta = std::atan2(Sign * M.X, Sign * Dy);
		const double Phi = 2.0 * std::atan(std::pow(EarthRadiusM * F / Rho, 1.0 / N)) - Pi / 2;
		return LatLon{ ToDeg(Phi), Lon0Deg + ToDeg(Theta / N) };
	}

	std::array<LatLon, 4> RegionFrame::Corners() const
	{
		const double H = HalfExtentGameM;
		return { ToLatLon(-H, -H), ToLatLon(H, -H), ToLatLon(H, H), ToLatLon(-H, H) };
	}

	double BearingOfYaw(double YawDeg)
	{
		const double Y = ToRad(YawDeg);
		double B = ToDeg(std::atan2(std::cos(Y), -std::sin(Y)));
		if (B < 0.0) B += 360.0;
		if (B >= 360.0) B -= 360.0;   // a tiny negative angle plus 360 rounds to 360
		return B;
	}

	double SignedArea(const std::vector<Vec2>& Ring)
	{
		double A = 0.0;
		for (size_t I = 0, J = Ring.size() ? Ring.size() - 1 : 0; I < Ring.size(); J = I++) A += Ring[J].X * Ring[I].Y - Ring[I].X * Ring[J].Y;
		return 0.5 * A;
	}

	bool PointInRing(const std::vector<Vec2>& Ring, const Vec2& P)
	{
		bool bInside = false;
		for (size_t I = 0, J = Ring.size() ? Ring.size() - 1 : 0; I < Ring.size(); J = I++)
		{
			const Vec2& A = Ring[I];
			const Vec2& B = Ring[J];
			if ((A.Y > P.Y) != (B.Y > P.Y) && P.X < (B.X - A.X) * (P.Y - A.Y) / (B.Y - A.Y) + A.X) bInside = !bInside;
		}
		return bInside;
	}

	double DistanceToRing(const std::vector<Vec2>& Ring, const Vec2& P)
	{
		double Best = 1e300;
		for (size_t I = 0, J = Ring.size() ? Ring.size() - 1 : 0; I < Ring.size(); J = I++) Best = std::min(Best, GeoSegmentDistance(Ring[J], Ring[I], P));
		return Best;
	}

	std::vector<uint32_t> Triangulate(const std::vector<Vec2>& Ring)
	{
		std::vector<uint32_t> Out;
		size_t N = Ring.size();
		while (N > 1 && GeoSamePoint(Ring[N - 1], Ring[0])) --N;
		if (N < 3) return Out;

		std::vector<uint32_t> V(N);
		for (size_t I = 0; I < N; ++I) V[I] = static_cast<uint32_t>(I);
		double Area = 0.0;
		for (size_t I = 0, J = N - 1; I < N; J = I++) Area += Ring[J].X * Ring[I].Y - Ring[I].X * Ring[J].Y;
		if (Area == 0.0) return Out;
		if (Area < 0.0) std::reverse(V.begin(), V.end());   // clip counter-clockwise

		Out.reserve((N - 2) * 3);
		size_t I = 0, Misses = 0;
		while (V.size() > 3)
		{
			const size_t M = V.size();
			if (I >= M) I = 0;
			const uint32_t A = V[(I + M - 1) % M], B = V[I], C = V[(I + 1) % M];
			const double Cr = GeoCross(Ring[A], Ring[B], Ring[C]);
			bool bEar = false;
			if (Cr > 0.0)
			{
				bEar = true;
				for (size_t K = 0; K < M && bEar; ++K)
				{
					const uint32_t Q = V[K];
					if (Q == A || Q == B || Q == C) continue;
					const Vec2& Pq = Ring[Q];
					if (GeoSamePoint(Pq, Ring[A]) || GeoSamePoint(Pq, Ring[B]) || GeoSamePoint(Pq, Ring[C])) continue;   // a pinched ring touches itself: that does not block
					if (GeoInTriangle(Ring[A], Ring[B], Ring[C], Pq)) bEar = false;
				}
			}
			if (bEar)
			{
				Out.push_back(A);
				Out.push_back(B);
				Out.push_back(C);
				V.erase(V.begin() + static_cast<std::ptrdiff_t>(I));
				Misses = 0;
			}
			else if (Cr == 0.0)
			{
				V.erase(V.begin() + static_cast<std::ptrdiff_t>(I));   // a straight run or a zero-width spike: the corner goes, no area is lost
				Misses = 0;
			}
			else
			{
				++I;
				if (++Misses > M) return std::vector<uint32_t>();   // no ear left: the ring crosses itself
			}
		}
		if (GeoCross(Ring[V[0]], Ring[V[1]], Ring[V[2]]) > 0.0)
		{
			Out.push_back(V[0]);
			Out.push_back(V[1]);
			Out.push_back(V[2]);
		}
		return Out;
	}

	MapView MapView::Blend(const MapView& A, const MapView& B, double T)
	{
		MapView R;
		const double Ra = A.PixelsPerMetre, Rb = B.PixelsPerMetre;
		R.PixelsPerMetre = Ra * std::pow(Rb / Ra, T);
		// the centre moves so that the point the zoom heads for slides along a straight line on the screen (steady zoom, no swinging)
		double U = T;
		if (std::fabs(Rb - Ra) > 1e-12 * Ra) U = (1.0 / Ra - 1.0 / R.PixelsPerMetre) / (1.0 / Ra - 1.0 / Rb);
		R.Centre = A.Centre + (B.Centre - A.Centre) * U;
		R.ScreenCentre = A.ScreenCentre + (B.ScreenCentre - A.ScreenCentre) * T;
		return R;
	}
}
