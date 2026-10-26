#include "HtsInfraMaterials.h"
#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenCore.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "FileHelpers.h"
#include "Modules/ModuleManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "TextureCompiler.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"

/**
 * -Task=InfraMaterials -Dest=</Game/Folder>[,</Game/Folder2>] [-Textures=</Game/HimalayanTruckSim/Infra/Textures>] [-Replace]
 * Makes the kit materials in every Dest folder (the FBX import of a kit looks for a material of the FBX slot name in the folder of the mesh). Run it after the texture import. Exit code 0 ok, 2 usage, 5 a failure.
 */
namespace HtsInfraMaterials
{
	namespace
	{
		const TCHAR* const SetNames[] = { TEXT("Concrete"), TEXT("Paint"), TEXT("Metal"), TEXT("Stone"), TEXT("Roof"), TEXT("Rubber") };

		struct FLamp { const TCHAR* Name; FLinearColor Color; };
		const FLamp Lamps[] = { { TEXT("M_HTS_Infra_Lamp_Red"), FLinearColor(1.f, 0.05f, 0.03f) }, { TEXT("M_HTS_Infra_Lamp_Green"), FLinearColor(0.05f, 1.f, 0.15f) },
			{ TEXT("M_HTS_Infra_Lamp_Amber"), FLinearColor(1.f, 0.55f, 0.05f) }, { TEXT("M_HTS_Infra_Lamp_White"), FLinearColor(1.f, 0.95f, 0.85f) } };

		UMaterial* NewMaterial(const FString& Dest, const FString& Name, bool bReplace, UPackage*& Pkg, bool& bKept)
		{
			bKept = false;
			const FString Long = Dest / Name;
			Pkg = CreatePackage(*Long);
			if (UMaterial* Old = FindObject<UMaterial>(Pkg, *Name))
			{
				if (!bReplace) { bKept = true; return Old; }
				Old->GetExpressionCollection().Empty();
				return Old;
			}
			if (FPackageName::DoesPackageExist(Long) && !bReplace) { bKept = true; return nullptr; }
			return NewObject<UMaterial>(Pkg, FName(*Name), RF_Public | RF_Standalone | RF_Transactional);
		}

		template <typename T> T* Add(UMaterial* M) { T* E = NewObject<T>(M); M->GetExpressionCollection().AddExpression(E); return E; }

		UMaterialExpressionConstant* Const(UMaterial* M, float V) { UMaterialExpressionConstant* C = Add<UMaterialExpressionConstant>(M); C->R = V; return C; }
		UMaterialExpressionConstant3Vector* Color(UMaterial* M, const FLinearColor& V) { UMaterialExpressionConstant3Vector* C = Add<UMaterialExpressionConstant3Vector>(M); C->Constant = V; return C; }

		void Finish(UMaterial* M, UPackage* Pkg, TArray<UPackage*>& ToSave, bool bCreated)
		{
			M->PreEditChange(nullptr);
			M->PostEditChange();
			M->MarkPackageDirty();
			if (bCreated) FAssetRegistryModule::AssetCreated(M);
			ToSave.AddUnique(Pkg);
		}
	}

	const TArray<FString>& Names()
	{
		static const TArray<FString> N = []
		{
			TArray<FString> R;
			for (const TCHAR* S : SetNames) R.Add(FString::Printf(TEXT("M_HTS_Infra_%s"), S));
			R.Add(TEXT("M_HTS_Infra_Glass_Clear"));
			for (const FLamp& L : Lamps) R.Add(L.Name);
			R.Add(TEXT("M_HTS_Infra_Display")); R.Add(TEXT("M_HTS_Sign_White")); R.Add(TEXT("M_HTS_Sign_Black"));
			return R;
		}();
		return N;
	}

	const TArray<FString>& Sets()
	{
		static const TArray<FString> S = [] { TArray<FString> R; for (const TCHAR* N : SetNames) R.Add(N); return R; }();
		return S;
	}

	bool Make(const FString& Dest, const FString& TextureFolder, bool bReplace, FResult& Out, FString& Err, bool bSave)
	{
		Out = FResult();
		if (!Dest.StartsWith(TEXT("/Game/")) || Dest.Contains(TEXT("..")) || Dest.Contains(TEXT("\\"))) { Err = FString::Printf(TEXT("the destination '%s' is not a content folder (/Game/...)"), *Dest); return false; }
		if (!TextureFolder.StartsWith(TEXT("/Game/")) || TextureFolder.Contains(TEXT(".."))) { Err = FString::Printf(TEXT("the texture folder '%s' is not a content folder (/Game/...)"), *TextureFolder); return false; }
		// every input first: the 18 textures of the six sets
		TMap<FString, UTexture2D*> Tex;
		for (const FString& S : Sets())
			for (const TCHAR* Suffix : { TEXT("A"), TEXT("N"), TEXT("ORM") })
			{
				const FString Name = FString::Printf(TEXT("T_HTS_Infra_%s_%s"), *S, Suffix);
				UTexture2D* T = LoadObject<UTexture2D>(nullptr, *(TextureFolder / Name + TEXT(".") + Name));
				if (!T) { Err = FString::Printf(TEXT("the texture %s is not imported in %s (import Data/Furniture/InfraTextures first)"), *Name, *TextureFolder); return false; }
				Tex.Add(Name, T);
			}
		TArray<UPackage*> ToSave;
		// the textures say what they hold
		for (const TPair<FString, UTexture2D*>& T : Tex)
		{
			UTexture2D* X = T.Value;
			bool bChanged = false;
			if (T.Key.EndsWith(TEXT("_N")) && (X->CompressionSettings != TC_Normalmap || X->SRGB)) { X->CompressionSettings = TC_Normalmap; X->SRGB = false; bChanged = true; }
			else if (T.Key.EndsWith(TEXT("_ORM")) && (X->CompressionSettings != TC_Masks || X->SRGB)) { X->CompressionSettings = TC_Masks; X->SRGB = false; bChanged = true; }
			if (bChanged) { X->PostEditChange(); X->MarkPackageDirty(); ToSave.AddUnique(X->GetOutermost()); ++Out.Textures; }
		}
		FTextureCompilingManager::Get().FinishAllCompilation();
		const FString D = Dest;
		auto Begin = [&](const FString& Name, UPackage*& Pkg, bool& bKept) -> UMaterial*
		{
			UMaterial* M = NewMaterial(D, Name, bReplace, Pkg, bKept);
			if (bKept) { ++Out.Kept; Out.Messages.Add(Name + TEXT(": kept")); return nullptr; }
			return M;
		};
		for (const FString& S : Sets())
		{
			const FString Name = FString::Printf(TEXT("M_HTS_Infra_%s"), *S);
			UPackage* Pkg = nullptr; bool bKept = false;
			UMaterial* M = Begin(Name, Pkg, bKept);
			if (!M) continue;
			UMaterialExpressionTextureSample* A = Add<UMaterialExpressionTextureSample>(M); A->Texture = Tex[FString::Printf(TEXT("T_HTS_Infra_%s_A"), *S)]; A->SamplerType = SAMPLERTYPE_Color;
			UMaterialExpressionTextureSample* N = Add<UMaterialExpressionTextureSample>(M); N->Texture = Tex[FString::Printf(TEXT("T_HTS_Infra_%s_N"), *S)]; N->SamplerType = SAMPLERTYPE_Normal;
			UMaterialExpressionTextureSample* O = Add<UMaterialExpressionTextureSample>(M); O->Texture = Tex[FString::Printf(TEXT("T_HTS_Infra_%s_ORM"), *S)]; O->SamplerType = SAMPLERTYPE_Masks;
			UMaterialExpressionVertexColor* V = Add<UMaterialExpressionVertexColor>(M);
			UMaterialExpressionMultiply* Mul = Add<UMaterialExpressionMultiply>(M);
			Mul->A.Connect(0, A); Mul->B.Connect(0, V);
			UMaterialEditorOnlyData* E = M->GetEditorOnlyData();
			E->BaseColor.Connect(0, Mul); E->Normal.Connect(0, N);
			E->AmbientOcclusion.Connect(1, O); E->Roughness.Connect(2, O); E->Metallic.Connect(3, O);
			Finish(M, Pkg, ToSave, true);
			++Out.Created; Out.Messages.Add(Name + TEXT(": created"));
		}
		{
			UPackage* Pkg = nullptr; bool bKept = false;
			if (UMaterial* M = Begin(TEXT("M_HTS_Infra_Glass_Clear"), Pkg, bKept))
			{
				M->BlendMode = BLEND_Translucent;
				UMaterialEditorOnlyData* E = M->GetEditorOnlyData();
				E->BaseColor.Connect(0, Color(M, FLinearColor(0.35f, 0.5f, 0.55f))); E->Opacity.Connect(0, Const(M, 0.25f)); E->Roughness.Connect(0, Const(M, 0.05f));
				Finish(M, Pkg, ToSave, true); ++Out.Created; Out.Messages.Add(TEXT("M_HTS_Infra_Glass_Clear: created"));
			}
		}
		for (const FLamp& L : Lamps)
		{
			UPackage* Pkg = nullptr; bool bKept = false;
			UMaterial* M = Begin(L.Name, Pkg, bKept);
			if (!M) continue;
			UMaterialExpressionScalarParameter* Strength = Add<UMaterialExpressionScalarParameter>(M); Strength->ParameterName = TEXT("Strength"); Strength->DefaultValue = 4.f;
			UMaterialExpressionMultiply* Mul = Add<UMaterialExpressionMultiply>(M);
			Mul->A.Connect(0, Color(M, L.Color)); Mul->B.Connect(0, Strength);
			M->GetEditorOnlyData()->EmissiveColor.Connect(0, Mul);
			Finish(M, Pkg, ToSave, true); ++Out.Created; Out.Messages.Add(FString(L.Name) + TEXT(": created"));
		}
		{
			UPackage* Pkg = nullptr; bool bKept = false;
			if (UMaterial* M = Begin(TEXT("M_HTS_Infra_Display"), Pkg, bKept))
			{
				UMaterialExpressionTextureSampleParameter2D* T = Add<UMaterialExpressionTextureSampleParameter2D>(M); T->ParameterName = TEXT("Display");
				T->Texture = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
				UMaterialExpressionScalarParameter* B = Add<UMaterialExpressionScalarParameter>(M); B->ParameterName = TEXT("Brightness"); B->DefaultValue = 0.f;
				UMaterialExpressionMultiply* Mul = Add<UMaterialExpressionMultiply>(M);
				Mul->A.Connect(0, T); Mul->B.Connect(0, B);
				M->GetEditorOnlyData()->EmissiveColor.Connect(0, Mul);
				Finish(M, Pkg, ToSave, true); ++Out.Created; Out.Messages.Add(TEXT("M_HTS_Infra_Display: created"));
			}
		}
		for (const TPair<const TCHAR*, FLinearColor>& Ink : { TPair<const TCHAR*, FLinearColor>(TEXT("M_HTS_Sign_White"), FLinearColor(0.82f, 0.82f, 0.78f)), TPair<const TCHAR*, FLinearColor>(TEXT("M_HTS_Sign_Black"), FLinearColor(0.02f, 0.02f, 0.02f)) })
		{
			UPackage* Pkg = nullptr; bool bKept = false;
			UMaterial* M = Begin(Ink.Key, Pkg, bKept);
			if (!M) continue;
			UMaterialEditorOnlyData* E = M->GetEditorOnlyData();
			E->BaseColor.Connect(0, Color(M, Ink.Value)); E->Roughness.Connect(0, Const(M, 0.45f));
			Finish(M, Pkg, ToSave, true); ++Out.Created; Out.Messages.Add(FString(Ink.Key) + TEXT(": created"));
		}
		if (bSave && !UEditorLoadingAndSavingUtils::SavePackages(ToSave, false)) { Err = TEXT("a package could not be saved"); return false; }
		return true;
	}
}

namespace
{
	int32 InfraMaterialsMain(const FString& Params)
	{
		FString Dest, Textures = TEXT("/Game/HimalayanTruckSim/Infra/Textures");
		FParse::Value(*Params, TEXT("Dest="), Dest);
		FParse::Value(*Params, TEXT("Textures="), Textures);
		const bool bReplace = FParse::Param(*Params, TEXT("Replace"));
		TArray<FString> Folders;
		Dest.ParseIntoArray(Folders, TEXT(","), true);
		if (Folders.IsEmpty()) { UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=InfraMaterials -Dest=</Game/Folder>[,</Game/Folder2>] [-Textures=</Game/...>] [-Replace]")); return 2; }
		int32 Failed = 0;
		for (const FString& F : Folders)
		{
			HtsInfraMaterials::FResult R;
			FString Err;
			if (!HtsInfraMaterials::Make(F.TrimStartAndEnd(), Textures, bReplace, R, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("infra materials: %s: %s"), *F, *Err); ++Failed; continue; }
			for (const FString& M : R.Messages) UE_LOG(LogHtsWorldGen, Log, TEXT("infra materials: %s/%s"), *F, *M);
			UE_LOG(LogHtsWorldGen, Log, TEXT("infra materials: %s: %d created, %d kept, %d texture settings changed"), *F, R.Created, R.Kept, R.Textures);
		}
		return Failed > 0 ? 5 : 0;
	}

	FHtsCommandRegistrar GInfraMaterials(TEXT("InfraMaterials"), &InfraMaterialsMain);
}

namespace HtsInfraMaterials
{
	FName LodGroupFor(double MaxDimM, int32 Tris)
	{
		if (Tris < 60 || !(MaxDimM >= 0.0)) return NAME_None;
		return MaxDimM > 6.0 ? FName(TEXT("LargeProp")) : FName(TEXT("SmallProp"));
	}

	bool SetLodGroups(const FString& Folder, FResult& Out, FString& Err, bool bSave)
	{
		Out = FResult();
		if (!Folder.StartsWith(TEXT("/Game/")) || Folder.Contains(TEXT(".."))) { Err = FString::Printf(TEXT("'%s' is not a content folder (/Game/...)"), *Folder); return false; }
		FAssetRegistryModule& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
		TArray<FAssetData> Assets;
		Registry.Get().GetAssetsByPath(FName(*Folder), Assets, true);
		TArray<UPackage*> ToSave;
		for (const FAssetData& A : Assets)
		{
			if (A.AssetClassPath != UStaticMesh::StaticClass()->GetClassPathName()) continue;
			UStaticMesh* M = Cast<UStaticMesh>(A.GetAsset());
			if (!M) continue;
			const FBox Box = M->GetBoundingBox();
			const double Dim = FMath::Max3(Box.GetSize().X, Box.GetSize().Y, Box.GetSize().Z) * 0.01;
			const FName Group = LodGroupFor(Dim, M->GetNumTriangles(0));
			if (M->LODGroup == Group) { ++Out.Kept; continue; }
			M->SetLODGroup(Group, true);
			M->MarkPackageDirty();
			ToSave.AddUnique(M->GetOutermost());
			++Out.Created;
			Out.Messages.Add(FString::Printf(TEXT("%s: %s (%.1f m, %d triangles)"), *M->GetName(), *Group.ToString(), Dim, M->GetNumTriangles(0)));
		}
		if (bSave && !ToSave.IsEmpty() && !UEditorLoadingAndSavingUtils::SavePackages(ToSave, false)) { Err = TEXT("a package could not be saved"); return false; }
		return true;
	}
}

namespace
{
	/** -Task=InfraMeshes -Dest=</Game/Folder>[,...]: the LOD group of the kit meshes (run after the mesh import). */
	int32 InfraMeshesMain(const FString& Params)
	{
		FString Dest;
		FParse::Value(*Params, TEXT("Dest="), Dest);
		TArray<FString> Folders;
		Dest.ParseIntoArray(Folders, TEXT(","), true);
		if (Folders.IsEmpty()) { UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=InfraMeshes -Dest=</Game/Folder>[,</Game/Folder2>]")); return 2; }
		int32 Failed = 0;
		for (const FString& F : Folders)
		{
			HtsInfraMaterials::FResult R;
			FString Err;
			if (!HtsInfraMaterials::SetLodGroups(F.TrimStartAndEnd(), R, Err)) { UE_LOG(LogHtsWorldGen, Error, TEXT("infra meshes: %s: %s"), *F, *Err); ++Failed; continue; }
			for (const FString& M : R.Messages) UE_LOG(LogHtsWorldGen, Log, TEXT("infra meshes: %s"), *M);
			UE_LOG(LogHtsWorldGen, Log, TEXT("infra meshes: %s: %d changed, %d already right"), *F, R.Created, R.Kept);
		}
		return Failed > 0 ? 5 : 0;
	}

	FHtsCommandRegistrar GInfraMeshes(TEXT("InfraMeshes"), &InfraMeshesMain);
}
