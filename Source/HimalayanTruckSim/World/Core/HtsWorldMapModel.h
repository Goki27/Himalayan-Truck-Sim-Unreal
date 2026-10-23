// What the world map screen shows and where: the data projected to the plane of the map, the zoom between the whole of India and one region, and what lies under the mouse.
// No drawing and no Unreal types: the Slate widget (UI/HtsWorldMapWidget) paints what this model gives and forwards the mouse, the tests drive the model directly.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "World/Core/HtsWorldData.h"
#include "World/Core/HtsWorldGeo.h"

namespace HtsWorld
{
	enum class HitKind : uint8_t { None, Region, Area };

	struct Hit
	{
		HitKind Kind = HitKind::None;
		int Index = -1;   // region or start area index of the world
		bool operator==(const Hit& O) const { return Kind == O.Kind && Index == O.Index; }
		bool operator!=(const Hit& O) const { return !(*this == O); }
	};

	class MapModel
	{
	public:
		static constexpr double ZoomSeconds = 0.7;
		static constexpr double AreaHitRadiusPx = 16.0;

		/** Projects the outline, cities, regions and start areas (the world must outlive the model; call again when the outline was replaced). */
		void Init(const WorldMap& InWorld);
		const WorldMap& World() const { return *WorldPtr; }

		/** The pixel rectangle the map may use (the screen without the side panel). */
		void SetMapRect(const Vec2& Min, const Vec2& Size);

		/** -1 shows the whole of India, otherwise the region with this index; the view glides there (or jumps when not animated). */
		void ZoomTo(int RegionIndex, bool bAnimate = true);
		/** The region the view shows or is heading for, -1 for the whole of India. */
		int ZoomedRegion() const { return Target; }
		void Update(double DeltaSeconds);
		bool IsAnimating() const { return Progress < 1.0; }
		/** 0 = the whole of India .. 1 = a region fills the map (labels fade with it). */
		double RegionAmount() const;

		MapView View() const;
		MapView ViewOfWorld() const;
		MapView ViewOfRegion(int RegionIndex) const;
		Vec2 ToScreen(const LatLon& P) const { return View().ToScreen(WorldPtr->Projection.Forward(P)); }

		/** Who is under this pixel: a region square when the whole of India shows, a start area marker of the zoomed region when a region shows; nothing while the view glides. */
		Hit HitTest(const Vec2& Screen) const;

		// the data in plane metres (north up), for the painter
		std::vector<std::vector<Vec2>> OutlineRings;                // the outer ring of every polygon
		std::vector<std::vector<uint32_t>> OutlineTriangles;        // per polygon: corner indices of its fill (empty when the ring could not be triangulated)
		std::vector<std::array<Vec2, 4>> RegionQuads;
		std::vector<Vec2> RegionCentres, AreaPoints, CityPoints;
		std::vector<std::vector<Vec2>> GraticuleCoarse, GraticuleFine;   // lines of latitude and longitude (every 5 and every 1 degree)

	private:
		/** The view that puts the bounds into the map rectangle, using the given fractions of its width and height. */
		MapView Fit(const Bounds2& B, double FractionX, double FractionY) const;

		const WorldMap* WorldPtr = nullptr;
		Bounds2 WorldBounds;     // every projected point of the outline and every region square
		Vec2 RectMin = Vec2(0, 0), RectSize = Vec2(1280, 720);
		int Target = -1;
		double Progress = 1.0;   // 0..1 of the glide
		MapView FromView, ToView;
	};
}
