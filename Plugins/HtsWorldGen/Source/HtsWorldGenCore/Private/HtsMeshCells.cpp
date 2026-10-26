#include "HtsMeshCells.h"

#include "HAL/FileManager.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

const TCHAR* HtsSlots::Name(int32 Slot)
{
	static const TCHAR* Names[Count] = { TEXT("NH"), TEXT("SH"), TEXT("MDR"), TEXT("ODR"), TEXT("VIL"), TEXT("TRK"), TEXT("JUNCTION"), TEXT("SKIRT"), TEXT("STRUCT"),
		TEXT("JUNCTION_NH"), TEXT("JUNCTION_SH"), TEXT("JUNCTION_MDR"), TEXT("JUNCTION_ODR"), TEXT("JUNCTION_VIL"), TEXT("JUNCTION_TRK"), TEXT("PARAPET"), TEXT("STEEL"), TEXT("CONCRETE"), TEXT("ROCK") };
	return (Slot >= 0 && Slot < Count) ? Names[Slot] : TEXT("JUNCTION");
}

FIntPoint FHtsMeshCells::KeyOf(double X, double Y) const
{
	const double C = Geo.LandscapeCornerM();
	return FIntPoint(static_cast<int32>(FMath::FloorToDouble((X - C) / CellM)), static_cast<int32>(FMath::FloorToDouble((Y - C) / CellM)));
}

int32 FHtsMeshCells::Add(FIntPoint Key, const FHtsMeshBatch& B, int32 Slot)
{
	FCell& Cell = Cells.FindOrAdd(Key);
	const int32 Base = Cell.P.Num();
	Cell.P.Append(B.P);
	Cell.N.Append(B.N);
	Cell.UV.Append(B.UV);
	Cell.C.Append(B.C);
	TArray<int32>& T = Cell.TrisBySlot.FindOrAdd(Slot);
	T.Reserve(T.Num() + B.Tris.Num() * 3);
	for (const FIntVector& Tri : B.Tris)
	{
		T.Add(Base + Tri.X); T.Add(Base + Tri.Y); T.Add(Base + Tri.Z);
	}
	return B.Tris.Num();
}

int32 FHtsMeshCells::TriangleCount() const
{
	int32 N = 0;
	for (const TPair<FIntPoint, FCell>& KV : Cells)
	{
		for (const TPair<int32, TArray<int32>>& S : KV.Value.TrisBySlot) N += S.Value.Num() / 3;
	}
	return N;
}

bool FHtsMeshCells::WriteHrc(const FString& Folder, FString& OutError) const
{
	IFileManager::Get().MakeDirectory(*Folder, true);
	TArray<FIntPoint> Keys;
	Cells.GetKeys(Keys);
	Keys.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
	FString Manifest = FString::Printf(TEXT("{\"version\": 1, \"cell_m\": %.1f, \"corner_m\": %.1f, \"slots\": ["), CellM, Geo.LandscapeCornerM());
	for (int32 i = 0; i < HtsSlots::Count; ++i) Manifest += FString::Printf(TEXT("%s\"%s\""), i ? TEXT(", ") : TEXT(""), HtsSlots::Name(i));
	Manifest += TEXT("], \"winding\": \"geometric normal up (importer flips)\", \"cells\": [\n");
	bool bFirst = true;
	for (const FIntPoint& Key : Keys)
	{
		const FCell& C = Cells[Key];
		const double Ox = Geo.LandscapeCornerM() + Key.X * CellM;
		const double Oy = Geo.LandscapeCornerM() + Key.Y * CellM;
		TArray<int32> Slots;
		C.TrisBySlot.GetKeys(Slots);
		Slots.Sort();
		const int32 NV = C.P.Num();
		TArray<uint8> Bytes;
		auto Put32 = [&Bytes](uint32 V) { Bytes.Append(reinterpret_cast<const uint8*>(&V), 4); };
		Bytes.Append(reinterpret_cast<const uint8*>("HRC1"), 4);
		Put32(static_cast<uint32>(NV)); Put32(static_cast<uint32>(Slots.Num())); Put32(0);
		int64 NTri = 0;
		for (int32 S : Slots) { Put32(static_cast<uint32>(S)); Put32(static_cast<uint32>(C.TrisBySlot[S].Num() / 3)); NTri += C.TrisBySlot[S].Num() / 3; }
		FVector3f Lo(FLT_MAX), Hi(-FLT_MAX);
		for (int32 i = 0; i < NV; ++i)
		{
			const FVector3f P(static_cast<float>((C.P[i].X - Ox) * 100.0), static_cast<float>((C.P[i].Y - Oy) * 100.0), static_cast<float>(C.P[i].Z * 100.0));
			Bytes.Append(reinterpret_cast<const uint8*>(&P), 12);
			Lo = FVector3f(FMath::Min(Lo.X, P.X), FMath::Min(Lo.Y, P.Y), FMath::Min(Lo.Z, P.Z));
			Hi = FVector3f(FMath::Max(Hi.X, P.X), FMath::Max(Hi.Y, P.Y), FMath::Max(Hi.Z, P.Z));
		}
		Bytes.Append(reinterpret_cast<const uint8*>(C.N.GetData()), NV * 12);
		Bytes.Append(reinterpret_cast<const uint8*>(C.UV.GetData()), NV * 8);
		for (int32 i = 0; i < NV; ++i) { Bytes.Add(C.C[i].R); Bytes.Add(C.C[i].G); Bytes.Add(C.C[i].B); Bytes.Add(C.C[i].A); }
		for (int32 S : Slots) Bytes.Append(reinterpret_cast<const uint8*>(C.TrisBySlot[S].GetData()), C.TrisBySlot[S].Num() * 4);
		const FString File = FString::Printf(TEXT("RoadCell_%d_%d.hrc"), Key.X, Key.Y);
		if (!FFileHelper::SaveArrayToFile(Bytes, *(Folder / File)))
		{
			OutError = FString::Printf(TEXT("cannot write %s"), *(Folder / File));
			return false;
		}
		FString SlotNames;
		for (int32 i = 0; i < Slots.Num(); ++i) SlotNames += FString::Printf(TEXT("%s\"%s\""), i ? TEXT(", ") : TEXT(""), HtsSlots::Name(Slots[i]));
		Manifest += FString::Printf(TEXT("%s{\"id\": \"%d_%d\", \"cx\": %d, \"cy\": %d, \"origin_m\": [%.1f, %.1f], \"file\": \"%s\", \"verts\": %d, \"tris\": %lld, \"sections\": [%s], \"bounds_cm\": [[%.2f, %.2f, %.2f], [%.2f, %.2f, %.2f]]}"),
			bFirst ? TEXT("") : TEXT(",\n"), Key.X, Key.Y, Key.X, Key.Y, Ox, Oy, *File, NV, NTri, *SlotNames, Lo.X, Lo.Y, Lo.Z, Hi.X, Hi.Y, Hi.Z);
		bFirst = false;
	}
	Manifest += TEXT("\n]}\n");
	if (!FFileHelper::SaveStringToFile(Manifest, *(Folder / TEXT("manifest.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		OutError = TEXT("cannot write manifest.json");
		return false;
	}
	return true;
}

bool FHtsMeshCells::ReadHrc(const FString& Folder, FString& OutError, const FBox2D* Window)
{
	FString ManifestText;
	if (!FFileHelper::LoadFileToString(ManifestText, *(Folder / TEXT("manifest.json")))) { OutError = FString::Printf(TEXT("cannot read manifest.json in %s"), *Folder); return false; }
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ManifestText), Root) || !Root.IsValid()) { OutError = TEXT("manifest.json is not valid json"); return false; }
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!Root->TryGetArrayField(TEXT("cells"), List)) { OutError = TEXT("manifest.json has no cells"); return false; }
	Cells.Reset();
	for (const TSharedPtr<FJsonValue>& V : *List)
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		if (!O.IsValid()) continue;
		const int32 Cx = static_cast<int32>(O->GetNumberField(TEXT("cx"))), Cy = static_cast<int32>(O->GetNumberField(TEXT("cy")));
		if (Window && !FBox2D(FVector2D(Geo.LandscapeCornerM() + Cx * CellM, Geo.LandscapeCornerM() + Cy * CellM), FVector2D(Geo.LandscapeCornerM() + (Cx + 1) * CellM, Geo.LandscapeCornerM() + (Cy + 1) * CellM)).Intersect(*Window)) continue;   // a window loads only the cells that touch it
		const FString File = O->GetStringField(TEXT("file"));
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *(Folder / File))) { OutError = FString::Printf(TEXT("cannot read %s"), *File); return false; }
		if (Bytes.Num() < 16 || FMemory::Memcmp(Bytes.GetData(), "HRC1", 4) != 0) { OutError = FString::Printf(TEXT("%s is not a cell file"), *File); return false; }
		int64 Pos = 4;
		auto Get32 = [&]() -> uint32 { uint32 X = 0; if (Pos + 4 <= Bytes.Num()) FMemory::Memcpy(&X, Bytes.GetData() + Pos, 4); Pos += 4; return X; };
		const int32 NV = static_cast<int32>(Get32()), NS = static_cast<int32>(Get32());
		Get32();
		TArray<TPair<int32, int32>> Slots;
		for (int32 i = 0; i < NS; ++i) { const int32 S = static_cast<int32>(Get32()); const int32 T = static_cast<int32>(Get32()); Slots.Add(TPair<int32, int32>(S, T)); }
		int64 Need = Pos + static_cast<int64>(NV) * (12 + 12 + 8 + 4);
		for (const TPair<int32, int32>& S : Slots) Need += static_cast<int64>(S.Value) * 12;
		if (Need > Bytes.Num()) { OutError = FString::Printf(TEXT("%s is truncated"), *File); return false; }
		FCell Cell;
		const double Ox = Geo.LandscapeCornerM() + Cx * CellM, Oy = Geo.LandscapeCornerM() + Cy * CellM;
		Cell.P.SetNum(NV); Cell.N.SetNum(NV); Cell.UV.SetNum(NV); Cell.C.SetNum(NV);
		for (int32 i = 0; i < NV; ++i) { FVector3f P; FMemory::Memcpy(&P, Bytes.GetData() + Pos, 12); Pos += 12; Cell.P[i] = FVector3d(Ox + P.X / 100.0, Oy + P.Y / 100.0, P.Z / 100.0); }
		for (int32 i = 0; i < NV; ++i) { FMemory::Memcpy(&Cell.N[i], Bytes.GetData() + Pos, 12); Pos += 12; }
		for (int32 i = 0; i < NV; ++i) { FMemory::Memcpy(&Cell.UV[i], Bytes.GetData() + Pos, 8); Pos += 8; }
		for (int32 i = 0; i < NV; ++i) { Cell.C[i] = FColor(Bytes[Pos], Bytes[Pos + 1], Bytes[Pos + 2], Bytes[Pos + 3]); Pos += 4; }
		for (const TPair<int32, int32>& S : Slots)
		{
			TArray<int32>& T = Cell.TrisBySlot.Add(S.Key);
			T.SetNumUninitialized(S.Value * 3);
			FMemory::Memcpy(T.GetData(), Bytes.GetData() + Pos, static_cast<SIZE_T>(S.Value) * 12);
			Pos += static_cast<int64>(S.Value) * 12;
		}
		Cells.Add(FIntPoint(Cx, Cy), MoveTemp(Cell));
	}
	return true;
}
