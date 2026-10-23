#pragma once

#include "CoreMinimal.h"
#include "HtsRoadBuildMath.h"
#include "HAL/FileManager.h"

#include <cmath>

/** The text helpers of the JSON writers: the numbers and strings the way Python's json.dump prints them. */
namespace HtsRoadBuildIoImpl
{
	inline void Put(TArray<char>& B, const char* S) { B.Append(S, static_cast<int32>(FCStringAnsi::Strlen(S))); }

	inline void PutInt(TArray<char>& B, int64 V)
	{
		char Buf[32];
		const int32 N = FCStringAnsi::Snprintf(Buf, sizeof(Buf), "%lld", V);
		B.Append(Buf, N);
	}

	/** The text Python prints for a double that was rounded to Digits decimals (json.dump: repr, so at least one decimal and no trailing zeros). */
	inline void PutScaled(TArray<char>& B, int64 Scaled, int32 Digits, bool bNegativeZero = false)
	{
		int64 Pow = 1;
		for (int32 i = 0; i < Digits; ++i) Pow *= 10;
		const bool bNeg = Scaled < 0 || (Scaled == 0 && bNegativeZero);
		uint64 Abs = Scaled < 0 ? static_cast<uint64>(-Scaled) : static_cast<uint64>(Scaled);
		const uint64 Whole = Abs / static_cast<uint64>(Pow);
		uint64 Frac = Abs % static_cast<uint64>(Pow);
		char Buf[48];
		int32 N = FCStringAnsi::Snprintf(Buf, sizeof(Buf), "%s%llu.", bNeg ? "-" : "", Whole);
		char FracBuf[16];
		int32 Len = Digits;
		for (int32 i = Digits - 1; i >= 0; --i) { FracBuf[i] = static_cast<char>('0' + (Frac % 10)); Frac /= 10; }
		while (Len > 1 && FracBuf[Len - 1] == '0') --Len;
		if (Digits == 0) { FracBuf[0] = '0'; Len = 1; }
		B.Append(Buf, N);
		B.Append(FracBuf, Len);
	}

	inline void PutDouble(TArray<char>& B, double V, int32 Digits) { PutScaled(B, HtsRoadBuildMath::RoundPyScaled(V, Digits), Digits, std::signbit(V)); }

	/** A value that is already rounded to Digits decimals (the points): no second rounding decision. */
	inline void PutRounded(TArray<char>& B, double V, int32 Digits)
	{
		double Pow = 1.0;
		for (int32 i = 0; i < Digits; ++i) Pow *= 10.0;
		PutScaled(B, static_cast<int64>(std::llround(V * Pow)), Digits, std::signbit(V));
	}

	inline void PutKey(TArray<char>& B, const int64* K)
	{
		Put(B, "[");
		PutScaled(B, K[0], 7);
		Put(B, ", ");
		PutScaled(B, K[1], 7);
		Put(B, "]");
	}

	/** json.dump with ensure_ascii: everything outside space..tilde is escaped. */
	inline void PutString(TArray<char>& B, const FString& S)
	{
		B.Add('"');
		for (int32 i = 0; i < S.Len(); ++i)
		{
			const uint32 C = static_cast<uint32>(S[i]);
			switch (C)
			{
			case '"': Put(B, "\\\""); break;
			case '\\': Put(B, "\\\\"); break;
			case '\n': Put(B, "\\n"); break;
			case '\r': Put(B, "\\r"); break;
			case '\t': Put(B, "\\t"); break;
			case '\b': Put(B, "\\b"); break;
			case '\f': Put(B, "\\f"); break;
			default:
				if (C >= 0x20 && C <= 0x7e) B.Add(static_cast<char>(C));
				else { char Buf[12]; const int32 N = FCStringAnsi::Snprintf(Buf, sizeof(Buf), "\\u%04x", C & 0xffff); B.Append(Buf, N); }
			}
		}
		B.Add('"');
	}

	inline void PutBool(TArray<char>& B, bool V) { Put(B, V ? "true" : "false"); }

	inline bool WriteChunks(const FString& File, TArray<TArray<char>>& Chunks, FString& OutError)
	{
		TUniquePtr<FArchive> Ar(IFileManager::Get().CreateFileWriter(*File));
		if (!Ar) { OutError = FString::Printf(TEXT("cannot write %s"), *File); return false; }
		for (TArray<char>& C : Chunks) { if (C.Num() > 0) Ar->Serialize(C.GetData(), C.Num()); }
		Ar->Close();
		return !Ar->IsError();
	}
}
