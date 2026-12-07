#include "HtsCorridorMaterial.h"

#include "HtsGeoRef.h"
#include "HtsAlbedo.h"
#include "HtsWorldGenCore.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Texture.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialExpressionUtils.h"
#include "FileHelpers.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionMin.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Math/Float16.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"

const TCHAR* const HtsCorridorMaterial::ParentPath = TEXT("/Game/HimalayanTruckSim/Materials/Landscape/M_HTS_LandscapeAuto");
const TCHAR* const HtsCorridorMaterial::InstancePath = TEXT("/Game/HimalayanTruckSim/Materials/Landscape/MI_HTS_Landscape_Corridor");

namespace
{
	constexpr double MatGroundSpecularMax = 0.08;
	constexpr TCHAR MatForest[] = TEXT("design value: the parent's (Kumaon) figure; where the trees stand comes from the tree-cover layer (-Task=CorridorForest, ESA WorldCover 10 m 2021), not from an altitude belt");
	constexpr TCHAR MatCanopy[] = TEXT("design value (7 Dec 2026): the canopy colour takes over from 120 to 450 m; at the parent's 350 / 1000 the forest hills without trees read as brown earth (A/B at the Kosi hairpin)");
	constexpr TCHAR MatNoGround[] = TEXT("the data textures: zero until CreateCorridorLevel sets the build's ground-use layer (T_<map>_GroundUse: road distance, bare faces) and its square (DataOffsetM / DataSizeM) on the instance; the Kumaon textures never cover the corridor");
	constexpr TCHAR MatMacro[] = TEXT("measured conversion: the parent's land-cover variation (two grass textures and a brightness by a Voronoi texture, 900 / 140 m tiles) is sized in Kumaon game metres at 1:19 (Data/Regions/regions.json h_scale 19); at 1:1 the same patches are 19 x larger (patches of a few hundred metres, not 20 m camo, 30 Oct). The Kumaon sizes themselves are design values; the surface texture tiles (grass, rock, 6-14 m) are real size and stay");
	constexpr TCHAR MatNoFarms[] = TEXT("no farmland data on the corridor: the parent's procedural field patches (Voronoi) are off, gone below all corridor ground (776 m and up), because they read as camo next to real photos (30 Oct); fields come back with a farmland layer (OSM landuse=farmland); FieldSlope* keep their sources for that day");

	struct FMatTex { const TCHAR* TexPath; const TCHAR* Param; };
	const FMatTex MatData[] = {
		{ TEXT("/Game/HimalayanTruckSim/Data/Kumaon/T_HTS_KumaonBiome"), TEXT("BiomeTex") },
		{ TEXT("/Game/HimalayanTruckSim/Data/Kumaon/T_HTS_KumaonGround"), TEXT("GroundTex") },
	};
}

static int32 GSeason = 2;      // G6: the season the sim renders (0..3, -Season=); declared before Make(), which writes it to the instance, and read by SetAlbedo for the target

const TArray<HtsCorridorMaterial::FParam>& HtsCorridorMaterial::Params()
{
	static const TArray<FParam> P = {
		{ TEXT("VerticalScale"), 1.0, TEXT("measured: the corridor is 1:1, world z is the EGM96 height in metres (Docs/ROAD_SOURCE_FORENSICS.md 9.1)") },
		{ TEXT("RockSlopeStart"), SlopeOf(35.0), TEXT("35 deg: soil-mantled hillslopes stop steepening near 35 deg and bedrock shows beyond (DiBiase et al. 2012, Earth Surf. Process. Landforms 37; Binnie et al. 2007)") },
		{ TEXT("RockSlopeFull"), SlopeOf(45.0), TEXT("45 deg: design value (full rock); risk: the 30 m DEM smooths cliffs, so steep rock is under-shown") },
		{ TEXT("RockUnderForest"), 0.85, MatForest },
		{ TEXT("ForestFloorAmount"), 0.95, MatForest },
		{ TEXT("ForestStartAltM"), 10000.0, MatForest },
		{ TEXT("ForestFullAltM"), 11000.0, MatForest },
		{ TEXT("CanopyNearM"), 120.0, MatCanopy },
		{ TEXT("CanopyFarM"), 450.0, MatCanopy },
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
		{ TEXT("VergeBareM"), 2.5, TEXT("bare (no grass) to 2.5 m beyond the carriageway edge: the formation band is the shoulder (0.9 / 1.25 / 0.5 m, HtsCorridorRoads::RdsShoulderM) + the lined drain 0.6 m = 1.5-1.85 m, plus 0.65 m for the bilinear read of the 4 m texel (K30 margin); design value: grass stops at the drain") },
		{ TEXT("VergeGrassM"), 4.0, TEXT("full grass from 4 m beyond the carriageway edge: producer rule R8 (nothing solid within 4 m of the road); the fade 2.5-4 m is a design value") },
		{ TEXT("BuiltUpBare"), 0.0, MatNoGround },
		{ TEXT("GroundSpecularMax"), MatGroundSpecularMax, TEXT("design value (7 Dec 2026, no published per-ground figure found): the engine's 0.5 (F0 4 %) let the sun glancing off distant hills wash the olive ground to cream (A/B with ShowFlag.Specular 0); 0.08 kept over 0.2 in frames at the toll plaza") },
		{ TEXT("Season"), 2.0, TEXT("the season the sim renders, 0 pre-monsoon (Apr-Jun) / 1 monsoon (Jul-Sep) / 2 post-monsoon (Oct-Nov) / 3 winter (Dec-Mar), the head's four of 31 Oct; 2 = the default date 14 October 12:00 (HtsEnvState.cpp); -Season=<n> overrides; the parent carries the parameter unconnected until the per-season tints exist (the follow-up), the instance's grass tints aim at the season's measured target (ROAD_SOURCE_FORENSICS 9.29)") },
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

bool HtsCorridorMaterial::CapGroundSpecular(UMaterial* M, bool& bOutAdded, FString& OutError)
{
	bOutAdded = false;
	if (!M) { OutError = TEXT("no material"); return false; }
	const FName CapName(TEXT("GroundSpecularMax"));
	for (UMaterialExpression* E : M->GetExpressions()) if (const UMaterialExpressionScalarParameter* Have = Cast<UMaterialExpressionScalarParameter>(E)) if (Have->ParameterName == CapName) return true;
	FExpressionInput* Pin = M->GetExpressionInputForProperty(MP_Specular);
	if (!Pin) { OutError = TEXT("the material has no specular input"); return false; }
	UMaterialExpressionScalarParameter* Cap = NewObject<UMaterialExpressionScalarParameter>(M, NAME_None, RF_Transactional);
	Cap->ParameterName = CapName;
	Cap->Group = FName(TEXT("Corridor"));
	Cap->DefaultValue = 1.f;      // uncapped: every other user of the parent looks as before
	Cap->UpdateParameterGuid(true, true);
	UMaterialExpressionMin* Min = NewObject<UMaterialExpressionMin>(M, NAME_None, RF_Transactional);
	if (Pin->Expression) Min->A = *Pin; else Min->ConstA = 0.5f;      // the weather function's output (water F0 where wet) stays the source
	Min->B.Connect(0, Cap);
	for (UMaterialExpression* E : { static_cast<UMaterialExpression*>(Cap), static_cast<UMaterialExpression*>(Min) })
	{
		E->Material = M;
		M->GetExpressionCollection().AddExpression(E);
	}
	Pin->Connect(0, Min);
	bOutAdded = true;
	return true;
}

bool HtsCorridorMaterial::SetGroundShine(float Max, FString& OutReport, FString& OutError)
{
	UMaterial* M = LoadObject<UMaterial>(nullptr, *(FString(ParentPath) + TEXT(".") + FPackageName::GetShortName(ParentPath)));
	UMaterialInstanceConstant* MI = LoadObject<UMaterialInstanceConstant>(nullptr, *(FString(InstancePath) + TEXT(".") + FPackageName::GetShortName(InstancePath)));
	if (!M || !MI) { OutError = TEXT("the parent or the corridor instance does not load (-Task=CorridorMaterial first)"); return false; }
	bool bAdded = false;
	if (!CapGroundSpecular(M, bAdded, OutError)) return false;
	TArray<UPackage*> Save;
	if (bAdded) { M->PreEditChange(nullptr); M->PostEditChange(); M->MarkPackageDirty(); Save.Add(M->GetOutermost()); }
	const float Value = (Max >= 0.f && Max <= 1.f) ? Max : float(MatGroundSpecularMax);
	MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(FName(TEXT("GroundSpecularMax"))), Value);
	MI->PostEditChange();
	MI->MarkPackageDirty();
	Save.Add(MI->GetOutermost());
	if (!UEditorLoadingAndSavingUtils::SavePackages(Save, false)) { OutError = TEXT("saving the parent or the instance failed (see the log)"); return false; }
	OutReport = FString::Printf(TEXT("GroundSpecularMax = %g on %s (cap %s the parent)"), Value, InstancePath, bAdded ? TEXT("added to") : TEXT("already on"));
	return true;
}

bool HtsCorridorMaterial::Make(FString& OutReport, FString& OutError)
{
	UMaterial* M = LoadObject<UMaterial>(nullptr, *(FString(ParentPath) + TEXT(".") + FPackageName::GetShortName(ParentPath)));
	if (!M) { OutError = FString::Printf(TEXT("%s not found"), ParentPath); return false; }
	int32 Converted = 0;
	if (!ExposeDataTextures(M, Converted, OutError)) return false;
	bool bCapped = false;
	if (!CapGroundSpecular(M, bCapped, OutError)) return false;
	if (bCapped) { M->PreEditChange(nullptr); M->PostEditChange(); M->MarkPackageDirty(); }
	TArray<UPackage*> Save;
	if (Converted > 0 || bCapped) Save.Add(M->GetOutermost());
	bool bSeasonOnParent = true;
	// every value must be a parameter of the parent: a renamed graph is caught here, not seen later as a grey landscape
	for (const FParam& Pm : Params())
	{
		float Def = 0.f;
		if (!M->GetScalarParameterDefaultValue(FHashedMaterialParameterInfo(FName(Pm.Name)), Def))
		{
			// G9: the Season parameter reaches the shared parent only with the regenerate the head deferred (after the Kumaon restore + trial); until then it is noted, not fatal
			if (FCString::Strcmp(Pm.Name, TEXT("Season")) == 0) { bSeasonOnParent = false; OutReport += FString::Printf(TEXT("  Season: the parent has no such parameter yet (the regenerate is deferred): the instance's value is not set\n")); continue; }
			OutError = FString::Printf(TEXT("%s has no scalar parameter %s"), ParentPath, Pm.Name); return false;
		}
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
		if (!bSeasonOnParent && FCString::Strcmp(Pm.Name, TEXT("Season")) == 0) continue;
		MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(FName(Pm.Name)), static_cast<float>(Pm.Value));
		OutReport += FString::Printf(TEXT("  %s = %g  (%s)\n"), Pm.Name, Pm.Value, Pm.Source);
	}
	for (const FMatTex& W : MatData)
	{
		// G5c (look16, 31 Oct 08:33): a material run AFTER the level had set the build's ground-use texture wiped it back to no-data, so the grass layer collapsed to bare ground and the
		// tints could change nothing; a real texture already on the instance (CreateCorridorLevel's T_<map>_GroundUse) is kept
		UTexture* Cur = nullptr;
		if (!bNew && MI->GetTextureParameterValue(FHashedMaterialParameterInfo(FName(W.Param)), Cur) && Cur && Cur != NoData[W.Param] && !Cur->GetName().StartsWith(TEXT("T_HTS_NoData")))
		{
			OutReport += FString::Printf(TEXT("  %s kept: %s (set by the level step)\n"), W.Param, *Cur->GetPathName());
			continue;
		}
		MI->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(FName(W.Param)), NoData[W.Param]);
		OutReport += FString::Printf(TEXT("  %s = T_HTS_NoData_%s, zero in every channel  (%s)\n"), W.Param, W.Param, MatNoGround);
	}
	// the ground's albedo: measured from the texture sources, the tints set to sourced values (the open ground read near white under overcast light, sky 31 Oct)
	if (!SetAlbedo(M, MI, OutReport, OutError)) return false;
	if (bSeasonOnParent) MI->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(FName(TEXT("Season"))), float(GSeason));      // G6: the season the sim renders (the parent carries the parameter unconnected until the switch exists)
	MI->PostEditChange();
	MI->MarkPackageDirty();
	if (bNew) FAssetRegistryModule::AssetCreated(MI);
	Save.Add(Pkg);
	if (!UEditorLoadingAndSavingUtils::SavePackages(Save, false)) { OutError = TEXT("saving the parent or the instance failed (see the log)"); return false; }
	OutReport += FString::Printf(TEXT("instance %s %s"), InstancePath, bNew ? TEXT("made") : TEXT("updated"));
	return true;
}

// ---- albedo of the corridor's ground (head, 31 Oct: the corridor's open ground read near white under overcast light) -------------------------------------------------------------------------------
// Sky's method (claude_temp/sky_p5/ALBEDO_REPORT.md): the linear mean of each base-colour texture (sRGB decoded per texel) times the tints of the graph = the surface's base colour, its
// Rec.709 luminance Y is the albedo the lighting sees. Measured here from the texture sources in the editor, then the instance's tints are set so that each surface lands on a sourced value.
namespace
{
	struct FMatSurface { const TCHAR* Name; const TCHAR* TexPath; const TCHAR* TintParam; };
	// the parent's textures (Tools/kumaon/ue_landscape_material.py, dict T) and the tint parameter that multiplies each
	const FMatSurface MatSurfaces[] = {
		{ TEXT("grass A (Iceland)"), TEXT("/Game/ThirdParty/Iceland_Environment/Textures/T_Iceland_Grass/T_Iceland_Grass_BaseColor"), TEXT("GrassTint") },
		{ TEXT("grass B (STF)"), TEXT("/Game/ThirdParty/STF/Pack03-LandscapePro/Environment/Landscape/Landscape/T_ground_grass_01_diffuse"), TEXT("Grass2Tint") },
		{ TEXT("dirt (STF)"), TEXT("/Game/ThirdParty/STF/Pack03-LandscapePro/Environment/Landscape/Landscape/T_ground_dirt_01_diffuse"), TEXT("DirtTint") },
		{ TEXT("rock (STF)"), TEXT("/Game/ThirdParty/STF/Pack03-LandscapePro/Environment/Landscape/Landscape/T_ground_rock_01_diffuse"), TEXT("RockTint") },
	};
	constexpr TCHAR MatMacroTex[] = TEXT("/Game/ThirdParty/Iceland_Environment/Textures/T_Voronoi_Perturbed_4k");     // mr / mr2: the brightness tint lerp(MacroDark, MacroBright, mr) and the grass A / B mix by mr2
	// targets (albedo = Rec.709 Y of the linear base colour)
	constexpr double MatGrassTargetY = 0.21;      // Oke, T. R. (1987) Boundary Layer Climates, 2nd ed., Table 1.1: grass long (1 m) 0.16, short (0.02 m) 0.26; the middle
	constexpr double MatSoilTargetY = 0.20;       // Oke 1987 Table 1.1: soils from dark wet 0.05 to light dry 0.40; 0.20 = a dry light-brown hill soil, design value inside the range (head: soil about 0.15-0.25)
	// G4 (31 Oct 2026): the ground's VISIBLE-band target, measured in CC Kumaon road photographs with measure_basecolor.ps1 (linear, sRGB decoded): wm_bageshwar_kanda_road_01.jpg (Wikimedia Commons,
	// CC BY-SA 4.0, 24 Nov 2019): the sunlit verge straw mix r 0.48 g 0.34 b 0.18, the pine canopy green r 0.34 g 0.41 b 0.26, the sunlit asphalt Y 0.109; the sim's default date is 14 October
	// (HtsEnvState.cpp), between the green and the straw season, so the target chromaticity is the midpoint (design value) and the luminance 0.12 is anchored on aged asphalt 0.12 (inside Oke
	// 1987 Table 1.1's asphalt 0.05-0.20) = the verge at 1.0-1.8 x the asphalt as measured. A BaseColor buffer is visible-band: Oke's broadband grass 0.16-0.26 includes the near-infrared.
	constexpr double MatGroundVisY = 0.12;
	const FVector3d MatGroundChroma(0.41, 0.375, 0.22);
	constexpr double MatTintMinK = 0.5, MatTintMaxK = 3.0;      // design: a channel is never moved beyond x 3 or under x 0.5 by one read; a clamp is reported
	const TCHAR* const MatGroundSource = TEXT("midpoint of the straw verge and the pine green measured in wm_bageshwar_kanda_road_01.jpg, 14 Oct season; Y on aged asphalt 0.12, Oke 1987");
	TOptional<FLinearColor> GGroundRead;
	struct FGroundTarget { double Y; FVector3d Chroma; FString Source; };
	TOptional<FGroundTarget> GGroundTarget;
	// G6: the measured ground targets per season (forensics 9.29, CC Kumaon photographs, ground regions only, asphalt-relative): Y, chromaticity r g b
	struct FSeasonTarget { const TCHAR* Name; double Y; FVector3d Chroma; const TCHAR* Source; };
	const FSeasonTarget MatSeasons[4] = {
		{ TEXT("pre-monsoon (Apr-Jun)"), 0.09, FVector3d(0.45, 0.32, 0.23), TEXT("wm_way_to_jageshwar_temple_almora.jpg 26 May 2017, the pine-needle litter bank on wet asphalt 0.07 (design: the litter, the grass not measured)") },
		{ TEXT("monsoon (Jul-Sep)"), 0.07, FVector3d(0.358, 0.473, 0.169), TEXT("USGS splib05a Lawn_Grass GDS91 (Green) integrated to Rec.709 under D65 (Y 0.0725, r .358 g .473 b .169); the monsoon slope photograph (wm_beautiful_danger_zone.jpg, 9 Jul 2016) gave Y 0.06 on the sign's white and b .27 under overcast light, so the lab chromaticity is used") },
		{ TEXT("post-monsoon (Oct-Nov)"), 0.094, FVector3d(0.41, 0.41, 0.17), TEXT("14 October = 0.77 x USGS Lawn_Grass GDS91 (green) + 0.23 x Golden_Dry_Grass GDS480 (Rec.709 under D65), the date weight a labelled design value; the November verge photograph (wm_bageshwar_kanda_road_01.jpg) measured r .48 g .34 b .18 = the golden dry grass, Y 0.22 on asphalt 0.12") },
		{ TEXT("winter (Dec-Mar)"), 0.17, FVector3d(0.482, 0.341, 0.177), TEXT("USGS splib05a Golden_Dry_Grass GDS480 (Y 0.167, r .482 g .341 b .177); wm_ranikhet_1.jpg (3 Jan 2010) straw verge r .41 g .33 b .26 under a warm low sun, the road clipped: the lab value is used") },
	};
	constexpr double MatRockMinY = 0.10, MatRockMaxY = 0.30;    // head 31 Oct (rock 0.1-0.3; granite 0.20-0.25, Engineering ToolBox via sky's report): kept when inside, pulled to 0.20 when outside

	double MatY(const FLinearColor& C) { return 0.2126 * C.R + 0.7152 * C.G + 0.0722 * C.B; }

	/** The linear mean colour of a texture's source (every 4th texel each way; sRGB decoded when the texture is sRGB). */
	bool MatTextureMean(const TCHAR* Path, FLinearColor& OutMean, FString& OutWhy)
	{
		UTexture2D* T = LoadObject<UTexture2D>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!T) { OutWhy = TEXT("not found"); return false; }
		if (!T->Source.IsValid()) { OutWhy = TEXT("no source data"); return false; }
		TArray64<uint8> Data;
		if (!T->Source.GetMipData(Data, 0)) { OutWhy = TEXT("the source mip could not be read"); return false; }
		const int64 W = T->Source.GetSizeX(), Hh = T->Source.GetSizeY(), Bpp = T->Source.GetBytesPerPixel();
		const ETextureSourceFormat Fmt = T->Source.GetFormat();
		if (W < 1 || Hh < 1 || Data.Num() < W * Hh * Bpp) { OutWhy = TEXT("the source is shorter than its size"); return false; }
		auto Lin = [bSrgb = T->SRGB](double c) { return bSrgb ? (c <= 0.04045 ? c / 12.92 : FMath::Pow((c + 0.055) / 1.055, 2.4)) : c; };
		double R = 0.0, G = 0.0, B = 0.0; int64 N = 0;
		for (int64 y = 0; y < Hh; y += 4) for (int64 x = 0; x < W; x += 4)
		{
			const uint8* P = Data.GetData() + (y * W + x) * Bpp;
			double r, g, b;
			switch (Fmt)
			{
			case TSF_BGRA8: b = P[0] / 255.0; g = P[1] / 255.0; r = P[2] / 255.0; break;
			case TSF_G8: r = g = b = P[0] / 255.0; break;
			case TSF_RGBA16: { const uint16* Q = reinterpret_cast<const uint16*>(P); r = Q[0] / 65535.0; g = Q[1] / 65535.0; b = Q[2] / 65535.0; break; }
			case TSF_RGBA16F: { const FFloat16* Q = reinterpret_cast<const FFloat16*>(P); r = Q[0].GetFloat(); g = Q[1].GetFloat(); b = Q[2].GetFloat(); break; }
			default: OutWhy = FString::Printf(TEXT("source format %d not read"), int32(Fmt)); return false;
			}
			R += Lin(r); G += Lin(g); B += Lin(b); ++N;
		}
		OutMean = FLinearColor(float(R / N), float(G / N), float(B / N), 1.f);
		return true;
	}
}

void HtsCorridorMaterial::SetGroundRead(const TOptional<FLinearColor>& Read) { GGroundRead = Read; }
void HtsCorridorMaterial::SetGroundTarget(double Y, const FVector3d& Chroma, const FString& Source) { GGroundTarget = FGroundTarget{ Y, Chroma, Source }; }
bool HtsCorridorMaterial::SetSeason(int32 Season) { if (Season < 0 || Season > 3) return false; GSeason = Season; return true; }

bool HtsCorridorMaterial::SetAlbedo(UMaterial* M, UMaterialInstanceConstant* MI, FString& OutReport, FString& OutError)
{
	FLinearColor Macro; FString Why;
	if (!MatTextureMean(MatMacroTex, Macro, Why)) { OutError = FString::Printf(TEXT("albedo: the macro texture %s: %s"), MatMacroTex, *Why); return false; }
	float Dark = 0.75f, Bright = 1.15f;
	M->GetScalarParameterDefaultValue(FHashedMaterialParameterInfo(FName(TEXT("MacroDark"))), Dark);
	M->GetScalarParameterDefaultValue(FHashedMaterialParameterInfo(FName(TEXT("MacroBright"))), Bright);
	const double Mr = Macro.R;                                    // the mean of the Voronoi channel: the brightness tint's and the grass mix's weight
	const double MacroY = FMath::Lerp(double(Dark), double(Bright), Mr);
	OutReport += FString::Printf(TEXT("  albedo: macro texture mean %.3f -> brightness tint %.3f (MacroDark %.2f, MacroBright %.2f)\n"), Mr, MacroY, Dark, Bright);
	FLinearColor Mean[4], Tint[4]; double Y[4] = { 0, 0, 0, 0 };
	for (int32 i = 0; i < 4; ++i)
	{
		if (!MatTextureMean(MatSurfaces[i].TexPath, Mean[i], Why)) { OutError = FString::Printf(TEXT("albedo: %s %s: %s"), MatSurfaces[i].Name, MatSurfaces[i].TexPath, *Why); return false; }
		if (!M->GetVectorParameterDefaultValue(FHashedMaterialParameterInfo(FName(MatSurfaces[i].TintParam)), Tint[i])) { OutError = FString::Printf(TEXT("albedo: the parent has no vector parameter %s"), MatSurfaces[i].TintParam); return false; }
		Y[i] = MatY(Mean[i] * Tint[i]) * MacroY;                      // the surface's effective albedo with the parent's tint
		OutReport += FString::Printf(TEXT("  albedo: %s texture mean Y %.3f (R %.3f G %.3f B %.3f), tint %s Y %.3f -> effective %.3f\n"), MatSurfaces[i].Name, MatY(Mean[i]), Mean[i].R, Mean[i].G, Mean[i].B, MatSurfaces[i].TintParam, MatY(Tint[i]), Y[i]);
	}
	// grass: the two textures mixed by the same Voronoi channel (lerp(grass A, grass B, mr2)); both tints scaled alike so the patches keep their contrast
	const double GrassY = (1.0 - Mr) * Y[0] + Mr * Y[1];
	const double Kg = GrassY > 1e-6 ? MatGrassTargetY / GrassY : 1.0;
	const double Kd = Y[2] > 1e-6 ? MatSoilTargetY / Y[2] : 1.0;
	const double Kr = (Y[3] >= MatRockMinY && Y[3] <= MatRockMaxY) || Y[3] <= 1e-6 ? 1.0 : 0.5 * (MatRockMinY + MatRockMaxY) / Y[3];
	// SCALING OFF (head, 31 Oct 2026 06:00, from the t13 sheets): the source read wanted dirt x 5.8 on 31 Oct while the ground read near white, and under the overcast preset the ground
	// still rendered a bright lime green with the factors clamped at x 1.5, so the texture-source read is not what the material shows. The factors stay at 1.0, the wish is reported, and
	// the rendered ground is measured in frames (a BaseColor buffer capture, linear) against the published albedo instead (look14b, ROAD_SOURCE_FORENSICS 9.25)
	const double KRaw[4] = { Kg, Kg, Kd, Kr };
	double K[4];
	for (int32 i = 0; i < 4; ++i) { K[i] = 1.0; OutReport += FString::Printf(TEXT("  albedo: %s: the source read would want x %.2f; scaling off (head 31 Oct), factor 1.00\n"), MatSurfaces[i].Name, KRaw[i]); }
		// G4 (31 Oct 2026): when the caller gives the ground as RENDERED (-GroundRead=r,g,b: look15's BaseColor buffer read of the ground beside the road, linear), the two grass tints get the
	// per-channel multiplier that takes that read to the Kumaon target (HtsAlbedo::TintFor): luminance MatGroundVisY, chromaticity MatGroundChroma. The rendered read is used, not the texture
	// means, because the material's output is what the frames showed (a lime cast: r 0.41 g 0.46 b 0.13); dirt and rock keep their tints until their own regions are read in a frame.
	FLinearColor Kc(1.f, 1.f, 1.f, 1.f);
	if (GGroundRead.IsSet())
	{
		FVector3d Kv;
		// the caller's target, else the season's measured one (G6); the first target of G4 (MatGroundVisY / MatGroundChroma) is kept only as the record of that step
		const FSeasonTarget& Se = MatSeasons[FMath::Clamp(GSeason, 0, 3)];
		const double TgtY = GGroundTarget.IsSet() ? GGroundTarget->Y : Se.Y;
		const FVector3d TgtChroma = GGroundTarget.IsSet() ? GGroundTarget->Chroma : Se.Chroma;
		const FString TgtSource = GGroundTarget.IsSet() ? GGroundTarget->Source : FString::Printf(TEXT("season %d %s: %s"), GSeason, Se.Name, Se.Source);
		Kc = HtsAlbedo::TintFor(GGroundRead.GetValue(), TgtY, TgtChroma, MatTintMinK, MatTintMaxK, &Kv);
		const FLinearColor& Rd = GGroundRead.GetValue();
		const FLinearColor Ex(Rd.R * Kc.R, Rd.G * Kc.G, Rd.B * Kc.B, 1.f);
		const double S = Ex.R + Ex.G + Ex.B;
		const bool bClamped = Kv.X <= MatTintMinK + 1e-9 || Kv.X >= MatTintMaxK - 1e-9 || Kv.Y <= MatTintMinK + 1e-9 || Kv.Y >= MatTintMaxK - 1e-9 || Kv.Z <= MatTintMinK + 1e-9 || Kv.Z >= MatTintMaxK - 1e-9;
		OutReport += FString::Printf(TEXT("  albedo: ground as rendered (%.3f, %.3f, %.3f) Y %.3f -> grass tints x (%.3f, %.3f, %.3f) -> expected (%.3f, %.3f, %.3f) Y %.3f, chromaticity r %.3f g %.3f b %.3f (target Y %.2f, r %.3f g %.3f b %.3f: %s)%s\n"),
			Rd.R, Rd.G, Rd.B, HtsAlbedo::Y709(Rd), Kc.R, Kc.G, Kc.B, Ex.R, Ex.G, Ex.B, HtsAlbedo::Y709(Ex), Ex.R / S, Ex.G / S, Ex.B / S, TgtY, TgtChroma.X, TgtChroma.Y, TgtChroma.Z, *TgtSource,
			bClamped ? TEXT(" [a channel hit the clamp: short of the target]") : TEXT(""));
	}
	for (int32 i = 0; i < 4; ++i)
	{
		const FLinearColor Kch = i < 2 ? Kc : FLinearColor(1.f, 1.f, 1.f, 1.f);
		// G5: a ground read describes the ground as rendered with the instance's CURRENT tints, so the multiplier applies to those (a second pass converges); without a read the
		// instance goes back to the parent's defaults
		FLinearColor Base = Tint[i];
		if (GGroundRead.IsSet() && i < 2) { FLinearColor Cur; if (MI->GetVectorParameterValue(FHashedMaterialParameterInfo(FName(MatSurfaces[i].TintParam)), Cur)) Base = Cur; }
		const FLinearColor New(float(Base.R * K[i] * Kch.R), float(Base.G * K[i] * Kch.G), float(Base.B * K[i] * Kch.B), 1.f);
		MI->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(FName(MatSurfaces[i].TintParam)), New);
		OutReport += FString::Printf(TEXT("  %s = (%.3f, %.3f, %.3f)  (albedo %.3f -> %.3f: x %.3f; %s)\n"), MatSurfaces[i].TintParam, New.R, New.G, New.B, Y[i], Y[i] * K[i],
			K[i], i < 2 ? TEXT("grass mix target 0.21, Oke 1987 Table 1.1 grass 0.16-0.26") : (i == 2 ? TEXT("soil target 0.20, design value inside Oke 1987's 0.05-0.40 (head: 0.15-0.25)") : TEXT("rock kept inside 0.10-0.30, else pulled to 0.20 (head 31 Oct)")));
	}
	OutReport += FString::Printf(TEXT("  albedo: grass mix %.3f -> %.3f, dirt %.3f -> %.3f, rock %.3f -> %.3f (Rec.709 Y of the linear base colour; measured from the texture sources, every 4th texel)\n"), GrassY, GrassY * K[0], Y[2], Y[2] * K[2], Y[3], Y[3] * K[3]);   // the clamped factors (the per-surface lines above): the summary once printed the raw wish (look13, 31 Oct)
	return true;
}
