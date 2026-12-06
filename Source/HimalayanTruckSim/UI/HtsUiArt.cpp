#include "UI/HtsUiArt.h"

#include "Brushes/SlateDynamicImageBrush.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"

namespace HtsUiArt
{
	const FSlateBrush* Load(const FString& FileName, const FVector2f& Size)
	{
		static TMap<FString, TUniquePtr<FSlateDynamicImageBrush>> Cache;   // a missing file is cached too (a null entry), so the disk is asked once
		if (FileName.IsEmpty() || FileName.Contains(TEXT("..")) || FileName.Contains(TEXT("/")) || FileName.Contains(TEXT("\\"))) return nullptr;   // a name, never a path
		if (const TUniquePtr<FSlateDynamicImageBrush>* Hit = Cache.Find(FileName)) return Hit->Get();
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("Data/Ui/art"), FileName));
		TUniquePtr<FSlateDynamicImageBrush> Brush;
		if (IFileManager::Get().FileExists(*Path)) Brush = MakeUnique<FSlateDynamicImageBrush>(FName(*Path), Size);
		return Cache.Add(FileName, MoveTemp(Brush)).Get();
	}

	const FSlateBrush* TitleLogo() { return Load(TEXT("title_logo.png"), FVector2f(1000.f, 477.f)); }
	const FSlateBrush* MenuKeyArt() { return Load(TEXT("menu_keyart.jpg"), FVector2f(2048.f, 1152.f)); }
	const FSlateBrush* CargoPhoto(const FString& CargoId) { return Load(FString::Printf(TEXT("cargo_%s.jpg"), *CargoId), FVector2f(132.f, 88.f)); }
}
