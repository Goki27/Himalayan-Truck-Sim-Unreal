#include "World/Core/HtsWorldData.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "World/Core/HtsWorldJson.h"

namespace HtsWorld
{
	namespace
	{
		std::string DataJoin(const std::vector<std::string>& Lines)
		{
			std::string S;
			for (const std::string& L : Lines)
			{
				if (!S.empty()) S += '\n';
				S += L;
			}
			return S;
		}

		bool DataReadLatLon(const Json* J, LatLon& Out)
		{
			if (!J || !J->IsObject()) return false;
			const Json* La = J->Find("lat");
			const Json* Lo = J->Find("lon");
			if (!La || !Lo || !La->IsNumber() || !Lo->IsNumber()) return false;
			Out = LatLon{ La->Number, Lo->Number };
			return true;
		}

		/** A ring of GeoJSON positions [lon, lat(, altitude)]. */
		bool DataReadRing(const Json& A, Ring& Out)
		{
			if (!A.IsArray()) return false;
			Out.clear();
			Out.reserve(A.Items.size());
			for (const Json& P : A.Items)
			{
				if (!P.IsArray() || P.Numbers.size() < 2) return false;
				Out.push_back(LatLon{ P.Numbers[1], P.Numbers[0] });
			}
			return true;
		}

		/** A GeoJSON Polygon: the array of its rings, the first is the outer one. */
		bool DataReadPolygon(const Json& Rings, Polygon& Out)
		{
			if (!Rings.IsArray() || Rings.Items.empty()) return false;
			if (!DataReadRing(Rings.Items[0], Out.Outer)) return false;
			for (size_t I = 1; I < Rings.Items.size(); ++I)
			{
				Ring Hole;
				if (!DataReadRing(Rings.Items[I], Hole)) return false;
				Out.Holes.push_back(std::move(Hole));
			}
			return true;
		}

		/** Appends the polygons of a GeoJSON geometry (Polygon or MultiPolygon); other kinds are ignored. False when a polygon cannot be read. */
		bool DataReadGeometry(const Json& Geometry, std::vector<Polygon>& Out)
		{
			const std::string Type = Geometry.StringOr("type");
			const Json* Coords = Geometry.Find("coordinates");
			if (!Coords) return Type != "Polygon" && Type != "MultiPolygon";
			if (Type == "Polygon")
			{
				Polygon P;
				if (!DataReadPolygon(*Coords, P)) return false;
				Out.push_back(std::move(P));
			}
			else if (Type == "MultiPolygon")
			{
				for (const Json& Member : Coords->Items)
				{
					Polygon P;
					if (!DataReadPolygon(Member, P)) return false;
					Out.push_back(std::move(P));
				}
			}
			return true;
		}

		bool DataIsIndia(const Json& Feature)
		{
			const Json* Props = Feature.Find("properties");
			if (!Props || !Props->IsObject()) return false;
			return Props->StringOr("ADM0_A3") == "IND" || Props->StringOr("ISO_A3") == "IND";
		}
	}

	int WorldMap::FindRegion(std::string_view Id) const
	{
		for (size_t I = 0; I < Regions.size(); ++I)
			if (Regions[I].Id == Id) return static_cast<int>(I);
		return -1;
	}

	int WorldMap::FindArea(std::string_view Id) const
	{
		for (size_t I = 0; I < Areas.size(); ++I)
			if (Areas[I].Id == Id) return static_cast<int>(I);
		return -1;
	}

	bool LoadWorldMap(std::string_view Text, WorldMap& Out, std::string& Error)
	{
		Out = WorldMap();
		Json Root;
		std::string ParseError;
		if (!ParseJson(Text, Root, ParseError))
		{
			Error = "world_map.json: " + ParseError;
			return false;
		}
		std::vector<std::string> Problems;
		if (!Root.IsObject()) Problems.push_back("the file is not a JSON object");
		if (Root.NumberOr("version", 0) != 1) Problems.push_back("version must be 1");

		const double HScale = Root.NumberOr("h_scale", 19.0);
		const double VScale = Root.NumberOr("v_scale", 10.0);
		if (const Json* P = Root.Find("projection"))
			Out.Projection = Lcc(P->NumberOr("lat0", 24.0), P->NumberOr("lon0", 80.0), P->NumberOr("lat1", 12.472955), P->NumberOr("lat2", 35.172805));

		const Json* OutlineJ = Root.Find("outline");
		if (!OutlineJ || !OutlineJ->IsObject()) Problems.push_back("outline is missing");
		else
		{
			Out.OutlineSource = OutlineJ->StringOr("source", "PLACEHOLDER");
			Out.OutlineFile = OutlineJ->StringOr("file");
			Out.bPlaceholderOutline = Out.OutlineSource == "PLACEHOLDER";
			const Json* Rings = OutlineJ->Find("polygons");
			if (!Rings || !Rings->IsArray()) Problems.push_back("outline.polygons is missing");
			else
				for (const Json& R : Rings->Items)
				{
					Polygon P;
					if (!DataReadRing(R, P.Outer)) Problems.push_back("outline.polygons holds something that is not a ring of [lon, lat]");
					else Out.Outline.push_back(std::move(P));
				}
		}

		if (const Json* Cities = Root.Find("cities"))
			for (const Json& C : Cities->Items)
			{
				City Item;
				Item.Name = C.StringOr("name");
				if (!DataReadLatLon(&C, Item.Pos)) Problems.push_back("city " + Item.Name + ": lat / lon missing");
				Item.Population = static_cast<int>(C.NumberOr("population", 0));
				Item.Tier = static_cast<int>(C.NumberOr("tier", 1));
				Out.Cities.push_back(std::move(Item));
			}

		if (const Json* Regions = Root.Find("regions"))
			for (const Json& R : Regions->Items)
			{
				Region Item;
				Item.Id = R.StringOr("id");
				Item.Name = R.StringOr("name");
				Item.Blurb = R.StringOr("blurb");
				Item.Map = R.StringOr("map");
				Item.Unlock = R.StringOr("unlock");
				Item.bPlayable = R.BoolOr("playable", false);
				LatLon Centre;
				if (!DataReadLatLon(R.Find("center"), Centre)) Problems.push_back("region " + Item.Id + ": center missing");
				Item.Frame = RegionFrame{ Centre.Lat, Centre.Lon, HScale, VScale };
				const Json* Corners = R.Find("corners");
				if (!Corners || Corners->Items.size() != 4) Problems.push_back("region " + Item.Id + ": corners must hold four points");
				else
					for (size_t I = 0; I < 4; ++I)
						if (!DataReadLatLon(&Corners->Items[I], Item.Corners[I])) Problems.push_back("region " + Item.Id + ": a corner without lat / lon");
				Out.Regions.push_back(std::move(Item));
			}

		if (const Json* Areas = Root.Find("start_areas"))
			for (const Json& A : Areas->Items)
			{
				StartArea Item;
				Item.Id = A.StringOr("id");
				Item.Name = A.StringOr("name");
				Item.Blurb = A.StringOr("blurb");
				Item.Region = A.StringOr("region");
				Item.Unlock = A.StringOr("unlock");
				Item.Pos = LatLon{ A.NumberOr("lat", 0.0), A.NumberOr("lon", 0.0) };
				Item.X = A.NumberOr("x", 0.0);
				Item.Y = A.NumberOr("y", 0.0);
				Item.Z = A.NumberOr("z", 0.0);
				Item.YawDeg = A.NumberOr("yaw", 0.0);
				Item.RoadUid = static_cast<int64_t>(A.NumberOr("road_uid", -1.0));
				Item.RoadClass = A.StringOr("road_class");
				Item.RoadRef = A.StringOr("road_ref");
				Item.Network = A.StringOr("network");
				Item.Spot = A.StringOr("spot", "flat");
				Out.Areas.push_back(std::move(Item));
			}

		for (const std::string& P : ValidateWorldMap(Out)) Problems.push_back(P);
		if (!Problems.empty())
		{
			Error = "world_map.json:\n" + DataJoin(Problems);
			return false;
		}
		return true;
	}

	bool LoadGeoJsonOutline(std::string_view Text, std::vector<Polygon>& Out, std::string& Error)
	{
		Out.clear();
		Json Root;
		std::string ParseError;
		if (!ParseJson(Text, Root, ParseError))
		{
			Error = "GeoJSON: " + ParseError;
			return false;
		}
		const std::string Type = Root.StringOr("type");
		bool bOk = true;
		if (Type == "FeatureCollection")
		{
			const Json* Features = Root.Find("features");
			if (Features)
				for (const Json& F : Features->Items)
					if (DataIsIndia(F))
					{
						const Json* G = F.Find("geometry");
						if (G) bOk = DataReadGeometry(*G, Out) && bOk;
					}
		}
		else if (Type == "Feature")
		{
			if (const Json* G = Root.Find("geometry")) bOk = DataReadGeometry(*G, Out);
		}
		else bOk = DataReadGeometry(Root, Out);

		if (!bOk)
		{
			Out.clear();
			Error = "GeoJSON: a polygon of the outline cannot be read";
			return false;
		}
		if (Out.empty())
		{
			Error = "GeoJSON: no polygon of India found (a feature with ADM0_A3 or ISO_A3 IND)";
			return false;
		}
		return true;
	}

	bool ApplyOutlineFile(WorldMap& World, std::string_view GeoJsonText, std::string& Error)
	{
		std::vector<Polygon> Polys;
		if (!LoadGeoJsonOutline(GeoJsonText, Polys, Error)) return false;
		// a cheap plausibility check: the outline of India lies between 6 and 38 N and 67 and 98 E and the biggest piece is large
		Bounds2 B;
		for (const Polygon& P : Polys)
			for (const LatLon& L : P.Outer) B.Add(Vec2(L.Lon, L.Lat));
		if (!B.Valid() || B.Min.Y < 5.0 || B.Max.Y > 39.0 || B.Min.X < 66.0 || B.Max.X > 99.0 || B.Size().X < 20.0 || B.Size().Y < 20.0)
		{
			Error = "GeoJSON: the outline does not look like India (latitude 6-38 N, longitude 67-98 E)";
			return false;
		}
		World.Outline = std::move(Polys);
		World.bPlaceholderOutline = false;
		World.OutlineSource = "GeoJSON " + World.OutlineFile;
		return true;
	}

	std::vector<std::string> ValidateWorldMap(const WorldMap& W)
	{
		std::vector<std::string> P;
		std::set<std::string> Seen;
		if (W.Outline.empty()) P.push_back("the outline has no polygon");
		for (const Polygon& Poly : W.Outline)
		{
			if (Poly.Outer.size() < 3) P.push_back("an outline polygon has fewer than three points");
			for (const LatLon& L : Poly.Outer)
				if (!(L.Lat >= -90.0 && L.Lat <= 90.0 && L.Lon >= -180.0 && L.Lon <= 180.0)) { P.push_back("an outline point is outside the globe"); break; }
		}
		for (const City& C : W.Cities)
		{
			if (C.Name.empty()) P.push_back("a city has no name");
			if (!(C.Pos.Lat >= -90.0 && C.Pos.Lat <= 90.0 && C.Pos.Lon >= -180.0 && C.Pos.Lon <= 180.0)) P.push_back("city " + C.Name + " is outside the globe");
		}
		for (const Region& R : W.Regions)
		{
			if (R.Id.empty()) P.push_back("a region has no id");
			else if (!Seen.insert(R.Id).second) P.push_back("id " + R.Id + " is used twice (region and area ids share one list: the progress remembers them together)");
			if (R.Unlock.empty()) P.push_back("region " + R.Id + " has no unlock rule (use \"open\" for none)");
			const std::array<LatLon, 4> Want = R.Frame.Corners();
			for (size_t I = 0; I < 4; ++I)
				if (std::fabs(Want[I].Lat - R.Corners[I].Lat) > 1e-4 || std::fabs(Want[I].Lon - R.Corners[I].Lon) > 1e-4)
				{
					P.push_back("region " + R.Id + ": the corners do not match its centre and scales (Tests print the right ones: Debug_PrintRegions)");
					break;
				}
		}
		for (const StartArea& A : W.Areas)
		{
			if (A.Id.empty()) P.push_back("a start area has no id");
			else if (!Seen.insert(A.Id).second) P.push_back("id " + A.Id + " is used twice (region and area ids share one list: the progress remembers them together)");
			if (A.Unlock.empty()) P.push_back("start area " + A.Id + " has no unlock rule (use \"open\" for none)");
			const int RI = W.FindRegion(A.Region);
			if (RI < 0)
			{
				P.push_back("start area " + A.Id + ": unknown region " + A.Region);
				continue;
			}
			const RegionFrame& F = W.Regions[static_cast<size_t>(RI)].Frame;
			if (!F.Contains(A.X, A.Y)) P.push_back("start area " + A.Id + " lies outside the square of region " + A.Region);
			const LatLon Ll = F.ToLatLon(A.X, A.Y);
			if (std::fabs(Ll.Lat - A.Pos.Lat) > 2e-6 || std::fabs(Ll.Lon - A.Pos.Lon) > 2e-6) P.push_back("start area " + A.Id + ": lat / lon do not match its game x / y");
		}
		return P;
	}
}
