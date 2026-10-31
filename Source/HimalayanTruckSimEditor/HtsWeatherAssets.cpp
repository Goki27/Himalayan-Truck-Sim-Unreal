#include "HtsWeatherAssets.h"

#include "AssetToolsModule.h"
#include "Factories/MaterialFactoryNew.h"
#include "Factories/MaterialFunctionFactoryNew.h"
#include "Factories/MaterialParameterCollectionFactoryNew.h"
#include "FileHelpers.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "MaterialShared.h"
#include "Misc/PackageName.h"
#include "RHI.h"
#include "ShaderCompiler.h"
#include "UObject/SavePackage.h"
#include "HAL/IConsoleManager.h"
#include "IAssetTools.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionFunctionInput.h"
#include "Materials/MaterialExpressionFunctionOutput.h"
#include "Materials/MaterialExpressionSceneTexture.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionViewProperty.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialParameterCollection.h"
#include "UObject/Package.h"
#include "World/Core/HtsEnvCollection.h"

DEFINE_LOG_CATEGORY_STATIC(LogHtsWeatherAssets, Log, All);

namespace
{
	const TCHAR* const Folder = TEXT("/Game/HimalayanTruckSim/Materials/Weather");

	// ---- the full-screen weather material -------------------------------------------------------------------------------------------------------
	// Inputs (all from the collection or the view): Color the scene colour after the tone mapper, Depth the scene depth in cm (the sky is far), UV the screen position 0..1, ViewSize, Time, Rain, Snow, Stars,
	// Flash (lightning), WindX / WindY. Rain (lit by the light around it and sized by perspective, HtsEnvRainLook.h) and snow are drawn in three layers at 2, 6 and 18 m (rain) and 6, 24 and 96 m (snow), each only where the scene is farther than its layer, so a streak never
	// shows in front of a near wall; the stars only where the depth says sky. Written to be cheap: five texture reads (the light around a drop), three short loops.
	const TCHAR* const PostProcessCode = TEXT(R"HLSL(
float3 col = Color.rgb;
float d = Depth.x;
float2 res = ViewSize.xy;
float aspect = res.x / max(res.y, 1.0);
float t = Time.x;
float skyMask = step(4000000.0, d);
// debug modes (hts.wx.ppdebug, never set in a shipping build): 1 magenta tint = this material runs, 2 stars on every pixel = the sky-depth mask is off, 3 the scene depth as grey (white = 1e8 cm)
if (Dbg.x > 0.5 && Dbg.x < 1.5) col = lerp(col, float3(1.0, 0.0, 1.0), 0.35);
if (Dbg.x > 1.5 && Dbg.x < 2.5) skyMask = 1.0;
if (Dbg.x > 2.5) return saturate(log10(max(d, 1.0)) / 8.0).xxx;

// rain streaks (HtsEnvRainLook.h): a drop emits nothing, it shows the light around it: RainDropGain (1.6) x the mean of five taps of the picture around the
// pixel, so with no light there is no rain to see (31 Oct, visual review 28: the old overlay added a constant colour after the tone mapper). Perspective sets
// the size: at d metres a drop falling 6.55 m/s (a 2 mm drop) for the 1/30 s exposure draws v t / (2 d tan(vfov / 2)) of the screen height, D / (2 d tan) wide
// (spread over a pixel and dimmed by the ratio when thinner); layers at 2, 6 and 18 m, farther rain is the fog's haze. The cells hash with integers (no float sin)
float cotHalf = View.ViewToClip[1][1];
float px = 1.0 / max(res.y, 1.0);
float3 around = float3(0.0, 0.0, 0.0);
[unroll] for (int a = 0; a < 5; a++)
	around += SceneTextureLookup(UV + float2(cos(a * 1.2566), sin(a * 1.2566)) * float2(0.03 / aspect, 0.03), 14, false).rgb;
around *= 0.2;
float rainCov = 0.0;
float lean = clamp((WindX.x - WindY.x * 0.3) * 0.02, -0.35, 0.35) + 0.04;
for (int L = 0; L < 3; L++)
{
	float dm = 2.0 * pow(3.0, (float)L);
	float inFront = saturate((d - dm * 100.0) / (dm * 25.0));
	float lenS = 0.2183 * cotHalf / (2.0 * dm);
	float widS = 0.002 * cotHalf / (2.0 * dm);
	float cellH = 2.5 * lenS;
	float2 g = float2(UV.x * aspect, UV.y) / cellH;
	g.x += g.y * lean * 0.6;
	g.y -= t / (2.5 * 0.0333333) + L * 17.0;
	float2 cell = floor(g);
	float2 f = frac(g);
	uint2 rc = (uint2)(int2)cell;
	uint rh = rc.x * 0x8da6b343u ^ rc.y * 0xd8163841u ^ (uint)(L + 3) * 0xcb1ab31fu;
	rh ^= rh >> 16; rh *= 0x7feb352du; rh ^= rh >> 15; rh *= 0x846ca68bu; rh ^= rh >> 16;
	float h = (rh >> 8) * (1.0 / 16777216.0);
	float on = (h < Rain.x * (0.55 - 0.12 * L)) ? 1.0 : 0.0;   // never "step(h, 0)": the hash is exactly 0 in a few cells and a dry sky would get streaks
	float x0 = 0.25 + 0.5 * frac(h * 91.7);
	float wCell = max(widS, px) / cellH;
	float streak = saturate(1.0 - abs(f.x - x0) / wCell) * smoothstep(0.0, 0.05, f.y) * (1.0 - smoothstep(0.35, 0.4, f.y));
	rainCov += on * streak * inFront * (widS / max(widS, px));
}
col = lerp(col, 1.6 * around, saturate(rainCov));

// snow flakes
float snowAmt = 0.0;
for (int S = 0; S < 3; S++)
{
	float layerD = 600.0 * pow(4.0, (float)S);
	float inFront = saturate((d - layerD) / (layerD * 0.25));
	float scale = 28.0 + 26.0 * S;
	float2 g = float2(UV.x * aspect * scale, UV.y * scale);
	g.y += t * (1.2 + 0.4 * S) * 3.0;
	g.x += sin(t * 0.7 + g.y * 0.3 + S) * 0.5 + t * WindX.x * 0.2;
	float2 cell = floor(g);
	float2 f = frac(g) - 0.5;
	float h = frac(sin(dot(cell, float2(39.346, 11.135)) + S * 3.7) * 43758.5453);
	float on = (h < Snow.x * 0.5) ? 1.0 : 0.0;
	float2 off = (float2(frac(h * 13.1), frac(h * 71.3)) - 0.5) * 0.5;
	float flake = saturate(1.0 - length(f - off) * (9.0 - 2.0 * S));
	snowAmt += on * flake * flake * inFront;
}
col = lerp(col, float3(0.95, 0.97, 1.0), saturate(snowAmt) * 0.6);

// stars: the view direction of the pixel, a cell hash on the sphere, a few bright ones
if (Stars.x > 0.003)
{
	float2 ndc = float2(UV.x * 2.0 - 1.0, 1.0 - UV.y * 2.0);
	float3 vdir = float3(ndc.x / ResolvedView.ViewToClip[0][0], ndc.y / ResolvedView.ViewToClip[1][1], 1.0);
	float3 wdir = normalize(mul(float4(vdir, 0.0), ResolvedView.ViewToTranslatedWorld).xyz);
	float3 p = wdir * 220.0;
	float3 ip = floor(p);
	float3 fp = frac(p) - 0.5;
	float h = frac(sin(dot(ip, float3(12.9898, 78.233, 37.719))) * 43758.5453);
	float3 off = (float3(frac(h * 17.13), frac(h * 57.7), frac(h * 113.9)) - 0.5) * 0.6;
	float dist = length(fp - off);
	float present = step(0.965, h);
	float mag = frac(h * 311.7);
	float tw = 0.75 + 0.25 * sin(t * (2.0 + mag * 3.0) + h * 40.0);
	float star = present * saturate(1.0 - dist * 3.2) * (0.22 + mag * mag * 1.7) * tw;   // about 1.5 px across at 1080p and 70 deg: a 0.6 px dot was lost in a frame
	col += float3(0.85, 0.90, 1.0) * star * skyMask * Stars.x * step(-0.02, wdir.z);
}

// lightning flash: the whole picture lifts, the sky most
col += float3(0.75, 0.82, 1.0) * Flash.x * 0.45 * (0.35 + 0.65 * skyMask);
return col;
)HLSL");

	// ---- the surface material function ----------------------------------------------------------------------------------------------------------
	// Inputs: BaseColor, Roughness, WP (absolute world position, cm), N (vertex normal), the collection's vectors by altitude band (8 bands of 500 m: Wet, Puddle, Snow depth in m, Ice) and AltScale.
	// Returns the new base colour and writes the new roughness and specular to the additional outputs OutRoughness and OutSpecular (water's F0 where wet). The wet film darkens and smooths, a puddle is a dark mirror with a noisy edge, snow covers up-facing ground by its depth, ice is smooth and cold.
	const TCHAR* const SurfaceCode = TEXT(R"HLSL(
float alt = clamp(WP.z * 0.01 * AltScale.x, 0.0, 3499.0);
float x = alt / 500.0;
int i = (int)floor(x);
int j = min(i + 1, 7);
float tt = x - (float)i;
float wetB[8] = { WetLow.x, WetLow.y, WetLow.z, WetLow.w, WetHigh.x, WetHigh.y, WetHigh.z, WetHigh.w };
float pudB[8] = { PuddleLow.x, PuddleLow.y, PuddleLow.z, PuddleLow.w, PuddleHigh.x, PuddleHigh.y, PuddleHigh.z, PuddleHigh.w };
float snoB[8] = { SnowLow.x, SnowLow.y, SnowLow.z, SnowLow.w, SnowHigh.x, SnowHigh.y, SnowHigh.z, SnowHigh.w };
float iceB[8] = { IceLow.x, IceLow.y, IceLow.z, IceLow.w, IceHigh.x, IceHigh.y, IceHigh.z, IceHigh.w };
float W = lerp(wetB[i], wetB[j], tt);
float P = lerp(pudB[i], pudB[j], tt);
float S = lerp(snoB[i], snoB[j], tt);
float I = lerp(iceB[i], iceB[j], tt);

float2 q = WP.xy * 0.01;
float2 ip = floor(q * 0.35); float2 fp = frac(q * 0.35); fp = fp * fp * (3.0 - 2.0 * fp);
float2 ip2 = floor(q * 1.9); float2 fp2 = frac(q * 1.9); fp2 = fp2 * fp2 * (3.0 - 2.0 * fp2);
// the lattice hash: an integer one on the cell (HtsEnv::PuddleHash), the same bits as the core at every coordinate (31 Oct: the sin hash broke down in float on the GPU)
float hv[8];
[unroll] for (int k = 0; k < 8; ++k)
{
uint2 hc = (uint2)(int2)((k < 4 ? ip : ip2) + float2(k & 1, (k >> 1) & 1));
uint hh = hc.x * 0x8da6b343u ^ hc.y * 0xd8163841u ^ (uint)(k / 4 + 1) * 0xcb1ab31fu;
hh ^= hh >> 16; hh *= 0x7feb352du; hh ^= hh >> 15; hh *= 0x846ca68bu; hh ^= hh >> 16;
hv[k] = (hh >> 8) * (1.0 / 16777216.0);
}
float n1 = lerp(lerp(hv[0], hv[1], fp.x), lerp(hv[2], hv[3], fp.x), fp.y);
float n2 = lerp(lerp(hv[4], hv[5], fp2.x), lerp(hv[6], hv[7], fp2.x), fp2.y);
float n = 0.65 * n1 + 0.35 * n2;

float3 base = BaseColor.rgb;
float rough = Roughness.x;
// natural ground (Ground 1: the landscape) keeps its macro-roughness under the film and holds no puddles (HtsEnv::GroundWetRoughnessFloor)
float g = saturate(Ground.x);

// wet film
base *= lerp(1.0, 0.62, saturate(W));
rough = lerp(rough, min(rough, lerp(0.35, 0.6, g)), saturate(W));
// puddles: the low spots of a flat road hold water: PuddleMaxAreaShare (0.15) of it when they are full (P 1), where the noise is lowest; the threshold comes
// from the noise's own distribution (HtsEnv::PuddleThresholdTable), so the area is the share (31 Oct: P * 1.15 covered 80-95 % of the road at P 0.72)
float flatness = smoothstep(0.90, 0.985, N.z);
float pt[31] = { 0.0140, 0.1808, 0.2120, 0.2333, 0.2501, 0.2642, 0.2765, 0.2876, 0.2976, 0.3069, 0.3156, 0.3237, 0.3314, 0.3387, 0.3457, 0.3524, 0.3590, 0.3653, 0.3714, 0.3774, 0.3832, 0.3889, 0.3944, 0.3998, 0.4051, 0.4103, 0.4155, 0.4205, 0.4254, 0.4303, 0.4351 };
float ps = saturate(P) * (0.15 / 0.01);
int pk = min((int)ps, 29);
float thr = lerp(pt[pk], pt[pk + 1], ps - pk);
float pm = saturate((thr - n) * 20.0) * step(0.0001, P) * flatness * (1.0 - g);
base *= lerp(1.0, 0.45, pm);
rough = lerp(rough, 0.03, pm);
// black ice: smooth and cold
float im = saturate(I) * flatness;
base = lerp(base, base * float3(0.82, 0.88, 0.98), im);
rough = lerp(rough, 0.12, im);
// snow: its depth covers the ground, up-facing first, the noise breaks the thin edge
float up = smoothstep(0.35, 0.8, N.z);
float cover = saturate((S * 40.0 - (1.0 - n) * 0.8)) * up;
cover = saturate(cover * 1.4);
base = lerp(base, float3(0.86, 0.88, 0.92), cover);
rough = lerp(rough, 0.78, cover);
// the water's own reflection: F0 0.02 (n 1.33; HtsEnv::WaterF0), UE's Specular 0.25, where a film, a puddle or ice covers the surface; dry ground and snow 0.5 (F0 0.04)
float spec = lerp(0.5, 0.25, max(saturate(W), max(pm, im)));
spec = lerp(spec, 0.5, cover);
OutSpecular = spec;
OutRoughness = saturate(rough);
return base;
)HLSL");

	template <class T>
	T* MakeOrLoad(IAssetTools& Tools, const FString& Name, UFactory* Factory, bool bRebuild, bool& bOutExisted)
	{
		const FString Path = FString(Folder) / Name;
		T* Existing = LoadObject<T>(nullptr, *(Path + TEXT(".") + Name));
		bOutExisted = Existing != nullptr;
		if (Existing && !bRebuild) return Existing;
		if (Existing) return Existing;
		return Cast<T>(Tools.CreateAsset(Name, Folder, T::StaticClass(), Factory));
	}

	/** Writes the package of an asset to its .uasset (a silent save: an unattended editor shows no save dialog). */
	bool Save(UObject* Asset)
	{
		if (!Asset) return false;
		UPackage* Package = Asset->GetOutermost();
		Asset->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Asset, *File, Args);
	}

	template <class T>
	T* Make(UMaterial* M, int32 X, int32 Y)
	{
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(M, T::StaticClass(), X, Y));
	}

	template <class T>
	T* MakeIn(UMaterialFunction* F, int32 X, int32 Y)
	{
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpressionInFunction(F, T::StaticClass(), X, Y));
	}

	UMaterialExpressionCollectionParameter* Param(UMaterial* M, UMaterialFunction* F, UMaterialParameterCollection* C, const TCHAR* Name, int32 X, int32 Y)
	{
		UMaterialExpressionCollectionParameter* P = M ? Make<UMaterialExpressionCollectionParameter>(M, X, Y) : MakeIn<UMaterialExpressionCollectionParameter>(F, X, Y);
		P->Collection = C;
		P->ParameterName = FName(Name);
		P->ParameterId = C->GetParameterId(P->ParameterName);
		return P;
	}

	void SetCustomInputs(UMaterialExpressionCustom* C, const TArray<FName>& Names)
	{
		C->Inputs.Reset();
		for (const FName& N : Names)
		{
			FCustomInput In;
			In.InputName = N;
			C->Inputs.Add(In);
		}
	}

	/** Gives the collection its parameters with the saved defaults of a clear day: what the sky actor writes for the ClearNoon preset (HtsEnv::ClearDayCollectionDefaults, the same function), so an editor view, a
	 *  thumbnail or a first frame before the actor ticks shows a dry clear road. In place: a parameter that exists keeps its id, so materials that read the collection keep their slots. Returns true when anything changed.
	 *  REGRESSION of 31 Oct: the hand-typed defaults gave the band vectors FLinearColor::Black, whose alpha is 1: 1 m of snow (and ice, puddles, a wet film) in the 1,500 m and 3,500 m bands, and AltitudeScale 10 put
	 *  a 1:1 map's road at the 3,499 m clamp, so every editor view of the corridor without a sky actor drew the road, ground and parapets white (MF_HTS_WeatherSurface's snow path). */
	bool FillCollection(UMaterialParameterCollection* C)
	{
		bool bChanged = false;
		auto S = [&](const FName Name, float Default)
		{
			for (FCollectionScalarParameter& P : C->ScalarParameters)
				if (P.ParameterName == Name) { bChanged |= P.DefaultValue != Default; P.DefaultValue = Default; return; }
			FCollectionScalarParameter P;
			P.ParameterName = Name;
			P.DefaultValue = Default;
			C->ScalarParameters.Add(P);
			bChanged = true;
		};
		auto V = [&](const FName Name, const FLinearColor& Default)
		{
			for (FCollectionVectorParameter& P : C->VectorParameters)
				if (P.ParameterName == Name) { bChanged |= P.DefaultValue != Default; P.DefaultValue = Default; return; }
			FCollectionVectorParameter P;
			P.ParameterName = Name;
			P.DefaultValue = Default;
			C->VectorParameters.Add(P);
			bChanged = true;
		};
		const HtsEnv::CollectionValues D = HtsEnv::ClearDayCollectionDefaults();
		for (const HtsEnv::CollectionScalar& X : D.Scalars) S(FName(X.Name), static_cast<float>(X.Value));
		for (const HtsEnv::CollectionVector& X : D.Vectors) V(FName(X.Name), FLinearColor(static_cast<float>(X.V[0]), static_cast<float>(X.V[1]), static_cast<float>(X.V[2]), static_cast<float>(X.V[3])));
		S(FName(TEXT("PpDebug")), 0.f);   // the actor's debug switch for the post material: off
		if (bChanged) C->PostEditChange();   // builds the uniform buffer of the collection: materials that read it cannot compile before this
		return bChanged;
	}

	void BuildPostProcess(UMaterial* M, UMaterialParameterCollection* C)
	{
		UMaterialEditingLibrary::DeleteAllMaterialExpressions(M);
		M->MaterialDomain = MD_PostProcess;
		M->BlendableLocation = BL_SceneColorAfterTonemapping;

		UMaterialExpressionSceneTexture* Color = Make<UMaterialExpressionSceneTexture>(M, -1400, -300);
		Color->SceneTextureId = PPI_PostProcessInput0;
		UMaterialExpressionSceneTexture* Depth = Make<UMaterialExpressionSceneTexture>(M, -1400, -100);
		Depth->SceneTextureId = PPI_SceneDepth;
		UMaterialExpressionTextureCoordinate* UV = Make<UMaterialExpressionTextureCoordinate>(M, -1400, 100);
		UMaterialExpressionViewProperty* Size = Make<UMaterialExpressionViewProperty>(M, -1400, 250);
		Size->Property = MEVP_ViewSize;
		UMaterialExpressionTime* Time = Make<UMaterialExpressionTime>(M, -1400, 400);

		UMaterialExpressionCustom* Code = Make<UMaterialExpressionCustom>(M, -600, 0);
		Code->Description = TEXT("HtsWeather");
		Code->OutputType = CMOT_Float3;
		Code->Code = PostProcessCode;
		SetCustomInputs(Code, { TEXT("Color"), TEXT("Depth"), TEXT("UV"), TEXT("ViewSize"), TEXT("Time"), TEXT("Rain"), TEXT("Snow"), TEXT("Stars"), TEXT("Flash"), TEXT("WindX"), TEXT("WindY"), TEXT("Dbg") });
		Code->Inputs[0].Input.Connect(0, Color);
		Code->Inputs[1].Input.Connect(0, Depth);
		Code->Inputs[2].Input.Connect(0, UV);
		Code->Inputs[3].Input.Connect(0, Size);
		Code->Inputs[4].Input.Connect(0, Time);
		const TCHAR* Names[] = { TEXT("Rain01"), TEXT("Snow01"), TEXT("StarVisibility"), TEXT("Lightning"), TEXT("WindDirX"), TEXT("WindDirY"), TEXT("PpDebug") };
		for (int32 K = 0; K < 7; ++K) Code->Inputs[5 + K].Input.Connect(0, Param(M, nullptr, C, Names[K], -1000, 600 + 120 * K));
		UMaterialEditingLibrary::ConnectMaterialProperty(Code, FString(), MP_EmissiveColor);
		UMaterialEditingLibrary::RecompileMaterial(M);
	}

	void BuildSurface(UMaterialFunction* F, UMaterialParameterCollection* C)
	{
		UMaterialEditingLibrary::DeleteAllMaterialExpressionsInFunction(F);
		{
			// the library call leaves function inputs and outputs behind: a rebuild would pile up stale "Roughness" outputs, and the material would read one of them
			TArray<UMaterialExpression*> Left;
			for (const TObjectPtr<UMaterialExpression>& E : F->GetExpressions()) Left.Add(E.Get());
			for (UMaterialExpression* E : Left) UMaterialEditingLibrary::DeleteMaterialExpressionInFunction(F, E);
		}
		F->Description = TEXT("Rain, puddles, snow and black ice for a road, ground or rock material, from MPC_HTS_Weather. Feed it the material's base colour and roughness; plug the outputs back in.");
		F->bExposeToLibrary = true;
		F->LibraryCategoriesText.Add(FText::FromString(TEXT("Hts")));

		auto In = [&](const TCHAR* Name, EFunctionInputType Type, int32 Y, int32 Priority) {
			UMaterialExpressionFunctionInput* E = MakeIn<UMaterialExpressionFunctionInput>(F, -1400, Y);
			E->InputName = FName(Name);
			E->InputType = Type;
			E->SortPriority = Priority;
			E->Id = FGuid(0x48545300u, 0x57535246u, 0x494E0000u, static_cast<uint32>(Priority + 1));   // FIXED: a rebuilt function must keep its input ids, or every material that calls it loses the connections (28 Oct: the day road went dark grey)
			E->bUsePreviewValueAsDefault = true;
			return E;
		};
		UMaterialExpressionFunctionInput* BaseIn = In(TEXT("BaseColor"), FunctionInput_Vector3, 0, 0);
		BaseIn->PreviewValue = FVector4f(0.2f, 0.2f, 0.2f, 1.f);
		UMaterialExpressionFunctionInput* RoughIn = In(TEXT("Roughness"), FunctionInput_Scalar, 140, 1);
		RoughIn->PreviewValue = FVector4f(0.7f, 0.f, 0.f, 1.f);
		UMaterialExpressionFunctionInput* GroundIn = In(TEXT("Ground"), FunctionInput_Scalar, 200, 2);   // 0 a road (the default: unconnected), 1 natural ground (31 Oct)
		GroundIn->PreviewValue = FVector4f(0.f, 0.f, 0.f, 1.f);
		UMaterialExpressionWorldPosition* WP = MakeIn<UMaterialExpressionWorldPosition>(F, -1400, 280);
		WP->WorldPositionShaderOffset = WPT_Default;   // absolute world position
		UMaterialExpressionVertexNormalWS* Normal = MakeIn<UMaterialExpressionVertexNormalWS>(F, -1400, 400);

		UMaterialExpressionCustom* Code = MakeIn<UMaterialExpressionCustom>(F, -600, 0);
		Code->Description = TEXT("HtsSurfaceWeather");
		Code->OutputType = CMOT_Float3;
		{
			FCustomOutput Rough;
			Rough.OutputName = TEXT("OutRoughness");
			Rough.OutputType = CMOT_Float1;
			Code->AdditionalOutputs.Add(Rough);
			FCustomOutput Spec;
			Spec.OutputName = TEXT("OutSpecular");
			Spec.OutputType = CMOT_Float1;
			Code->AdditionalOutputs.Add(Spec);
			Code->RebuildOutputs();   // the node must know its additional output before anything connects to it
		}
		Code->Code = SurfaceCode;
		SetCustomInputs(Code, { TEXT("BaseColor"), TEXT("Roughness"), TEXT("WP"), TEXT("N"), TEXT("AltScale"), TEXT("WetLow"), TEXT("WetHigh"), TEXT("PuddleLow"), TEXT("PuddleHigh"), TEXT("SnowLow"), TEXT("SnowHigh"), TEXT("IceLow"), TEXT("IceHigh"), TEXT("Ground") });
		Code->Inputs[13].Input.Connect(0, GroundIn);
		Code->Inputs[0].Input.Connect(0, BaseIn);
		Code->Inputs[1].Input.Connect(0, RoughIn);
		Code->Inputs[2].Input.Connect(0, WP);
		Code->Inputs[3].Input.Connect(0, Normal);
		const TCHAR* Names[] = { TEXT("AltitudeScale"), TEXT("WetLow"), TEXT("WetHigh"), TEXT("PuddleLow"), TEXT("PuddleHigh"), TEXT("SnowLow"), TEXT("SnowHigh"), TEXT("IceLow"), TEXT("IceHigh") };
		for (int32 K = 0; K < 9; ++K) Code->Inputs[4 + K].Input.Connect(0, Param(nullptr, F, C, Names[K], -1000, 520 + 110 * K));

		UMaterialExpressionFunctionOutput* BaseOut = MakeIn<UMaterialExpressionFunctionOutput>(F, 0, 0);
		BaseOut->OutputName = TEXT("BaseColor");
		BaseOut->SortPriority = 0;
		BaseOut->Id = FGuid(0x48545300u, 0x57535246u, 0x4F555400u, 1u);   // fixed, see the inputs
		UMaterialExpressionFunctionOutput* RoughOut = MakeIn<UMaterialExpressionFunctionOutput>(F, 0, 160);
		RoughOut->OutputName = TEXT("Roughness");
		RoughOut->SortPriority = 1;
		RoughOut->Id = FGuid(0x48545300u, 0x57535246u, 0x4F555400u, 2u);
		UMaterialExpressionFunctionOutput* SpecOut = MakeIn<UMaterialExpressionFunctionOutput>(F, 0, 320);
		SpecOut->OutputName = TEXT("Specular");
		SpecOut->SortPriority = 2;
		SpecOut->Id = FGuid(0x48545300u, 0x57535246u, 0x4F555400u, 3u);
		// the custom node returns the colour and writes the roughness to its additional output
		BaseOut->A.Connect(0, Code);     // the returned colour
		RoughOut->A.Connect(1, Code);    // the additional output of the custom node: the roughness
		SpecOut->A.Connect(2, Code);     // its second: the specular (water F0 where wet, HtsEnv::WaterF0)
		UMaterialEditingLibrary::UpdateMaterialFunction(F, nullptr);
	}
}

namespace
{
	/** A tiny surface material that calls MF_HTS_WeatherSurface on a grey base colour: a preview for the artists and the compile test of the function. */
	void BuildSurfaceTest(UMaterial* M, UMaterialFunction* F, const FLinearColor& Color, float Rough)
	{
		UMaterialEditingLibrary::DeleteAllMaterialExpressions(M);
		UMaterialExpressionConstant3Vector* Base = Make<UMaterialExpressionConstant3Vector>(M, -700, 0);
		Base->Constant = Color;
		UMaterialExpressionConstant* RoughNode = Make<UMaterialExpressionConstant>(M, -700, 160);
		RoughNode->R = Rough;
		UMaterialExpressionMaterialFunctionCall* Call = Make<UMaterialExpressionMaterialFunctionCall>(M, -300, 0);
		Call->SetMaterialFunction(F);
		if (Call->FunctionInputs.Num() >= 2)
		{
			Call->FunctionInputs[0].Input.Connect(0, Base);
			Call->FunctionInputs[1].Input.Connect(0, RoughNode);
		}
		UMaterialEditingLibrary::ConnectMaterialProperty(Call, TEXT("BaseColor"), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Call, TEXT("Roughness"), MP_Roughness);
		UMaterialEditingLibrary::RecompileMaterial(M);
	}

	/** One line per output of a material function: is it connected, and to what (for the verify report). */
	void DescribeFunction(UMaterialFunction* F, FString& Report)
	{
		if (!F) return;
		for (const TObjectPtr<UMaterialExpression>& E : F->GetExpressions())
		{
			if (const UMaterialExpressionFunctionOutput* O = Cast<UMaterialExpressionFunctionOutput>(E.Get()))
				Report += FString::Printf(TEXT("    function output %s: %s output %d\n"), *O->OutputName.ToString(), O->A.Expression ? *O->A.Expression->GetClass()->GetName() : TEXT("NOT CONNECTED"), O->A.OutputIndex);
			if (const UMaterialExpressionCustom* C = Cast<UMaterialExpressionCustom>(E.Get()))
			{
				int32 Connected = 0;
				for (const FCustomInput& In : C->Inputs) Connected += In.Input.Expression ? 1 : 0;
				Report += FString::Printf(TEXT("    custom node: %d of %d inputs connected, %d additional outputs\n"), Connected, C->Inputs.Num(), C->AdditionalOutputs.Num());
			}
		}
	}

	/** Waits for the shader compiler and writes the compile errors of a material into the report. */
	void ReportErrors(UMaterial* M, FString& Report)
	{
		if (!M) return;
		if (FMaterialResource* R = M->GetMaterialResource(GMaxRHIShaderPlatform))
		{
			const TArray<FString>& Errors = R->GetCompileErrors();
			Report += FString::Printf(TEXT("%s: %d shader compile errors\n"), *M->GetName(), Errors.Num());
			for (const FString& E : Errors) Report += TEXT("    ") + E + TEXT("\n");
		}
		else Report += FString::Printf(TEXT("%s: no material resource to check\n"), *M->GetName());
	}
}

FString UHtsWeatherAssets::BuildWeatherAssets(bool bRebuild, bool bVerify)
{
	FString Report;
	FAssetToolsModule& Module = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools");
	IAssetTools& Tools = Module.Get();

	bool bExisted = false;
	UMaterialParameterCollection* Mpc = MakeOrLoad<UMaterialParameterCollection>(Tools, TEXT("MPC_HTS_Weather"), NewObject<UMaterialParameterCollectionFactoryNew>(), bRebuild, bExisted);
	if (!Mpc)
	{
		Report += TEXT("FAILED: the material parameter collection could not be created\n");
		return Report;
	}
	// every run, not only a rebuild: a collection saved with older defaults gets the clear day in place (its parameter ids stay)
	if (FillCollection(Mpc) || !bExisted || bRebuild)
		Report += Save(Mpc) ? (bExisted ? TEXT("set the clear-day defaults of and saved MPC_HTS_Weather\n") : TEXT("created and saved MPC_HTS_Weather\n")) : TEXT("FAILED to save MPC_HTS_Weather\n");
	else Report += TEXT("kept MPC_HTS_Weather (its defaults are the clear day)\n");

	UMaterial* Pp = MakeOrLoad<UMaterial>(Tools, TEXT("M_HTS_PP_Weather"), NewObject<UMaterialFactoryNew>(), bRebuild, bExisted);
	if (Pp && (!bExisted || bRebuild))
	{
		BuildPostProcess(Pp, Mpc);
		Report += Save(Pp) ? (bExisted ? TEXT("rebuilt and saved M_HTS_PP_Weather\n") : TEXT("created and saved M_HTS_PP_Weather\n")) : TEXT("FAILED to save M_HTS_PP_Weather\n");
	}
	else Report += Pp ? TEXT("kept M_HTS_PP_Weather\n") : TEXT("FAILED: M_HTS_PP_Weather\n");

	UMaterialFunction* Mf = MakeOrLoad<UMaterialFunction>(Tools, TEXT("MF_HTS_WeatherSurface"), NewObject<UMaterialFunctionFactoryNew>(), bRebuild, bExisted);
	bool bMfBuilt = false;
	if (Mf && (!bExisted || bRebuild))
	{
		BuildSurface(Mf, Mpc);
		bMfBuilt = true;
		Report += Save(Mf) ? (bExisted ? TEXT("rebuilt and saved MF_HTS_WeatherSurface\n") : TEXT("created and saved MF_HTS_WeatherSurface\n")) : TEXT("FAILED to save MF_HTS_WeatherSurface\n");
	}
	else Report += Mf ? TEXT("kept MF_HTS_WeatherSurface\n") : TEXT("FAILED: MF_HTS_WeatherSurface\n");

	UMaterial* Test = MakeOrLoad<UMaterial>(Tools, TEXT("M_HTS_WeatherSurfaceTest"), NewObject<UMaterialFactoryNew>(), bRebuild, bExisted);
	if (Test && Mf && (!bExisted || bRebuild || bMfBuilt))
	{
		BuildSurfaceTest(Test, Mf, FLinearColor(0.12f, 0.12f, 0.12f), 0.75f);
		Report += Save(Test) ? TEXT("built and saved M_HTS_WeatherSurfaceTest (a grey surface through the function)\n") : TEXT("FAILED to save M_HTS_WeatherSurfaceTest\n");
	}
	UMaterial* Ground = MakeOrLoad<UMaterial>(Tools, TEXT("M_HTS_WeatherSurfaceTestGround"), NewObject<UMaterialFactoryNew>(), bRebuild, bExisted);
	if (Ground && Mf && (!bExisted || bRebuild || bMfBuilt))
	{
		BuildSurfaceTest(Ground, Mf, FLinearColor(0.05f, 0.11f, 0.03f), 0.9f);
		Report += Save(Ground) ? TEXT("built and saved M_HTS_WeatherSurfaceTestGround (a green plain through the function, for the weather lab)\n") : TEXT("FAILED to save M_HTS_WeatherSurfaceTestGround\n");
	}

	if (bVerify)
	{
		if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
		DescribeFunction(Mf, Report);
		ReportErrors(Pp, Report);
		ReportErrors(Test, Report);
		ReportErrors(Ground, Report);
	}

	UE_LOG(LogHtsWeatherAssets, Log, TEXT("%s"), *Report);
	return Report;
}

namespace
{
	FAutoConsoleCommand GBuildAssets(TEXT("hts.wx.buildassets"), TEXT("hts.wx.buildassets [rebuild] [verify]: create (or rebuild) the weather collection, the weather post-process material, the road surface function and its test material under /Game/HimalayanTruckSim/Materials/Weather; verify waits for the shader compiler and logs the compile errors"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args) {
			bool bRebuild = false, bVerify = false;
			for (const FString& A : Args) { bRebuild |= A.Equals(TEXT("rebuild"), ESearchCase::IgnoreCase); bVerify |= A.Equals(TEXT("verify"), ESearchCase::IgnoreCase); }
			UHtsWeatherAssets::BuildWeatherAssets(bRebuild, bVerify);
		}));
}

// ---- the hook-up of the road, ground and rock materials -------------------------------------------------------------------------------------

bool UHtsWeatherAssets::IsWeatherSurfaceHooked(const UMaterial* M)
{
	if (!M) return false;
	for (const TObjectPtr<UMaterialExpression>& E : M->GetExpressions())
		if (const UMaterialExpressionMaterialFunctionCall* C = Cast<UMaterialExpressionMaterialFunctionCall>(E.Get()))
			if (C->MaterialFunction && C->MaterialFunction->GetName() == TEXT("MF_HTS_WeatherSurface")) return true;
	return false;
}

namespace
{
	/** Natural ground (31 Oct): a constant 1 into the weather call's Ground input, when that input exists (the function rebuilt with it) and is still open. */
	bool HtsWxFeedGround(UMaterial* M, UMaterialExpressionMaterialFunctionCall* Call)
	{
		if (!M || !Call) return false;
		for (const FFunctionExpressionInput& In : Call->FunctionInputs)
			if (In.ExpressionInput && In.ExpressionInput->InputName == TEXT("Ground"))
			{
				if (In.Input.Expression) return false;   // already fed
				UMaterialExpressionConstant* One = Cast<UMaterialExpressionConstant>(UMaterialEditingLibrary::CreateMaterialExpression(M, UMaterialExpressionConstant::StaticClass(), Call->MaterialExpressionEditorX - 200, Call->MaterialExpressionEditorY + 260));
				if (!One) return false;
				One->R = 1.f;
				return UMaterialEditingLibrary::ConnectMaterialExpressions(One, FString(), Call, TEXT("Ground"));
			}
		return false;
	}
	// water's F0 where wet (the function's Specular output, 31 Oct): fed only into an empty Specular pin; a material with its own Specular keeps it
	bool HtsWxFeedSpecular(UMaterial* M, UMaterialExpressionMaterialFunctionCall* Call)
	{
		if (!M || !Call || UMaterialEditingLibrary::GetMaterialPropertyInputNode(M, MP_Specular)) return false;
		Call->UpdateFromFunctionResource();   // a call made before the function had its Specular output
		bool bHasOutput = false;
		for (const FFunctionExpressionOutput& O : Call->FunctionOutputs) bHasOutput |= O.ExpressionOutput && O.ExpressionOutput->OutputName == TEXT("Specular");
		return bHasOutput && UMaterialEditingLibrary::ConnectMaterialProperty(Call, TEXT("Specular"), MP_Specular);
	}
	UMaterialExpressionMaterialFunctionCall* HtsWxWeatherCallOf(UMaterial* M)
	{
		for (const TObjectPtr<UMaterialExpression>& E : M->GetExpressions())
			if (UMaterialExpressionMaterialFunctionCall* C = Cast<UMaterialExpressionMaterialFunctionCall>(E.Get()))
				if (C->MaterialFunction && C->MaterialFunction->GetName() == TEXT("MF_HTS_WeatherSurface")) return C;
		return nullptr;
	}
	void HtsWxRecompile(UMaterial* M)
	{
		if (M->GetOutermost() == GetTransientPackage()) { M->PreEditChange(nullptr); M->PostEditChange(); }   // a material that is not an asset has no editor to refresh (RecompileMaterial looks for one and crashes on it)
		else UMaterialEditingLibrary::RecompileMaterial(M);
	}
}

FString UHtsWeatherAssets::HookWeatherSurface(UMaterial* M, bool bSave, bool bVerify, bool bGround)
{
	if (!M) return TEXT("not hooked: no material");
	const FString Name = M->GetName();
	if (IsWeatherSurfaceHooked(M))
	{
		if (!IsWeatherSurfaceConnected(M)) return Name + TEXT(": BROKEN hook: the function call's colour or roughness input is not connected (the function was rebuilt under it with other ids?): restore the unhooked material (git checkout of its uasset from before the hook) and hook it again");
		const bool bFedGround = bGround && HtsWxFeedGround(M, HtsWxWeatherCallOf(M));
		const bool bFedSpec = HtsWxFeedSpecular(M, HtsWxWeatherCallOf(M));
		if (!bFedGround && !bFedSpec) return Name + TEXT(": already hooked, left alone");
		HtsWxRecompile(M);
		FString Report = Name + TEXT(": already hooked;") + (bFedGround ? TEXT(" Ground fed (natural ground: no puddles);") : TEXT("")) + (bFedSpec ? TEXT(" Specular fed (water F0 where wet)") : TEXT("")) + TEXT("\n");
		if (bVerify)
		{
			if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
			ReportErrors(M, Report);
		}
		if (bSave && M->GetOutermost() != GetTransientPackage()) Report += Save(M) ? TEXT("saved\n") : TEXT("FAILED to save\n");
		return Report;
	}
	UMaterialFunction* F = LoadObject<UMaterialFunction>(nullptr, TEXT("/Game/HimalayanTruckSim/Materials/Weather/MF_HTS_WeatherSurface.MF_HTS_WeatherSurface"));
	if (!F) return Name + TEXT(": not hooked: MF_HTS_WeatherSurface does not exist yet (run hts.wx.buildassets)");

	UMaterialExpression* Base = UMaterialEditingLibrary::GetMaterialPropertyInputNode(M, MP_BaseColor);
	if (!Base) return Name + TEXT(": not hooked: no base colour is connected (a material built only from Substrate slabs has no base colour to pass; feed the function by hand)");
	const FString BaseOut = UMaterialEditingLibrary::GetMaterialPropertyInputNodeOutputName(M, MP_BaseColor);
	UMaterialExpression* Rough = UMaterialEditingLibrary::GetMaterialPropertyInputNode(M, MP_Roughness);
	FString RoughOut = Rough ? UMaterialEditingLibrary::GetMaterialPropertyInputNodeOutputName(M, MP_Roughness) : FString();
	FString Note;
	if (!Rough)
	{
		// the material left roughness at the engine's default (0.5): the function needs a value to wet
		UMaterialExpressionConstant* Default = Cast<UMaterialExpressionConstant>(UMaterialEditingLibrary::CreateMaterialExpression(M, UMaterialExpressionConstant::StaticClass(), Base->MaterialExpressionEditorX, Base->MaterialExpressionEditorY + 200));
		if (!Default) return Name + TEXT(": not hooked: could not create a roughness node");
		Default->R = 0.5f;
		Rough = Default;
		Note = TEXT(" (no roughness was connected: 0.5 used)");
	}
	UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(UMaterialEditingLibrary::CreateMaterialExpression(M, UMaterialExpressionMaterialFunctionCall::StaticClass(), Base->MaterialExpressionEditorX + 300, Base->MaterialExpressionEditorY));
	if (!Call) return Name + TEXT(": not hooked: could not create the function call");
	Call->SetMaterialFunction(F);
	const bool bOk = UMaterialEditingLibrary::ConnectMaterialExpressions(Base, BaseOut, Call, TEXT("BaseColor"))
		&& UMaterialEditingLibrary::ConnectMaterialExpressions(Rough, RoughOut, Call, TEXT("Roughness"))
		&& UMaterialEditingLibrary::ConnectMaterialProperty(Call, TEXT("BaseColor"), MP_BaseColor)
		&& UMaterialEditingLibrary::ConnectMaterialProperty(Call, TEXT("Roughness"), MP_Roughness);
	if (!bOk)
	{
		UMaterialEditingLibrary::DeleteMaterialExpression(M, Call);   // never leave a half connected material behind: the old connections stand
		UMaterialEditingLibrary::ConnectMaterialProperty(Base, BaseOut, MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, RoughOut, MP_Roughness);
		return Name + TEXT(": not hooked: a connection was refused, the material is as it was");
	}
	const bool bGroundFed = bGround && HtsWxFeedGround(M, Call);
	const bool bSpecFed = HtsWxFeedSpecular(M, Call);
	HtsWxRecompile(M);
	FString Report = Name + TEXT(": hooked") + Note + (bGroundFed ? TEXT(" (ground: Ground fed)") : TEXT("")) + (bSpecFed ? TEXT(" (Specular fed)") : TEXT(" (its own Specular kept)")) + TEXT("\n");
	if (bVerify)
	{
		if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
		ReportErrors(M, Report);
	}
	if (bSave && M->GetOutermost() != GetTransientPackage()) Report += Save(M) ? TEXT("saved\n") : TEXT("FAILED to save\n");
	return Report;
}

namespace
{
	FAutoConsoleCommand GHookSurface(TEXT("hts.wx.hooksurface"), TEXT("hts.wx.hooksurface <material path> [save] [ground]: put MF_HTS_WeatherSurface between the base colour / roughness of a road, ground or rock material and its outputs (wet, puddles, snow, ice); verifies the shader compile; save writes the asset; ground = natural ground (no puddles, the ground's roughness floor), also on a material already hooked"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args) {
			if (!Args.Num()) { UE_LOG(LogHtsWeatherAssets, Warning, TEXT("hts.wx.hooksurface <material path> [save] [ground], e.g. /Game/HimalayanTruckSim/Materials/Landscape/M_HTS_LandscapeAuto save ground")); return; }
			bool bSave = false, bGround = false;
			for (int32 I = 1; I < Args.Num(); ++I) { bSave |= Args[I].Equals(TEXT("save"), ESearchCase::IgnoreCase); bGround |= Args[I].Equals(TEXT("ground"), ESearchCase::IgnoreCase); }
			UMaterial* M = LoadObject<UMaterial>(nullptr, *Args[0]);
			UE_LOG(LogHtsWeatherAssets, Log, TEXT("%s"), M ? *UHtsWeatherAssets::HookWeatherSurface(M, bSave, true, bGround) : *FString::Printf(TEXT("%s: not hooked: no such material (a material instance takes its parent's hook)"), *Args[0]));
		}));
}

FString UHtsWeatherAssets::HookWeatherSurfaceByPath(const FString& MaterialPath, bool bSave, bool bGround)
{
	UMaterial* M = MaterialPath.IsEmpty() ? nullptr : LoadObject<UMaterial>(nullptr, *MaterialPath);
	if (!M) return FString::Printf(TEXT("%s: not hooked: no such material (a material instance takes its parent's hook)"), *MaterialPath);
	return HookWeatherSurface(M, bSave, true, bGround);
}

FString UHtsWeatherAssets::HookRoadAndGround(bool bSave)
{
	// the road material is the parent of every MI_HTS_Road_* instance; the landscape material is the ground. Rocks, trees and houses have their own materials and are not touched.
	// the landscape is natural ground (31 Oct: Ground fed, no puddles, the ground's roughness floor)
	FString Report = HookWeatherSurfaceByPath(TEXT("/Game/HimalayanTruckSim/Roads/Materials/M_HTS_Road"), bSave) + TEXT("\n");
	Report += HookWeatherSurfaceByPath(TEXT("/Game/HimalayanTruckSim/Materials/Landscape/M_HTS_LandscapeAuto"), bSave, true) + TEXT("\n");
	UE_LOG(LogHtsWeatherAssets, Log, TEXT("%s"), *Report);
	return Report;
}

bool UHtsWeatherAssets::IsWeatherSurfaceConnected(const UMaterial* M)
{
	if (!M) return false;
	for (const TObjectPtr<UMaterialExpression>& E : M->GetExpressions())
		if (const UMaterialExpressionMaterialFunctionCall* C = Cast<UMaterialExpressionMaterialFunctionCall>(E.Get()))
			if (C->MaterialFunction && C->MaterialFunction->GetName() == TEXT("MF_HTS_WeatherSurface"))
				return C->FunctionInputs.Num() >= 2 && C->FunctionInputs[0].Input.Expression && C->FunctionInputs[1].Input.Expression;
	return false;
}
