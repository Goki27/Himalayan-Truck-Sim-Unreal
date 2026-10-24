#pragma once

#include "CoreMinimal.h"
#include "HtsEnvCommon.h"
#include "HtsJsonText.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RapidJsonIncludes.h"

#include <charconv>
#include <cmath>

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

	/** The text Python prints for a float (repr: the shortest digits that read back the same; fixed notation from 1e-4 up to 1e16, exponent form outside). */
	inline void PutPyFloat(TArray<char>& B, double V)
	{
		if (std::isnan(V)) { HtsRoadBuildIoImpl::Put(B, "NaN"); return; }                                    // what json.dump writes
		if (std::isinf(V)) { HtsRoadBuildIoImpl::Put(B, V > 0 ? "Infinity" : "-Infinity"); return; }
		char Buf[64];
		const auto R = std::to_chars(Buf, Buf + sizeof(Buf), V, std::chars_format::scientific);
		const FString S(static_cast<int32>(R.ptr - Buf), Buf);                           // [-]d[.ddd]e[+-]XX
		int32 At = 0;
		const bool bNeg = S.StartsWith(TEXT("-"));
		if (bNeg) At = 1;
		const int32 EAt = S.Find(TEXT("e"));
		const int32 Exp = FCString::Atoi(*S.Mid(EAt + 1));
		FString Digits;
		for (int32 I = At; I < EAt; ++I) if (S[I] != TEXT('.')) Digits.AppendChar(S[I]);
		FString Out = bNeg ? TEXT("-") : TEXT("");
		const int32 Decpt = Exp + 1;
		if (Digits == TEXT("0")) Out += TEXT("0.0");
		else if (Decpt > -4 && Decpt <= 16)
		{
			if (Decpt <= 0) Out += TEXT("0.") + FString::ChrN(-Decpt, TEXT('0')) + Digits;
			else if (Decpt >= Digits.Len()) Out += Digits + FString::ChrN(Decpt - Digits.Len(), TEXT('0')) + TEXT(".0");
			else Out += Digits.Left(Decpt) + TEXT(".") + Digits.Mid(Decpt);
		}
		else
		{
			Out += Digits.Left(1);
			if (Digits.Len() > 1) Out += TEXT(".") + Digits.Mid(1);
			Out += FString::Printf(TEXT("e%c%02d"), Exp < 0 ? TEXT('-') : TEXT('+'), FMath::Abs(Exp));
		}
		HtsRoadBuildIoImpl::Put(B, TCHAR_TO_UTF8(*Out));
	}

	/** A JSON string the way json.dump writes it with ensure_ascii: everything outside space .. tilde as \uXXXX (UTF-16 code units, so letters beyond the BMP become surrogate pairs like Python's). */
	inline void PutPyString(TArray<char>& B, const FString& S)
	{
		HtsRoadBuildIoImpl::Put(B, "\"");
		for (const TCHAR C : S)
		{
			switch (C)
			{
			case TEXT('"'): HtsRoadBuildIoImpl::Put(B, "\\\""); break;
			case TEXT('\\'): HtsRoadBuildIoImpl::Put(B, "\\\\"); break;
			case TEXT('\n'): HtsRoadBuildIoImpl::Put(B, "\\n"); break;
			case TEXT('\r'): HtsRoadBuildIoImpl::Put(B, "\\r"); break;
			case TEXT('\t'): HtsRoadBuildIoImpl::Put(B, "\\t"); break;
			case 8: HtsRoadBuildIoImpl::Put(B, "\\b"); break;
			case 12: HtsRoadBuildIoImpl::Put(B, "\\f"); break;
			default:
				if (C < 0x20 || C > 0x7e) HtsRoadBuildIoImpl::Put(B, TCHAR_TO_UTF8(*FString::Printf(TEXT("\\u%04x"), static_cast<uint32>(C))));
				else { const char One[2] = { static_cast<char>(C), 0 }; HtsRoadBuildIoImpl::Put(B, One); }
			}
		}
		HtsRoadBuildIoImpl::Put(B, "\"");
	}

	/** Writes the text (creating the folder). */
	inline bool WriteBytes(const FString& File, const TArray<char>& B, FString& Err)
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
		if (!FFileHelper::SaveArrayToFile(TArrayView<const uint8>(reinterpret_cast<const uint8*>(B.GetData()), B.Num()), *File)) { Err = TEXT("cannot write ") + File; return false; }
		return true;
	}
}
