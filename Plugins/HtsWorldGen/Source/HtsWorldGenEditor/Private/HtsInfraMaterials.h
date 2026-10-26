#pragma once

#include "CoreMinimal.h"

/**
 * The materials of the toll plaza kit and the train station kit (Tools/blender/hts_infra.py names them in the FBX slots), made in C++ so the FBX import finds them by name in the mesh folder and keeps them:
 *   M_HTS_Infra_Concrete / Paint / Metal / Stone / Roof / Rubber   texture set T_HTS_Infra_<Set>_A (albedo, sRGB) x the vertex colour, _N (normal, DirectX), _ORM (occlusion, roughness, metallic) in TextureFolder
 *   M_HTS_Infra_Glass_Clear                                       translucent, opacity 0.25
 *   M_HTS_Infra_Lamp_Red / Green / Amber / White                  emissive (ScalarParameter Strength, default 4: the game switches a lamp by a dynamic instance)
 *   M_HTS_Infra_Display                                           blank: TextureParameter Display x ScalarParameter Brightness (default 0): the game puts the toll rates or the station name there
 *   M_HTS_Sign_White / M_HTS_Sign_Black                           flat lettering colours of the sign kit glyph meshes
 * The textures of the sets are set to what they hold (normal map, mask, no sRGB) here, after the texture import. Docs/TOLL_AND_STATION.md.
 */
namespace HtsInfraMaterials
{
	/** The names of every material, in creation order. */
	const TArray<FString>& Names();
	/** The texture sets (Concrete, Paint, Metal, Stone, Roof, Rubber). */
	const TArray<FString>& Sets();

	struct FResult
	{
		int32 Created = 0, Kept = 0, Textures = 0;
		TArray<FString> Messages;
	};

	/** Makes (or with bReplace remakes) the materials in the content folder Dest (/Game/...). Existing ones are kept otherwise. Every texture of every set must exist in TextureFolder first: all input is checked
	 *  before the first asset is made. Saves the packages (bSave; the tests keep everything in memory). False and Err when an input is wrong. */
	bool Make(const FString& Dest, const FString& TextureFolder, bool bReplace, FResult& Out, FString& Err, bool bSave = true);

	/** The LOD group of a kit mesh by its size: NAME_None for a piece under 60 triangles (nothing to reduce), "SmallProp" up to 6 m, "LargeProp" above: the engine builds the LODs of the group (the FBX of the kits carries LOD0 only). */
	FName LodGroupFor(double MaxDimM, int32 Tris);
	/** Sets the LOD group of every static mesh of the content folder (and its sub folders) that LodGroupFor says so, saves the packages. Counts in Out.Created (changed) and Out.Kept (already right). */
	bool SetLodGroups(const FString& Folder, FResult& Out, FString& Err, bool bSave = true);
}
