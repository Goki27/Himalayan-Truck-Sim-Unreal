#pragma once

#include "CoreMinimal.h"

class UMaterial;

/**
 * The 1:1 corridor's landscape material: an instance of the Kumaon auto material (M_HTS_LandscapeAuto, Tools/kumaon/ue_landscape_material.py) with the values of a real-scale map.
 * The parent was built for 1:19 / 1:10: altitude = world z x VerticalScale 10 (the corridor's 776-2,191 m read as 7,800-21,900 m: snow everywhere, the grey of the first frames),
 * rock from 65-78 degrees of game slope (game slopes ~1.9 x real), and two data textures over the Kumaon square (tree cover; road distance, farmland, built-up, bare) that wrap
 * onto the corridor as Kumaon's patterns. The instance sets the altitude to world z, rock and fields by real slope with their sources, and the data textures to black (no data:
 * the corridor has no tree cover or ground-use layer yet). For the textures the parent's two fixed samples become texture parameters with the same defaults (Kumaon unchanged).
 */
namespace HtsCorridorMaterial
{
	extern const TCHAR* const ParentPath;        // /Game/HimalayanTruckSim/Materials/Landscape/M_HTS_LandscapeAuto
	extern const TCHAR* const InstancePath;      // /Game/HimalayanTruckSim/Materials/Landscape/MI_HTS_Landscape_Corridor

	/** The material's "steep" (1 - normal.z) of a slope of Deg degrees. */
	inline double SlopeOf(double Deg) { return 1.0 - FMath::Cos(FMath::DegreesToRadians(Deg)); }

	struct FParam { const TCHAR* Name; double Value; const TCHAR* Source; };

	/** The instance's scalar values, each with its primary source or labelled a design value. */
	const TArray<FParam>& Params();

	/** The parent's tree-cover and ground-use samples as texture parameters BiomeTex / GroundTex (same textures, same sampler, same wiring); a no-op when done already. */
	bool ExposeDataTextures(UMaterial* M, int32& OutConverted, FString& OutError);

	/** Ground shine: Specular = min(what fed the pin, GroundSpecularMax). The parent's default 1 changes nothing (Kumaon); a no-op when there already. */
	bool CapGroundSpecular(UMaterial* M, bool& bOutAdded, FString& OutError);

	/** The cap on the saved parent and only that value on the saved corridor instance. Max outside 0..1 = the Params() value. */
	bool SetGroundShine(float Max, FString& OutReport, FString& OutError);

	/** The ground's albedo: the linear mean of each base-colour texture source times the parent's tint (sky's method, ALBEDO_REPORT.md), the instance's tints set so that grass, soil
	 *  and rock land on sourced values (Oke 1987 Table 1.1; the head's rock range). */
	bool SetAlbedo(UMaterial* M, class UMaterialInstanceConstant* MI, FString& OutReport, FString& OutError);

	/** Converts the parent once (saved), makes or updates the corridor instance (saved). OutReport: one line per value. */
	bool Make(FString& OutReport, FString& OutError);
	/** G4 (31 Oct 2026): the ground as RENDERED (a BaseColor buffer read of a frame, linear), set before Make: SetAlbedo then tints the grass so the ground lands on the measured
	 *  Kumaon target (HtsAlbedo::TintFor) instead of leaving the factors at 1. Unset: the factors stay 1 (head 31 Oct). */
	void SetGroundRead(const TOptional<FLinearColor>& Read);
	/** G5: the target as given by the caller (-GroundTarget=Y,r,g[,b]); unset: the measured constants of 31 Oct (SetAlbedo). */
	void SetGroundTarget(double Y, const FVector3d& Chroma, const FString& Source);
	/** G6: the season the sim renders (0 pre-monsoon, 1 monsoon, 2 post-monsoon = the default date, 3 winter): the instance's Season scalar and, without a caller's target, the season's measured ground target. False outside 0..3. */
	bool SetSeason(int32 Season);
}
