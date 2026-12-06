#include "UI/Core/HtsUiAtlas.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <queue>

namespace HtsUi::Atlas
{
	namespace
	{
		constexpr double AtlasPi = 3.14159265358979323846;
		constexpr int MaxSide = 8192;   // a relief picture is never bigger than this (a file that says more is damaged)

		double Clamp01(double V) { return V < 0.0 ? 0.0 : (V > 1.0 ? 1.0 : V); }

		float AtlasHeight(const Grid& G, int X, int Y, float Fallback)
		{
			X = std::clamp(X, 0, G.W - 1);
			Y = std::clamp(Y, 0, G.H - 1);
			const float V = G.Z[static_cast<size_t>(Y) * static_cast<size_t>(G.W) + static_cast<size_t>(X)];
			return std::isfinite(V) ? V : Fallback;
		}

		uint8_t AtlasByte(double V) { return static_cast<uint8_t>(std::lround(std::clamp(V, 0.0, 255.0))); }

		template <typename T>
		void AtlasPut(std::string& Out, T V)
		{
			char Buf[sizeof(T)];
			std::memcpy(Buf, &V, sizeof(T));
			Out.append(Buf, sizeof(T));
		}

		template <typename T>
		bool AtlasGet(std::string_view In, size_t& At, T& V)
		{
			if (At + sizeof(T) > In.size()) return false;
			std::memcpy(&V, In.data() + At, sizeof(T));
			At += sizeof(T);
			return true;
		}

		double AtlasSegmentDistance(const Pt& P, const Pt& A, const Pt& B)
		{
			const double Dx = B.X - A.X, Dy = B.Y - A.Y;
			const double L2 = Dx * Dx + Dy * Dy;
			double T = L2 > 0.0 ? ((P.X - A.X) * Dx + (P.Y - A.Y) * Dy) / L2 : 0.0;
			T = Clamp01(T);
			return std::hypot(P.X - (A.X + T * Dx), P.Y - (A.Y + T * Dy));
		}

		void AtlasDouglasPeucker(const std::vector<Pt>& L, size_t A, size_t B, double Tol, std::vector<char>& Keep)
		{
			if (B <= A + 1) return;
			double Worst = -1.0;
			size_t At = A;
			for (size_t I = A + 1; I < B; ++I)
			{
				const double D = AtlasSegmentDistance(L[I], L[A], L[B]);
				if (D > Worst) { Worst = D; At = I; }
			}
			if (Worst > Tol)
			{
				Keep[At] = 1;
				AtlasDouglasPeucker(L, A, At, Tol, Keep);
				AtlasDouglasPeucker(L, At, B, Tol, Keep);
			}
		}
	}

	std::vector<uint8_t> Hillshade(const Grid& G, double AzimuthDeg, double AltitudeDeg, double ZFactor)
	{
		if (!G.IsValid()) return {};
		const double Az = AzimuthDeg * AtlasPi / 180.0, Alt = AltitudeDeg * AtlasPi / 180.0;
		const double Lx = std::sin(Az) * std::cos(Alt), Ly = std::cos(Az) * std::cos(Alt), Lz = std::sin(Alt);   // x east, y north
		std::vector<uint8_t> Out(G.Z.size());
		for (int Y = 0; Y < G.H; ++Y)
			for (int X = 0; X < G.W; ++X)
			{
				const float C = AtlasHeight(G, X, Y, 0.f);
				const auto H = [&](int Dx, int Dy) { return static_cast<double>(AtlasHeight(G, X + Dx, Y + Dy, C)); };
				// Horn's gradient over the eight neighbours; rows run south, so the northward slope is the negative of the row slope
				const double DzDx = ((H(1, -1) + 2.0 * H(1, 0) + H(1, 1)) - (H(-1, -1) + 2.0 * H(-1, 0) + H(-1, 1))) / (8.0 * G.CellM) * ZFactor;
				const double DzDrow = ((H(-1, 1) + 2.0 * H(0, 1) + H(1, 1)) - (H(-1, -1) + 2.0 * H(0, -1) + H(1, -1))) / (8.0 * G.CellM) * ZFactor;
				const double Nx = -DzDx, Ny = DzDrow, Nz = 1.0;   // the normal: its north component is minus the northward slope, which is minus the row slope
				const double Len = std::sqrt(Nx * Nx + Ny * Ny + Nz * Nz);
				const double Light = (Nx * Lx + Ny * Ly + Nz * Lz) / Len;
				Out[static_cast<size_t>(Y) * static_cast<size_t>(G.W) + static_cast<size_t>(X)] = AtlasByte(255.0 * Clamp01(Light));
			}
		return Out;
	}

	std::vector<float> FlowAccumulation(const Grid& G)
	{
		if (!G.IsValid()) return {};
		const size_t N = G.Z.size();
		const int W = G.W, H = G.H;
		const auto Z = [&](size_t I) { const float V = G.Z[I]; return std::isfinite(V) ? V : 0.f; };
		std::vector<int32_t> Receiver(N, -1);
		std::vector<char> Seen(N, 0);
		std::vector<uint32_t> Order;
		Order.reserve(N);
		struct Item
		{
			float Level;
			uint32_t Seq;
			uint32_t Cell;
			bool operator<(const Item& O) const { return Level != O.Level ? Level > O.Level : Seq > O.Seq; }
		};
		std::priority_queue<Item> Queue;
		uint32_t Seq = 0;
		const auto Push = [&](size_t Cell, float Level) { Queue.push(Item{ Level, Seq++, static_cast<uint32_t>(Cell) }); };
		for (int Y = 0; Y < H; ++Y)
			for (int X = 0; X < W; ++X)
				if (X == 0 || Y == 0 || X == W - 1 || Y == H - 1)
				{
					const size_t I = static_cast<size_t>(Y) * static_cast<size_t>(W) + static_cast<size_t>(X);
					Seen[I] = 1;
					Push(I, Z(I));
				}
		while (!Queue.empty())
		{
			const Item It = Queue.top();
			Queue.pop();
			Order.push_back(It.Cell);
			const int X = static_cast<int>(It.Cell % static_cast<uint32_t>(W)), Y = static_cast<int>(It.Cell / static_cast<uint32_t>(W));
			for (int Dy = -1; Dy <= 1; ++Dy)
				for (int Dx = -1; Dx <= 1; ++Dx)
				{
					if (!Dx && !Dy) continue;
					const int Nx = X + Dx, Ny = Y + Dy;
					if (Nx < 0 || Ny < 0 || Nx >= W || Ny >= H) continue;
					const size_t J = static_cast<size_t>(Ny) * static_cast<size_t>(W) + static_cast<size_t>(Nx);
					if (Seen[J]) continue;
					Seen[J] = 1;
					Receiver[J] = static_cast<int32_t>(It.Cell);   // the water of J leaves towards the cell it was reached from
					Push(J, std::max(Z(J), It.Level));            // a hollow is raised to the level of its spill
				}
		}
		std::vector<float> Acc(N, 1.f);
		for (size_t K = Order.size(); K-- > 0;)
		{
			const uint32_t C = Order[K];
			if (Receiver[C] >= 0) Acc[static_cast<size_t>(Receiver[C])] += Acc[C];
		}
		return Acc;
	}

	uint8_t RiverByte(float Cells, float MinCells)
	{
		if (!(MinCells > 0.f) || !(Cells >= MinCells)) return 0;
		const double T = std::log(static_cast<double>(Cells) / static_cast<double>(MinCells)) / std::log(2000.0);
		return AtlasByte(90.0 + 165.0 * Clamp01(T));   // a small stream is already visible, a big river is full
	}

	uint8_t ElevationByte(float Z, float ZMin, float ZMax)
	{
		if (!(ZMax > ZMin) || !std::isfinite(Z)) return 0;
		return AtlasByte(255.0 * Clamp01((static_cast<double>(Z) - ZMin) / (static_cast<double>(ZMax) - ZMin)));
	}

	Rgb Hypso(float T01)
	{
		struct Stop { double T, R, G, B; };
		static const Stop Stops[] = {
			{ 0.00, 0.17, 0.28, 0.17 },   // the valleys: deep forest green (painted-board palette, a design value)
			{ 0.25, 0.25, 0.36, 0.20 },   // the lower slopes: pine
			{ 0.50, 0.38, 0.41, 0.26 },   // the terraces and meadows: olive
			{ 0.72, 0.47, 0.44, 0.38 },   // bare rock: warm grey
			{ 0.88, 0.64, 0.65, 0.68 },   // the high crags: cool grey
			{ 1.00, 0.94, 0.96, 0.99 },   // snow
		};
		const double T = Clamp01(T01);
		for (size_t I = 1; I < sizeof(Stops) / sizeof(Stops[0]); ++I)
		{
			if (T > Stops[I].T) continue;
			const double K = (T - Stops[I - 1].T) / (Stops[I].T - Stops[I - 1].T);
			const auto L = [&](double A, double B) { return AtlasByte(255.0 * (A + (B - A) * K)); };
			return Rgb{ L(Stops[I - 1].R, Stops[I].R), L(Stops[I - 1].G, Stops[I].G), L(Stops[I - 1].B, Stops[I].B) };
		}
		return Rgb{ AtlasByte(255.0 * Stops[5].R), AtlasByte(255.0 * Stops[5].G), AtlasByte(255.0 * Stops[5].B) };
	}

	Rgb Texel(uint8_t Shade, uint8_t Elev, uint8_t River)
	{
		const Rgb Base = Hypso(static_cast<float>(Elev) / 255.f);
		const double Light = std::clamp(static_cast<double>(Shade) / 170.0, 0.25, 1.45);
		double R = Base.R * Light, G = Base.G * Light, B = Base.B * Light;
		const double Wet = 0.92 * static_cast<double>(River) / 255.0;
		R += (82.0 - R) * Wet;
		G += (146.0 - G) * Wet;
		B += (205.0 - B) * Wet;
		return Rgb{ AtlasByte(R), AtlasByte(G), AtlasByte(B) };
	}

	double OpenZoom(double Seconds, double Duration)
	{
		if (!(Duration > 0.0)) return 1.0;
		const double T = Clamp01(Seconds / Duration);
		return T * T * T * (T * (T * 6.0 - 15.0) + 10.0);   // smootherstep: gentle at both ends
	}

	double Pulse(double Seconds, double Period)
	{
		if (!(Period > 0.0)) return 0.0;
		return 0.5 - 0.5 * std::cos(2.0 * AtlasPi * Seconds / Period);
	}

	std::vector<std::pair<double, double>> Ornaments(int Count, double Radius, double PhaseRad)
	{
		std::vector<std::pair<double, double>> Out;
		for (int I = 0; I < Count; ++I)
		{
			const double A = PhaseRad + 2.0 * AtlasPi * I / Count;
			Out.emplace_back(Radius * std::cos(A), Radius * std::sin(A));
		}
		return Out;
	}

	std::vector<Pt> Simplify(const std::vector<Pt>& Line, double Tolerance)
	{
		if (Line.size() < 3) return Line;
		std::vector<char> Keep(Line.size(), 0);
		Keep.front() = Keep.back() = 1;
		AtlasDouglasPeucker(Line, 0, Line.size() - 1, Tolerance, Keep);
		std::vector<Pt> Out;
		for (size_t I = 0; I < Line.size(); ++I) if (Keep[I]) Out.push_back(Line[I]);
		return Out;
	}

	double MaxDistanceToPolyline(const std::vector<Pt>& Original, const std::vector<Pt>& Line)
	{
		if (Line.empty()) return 0.0;
		double Worst = 0.0;
		for (const Pt& P : Original)
		{
			double Best = 1e300;
			if (Line.size() == 1) Best = std::hypot(P.X - Line[0].X, P.Y - Line[0].Y);
			for (size_t I = 1; I < Line.size(); ++I) Best = std::min(Best, AtlasSegmentDistance(P, Line[I - 1], Line[I]));
			Worst = std::max(Worst, Best);
		}
		return Worst;
	}

	std::string ReliefToBytes(const ReliefData& R)
	{
		std::string Out;
		if (!R.IsValid()) return Out;
		Out.append("HTSATLAS", 8);
		AtlasPut<int32_t>(Out, R.W);
		AtlasPut<int32_t>(Out, R.H);
		AtlasPut<double>(Out, R.LatS); AtlasPut<double>(Out, R.LatN); AtlasPut<double>(Out, R.LonW); AtlasPut<double>(Out, R.LonE);
		Out.append(reinterpret_cast<const char*>(R.Shade.data()), R.Shade.size());
		Out.append(reinterpret_cast<const char*>(R.Elev.data()), R.Elev.size());
		Out.append(reinterpret_cast<const char*>(R.River.data()), R.River.size());
		return Out;
	}

	bool ReliefFromBytes(std::string_view Bytes, ReliefData& Out, std::string& Error)
	{
		Error.clear();
		if (Bytes.size() < 8 || std::memcmp(Bytes.data(), "HTSATLAS", 8) != 0) { Error = "not an atlas relief file"; return false; }
		size_t At = 8;
		int32_t W = 0, H = 0;
		ReliefData R;
		if (!AtlasGet(Bytes, At, W) || !AtlasGet(Bytes, At, H) || !AtlasGet(Bytes, At, R.LatS) || !AtlasGet(Bytes, At, R.LatN) || !AtlasGet(Bytes, At, R.LonW) || !AtlasGet(Bytes, At, R.LonE)) { Error = "the header is cut short"; return false; }
		if (W <= 0 || H <= 0 || W > MaxSide || H > MaxSide) { Error = "the size of the picture is not usable"; return false; }
		const size_t N = static_cast<size_t>(W) * static_cast<size_t>(H);
		if (Bytes.size() - At != 3 * N) { Error = "the picture data has the wrong length"; return false; }
		R.W = W; R.H = H;
		const auto* P = reinterpret_cast<const uint8_t*>(Bytes.data() + At);
		R.Shade.assign(P, P + N);
		R.Elev.assign(P + N, P + 2 * N);
		R.River.assign(P + 2 * N, P + 3 * N);
		Out = std::move(R);
		return true;
	}

	std::vector<uint8_t> ReliefToBgra(const ReliefData& R)
	{
		if (!R.IsValid()) return {};
		const size_t N = static_cast<size_t>(R.W) * static_cast<size_t>(R.H);
		std::vector<uint8_t> Out(N * 4);
		for (size_t I = 0; I < N; ++I)
		{
			const Rgb C = Texel(R.Shade[I], R.Elev[I], R.River[I]);
			Out[4 * I] = C.B; Out[4 * I + 1] = C.G; Out[4 * I + 2] = C.R; Out[4 * I + 3] = 255;
		}
		return Out;
	}

	double ElevationAt(const ReliefData& R, double Lat, double Lon, double ZMax)
	{
		if (!R.IsValid() || !std::isfinite(Lat) || !std::isfinite(Lon) || !(ZMax > 0.0) || !std::isfinite(ZMax)) return -1.0;
		if (!(R.LatN > R.LatS) || !(R.LonE > R.LonW)) return -1.0;
		if (Lat > R.LatN || Lat < R.LatS || Lon < R.LonW || Lon > R.LonE) return -1.0;
		const double X = (Lon - R.LonW) / (R.LonE - R.LonW) * (R.W - 1);
		const double Y = (R.LatN - Lat) / (R.LatN - R.LatS) * (R.H - 1);
		const int X0 = std::min(static_cast<int>(X), R.W - 2 < 0 ? 0 : R.W - 2), Y0 = std::min(static_cast<int>(Y), R.H - 2 < 0 ? 0 : R.H - 2);
		const int X1 = std::min(X0 + 1, R.W - 1), Y1 = std::min(Y0 + 1, R.H - 1);
		const double Fx = X - X0, Fy = Y - Y0;
		const auto At = [&](int Cx, int Cy) { return static_cast<double>(R.Elev[static_cast<size_t>(Cy) * R.W + Cx]); };
		const double B = (At(X0, Y0) * (1.0 - Fx) + At(X1, Y0) * Fx) * (1.0 - Fy) + (At(X0, Y1) * (1.0 - Fx) + At(X1, Y1) * Fx) * Fy;
		return B * ZMax / 255.0;
	}

	double FitZMax(const std::vector<std::pair<double, double>>& ByteAndAltitude)
	{
		std::vector<double> Estimates;
		for (const auto& P : ByteAndAltitude)
			if (P.first >= 8.0 && P.second > 0.0 && std::isfinite(P.second)) Estimates.push_back(P.second * 255.0 / P.first);
		if (Estimates.size() < 2) return -1.0;
		std::sort(Estimates.begin(), Estimates.end());
		const size_t N = Estimates.size();
		return N % 2 ? Estimates[N / 2] : 0.5 * (Estimates[N / 2 - 1] + Estimates[N / 2]);
	}
}
