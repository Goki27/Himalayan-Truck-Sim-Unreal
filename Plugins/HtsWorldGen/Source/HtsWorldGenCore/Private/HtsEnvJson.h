#pragma once

#include "CoreMinimal.h"
#include "HtsEnvCommon.h"
#include "HtsJsonText.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RapidJsonIncludes.h"

#include <charconv>

/** The JSON reading and writing the environment generators share (one copy of each). */
namespace HtsEnv
{
	/** Parses a JSON file in place; Bytes keeps the text alive as long as the document is used. */
	inline bool ParseFile(const FString& File, TArray<uint8>& Bytes, rapidjson::Document& Doc, FString& Err)
	{
		if (!FFileHelper::LoadFileToArray(Bytes, *File)) { Err = FString::Printf(TEXT("cannot read %s"), *File); return false; }
		Bytes.Add(0);
		Doc.ParseInsitu(reinterpret_cast<char*>(Bytes.GetData()));
		if (Doc.HasParseError()) { Err = FString::Printf(TEXT("%s: JSON error at byte %d"), *File, static_cast<int32>(Doc.GetErrorOffset())); return false; }
		return true;
	}

	/** Python's repr of a float that is not rounded (a river width, a latitude): the shortest text that reads back as the same number, at least one decimal. */
	inline void PutRepr(TArray<char>& B, double V)
	{
		char Buf[64];
		const auto R = std::to_chars(Buf, Buf + sizeof(Buf), V, std::chars_format::fixed);
		FString S = FString(static_cast<int32>(R.ptr - Buf), Buf);
		if (!S.Contains(TEXT("."))) S += TEXT(".0");
		HtsRoadBuildIoImpl::Put(B, TCHAR_TO_UTF8(*S));
	}

	/** Writes the text (creating the folder). */
	inline bool WriteBytes(const FString& File, const TArray<char>& B, FString& Err)
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
		if (!FFileHelper::SaveArrayToFile(TArrayView<const uint8>(reinterpret_cast<const uint8*>(B.GetData()), B.Num()), *File)) { Err = TEXT("cannot write ") + File; return false; }
		return true;
	}
}
