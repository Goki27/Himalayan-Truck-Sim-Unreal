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
	}

	void MapModel::Init(const WorldMap& InWorld)
	{
		WorldPtr = &InWorld;
		OutlineRings.clear();
		OutlineTriangles.clear();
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
			std::vector<Vec2> R;
			R.reserve(P.Outer.size());
			for (const LatLon& L : P.Outer)
			{
				R.push_back(Proj.Forward(L));
				WorldBounds.Add(R.back());
			}
			OutlineTriangles.push_back(Triangulate(R));
			OutlineRings.push_back(std::move(R));
		}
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

		Target = -1;
		Progress = 1.0;
		FromView = ToView = ViewOfWorld();
	}

	void MapModel::SetMapRect(const Vec2& Min, const Vec2& Size)
	{
		RectMin = Min;
		RectSize = Size;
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

	MapView MapModel::ViewOfWorld() const
	{
		return Fit(WorldBounds, 0.94, 0.94);
	}

	MapView MapModel::ViewOfRegion(int RegionIndex) const
	{
		if (RegionIndex < 0 || RegionIndex >= static_cast<int>(RegionQuads.size())) return ViewOfWorld();
		Bounds2 B;
		for (const Vec2& P : RegionQuads[static_cast<size_t>(RegionIndex)]) B.Add(P);
		return Fit(B, 0.80, 0.84);
	}

	void MapModel::ZoomTo(int RegionIndex, bool bAnimate)
	{
		if (!WorldPtr) return;
		if (RegionIndex < 0 || RegionIndex >= static_cast<int>(WorldPtr->Regions.size())) RegionIndex = -1;
		if (RegionIndex == Target && Progress >= 1.0) return;
		FromView = View();
		Target = RegionIndex;
		ToView = RegionIndex >= 0 ? ViewOfRegion(RegionIndex) : ViewOfWorld();
		Progress = bAnimate ? 0.0 : 1.0;
	}

	void MapModel::Update(double DeltaSeconds)
	{
		if (Progress < 1.0) Progress = std::min(1.0, Progress + DeltaSeconds / ZoomSeconds);
	}

	double MapModel::RegionAmount() const
	{
		const double E = Progress >= 1.0 ? 1.0 : ModelEase(Progress);
		return Target >= 0 ? E : 1.0 - E;
	}

	MapView MapModel::View() const
	{
		if (Progress >= 1.0) return Target >= 0 ? ViewOfRegion(Target) : ViewOfWorld();
		return MapView::Blend(FromView, ToView, ModelEase(Progress));
	}

	Hit MapModel::HitTest(const Vec2& Screen) const
	{
		Hit H;
		if (!WorldPtr || IsAnimating()) return H;
		const MapView V = View();
		if (Target >= 0)
		{
			double Best = AreaHitRadiusPx;
			for (size_t I = 0; I < WorldPtr->Areas.size(); ++I)
			{
				if (WorldPtr->FindRegion(WorldPtr->Areas[I].Region) != Target) continue;
				const double D = (V.ToScreen(AreaPoints[I]) - Screen).Size();
				if (D <= Best)
				{
					Best = D;
					H = Hit{ HitKind::Area, static_cast<int>(I) };
				}
			}
			return H;
		}
		double BestDist = 1e300;
		for (size_t I = 0; I < RegionQuads.size(); ++I)
		{
			std::vector<Vec2> Q(4);
			for (size_t K = 0; K < 4; ++K) Q[K] = V.ToScreen(RegionQuads[I][K]);
			if (!PointInRing(Q, Screen)) continue;
			const double D = (V.ToScreen(RegionCentres[I]) - Screen).Size();   // squares overlap at their edges: the nearest centre wins
			if (D < BestDist)
			{
				BestDist = D;
				H = Hit{ HitKind::Region, static_cast<int>(I) };
			}
		}
		return H;
	}
}
