#include "HtsCarver.h"
#include "HtsFuelStations.h"
#include "HtsRoadBuild.h"
#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenCore.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

/**
 * -Task=BuildFuelStations -Pois=<Data/Raw/osm/region/pois.json> -Kit=<Data/Fuel/fuel_kit.json> -Roads=<kumaon_roads_prepared.json> -Base=<kumaon_base_z.npy> -Out=<Data/Generated/region>
 *                         (-Regions=<regions.json> -Region=<id> | -Lat0= -Lon0=)
 * One station of the fuel station kit beside the road at every amenity=fuel node of the OSM extract that lies inside the landscape: Out/fuel_stations.json (the records: position, variant, bays,
 * price multiplier; the editor tool ImportFuelStations places the kit from them, the economy and the UI read them) and Out/fuel_pads.json (the flat discs of the pads in the schema of
 * landmark_placements.json: the carve stage flattens them, the forest stage keeps them free). Run it BEFORE the carve stage and again whenever the roads change: a pad must not cover a road.
 * Exit 3 for a bad input, 5 when a site had to be left out (the log says why; the others are written).
 */
namespace
{
	int32 BuildFuelStationsMain(const FString& Params)
	{
		FString Pois, Kit, Roads, Base, Out, RegionsFile, Region;
		double Lat0 = 0.0, Lon0 = 0.0;
		FParse::Value(*Params, TEXT("Pois="), Pois);
		FParse::Value(*Params, TEXT("Kit="), Kit);
		FParse::Value(*Params, TEXT("Roads="), Roads);
		FParse::Value(*Params, TEXT("Base="), Base);
		FParse::Value(*Params, TEXT("Out="), Out);
		FParse::Value(*Params, TEXT("Regions="), RegionsFile);
		FParse::Value(*Params, TEXT("Region="), Region);
		const bool bFrame = FParse::Value(*Params, TEXT("Lat0="), Lat0) && FParse::Value(*Params, TEXT("Lon0="), Lon0);
		if (Pois.IsEmpty() || Kit.IsEmpty() || Roads.IsEmpty() || Base.IsEmpty() || Out.IsEmpty() || (!bFrame && (RegionsFile.IsEmpty() || Region.IsEmpty())))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=BuildFuelStations -Pois=<pois.json> -Kit=<fuel_kit.json> -Roads=<prepared roads> -Base=<kumaon_base_z.npy> -Out=<folder> (-Regions=<regions.json> -Region=<id> | -Lat0= -Lon0=)"));
			return 2;
		}
		FString Err;
		FHtsGeoRef Geo;
		if (bFrame) { Geo.Lat0 = Lat0; Geo.Lon0 = Lon0; }
		else if (!HtsRoadBuild::LoadRegionCentre(RegionsFile, Region, Geo.Lat0, Geo.Lon0, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("fuel stations: %s"), *Err); return 3; }
		Geo.Update();
		TArray<FHtsFuelSite> Sites;
		FHtsFuelKit KitData;
		TArray<float> Z;
		FHtsRoadNetwork Net;
		TArray<FHtsFuelStation> Placed;
		TArray<FString> Log;
		int32 Outside = 0;
		if (!FHtsFuel::LoadSites(Pois, Geo, Sites, Outside, Err) || !FHtsFuel::LoadKit(Kit, KitData, Err) || !FHtsCarver::LoadNpyFloat32(Base, Geo.LandscapeVerts, Z, Err) || !Net.LoadJson(Roads, Err)
			|| !FHtsFuel::Place(Sites, KitData, Net, Geo, Z, Placed, Log, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("fuel stations: %s"), *Err); return 3; }
		int32 Left = 0;
		for (const FString& L : Log) { UE_LOG(LogHtsWorldGen, Log, TEXT("fuel stations: %s"), *L); if (L.Contains(TEXT("left out"))) ++Left; }
		if (!FHtsFuel::SaveStations(Placed, Out / TEXT("fuel_stations.json"), Err) || !FHtsFuel::SavePads(Placed, Out / TEXT("fuel_pads.json"), Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("fuel stations: %s"), *Err); return 3; }
		UE_LOG(LogHtsWorldGen, Log, TEXT("fuel stations: %d fuel nodes inside the landscape (%d outside), %d stations placed, %d left out; written to %s"), Sites.Num(), Outside, Placed.Num(), Left, *Out);
		return Left ? 5 : 0;
	}

	FHtsCommandRegistrar GBuildFuelStations(TEXT("BuildFuelStations"), &BuildFuelStationsMain);
}
