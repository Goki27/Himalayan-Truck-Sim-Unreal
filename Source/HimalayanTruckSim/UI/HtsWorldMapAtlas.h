// The baked atlas files of the world map screen, loaded once into what the Slate painter draws: the relief of a region as one texture (hill shade, height colours, rivers: Data/Ui/atlas_<region>.bin) and its main roads as lines
// in the plane of the map (Data/Ui/atlas_roads_<region>.json). Both are cut from the real data by Tests/UiCore Debug_BuildAtlas; a region without the files is drawn flat, nothing breaks.
#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "UObject/StrongObjectPtr.h"
#include "UI/Core/HtsUiAtlas.h"
#include "World/Core/HtsWorldData.h"

class UTexture2D;

struct FHtsAtlasRoad
{
	int32 Cls = 2;               // 0 trunk road (NH) .. 2 secondary
	TArray<FVector2f> Plane;     // plane metres of the map projection
	FBox2f Box;
};

struct FHtsAtlasRegion
{
	FString RegionId;
	HtsUi::Atlas::ReliefData Relief;
	TStrongObjectPtr<UTexture2D> Texture;
	FSlateBrush Brush;
	TArray<FHtsAtlasRoad> Roads;
	bool HasRelief() const { return Texture.IsValid(); }
};

class FHtsAtlas
{
public:
	static FHtsAtlas& Get();
	/** Loads the files of every region of the world once (the game thread); a second call does nothing. */
	void Ensure(const HtsWorld::WorldMap& World);
	const FHtsAtlasRegion* Find(const FString& RegionId) const;
	/** The relief of one region without the world map (the job board needs only the picture); loads it once, nullptr when the file is missing. Roads are not read. */
	const FHtsAtlasRegion* LoadRelief(const FString& RegionId);

private:
	TArray<TUniquePtr<FHtsAtlasRegion>> Regions;
	bool bLoaded = false;
};
