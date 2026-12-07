#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenCore.h"

#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "HAL/IConsoleManager.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "TextureCompiler.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "PhysicsEngine/BodySetup.h"
#include "Factories/FbxImportUI.h"
#include "Factories/FbxStaticMeshImportData.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialInterface.h"
#include "FileHelpers.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Sound/SoundWave.h"
#include "StaticMeshAttributes.h"
#include "UObject/UObjectGlobals.h"

/**
 * -Task=ImportAssets (-Manifest=<file.tsv> | -Folder=<dir> -Dest=</Game/Folder>) [-Prefix=<text>] [-Ext=wav,mp3,...] [-Recursive] [-Replace] [-DryRun] [-Report=<file.tsv>]
 *
 * Headless asset importer for the producer's drops and the old Unity project (no editor window, no script): audio (wav, mp3, ogg, flac), textures and FBX models are imported through the engine's
 * own importers (UAssetImportTask, the same path as the editor), every asset is saved right after its import, one log line per file, a TSV report. Existing assets are skipped unless -Replace.
 *
 *   -Manifest   tab-separated lines: source file <TAB> destination folder (/Game/...) [<TAB> asset name [<TAB> kind]]; lines starting with # and a first line starting with "source" are ignored.
 *               kind = audio | texture | mask | fbx | fbxkit (one static mesh from the whole FBX: _LODn objects become LODs, UCX_ objects collision) | skeletal (mask = a landscape-wide data texture: always replaced, sRGB off, BC7, mip chain, bilinear, never streamed, not capped by -MaxTexture; skeletal = FBX with a rig: character; default: from the extension; fonts are NOT imported here: the font factory needs the Slate application and crashes in a commandlet, import fonts in the editor). An empty name = the file name cleaned to letters, digits and underscores, with the prefix of the kind (audio: SW_).
 *   -Folder     imports every file of the folder with a known extension into -Dest (with -Recursive the sub folders become sub folders of -Dest).
 *   -MaxTexture limits imported textures to that many pixels (MaxTextureSize; 2048 for props and vehicles, 4096 for road and ground sets).
 *   -Prefix     replaces the default name prefix (SW_ for audio, none for the rest).
 *   FBX models become separate static meshes (no combine, no collision, no lightmap UVs, no Nanite; kind fbxkit: Nanite on unless the mesh has glass): the way the Unity-exported trucks were imported.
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

	/** Vertex instances of the source mesh whose colour is not white (0 when the import dropped the vertex colour). */
	int32 ColouredInstances(UStaticMesh* Mesh)
	{
		FMeshDescription Md;
		if (!Mesh || !Mesh->CloneMeshDescription(0, Md)) return -1;
		const TVertexInstanceAttributesConstRef<FVector4f> Colours = FStaticMeshConstAttributes(Md).GetVertexInstanceColors();
		int32 N = 0;
		for (const FVertexInstanceID V : Md.VertexInstances().GetElementIDs()) if (Colours[V] != FVector4f(1.f, 1.f, 1.f, 1.f)) ++N;
		return N;
	}

	UFbxImportUI* MakeFbxOptions(bool bSkeletal, bool bKit = false)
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
			Ui->StaticMeshImportData->bCombineMeshes = bKit;             // kit pieces (kind fbxkit): one static mesh from the whole FBX, with the _LODn objects as its LODs and the UCX_ objects as its collision
			Ui->StaticMeshImportData->bAutoGenerateCollision = false;
			Ui->StaticMeshImportData->bOneConvexHullPerUCX = bKit;       // the UCX_ boxes of a kit piece are hulls already: one hull each (the decomposer of the default path made none)
			Ui->StaticMeshImportData->bGenerateLightmapUVs = false;
			if (bKit) Ui->StaticMeshImportData->VertexColorImportOption = EVertexColorImportOption::Replace;   // the dirt, wear and tint of a kit piece are its vertex colour: the editor config default may be Ignore, and a -Replace import of an existing mesh keeps the options stored in the asset (Hts.Infra.RealAssets)
			Ui->StaticMeshImportData->bBuildNanite = bKit;               // kit pieces are high-poly static props: Nanite (a piece with a glass material is turned off again below: Nanite draws no translucent surfaces)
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
		UFbxImportUI* FbxKitOptions = nullptr;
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
				else if (Todo[I].Kind == TEXT("fbxkit"))
				{
					if (!FbxKitOptions) FbxKitOptions = MakeFbxOptions(false, true);
					Task->Options = FbxKitOptions;
				}
				else if (Todo[I].Kind == TEXT("skeletal"))
				{
					if (!FbxSkeletalOptions) FbxSkeletalOptions = MakeFbxOptions(true);
					Task->Options = FbxSkeletalOptions;
				}
				Tasks.Add(Task);
			}
			// the editor imports FBX through Interchange, which ignores the options above (no UCX_ collision for the kit): a kit chunk takes the legacy importer
			bool bKitChunk = false, bPlainFbx = false;
			for (int32 I = Start; I < End; ++I) { bKitChunk |= Todo[I].Kind == TEXT("fbxkit"); bPlainFbx |= Todo[I].Kind == TEXT("fbx") || Todo[I].Kind == TEXT("skeletal"); }
			if (bKitChunk && bPlainFbx) UE_LOG(LogHtsWorldGen, Warning, TEXT("import: a chunk mixes fbxkit with fbx / skeletal files and all of them take the legacy FBX importer: keep the kinds in separate manifests"));
			IConsoleVariable* InterchangeFbx = IConsoleManager::Get().FindConsoleVariable(TEXT("Interchange.FeatureFlags.Import.FBX"));
			const int32 InterchangeWas = InterchangeFbx ? InterchangeFbx->GetInt() : 1;
			if (bKitChunk && InterchangeFbx) InterchangeFbx->Set(0, ECVF_SetByCode);
			Tools.ImportAssetTasks(Tasks);
			if (bKitChunk && InterchangeFbx) InterchangeFbx->Set(InterchangeWas, ECVF_SetByCode);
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
						if (Todo[I].Kind == TEXT("fbxkit"))                              // the FBX import has no _LODn name rule: the engine's LOD group makes the lower LODs (small props 4, large props 4 with coarser steps)
						{
							Mesh->SetLODGroup(FName(Bounds.BoxExtent.GetMax() * 2.0 > 800.0 ? TEXT("LargeProp") : TEXT("SmallProp")), true);
							bool bGlass = false;
							for (const FStaticMaterial& Slot : Mesh->GetStaticMaterials()) bGlass |= Slot.MaterialSlotName.ToString().Contains(TEXT("_Glass_")) || (Slot.MaterialInterface && Slot.MaterialInterface->GetName().Contains(TEXT("_Glass_")));
							if (bGlass && Mesh->NaniteSettings.bEnabled) { Mesh->NaniteSettings.bEnabled = false; Mesh->PostEditChange(); Info += TEXT("Nanite off (glass); "); }
							Mesh->MarkPackageDirty();
							ToSave.AddUnique(Mesh->GetOutermost());
						}
						// sockets of a vehicle: the rig script writes <Name>_sockets.json beside the FBX ({"Light_Head_L": [x, y, z], ...} in cm, in the space of the Body mesh): the lamp and exhaust sockets of the Body meshes
						const FString SocketFile = FPaths::GetPath(Todo[I].Source) / (FPaths::GetBaseFilename(Todo[I].Source) + TEXT("_sockets.json"));
						FString SocketText;
						TSharedPtr<FJsonObject> SocketJson;
						if (Mesh->GetName().StartsWith(TEXT("Body")) && FFileHelper::LoadFileToString(SocketText, *SocketFile) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(SocketText), SocketJson) && SocketJson.IsValid())
						{
							Mesh->Sockets.Reset();                                                            // a re-import replaces the sockets it made
							for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : SocketJson->Values)
							{
								const TArray<TSharedPtr<FJsonValue>>* Xyz = nullptr;
								if (!Pair.Value->TryGetArray(Xyz) || Xyz->Num() != 3) continue;
								UStaticMeshSocket* Socket = NewObject<UStaticMeshSocket>(Mesh);
								Socket->SocketName = FName(*Pair.Key);
								Socket->RelativeLocation = FVector((*Xyz)[0]->AsNumber(), (*Xyz)[1]->AsNumber(), (*Xyz)[2]->AsNumber());
								Mesh->AddSocket(Socket);
							}
							Mesh->MarkPackageDirty();
							ToSave.AddUnique(Mesh->GetOutermost());
						}
						Info += FString::Printf(TEXT("%s: %d triangles LOD0 (%d LODs), %.2f x %.2f x %.2f m, centre %.3f %.3f %.3f m, %d materials, %d collision shapes, Nanite %d, %d sockets; "), *Mesh->GetName(), Mesh->GetNumTriangles(0), Mesh->GetNumLODs(), Bounds.BoxExtent.X * 0.02, Bounds.BoxExtent.Y * 0.02, Bounds.BoxExtent.Z * 0.02,
							Bounds.Origin.X * 0.01, Bounds.Origin.Y * 0.01, Bounds.Origin.Z * 0.01, Mesh->GetStaticMaterials().Num(), Mesh->GetBodySetup() ? Mesh->GetBodySetup()->AggGeom.GetElementCount() : 0, Mesh->NaniteSettings.bEnabled ? 1 : 0, Mesh->Sockets.Num());
						Info += FString::Printf(TEXT("(%d of the vertex instances are not white); "), ColouredInstances(Mesh));   // the centre shows where the pivot sits (a wheel imports at its hub, pivot at the model origin)
					}
				}
				UE_LOG(LogHtsWorldGen, Log, TEXT("import ok %s -> %s/%s (%d objects) %s"), *Todo[I].Source, *Todo[I].Dest, *Todo[I].Name, Objects.Num(), *Info);
				Report.Add(FString::Printf(TEXT("%s\t%s/%s\tok\t%s"), *Todo[I].Source, *Todo[I].Dest, *Todo[I].Name, *Info));
			}
			// the materials and textures a kit FBX brings with it are not in the task's objects and are not saved by the import: without this the meshes come up grey in the next session
			for (int32 I = Start; I < End; ++I)
			{
				if (Todo[I].Kind != TEXT("fbxkit")) continue;
				const FString KitFolder = Todo[I].Dest + TEXT("/");
				for (TObjectIterator<UPackage> P; P; ++P)
					if (P->IsDirty() && P->GetName().StartsWith(KitFolder)) ToSave.AddUnique(*P);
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
		// kit materials: the FBX carries the base colour and the normal map only; ambient occlusion, roughness and metal come from the packed ORM map the kit script writes (R, G, B), wired once
		TSet<FString> OrmFolders;
		for (const FImportItem& It : Todo)
		{
			if (It.Kind != TEXT("fbxkit") || OrmFolders.Contains(It.Dest)) continue;
			OrmFolders.Add(It.Dest);
			for (const TCHAR* Name : { TEXT("Trim"), TEXT("Concrete") })
			{
				UMaterial* Base = LoadObject<UMaterial>(nullptr, *FString::Printf(TEXT("%s/FuelKit_%s"), *It.Dest, Name));
				UTexture2D* Orm = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("%s/T_FuelKit_%s_ORM"), *It.Dest, Name));
				if (!Base || !Orm || !Base->GetEditorOnlyData()) { UE_LOG(LogHtsWorldGen, Warning, TEXT("import: %s/FuelKit_%s: no ORM wiring (material %s, ORM texture %s)"), *It.Dest, Name, Base ? TEXT("found") : TEXT("missing"), Orm ? TEXT("found") : TEXT("missing")); continue; }
				const UMaterialExpressionTextureSample* Wired = Cast<UMaterialExpressionTextureSample>(Base->GetEditorOnlyData()->Roughness.Expression);
				if (Wired && Wired->Texture == Orm) continue;                  // done by an earlier run
				Orm->SRGB = false; Orm->CompressionSettings = TC_Masks; Orm->PostEditChange();
				UMaterialExpressionTextureSample* Sample = NewObject<UMaterialExpressionTextureSample>(Base);
				Sample->Texture = Orm; Sample->SamplerType = SAMPLERTYPE_Masks;
				Base->GetExpressionCollection().AddExpression(Sample);
				Base->GetEditorOnlyData()->AmbientOcclusion.Connect(1, Sample); Base->GetEditorOnlyData()->Roughness.Connect(2, Sample); Base->GetEditorOnlyData()->Metallic.Connect(3, Sample);
				Base->PreEditChange(nullptr); Base->PostEditChange(); Base->MarkPackageDirty(); Orm->MarkPackageDirty();
				ToSave.AddUnique(Base->GetOutermost()); ToSave.AddUnique(Orm->GetOutermost());
				UE_LOG(LogHtsWorldGen, Log, TEXT("import: %s/FuelKit_%s: ambient occlusion, roughness and metal wired to %s"), *It.Dest, Name, *Orm->GetName());
			}
		}
		if (ToSave.Num() > 0) UEditorLoadingAndSavingUtils::SavePackages(ToSave, false);
		if (!ReportFile.IsEmpty()) FFileHelper::SaveStringArrayToFile(Report, *ReportFile);
		UE_LOG(LogHtsWorldGen, Log, TEXT("import: %d imported, %d failed, %d skipped (exist), %d missing / unknown, %.0f s"), Ok, Failed, Skipped, Missing, FPlatformTime::Seconds() - T0);
		return Failed > 0 ? 5 : 0;
	}

	FHtsCommandRegistrar GImportAssets(TEXT("ImportAssets"), &ImportAssetsMain);
}
