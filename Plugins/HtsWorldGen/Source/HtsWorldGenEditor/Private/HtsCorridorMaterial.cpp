#include "HtsCorridorMaterial.h"

#include "HtsGeoRef.h"
#include "HtsWorldGenCore.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Texture.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialExpressionUtils.h"
#include "FileHelpers.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"

const TCHAR* const HtsCorridorMaterial::ParentPath = TEXT("/Game/HimalayanTruckSim/Materials/Landscape/M_HTS_LandscapeAuto");
const TCHAR* const HtsCorridorMaterial::InstancePath = TEXT("/Game/HimalayanTruckSim/Materials/Landscape/MI_HTS_Landscape_Corridor");

namespace
{
	constexpr TCHAR MatNoTrees[] = TEXT("the corridor has no tree cover layer yet (the Kumaon biome data does not reach it): the forest floor comes back with that layer");
	constexpr TCHAR MatNoGround[] = TEXT("the Kumaon ground-use texture (road distance, farmland, built-up, bare) does not cover the corridor: off until a corridor layer exists");
	constexpr TCHAR MatMacro[] = TEXT("measured conversion: the parent's land-cover variation (two grass textures and a brightness by a Voronoi texture, 900 / 140 m tiles) is sized in Kumaon game metres at 1:19 (Data/Regions/regions.json h_scale 19); at 1:1 the same patches are 19 x larger (patches of a few hundred metres, not 20 m camo, 30 Oct). The Kumaon sizes themselves are design values; the surface texture tiles (grass, rock, 6-14 m) are real size and stay");
	constexpr TCHAR MatNoFarms[] = TEXT("no farmland data on the corridor: the parent's procedural field patches (Voronoi) are off, gone below all corridor ground (776 m and up), because they read as camo next to real photos (30 Oct); fields come back with a farmland layer (OSM landuse=farmland); FieldSlope* keep their sources for that day");

	struct FMatTex { const TCHAR* TexPath; const TCHAR* Param; };
	const FMatTex MatData[] = {
		{ TEXT("/Game/HimalayanTruckSim/Data/Kumaon/T_HTS_KumaonBiome"), TEXT("BiomeTex") },
		{ TEXT("/Game/HimalayanTruckSim/Data/Kumaon/T_HTS_KumaonGround"), TEXT("GroundTex") },
	};
}

const TArray<HtsCorridorMaterial::FParam>& HtsCorridorMaterial::Params()
{
	static const TArray<FParam> P = {
		{ TEXT("VerticalScale"), 1.0, TEXT("measured: the corridor is 1:1, world z is the EGM96 height in metres (Docs/ROAD_SOURCE_FORENSICS.md 9.1)") },
		{ TEXT("RockSlopeStart"), SlopeOf(35.0), TEXT("35 deg: soil-mantled hillslopes stop steepening near 35 deg and bedrock shows beyond (DiBiase et al. 2012, Earth Surf. Process. Landforms 37; Binnie et al. 2007)") },
		{ TEXT("RockSlopeFull"), SlopeOf(45.0), TEXT("45 deg: design value (full rock); risk: the 30 m DEM smooths cliffs, so steep rock is under-shown") },
		{ TEXT("RockUnderForest"), 0.0, MatNoTrees },
		{ TEXT("ForestFloorAmount"), 0.0, MatNoTrees },
		{ TEXT("ForestStartAltM"), 10000.0, MatNoTrees },
		{ TEXT("ForestFullAltM"), 11000.0, MatNoTrees },
		{ TEXT("CanopyNearM"), 1.0e6, MatNoTrees },
		{ TEXT("CanopyFarM"), 2.0e6, MatNoTrees },
		{ TEXT("FieldSlopeStart"), SlopeOf(15.0), TEXT("15 deg: mid-Himalayan farming lies below about 15 deg, 15-35 deg is unsuitable (Chen 2014, Proc. SPIE 9260); Uttarakhand terraces are 10 deg or less (Sen et al. 1997, Pranmati watershed)") },
		{ TEXT("FieldSlopeFull"), SlopeOf(25.0), TEXT("25 deg: design value (fields fully gone); risk: terraced hillsides read by their overall slope on the 4 m grid") },
		{ TEXT("FieldAltStartM"), -1000.0, MatNoFarms },
		{ TEXT("FieldAltFullM"), -999.0, MatNoFarms },
		{ TEXT("MacroTileM"), 900.0 * FHtsGeoRef().HScale, MatMacro },
		{ TEXT("Macro2TileM"), 140.0 * FHtsGeoRef().HScale, MatMacro },
		{ TEXT("FieldPatchM"), 150.0 * FHtsGeoRef().HScale, MatMacro },
		{ TEXT("FieldColorM"), 60.0 * FHtsGeoRef().HScale, MatMacro },
		{ TEXT("FieldWarpM"), 230.0 * FHtsGeoRef().HScale, MatMacro },
		{ TEXT("FieldWarpAmountM"), 160.0 * FHtsGeoRef().HScale, MatMacro },
		{ TEXT("SnowLineAltM"), 4300.0, TEXT("Kumaon value of the parent kept, design value; the corridor's highest ground is 2,191 m, so no base snow: winter snow belongs to the weather layer (MF_HTS_WeatherSurface)") },
		{ TEXT("SnowFullAltM"), 4900.0, TEXT("Kumaon value of the parent kept, design value (see SnowLineAltM)") },
		{ TEXT("VergeBareM"), -100.0, MatNoGround },
		{ TEXT("VergeGrassM"), -99.0, MatNoGround },
		{ TEXT("BuiltUpBare"), 0.0, MatNoGround },
	};
	return P;
}

bool HtsCorridorMaterial::ExposeDataTextures(UMaterial* M, int32& OutConverted, FString& OutError)
{
	OutConverted = 0;
	if (!M) { OutError = TEXT("no material"); return false; }
	const TArray<UMaterialExpression*> All(M->GetExpressions());
	for (const FMatTex& W : MatData)
	{
		bool bHave = false;
		for (UMaterialExpression* E : All) if (const UMaterialExpressionTextureSampleParameter2D* Pm = Cast<UMaterialExpressionTextureSampleParameter2D>(E)) bHave |= Pm->ParameterName == FName(W.Param);
		if (bHave) continue;
		UMaterialExpressionTextureSample* Old = nullptr;
		for (UMaterialExpression* E : All)
		{
			UMaterialExpressionTextureSample* T = Cast<UMaterialExpressionTextureSample>(E);
			if (!T || T->IsA<UMaterialExpressionTextureSampleParameter>() || !T->Texture || !T->Texture->GetPathName().StartsWith(W.TexPath)) continue;
			if (Old) { OutError = FString::Printf(TEXT("%s samples %s twice: not converted (the graph is not the one of ue_landscape_material.py)"), *M->GetPathName(), W.TexPath); return false; }
			Old = T;
		}
		if (!Old) { OutError = FString::Printf(TEXT("%s has no sample of %s and no parameter %s"), *M->GetPathName(), W.TexPath, W.Param); return false; }
		// the same texture, sampler and coordinates as a parameter; every input that read the old sample reads the new one (same output index)
		UMaterialExpressionTextureSampleParameter2D* New = NewObject<UMaterialExpressionTextureSampleParameter2D>(M, NAME_None, RF_Transactional);
		New->ParameterName = FName(W.Param);
		New->Group = FName(TEXT("Kumaon"));
		New->Texture = Old->Texture;
		New->SamplerType = Old->SamplerType;
		New->SamplerSource = Old->SamplerSource;
		New->Coordinates = Old->Coordinates;
		New->MaterialExpressionEditorX = Old->MaterialExpressionEditorX;
		New->MaterialExpressionEditorY = Old->MaterialExpressionEditorY;
		New->Material = M;
		New->UpdateParameterGuid(true, true);
		M->GetExpressionCollection().AddExpression(New);
		int32 Rewired = 0;
		for (UMaterialExpression* E : All)
		{
			if (!E || E == Old) continue;
			for (FExpressionInputIterator It{ E }; It; ++It) if (It.Input->Expression == Old) { It.Input->Expression = New; ++Rewired; }
		}
		M->GetExpressionCollection().RemoveExpression(Old);
		UE_LOG(LogHtsWorldGen, Log, TEXT("corridor material: %s sample -> texture parameter %s (%d inputs rewired)"), W.TexPath, W.Param, Rewired);
		++OutConverted;
	}
	if (OutConverted > 0) { M->PreEditChange(nullptr); M->PostEditChange(); M->MarkPackageDirty(); }
	return true;
}

bool HtsCorridorMaterial::Make(FString& OutReport, FString& OutError)
{
	UMaterial* M = LoadObject<UMaterial>(nullptr, *(FString(ParentPath) + TEXT(".") + FPackageName::GetShortName(ParentPath)));
	if (!M) { OutError = FString::Printf(TEXT("%s not found"), ParentPath); return false; }
	int32 Converted = 0;
	if (!ExposeDataTextures(M, Converted, OutError)) return false;
	TArray<UPackage*> Save;
	if (Converted > 0) Save.Add(M->GetOutermost());
	// every value must be a parameter of the parent: a renamed graph is caught here, not seen later as a grey landscape
	for (const FParam& Pm : Params())
	{
		float Def = 0.f;
		if (!M->GetScalarParameterDefaultValue(FHashedMaterialParameterInfo(FName(Pm.Name)), Def)) { OutError = FString::Printf(TEXT("%s has no scalar parameter %s"), ParentPath, Pm.Name); return false; }
	}
	// "no data" textures: zero in every channel (no cover, no road distance, no farmland, built-up or bare), made with the sRGB / compression / VT settings of the texture they
	// replace, so the parameter's sampler type accepts them (the engine's Black is sRGB colour: on these linear parameters the instance failed to compile and the corridor
	// landscape did not draw, frames of 30 Oct 17:33)
	TMap<FString, UTexture*> NoData;
	for (const FMatTex& W : MatData)
	{
		const UMaterialExpressionTextureSampleParameter2D* Pm = nullptr;
		for (UMaterialExpression* E : M->GetExpressions()) if (const UMaterialExpressionTextureSampleParameter2D* P2 = Cast<UMaterialExpressionTextureSampleParameter2D>(E)) if (P2->ParameterName == FName(W.Param)) Pm = P2;
		if (!Pm || !Pm->Texture) { OutError = FString::Printf(TEXT("%s has no texture parameter %s"), ParentPath, W.Param); return false; }
		const FString Name = FString(TEXT("T_HTS_NoData_")) + W.Param;
		const FString Path = FString(TEXT("/Game/HimalayanTruckSim/Materials/Landscape/")) + Name;
		UPackage* TPkg = CreatePackage(*Path);
		UTexture2D* T = LoadObject<UTexture2D>(nullptr, *(Path + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		const bool bNewT = T == nullptr;
		if (!T) T = NewObject<UTexture2D>(TPkg, *Name, RF_Public | RF_Standalone | RF_Transactional);
		T->PreEditChange(nullptr);
		TArray<uint8> Px; Px.Init(0, 4 * 4 * 4);
		T->Source.Init(4, 4, 1, 1, TSF_BGRA8, Px.GetData());
		T->SRGB = Pm->Texture->SRGB;
		T->CompressionSettings = Pm->Texture->CompressionSettings;
		T->VirtualTextureStreaming = Pm->Texture->VirtualTextureStreaming;
		T->PostEditChange();
		T->MarkPackageDirty();
		if (bNewT) FAssetRegistryModule::AssetCreated(T);
		const EMaterialSamplerType Want = Pm->SamplerType, Got = MaterialExpressionUtils::GetSamplerTypeForTexture(T);
		if (Want != Got) { OutError = FString::Printf(TEXT("%s: the no-data texture needs sampler type %d, it gives %d: not used"), W.Param, int32(Want), int32(Got)); return false; }
		NoData.Add(W.Param, T);
		const UTexture* EngineBlack = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/Black.Black"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		UE_LOG(LogHtsWorldGen, Log, TEXT("corridor material: %s sampler type %d (texture sRGB %d); the no-data texture gives %d; the engine's Black would give %d"), W.Param, int32(Want), Pm->Texture->SRGB ? 1 : 0, int32(Got),
			EngineBlack ? int32(MaterialExpressionUtils::GetSamplerTypeForTexture(EngineBlack)) : -1);
		Save.Add(TPkg);
	}
	const FString Short = FPackageName::GetShortName(InstancePath);
	UPackage* Pkg = CreatePackage(InstancePath);
	UMaterialInstanceConstant* MI = LoadObject<UMaterialInstanceConstant>(nullptr, *(FString(InstancePath) + TEXT(".") + Short), nullptr, LOAD_NoWarn | LOAD_Quiet);
	const bool bNew = MI == nullptr;
	if (bNew) MI = NewObject<UMaterialInstanceConstant>(Pkg, *Short, RF_Public | RF_Standalone | RF_Transactional);
	MI->SetParentEditorOnly(M);
	OutReport = FString::Printf(TEXT("parent %s (%d data samples made parameters now)\n"), ParentPath, Converted);
	for (const FParam& Pm : Params())
	{
		MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(FName(Pm.Name)), static_cast<float>(Pm.Value));
		OutReport += FString::Printf(TEXT("  %s = %g  (%s)\n"), Pm.Name, Pm.Value, Pm.Source);
	}
	for (const FMatTex& W : MatData)
	{
		MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(FName(W.Param)), NoData[W.Param]);
		OutReport += FString::Printf(TEXT("  %s = T_HTS_NoData_%s, zero in every channel  (%s)\n"), W.Param, W.Param, MatNoGround);
	}
	MI->PostEditChange();
	MI->MarkPackageDirty();
	if (bNew) FAssetRegistryModule::AssetCreated(MI);
	Save.Add(Pkg);
	if (!UEditorLoadingAndSavingUtils::SavePackages(Save, false)) { OutError = TEXT("saving the parent or the instance failed (see the log)"); return false; }
	OutReport += FString::Printf(TEXT("instance %s %s"), InstancePath, bNew ? TEXT("made") : TEXT("updated"));
	return true;
}
