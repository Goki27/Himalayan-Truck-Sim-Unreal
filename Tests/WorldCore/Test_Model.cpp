#include "HtsTest.h"

#include <cmath>

#include "TestSupport.h"
#include "World/Core/HtsWorldMapModel.h"

using namespace HtsWorld;
using namespace HtsWorldTest;

namespace
{
	const Vec2 RectMin(40.0, 30.0), RectSize(1500.0, 900.0);

	void Prepare(MapModel& M, const WorldMap& W)
	{
		M.Init(W);
		M.SetMapRect(RectMin, RectSize);
		M.ZoomTo(-1, false);
	}

	bool InRect(const Vec2& P, double Margin = 0.0)
	{
		return P.X >= RectMin.X - Margin && P.X <= RectMin.X + RectSize.X + Margin && P.Y >= RectMin.Y - Margin && P.Y <= RectMin.Y + RectSize.Y + Margin;
	}
}

HTS_TEST(Model_TheWholeOfIndiaFitsTheMapArea)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	const MapView V = M.View();
	Bounds2 B;
	for (const std::vector<Vec2>& Ring : M.OutlineRings)
		for (const Vec2& P : Ring)
		{
			const Vec2 S = V.ToScreen(P);
			HTS_CHECK(InRect(S));
			B.Add(S);
		}
	// it fills most of the area and sits in the middle of it
	HTS_CHECK(B.Size().X > RectSize.X * 0.5 || B.Size().Y > RectSize.Y * 0.85);
	HTS_CHECK_NEAR(B.Centre().X, RectMin.X + RectSize.X / 2, RectSize.X * 0.2);
	HTS_CHECK_NEAR(B.Centre().Y, RectMin.Y + RectSize.Y / 2, RectSize.Y * 0.1);
	// every region square is on the screen too
	for (const std::array<Vec2, 4>& Q : M.RegionQuads)
		for (const Vec2& P : Q) HTS_CHECK(InRect(V.ToScreen(P)));
	HTS_CHECK_EQ(M.OutlineRings.size(), L.World.Outline.size());
	HTS_CHECK_EQ(M.OutlineTriangles.size(), L.World.Outline.size());
	// the typed outline is a simple ring: every polygon has a fill
	for (size_t I = 0; I < M.OutlineRings.size(); ++I) HTS_CHECK_MSG(!M.OutlineTriangles[I].empty(), "outline polygon " + std::to_string(I) + " has no fill triangles");
	// north is up on the screen
	HTS_CHECK(M.ToScreen(LatLon{ 30.0, 78.0 }).Y < M.ToScreen(LatLon{ 10.0, 78.0 }).Y);
	HTS_CHECK(M.ToScreen(LatLon{ 20.0, 90.0 }).X > M.ToScreen(LatLon{ 20.0, 72.0 }).X);
}

HTS_TEST(Model_TheFillCoversTheOutline)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	for (size_t I = 0; I < M.OutlineRings.size(); ++I)
	{
		double Sum = 0.0;
		const std::vector<uint32_t>& T = M.OutlineTriangles[I];
		for (size_t K = 0; K + 2 < T.size(); K += 3)
		{
			const Vec2 &A = M.OutlineRings[I][T[K]], &B = M.OutlineRings[I][T[K + 1]], &C = M.OutlineRings[I][T[K + 2]];
			Sum += 0.5 * ((B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X));
		}
		HTS_CHECK_NEAR(Sum / std::fabs(SignedArea(M.OutlineRings[I])), 1.0, 1e-9);
	}
}

HTS_TEST(Model_ARegionFillsTheMapAreaWhenZoomed)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	const int Uk = L.World.FindRegion("uttarakhand");
	M.ZoomTo(Uk, false);
	HTS_CHECK_EQ(M.ZoomedRegion(), Uk);
	HTS_CHECK(!M.IsAnimating());
	HTS_CHECK_NEAR(M.RegionAmount(), 1.0, 0.0);
	const MapView V = M.View();
	Bounds2 B;
	for (const Vec2& P : M.RegionQuads[static_cast<size_t>(Uk)]) B.Add(V.ToScreen(P));
	for (const Vec2& P : M.RegionQuads[static_cast<size_t>(Uk)]) HTS_CHECK(InRect(V.ToScreen(P)));
	HTS_CHECK(B.Size().Y > RectSize.Y * 0.8 || B.Size().X > RectSize.X * 0.78);
	HTS_CHECK_NEAR(B.Centre().X, RectMin.X + RectSize.X / 2, 1.0);
	HTS_CHECK_NEAR(B.Centre().Y, RectMin.Y + RectSize.Y / 2, 1.0);
	// the start areas of the region are inside the square, so on the screen
	for (size_t I = 0; I < L.World.Areas.size(); ++I)
		if (L.World.Areas[I].Region == "uttarakhand") HTS_CHECK_MSG(InRect(V.ToScreen(M.AreaPoints[I])), "area " + L.World.Areas[I].Id + " is off the screen");
	// the zoom factor between the two views is large: the whole of India is about ten times the region
	HTS_CHECK(V.PixelsPerMetre / M.ViewOfWorld().PixelsPerMetre > 6.0);
	// a number outside the list means the whole of India
	M.ZoomTo(99, false);
	HTS_CHECK_EQ(M.ZoomedRegion(), -1);
	M.ZoomTo(-5, false);
	HTS_CHECK_EQ(M.ZoomedRegion(), -1);
}

HTS_TEST(Model_TheZoomGlidesAndArrives)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	const double Start = M.View().PixelsPerMetre;
	const int Uk = L.World.FindRegion("uttarakhand");
	M.ZoomTo(Uk, true);
	HTS_CHECK(M.IsAnimating());
	HTS_CHECK_EQ(M.ZoomedRegion(), Uk);
	HTS_CHECK_NEAR(M.RegionAmount(), 0.0, 1e-12);
	HTS_CHECK_NEAR(M.View().PixelsPerMetre, Start, 1e-15);
	double Prev = Start, PrevAmount = 0.0;
	const double End = M.ViewOfRegion(Uk).PixelsPerMetre;
	int Steps = 0;
	while (M.IsAnimating() && Steps < 200)
	{
		M.Update(1.0 / 60.0);
		++Steps;
		const double S = M.View().PixelsPerMetre;
		HTS_CHECK_MSG(S >= Prev - 1e-15 && S <= End * (1 + 1e-12), "the zoom overshoots or turns back");
		HTS_CHECK(M.RegionAmount() >= PrevAmount - 1e-12);
		Prev = S;
		PrevAmount = M.RegionAmount();
	}
	HTS_CHECK_MSG(Steps >= 40 && Steps <= 44, "the glide of 0.7 s takes about 42 frames at 60 per second, took " + std::to_string(Steps));
	HTS_CHECK(!M.IsAnimating());
	HTS_CHECK_NEAR(M.View().PixelsPerMetre, End, End * 1e-12);
	HTS_CHECK_NEAR(M.RegionAmount(), 1.0, 1e-12);

	// and back
	M.ZoomTo(-1, true);
	HTS_CHECK(M.IsAnimating());
	HTS_CHECK_NEAR(M.RegionAmount(), 1.0, 1e-12);
	M.Update(10.0);   // one long frame arrives at once
	HTS_CHECK(!M.IsAnimating());
	HTS_CHECK_NEAR(M.View().PixelsPerMetre, Start, Start * 1e-12);
	HTS_CHECK_NEAR(M.RegionAmount(), 0.0, 1e-12);

	// asking for the view that is already shown does nothing
	M.ZoomTo(-1, true);
	HTS_CHECK(!M.IsAnimating());
	// changing the target in the middle of a glide starts from where the view is
	M.ZoomTo(Uk, true);
	M.Update(0.3);
	const double Mid = M.View().PixelsPerMetre;
	M.ZoomTo(-1, true);
	HTS_CHECK_NEAR(M.View().PixelsPerMetre, Mid, Mid * 1e-12);
}

HTS_TEST(Model_WhatIsUnderTheMouse)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	const MapView V = M.View();
	// at the whole of India a click on the middle of a square finds that region
	for (size_t I = 0; I < L.World.Regions.size(); ++I)
	{
		const Hit H = M.HitTest(V.ToScreen(M.RegionCentres[I]));
		HTS_CHECK_MSG(H.Kind == HitKind::Region && H.Index == static_cast<int>(I), "the middle of region " + L.World.Regions[I].Id + " finds something else");
	}
	// Mumbai is in no region, a corner of the map neither
	HTS_CHECK(M.HitTest(M.ToScreen(LatLon{ 19.0760, 72.8777 })).Kind == HitKind::None);
	HTS_CHECK(M.HitTest(Vec2(RectMin.X + 2, RectMin.Y + 2)).Kind == HitKind::None);
	// where two squares overlap the nearer middle wins
	const int Uk = L.World.FindRegion("uttarakhand"), Him = L.World.FindRegion("himachal");
	const Vec2 InBoth = (M.RegionCentres[static_cast<size_t>(Uk)] + M.RegionCentres[static_cast<size_t>(Him)]) * 0.5;
	const Vec2 NearUk = M.RegionCentres[static_cast<size_t>(Uk)] + (InBoth - M.RegionCentres[static_cast<size_t>(Uk)]) * 0.6;   // 60 % of the way: nearer to Uttarakhand
	const Hit Overlap = M.HitTest(V.ToScreen(NearUk));
	HTS_CHECK_EQ(Overlap.Index, Uk);
	// start areas cannot be hit at the whole of India
	for (size_t I = 0; I < L.World.Areas.size(); ++I) HTS_CHECK(M.HitTest(V.ToScreen(M.AreaPoints[I])).Kind != HitKind::Area);
	// nothing is hit while the view glides
	M.ZoomTo(Uk, true);
	M.Update(0.1);
	HTS_CHECK(M.HitTest(M.View().ToScreen(M.RegionCentres[static_cast<size_t>(Uk)])).Kind == HitKind::None);
}

HTS_TEST(Model_StartAreaMarkersAreFoundInARegion)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	const int Uk = L.World.FindRegion("uttarakhand");
	M.ZoomTo(Uk, false);
	const MapView V = M.View();
	for (size_t I = 0; I < L.World.Areas.size(); ++I)
	{
		const Vec2 At = V.ToScreen(M.AreaPoints[I]);
		const Hit H = M.HitTest(At);
		HTS_CHECK_MSG(H.Kind == HitKind::Area && H.Index == static_cast<int>(I), "the marker of " + L.World.Areas[I].Id + " is not found at its own spot");
		HTS_CHECK(M.HitTest(At + Vec2(8, 8)).Index == static_cast<int>(I) || M.HitTest(At + Vec2(8, 8)).Kind == HitKind::Area);   // a marker is about 16 px wide
		const Hit Far = M.HitTest(At + Vec2(60, 0));
		HTS_CHECK(Far.Kind != HitKind::Area || Far.Index != static_cast<int>(I));
	}
	// empty ground inside the square finds nothing, the squares of other regions are not clickable any more
	HTS_CHECK(M.HitTest(Vec2(RectMin.X + 5, RectMin.Y + 5)).Kind == HitKind::None);
	HTS_CHECK(M.HitTest(V.ToScreen(M.RegionCentres[static_cast<size_t>(L.World.FindRegion("himachal"))])).Kind == HitKind::None);
}

HTS_TEST(Model_TheMapAreaCanChange)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	const double Before = M.View().PixelsPerMetre;
	M.SetMapRect(Vec2(0, 0), Vec2(800, 450));   // a smaller window
	const double After = M.View().PixelsPerMetre;
	HTS_CHECK(After < Before * 0.6);
	const MapView V = M.View();
	for (const std::vector<Vec2>& Ring : M.OutlineRings)
		for (const Vec2& P : Ring)
		{
			const Vec2 S = V.ToScreen(P);
			HTS_CHECK(S.X >= 0 && S.X <= 800 && S.Y >= 0 && S.Y <= 450);
		}
}

HTS_TEST(Model_AreaPointsAreTheProjectedLatLon)
{
	const LoadedWorld L = MustLoadWorld();
	MapModel M;
	Prepare(M, L.World);
	for (size_t I = 0; I < L.World.Areas.size(); ++I)
	{
		const Vec2 P = L.World.Projection.Forward(L.World.Areas[I].Pos);
		HTS_CHECK_NEAR(M.AreaPoints[I].X, P.X, 1e-6);
		HTS_CHECK_NEAR(M.AreaPoints[I].Y, P.Y, 1e-6);
		// and back: the plane point is the latitude / longitude of the spot (and, through the game frame, its x / y)
		const LatLon Back = L.World.Projection.Inverse(M.AreaPoints[I]);
		HTS_CHECK_NEAR(Back.Lat, L.World.Areas[I].Pos.Lat, 1e-9);
		HTS_CHECK_NEAR(Back.Lon, L.World.Areas[I].Pos.Lon, 1e-9);
		const Region& R = L.World.Regions[static_cast<size_t>(L.World.FindRegion(L.World.Areas[I].Region))];
		const Vec2 Game = R.Frame.ToGame(Back);
		HTS_CHECK_NEAR(Game.X, L.World.Areas[I].X, 0.01);   // latitude and longitude are stored to 1e-6 degree: 0.006 game m
		HTS_CHECK_NEAR(Game.Y, L.World.Areas[I].Y, 0.01);
	}
	for (size_t I = 0; I < L.World.Cities.size(); ++I) HTS_CHECK_NEAR(M.CityPoints[I].X, L.World.Projection.Forward(L.World.Cities[I].Pos).X, 1e-6);
}
