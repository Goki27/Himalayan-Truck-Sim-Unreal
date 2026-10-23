#include "HtsTest.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "TestSupport.h"
#include "World/Core/HtsWorldMapModel.h"

using namespace HtsWorld;
using namespace HtsWorldTest;

namespace
{
	/** A tiny software canvas: what the model gives (land, squares, pins) as a picture, to look at the map without the editor. No text. */
	struct Canvas
	{
		int W = 0, H = 0;
		std::vector<uint8_t> Rgb;

		Canvas(int InW, int InH) : W(InW), H(InH), Rgb(static_cast<size_t>(InW) * static_cast<size_t>(InH) * 3, 0) {}

		void Blend(int X, int Y, const double C[3], double A)
		{
			if (X < 0 || Y < 0 || X >= W || Y >= H) return;
			uint8_t* P = &Rgb[(static_cast<size_t>(Y) * static_cast<size_t>(W) + static_cast<size_t>(X)) * 3];
			for (int K = 0; K < 3; ++K) P[K] = static_cast<uint8_t>(std::clamp(P[K] * (1.0 - A) + C[K] * 255.0 * A, 0.0, 255.0));
		}

		void Rect(double X0, double Y0, double X1, double Y1, const double C[3], double A)
		{
			for (int Y = static_cast<int>(std::floor(Y0)); Y < static_cast<int>(std::ceil(Y1)); ++Y)
				for (int X = static_cast<int>(std::floor(X0)); X < static_cast<int>(std::ceil(X1)); ++X) Blend(X, Y, C, A);
		}

		void Triangle(const Vec2& A, const Vec2& B, const Vec2& Cc, const double C[3], double Alpha)
		{
			const int X0 = std::max(0, static_cast<int>(std::floor(std::min({ A.X, B.X, Cc.X })))), X1 = std::min(W - 1, static_cast<int>(std::ceil(std::max({ A.X, B.X, Cc.X }))));
			const int Y0 = std::max(0, static_cast<int>(std::floor(std::min({ A.Y, B.Y, Cc.Y })))), Y1 = std::min(H - 1, static_cast<int>(std::ceil(std::max({ A.Y, B.Y, Cc.Y }))));
			const double Area = (B.X - A.X) * (Cc.Y - A.Y) - (B.Y - A.Y) * (Cc.X - A.X);
			if (std::fabs(Area) < 1e-12) return;
			for (int Y = Y0; Y <= Y1; ++Y)
				for (int X = X0; X <= X1; ++X)
				{
					const double Px = X + 0.5, Py = Y + 0.5;
					const double W0 = ((B.X - Px) * (Cc.Y - Py) - (B.Y - Py) * (Cc.X - Px)) / Area;
					const double W1 = ((Cc.X - Px) * (A.Y - Py) - (Cc.Y - Py) * (A.X - Px)) / Area;
					const double W2 = 1.0 - W0 - W1;
					if (W0 >= -1e-9 && W1 >= -1e-9 && W2 >= -1e-9) Blend(X, Y, C, Alpha);
				}
		}

		void Line(const Vec2& A, const Vec2& B, const double C[3], double Alpha, double Width = 1.0)
		{
			const double L = (B - A).Size();
			const int Steps = std::max(1, static_cast<int>(L * 2.0));
			for (int I = 0; I <= Steps; ++I)
			{
				const double T = static_cast<double>(I) / Steps;
				const double X = A.X + (B.X - A.X) * T, Y = A.Y + (B.Y - A.Y) * T;
				for (int Dy = -static_cast<int>(Width); Dy <= static_cast<int>(Width); ++Dy)
					for (int Dx = -static_cast<int>(Width); Dx <= static_cast<int>(Width); ++Dx)
						if (Dx * Dx + Dy * Dy <= Width * Width) Blend(static_cast<int>(std::floor(X)) + Dx, static_cast<int>(std::floor(Y)) + Dy, C, Alpha);
			}
		}

		void Disc(const Vec2& Centre, double R, const double C[3], double Alpha)
		{
			for (int Y = static_cast<int>(Centre.Y - R) - 1; Y <= static_cast<int>(Centre.Y + R) + 1; ++Y)
				for (int X = static_cast<int>(Centre.X - R) - 1; X <= static_cast<int>(Centre.X + R) + 1; ++X)
					if ((X + 0.5 - Centre.X) * (X + 0.5 - Centre.X) + (Y + 0.5 - Centre.Y) * (Y + 0.5 - Centre.Y) <= R * R) Blend(X, Y, C, Alpha);
		}

		static uint32_t Crc(const std::vector<uint8_t>& D, uint32_t Seed = 0)
		{
			static uint32_t Table[256];
			static bool bInit = false;
			if (!bInit)
			{
				for (uint32_t N = 0; N < 256; ++N)
				{
					uint32_t V = N;
					for (int K = 0; K < 8; ++K) V = (V & 1) ? 0xEDB88320u ^ (V >> 1) : V >> 1;
					Table[N] = V;
				}
				bInit = true;
			}
			uint32_t V = Seed ^ 0xFFFFFFFFu;
			for (const uint8_t B : D) V = Table[(V ^ B) & 0xFF] ^ (V >> 8);
			return V ^ 0xFFFFFFFFu;
		}

		/** A PNG with stored (uncompressed) deflate blocks: big but simple, no library. */
		bool Save(const std::string& Path) const
		{
			std::vector<uint8_t> Raw;
			for (int Y = 0; Y < H; ++Y)
			{
				Raw.push_back(0);
				Raw.insert(Raw.end(), Rgb.begin() + static_cast<std::ptrdiff_t>(Y) * W * 3, Rgb.begin() + static_cast<std::ptrdiff_t>(Y + 1) * W * 3);
			}
			std::vector<uint8_t> Z = { 0x78, 0x01 };
			uint32_t A = 1, B = 0;
			for (const uint8_t V : Raw)
			{
				A = (A + V) % 65521;
				B = (B + A) % 65521;
			}
			for (size_t Pos = 0; Pos < Raw.size(); Pos += 65535)
			{
				const size_t N = std::min<size_t>(65535, Raw.size() - Pos);
				Z.push_back(Pos + N >= Raw.size() ? 1 : 0);
				Z.push_back(static_cast<uint8_t>(N & 0xFF));
				Z.push_back(static_cast<uint8_t>(N >> 8));
				Z.push_back(static_cast<uint8_t>(~N & 0xFF));
				Z.push_back(static_cast<uint8_t>((~N >> 8) & 0xFF));
				Z.insert(Z.end(), Raw.begin() + static_cast<std::ptrdiff_t>(Pos), Raw.begin() + static_cast<std::ptrdiff_t>(Pos + N));
			}
			for (const uint32_t V : { (B << 16) | A }) for (int K = 3; K >= 0; --K) Z.push_back(static_cast<uint8_t>(V >> (8 * K)));
			std::FILE* F = std::fopen(Path.c_str(), "wb");
			if (!F) return false;
			const uint8_t Sig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
			std::fwrite(Sig, 1, 8, F);
			auto Chunk = [F](const char* Tag, const std::vector<uint8_t>& Data)
			{
				std::vector<uint8_t> Body(Tag, Tag + 4);
				Body.insert(Body.end(), Data.begin(), Data.end());
				const uint32_t Len = static_cast<uint32_t>(Data.size()), C = Crc(Body);
				const uint8_t L4[4] = { static_cast<uint8_t>(Len >> 24), static_cast<uint8_t>(Len >> 16), static_cast<uint8_t>(Len >> 8), static_cast<uint8_t>(Len) };
				const uint8_t C4[4] = { static_cast<uint8_t>(C >> 24), static_cast<uint8_t>(C >> 16), static_cast<uint8_t>(C >> 8), static_cast<uint8_t>(C) };
				std::fwrite(L4, 1, 4, F);
				std::fwrite(Body.data(), 1, Body.size(), F);
				std::fwrite(C4, 1, 4, F);
			};
			const uint32_t Wd = static_cast<uint32_t>(W), Ht = static_cast<uint32_t>(H);
			Chunk("IHDR", { static_cast<uint8_t>(Wd >> 24), static_cast<uint8_t>(Wd >> 16), static_cast<uint8_t>(Wd >> 8), static_cast<uint8_t>(Wd), static_cast<uint8_t>(Ht >> 24), static_cast<uint8_t>(Ht >> 16), static_cast<uint8_t>(Ht >> 8), static_cast<uint8_t>(Ht), 8, 2, 0, 0, 0 });
			Chunk("IDAT", Z);
			Chunk("IEND", {});
			std::fclose(F);
			return true;
		}
	};

	/** The map the way the screen draws it, without text: the same model, the same levels of detail, the same pin layout. */
	void RenderMap(const LoadedWorld& L, MapModel& M, Canvas& Cv)
	{
		const MapView V = M.View();
		const double Sea[3] = { 0.030, 0.045, 0.070 }, Land[3] = { 0.105, 0.170, 0.150 }, Neighbour[3] = { 0.062, 0.082, 0.094 }, Coast[3] = { 0.78, 0.90, 0.84 }, Gold[3] = { 1.0, 0.78, 0.25 }, Grey[3] = { 0.55, 0.60, 0.66 };
		const double White[3] = { 1, 1, 1 }, Dark[3] = { 0.01, 0.015, 0.025 }, Panel[3] = { 0.015, 0.022, 0.034 }, Text[3] = { 0.9, 0.93, 0.95 };
		Cv.Rect(0, 0, Cv.W, Cv.H, Sea, 1.0);
		for (const std::vector<Vec2>& Line : M.GraticuleCoarse)
			for (size_t I = 0; I + 1 < Line.size(); ++I) Cv.Line(V.ToScreen(Line[I]), V.ToScreen(Line[I + 1]), Grey, 0.12, 0.5);
		const Bounds2 Vis = M.VisiblePlane();
		for (const MapRing& R : M.Rings)
		{
			if (R.Box.Min.X > Vis.Max.X || R.Box.Max.X < Vis.Min.X || R.Box.Min.Y > Vis.Max.Y || R.Box.Max.Y < Vis.Min.Y) continue;
			const MapRing::Level& Lv = R.Levels[M.LevelFor(R)];
			std::vector<Vec2> P;
			for (const Vec2& Q : Lv.Points) P.push_back(V.ToScreen(Q));
			for (size_t K = 0; K + 2 < Lv.Triangles.size(); K += 3) Cv.Triangle(P[Lv.Triangles[K]], P[Lv.Triangles[K + 1]], P[Lv.Triangles[K + 2]], R.Neighbour < 0 ? Land : Neighbour, 1.0);
			for (size_t K = 0; K < P.size(); ++K) Cv.Line(P[K], P[(K + 1) % P.size()], R.Neighbour < 0 ? Coast : Grey, R.Neighbour < 0 ? 0.95 : 0.3, R.Neighbour < 0 ? 0.9 : 0.5);
		}
		for (size_t I = 0; I < L.World.Regions.size(); ++I)
		{
			const bool bOpen = L.World.Regions[I].bPlayable;
			const double* Tone = bOpen ? Gold : Grey;
			Vec2 Q[4];
			for (size_t K = 0; K < 4; ++K) Q[K] = V.ToScreen(M.RegionQuads[I][K]);
			Cv.Triangle(Q[0], Q[1], Q[2], Tone, 0.10);
			Cv.Triangle(Q[0], Q[2], Q[3], Tone, 0.10);
			for (size_t K = 0; K < 4; ++K) Cv.Line(Q[K], Q[(K + 1) % 4], Tone, 0.8, 1.0);
		}
		for (size_t I = 0; I < L.World.Cities.size(); ++I)
		{
			if (L.World.Cities[I].Tier != 1 && M.DetailAmount() < 0.2) continue;
			Cv.Disc(V.ToScreen(M.CityPoints[I]), 2.2, Text, 0.8);
		}
		for (const PinCard& C : M.LayoutPins())
		{
			Cv.Line(C.Dot, C.LeaderEnd, White, 0.8, 0.8);
			Cv.Disc(C.Dot, 5.5, Gold, 1.0);
			Cv.Rect(C.CardMin.X, C.CardMin.Y, C.CardMin.X + C.CardSize.X, C.CardMin.Y + C.CardSize.Y, Dark, 0.92);
			Cv.Rect(C.CardMin.X, C.CardMin.Y, C.CardMin.X + 4, C.CardMin.Y + C.CardSize.Y, Gold, 1.0);
			Cv.Rect(C.CardMin.X + 14, C.CardMin.Y + 8, C.CardMin.X + 14 + 30.0 + 18.0 * static_cast<double>(L.World.Areas[static_cast<size_t>(C.Area)].Name.size()) * 0.5, C.CardMin.Y + 24, Text, 0.9);   // the name, as a bar
			Cv.Rect(C.CardMin.X + 14, C.CardMin.Y + 32, C.CardMin.X + C.CardSize.X - 20, C.CardMin.Y + 42, Grey, 0.6);                                                                                             // the info line, as a bar
		}
		Cv.Rect(1540.0 + 40.0, 0, Cv.W, Cv.H, Panel, 0.92);   // the side panel
	}
}

/** Pictures of the map without the editor: --filter Debug_RenderMap --set render=<folder> (writes map_home.png, map_world.png, map_close.png). */
HTS_TEST(Debug_RenderMap)
{
	const std::string Folder = HtsTest::Setting("render");
	if (Folder.empty()) return;
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	M.Init(L.World);
	M.SetMapRect(Vec2(0, 0), Vec2(1540, 900));
	M.SetCardSize(Vec2(330, 50));
	Canvas Home(1920, 900);
	RenderMap(L, M, Home);
	HTS_CHECK(Home.Save(Folder + "/map_home.png"));
	M.SetView(M.ViewOfWorld());
	Canvas World(1920, 900);
	RenderMap(L, M, World);
	HTS_CHECK(World.Save(Folder + "/map_world.png"));
	MapView Close = M.ViewHome();
	Close.PixelsPerMetre = M.ViewOfWorld().PixelsPerMetre * 12.0;
	M.SetView(Close);
	Canvas CloseUp(1920, 900);
	RenderMap(L, M, CloseUp);
	HTS_CHECK(CloseUp.Save(Folder + "/map_close.png"));
	std::printf("    wrote three pictures to %s\n", Folder.c_str());
}
