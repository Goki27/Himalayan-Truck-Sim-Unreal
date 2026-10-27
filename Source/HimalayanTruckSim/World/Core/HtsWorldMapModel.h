// What the world map screen shows and where: the outline of India and its neighbours at several levels of detail, the free camera (home view, pan, zoom around the mouse, gliding), the pins of the start areas
// with their cards, and what lies under the mouse. No drawing and no Unreal types: the Slate widget (UI/HtsWorldMapWidget) paints what this model gives and forwards the mouse, the tests drive the model directly.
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

	/** One outer ring of the outline (a polygon of India or of a neighbour) at several levels of detail. */
	struct MapRing
	{
		struct Level
		{
			double ToleranceM = 0.0;          // how far the simplified line may stray from the data (plane metres); 0 = the data itself
			std::vector<Vec2> Points;         // plane metres
			std::vector<uint32_t> Triangles;  // the fill: corner indices, three per triangle (empty when the ring could not be triangulated)
		};
		int Neighbour = -1;                   // -1 = India, else the index into WorldMap::Neighbours
		Bounds2 Box;                          // plane metres
		std::vector<Level> Levels;            // 0 = the data itself, then coarser
	};

	/** The pin of a start area on the screen: the dot on the town, the card with its name and what you drive, and where the line from the dot meets the card. */
	struct PinCard
	{
		int Area = -1;
		Vec2 Dot;
		Vec2 CardMin;
		Vec2 CardSize;
		Vec2 LeaderEnd;
	};

	class MapModel
	{
	public:
		static constexpr double GlideSeconds = 0.7;
		static constexpr double DotHitRadiusPx = 11.0;
		static constexpr double MaxZoom = 40.0;   // times the view of the whole of India
		static constexpr double HomeFill = 0.74;  // the home region fills this much of the map when the map opens (its start towns are then well apart)

		/** Projects the outline, cities, regions and start areas and opens the home view (the world must outlive the model; call again when the outline was loaded). */
		void Init(const WorldMap& InWorld);
		const WorldMap& World() const { return *WorldPtr; }

		/** The pixel rectangle the map may use (the screen without the side panel). */
		void SetMapRect(const Vec2& Min, const Vec2& Size);
		/** The size of a pin card in pixels (the painter measures its fonts). */
		void SetCardSize(const Vec2& Size) { CardSize = Size; }

		// ---- the camera
		MapView View() const { return Current; }
		/** The whole of India in the map rectangle. */
		MapView ViewOfWorld() const;
		/** The view the map opens with: the start areas of the home region in the middle, Home.Zoom times closer than the whole of India (India stays in view and the map can be moved). */
		MapView ViewHome() const;
		MapView ViewOfRegion(int RegionIndex) const;
		/** How many times closer than the whole of India: 1 = the whole of India. */
		double Zoom() const;
		bool IsHome() const;
		/** Opens the home view as if nobody had touched the map (a change of the map rectangle then opens it again the same way). */
		void ResetHome();
		/** Jumps to a view (kept inside the limits). */
		void SetView(const MapView& V);
		/** Glides to a view in GlideSeconds (or jumps when not animated). */
		void GlideTo(const MapView& V, bool bAnimate = true);
		/** Drag: the map follows the mouse by this many pixels. Cancels a glide. */
		void Pan(const Vec2& DeltaPixels);
		/** Wheel: zooms by Factor with the point under the mouse staying where it is. Cancels a glide. */
		void ZoomAt(const Vec2& ScreenPoint, double Factor);
		void Update(double DeltaSeconds);
		bool IsGliding() const { return Progress < 1.0; }
		/** How long the next glides take (the opening zoom of the atlas is slower than a click); a value that is not positive gives the default GlideSeconds. */
		void SetGlideDuration(double Seconds) { GlideDuration = Seconds > 0.05 ? Seconds : GlideSeconds; }
		/** 0 = far out .. 1 = close: small cities appear and the fine grid fades in with it. */
		double DetailAmount() const;

		Vec2 ToScreen(const LatLon& P) const { return Current.ToScreen(WorldPtr->Projection.Forward(P)); }
		/** The plane rectangle (metres) the map rectangle shows now. */
		Bounds2 VisiblePlane() const;
		/** The level of detail of a ring for the current zoom: the coarsest whose error stays under a pixel. */
		size_t LevelFor(const MapRing& Ring) const;

		// ---- the pins
		/** The pins of the start areas that are in view, cards laid out so that none overlaps another (the cards of a cluster of towns fan out with a line to each dot). */
		std::vector<PinCard> LayoutPins() const;
		/** Who is under this pixel: a pin (its dot or its card) first, else a region square (the nearest middle where squares overlap). */
		Hit HitTest(const Vec2& Screen) const;

		// ---- the data in plane metres (north up), for the painter
		std::vector<MapRing> Rings;                                    // India first, then the neighbours
		std::vector<std::array<Vec2, 4>> RegionQuads;
		std::vector<Vec2> RegionCentres, AreaPoints, CityPoints;
		std::vector<std::vector<Vec2>> GraticuleCoarse, GraticuleFine; // lines of latitude and longitude (every 5 and every 1 degree)

	private:
		MapView Fit(const Bounds2& B, double FractionX, double FractionY) const;
		void Clamp(MapView& V) const;

		const WorldMap* WorldPtr = nullptr;
		Bounds2 WorldBounds;     // India and every region square, plane metres
		Vec2 RectMin = Vec2(0, 0), RectSize = Vec2(1280, 720);
		Vec2 CardSize = Vec2(260, 58);
		MapView Current, GlideStart, GlideEnd;
		double Progress = 1.0;
		double GlideDuration = GlideSeconds;    // for the next glide
		double ActiveDuration = GlideSeconds;   // of the glide that runs
		bool bMoved = false;     // the player has moved the camera: a change of the map rectangle keeps the view instead of opening the home view again
	};
}
