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
		const double H = HalfExtentGameM();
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
		double Area = 0.0;
		for (size_t I = 0, J = N - 1; I < N; J = I++) Area += Ring[J].X * Ring[I].Y - Ring[I].X * Ring[J].Y;
		if (Area == 0.0) return Out;

		// the corners in counter-clockwise order, as a ring of links (a clipped ear is unlinked in constant time)
		std::vector<uint32_t> Order(N);
		for (size_t I = 0; I < N; ++I) Order[I] = static_cast<uint32_t>(Area > 0.0 ? I : N - 1 - I);
		std::vector<uint32_t> Prev(N), Next(N);
		std::vector<char> Alive(N, 1);
		for (size_t I = 0; I < N; ++I)
		{
			Prev[I] = static_cast<uint32_t>((I + N - 1) % N);
			Next[I] = static_cast<uint32_t>((I + 1) % N);
		}
		auto P = [&](uint32_t Link) -> const Vec2& { return Ring[Order[Link]]; };

		// a grid over the corners: an ear is tested against the corners of the cells it covers
		Bounds2 Box;
		for (size_t I = 0; I < N; ++I) Box.Add(Ring[I]);
		const int G = static_cast<int>(std::clamp(std::sqrt(static_cast<double>(N)), 1.0, 256.0));
		const double Cw = std::max(Box.Size().X, 1e-12) / G, Ch = std::max(Box.Size().Y, 1e-12) / G;
		auto Cell = [&](double V, double Min, double Size) { return std::clamp(static_cast<int>((V - Min) / Size), 0, G - 1); };
		std::vector<std::vector<uint32_t>> Cells(static_cast<size_t>(G) * static_cast<size_t>(G));
		for (size_t I = 0; I < N; ++I) Cells[static_cast<size_t>(Cell(P(static_cast<uint32_t>(I)).Y, Box.Min.Y, Ch)) * static_cast<size_t>(G) + static_cast<size_t>(Cell(P(static_cast<uint32_t>(I)).X, Box.Min.X, Cw))].push_back(static_cast<uint32_t>(I));

		auto NoCornerInside = [&](uint32_t A, uint32_t B, uint32_t C)
		{
			const Vec2 &Pa = P(A), &Pb = P(B), &Pc = P(C);
			const int X0 = Cell(std::min({ Pa.X, Pb.X, Pc.X }), Box.Min.X, Cw), X1 = Cell(std::max({ Pa.X, Pb.X, Pc.X }), Box.Min.X, Cw);
			const int Y0 = Cell(std::min({ Pa.Y, Pb.Y, Pc.Y }), Box.Min.Y, Ch), Y1 = Cell(std::max({ Pa.Y, Pb.Y, Pc.Y }), Box.Min.Y, Ch);
			for (int Cy = Y0; Cy <= Y1; ++Cy)
				for (int Cx = X0; Cx <= X1; ++Cx)
					for (const uint32_t Q : Cells[static_cast<size_t>(Cy) * static_cast<size_t>(G) + static_cast<size_t>(Cx)])
					{
						if (!Alive[Q] || Q == A || Q == B || Q == C) continue;
						const Vec2& Pq = P(Q);
						if (GeoSamePoint(Pq, Pa) || GeoSamePoint(Pq, Pb) || GeoSamePoint(Pq, Pc)) continue;   // a pinched ring touches itself: that does not block
						if (GeoInTriangle(Pa, Pb, Pc, Pq)) return false;
					}
			return true;
		};

		Out.reserve((N - 2) * 3);
		size_t Left = N, Misses = 0;
		uint32_t B = 0;
		while (Left > 3)
		{
			const uint32_t A = Prev[B], C = Next[B];
			const double Cr = GeoCross(P(A), P(B), P(C));
			if (Cr > 0.0 && NoCornerInside(A, B, C))
			{
				Out.push_back(Order[A]);
				Out.push_back(Order[B]);
				Out.push_back(Order[C]);
			}
			else if (Cr != 0.0)
			{
				B = C;   // not an ear (yet): look at the next corner
				if (++Misses > Left) return std::vector<uint32_t>();   // no ear left: the ring crosses itself
				continue;
			}
			// an ear is clipped, or a corner on a straight run (or a zero-width spike) goes without a triangle: no area is lost
			Alive[B] = 0;
			Next[A] = C;
			Prev[C] = A;
			--Left;
			Misses = 0;
			B = A;   // the corner before it may have become an ear
		}
		const uint32_t A = Prev[B], C = Next[B];
		if (GeoCross(P(A), P(B), P(C)) > 0.0)
		{
			Out.push_back(Order[A]);
			Out.push_back(Order[B]);
			Out.push_back(Order[C]);
		}
		return Out;
	}

	std::vector<Vec2> SimplifyRing(const std::vector<Vec2>& Ring, double Tolerance)
	{
		size_t N = Ring.size();
		while (N > 1 && GeoSamePoint(Ring[N - 1], Ring[0])) --N;
		if (Tolerance <= 0.0 || N < 8) return std::vector<Vec2>(Ring.begin(), Ring.begin() + static_cast<std::ptrdiff_t>(N));
		// the ring is cut at its first corner and at the corner farthest from it; each half is an open line for Douglas-Peucker
		size_t Far = 0;
		double FarDist = -1.0;
		for (size_t I = 1; I < N; ++I)
		{
			const double D = (Ring[I] - Ring[0]).Size();
			if (D > FarDist)
			{
				FarDist = D;
				Far = I;
			}
		}
		std::vector<char> Keep(N, 0);
		Keep[0] = Keep[Far] = 1;
		std::vector<std::pair<size_t, size_t>> Stack = { { 0, Far }, { Far, N } };   // a chain from I to J (N stands for corner 0 again)
		while (!Stack.empty())
		{
			const auto [I, J] = Stack.back();
			Stack.pop_back();
			if (J <= I + 1) continue;
			const Vec2& A = Ring[I];
			const Vec2& B = Ring[J % N];
			size_t Worst = 0;
			double WorstDist = -1.0;
			for (size_t K = I + 1; K < J; ++K)
			{
				const double D = GeoSegmentDistance(A, B, Ring[K]);
				if (D > WorstDist)
				{
					WorstDist = D;
					Worst = K;
				}
			}
			if (WorstDist > Tolerance)
			{
				Keep[Worst] = 1;
				Stack.push_back({ I, Worst });
				Stack.push_back({ Worst, J });
			}
		}
		std::vector<Vec2> Out;
		for (size_t I = 0; I < N; ++I)
			if (Keep[I]) Out.push_back(Ring[I]);
		if (Out.size() < 4) return std::vector<Vec2>(Ring.begin(), Ring.begin() + static_cast<std::ptrdiff_t>(N));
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
