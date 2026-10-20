// HtsMapBuildLibrary: editor commands the map pipeline (Tools/kumaon/*.py) calls from editor Python:
// unreal.HtsMapBuildLibrary.new_partitioned_map(...), create_landscape_from_raw(...).
#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "HtsMapBuildLibrary.generated.h"

class UMaterialInterface;

UCLASS()
class UHtsMapBuildLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Opens a new empty World Partition map and saves it at AssetPath (e.g. /Game/Maps/Kumaon). */
	UFUNCTION(BlueprintCallable, Category = "HTS|Map")
	static bool NewPartitionedMap(const FString& AssetPath);

	/** Creates a landscape in the open map from a raw little-endian uint16 heightmap (Size x Size, row 0 = -Y edge).
	 *  CornerLocation is vertex (0, 0) in cm; Scale is cm per quad (X, Y) and the height scale (Z, 100 = +-256 m).
	 *  Returns the landscape's path name, or an error text starting with "ERROR". */
	UFUNCTION(BlueprintCallable, Category = "HTS|Map")
	static FString CreateLandscapeFromRaw(const FString& RawFile, int32 Size, int32 QuadsPerSection, int32 SectionsPerComponent,
		FVector Scale, FVector CornerLocation, int32 GridSizeComponents, UMaterialInterface* Material);

	/** Spawns one AHtsRoad per road in the pipeline's kumaon_roads.json (game metres; x east, y south, z surface).
	 *  Existing AHtsRoad actors are removed first. Returns the number of roads, or -1 on error. */
	UFUNCTION(BlueprintCallable, Category = "HTS|Map")
	static int32 BuildRoadsFromJson(const FString& JsonFile, UMaterialInterface* RoadMaterial, UMaterialInterface* ShoulderMaterial);

	/** Builds the network as a RoadBuilder scene (plugin, MIT): one ARoadActor per road with corner points (RoadBuilder fits
	 *  arcs + spirals between them, radius <= MaxRadiusM) and height points from our profile, then junctions where 2+ roads
	 *  end at the same node. Styles: RoadBuilder URoadStyle assets for NH / SH / other roads.
	 *  CentreM / RadiusM limit the build to an area (RadiusM <= 0: everything). Returns roads built, -1 on error. */
	UFUNCTION(BlueprintCallable, Category = "HTS|Map")
	static int32 BuildRoadBuilderScene(const FString& JsonFile, UObject* StyleNH, UObject* StyleSH, UObject* StyleODR,
		FVector2D CentreM, float RadiusM, float CornerToleranceM, float MaxRadiusM, bool bJunctions);

	/** RoadBuilder scene from kumaon_strokes.json (through roads + branch connections, Tools/kumaon/build_strokes.py):
	 *  branches are connected to their through road (ConnectTo), and RoadBuilder builds every junction itself on Rebuild
	 *  (connections and crossings). Strokes shorter than MinLengthM are skipped. Returns roads built, -1 on error. */
	UFUNCTION(BlueprintCallable, Category = "HTS|Map")
	static int32 BuildRoadBuilderStrokes(const FString& JsonFile, UObject* StyleNH, UObject* StyleSH, UObject* StyleODR,
		FVector2D CentreM, float RadiusM, float CornerToleranceM, float MaxRadiusM, float MinLengthM);

	/** Writes every RoadBuilder road in the open map (through roads and junction links) as its final 3D centre line and
	 *  both edges (metres, game axes) to JsonOut, so the terrain can be carved to the road RoadBuilder actually built. */
	UFUNCTION(BlueprintCallable, Category = "HTS|Map")
	static int32 ExportRoadBuilderScene(const FString& JsonOut);

	/** One line per lane of a RoadBuilder URoadStyle: side, type, width (cm), lane shape, marking. */
	UFUNCTION(BlueprintCallable, Category = "HTS|Map")
	static FString DescribeRoadStyle(UObject* Style);

	/** Rebuilds a URoadStyle's lanes symmetrically: LanesPerSide driving lanes of DrivingWidthCm, then one shoulder of
	 *  ShoulderWidthCm (0 = none) on each side. Shapes / markings default to the style's current first lane of that type. */
	UFUNCTION(BlueprintCallable, Category = "HTS|Map")
	static bool ConfigureRoadStyle(UObject* Style, int32 LanesPerSide, float DrivingWidthCm, float ShoulderWidthCm,
		UObject* DrivingShape, UObject* ShoulderShape);

	/** Sets the surface material (the Up-aligned cross sections) of a RoadBuilder ULaneShape and its UV scale. */
	UFUNCTION(BlueprintCallable, Category = "HTS|Map")
	static bool SetLaneShapeMaterial(UObject* LaneShape, UMaterialInterface* Material, FVector2D UVScale);

	/** Lane markings of a URoadStyle: CentreMark on the centre line (nullptr + bClearCentre = no centre line, IRC for
	 *  roads under 5.5 m), EdgeMark on the outer boundary of the outermost driving lane each side (solid white edge). */
	UFUNCTION(BlueprintCallable, Category = "HTS|Map")
	static bool SetRoadStyleMarkings(UObject* Style, UObject* CentreMark, UObject* EdgeMark, bool bClearCentre, bool bClearEdge);

	/** Spawns instanced meshes from a JSON {meshName: [[x, y, z, yawDeg], ...]} (game metres). Meshes are loaded from
	 *  MeshFolder/<meshName>. One actor with a hierarchical instanced component per mesh per CellSizeM cell (streams with
	 *  World Partition), labelled and foldered under Folder; earlier actors in that folder are removed first. */
	UFUNCTION(BlueprintCallable, Category = "HTS|Map")
	static int32 SpawnInstancedFromJson(const FString& JsonFile, const FString& MeshFolder, const FString& Folder, float CellSizeM,
		float CullStartM, float CullEndM);

	/** Like SpawnInstancedFromJson, but ONE actor per cell with one hierarchical instanced component per mesh (road signs: 271 meshes, a few hundred cells: the actor count is the
	 *  number of cells, not meshes x cells). Earlier actors in Folder are removed first. Returns the number of instances, or -1 on error. */
	UFUNCTION(BlueprintCallable, Category = "HTS|Map")
	static int32 SpawnInstancedPerCell(const FString& JsonFile, const FString& MeshFolder, const FString& Folder, float CellSizeM, float CullStartM, float CullEndM);

	/** Spawns one Water-plugin river (AWaterBodyRiver) per spline in kumaon_rivers.json ({rivers: [{name, width, pts: [[x, y, z,
	 *  widthM], ...]}]}, game metres). The water brush is kept off the landscape (the pipeline carves the beds). Earlier rivers
	 *  in Folder are removed first. Returns the number of rivers, or -1 on error. */
	UFUNCTION(BlueprintCallable, Category = "HTS|Map")
	static int32 SpawnRiversFromJson(const FString& JsonFile, float DepthM, float VelocityMps, const FString& Folder);

	/** Re-marks the roads RoadBuilder has already built, in place (IRC): roads whose driving lanes are all at least
	 *  MinLaneWidthForCentreCm wide get CentreMark on the centre line and EdgeMark on both carriageway edges; narrower
	 *  (single-lane) roads get no marks. Junction links are left alone. Returns the number of roads touched. */
	UFUNCTION(BlueprintCallable, Category = "HTS|Map")
	static int32 ApplyRoadMarkings(UObject* CentreMark, UObject* EdgeMark, float MinLaneWidthForCentreCm);

	/** Spawns one Water-plugin lake (AWaterBodyLake, closed spline at the water level) per polygon in kumaon_lakes.json
	 *  ({lakes: [{name, z, depth, pts: [[x, y], ...]}]}, game metres). Water brush off; earlier lakes in Folder removed. */
	UFUNCTION(BlueprintCallable, Category = "HTS|Map")
	static int32 SpawnLakesFromJson(const FString& JsonFile, const FString& Folder);
};
