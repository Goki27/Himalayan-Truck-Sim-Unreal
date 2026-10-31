#include "World/Core/HtsWorldMapModel.h"

#include <algorithm>

namespace HtsWorld
{
	namespace
	{
		double ModelEase(double T)
		{
			return T * T * (3.0 - 2.0 * T);
		}

		/** The lines of latitude and longitude every Step degrees over the given span, as polylines of plane metres. */
		void ModelGraticule(const Lcc& Proj, double Step, double Lat0, double Lat1, double Lon0, double Lon1, std::vector<std::vector<Vec2>>& Out)
		{
			for (double Lat = Lat0; Lat <= Lat1 + 1e-9; Lat += Step)
			{
				std::vector<Vec2> Line;
				for (double Lon = Lon0; Lon <= Lon1 + 1e-9; Lon += 1.0) Line.push_back(Proj.Forward(LatLon{ Lat, Lon }));
				Out.push_back(std::move(Line));
			}
			for (double Lon = Lon0; Lon <= Lon1 + 1e-9; Lon += Step)
			{
				std::vector<Vec2> Line;
				for (double Lat = Lat0; Lat <= Lat1 + 1e-9; Lat += 1.0) Line.push_back(Proj.Forward(LatLon{ Lat, Lon }));
				Out.push_back(std::move(Line));
			}
		}

		/** How far a coarser level of a ring may stray from the data (plane metres): the data, then 1, 3, 9 and 27 km. */
		constexpr double ModelTolerances[] = { 0.0, 1000.0, 3000.0, 9000.0, 27000.0 };

		MapRing ModelMakeRing(const Lcc& Proj, const Ring& Source, int Neighbour)
		{
			MapRing R;
			R.Neighbour = Neighbour;
			std::vector<Vec2> Full;
			Full.reserve(Source.size());
			for (const LatLon& L : Source) Full.push_back(Proj.Forward(L));
			while (Full.size() > 1 && Full.front().X == Full.back().X && Full.front().Y == Full.back().Y) Full.pop_back();   // a GeoJSON ring repeats its first point at the end
			for (const Vec2& P : Full) R.Box.Add(P);
			for (const double Tolerance : ModelTolerances)
			{
				MapRing::Level L;
				L.ToleranceM = Tolerance;
				L.Points = Tolerance == 0.0 ? Full : SimplifyRing(Full, Tolerance);
				if (!R.Levels.empty() && L.Points.size() >= R.Levels.back().Points.size()) continue;   // nothing to gain: this level would be the same line
				L.Triangles = Triangulate(L.Points);
				if (!R.Levels.empty() && L.Triangles.empty() && L.Points.size() >= 12) continue;       // the simplified line crosses itself and cannot be filled: the finer level serves
				R.Levels.push_back(std::move(L));
			}
			return R;
		}
	}

	void MapModel::Init(const WorldMap& InWorld)
	{
		WorldPtr = &InWorld;
		Rings.clear();
		RegionQuads.clear();
		RegionCentres.clear();
		AreaPoints.clear();
		CityPoints.clear();
		GraticuleCoarse.clear();
		GraticuleFine.clear();
		const Lcc& Proj = InWorld.Projection;

		WorldBounds = Bounds2();
		for (const Polygon& P : InWorld.Outline)
		{
			Rings.push_back(ModelMakeRing(Proj, P.Outer, -1));
			for (const Vec2& Q : Rings.back().Levels.front().Points) WorldBounds.Add(Q);
		}
		for (size_t N = 0; N < InWorld.Neighbours.size(); ++N)
			for (const Polygon& P : InWorld.Neighbours[N].Polys) Rings.push_back(ModelMakeRing(Proj, P.Outer, static_cast<int>(N)));
		for (const Region& R : InWorld.Regions)
		{
			std::array<Vec2, 4> Q;
			for (size_t I = 0; I < 4; ++I)
			{
				Q[I] = Proj.Forward(R.Corners[I]);
				WorldBounds.Add(Q[I]);
			}
			RegionQuads.push_back(Q);
			RegionCentres.push_back(Proj.Forward(LatLon{ R.Frame.Lat0, R.Frame.Lon0 }));
		}
		for (const StartArea& A : InWorld.Areas) AreaPoints.push_back(Proj.Forward(A.Pos));
		for (const City& C : InWorld.Cities) CityPoints.push_back(Proj.Forward(C.Pos));
		ModelGraticule(Proj, 5.0, 5.0, 40.0, 60.0, 105.0, GraticuleCoarse);
		ModelGraticule(Proj, 1.0, 5.0, 40.0, 66.0, 100.0, GraticuleFine);

		Progress = 1.0;
		bMoved = false;
		Current = GlideStart = GlideEnd = ViewHome();
	}

	void MapModel::SetMapRect(const Vec2& Min, const Vec2& Size)
	{
		RectMin = Min;
		RectSize = Size;
		if (!WorldPtr) return;
		if (!bMoved && Progress >= 1.0)
		{
			Current = GlideStart = GlideEnd = ViewHome();   // nobody has touched the map yet: it opens the way it opens in the new rectangle
			return;
		}
		const Vec2 Middle = RectMin + RectSize * 0.5;
		Current.ScreenCentre = GlideStart.ScreenCentre = GlideEnd.ScreenCentre = Middle;
		Clamp(Current);
	}

	MapView MapModel::Fit(const Bounds2& B, double FractionX, double FractionY) const
	{
		MapView V;
		V.ScreenCentre = RectMin + RectSize * 0.5;
		if (!B.Valid()) return V;
		V.Centre = B.Centre();
		const Vec2 S = B.Size();
		double Scale = 1e300;
		if (S.X > 0.0) Scale = std::min(Scale, RectSize.X * FractionX / S.X);
		if (S.Y > 0.0) Scale = std::min(Scale, RectSize.Y * FractionY / S.Y);
		if (Scale < 1e299) V.PixelsPerMetre = Scale;
		return V;
	}

	void MapModel::Clamp(MapView& V) const
	{
		const double MinScale = ViewOfWorld().PixelsPerMetre;
		V.PixelsPerMetre = std::clamp(V.PixelsPerMetre, MinScale, MinScale * MaxZoom);
		V.ScreenCentre = RectMin + RectSize * 0.5;
		if (WorldBounds.Valid())
		{
			V.Centre.X = std::clamp(V.Centre.X, WorldBounds.Min.X, WorldBounds.Max.X);   // the middle of the map always lies over India (or a region square)
			V.Centre.Y = std::clamp(V.Centre.Y, WorldBounds.Min.Y, WorldBounds.Max.Y);
		}
	}

	MapView MapModel::ViewOfWorld() const
	{
		return Fit(WorldBounds, 0.94, 0.94);
	}

	MapView MapModel::ViewHome() const
	{
		MapView V = ViewOfWorld();
		if (!WorldPtr) return V;
		const int RI = WorldPtr->FindRegion(WorldPtr->Home.Region);
		if (RI >= 0)
		{
			// the map opens on the home region: it fills most of the map, in the middle, so that the cards of its towns stand in the margins on both sides of it
			Bounds2 B;
			for (const Vec2& P : RegionQuads[static_cast<size_t>(RI)]) B.Add(P);
			V = Fit(B, HomeFill, HomeFill);
			Clamp(V);
			return V;
		}
		V.PixelsPerMetre *= WorldPtr->Home.Zoom;   // no home region: a little closer than the whole of India
		Clamp(V);
		return V;
	}

	MapView MapModel::ViewOfRegion(int RegionIndex) const
	{
		if (RegionIndex < 0 || RegionIndex >= static_cast<int>(RegionQuads.size())) return ViewOfWorld();
		Bounds2 B;
		for (const Vec2& P : RegionQuads[static_cast<size_t>(RegionIndex)]) B.Add(P);
		MapView V = Fit(B, 0.80, 0.84);
		Clamp(V);
		return V;
	}

	double MapModel::Zoom() const
	{
		return Current.PixelsPerMetre / ViewOfWorld().PixelsPerMetre;
	}

	bool MapModel::IsHome() const
	{
		const MapView H = ViewHome();
		return (H.Centre - Current.Centre).Size() * Current.PixelsPerMetre < 0.5 && std::fabs(H.PixelsPerMetre / Current.PixelsPerMetre - 1.0) < 1e-6;
	}

	void MapModel::ResetHome()
	{
		Progress = 1.0;
		bMoved = false;
		Current = GlideStart = GlideEnd = ViewHome();
	}

	void MapModel::SetView(const MapView& V)
	{
		Current = V;
		Clamp(Current);
		GlideStart = GlideEnd = Current;
		Progress = 1.0;
		bMoved = true;
	}

	void MapModel::GlideTo(const MapView& V, bool bAnimate)
	{
		MapView Target = V;
		Clamp(Target);
		bMoved = true;
		if (!bAnimate)
		{
			SetView(Target);
			return;
		}
		GlideStart = Current;
		GlideEnd = Target;
		ActiveDuration = GlideDuration;   // this glide keeps its time even when the setting changes while it runs
		Progress = 0.0;
	}

	void MapModel::Pan(const Vec2& DeltaPixels)
	{
		Progress = 1.0;   // the hand takes over from a glide: Current is where the view is now
		Current.Centre = Current.Centre + Vec2(-DeltaPixels.X / Current.PixelsPerMetre, DeltaPixels.Y / Current.PixelsPerMetre);
		Clamp(Current);
		GlideStart = GlideEnd = Current;
		bMoved = true;
	}

	void MapModel::ZoomAt(const Vec2& ScreenPoint, double Factor)
	{
		Progress = 1.0;
		const Vec2 Under = Current.ToPlane(ScreenPoint);
		Current.PixelsPerMetre *= Factor;
		const double MinScale = ViewOfWorld().PixelsPerMetre;
		Current.PixelsPerMetre = std::clamp(Current.PixelsPerMetre, MinScale, MinScale * MaxZoom);
		// the plane point that was under the mouse stays under it
		Current.Centre = Vec2(Under.X - (ScreenPoint.X - Current.ScreenCentre.X) / Current.PixelsPerMetre, Under.Y + (ScreenPoint.Y - Current.ScreenCentre.Y) / Current.PixelsPerMetre);
		Clamp(Current);
		GlideStart = GlideEnd = Current;
		bMoved = true;
	}

	void MapModel::Update(double DeltaSeconds)
	{
		if (Progress >= 1.0) return;
		Progress = std::min(1.0, Progress + DeltaSeconds / ActiveDuration);
		Current = Progress >= 1.0 ? GlideEnd : MapView::Blend(GlideStart, GlideEnd, ModelEase(Progress));
	}

	double MapModel::DetailAmount() const
	{
		const double T = std::clamp((Zoom() - 1.6) / (4.5 - 1.6), 0.0, 1.0);
		return ModelEase(T);
	}

	Bounds2 MapModel::VisiblePlane() const
	{
		Bounds2 B;
		B.Add(Current.ToPlane(RectMin));
		B.Add(Current.ToPlane(RectMin + RectSize));
		return B;
	}

	size_t MapModel::LevelFor(const MapRing& Ring) const
	{
		for (size_t L = Ring.Levels.size(); L-- > 1;)
			if (Ring.Levels[L].ToleranceM * Current.PixelsPerMetre <= 0.8) return L;
		return 0;
	}

	std::vector<PinCard> MapModel::LayoutPins() const
	{
		std::vector<PinCard> Out;
		if (!WorldPtr) return Out;
		const Vec2 RectMax = RectMin + RectSize;
		constexpr double Gap = 6.0, Lead = 18.0, Margin = 8.0;
		struct Item
		{
			int Area;
			Vec2 Dot;
			double WantedY;
		};
		std::vector<Item> Right, Left;
		// the towns of a region whose square is in view with room beside it: their cards stand in a column outside the square, so that the relief stays free
		std::vector<bool> Placed(AreaPoints.size(), false);
		for (size_t RI = 0; RI < RegionQuads.size(); ++RI)
		{
			Vec2 BoxMin(1e300, 1e300), BoxMax(-1e300, -1e300);
			for (const Vec2& Q : RegionQuads[RI])
			{
				const Vec2 P = Current.ToScreen(Q);
				BoxMin = Vec2(std::min(BoxMin.X, P.X), std::min(BoxMin.Y, P.Y));
				BoxMax = Vec2(std::max(BoxMax.X, P.X), std::max(BoxMax.Y, P.Y));
			}
			if (BoxMin.X < RectMin.X || BoxMax.X > RectMax.X || BoxMin.Y < RectMin.Y || BoxMax.Y > RectMax.Y) continue;   // the square is not all in view: no outside to speak of
			const double RoomRight = RectMax.X - Margin - (BoxMax.X + Lead), RoomLeft = (BoxMin.X - Lead) - (RectMin.X + Margin);
			if (RoomRight < CardSize.X && RoomLeft < CardSize.X) continue;
			const bool bRight = RoomRight >= CardSize.X;   // to the right when there is room (the towns of the home region lie in its south-east)
			std::vector<Item> Group;
			for (size_t I = 0; I < AreaPoints.size(); ++I)
			{
				if (!WorldPtr->Areas[I].bPin) continue;      // R1d: a variant of a pinned town's start has no pin of its own
				if (WorldPtr->FindRegion(WorldPtr->Areas[I].Region) != static_cast<int>(RI)) continue;
				const Vec2 Dot = Current.ToScreen(AreaPoints[I]);
				if (Dot.X <= BoxMin.X || Dot.X >= BoxMax.X || Dot.Y <= BoxMin.Y || Dot.Y >= BoxMax.Y) continue;
				Group.push_back(Item{ static_cast<int>(I), Dot, Dot.Y - CardSize.Y * 0.5 });
			}
			if (Group.empty()) continue;
			std::sort(Group.begin(), Group.end(), [](const Item& A, const Item& B) { return A.WantedY < B.WantedY; });
			std::vector<double> Y(Group.size());
			double Mean = 0.0;
			for (size_t K = 0; K < Group.size(); ++K)
			{
				Y[K] = K > 0 ? std::max(Group[K].WantedY, Y[K - 1] + CardSize.Y + Gap) : Group[K].WantedY;
				Mean += Y[K] - Group[K].WantedY;
			}
			const double Shift = -Mean / static_cast<double>(Group.size());
			for (double& V : Y) V += Shift;
			const double Over = (Y.back() + CardSize.Y) - (RectMax.Y - Margin);
			if (Over > 0.0) for (double& V : Y) V -= Over;
			const double Under = (RectMin.Y + Margin) - Y.front();
			if (Under > 0.0) for (double& V : Y) V += Under;
			const double ColumnX = bRight ? BoxMax.X + Lead : BoxMin.X - Lead - CardSize.X;
			for (size_t K = 0; K < Group.size(); ++K)
			{
				PinCard C;
				C.Area = Group[K].Area;
				C.Dot = Group[K].Dot;
				C.CardSize = CardSize;
				C.CardMin = Vec2(ColumnX, Y[K]);
				C.LeaderEnd = Vec2(bRight ? C.CardMin.X : C.CardMin.X + CardSize.X, Y[K] + CardSize.Y * 0.5);
				Out.push_back(C);
				Placed[static_cast<size_t>(Group[K].Area)] = true;
			}
		}
		for (size_t I = 0; I < AreaPoints.size(); ++I)
		{
			if (WorldPtr && !WorldPtr->Areas[I].bPin) continue;      // R1d
			if (Placed[I]) continue;
			const Vec2 Dot = Current.ToScreen(AreaPoints[I]);
			if (Dot.X < RectMin.X - 2.0 || Dot.X > RectMax.X + 2.0 || Dot.Y < RectMin.Y - 2.0 || Dot.Y > RectMax.Y + 2.0) continue;   // a pin whose town is off the map is not shown
			const bool bFitsRight = Dot.X + Lead + CardSize.X + Margin <= RectMax.X;
			const bool bFitsLeft = Dot.X - Lead - CardSize.X - Margin >= RectMin.X;
			Item It{ static_cast<int>(I), Dot, Dot.Y - CardSize.Y * 0.5 };
			(bFitsRight || !bFitsLeft ? Right : Left).push_back(It);
		}
		for (int Side = 0; Side < 2; ++Side)
		{
			std::vector<Item>& Group = Side == 0 ? Right : Left;
			std::sort(Group.begin(), Group.end(), [](const Item& A, const Item& B) { return A.WantedY < B.WantedY; });
			// push the cards down until they do not overlap, then move the whole stack so that the cards sit as close as possible to their dots, then keep it inside the rectangle
			std::vector<double> Y(Group.size());
			double Mean = 0.0;
			for (size_t K = 0; K < Group.size(); ++K)
			{
				Y[K] = K > 0 ? std::max(Group[K].WantedY, Y[K - 1] + CardSize.Y + Gap) : Group[K].WantedY;
				Mean += Y[K] - Group[K].WantedY;
			}
			if (Group.empty()) continue;
			const double Shift = -Mean / static_cast<double>(Group.size());
			for (double& V : Y) V += Shift;
			const double Bottom = Y.back() + CardSize.Y;
			const double Over = Bottom - (RectMax.Y - Margin);
			if (Over > 0.0)
				for (double& V : Y) V -= Over;
			const double Under = (RectMin.Y + Margin) - Y.front();
			if (Under > 0.0)
				for (double& V : Y) V += Under;
			// cards that were pushed against each other form a column: they share the x of the card that has to be farthest from its dot
			std::vector<double> X(Group.size());
			for (size_t K = 0; K < Group.size(); ++K) X[K] = Side == 0 ? Group[K].Dot.X + Lead : Group[K].Dot.X - Lead - CardSize.X;
			for (size_t First = 0; First < Group.size();)
			{
				size_t Last = First;
				while (Last + 1 < Group.size() && std::fabs(Y[Last + 1] - (Y[Last] + CardSize.Y + Gap)) < 1e-6) ++Last;
				double Shared = X[First];
				for (size_t K = First; K <= Last; ++K) Shared = Side == 0 ? std::max(Shared, X[K]) : std::min(Shared, X[K]);
				for (size_t K = First; K <= Last; ++K) X[K] = Shared;
				First = Last + 1;
			}
			for (size_t K = 0; K < Group.size(); ++K)
			{
				PinCard C;
				C.Area = Group[K].Area;
				C.Dot = Group[K].Dot;
				C.CardSize = CardSize;
				C.CardMin = Vec2(X[K], Y[K]);
				C.LeaderEnd = Vec2(Side == 0 ? C.CardMin.X : C.CardMin.X + CardSize.X, Y[K] + CardSize.Y * 0.5);
				Out.push_back(C);
			}
		}
		return Out;
	}

	Hit MapModel::HitTest(const Vec2& Screen) const
	{
		Hit H;
		if (!WorldPtr || IsGliding()) return H;
		const Vec2 RectMax = RectMin + RectSize;
		if (Screen.X < RectMin.X || Screen.X > RectMax.X || Screen.Y < RectMin.Y || Screen.Y > RectMax.Y) return H;
		const std::vector<PinCard> Pins = LayoutPins();
		double Best = DotHitRadiusPx;
		for (const PinCard& C : Pins)
		{
			const double D = (C.Dot - Screen).Size();
			if (D <= Best)
			{
				Best = D;
				H = Hit{ HitKind::Area, C.Area };
			}
		}
		if (H.Kind != HitKind::None) return H;
		for (const PinCard& C : Pins)
			if (Screen.X >= C.CardMin.X && Screen.X <= C.CardMin.X + C.CardSize.X && Screen.Y >= C.CardMin.Y && Screen.Y <= C.CardMin.Y + C.CardSize.Y) return Hit{ HitKind::Area, C.Area };
		double BestDist = 1e300;
		for (size_t I = 0; I < RegionQuads.size(); ++I)
		{
			std::vector<Vec2> Q(4);
			for (size_t K = 0; K < 4; ++K) Q[K] = Current.ToScreen(RegionQuads[I][K]);
			if (!PointInRing(Q, Screen)) continue;
			const double D = (Current.ToScreen(RegionCentres[I]) - Screen).Size();   // squares overlap at their edges: the nearest middle wins
			if (D < BestDist)
			{
				BestDist = D;
				H = Hit{ HitKind::Region, static_cast<int>(I) };
			}
		}
		return H;
	}
}
