#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenCore.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Engine/Texture2D.h"
#include "FileHelpers.h"
#include "Misc/Parse.h"
#include "Modules/ModuleManager.h"
#include "UObject/UObjectGlobals.h"

/**
 * -Task=CapTextures -Path=</Game/Folder> [-Max=2048] [-Small=<part,part,...> -SmallMax=1024] [-DryRun]
 *
 * Caps the video memory of the textures of a folder: every UTexture2D whose source is bigger than the cap gets MaxTextureSize = cap (the source stays, only the streamed / cooked size shrinks).
 * Textures whose package path contains one of the -Small parts take -SmallMax instead of -Max. Saved in chunks; the log gives the estimated video memory before and after (block compression by the
 * compression setting, mips included: an estimate, not the engine's number) and the file sizes stay as they are. Meant for the Vehicle Variety Pack (84 textures of 4096): run on a COPY of the folder.
 * Run: UnrealEditor-Cmd.exe <project> -run=HtsWorldGen -Task=CapTextures -Path=/Game/VehicleVarietyVol2 -Max=2048 -Small=Interior,Carpet,WoodWith -SmallMax=1024 -unattended -nosplash -nullrhi -Multiprocess
 */
namespace
{
	/** Bytes per pixel of the block-compressed format a texture setting ends up in (BC1 0.5, BC3 / BC5 / BC7 1, HDR 8). */
	double BytesPerPixel(const UTexture2D& Texture)
	{
		switch (Texture.CompressionSettings)
		{
		case TC_Normalmap: case TC_BC7: case TC_Alpha: return 1.0;
		case TC_Masks: case TC_Grayscale: return 0.5;
		case TC_HDR: case TC_HDR_Compressed: return 1.0;
		default: return Texture.CompressionNoAlpha ? 0.5 : 1.0;
		}
	}

	double VideoMegabytes(const UTexture2D& Texture, int32 Cap)
	{
		double X = Texture.Source.GetSizeX(), Y = Texture.Source.GetSizeY();
		const double Largest = FMath::Max(X, Y);
		if (Cap > 0 && Largest > Cap) { X *= Cap / Largest; Y *= Cap / Largest; }
		return X * Y * BytesPerPixel(Texture) * (4.0 / 3.0) / (1024.0 * 1024.0);
	}

	int32 CapTexturesMain(const FString& Params)
	{
		FString Path, SmallList;
		int32 Max = 2048, SmallMax = 1024;
		FParse::Value(*Params, TEXT("Path="), Path);
		FParse::Value(*Params, TEXT("Max="), Max);
		FParse::Value(*Params, TEXT("Small="), SmallList);
		FParse::Value(*Params, TEXT("SmallMax="), SmallMax);
		const bool bDryRun = FParse::Param(*Params, TEXT("DryRun"));
		if (!Path.StartsWith(TEXT("/Game")) || Max <= 0)
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("usage: -Task=CapTextures -Path=</Game/Folder> [-Max=2048] [-Small=<part,part,...> -SmallMax=1024] [-DryRun]"));
			return 2;
		}
		TArray<FString> Small;
		SmallList.ParseIntoArray(Small, TEXT(","), true);

		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
		Registry.SearchAllAssets(true);
		FARFilter Filter;
		Filter.PackagePaths.Add(*Path);
		Filter.bRecursivePaths = true;
		Filter.ClassPaths.Add(UTexture2D::StaticClass()->GetClassPathName());
		TArray<FAssetData> Assets;
		Registry.GetAssets(Filter, Assets);
		Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.PackageName.LexicalLess(B.PackageName); });

		double BeforeMb = 0.0, AfterMb = 0.0;
		int32 Changed = 0, Kept = 0;
		TArray<UPackage*> ToSave;
		for (const FAssetData& Data : Assets)
		{
			UTexture2D* Texture = Cast<UTexture2D>(Data.GetAsset());
			if (!Texture) continue;
			const FString PackageName = Data.PackageName.ToString();
			int32 Cap = Max;
			for (const FString& Part : Small) if (PackageName.Contains(Part)) { Cap = SmallMax; break; }
			const int32 Largest = FMath::Max(Texture->Source.GetSizeX(), Texture->Source.GetSizeY());
			const double Before = VideoMegabytes(*Texture, Texture->MaxTextureSize);
			const bool bCap = Largest > Cap && (Texture->MaxTextureSize == 0 || Texture->MaxTextureSize > Cap);
			const double After = VideoMegabytes(*Texture, bCap ? Cap : Texture->MaxTextureSize);
			BeforeMb += Before; AfterMb += After;
			if (bCap)
			{
				++Changed;
				UE_LOG(LogHtsWorldGen, Log, TEXT("cap %s %d px -> %d px (%.1f -> %.1f MB video memory)"), *PackageName, Largest, Cap, Before, After);
				if (!bDryRun)
				{
					Texture->MaxTextureSize = Cap;
					Texture->MarkPackageDirty();
					ToSave.AddUnique(Texture->GetOutermost());
				}
			}
			else ++Kept;
			if (ToSave.Num() >= 20)
			{
				UEditorLoadingAndSavingUtils::SavePackages(ToSave, false);
				ToSave.Reset();
				CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
			}
		}
		if (ToSave.Num() > 0) UEditorLoadingAndSavingUtils::SavePackages(ToSave, false);
		UE_LOG(LogHtsWorldGen, Log, TEXT("CapTextures %s: %d textures, %d capped, %d left; estimated video memory %.0f MB -> %.0f MB%s"), *Path, Assets.Num(), Changed, Kept, BeforeMb, AfterMb, bDryRun ? TEXT(" (dry run, nothing saved)") : TEXT(""));
		return 0;
	}

	FHtsCommandRegistrar GCapTextures(TEXT("CapTextures"), &CapTexturesMain);
}
