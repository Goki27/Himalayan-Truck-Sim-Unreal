#include "HtsHeightmap.h"

#include "HtsWorldGenCore.h"
#include "Misc/FileHelper.h"

bool FHtsHeightmap::Load(const FString& R16File, const FHtsGeoRef& InGeo, FString& OutError)
{
	Geo = InGeo;
	N = Geo.LandscapeVerts;
	Corner = Geo.LandscapeCornerM();
	Quad = Geo.LandscapeQuadM;
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *R16File))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *R16File);
		N = 0;
		return false;
	}
	const int64 Expected = static_cast<int64>(N) * N * 2;
	if (Bytes.Num() != Expected)
	{
		OutError = FString::Printf(TEXT("%s has %d bytes, expected %lld (%d x %d x 2)"), *R16File, Bytes.Num(), Expected, N, N);
		N = 0;
		return false;
	}
	Data.SetNumUninitialized(static_cast<int64>(N) * N);
	FMemory::Memcpy(Data.GetData(), Bytes.GetData(), Expected);              // x86: little endian, as written by Tools/kumaon/build_heightmap.py
	return true;
}

double FHtsHeightmap::SampleZ(double GameX, double GameY) const
{
	if (N <= 0) return 0.0;
	double U = (GameX - Corner) / Quad;
	double V = (GameY - Corner) / Quad;
	U = FMath::Clamp(U, 0.0, N - 1.0001);
	V = FMath::Clamp(V, 0.0, N - 1.0001);
	const int32 I0 = static_cast<int32>(U);
	const int32 J0 = static_cast<int32>(V);
	const double FU = U - I0;
	const double FV = V - J0;
	const int64 Row0 = static_cast<int64>(J0) * N;
	const int64 Row1 = Row0 + N;
	const double H00 = Data[Row0 + I0], H10 = Data[Row0 + I0 + 1], H01 = Data[Row1 + I0], H11 = Data[Row1 + I0 + 1];
	const double H = (H00 * (1.0 - FU) + H10 * FU) * (1.0 - FV) + (H01 * (1.0 - FU) + H11 * FU) * FV;
	return Geo.U16ToGameZ(H);
}
