#pragma once

#include "CoreMinimal.h"

/**
 * Reader of OpenStreetMap .osm.pbf files (the Geofabrik extracts): the file is a sequence of blobs (length-prefixed protocol buffer messages, zlib-packed), each OSMData blob holds one block of dense nodes,
 * ways or relations with a string table. Nothing here needs a library: the protocol buffer wire format is read by hand (varints, length-delimited fields), the packing by the engine's zlib.
 * Blobs are read in file order in batches and decoded in parallel by the caller; every decoded block owns its bytes.
 */
namespace HtsPbf
{
	/** A slice of bytes inside a block or blob (no copy). */
	struct FView
	{
		const uint8* P = nullptr;
		int32 N = 0;
	};

	/** Reads the protocol buffer wire format: fields of one message. */
	class HTSWORLDGENCORE_API FWire
	{
	public:
		FWire(const uint8* Data, int32 Num) : P(Data), E(Data + Num) {}
		FWire(const FView& V) : P(V.P), E(V.P + V.N) {}

		bool AtEnd() const { return P >= E; }
		bool Varint(uint64& Out);

		/** The next field: its number and wire type. Varint and fixed values arrive in V, length-delimited fields in Bytes. False at the end of the message or on a fault (bBad is set on a fault). */
		bool Next(uint32& Field, uint32& Type, uint64& V, FView& Bytes);

		bool bBad = false;

	private:
		const uint8* P;
		const uint8* E;
	};

	inline int64 ZigZag(uint64 V) { return static_cast<int64>(V >> 1) ^ -static_cast<int64>(V & 1ull); }

	/** Packed repeated varint field -> values. */
	HTSWORLDGENCORE_API void UnpackVarints(const FView& Packed, TArray<uint64>& Out);

	/** Packed repeated sint64 (zigzag) field -> values, as stored (no running sum). */
	HTSWORLDGENCORE_API void UnpackSints(const FView& Packed, TArray<int64>& Out);

	/** One OSMData blob as read from the file (still packed). */
	struct FRawBlob
	{
		TArray<uint8> Data;                  // the Blob message
	};

	/** One decoded PrimitiveBlock. The views point into Bytes. */
	struct HTSWORLDGENCORE_API FBlock
	{
		TArray<uint8> Bytes;                 // the inflated block
		TArray<FView> Strings;               // the string table
		TArray<FView> Groups;                // the primitive groups (each holds nodes, dense nodes, ways, relations)
		int64 Granularity = 100;             // nano degrees per coordinate unit
		int64 LatOffset = 0, LonOffset = 0;  // nano degrees

		/** Reads the string table, the groups and the scaling from Bytes. */
		bool Parse();

		/** The string of the table as text (invalid UTF-8 is replaced). */
		FString String(int32 Index) const;

		/** True when the table string equals this ASCII text. */
		bool StringIs(int32 Index, const char* Ascii) const;

		/** Coordinate units -> degrees, the same arithmetic as the Python extractor (1e-9 * (offset + granularity * value)). */
		double LatDeg(int64 Raw) const { return 1.0e-9 * static_cast<double>(LatOffset + Granularity * Raw); }
		double LonDeg(int64 Raw) const { return 1.0e-9 * static_cast<double>(LonOffset + Granularity * Raw); }
	};

	/** Inflates a blob and parses the block in it. */
	HTSWORLDGENCORE_API bool DecodeBlob(const FRawBlob& Raw, FBlock& Out);

	/** Reads the OSMData blobs of one file in order (the OSMHeader blob is skipped). */
	class HTSWORLDGENCORE_API FFileReader
	{
	public:
		bool Open(const FString& Path, FString& OutError);

		/** The next blobs of the file, at most Max. Returns false at the end of the file (Out is empty then) or on a fault (OutError says which). */
		bool NextBatch(int32 Max, TArray<FRawBlob>& Out, FString& OutError);

		int64 Size() const { return FileSize; }
		int64 Position() const { return Ar.IsValid() ? Ar->Tell() : 0; }

	private:
		TUniquePtr<FArchive> Ar;
		int64 FileSize = 0;
	};
}
