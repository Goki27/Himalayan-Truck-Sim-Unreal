// The engine's file manager behind the UI core's file interface: the settings, the profile and the career file are saved through it (HtsUi::SaveTextSafely / LoadTextSafely).
#pragma once

#include "CoreMinimal.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UI/Core/HtsUiFile.h"
#include "UI/HtsUiStyle.h"

class FHtsUiDiskFs : public HtsUi::IFileSystem
{
public:
	bool Read(const std::string& Path, std::string& Out) override
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *HtsUiStyle::FromUtf8(Path))) return false;
		Out.assign(reinterpret_cast<const char*>(Bytes.GetData()), static_cast<size_t>(Bytes.Num()));
		return true;
	}
	bool Write(const std::string& Path, const std::string& Data) override
	{
		const FString File = HtsUiStyle::FromUtf8(Path);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
		TArray<uint8> Bytes;
		Bytes.Append(reinterpret_cast<const uint8*>(Data.data()), static_cast<int32>(Data.size()));
		return FFileHelper::SaveArrayToFile(Bytes, *File);
	}
	bool Rename(const std::string& From, const std::string& To) override
	{
		return IFileManager::Get().Move(*HtsUiStyle::FromUtf8(To), *HtsUiStyle::FromUtf8(From), true, true, false, true);
	}
	bool Remove(const std::string& Path) override
	{
		return IFileManager::Get().Delete(*HtsUiStyle::FromUtf8(Path), false, true, true);
	}
	bool Exists(const std::string& Path) override
	{
		return IFileManager::Get().FileExists(*HtsUiStyle::FromUtf8(Path));
	}
};
