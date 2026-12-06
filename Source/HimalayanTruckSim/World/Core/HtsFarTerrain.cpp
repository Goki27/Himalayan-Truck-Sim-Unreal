#include "World/Core/HtsFarTerrain.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace HtsFar
{
	namespace
	{
		constexpr int FarMaxN = 4096;
		constexpr size_t FarHeaderBytes = 4 + 4 + 3 * 8;

		bool FarValid(const Grid& G)
		{
			return G.N >= 2 && G.N <= FarMaxN && std::isfinite(G.QuadM) && G.QuadM > 0.0 && std::isfinite(G.X0) && std::isfinite(G.Y0)
				&& G.Z.size() == static_cast<size_t>(G.N) * static_cast<size_t>(G.N);
		}

		uint8_t FarMix(double A, double B, double T) { return static_cast<uint8_t>(std::lround(A + (B - A) * std::clamp(T, 0.0, 1.0))); }

		Colour FarBlend(const Colour& A, const Colour& B, double T)
		{
			Colour C; C.R = FarMix(A.R, B.R, T); C.G = FarMix(A.G, B.G, T); C.B = FarMix(A.B, B.B, T); C.A = 255;
			return C;
		}
	}

	Colour ColourFor(double H, double S)
	{
		Colour Plain; Plain.R = 110; Plain.G = 105; Plain.B = 80;
		if (!std::isfinite(H) || !std::isfinite(S)) return Plain;
		Colour Farm; Farm.R = 112; Farm.G = 118; Farm.B = 70;        // dry farmland and scrub of the foothills
		Colour Pine; Pine.R = 58; Pine.G = 84; Pine.B = 50;          // deodar, oak and pine forest
		Colour Alpine; Alpine.R = 120; Alpine.G = 112; Alpine.B = 84;      // meadow and scrub above the trees
		Colour Rock; Rock.R = 124; Rock.G = 114; Rock.B = 102;
		Colour Snow; Snow.R = 236; Snow.G = 238; Snow.B = 242;
		Colour C = Farm;
		if (H > 1400.0) C = FarBlend(Farm, Pine, (H - 1400.0) / 400.0);
		if (H > 2900.0) C = FarBlend(Pine, Alpine, (H - 2900.0) / 500.0);
		if (H > 4200.0) C = FarBlend(Alpine, Snow, (H - 4200.0) / 500.0);
		const double Steep = std::clamp((S - 0.6) / 0.4, 0.0, 1.0);     // bare rock on the steep ground, snow clings to it less
		return Steep > 0.0 ? FarBlend(C, Rock, Steep) : C;
	}

	Mesh BuildMesh(const Grid& G, const Options& O)
	{
		Mesh M;
		if (!FarValid(G)) return M;
		const int N = G.N;
		const bool bHole = O.bHole && std::isfinite(O.HoleMinX) && std::isfinite(O.HoleMaxX) && std::isfinite(O.HoleMinY) && std::isfinite(O.HoleMaxY);
		const double Sink = bHole && std::isfinite(O.SinkM) && O.SinkM > 0.0 && std::isfinite(O.SinkFadeM) && O.SinkFadeM > 0.0 ? O.SinkM : 0.0;
		M.Pos.resize(static_cast<size_t>(N) * N * 3);
		M.Col.resize(static_cast<size_t>(N) * N * 4);
		M.Nrm.resize(static_cast<size_t>(N) * N * 3);
		auto Zat = [&](int R, int C) { return static_cast<double>(G.Z[static_cast<size_t>(std::clamp(R, 0, N - 1)) * N + std::clamp(C, 0, N - 1)]); };
		for (int R = 0; R < N; ++R)
			for (int C = 0; C < N; ++C)
			{
				const size_t V = static_cast<size_t>(R) * N + C;
				const double X = G.X0 + C * G.QuadM, Y = G.Y0 + R * G.QuadM;
				double Z = Zat(R, C);
				if (Sink > 0.0)
				{
					const double Dx = std::max({ O.HoleMinX - X, 0.0, X - O.HoleMaxX }), Dy = std::max({ O.HoleMinY - Y, 0.0, Y - O.HoleMaxY });
					Z -= Sink * (1.0 - std::clamp(std::hypot(Dx, Dy) / O.SinkFadeM, 0.0, 1.0));
				}
				M.Pos[3 * V] = static_cast<float>(X); M.Pos[3 * V + 1] = static_cast<float>(Y); M.Pos[3 * V + 2] = static_cast<float>(Z);
				const double Gx = (Zat(R, C + 1) - Zat(R, C - 1)) / (2.0 * G.QuadM), Gy = (Zat(R + 1, C) - Zat(R - 1, C)) / (2.0 * G.QuadM);
				const Colour Col = ColourFor(Zat(R, C), std::hypot(Gx, Gy));
				const double Inv = 1.0 / std::sqrt(Gx * Gx + Gy * Gy + 1.0);
				M.Nrm[3 * V] = static_cast<float>(-Gx * Inv); M.Nrm[3 * V + 1] = static_cast<float>(-Gy * Inv); M.Nrm[3 * V + 2] = static_cast<float>(Inv);
				M.Col[4 * V] = Col.R; M.Col[4 * V + 1] = Col.G; M.Col[4 * V + 2] = Col.B; M.Col[4 * V + 3] = Col.A;
			}
		M.Idx.reserve(static_cast<size_t>(N - 1) * (N - 1) * 6);
		for (int R = 0; R + 1 < N; ++R)
			for (int C = 0; C + 1 < N; ++C)
			{
				if (bHole && O.bCutHole)
				{
					const double Mx = G.X0 + (C + 0.5) * G.QuadM, My = G.Y0 + (R + 0.5) * G.QuadM;
					if (Mx > O.HoleMinX && Mx < O.HoleMaxX && My > O.HoleMinY && My < O.HoleMaxY) continue;
				}
				const uint32_t A = static_cast<uint32_t>(R * N + C), B = A + 1, Cc = A + static_cast<uint32_t>(N), D = Cc + 1;
				M.Idx.insert(M.Idx.end(), { A, B, Cc, B, D, Cc });
			}
		return M;
	}

	std::vector<uint8_t> Serialise(const Grid& G)
	{
		std::vector<uint8_t> B;
		if (!FarValid(G)) return B;
		B.resize(FarHeaderBytes + G.Z.size() * 2);
		std::memcpy(B.data(), "HFT1", 4);
		const int32_t N = G.N;
		std::memcpy(B.data() + 4, &N, 4);
		std::memcpy(B.data() + 8, &G.QuadM, 8);
		std::memcpy(B.data() + 16, &G.X0, 8);
		std::memcpy(B.data() + 24, &G.Y0, 8);
		std::memcpy(B.data() + FarHeaderBytes, G.Z.data(), G.Z.size() * 2);
		return B;
	}

	bool Parse(const std::vector<uint8_t>& B, Grid& Out)
	{
		Out = Grid();
		if (B.size() < FarHeaderBytes || std::memcmp(B.data(), "HFT1", 4) != 0) return false;
		int32_t N = 0;
		std::memcpy(&N, B.data() + 4, 4);
		if (N < 2 || N > FarMaxN || B.size() != FarHeaderBytes + static_cast<size_t>(N) * N * 2) return false;
		Grid G;
		G.N = N;
		std::memcpy(&G.QuadM, B.data() + 8, 8);
		std::memcpy(&G.X0, B.data() + 16, 8);
		std::memcpy(&G.Y0, B.data() + 24, 8);
		G.Z.resize(static_cast<size_t>(N) * N);
		std::memcpy(G.Z.data(), B.data() + FarHeaderBytes, G.Z.size() * 2);
		if (!FarValid(G)) return false;
		Out = std::move(G);
		return true;
	}
}
