#include "HtsPbf.h"

#include "HAL/FileManager.h"
#include "Misc/Compression.h"

// ============================================================================================================================================================ wire format
bool HtsPbf::FWire::Varint(uint64& Out)
{
	uint64 R = 0;
	int32 Shift = 0;
	while (P < E)
	{
		const uint8 B = *P++;
		R |= static_cast<uint64>(B & 0x7F) << Shift;
		if (B < 0x80) { Out = R; return true; }
		Shift += 7;
		if (Shift > 63) break;
	}
	bBad = true;
	return false;
}

bool HtsPbf::FWire::Next(uint32& Field, uint32& Type, uint64& V, FView& Bytes)
{
	if (P >= E) return false;
	uint64 Key = 0;
	if (!Varint(Key)) return false;
	Field = static_cast<uint32>(Key >> 3);
	Type = static_cast<uint32>(Key & 7);
	Bytes = FView();
	switch (Type)
	{
	case 0:
		return Varint(V);
	case 1:
		if (E - P < 8) { bBad = true; return false; }
		FMemory::Memcpy(&V, P, 8);
		P += 8;
		return true;
	case 5:
	{
		if (E - P < 4) { bBad = true; return false; }
		uint32 T = 0;
		FMemory::Memcpy(&T, P, 4);
		V = T;
		P += 4;
		return true;
	}
	case 2:
	{
		uint64 L = 0;
		if (!Varint(L)) return false;
		if (L > static_cast<uint64>(E - P)) { bBad = true; return false; }
		Bytes.P = P;
		Bytes.N = static_cast<int32>(L);
		P += L;
		return true;
	}
	default:
		bBad = true;
		return false;
	}
}

void HtsPbf::UnpackVarints(const FView& Packed, TArray<uint64>& Out)
{
	Out.Reset();
	FWire W(Packed);
	uint64 X = 0;
	while (!W.AtEnd() && W.Varint(X)) Out.Add(X);
}

void HtsPbf::UnpackSints(const FView& Packed, TArray<int64>& Out)
{
	Out.Reset();
	FWire W(Packed);
	uint64 X = 0;
	while (!W.AtEnd() && W.Varint(X)) Out.Add(ZigZag(X));
}

// ============================================================================================================================================================ blocks
bool HtsPbf::FBlock::Parse()
{
	Strings.Reset();
	Groups.Reset();
	Granularity = 100;
	LatOffset = 0;
	LonOffset = 0;
	FWire W(Bytes.GetData(), Bytes.Num());
	uint32 Field = 0, Type = 0;
	uint64 V = 0;
	FView B;
	while (W.Next(Field, Type, V, B))
	{
		if (Field == 1 && Type == 2)
		{
			FWire S(B);
			uint32 F2 = 0, T2 = 0;
			uint64 V2 = 0;
			FView B2;
			while (S.Next(F2, T2, V2, B2)) { if (F2 == 1 && T2 == 2) Strings.Add(B2); }
			if (S.bBad) return false;
		}
		else if (Field == 2 && Type == 2) Groups.Add(B);
		else if (Field == 17 && Type == 0) Granularity = static_cast<int64>(V);
		else if (Field == 19 && Type == 0) LatOffset = static_cast<int64>(V);
		else if (Field == 20 && Type == 0) LonOffset = static_cast<int64>(V);
	}
	return !W.bBad;
}

FString HtsPbf::FBlock::String(int32 Index) const
{
	if (!Strings.IsValidIndex(Index)) return FString();
	const FView& S = Strings[Index];
	FUTF8ToTCHAR Conv(reinterpret_cast<const ANSICHAR*>(S.P), S.N);
	return FString(Conv.Length(), Conv.Get());
}

bool HtsPbf::FBlock::StringIs(int32 Index, const char* Ascii) const
{
	if (!Strings.IsValidIndex(Index)) return false;
	const FView& S = Strings[Index];
	const int32 L = static_cast<int32>(FCStringAnsi::Strlen(Ascii));
	return S.N == L && FMemory::Memcmp(S.P, Ascii, L) == 0;
}

bool HtsPbf::DecodeBlob(const FRawBlob& Raw, FBlock& Out)
{
	Out.Bytes.Reset();
	FWire W(Raw.Data.GetData(), Raw.Data.Num());
	uint32 Field = 0, Type = 0;
	uint64 V = 0;
	FView B, Plain, Packed;
	uint64 PlainSize = 0;
	while (W.Next(Field, Type, V, B))
	{
		if (Field == 1 && Type == 2) Plain = B;
		else if (Field == 2 && Type == 0) PlainSize = V;
		else if (Field == 3 && Type == 2) Packed = B;
	}
	if (W.bBad) return false;
	if (Plain.P)
	{
		Out.Bytes.Append(Plain.P, Plain.N);
	}
	else if (Packed.P && PlainSize > 0 && PlainSize < (1ull << 31))
	{
		Out.Bytes.SetNumUninitialized(static_cast<int32>(PlainSize));
		if (!FCompression::UncompressMemory(NAME_Zlib, Out.Bytes.GetData(), static_cast<int32>(PlainSize), Packed.P, Packed.N)) return false;
	}
	else return false;
	return Out.Parse();
}

// ============================================================================================================================================================ the file
bool HtsPbf::FFileReader::Open(const FString& Path, FString& OutError)
{
	Ar.Reset(IFileManager::Get().CreateFileReader(*Path, FILEREAD_Silent));
	if (!Ar.IsValid()) { OutError = FString::Printf(TEXT("cannot open %s"), *Path); return false; }
	FileSize = Ar->TotalSize();
	return true;
}

bool HtsPbf::FFileReader::NextBatch(int32 Max, TArray<FRawBlob>& Out, FString& OutError)
{
	Out.Reset();
	if (!Ar.IsValid()) { OutError = TEXT("no file open"); return false; }
	TArray<uint8> Header;
	while (Out.Num() < Max && Ar->Tell() < FileSize)
	{
		uint8 Len4[4];
		Ar->Serialize(Len4, 4);
		const uint32 HeaderLen = (static_cast<uint32>(Len4[0]) << 24) | (static_cast<uint32>(Len4[1]) << 16) | (static_cast<uint32>(Len4[2]) << 8) | static_cast<uint32>(Len4[3]);
		if (HeaderLen == 0 || HeaderLen > 65536 || Ar->Tell() + HeaderLen > FileSize) { OutError = FString::Printf(TEXT("bad blob header length %u at byte %lld"), HeaderLen, Ar->Tell() - 4); return false; }
		Header.SetNumUninitialized(static_cast<int32>(HeaderLen));
		Ar->Serialize(Header.GetData(), HeaderLen);
		// BlobHeader: type (1, string), indexdata (2), datasize (3, int32)
		FString BlobType;
		uint64 DataSize = 0;
		{
			HtsPbf::FWire W(Header.GetData(), Header.Num());
			uint32 Field = 0, Type = 0;
			uint64 V = 0;
			FView B;
			while (W.Next(Field, Type, V, B))
			{
				if (Field == 1 && Type == 2) { FUTF8ToTCHAR Conv(reinterpret_cast<const ANSICHAR*>(B.P), B.N); BlobType = FString(Conv.Length(), Conv.Get()); }
				else if (Field == 3 && Type == 0) DataSize = V;
			}
			if (W.bBad) { OutError = TEXT("bad blob header"); return false; }
		}
		if (DataSize == 0 || DataSize > (1ull << 30) || static_cast<uint64>(Ar->Tell()) + DataSize > static_cast<uint64>(FileSize)) { OutError = FString::Printf(TEXT("bad blob size %llu at byte %lld"), DataSize, Ar->Tell()); return false; }
		if (BlobType != TEXT("OSMData"))
		{
			Ar->Seek(Ar->Tell() + static_cast<int64>(DataSize));                       // OSMHeader and anything else
			continue;
		}
		FRawBlob& R = Out.AddDefaulted_GetRef();
		R.Data.SetNumUninitialized(static_cast<int32>(DataSize));
		Ar->Serialize(R.Data.GetData(), static_cast<int64>(DataSize));
	}
	return Out.Num() > 0;
}
