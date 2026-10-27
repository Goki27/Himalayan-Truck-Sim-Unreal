#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenCore.h"

#include "AssetToolsModule.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Factories/MaterialFactoryNew.h"
#include "Factories/MaterialInstanceConstantFactoryNew.h"
#include "IAssetTools.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionPerInstanceRandom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialInstanceConstant.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "MeshDescription.h"
#include "StaticMeshResources.h"
#include "MaterialShared.h"
#include "PhysicsEngine/BodySetup.h"
#include "RHIShaderPlatform.h"
#include "ShaderCompiler.h"
#include "UObject/SavePackage.h"

/**
 * -Task=BuildTreeAssets [-Folder=/Game/HimalayanTruckSim/Vegetation/Trees] [-Rebuild] [-Report=<file>]
 *
 * The materials and the final settings of the Himalayan conifers (deodar CO_Deodar_01..04, hemlock CO_Hemlock_01..03) after the headless import of their FBX files and textures
 * (-Task=ImportAssets, manifest in Docs/ASSET_INVENTORY.md; textures T_<Species>_{Needle,Bark}_{D,N} and T_<Species>_Bill_<nn>_D, meshes with the objects _LOD0 .. _LOD3 of one FBX):
 *   - the texture settings (normal maps, alpha coverage kept through the mips, no alpha on the bark)
 *   - three master materials: M_HTS_ConiferNeedle (masked, two sided, tint by instance, wind), M_HTS_ConiferBark (wind), M_HTS_ConiferBillboard (masked, two sided, tint by instance)
 *   - one instance per mesh slot (MI_HTS_<Species>_{Needle,Bark,Bill_<nn>}), put on the slots by their names
 *   - LOD screen sizes 1.0 / 0.30 / 0.12 / 0.045, no collision, no ray tracing geometry (a million instances must not become a million physics bodies)
 * The wind reads the vertex colour of the meshes (Docs/HTS_WORLDGEN_PLUGIN.md I129): R = stem sway weight, G = random phase of a card, B = flutter weight (0 where a card is fixed, 1 at its far end).
 * Everything is created in place when it is missing and updated when it exists (the meshes of the forest keep pointing at the same assets); -Rebuild redraws the master materials.
 * Exit code: 0 all built, 5 a mesh or a texture is missing.
 */
namespace
{
	const TCHAR* DefaultFolder = TEXT("/Game/HimalayanTruckSim/Vegetation/Trees");

	struct FSpecies { const TCHAR* Name; int32 Variants; FLinearColor NeedleA, NeedleB, Bark; float Brightness; };
	const FSpecies GSpecies[] = {
		{ TEXT("Deodar"), 4, FLinearColor(0.50f, 0.68f, 0.66f), FLinearColor(0.64f, 0.76f, 0.60f), FLinearColor(0.55f, 0.50f, 0.45f), 0.95f },       // the blue-green of the deodar
		{ TEXT("Hemlock"), 3, FLinearColor(0.40f, 0.58f, 0.46f), FLinearColor(0.52f, 0.66f, 0.42f), FLinearColor(0.38f, 0.33f, 0.28f), 0.90f },      // darker hemlock needles, dark bark
	};

	/** The wind of a tree in world space (cm): the stem sways with the square of the height (R), a card flutters from its fixed end (B) with its own phase (G). */
	const TCHAR* WindCode = TEXT(R"HLSL(
float ph = Ph * 6.2831853;
float tt = Tm * Speed + ph;
float sway = VCR * Strength * (0.65 * sin(tt) + 0.35 * sin(tt * 2.3 + 1.7) + 0.35);
float2 dir = normalize(float2(DirX, DirY) + float2(1e-4, 1e-4));
float fl = VCB * Flutter * sin(Tm * Speed * 6.0 + VCG * 25.0 + ph);
return float3(dir * sway, 0.0) + float3(float2(-dir.y, dir.x) * fl, fl * 0.5);
)HLSL");

	template <class T>
	T* Make(UMaterial* M, int32 X, int32 Y)
	{
		T* E = NewObject<T>(M);
		E->MaterialExpressionEditorX = X;
		E->MaterialExpressionEditorY = Y;
		M->GetExpressionCollection().AddExpression(E);
		return E;
	}

	UMaterialExpressionTextureSampleParameter2D* TexParam(UMaterial* M, const TCHAR* Name, UTexture* Default, EMaterialSamplerType Sampler, int32 X, int32 Y)
	{
		UMaterialExpressionTextureSampleParameter2D* T = Make<UMaterialExpressionTextureSampleParameter2D>(M, X, Y);
		T->ParameterName = Name;
		T->Texture = Default;
		T->SamplerType = Sampler;
		return T;
	}

	UMaterialExpressionVectorParameter* VecParam(UMaterial* M, const TCHAR* Name, FLinearColor V, int32 X, int32 Y)
	{
		UMaterialExpressionVectorParameter* P = Make<UMaterialExpressionVectorParameter>(M, X, Y);
		P->ParameterName = Name;
		P->DefaultValue = V;
		return P;
	}

	UMaterialExpressionScalarParameter* ScalParam(UMaterial* M, const TCHAR* Name, float V, int32 X, int32 Y)
	{
		UMaterialExpressionScalarParameter* P = Make<UMaterialExpressionScalarParameter>(M, X, Y);
		P->ParameterName = Name;
		P->DefaultValue = V;
		return P;
	}

	/** Writes the package of an asset to its .uasset (a silent save: an unattended run shows no dialog). */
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
	T* MakeOrLoad(IAssetTools& Tools, const FString& Folder, const FString& Name, UFactory* Factory, bool& bOutExisted)
	{
		T* Existing = LoadObject<T>(nullptr, *(Folder / Name + TEXT(".") + Name));
		bOutExisted = Existing != nullptr;
		if (Existing) return Existing;
		return Cast<T>(Tools.CreateAsset(Name, Folder, T::StaticClass(), Factory));
	}

	/** The wind displacement as a custom node, vertex colour channels and the material's wind parameters wired in. */
	UMaterialExpressionCustom* AddWind(UMaterial* M)
	{
		UMaterialExpressionVertexColor* Vc = Make<UMaterialExpressionVertexColor>(M, -1400, 700);
		UMaterialExpressionTime* Tm = Make<UMaterialExpressionTime>(M, -1400, 850);
		UMaterialExpressionPerInstanceRandom* Ph = Make<UMaterialExpressionPerInstanceRandom>(M, -1400, 950);
		UMaterialExpressionCustom* C = Make<UMaterialExpressionCustom>(M, -600, 800);
		C->Description = TEXT("HtsConiferWind");
		C->OutputType = CMOT_Float3;
		C->Code = WindCode;
		C->Inputs.Reset();
		auto In = [&](const TCHAR* Name) { FCustomInput I; I.InputName = Name; C->Inputs.Add(I); return C->Inputs.Num() - 1; };
		C->Inputs[In(TEXT("VCR"))].Input.Connect(1, Vc);
		C->Inputs[In(TEXT("VCG"))].Input.Connect(2, Vc);
		C->Inputs[In(TEXT("VCB"))].Input.Connect(3, Vc);
		C->Inputs[In(TEXT("Tm"))].Input.Connect(0, Tm);
		C->Inputs[In(TEXT("Ph"))].Input.Connect(0, Ph);
		C->Inputs[In(TEXT("Strength"))].Input.Connect(0, ScalParam(M, TEXT("WindStrength"), 25.0f, -1000, 1050));
		C->Inputs[In(TEXT("Speed"))].Input.Connect(0, ScalParam(M, TEXT("WindSpeed"), 0.8f, -1000, 1150));
		C->Inputs[In(TEXT("Flutter"))].Input.Connect(0, ScalParam(M, TEXT("WindFlutter"), 4.0f, -1000, 1250));
		C->Inputs[In(TEXT("DirX"))].Input.Connect(0, ScalParam(M, TEXT("WindDirX"), 1.0f, -1000, 1350));
		C->Inputs[In(TEXT("DirY"))].Input.Connect(0, ScalParam(M, TEXT("WindDirY"), 0.3f, -1000, 1450));
		M->GetEditorOnlyData()->WorldPositionOffset.Connect(0, C);
		return C;
	}

	/** base colour = texture rgb x lerp(TintA, TintB, per instance random) x Brightness */
	void AddTintedBaseColor(UMaterial* M, UMaterialExpressionTextureSampleParameter2D* Tex)
	{
		UMaterialExpressionPerInstanceRandom* Rnd = Make<UMaterialExpressionPerInstanceRandom>(M, -1400, 250);
		UMaterialExpressionLinearInterpolate* Tint = Make<UMaterialExpressionLinearInterpolate>(M, -1000, 250);
		Tint->A.Connect(0, VecParam(M, TEXT("TintA"), FLinearColor(0.5f, 0.7f, 0.6f), -1400, 350));
		Tint->B.Connect(0, VecParam(M, TEXT("TintB"), FLinearColor(0.65f, 0.75f, 0.55f), -1400, 450));
		Tint->Alpha.Connect(0, Rnd);
		UMaterialExpressionMultiply* A = Make<UMaterialExpressionMultiply>(M, -700, 100);
		A->A.Connect(0, Tex);
		A->B.Connect(0, Tint);
		UMaterialExpressionMultiply* B = Make<UMaterialExpressionMultiply>(M, -450, 100);
		B->A.Connect(0, A);
		B->B.Connect(0, ScalParam(M, TEXT("Brightness"), 1.0f, -700, 250));
		M->GetEditorOnlyData()->BaseColor.Connect(0, B);
	}

	void Finish(UMaterial* M)
	{
		M->bUsedWithInstancedStaticMeshes = true;
		M->PreEditChange(nullptr);
		M->PostEditChange();
	}

	UMaterial* BuildNeedle(UMaterial* M, UTexture* D, UTexture* N, bool bWind = true)
	{
		M->GetExpressionCollection().Empty();
		M->BlendMode = BLEND_Masked;
		M->TwoSided = true;
		M->OpacityMaskClipValue = 0.35f;
		UMaterialExpressionTextureSampleParameter2D* Tex = TexParam(M, TEXT("NeedleD"), D, SAMPLERTYPE_Color, -1700, 0);
		UMaterialExpressionTextureSampleParameter2D* Nrm = TexParam(M, TEXT("NeedleN"), N, SAMPLERTYPE_Normal, -1700, 500);
		AddTintedBaseColor(M, Tex);
		M->GetEditorOnlyData()->OpacityMask.Connect(4, Tex);
		M->GetEditorOnlyData()->Normal.Connect(0, Nrm);
		UMaterialExpressionConstant* Rough = Make<UMaterialExpressionConstant>(M, -300, 400);
		Rough->R = 0.85f;
		M->GetEditorOnlyData()->Roughness.Connect(0, Rough);
		if (bWind) AddWind(M);
		Finish(M);
		return M;
	}

	UMaterial* BuildBark(UMaterial* M, UTexture* D, UTexture* N, bool bWind = true)
	{
		M->GetExpressionCollection().Empty();
		M->BlendMode = BLEND_Opaque;
		UMaterialExpressionTextureSampleParameter2D* Tex = TexParam(M, TEXT("BarkD"), D, SAMPLERTYPE_Color, -1700, 0);
		UMaterialExpressionTextureSampleParameter2D* Nrm = TexParam(M, TEXT("BarkN"), N, SAMPLERTYPE_Normal, -1700, 500);
		AddTintedBaseColor(M, Tex);
		M->GetEditorOnlyData()->Normal.Connect(0, Nrm);
		UMaterialExpressionConstant* Rough = Make<UMaterialExpressionConstant>(M, -300, 400);
		Rough->R = 0.9f;
		M->GetEditorOnlyData()->Roughness.Connect(0, Rough);
		if (bWind) AddWind(M);
		Finish(M);
		return M;
	}

	UMaterial* BuildBillboard(UMaterial* M, UTexture* D)
	{
		M->GetExpressionCollection().Empty();
		M->BlendMode = BLEND_Masked;
		M->TwoSided = true;
		M->OpacityMaskClipValue = 0.40f;
		UMaterialExpressionTextureSampleParameter2D* Tex = TexParam(M, TEXT("AtlasD"), D, SAMPLERTYPE_Color, -1700, 0);
		AddTintedBaseColor(M, Tex);
		M->GetEditorOnlyData()->OpacityMask.Connect(4, Tex);
		UMaterialExpressionConstant* Rough = Make<UMaterialExpressionConstant>(M, -300, 400);
		Rough->R = 0.9f;
		M->GetEditorOnlyData()->Roughness.Connect(0, Rough);
		Finish(M);
		return M;
	}

	UTexture2D* TextureAt(const FString& Folder, const FString& Name, bool& bMissing)
	{
		UTexture2D* T = LoadObject<UTexture2D>(nullptr, *(Folder / TEXT("Textures") / Name + TEXT(".") + Name));
		if (!T) bMissing = true;
		return T;
	}

	/** Sets the settings of a texture by its name: normal maps, alpha coverage, no alpha on the bark. */
	void SetTextureSettings(UTexture2D* T)
	{
		const FString N = T->GetName();
		if (N.EndsWith(TEXT("_N")))
		{
			T->CompressionSettings = TC_Normalmap;
			T->SRGB = false;
		}
		else
		{
			T->SRGB = true;
			if (N.Contains(TEXT("_Bark_"))) T->CompressionNoAlpha = true;
			else                                                     // needle cards and billboards: the share of opaque texels is kept through the mips, so a far tree does not thin out
			{
				T->bDoScaleMipsForAlphaCoverage = true;
				T->AlphaCoverageThresholds = FVector4(0.0, 0.0, 0.0, 0.4);
			}
		}
		T->Filter = TF_Default;
		T->PostEditChange();
		Save(T);
	}

	int32 BuildTreeAssetsMain(const FString& Params)
	{
		FString Folder = DefaultFolder, ReportFile;
		FParse::Value(*Params, TEXT("Folder="), Folder);
		FParse::Value(*Params, TEXT("Report="), ReportFile);
		const bool bRebuild = FParse::Param(*Params, TEXT("Rebuild"));
		FString Report;
		bool bMissing = false;
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();

		// nothing is created in a folder that holds no tree (a mistyped -Folder made 20 junk assets in the first break test)
		if (!FPackageName::DoesPackageExist(Folder / TEXT("CO_Deodar_01")) && !FPackageName::DoesPackageExist(Folder / TEXT("_import") / TEXT("CO_Deodar_01_LOD0")))
		{
			Report += FString::Printf(TEXT("no tree meshes in %s (import them first: -Task=ImportAssets with Tools/blender/trees/import_trees.tsv)\n"), *Folder);
			UE_LOG(LogHtsWorldGen, Error, TEXT("tree assets: %s"), *Report);
			if (!ReportFile.IsEmpty()) FFileHelper::SaveStringToFile(Report, *ReportFile);
			return 5;
		}

		// textures
		TMap<FString, UTexture2D*> Tex;
		for (const FSpecies& S : GSpecies)
		{
			TArray<FString> Names = { FString::Printf(TEXT("T_%s_Needle_D"), S.Name), FString::Printf(TEXT("T_%s_Needle_N"), S.Name), FString::Printf(TEXT("T_%s_Bark_D"), S.Name), FString::Printf(TEXT("T_%s_Bark_N"), S.Name) };
			for (int32 V = 1; V <= S.Variants; ++V) Names.Add(FString::Printf(TEXT("T_%s_Bill_%02d_D"), S.Name, V));
			for (const FString& N : Names)
			{
				UTexture2D* T = TextureAt(Folder, N, bMissing);
				if (!T) { Report += FString::Printf(TEXT("MISSING texture %s\n"), *N); continue; }
				SetTextureSettings(T);
				Tex.Add(N, T);
			}
		}

		// master materials
		UTexture* WhiteTex = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
		UTexture* FlatNormal = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineMaterials/DefaultNormal.DefaultNormal"));
		bool bExisted = false;
		UMaterial* Needle = MakeOrLoad<UMaterial>(Tools, Folder, TEXT("M_HTS_ConiferNeedle"), NewObject<UMaterialFactoryNew>(), bExisted);
		if (Needle && (!bExisted || bRebuild)) { BuildNeedle(Needle, WhiteTex, FlatNormal); Report += Save(Needle) ? TEXT("built M_HTS_ConiferNeedle\n") : TEXT("FAILED to save M_HTS_ConiferNeedle\n"); }
		UMaterial* Bark = MakeOrLoad<UMaterial>(Tools, Folder, TEXT("M_HTS_ConiferBark"), NewObject<UMaterialFactoryNew>(), bExisted);
		if (Bark && (!bExisted || bRebuild)) { BuildBark(Bark, WhiteTex, FlatNormal); Report += Save(Bark) ? TEXT("built M_HTS_ConiferBark\n") : TEXT("FAILED to save M_HTS_ConiferBark\n"); }
		UMaterial* Bill = MakeOrLoad<UMaterial>(Tools, Folder, TEXT("M_HTS_ConiferBillboard"), NewObject<UMaterialFactoryNew>(), bExisted);
		if (Bill && (!bExisted || bRebuild)) { BuildBillboard(Bill, WhiteTex); Report += Save(Bill) ? TEXT("built M_HTS_ConiferBillboard\n") : TEXT("FAILED to save M_HTS_ConiferBillboard\n"); }
		if (!Needle || !Bark || !Bill) { Report += TEXT("FAILED: a master material could not be created\n"); UE_LOG(LogHtsWorldGen, Error, TEXT("%s"), *Report); return 5; }

		// instances and meshes
		auto Instance = [&](const FString& Name, UMaterial* Parent, TFunction<void(UMaterialInstanceConstant*)> Fill) -> UMaterialInstanceConstant*
		{
			bool bHad = false;
			UMaterialInstanceConstant* Mi = MakeOrLoad<UMaterialInstanceConstant>(Tools, Folder, Name, NewObject<UMaterialInstanceConstantFactoryNew>(), bHad);
			if (!Mi) return nullptr;
			Mi->SetParentEditorOnly(Parent);
			Fill(Mi);
			Mi->PostEditChange();
			if (!Save(Mi)) Report += FString::Printf(TEXT("FAILED to save %s\n"), *Name);
			return Mi;
		};
		auto SetTex = [](UMaterialInstanceConstant* Mi, const TCHAR* Param, UTexture* T) { if (T) Mi->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(Param), T); };
		int32 Meshes = 0, Slots = 0;
		for (const FSpecies& S : GSpecies)
		{
			UMaterialInstanceConstant* MiNeedle = Instance(FString::Printf(TEXT("MI_HTS_%s_Needle"), S.Name), Needle, [&](UMaterialInstanceConstant* Mi)
			{
				SetTex(Mi, TEXT("NeedleD"), Tex.FindRef(FString::Printf(TEXT("T_%s_Needle_D"), S.Name))); SetTex(Mi, TEXT("NeedleN"), Tex.FindRef(FString::Printf(TEXT("T_%s_Needle_N"), S.Name)));
				Mi->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("TintA")), S.NeedleA); Mi->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("TintB")), S.NeedleB);
				Mi->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Brightness")), S.Brightness);
			});
			UMaterialInstanceConstant* MiBark = Instance(FString::Printf(TEXT("MI_HTS_%s_Bark"), S.Name), Bark, [&](UMaterialInstanceConstant* Mi)
			{
				SetTex(Mi, TEXT("BarkD"), Tex.FindRef(FString::Printf(TEXT("T_%s_Bark_D"), S.Name))); SetTex(Mi, TEXT("BarkN"), Tex.FindRef(FString::Printf(TEXT("T_%s_Bark_N"), S.Name)));
				Mi->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("TintA")), S.Bark); Mi->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("TintB")), S.Bark * 1.15f);
			});
			for (int32 V = 1; V <= S.Variants; ++V)
			{
				UMaterialInstanceConstant* MiBill = Instance(FString::Printf(TEXT("MI_HTS_%s_Bill_%02d"), S.Name, V), Bill, [&](UMaterialInstanceConstant* Mi)
				{
					SetTex(Mi, TEXT("AtlasD"), Tex.FindRef(FString::Printf(TEXT("T_%s_Bill_%02d_D"), S.Name, V)));
					Mi->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("TintA")), S.NeedleA * 1.1f); Mi->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("TintB")), S.NeedleB * 1.1f);
					Mi->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Brightness")), S.Brightness);
				});

				// the FBX import made one mesh per LOD object (Folder/_import/CO_<S>_<VV>_LOD<n>): the tree is the LOD0 mesh duplicated, with the mesh descriptions of the other three as its LODs 1 to 3
				const FString MeshName = FString::Printf(TEXT("CO_%s_%02d"), S.Name, V);
				UStaticMesh* Parts[5] = { nullptr, nullptr, nullptr, nullptr, nullptr };
				int32 NumParts = 0;                                                                   // 4 levels (deodar) or 5 (hemlock: a full detail LOD0 near the camera)
				for (int32 L = 0; L < 5; ++L)
				{
					const FString PartName = FString::Printf(TEXT("%s_LOD%d"), *MeshName, L);
					Parts[L] = LoadObject<UStaticMesh>(nullptr, *(Folder / TEXT("_import") / PartName + TEXT(".") + PartName));
					if (!Parts[L]) break;
					NumParts = L + 1;
				}
				const bool bHaveParts = NumParts >= 4;
				UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *(Folder / MeshName + TEXT(".") + MeshName));
				if (!bHaveParts && !(Mesh && Mesh->GetNumSourceModels() >= 4)) { Report += FString::Printf(TEXT("MISSING import meshes of %s (_import/%s_LOD0..3) and no finished mesh\n"), *MeshName, *MeshName); bMissing = true; continue; }
				if (!Mesh) Mesh = Cast<UStaticMesh>(Tools.DuplicateAsset(MeshName, Folder, Parts[0]));
				if (!Mesh) { Report += FString::Printf(TEXT("FAILED to make %s\n"), *MeshName); bMissing = true; continue; }
				++Meshes;
				if (bHaveParts)                                                                       // (a rerun without the import meshes only sets the materials and the flags again)
				{
					const FString BillSlot = FString::Printf(TEXT("HTS_%s_Bill_%02d"), S.Name, V);
					TArray<FStaticMaterial>& Mats0 = Mesh->GetStaticMaterials();
					Mats0.SetNum(2);                                                                  // slot 0 = bark, 1 = needles of LOD0 (the same names in LOD1 and LOD2), 2 = billboard (LOD3 only)
					const TArray<FStaticMaterial>& P0 = Parts[0]->GetStaticMaterials();
					for (int32 K = 0; K < 2 && K < P0.Num(); ++K) Mats0[K] = P0[K];
					Mats0.Add(FStaticMaterial(MiBill, FName(*BillSlot), FName(*BillSlot)));
					Mesh->SetNumSourceModels(NumParts);
					Mesh->SetLODGroup(NAME_None);                                                     // no LOD group: its percentages would rebuild the LODs from LOD0 (the first run made 50 % / 25 % / 12 % copies of LOD0)
					for (int32 L = 0; L < NumParts; ++L)
					{
						if (L > 0)
						{
							FMeshDescription* Dst = Mesh->CreateMeshDescription(L);
							const FMeshDescription* Src = Parts[L]->GetMeshDescription(0);
							if (!Dst || !Src) { Report += FString::Printf(TEXT("%s: no mesh description for LOD %d\n"), *MeshName, L); bMissing = true; continue; }
							*Dst = *Src;
							Mesh->GetSourceModel(L).BuildSettings = Mesh->GetSourceModel(0).BuildSettings;
							Mesh->CommitMeshDescription(L);
						}
						FMeshReductionSettings& Red = Mesh->GetSourceModel(L).ReductionSettings;      // the LODs are our own meshes: nothing is reduced
						Red.PercentTriangles = 1.0f; Red.PercentVertices = 1.0f; Red.MaxDeviation = 0.0f; Red.PixelError = 0.0f;
						Mesh->GetSourceModel(L).BuildSettings.bRecomputeNormals = false;                  // the normals of the cards and of the billboard (pointing up) are made in Blender
					}
				}
				const TArray<FStaticMaterial>& Mats = Mesh->GetStaticMaterials();
				for (int32 K = 0; K < Mats.Num(); ++K)
				{
					const FString Slot = Mats[K].MaterialSlotName.ToString();
					UMaterialInterface* Pick = Slot.Contains(TEXT("Bill")) ? Cast<UMaterialInterface>(MiBill) : Slot.Contains(TEXT("Needle")) ? Cast<UMaterialInterface>(MiNeedle) : Slot.Contains(TEXT("Bark")) ? Cast<UMaterialInterface>(MiBark) : nullptr;
					if (Pick) { Mesh->SetMaterial(K, Pick); ++Slots; }
					else Report += FString::Printf(TEXT("%s: slot %d '%s' matches no tree material\n"), *MeshName, K, *Slot);
				}
				const float Screen4[] = { 1.0f, 0.30f, 0.12f, 0.045f }, Screen5[] = { 1.0f, 0.75f, 0.30f, 0.12f, 0.045f };
				const float* Screen = Mesh->GetNumSourceModels() >= 5 ? Screen5 : Screen4;
				Mesh->SetAutoComputeLODScreenSize(false);
				for (int32 L = 0; L < Mesh->GetNumSourceModels() && L < 5; ++L) Mesh->GetSourceModel(L).ScreenSize.Default = Screen[L];
				if (UBodySetup* Body = Mesh->GetBodySetup()) Body->RemoveSimpleCollision();
				Mesh->bSupportRayTracing = false;
				Mesh->NaniteSettings.bEnabled = false;                                                // the project imports with Nanite on: masked foliage with wind (WPO) is not for Nanite, and its fallback mesh was a half-size copy of LOD0
				Mesh->PostEditChange();
				const FBox B = Mesh->GetBoundingBox();
				FString Tris;
				FString Desc;
				FString Secs;
				const FMeshReductionSettings& R0 = Mesh->GetSourceModel(0).ReductionSettings; const FMeshBuildSettings& B0 = Mesh->GetSourceModel(0).BuildSettings;
				Report += FString::Printf(TEXT("  LOD0 settings: reduction %.2f/%.2f dev %.2f px %.1f, removeDegenerates %d, recomputeNormals %d, nanite %d, lodgroup %s\n"), R0.PercentTriangles, R0.PercentVertices, R0.MaxDeviation, R0.PixelError,B0.bRemoveDegenerates ? 1 : 0, B0.bRecomputeNormals ? 1 : 0, Mesh->NaniteSettings.bEnabled ? 1 : 0, *Mesh->LODGroup.ToString());
				if (const FStaticMeshRenderData* Rd = Mesh->GetRenderData()) for (int32 L = 0; L < Rd->LODResources.Num(); ++L) { Secs += FString::Printf(TEXT(" LOD%d:"), L); for (const FStaticMeshSection& Sec : Rd->LODResources[L].Sections) Secs += FString::Printf(TEXT(" [mat %d tris %d]"), Sec.MaterialIndex, Sec.NumTriangles); }
				for (int32 L = 0; L < Mesh->GetNumSourceModels(); ++L) if (const FMeshDescription* Md = Mesh->GetMeshDescription(L)) Desc += FString::Printf(TEXT("%s%d"), L ? TEXT("/") : TEXT(""), Md->Triangles().Num());
				for (int32 L = 0; L < Mesh->GetNumSourceModels(); ++L) Tris += FString::Printf(TEXT("%s%d"), L ? TEXT("/") : TEXT(""), Mesh->GetNumTriangles(L));
				Report += FString::Printf(TEXT("%s: %d LODs (tris %s) (source description tris %s) sections:%s, %d slots, %.1f x %.1f x %.1f m, base z %.2f m, top z %.1f m%s\n"), *MeshName, Mesh->GetNumSourceModels(), *Tris, *Desc, *Secs, Mats.Num(),
					(B.Max.X - B.Min.X) / 100.0, (B.Max.Y - B.Min.Y) / 100.0, (B.Max.Z - B.Min.Z) / 100.0, B.Min.Z / 100.0, B.Max.Z / 100.0, Mesh->GetNumSourceModels() == 4 ? TEXT("") : TEXT("  <-- fewer than 4 LODs"));
				if (!Save(Mesh)) Report += FString::Printf(TEXT("FAILED to save %s\n"), *MeshName);
			}
		}

		// ---- the Nanite variants (producer's rule 12: the real detail of the source where it is seen). The full detail hemlock (Blender: build_hemlock_hq.py, 0.9-1.0 million triangles) is imported by -Task=ImportAssets into
		// <Folder>/_hq as CO_Hemlock_<VV>_HQ; here it becomes three Nanite meshes (shape preservation none / preserve area / voxelize: CO_Hemlock_<VV>_HQ, _HQA, _HQV), and the finished classic deodar gets a Nanite copy of
		// its LOD0 (CO_Deodar_<VV>_N). Their materials are the masters without wind (Nanite and world position offset are a poor fit, `Docs/HTS_WORLDGEN_PLUGIN.md` I129).
		bool bNaniteStage = false;
		{
			UMaterial* NeedleS = MakeOrLoad<UMaterial>(Tools, Folder, TEXT("M_HTS_ConiferNeedleStatic"), NewObject<UMaterialFactoryNew>(), bExisted);
			if (NeedleS && (!bExisted || bRebuild)) { BuildNeedle(NeedleS, WhiteTex, FlatNormal, false); Report += Save(NeedleS) ? TEXT("built M_HTS_ConiferNeedleStatic\n") : TEXT("FAILED to save M_HTS_ConiferNeedleStatic\n"); }
			UMaterial* BarkS = MakeOrLoad<UMaterial>(Tools, Folder, TEXT("M_HTS_ConiferBarkStatic"), NewObject<UMaterialFactoryNew>(), bExisted);
			if (BarkS && (!bExisted || bRebuild)) { BuildBark(BarkS, WhiteTex, FlatNormal, false); Report += Save(BarkS) ? TEXT("built M_HTS_ConiferBarkStatic\n") : TEXT("FAILED to save M_HTS_ConiferBarkStatic\n"); }
			for (const FSpecies& S : GSpecies)
			{
				UMaterialInstanceConstant* MiNeedleS = nullptr;
				UMaterialInstanceConstant* MiBarkS = nullptr;
				if (NeedleS && BarkS)
				{
					MiNeedleS = Instance(FString::Printf(TEXT("MI_HTS_%s_NeedleStatic"), S.Name), NeedleS, [&](UMaterialInstanceConstant* Mi)
					{
						SetTex(Mi, TEXT("NeedleD"), Tex.FindRef(FString::Printf(TEXT("T_%s_Needle_D"), S.Name))); SetTex(Mi, TEXT("NeedleN"), Tex.FindRef(FString::Printf(TEXT("T_%s_Needle_N"), S.Name)));
						Mi->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("TintA")), S.NeedleA); Mi->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("TintB")), S.NeedleB);
						Mi->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Brightness")), S.Brightness);
					});
					MiBarkS = Instance(FString::Printf(TEXT("MI_HTS_%s_BarkStatic"), S.Name), BarkS, [&](UMaterialInstanceConstant* Mi)
					{
						SetTex(Mi, TEXT("BarkD"), Tex.FindRef(FString::Printf(TEXT("T_%s_Bark_D"), S.Name))); SetTex(Mi, TEXT("BarkN"), Tex.FindRef(FString::Printf(TEXT("T_%s_Bark_N"), S.Name)));
						Mi->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("TintA")), S.Bark); Mi->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("TintB")), S.Bark * 1.15f);
					});
				}
				if (!MiNeedleS || !MiBarkS) continue;
				for (int32 V = 1; V <= S.Variants; ++V)
				{
					struct FNaniteMake { const TCHAR* Suffix; ENaniteShapePreservation Shape; bool bFromHq; };
					const FNaniteMake Makes[] = { { TEXT("HQ"), ENaniteShapePreservation::None, true }, { TEXT("HQA"), ENaniteShapePreservation::PreserveArea, true }, { TEXT("HQV"), ENaniteShapePreservation::Voxelize, true }, { TEXT("N"), ENaniteShapePreservation::None, false } };
					for (const FNaniteMake& Mk : Makes)
					{
						const FString Base = FString::Printf(TEXT("CO_%s_%02d"), S.Name, V);
						const FString HqName = Base + TEXT("_HQ");
						UStaticMesh* Source = Mk.bFromHq ? LoadObject<UStaticMesh>(nullptr, *(Folder / TEXT("_hq") / HqName + TEXT(".") + HqName)) : (FString(S.Name) == TEXT("Deodar") ? LoadObject<UStaticMesh>(nullptr, *(Folder / Base + TEXT(".") + Base)) : nullptr);
						if (!Source) continue;
						const FString Name = Base + TEXT("_") + Mk.Suffix;
						UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *(Folder / Name + TEXT(".") + Name));
						if (!Mesh) Mesh = Cast<UStaticMesh>(Tools.DuplicateAsset(Name, Folder, Source));
						if (!Mesh) { Report += FString::Printf(TEXT("FAILED to make %s\n"), *Name); continue; }
						bNaniteStage = true;
						if (!Mk.bFromHq) { while (Mesh->GetNumSourceModels() > 1) Mesh->SetNumSourceModels(Mesh->GetNumSourceModels() - 1); }       // the Nanite copy of the classic deodar: LOD0 only
						const TArray<FStaticMaterial>& Mats = Mesh->GetStaticMaterials();
						for (int32 K = 0; K < Mats.Num(); ++K)
						{
							const FString Slot = Mats[K].MaterialSlotName.ToString();
							if (Slot.Contains(TEXT("Needle"))) Mesh->SetMaterial(K, MiNeedleS);
							else if (Slot.Contains(TEXT("Bark"))) Mesh->SetMaterial(K, MiBarkS);
							else if (Slot.Contains(TEXT("Bill"))) Mesh->SetMaterial(K, MiNeedleS);
						}
						Mesh->SetLODGroup(NAME_None);
						Mesh->GetSourceModel(0).BuildSettings.bRecomputeNormals = false;
						Mesh->GetSourceModel(0).BuildSettings.bRemoveDegenerates = false;
						Mesh->NaniteSettings.bEnabled = true;
						Mesh->NaniteSettings.ShapePreservation = Mk.Shape;
						if (UBodySetup* Body = Mesh->GetBodySetup()) Body->RemoveSimpleCollision();
						Mesh->bSupportRayTracing = false;
						Mesh->PostEditChange();
						Report += FString::Printf(TEXT("%s: Nanite %d, shape preservation %d, %d source triangles, %d slots\n"), *Name, Mesh->NaniteSettings.bEnabled ? 1 : 0, static_cast<int32>(Mk.Shape), Mesh->GetMeshDescription(0) ? Mesh->GetMeshDescription(0)->Triangles().Num() : 0, Mats.Num());
						if (!Save(Mesh)) Report += FString::Printf(TEXT("FAILED to save %s\n"), *Name);
					}
				}
			}
		}
		if (bNaniteStage) IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(Folder / TEXT("_hq")), false, true);

		// the intermediate import meshes and the materials the importer made from the FBX are not needed any more
		if (!bMissing) IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(Folder / TEXT("_import")), false, true);
		// -Verify (a run WITH a GPU, no -nullrhi): waits for the shader compiler and lists the compile errors of the three masters
		int32 ShaderErrors = 0;
		if (FParse::Param(*Params, TEXT("Verify")))
		{
			for (UMaterial* M : { Needle, Bark, Bill }) M->ForceRecompileForRendering();
			if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
			for (UMaterial* M : { Needle, Bark, Bill })
			{
				FMaterialResource* R = M->GetMaterialResource(SP_PCD3D_SM5);
				if (!R) { Report += FString::Printf(TEXT("%s: no material resource to check\n"), *M->GetName()); continue; }
				const TArray<FString>& E = R->GetCompileErrors();
				ShaderErrors += E.Num();
				Report += FString::Printf(TEXT("%s: %d shader compile errors\n"), *M->GetName(), E.Num());
				for (const FString& L : E) Report += TEXT("    ") + L + TEXT("\n");
			}
		}
		// (the shader compile of the masters needs a shader platform: a -nullrhi run has none, the editor checks it when it opens the materials)
		Report += FString::Printf(TEXT("%d meshes, %d slots set\n"), Meshes, Slots);
		UE_LOG(LogHtsWorldGen, Log, TEXT("tree assets:\n%s"), *Report);
		if (!ReportFile.IsEmpty()) FFileHelper::SaveStringToFile(Report, *ReportFile);
		return (bMissing || ShaderErrors > 0) ? 5 : 0;
	}

	FHtsCommandRegistrar GBuildTreeAssets(TEXT("BuildTreeAssets"), &BuildTreeAssetsMain);
}
