#include "World/Core/HtsWorldData.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <set>

#include "World/Core/HtsWorldJson.h"
#include "World/Core/HtsWorldProgress.h"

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

		/** The box (longitude, latitude) of the outer rings: enough for "this looks like India". */
		Bounds2 DataLonLatBox(const std::vector<Polygon>& Polys)
		{
			Bounds2 B;
			for (const Polygon& P : Polys)
				for (const LatLon& L : P.Outer) B.Add(Vec2(L.Lon, L.Lat));
			return B;
		}
	}

	int WorldMap::FindRegion(std::string_view Id) const
	{
		for (size_t I = 0; I < Regions.size(); ++I)
			if (Regions[I].Id == Id) return static_cast<int>(I);
		return -1;
	}

	RegionFrame WorldMap::FrameOf(const StartArea& A) const
	{
		const int RI = FindRegion(A.Region);
		RegionFrame F = RI >= 0 ? Regions[static_cast<size_t>(RI)].Frame : RegionFrame{};
		if (A.HScale > 0.0) F.HScale = A.HScale;
		if (A.VScale > 0.0) F.VScale = A.VScale;
		if (A.FrameLat != 0.0 || A.FrameLon != 0.0) { F.Lat0 = A.FrameLat; F.Lon0 = A.FrameLon; }
		return F;
	}

	int WorldMap::FindArea(std::string_view Id) const
	{
		for (size_t I = 0; I < Areas.size(); ++I)
			if (Areas[I].Id == Id) return static_cast<int>(I);
		return -1;
	}

	std::string WorldMap::LevelOf(std::string_view AreaId) const
	{
		const int I = FindArea(AreaId);
		if (I < 0) return {};
		const StartArea& A = Areas[static_cast<size_t>(I)];
		if (!A.Map.empty()) return A.Map;
		const int R = FindRegion(A.Region);
		return R >= 0 ? Regions[static_cast<size_t>(R)].Map : std::string();
	}

	int WorldMap::RegionOfLevel(std::string_view Package, std::string_view SelectedArea) const
	{
		if (Package.empty()) return -1;
		const int S = FindArea(SelectedArea);
		const StartArea* Own = S >= 0 && !Areas[static_cast<size_t>(S)].Map.empty() ? &Areas[static_cast<size_t>(S)] : nullptr;
		for (size_t I = 0; I < Regions.size(); ++I)
		{
			const std::string& Level = Own && Own->Region == Regions[I].Id ? Own->Map : Regions[I].Map;
			if (Package == Level) return static_cast<int>(I);
		}
		return -1;
	}

	bool WorldMap::LastPositionFits(const ProgressState& P) const
	{
		const int S = FindArea(P.SelectedStart);
		return P.bHasLastPosition && P.LastLevel == (S >= 0 ? Areas[static_cast<size_t>(S)].Map : std::string());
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
		const double HalfExtentM = Root.NumberOr("half_extent_m", 8128.0 * HScale);      // R1: the region square's real half extent; the 1:19 files have none (8128 game m x 19)
		if (const Json* P = Root.Find("projection"))
			Out.Projection = Lcc(P->NumberOr("lat0", 24.0), P->NumberOr("lon0", 80.0), P->NumberOr("lat1", 12.472955), P->NumberOr("lat2", 35.172805));

		const Json* OutlineJ = Root.Find("outline");
		if (!OutlineJ || !OutlineJ->IsObject() || OutlineJ->StringOr("file").empty()) Problems.push_back("outline.file is missing (the GeoJSON with India and its neighbours)");
		else
		{
			Out.OutlineSource = OutlineJ->StringOr("source");
			Out.OutlineFile = OutlineJ->StringOr("file");
			Out.OutlineCountry = OutlineJ->StringOr("country", "India");
			Out.OutlineCredit = OutlineJ->StringOr("credit");
			if (const Json* N = OutlineJ->Find("neighbours"))
				for (const Json& Name : N->Items)
					if (Name.IsString()) Out.NeighbourNames.push_back(Name.Text);
		}
		if (const Json* Credits = Root.Find("credits"))
			for (const Json& C : Credits->Items)
				if (C.IsString()) Out.Credits.push_back(C.Text);
		if (const Json* Home = Root.Find("home"))
		{
			Out.Home.Region = Home->StringOr("region");
			Out.Home.Zoom = Home->NumberOr("zoom", 1.0);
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
				Item.Frame = RegionFrame{ Centre.Lat, Centre.Lon, HScale, VScale, HalfExtentM };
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
				Item.Drive = A.StringOr("drive");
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
				Item.HScale = A.NumberOr("h_scale", 0.0);
				Item.VScale = A.NumberOr("v_scale", 0.0);
				Item.bPin = A.BoolOr("pin", true);
				Item.Map = A.StringOr("map");
				Item.FrameLat = A.NumberOr("frame_lat", 0.0);
				Item.FrameLon = A.NumberOr("frame_lon", 0.0);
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

	bool LoadGeoJsonCountries(std::string_view Text, const std::vector<std::string>& Names, std::vector<CountryPolygons>& Out, std::string& Error)
	{
		Out.clear();
		Json Root;
		std::string ParseError;
		if (!ParseJson(Text, Root, ParseError))
		{
			Error = "GeoJSON: " + ParseError;
			return false;
		}
		const Json* Features = Root.Find("features");
		if (Root.StringOr("type") != "FeatureCollection" || !Features)
		{
			Error = "GeoJSON: not a FeatureCollection (the countries file of Natural Earth)";
			return false;
		}
		for (const std::string& Name : Names)
		{
			CountryPolygons Country;
			Country.Name = Name;
			bool bFound = false;
			for (const Json& F : Features->Items)
			{
				const Json* Props = F.Find("properties");
				if (!Props || !Props->IsObject()) continue;
				std::string Admin = Props->StringOr("ADMIN");
				if (Admin.empty()) Admin = Props->StringOr("NAME");
				if (Admin != Name) continue;
				bFound = true;
				const Json* G = F.Find("geometry");
				if (G && !DataReadGeometry(*G, Country.Polys))
				{
					Out.clear();
					Error = "GeoJSON: a polygon of " + Name + " cannot be read";
					return false;
				}
			}
			if (!bFound || Country.Polys.empty())
			{
				Out.clear();
				Error = "GeoJSON: no polygon of " + Name + " found (a feature whose ADMIN is " + Name + ")";
				return false;
			}
			Out.push_back(std::move(Country));
		}
		return true;
	}

	bool LoadOutline(WorldMap& World, std::string_view GeoJsonText, std::string& Error)
	{
		std::vector<std::string> Names;
		Names.push_back(World.OutlineCountry);
		for (const std::string& N : World.NeighbourNames) Names.push_back(N);
		std::vector<CountryPolygons> Countries;
		if (!LoadGeoJsonCountries(GeoJsonText, Names, Countries, Error)) return false;
		// a cheap plausibility check: the outline of India lies between 6 and 38 N and 67 and 98 E and spans more than 20 degrees each way
		const Bounds2 B = DataLonLatBox(Countries[0].Polys);
		if (!B.Valid() || B.Min.Y < 5.0 || B.Max.Y > 39.0 || B.Min.X < 66.0 || B.Max.X > 99.0 || B.Size().X < 20.0 || B.Size().Y < 20.0)
		{
			Error = "GeoJSON: the outline does not look like India (latitude 6-38 N, longitude 67-98 E)";
			return false;
		}
		World.Outline = std::move(Countries[0].Polys);
		World.Neighbours.assign(std::make_move_iterator(Countries.begin() + 1), std::make_move_iterator(Countries.end()));
		return true;
	}

	std::vector<std::string> ValidateOutline(const WorldMap& W)
	{
		std::vector<std::string> P;
		if (W.Outline.empty()) P.push_back("the outline has no polygon");
		auto CheckPolys = [&P](const std::vector<Polygon>& Polys, const std::string& Who)
		{
			for (const Polygon& Poly : Polys)
			{
				if (Poly.Outer.size() < 3) P.push_back(Who + ": a polygon has fewer than three points");
				for (const LatLon& L : Poly.Outer)
					if (!(L.Lat >= -90.0 && L.Lat <= 90.0 && L.Lon >= -180.0 && L.Lon <= 180.0)) { P.push_back(Who + ": a point is outside the globe"); break; }
			}
		};
		CheckPolys(W.Outline, W.OutlineCountry);
		for (const CountryPolygons& C : W.Neighbours) CheckPolys(C.Polys, C.Name);
		return P;
	}

	std::vector<std::string> ValidateWorldMap(const WorldMap& W)
	{
		std::vector<std::string> P;
		std::set<std::string> Seen;
		if (W.OutlineFile.empty()) P.push_back("outline.file is empty");
		if (!W.Home.Region.empty() && W.FindRegion(W.Home.Region) < 0) P.push_back("home names the unknown region " + W.Home.Region);
		if (!(W.Home.Zoom >= 1.0 && W.Home.Zoom <= 20.0)) P.push_back("home.zoom must be between 1 (all of India) and 20");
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
			if (!A.Map.empty() && A.Map.rfind("/Game/", 0) != 0) P.push_back("start area " + A.Id + ": map must be a /Game/ level package");
			const int RI = W.FindRegion(A.Region);
			if (RI < 0)
			{
				P.push_back("start area " + A.Id + ": unknown region " + A.Region);
				continue;
			}
			const RegionFrame F = W.FrameOf(A);
			if (!F.Contains(A.X, A.Y)) P.push_back("start area " + A.Id + ": the spot lies outside the square of region " + A.Region);
			const Vec2 Pin = F.ToGame(A.Pos);
			if (!F.Contains(Pin.X, Pin.Y)) P.push_back("start area " + A.Id + ": the town lies outside the square of region " + A.Region);
			const double Km = DistanceKm(A.Pos, F.ToLatLon(A.X, A.Y));
			if (Km > MaxSpawnFromPinKm) P.push_back("start area " + A.Id + ": the spot is " + std::to_string(static_cast<int>(Km)) + " km from its town (at most " + std::to_string(static_cast<int>(MaxSpawnFromPinKm)) + ")");
		}
		return P;
	}
}
