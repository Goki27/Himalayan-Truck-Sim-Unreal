#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenCore.h"

#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "TextureCompiler.h"
#include "Engine/StaticMesh.h"
#include "Factories/FbxImportUI.h"
#include "Factories/FbxStaticMeshImportData.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialInterface.h"
#include "FileHelpers.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Sound/SoundWave.h"
#include "UObject/UObjectGlobals.h"

/**
 * -Task=ImportAssets (-Manifest=<file.tsv> | -Folder=<dir> -Dest=</Game/Folder>) [-Prefix=<text>] [-Ext=wav,mp3,...] [-Recursive] [-Replace] [-DryRun] [-Report=<file.tsv>]
 *
 * Headless asset importer for the producer's drops and the old Unity project (no editor window, no script): audio (wav, mp3, ogg, flac), textures and FBX models are imported through the engine's
 * own importers (UAssetImportTask, the same path as the editor), every asset is saved right after its import, one log line per file, a TSV report. Existing assets are skipped unless -Replace.
 *
 *   -Manifest   tab-separated lines: source file <TAB> destination folder (/Game/...) [<TAB> asset name [<TAB> kind]]; lines starting with # and a first line starting with "source" are ignored.
 *               kind = audio | texture | mask | fbx | skeletal (mask = a landscape-wide data texture: always replaced, sRGB off, BC7, mip chain, bilinear, never streamed, not capped by -MaxTexture; skeletal = FBX with a rig: character; default: from the extension; fonts are NOT imported here: the font factory needs the Slate application and crashes in a commandlet, import fonts in the editor). An empty name = the file name cleaned to letters, digits and underscores, with the prefix of the kind (audio: SW_).
 *   -Folder     imports every file of the folder with a known extension into -Dest (with -Recursive the sub folders become sub folders of -Dest).
 *   -MaxTexture limits imported textures to that many pixels (MaxTextureSize; 2048 for props and vehicles, 4096 for road and ground sets).
 *   -Prefix     replaces the default name prefix (SW_ for audio, none for the rest).
 *   FBX models become separate static meshes (no combine, no collision, no lightmap UVs, no Nanite): the way the Unity-exported trucks were imported.
 * Exit code: 0 all imported or skipped, 2 usage, 5 at least one file failed.
 * Run: UnrealEditor-Cmd.exe <project> -run=HtsWorldGen -Task=ImportAssets -Folder=D:/HimalayanTruckSim_UE/audio -Dest=/Game/HimalayanTruckSim/Audio/ProducerDrop -unattended -nosplash -nullrhi -Multiprocess
 */
namespace
{
	struct FImportItem
	{
		FString Source;
		FString Dest;
		FString Name;
		FString Kind;
	};

	FString KindOfExtension(const FString& FileName)
	{
		const FString Ext = FPaths::GetExtension(FileName).ToLower();
		if (Ext == TEXT("wav") || Ext == TEXT("mp3") || Ext == TEXT("ogg") || Ext == TEXT("flac")) return TEXT("audio");
		if (Ext == TEXT("png") || Ext == TEXT("jpg") || Ext == TEXT("jpeg") || Ext == TEXT("tga") || Ext == TEXT("exr") || Ext == TEXT("hdr") || Ext == TEXT("bmp") || Ext == TEXT("tif") || Ext == TEXT("tiff")) return TEXT("texture");
		if (Ext == TEXT("ttf") || Ext == TEXT("otf")) return TEXT("font");     // recognised only to be skipped with a warning
		if (Ext == TEXT("fbx")) return TEXT("fbx");
		return FString();
	}

	FString CleanName(const FString& FileName)
	{
		FString Out;
		for (const TCHAR C : FPaths::GetBaseFilename(FileName))
		{
			if (C < 128 && FChar::IsAlnum(C)) Out.AppendChar(C);
			else if (!Out.IsEmpty() && !Out.EndsWith(TEXT("_"))) Out.AppendChar(TEXT('_'));
		}
		while (Out.EndsWith(TEXT("_"))) Out.LeftChopInline(1, EAllowShrinking::No);
		return Out.IsEmpty() ? FString(TEXT("asset")) : Out;
	}

	UFbxImportUI* MakeFbxOptions(bool bSkeletal)
	{
		UFbxImportUI* Ui = NewObject<UFbxImportUI>(GetTransientPackage());
		Ui->AddToRoot();
		Ui->bImportMesh = true;
		Ui->bImportAsSkeletal = bSkeletal;
		Ui->bImportMaterials = true;
		Ui->bImportTextures = true;
		Ui->bImportAnimations = false;
		Ui->bAutomatedImportShouldDetectType = false;
		Ui->MeshTypeToImport = bSkeletal ? FBXIT_SkeletalMesh : FBXIT_StaticMesh;
		if (Ui->StaticMeshImportData)
		{
			Ui->StaticMeshImportData->bCombineMeshes = false;
			Ui->StaticMeshImportData->bAutoGenerateCollision = false;
			Ui->StaticMeshImportData->bGenerateLightmapUVs = false;
			Ui->StaticMeshImportData->bBuildNanite = false;
		}
		return Ui;
	}

	int32 ImportAssetsMain(const FString& Params)
	{
		FString Manifest, Folder, Dest, Prefix, ExtList, ReportFile;
		FParse::Value(*Params, TEXT("Manifest="), Manifest);
		FParse::Value(*Params, TEXT("Folder="), Folder);
		FParse::Value(*Params, TEXT("Dest="), Dest);
		const bool bHasPrefix = FParse::Value(*Params, TEXT("Prefix="), Prefix);
		FParse::Value(*Params, TEXT("Ext="), ExtList);
		FParse::Value(*Params, TEXT("Report="), ReportFile);
		const bool bRecursive = FParse::Param(*Params, TEXT("Recursive"));
		const bool bReplace = FParse::Param(*Params, TEXT("Replace"));
		const bool bDryRun = FParse::Param(*Params, TEXT("DryRun"));
		int32 MaxTexture = 0;
		FParse::Value(*Params, TEXT("MaxTexture="), MaxTexture);                // -MaxTexture=2048: imported textures larger than this get MaxTextureSize = 2048 (video memory), the source stays
		if (Manifest.IsEmpty() == Folder.IsEmpty() || (!Folder.IsEmpty() && !Dest.StartsWith(TEXT("/Game"))))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=ImportAssets (-Manifest=<file.tsv> | -Folder=<dir> -Dest=</Game/Folder>) [-Prefix=<text>] [-Ext=wav,mp3,...] [-Recursive] [-Replace] [-DryRun] [-Report=<file.tsv>]"));
			return 2;
		}

		TArray<FImportItem> Items;
		if (!Manifest.IsEmpty())
		{
			TArray<FString> Lines;
			if (!FFileHelper::LoadFileToStringArray(Lines, *Manifest))
			{
				UE_LOG(LogHtsWorldGen, Error, TEXT("import: cannot read the manifest %s"), *Manifest);
				return 2;
			}
			for (const FString& Line : Lines)
			{
				if (Line.IsEmpty() || Line.StartsWith(TEXT("#")) || Line.StartsWith(TEXT("source\t"))) continue;
				TArray<FString> Cols;
				Line.ParseIntoArray(Cols, TEXT("\t"), false);
				if (Cols.Num() < 2) continue;
				FImportItem Item;
				Item.Source = Cols[0];
				Item.Dest = Cols[1];
				if (Cols.Num() > 2) Item.Name = Cols[2];
				Item.Kind = Cols.Num() > 3 && !Cols[3].IsEmpty() ? Cols[3].ToLower() : KindOfExtension(Item.Source);
				Items.Add(Item);
			}
		}
		else
		{
			TSet<FString> Allowed;
			if (!ExtList.IsEmpty())
			{
				TArray<FString> Parts;
				ExtList.ToLower().ParseIntoArray(Parts, TEXT(","), true);
				Allowed.Append(Parts);
			}
			TArray<FString> Files;
			IFileManager::Get().FindFilesRecursive(Files, *Folder, TEXT("*.*"), true, false);
			Files.Sort();
			const FString Root = FPaths::ConvertRelativePathToFull(Folder);
			for (const FString& File : Files)
			{
				const FString Full = FPaths::ConvertRelativePathToFull(File);
				if (!Allowed.IsEmpty() && !Allowed.Contains(FPaths::GetExtension(Full).ToLower())) continue;
				const FString Kind = KindOfExtension(Full);
				if (Kind.IsEmpty()) continue;
				FString Sub = FPaths::GetPath(Full);
				FPaths::MakePathRelativeTo(Sub, *(Root / TEXT("x")));
				if (!bRecursive && !Sub.IsEmpty() && Sub != TEXT(".")) continue;
				FImportItem Item;
				Item.Source = Full;
				Item.Dest = (bRecursive && !Sub.IsEmpty() && Sub != TEXT(".")) ? Dest / Sub : Dest;
				Item.Kind = Kind;
				Items.Add(Item);
			}
		}

		// names: prefix by kind, cleaned file name, a counter when two files of one folder clean to the same name
		TSet<FString> Used;
		TArray<FImportItem> Todo;
		int32 Skipped = 0, Missing = 0;
		for (FImportItem& Item : Items)
		{
			if (!FPaths::FileExists(Item.Source)) { UE_LOG(LogHtsWorldGen, Warning, TEXT("import: missing file %s"), *Item.Source); ++Missing; continue; }
			if (Item.Kind.IsEmpty()) { UE_LOG(LogHtsWorldGen, Warning, TEXT("import: unknown file type %s"), *Item.Source); ++Missing; continue; }
			if (Item.Kind == TEXT("font")) { UE_LOG(LogHtsWorldGen, Warning, TEXT("import: fonts need the editor (the font factory needs Slate): skipped %s"), *Item.Source); ++Missing; continue; }
			if (Item.Name.IsEmpty())
			{
				const FString Pre = bHasPrefix ? Prefix : (Item.Kind == TEXT("audio") ? FString(TEXT("SW_")) : FString());
				Item.Name = Pre + CleanName(Item.Source);
			}
			FString Name = Item.Name;
			for (int32 N = 2; Used.Contains(Item.Dest / Name); ++N) Name = FString::Printf(TEXT("%s_%d"), *Item.Name, N);
			Item.Name = Name;
			Used.Add(Item.Dest / Item.Name);
			if (!bReplace && Item.Kind != TEXT("mask") && FPackageName::DoesPackageExist(Item.Dest / Item.Name)) { ++Skipped; continue; }
			Todo.Add(Item);
		}
		UE_LOG(LogHtsWorldGen, Log, TEXT("import: %d files listed, %d to import, %d already there, %d missing or unknown"), Items.Num(), Todo.Num(), Skipped, Missing);
		if (bDryRun)
		{
			for (const FImportItem& Item : Todo) UE_LOG(LogHtsWorldGen, Log, TEXT("import (dry run): %s %s -> %s/%s"), *Item.Kind, *Item.Source, *Item.Dest, *Item.Name);
			return 0;
		}

		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
		UFbxImportUI* FbxOptions = nullptr;
		UFbxImportUI* FbxSkeletalOptions = nullptr;
		TArray<FString> Report;
		TArray<UPackage*> ToSave;
		int32 Ok = 0, Failed = 0;
		const double T0 = FPlatformTime::Seconds();
		const int32 Chunk = 25;
		for (int32 Start = 0; Start < Todo.Num(); Start += Chunk)
		{
			const int32 End = FMath::Min(Start + Chunk, Todo.Num());
			TArray<UAssetImportTask*> Tasks;
			for (int32 I = Start; I < End; ++I)
			{
				UAssetImportTask* Task = NewObject<UAssetImportTask>(GetTransientPackage());
				Task->AddToRoot();
				Task->Filename = Todo[I].Source;
				Task->DestinationPath = Todo[I].Dest;
				Task->DestinationName = Todo[I].Name;
				Task->bReplaceExisting = bReplace || Todo[I].Kind == TEXT("mask");
				Task->bAutomated = true;
				Task->bSave = true;
				Task->bAsync = false;
				if (Todo[I].Kind == TEXT("fbx"))
				{
					if (!FbxOptions) FbxOptions = MakeFbxOptions(false);
					Task->Options = FbxOptions;
				}
				else if (Todo[I].Kind == TEXT("skeletal"))
				{
					if (!FbxSkeletalOptions) FbxSkeletalOptions = MakeFbxOptions(true);
					Task->Options = FbxSkeletalOptions;
				}
				Tasks.Add(Task);
			}
			Tools.ImportAssetTasks(Tasks);
			for (int32 I = Start; I < End; ++I)
			{
				UAssetImportTask* Task = Tasks[I - Start];
				const TArray<UObject*>& Objects = Task->GetObjects();
				if (Objects.Num() == 0)
				{
					++Failed;
					UE_LOG(LogHtsWorldGen, Error, TEXT("import FAILED %s -> %s/%s"), *Todo[I].Source, *Todo[I].Dest, *Todo[I].Name);
					Report.Add(FString::Printf(TEXT("%s\t%s/%s\tFAILED\t"), *Todo[I].Source, *Todo[I].Dest, *Todo[I].Name));
					continue;
				}
				++Ok;
				FString Info;
				for (UObject* Object : Objects)
				{
					if (USoundWave* Wave = Cast<USoundWave>(Object))
					{
						Info += FString::Printf(TEXT("duration=%.2f s channels=%d rate=%d "), Wave->Duration, static_cast<int32>(Wave->NumChannels), static_cast<int32>(Wave->GetSampleRateForCurrentPlatform()));
						if (Wave->GetName().Contains(TEXT("loop"), ESearchCase::IgnoreCase) && !Wave->bLooping)
						{
							Wave->bLooping = true;
							Wave->MarkPackageDirty();
							ToSave.AddUnique(Wave->GetOutermost());
							Info += TEXT("looping=true ");
						}
					}
					else if (UTexture2D* Texture = Cast<UTexture2D>(Object))
					{
						const int32 Size = FMath::Max(Texture->Source.GetSizeX(), Texture->Source.GetSizeY());
						Info += FString::Printf(TEXT("texture %d px; "), Size);
						if (Todo[I].Kind == TEXT("mask"))
						{
							const double TMask = FPlatformTime::Seconds();
							Texture->SRGB = false;
							Texture->CompressionSettings = TC_BC7;
							Texture->MipGenSettings = TMGS_SimpleAverage;
							Texture->Filter = TF_Bilinear;
							Texture->NeverStream = true;
							Texture->PostEditChange();
							FTextureCompilingManager::Get().FinishAllCompilation();     // the BC7 build on the CPU is the slow part: finished here, not left to the save
							Texture->MarkPackageDirty();
							ToSave.AddUnique(Texture->GetOutermost());
							Info += FString::Printf(TEXT("mask settings applied (sRGB off, BC7, mips, never stream), %.1f s; "), FPlatformTime::Seconds() - TMask);
						}
						else if (MaxTexture > 0 && Size > MaxTexture && Texture->MaxTextureSize != MaxTexture)
						{
							Texture->MaxTextureSize = MaxTexture;
							Texture->MarkPackageDirty();
							ToSave.AddUnique(Texture->GetOutermost());
							Info += FString::Printf(TEXT("MaxTextureSize=%d; "), MaxTexture);
						}
					}
					else if (USkeletalMesh* Skeletal = Cast<USkeletalMesh>(Object))
					{
						Info += FString::Printf(TEXT("%s: skeletal mesh, %d bones; "), *Skeletal->GetName(), Skeletal->GetRefSkeleton().GetNum());
					}
					else if (UMaterialInterface* Material = Cast<UMaterialInterface>(Object))
					{
						// the FBX carries no scalar opacity: a material named *_Glass_* (the rig script names the glass so) becomes translucent with a constant opacity
						UMaterial* Base = Cast<UMaterial>(Material);
						if (Base && Base->GetName().Contains(TEXT("_Glass_")) && !IsTranslucentBlendMode(Base->BlendMode) && Base->GetEditorOnlyData())
						{
							UMaterialExpressionConstant* Opacity = NewObject<UMaterialExpressionConstant>(Base);
							Opacity->R = 0.3f;
							Base->GetExpressionCollection().AddExpression(Opacity);
							Base->GetEditorOnlyData()->Opacity.Expression = Opacity;
							Base->BlendMode = BLEND_Translucent;
							Base->PreEditChange(nullptr);
							Base->PostEditChange();
							Base->MarkPackageDirty();
							ToSave.AddUnique(Base->GetOutermost());
							Info += FString::Printf(TEXT("%s: made translucent; "), *Base->GetName());
						}
						else if (Material->GetName().Contains(TEXT("_Glass_"))) Info += FString::Printf(TEXT("%s: glass, %s, blend %d; "), *Material->GetName(), Base ? TEXT("material") : TEXT("instance"), static_cast<int32>(Material->GetBlendMode()));
					}
					else if (UStaticMesh* Mesh = Cast<UStaticMesh>(Object))
					{
						const FBoxSphereBounds Bounds = Mesh->GetBounds();
						Info += FString::Printf(TEXT("%s: %d triangles LOD0 (%d LODs), %.2f x %.2f x %.2f m, centre %.3f %.3f %.3f m, %d materials; "), *Mesh->GetName(), Mesh->GetNumTriangles(0), Mesh->GetNumLODs(), Bounds.BoxExtent.X * 0.02, Bounds.BoxExtent.Y * 0.02, Bounds.BoxExtent.Z * 0.02,
							Bounds.Origin.X * 0.01, Bounds.Origin.Y * 0.01, Bounds.Origin.Z * 0.01, Mesh->GetStaticMaterials().Num());   // the centre shows where the pivot sits (a wheel imports at its hub, pivot at the model origin)
					}
				}
				UE_LOG(LogHtsWorldGen, Log, TEXT("import ok %s -> %s/%s (%d objects) %s"), *Todo[I].Source, *Todo[I].Dest, *Todo[I].Name, Objects.Num(), *Info);
				Report.Add(FString::Printf(TEXT("%s\t%s/%s\tok\t%s"), *Todo[I].Source, *Todo[I].Dest, *Todo[I].Name, *Info));
			}
			if (ToSave.Num() > 0)
			{
				UEditorLoadingAndSavingUtils::SavePackages(ToSave, false);       // the looping flag was set after the import saved the asset
				ToSave.Reset();
			}
			for (UAssetImportTask* Task : Tasks) Task->RemoveFromRoot();
			CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
			UE_LOG(LogHtsWorldGen, Log, TEXT("import: %d / %d done, %d failed, %.0f s"), End, Todo.Num(), Failed, FPlatformTime::Seconds() - T0);
		}
		if (!ReportFile.IsEmpty()) FFileHelper::SaveStringArrayToFile(Report, *ReportFile);
		UE_LOG(LogHtsWorldGen, Log, TEXT("import: %d imported, %d failed, %d skipped (exist), %d missing / unknown, %.0f s"), Ok, Failed, Skipped, Missing, FPlatformTime::Seconds() - T0);
		return Failed > 0 ? 5 : 0;
	}

	FHtsCommandRegistrar GImportAssets(TEXT("ImportAssets"), &ImportAssetsMain);
}
