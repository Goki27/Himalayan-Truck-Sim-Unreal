#pragma once

#include "CoreMinimal.h"

/** The text writer of the OpenStreetMap extractors: JSON text the way Python's json.dumps(ensure_ascii=False, separators=(',', ':')) writes it. */
namespace HtsOsmText
{
	/** A growing byte buffer with the few things a JSON writer needs. */
	struct FOut
	{
		TArray<uint8> B;

		void Raw(const char* S) { B.Append(reinterpret_cast<const uint8*>(S), FCStringAnsi::Strlen(S)); }
		void Ch(char C) { B.Add(static_cast<uint8>(C)); }

		void Int(int64 V)
		{
			char Buf[24];
			int32 N = 0;
			const bool bNeg = V < 0;
			uint64 U = bNeg ? static_cast<uint64>(-(V + 1)) + 1ull : static_cast<uint64>(V);
			do { Buf[N++] = static_cast<char>('0' + (U % 10ull)); U /= 10ull; } while (U);
			if (bNeg) Ch('-');
			while (N) Ch(Buf[--N]);
		}

		/** A coordinate the way Python writes round(x, 6): six decimals, trailing zeros dropped, one decimal kept ("29.0"). */
		void Coord(double V)
		{
			char Buf[48];
			const int32 L = FCStringAnsi::Snprintf(Buf, sizeof(Buf), "%.6f", V);
			int32 E = L;
			while (E > 1 && Buf[E - 1] == '0' && Buf[E - 2] != '.') --E;
			B.Append(reinterpret_cast<const uint8*>(Buf), E);
		}

		/** A JSON string from raw UTF-8 bytes, escaped like Python's json.dumps(ensure_ascii=False); bytes that are no valid UTF-8 are replaced. */
		void Str(const uint8* P, int32 N)
		{
			bool bAscii = true;
			for (int32 i = 0; i < N; ++i) { if (P[i] >= 0x80) { bAscii = false; break; } }
			if (!bAscii && !ValidUtf8(P, N))
			{
				FUTF8ToTCHAR Conv(reinterpret_cast<const ANSICHAR*>(P), N);
				FTCHARToUTF8 Back(Conv.Get(), Conv.Length());
				StrChecked(reinterpret_cast<const uint8*>(Back.Get()), Back.Length());
				return;
			}
			StrChecked(P, N);
		}

		void Str(const FString& S)
		{
			FTCHARToUTF8 Conv(*S, S.Len());
			Str(reinterpret_cast<const uint8*>(Conv.Get()), Conv.Length());
		}

	private:
		static bool ValidUtf8(const uint8* P, int32 N)
		{
			int32 i = 0;
			while (i < N)
			{
				const uint8 C = P[i];
				int32 Extra = 0;
				if (C < 0x80) { ++i; continue; }
				else if ((C & 0xE0) == 0xC0 && C >= 0xC2) Extra = 1;
				else if ((C & 0xF0) == 0xE0) Extra = 2;
				else if ((C & 0xF8) == 0xF0 && C <= 0xF4) Extra = 3;
				else return false;
				if (i + Extra >= N) return false;
				for (int32 k = 1; k <= Extra; ++k) { if ((P[i + k] & 0xC0) != 0x80) return false; }
				i += Extra + 1;
			}
			return true;
		}

		void StrChecked(const uint8* P, int32 N)
		{
			Ch('"');
			for (int32 i = 0; i < N; ++i)
			{
				const uint8 C = P[i];
				switch (C)
				{
				case '"': Raw("\\\""); break;
				case '\\': Raw("\\\\"); break;
				case '\n': Raw("\\n"); break;
				case '\r': Raw("\\r"); break;
				case '\t': Raw("\\t"); break;
				case 8: Raw("\\b"); break;
				case 12: Raw("\\f"); break;
				default:
					if (C < 0x20)
					{
						static const char Hex[] = "0123456789abcdef";
						Raw("\\u00");
						Ch(Hex[(C >> 4) & 15]); Ch(Hex[C & 15]);
					}
					else Ch(static_cast<char>(C));
					break;
				}
			}
			Ch('"');
		}
	};
}
