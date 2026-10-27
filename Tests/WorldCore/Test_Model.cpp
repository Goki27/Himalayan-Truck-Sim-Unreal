#include "HtsTest.h"

#include <algorithm>
#include <cmath>
#include <random>

#include "TestSupport.h"
#include "World/Core/HtsWorldMapModel.h"

using namespace HtsWorld;
using namespace HtsWorldTest;

namespace
{
	const Vec2 RectMin(40.0, 30.0), RectSize(1500.0, 900.0);
	const Vec2 Card(260.0, 58.0);

	void Prepare(MapModel& M, const WorldMap& W)
	{
		M.Init(W);
		M.SetMapRect(RectMin, RectSize);
		M.SetCardSize(Card);
	}

	bool InRect(const Vec2& P, double Margin = 0.0)
	{
		return P.X >= RectMin.X - Margin && P.X <= RectMin.X + RectSize.X + Margin && P.Y >= RectMin.Y - Margin && P.Y <= RectMin.Y + RectSize.Y + Margin;
	}

	bool CardsOverlap(const PinCard& A, const PinCard& B)
	{
		return A.CardMin.X < B.CardMin.X + B.CardSize.X && B.CardMin.X < A.CardMin.X + A.CardSize.X && A.CardMin.Y < B.CardMin.Y + B.CardSize.Y && B.CardMin.Y < A.CardMin.Y + A.CardSize.Y;
	}

	/** A small world for the pin layout: a square of India, one region, and start areas at the given towns (degrees). */
	WorldMap MiniWorld(const std::vector<LatLon>& Towns)
	{
		WorldMap W;
		W.OutlineFile = "x";
		Polygon P;
		P.Outer = { LatLon{ 8, 68 }, LatLon{ 8, 97 }, LatLon{ 37, 97 }, LatLon{ 37, 68 } };
		W.Outline.push_back(P);
		Region R;
		R.Id = "uttarakhand";
		R.Name = "Uttarakhand";
		R.Frame = RegionFrame{ 29.95, 79.3, 19.0, 10.0 };
		R.Corners = R.Frame.Corners();
		R.Unlock = "open";
		W.Regions.push_back(R);
		for (size_t I = 0; I < Towns.size(); ++I)
		{
			StartArea A;
			A.Id = "town" + std::to_string(I);
			A.Name = A.Id;
			A.Region = "uttarakhand";
			A.Unlock = "open";
			A.Pos = Towns[I];
			W.Areas.push_back(A);
		}
		W.Home.Region = "uttarakhand";
		W.Home.Zoom = 2.6;
		return W;
	}
}

HTS_TEST(Model_TheMapOpensAtHomeWithTheThreePinsInView)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	HTS_CHECK(M.IsHome());
	HTS_CHECK(M.Zoom() > 4.0);                                       // the map opens on the home region, not on the whole of India
	HTS_CHECK(!M.IsGliding());
	const MapView V = M.View();
	HTS_REQUIRE(L.World.Areas.size() == 3);
	const Vec2 Middle = RectMin + RectSize * 0.5;
	for (size_t I = 0; I < 3; ++I)
	{
		const Vec2 At = V.ToScreen(M.AreaPoints[I]);
		HTS_CHECK_MSG(InRect(At) && (At - Middle).Size() < 200.0, "the pin of " + L.World.Areas[I].Name + " is not near the middle of the map at the start");
	}
	// the home region fills the map: Dehradun is on the screen, the south of India is a drag away
	HTS_CHECK(InRect(M.ToScreen(LatLon{ 30.3165, 78.0322 })));
	HTS_CHECK(!InRect(M.ToScreen(LatLon{ 8.0883, 77.5385 })));
	// the three towns are the producer's: Almora, Nainital, Haldwani
	HTS_CHECK_NEAR(L.World.Areas[static_cast<size_t>(L.World.FindArea("almora"))].Pos.Lat, 29.597, 1e-9);
	HTS_CHECK_NEAR(L.World.Areas[static_cast<size_t>(L.World.FindArea("nainital"))].Pos.Lon, 79.463, 1e-9);
	HTS_CHECK_NEAR(L.World.Areas[static_cast<size_t>(L.World.FindArea("haldwani"))].Pos.Lat, 29.218, 1e-9);
}

HTS_TEST(Model_TheWholeOfIndiaFitsAtTheLowestZoom)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	M.SetView(M.ViewOfWorld());
	HTS_CHECK_NEAR(M.Zoom(), 1.0, 1e-9);
	const MapView V = M.View();
	Bounds2 B;
	for (const MapRing& R : M.Rings)
		if (R.Neighbour < 0)
			for (const Vec2& P : R.Levels[0].Points)
			{
				const Vec2 S = V.ToScreen(P);
				HTS_CHECK(InRect(S));
				B.Add(S);
			}
	HTS_CHECK(B.Size().Y > RectSize.Y * 0.85 || B.Size().X > RectSize.X * 0.85);
	HTS_CHECK_NEAR(B.Centre().Y, RectMin.Y + RectSize.Y / 2, RectSize.Y * 0.08);
	for (const std::array<Vec2, 4>& Q : M.RegionQuads)
		for (const Vec2& P : Q) HTS_CHECK(InRect(V.ToScreen(P)));
	// north is up on the screen
	HTS_CHECK(M.ToScreen(LatLon{ 30.0, 78.0 }).Y < M.ToScreen(LatLon{ 10.0, 78.0 }).Y);
	HTS_CHECK(M.ToScreen(LatLon{ 20.0, 90.0 }).X > M.ToScreen(LatLon{ 20.0, 72.0 }).X);
	// there is no zooming out beyond it
	M.ZoomAt(RectMin + RectSize * 0.5, 0.2);
	HTS_CHECK_NEAR(M.Zoom(), 1.0, 1e-9);
}

HTS_TEST(Model_ZoomingKeepsThePointUnderTheMouse)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	std::mt19937_64 Rng(HtsTest::G.Seed);
	std::uniform_real_distribution<double> Ux(RectMin.X + 200, RectMin.X + RectSize.X - 200), Uy(RectMin.Y + 150, RectMin.Y + RectSize.Y - 150), Uf(0.8, 1.25);
	for (int I = 0; I < 300 * HtsTest::G.Scale; ++I)
	{
		M.SetView(M.ViewHome());
		const Vec2 Mouse(Ux(Rng), Uy(Rng));
		const Vec2 Under = M.View().ToPlane(Mouse);
		M.ZoomAt(Mouse, Uf(Rng));
		const Vec2 Back = M.View().ToScreen(Under);
		HTS_CHECK_NEAR(Back.X, Mouse.X, 1e-6);
		HTS_CHECK_NEAR(Back.Y, Mouse.Y, 1e-6);
	}
	// the limits: all of India at the least, 40 times that at the most
	M.SetView(M.ViewHome());
	for (int I = 0; I < 60; ++I) M.ZoomAt(RectMin + RectSize * 0.5, 1.5);
	HTS_CHECK_NEAR(M.Zoom(), MapModel::MaxZoom, 1e-6);
	for (int I = 0; I < 60; ++I) M.ZoomAt(RectMin + RectSize * 0.5, 0.5);
	HTS_CHECK_NEAR(M.Zoom(), 1.0, 1e-9);
}

HTS_TEST(Model_DraggingMovesTheMapWithTheMouse)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	const Vec2 Mouse(RectMin.X + 700, RectMin.Y + 400);
	const Vec2 Under = M.View().ToPlane(Mouse);
	M.Pan(Vec2(30.0, -20.0));
	const Vec2 Now = M.View().ToScreen(Under);
	HTS_CHECK_NEAR(Now.X, Mouse.X + 30.0, 1e-6);   // the map follows the mouse
	HTS_CHECK_NEAR(Now.Y, Mouse.Y - 20.0, 1e-6);
	HTS_CHECK(!M.IsHome());
	// far to the south: the map can be moved over all of India, never away from it
	for (int I = 0; I < 200; ++I) M.Pan(Vec2(0.0, -400.0));
	Bounds2 Land;   // India and the region squares: the middle of the map never leaves them
	for (const MapRing& R : M.Rings)
		if (R.Neighbour < 0)
		{
			Land.Add(R.Box.Min);
			Land.Add(R.Box.Max);
		}
	for (const std::array<Vec2, 4>& Q : M.RegionQuads)
		for (const Vec2& P : Q) Land.Add(P);
	const Vec2 Centre = M.View().ToPlane(RectMin + RectSize * 0.5);
	HTS_CHECK(Centre.Y >= Land.Min.Y - 1e-6);
	HTS_CHECK(M.ToScreen(LatLon{ 8.0883, 77.5385 }).Y < RectMin.Y + RectSize.Y);   // Kanyakumari has come into view
	for (int I = 0; I < 400; ++I) M.Pan(Vec2(-900.0, 0.0));
	const Vec2 East = M.View().ToPlane(RectMin + RectSize * 0.5);
	HTS_CHECK(East.X <= Land.Max.X + 1e-6);   // it stops over the east, it does not run off
	for (int I = 0; I < 400; ++I) M.Pan(Vec2(900.0, 0.0));
	HTS_CHECK(M.View().ToPlane(RectMin + RectSize * 0.5).X >= Land.Min.X - 1e-6);
	// back home
	M.SetView(M.ViewHome());
	HTS_CHECK(M.IsHome());
}

HTS_TEST(Model_AGlideCanTakeLongerAndNeverZeroOrNegative)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	M.SetView(M.ViewOfWorld());
	M.SetGlideDuration(2.0);
	M.GlideTo(M.ViewHome());
	int Steps = 0;
	while (M.IsGliding() && Steps < 1000) { M.Update(1.0 / 60.0); ++Steps; }
	HTS_CHECK_MSG(Steps >= 118 && Steps <= 122, "a glide of 2 s takes about 120 frames, took " + std::to_string(Steps));
	M.SetGlideDuration(0.0);                                      // nonsense falls back to the default
	M.GlideTo(M.ViewOfWorld());
	Steps = 0;
	while (M.IsGliding() && Steps < 1000) { M.Update(1.0 / 60.0); ++Steps; }
	HTS_CHECK_MSG(Steps >= 40 && Steps <= 44, "the default glide is 0.7 s, took " + std::to_string(Steps));
	M.SetGlideDuration(-5.0);
	M.GlideTo(M.ViewHome());
	M.Update(1.0);
	HTS_CHECK(!M.IsGliding());
}

HTS_TEST(Model_TheViewGlidesAndArrives)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	const MapView Home = M.View();
	const MapView World = M.ViewOfWorld();
	M.GlideTo(World);
	HTS_CHECK(M.IsGliding());
	HTS_CHECK_NEAR(M.View().PixelsPerMetre, Home.PixelsPerMetre, 1e-15);
	double Prev = Home.PixelsPerMetre;
	int Steps = 0;
	while (M.IsGliding() && Steps < 200)
	{
		M.Update(1.0 / 60.0);
		++Steps;
		const double S = M.View().PixelsPerMetre;
		HTS_CHECK_MSG(S <= Prev + 1e-15 && S >= World.PixelsPerMetre * (1 - 1e-12), "the glide overshoots or turns back");
		Prev = S;
	}
	HTS_CHECK_MSG(Steps >= 40 && Steps <= 44, "the glide of 0.7 s takes about 42 frames, took " + std::to_string(Steps));
	HTS_CHECK_NEAR(M.Zoom(), 1.0, 1e-9);
	HTS_CHECK(!M.IsGliding());
	// and home again, in one long frame
	M.GlideTo(M.ViewHome());
	M.Update(10.0);
	HTS_CHECK(M.IsHome());
	// the hand takes over from a glide where the view is
	M.GlideTo(World);
	M.Update(0.3);
	const double Mid = M.View().PixelsPerMetre;
	M.Pan(Vec2(10, 10));
	HTS_CHECK(!M.IsGliding());
	HTS_CHECK_NEAR(M.View().PixelsPerMetre, Mid, Mid * 1e-12);
	// a jump
	M.GlideTo(World, false);
	HTS_CHECK(!M.IsGliding());
	HTS_CHECK_NEAR(M.Zoom(), 1.0, 1e-9);
}

HTS_TEST(Model_PinsFanOutWithoutOverlap)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	const std::vector<PinCard> Pins = M.LayoutPins();
	HTS_REQUIRE(Pins.size() == 3);
	for (size_t I = 0; I < Pins.size(); ++I)
	{
		const PinCard& P = Pins[I];
		HTS_CHECK(P.CardMin.X >= RectMin.X && P.CardMin.X + P.CardSize.X <= RectMin.X + RectSize.X);
		HTS_CHECK(P.CardMin.Y >= RectMin.Y && P.CardMin.Y + P.CardSize.Y <= RectMin.Y + RectSize.Y);
		HTS_CHECK_NEAR(P.LeaderEnd.Y, P.CardMin.Y + P.CardSize.Y / 2, 1e-9);
		for (size_t J = I + 1; J < Pins.size(); ++J) HTS_CHECK_MSG(!CardsOverlap(P, Pins[J]), "two pin cards overlap");
	}
	// the three cards stand in one column beside the cluster of towns, with a line to each dot
	HTS_CHECK_NEAR(Pins[0].CardMin.X, Pins[1].CardMin.X, 1e-9);
	HTS_CHECK_NEAR(Pins[1].CardMin.X, Pins[2].CardMin.X, 1e-9);
	for (const PinCard& P : Pins) HTS_CHECK(P.CardMin.X >= P.Dot.X + 18.0 - 1e-9);
	// north to south: the card of the northern town is above the card of the southern town
	const auto Above = [&](const char* A, const char* B)
	{
		const PinCard *Pa = nullptr, *Pb = nullptr;
		for (const PinCard& P : Pins)
		{
			if (L.World.Areas[static_cast<size_t>(P.Area)].Id == A) Pa = &P;
			if (L.World.Areas[static_cast<size_t>(P.Area)].Id == B) Pb = &P;
		}
		return Pa && Pb && Pa->CardMin.Y < Pb->CardMin.Y;
	};
	HTS_CHECK(Above("almora", "nainital"));
	HTS_CHECK(Above("nainital", "haldwani"));
	// close up the towns are far apart and every card sits right beside its town
	MapView Close = M.ViewHome();
	Close.PixelsPerMetre = M.ViewOfWorld().PixelsPerMetre * 30.0;
	M.SetView(Close);
	for (const PinCard& P : M.LayoutPins())
	{
		HTS_CHECK_NEAR(P.CardMin.Y, P.Dot.Y - Card.Y / 2, 1e-9);
		HTS_CHECK(P.CardMin.X > P.Dot.X);
	}
	// away from the towns there are no pins
	MapView South = M.ViewHome();
	South.Centre = M.ViewOfWorld().Centre + Vec2(0.0, -1.0e6);
	South.PixelsPerMetre = M.ViewOfWorld().PixelsPerMetre * 6.0;
	M.SetView(South);
	HTS_CHECK(M.LayoutPins().empty());
}

HTS_TEST(Model_PinCardsAreKeptInsideAndApart)
{
	// six towns on top of each other, a pin near the right edge, a pin at the bottom: whatever the crowd, cards stay apart and in the rectangle
	std::vector<LatLon> Towns;
	for (int I = 0; I < 6; ++I) Towns.push_back(LatLon{ 29.40 + 0.01 * I, 79.46 + 0.004 * I });
	const WorldMap W = MiniWorld(Towns);
	MapModel M;
	Prepare(M, W);
	std::vector<PinCard> Pins = M.LayoutPins();
	HTS_REQUIRE(Pins.size() == 6);
	for (size_t I = 0; I < Pins.size(); ++I)
	{
		HTS_CHECK(Pins[I].CardMin.Y >= RectMin.Y && Pins[I].CardMin.Y + Pins[I].CardSize.Y <= RectMin.Y + RectSize.Y);
		for (size_t J = I + 1; J < Pins.size(); ++J) HTS_CHECK(!CardsOverlap(Pins[I], Pins[J]));
	}
	// the cluster moved to the right edge of the rectangle: the cards go to the left of their dots
	MapView V = M.View();
	V.Centre = V.Centre - Vec2(RectSize.X * 0.46 / V.PixelsPerMetre, 0.0);   // the towns appear near the right edge
	M.SetView(V);
	Pins = M.LayoutPins();
	HTS_REQUIRE(!Pins.empty());
	for (const PinCard& P : Pins)
	{
		HTS_CHECK(P.CardMin.X + P.CardSize.X <= RectMin.X + RectSize.X);
		HTS_CHECK(P.CardMin.X < P.Dot.X);   // on the left
		HTS_CHECK_NEAR(P.LeaderEnd.X, P.CardMin.X + P.CardSize.X, 1e-9);
	}
	for (size_t I = 0; I < Pins.size(); ++I)
		for (size_t J = I + 1; J < Pins.size(); ++J) HTS_CHECK(!CardsOverlap(Pins[I], Pins[J]));
	// a stack that is taller than the rectangle is still laid out from the top without moving the cards over each other
	MapModel Small;
	Small.Init(W);
	Small.SetMapRect(Vec2(0, 0), Vec2(900, 200));
	Small.SetCardSize(Card);
	const std::vector<PinCard> Tall = Small.LayoutPins();
	for (size_t I = 0; I < Tall.size(); ++I)
		for (size_t J = I + 1; J < Tall.size(); ++J) HTS_CHECK(!CardsOverlap(Tall[I], Tall[J]));
}

HTS_TEST(Model_WhatIsUnderTheMouse)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	const std::vector<PinCard> Pins = M.LayoutPins();
	HTS_REQUIRE(Pins.size() == 3);
	for (const PinCard& P : Pins)
	{
		Hit H = M.HitTest(P.Dot);
		HTS_CHECK_MSG(H.Kind == HitKind::Area && H.Index == P.Area, "the dot of a town does not find its town");
		H = M.HitTest(P.CardMin + P.CardSize * 0.5);
		HTS_CHECK_MSG(H.Kind == HitKind::Area && H.Index == P.Area, "a card does not find its town");
	}
	// outside the map rectangle (the side panel) nothing is hit; Mumbai is in no region and no pin
	HTS_CHECK(M.HitTest(Vec2(RectMin.X + RectSize.X + 50, RectMin.Y + 100)).Kind == HitKind::None);
	HTS_CHECK(M.HitTest(Vec2(5, 5)).Kind == HitKind::None);
	MapView World = M.ViewOfWorld();
	M.SetView(World);
	HTS_CHECK(M.HitTest(M.ToScreen(LatLon{ 19.0760, 72.8777 })).Kind == HitKind::None);
	// the squares: a point inside Himachal and outside every card finds Himachal, one in the overlap of two squares finds the nearer middle
	const int Him = L.World.FindRegion("himachal"), Uk = L.World.FindRegion("uttarakhand");
	HTS_REQUIRE(Him >= 0 && Uk >= 0);
	const std::vector<PinCard> Far = M.LayoutPins();
	auto Clear = [&](const Vec2& P)
	{
		for (const PinCard& C : Far)
			if ((C.Dot - P).Size() < 40.0 || (P.X >= C.CardMin.X - 4 && P.X <= C.CardMin.X + C.CardSize.X + 4 && P.Y >= C.CardMin.Y - 4 && P.Y <= C.CardMin.Y + C.CardSize.Y + 4)) return false;
		return true;
	};
	const Vec2 HimMiddle = World.ToScreen(M.RegionCentres[static_cast<size_t>(Him)]);
	HTS_REQUIRE(Clear(HimMiddle));
	HTS_CHECK(M.HitTest(HimMiddle) == (Hit{ HitKind::Region, Him }));
	const Vec2 Overlap = World.ToScreen((M.RegionCentres[static_cast<size_t>(Uk)] * 0.4 + M.RegionCentres[static_cast<size_t>(Him)] * 0.6));
	if (Clear(Overlap)) HTS_CHECK(M.HitTest(Overlap).Index == Him);
	// nothing is hit while the view glides
	M.GlideTo(M.ViewHome());
	M.Update(0.1);
	HTS_CHECK(M.HitTest(M.LayoutPins().empty() ? Vec2(100, 100) : M.LayoutPins()[0].Dot).Kind == HitKind::None);
}

HTS_TEST(Model_DetailComesWithTheZoom)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	M.SetView(M.ViewOfWorld());
	HTS_CHECK_NEAR(M.DetailAmount(), 0.0, 1e-12);
	double Prev = 0.0;
	for (int I = 0; I < 40; ++I)
	{
		M.ZoomAt(RectMin + RectSize * 0.5, 1.15);
		HTS_CHECK(M.DetailAmount() >= Prev - 1e-12);
		Prev = M.DetailAmount();
	}
	HTS_CHECK_NEAR(M.DetailAmount(), 1.0, 1e-12);
	M.SetView(M.ViewHome());
	HTS_CHECK_NEAR(M.DetailAmount(), 1.0, 1e-12);                    // the home region fills the map: every town and the fine grid are in
	MapView Mid = M.ViewOfWorld();
	Mid.PixelsPerMetre *= 3.0;
	M.SetView(Mid);
	HTS_CHECK(M.DetailAmount() > 0.05 && M.DetailAmount() < 0.95);   // on the way in at three times the whole of India
}

HTS_TEST(Model_TheMapRectCanChange)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	const double Before = M.View().PixelsPerMetre;
	// untouched: the map opens the way it opens in the new rectangle
	M.SetMapRect(Vec2(0, 0), Vec2(900, 520));
	HTS_CHECK(M.IsHome());
	HTS_CHECK_NEAR(M.View().ScreenCentre.X, 450.0, 1e-9);
	HTS_CHECK(M.View().PixelsPerMetre < Before);
	for (size_t I = 0; I < 3; ++I) HTS_CHECK(M.View().ToScreen(M.AreaPoints[I]).X > 0 && M.View().ToScreen(M.AreaPoints[I]).X < 900);
	// moved by the player: the view keeps what it shows
	M.Pan(Vec2(40, 10));
	const Vec2 Plane = M.View().ToPlane(Vec2(450, 260));
	M.SetMapRect(Vec2(0, 0), Vec2(1200, 700));
	HTS_CHECK_NEAR(M.View().ScreenCentre.X, 600.0, 1e-9);
	HTS_CHECK_NEAR(M.View().ToPlane(Vec2(600, 350)).X, Plane.X, 1.0);
}

HTS_TEST(Model_PinsAreTheProjectedTowns)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	for (size_t I = 0; I < L.World.Areas.size(); ++I)
	{
		const Vec2 P = L.World.Projection.Forward(L.World.Areas[I].Pos);
		HTS_CHECK_NEAR(M.AreaPoints[I].X, P.X, 1e-6);
		HTS_CHECK_NEAR(M.AreaPoints[I].Y, P.Y, 1e-6);
		const LatLon Back = L.World.Projection.Inverse(M.AreaPoints[I]);
		HTS_CHECK_NEAR(Back.Lat, L.World.Areas[I].Pos.Lat, 1e-9);
		HTS_CHECK_NEAR(Back.Lon, L.World.Areas[I].Pos.Lon, 1e-9);
	}
	for (size_t I = 0; I < L.World.Cities.size(); ++I) HTS_CHECK_NEAR(M.CityPoints[I].X, L.World.Projection.Forward(L.World.Cities[I].Pos).X, 1e-6);
}

namespace
{
	/** The screen rectangle of the corners of a region. */
	void RegionBox(const MapModel& M, int RegionIndex, Vec2& OutMin, Vec2& OutMax)
	{
		OutMin = Vec2(1e300, 1e300);
		OutMax = Vec2(-1e300, -1e300);
		for (const Vec2& Q : M.RegionQuads[static_cast<size_t>(RegionIndex)])
		{
			const Vec2 P = M.View().ToScreen(Q);
			OutMin = Vec2(std::min(OutMin.X, P.X), std::min(OutMin.Y, P.Y));
			OutMax = Vec2(std::max(OutMax.X, P.X), std::max(OutMax.Y, P.Y));
		}
	}

	bool CardTouchesBox(const PinCard& C, const Vec2& Min, const Vec2& Max)
	{
		return C.CardMin.X < Max.X && Min.X < C.CardMin.X + C.CardSize.X && C.CardMin.Y < Max.Y && Min.Y < C.CardMin.Y + C.CardSize.Y;
	}
}

HTS_TEST(Model_TheOpenViewIsTheHomeRegionFillingMostOfTheMap)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	const int Region = L.World.FindRegion(L.World.Home.Region);
	HTS_REQUIRE(Region >= 0);
	Vec2 Min, Max;
	RegionBox(M, Region, Min, Max);
	const double FillY = (Max.Y - Min.Y) / RectSize.Y, FillX = (Max.X - Min.X) / RectSize.X;
	HTS_CHECK_MSG(std::max(FillX, FillY) >= 0.60 && std::max(FillX, FillY) <= 0.78, "the home region fills " + std::to_string(std::max(FillX, FillY)) + " of the map, wanted 0.60 to 0.78");
	HTS_CHECK(Min.X >= RectMin.X && Max.X <= RectMin.X + RectSize.X && Min.Y >= RectMin.Y && Max.Y <= RectMin.Y + RectSize.Y);   // all of it in view
	const Vec2 Middle = (Min + Max) * 0.5, MapMiddle = RectMin + RectSize * 0.5;
	HTS_CHECK((Middle - MapMiddle).Size() < 2.0);                                                                                  // in the middle: room on both sides for the cards
}

HTS_TEST(Model_TheThreeRealTownsAreWellSeparatedAtHome)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	HTS_REQUIRE(L.World.Areas.size() == 3);
	const MapView V = M.View();
	for (size_t I = 0; I < 3; ++I)
		for (size_t J = I + 1; J < 3; ++J)
			HTS_CHECK_MSG((V.ToScreen(M.AreaPoints[I]) - V.ToScreen(M.AreaPoints[J])).Size() >= 38.0, "the towns " + L.World.Areas[I].Id + " and " + L.World.Areas[J].Id + " are too close on the screen");
	// Haldwani is the southern town, Almora the north-eastern one, Nainital in between
	const auto At = [&](const char* Id) { return V.ToScreen(M.AreaPoints[static_cast<size_t>(L.World.FindArea(Id))]); };
	HTS_CHECK(At("haldwani").Y > At("nainital").Y);
	HTS_CHECK(At("nainital").Y > At("almora").Y);
	HTS_CHECK(At("almora").X > At("nainital").X);
}

HTS_TEST(Model_TheCardsStandOutsideTheRegionBoxWithLeaders)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	const int Region = L.World.FindRegion(L.World.Home.Region);
	Vec2 Min, Max;
	RegionBox(M, Region, Min, Max);
	const std::vector<PinCard> Pins = M.LayoutPins();
	HTS_REQUIRE(Pins.size() == 3);
	for (size_t I = 0; I < Pins.size(); ++I)
	{
		const PinCard& P = Pins[I];
		HTS_CHECK_MSG(!CardTouchesBox(P, Min, Max), "the card of " + L.World.Areas[static_cast<size_t>(P.Area)].Id + " covers the relief of the region");
		HTS_CHECK(P.CardMin.X >= RectMin.X && P.CardMin.X + P.CardSize.X <= RectMin.X + RectSize.X && P.CardMin.Y >= RectMin.Y && P.CardMin.Y + P.CardSize.Y <= RectMin.Y + RectSize.Y);
		HTS_CHECK_NEAR(P.LeaderEnd.Y, P.CardMin.Y + P.CardSize.Y * 0.5, 1e-9);
		HTS_CHECK(std::fabs(P.LeaderEnd.X - P.CardMin.X) < 1e-9 || std::fabs(P.LeaderEnd.X - (P.CardMin.X + P.CardSize.X)) < 1e-9);   // the leader ends on a vertical edge
		HTS_CHECK(P.Dot.X > Min.X && P.Dot.X < Max.X && P.Dot.Y > Min.Y && P.Dot.Y < Max.Y);                                          // the town is inside the box
		for (size_t J = 0; J < Pins.size(); ++J)
		{
			if (J != I) HTS_CHECK_MSG(!CardsOverlap(P, Pins[J]), "two cards overlap");
			const Vec2 D = Pins[J].Dot;
			HTS_CHECK_MSG(!(D.X >= P.CardMin.X && D.X <= P.CardMin.X + P.CardSize.X && D.Y >= P.CardMin.Y && D.Y <= P.CardMin.Y + P.CardSize.Y), "a card hides a town");
		}
	}
	// the cards stand in the order of their towns from north to south, so no two leaders cross
	std::vector<PinCard> ByDot = Pins;
	std::sort(ByDot.begin(), ByDot.end(), [](const PinCard& A, const PinCard& B) { return A.Dot.Y < B.Dot.Y; });
	for (size_t I = 1; I < ByDot.size(); ++I) HTS_CHECK(ByDot[I - 1].CardMin.Y < ByDot[I].CardMin.Y);
}

HTS_TEST(Model_CardsStillFindRoomWhenThereIsNoRoomOutsideTheRegion)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	MapView Close = M.ViewOfRegion(L.World.FindRegion(L.World.Home.Region));
	Close.PixelsPerMetre *= 3.0;                      // the region is bigger than the screen: nothing is outside it
	M.SetView(Close);
	const std::vector<PinCard> Pins = M.LayoutPins();
	for (size_t I = 0; I < Pins.size(); ++I)
		for (size_t J = I + 1; J < Pins.size(); ++J) HTS_CHECK(!CardsOverlap(Pins[I], Pins[J]));
	for (const PinCard& P : Pins) HTS_CHECK(P.CardMin.X >= RectMin.X && P.CardMin.X + P.CardSize.X <= RectMin.X + RectSize.X);
}
