#include "HtsHeightField.h"

#include "Async/ParallelFor.h"
#include "Misc/FileHelper.h"

bool FHtsHeightField::LoadR16(const FString& File, const FHtsGeoRef& InGeo, FHtsHeightField& Out, FString& OutError)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *File))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *File);
		return false;
	}
	const int32 N = InGeo.LandscapeVerts;
	const int64 Expected = static_cast<int64>(N) * N * 2;
	if (Bytes.Num() != Expected)
	{
		OutError = FString::Printf(TEXT("%s has %d bytes, expected %lld"), *File, Bytes.Num(), Expected);
		return false;
	}
	TArray<float> Data;
	Data.SetNumUninitialized(static_cast<int64>(N) * N);
	const uint16* Src = reinterpret_cast<const uint16*>(Bytes.GetData());
	ParallelFor(N, [&](int32 Row)
	{
		for (int32 i = 0; i < N; ++i) Data[static_cast<int64>(Row) * N + i] = static_cast<float>(InGeo.U16ToGameZ(Src[static_cast<int64>(Row) * N + i]));
	});
	Out = FHtsHeightField(InGeo, MoveTemp(Data));
	return true;
}
