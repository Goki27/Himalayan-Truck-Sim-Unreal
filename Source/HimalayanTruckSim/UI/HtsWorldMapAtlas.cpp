#include "UI/HtsWorldMapAtlas.h"

#include "Engine/Texture2D.h"
#include "HAL/UnrealMemory.h"
#include "Logging/LogMacros.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TextureResource.h"
#include "UI/HtsUiStyle.h"
#include "World/Core/HtsWorldJson.h"

DEFINE_LOG_CATEGORY_STATIC(LogHtsAtlas, Log, All);

FHtsAtlas& FHtsAtlas::Get()
{
	static FHtsAtlas Instance;
	return Instance;
}

const FHtsAtlasRegion* FHtsAtlas::Find(const FString& RegionId) const
{
	for (const TUniquePtr<FHtsAtlasRegion>& R : Regions)
		if (R->RegionId == RegionId) return R.Get();
	return nullptr;
}

namespace
{
	bool AtlasLoadRelief(const FString& Path, FHtsAtlasRegion& Out)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path)) return false;
		std::string Error;
		if (!HtsUi::Atlas::ReliefFromBytes(std::string_view(reinterpret_cast<const char*>(Bytes.GetData()), static_cast<size_t>(Bytes.Num())), Out.Relief, Error))
		{
			UE_LOG(LogHtsAtlas, Warning, TEXT("%s: %s"), *Path, *HtsUiStyle::FromUtf8(Error));
			return false;
		}
		const std::vector<uint8_t> Bgra = HtsUi::Atlas::ReliefToBgra(Out.Relief);
		if (Bgra.empty()) return false;
		UTexture2D* Texture = UTexture2D::CreateTransient(Out.Relief.W, Out.Relief.H, PF_B8G8R8A8);
		if (!Texture || !Texture->GetPlatformData() || Texture->GetPlatformData()->Mips.Num() == 0) return false;
		Texture->SRGB = true;
		Texture->Filter = TF_Bilinear;
		Texture->AddressX = TA_Clamp;
		Texture->AddressY = TA_Clamp;
		Texture->NeverStream = true;
		FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
		void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Bgra.data(), Bgra.size());
		Mip.BulkData.Unlock();
		Texture->UpdateResource();
		Out.Texture.Reset(Texture);
		Out.Brush.SetResourceObject(Texture);
		Out.Brush.ImageSize = FVector2f(static_cast<float>(Out.Relief.W), static_cast<float>(Out.Relief.H));
		Out.Brush.DrawAs = ESlateBrushDrawType::Image;
		return true;
	}

	void AtlasLoadRoads(const FString& Path, const HtsWorld::WorldMap& World, FHtsAtlasRegion& Out)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path)) return;
		const FTCHARToUTF8 Utf8(*Text);
		HtsWorld::Json Root;
		std::string Error;
		if (!HtsWorld::ParseJson(std::string_view(Utf8.Get(), static_cast<size_t>(Utf8.Length())), Root, Error)) { UE_LOG(LogHtsAtlas, Warning, TEXT("%s: %s"), *Path, *HtsUiStyle::FromUtf8(Error)); return; }
		const HtsWorld::Json* Roads = Root.Find("roads");
		if (!Roads || !Roads->IsArray()) return;
		Out.Roads.Reserve(static_cast<int32>(Roads->Items.size()));
		for (const HtsWorld::Json& R : Roads->Items)
		{
			const HtsWorld::Json* P = R.Find("p");
			if (!P || !P->IsArray() || P->Size() < 2) continue;
			FHtsAtlasRoad Road;
			Road.Cls = static_cast<int32>(R.NumberOr("c", 2.0));
			Road.Box = FBox2f(FVector2f(1e30f, 1e30f), FVector2f(-1e30f, -1e30f));
			for (const HtsWorld::Json& Pt : P->Items)
			{
				if (!Pt.IsArray() || Pt.Size() < 2) continue;
				const HtsWorld::Vec2 Plane = World.Projection.Forward(HtsWorld::LatLon{ Pt.NumberAt(0), Pt.NumberAt(1) });
				const FVector2f V(static_cast<float>(Plane.X), static_cast<float>(Plane.Y));
				Road.Plane.Add(V);
				Road.Box += V;
			}
			if (Road.Plane.Num() >= 2) Out.Roads.Add(MoveTemp(Road));
		}
	}
}

void FHtsAtlas::Ensure(const HtsWorld::WorldMap& World)
{
	if (bLoaded) return;
	bLoaded = true;
	for (const HtsWorld::Region& R : World.Regions)
	{
		const FString Id = HtsUiStyle::FromUtf8(R.Id);
		const FString Base = FPaths::Combine(FPaths::ProjectDir(), TEXT("Data/Ui"));
		TUniquePtr<FHtsAtlasRegion> Region = MakeUnique<FHtsAtlasRegion>();
		Region->RegionId = Id;
		if (!AtlasLoadRelief(FPaths::Combine(Base, FString::Printf(TEXT("atlas_%s.bin"), *Id)), *Region)) continue;
		AtlasLoadRoads(FPaths::Combine(Base, FString::Printf(TEXT("atlas_roads_%s.json"), *Id)), World, *Region);
		UE_LOG(LogHtsAtlas, Display, TEXT("Atlas of %s: relief %d x %d, %d roads."), *Id, Region->Relief.W, Region->Relief.H, Region->Roads.Num());
		Regions.RemoveAll([&Id](const TUniquePtr<FHtsAtlasRegion>& R) { return R->RegionId == Id; });   // the job board may have loaded the picture alone before: this one has the roads too
		Regions.Add(MoveTemp(Region));
	}
}

const FHtsAtlasRegion* FHtsAtlas::LoadRelief(const FString& RegionId)
{
	if (const FHtsAtlasRegion* Have = Find(RegionId)) return Have;
	TUniquePtr<FHtsAtlasRegion> Region = MakeUnique<FHtsAtlasRegion>();
	Region->RegionId = RegionId;
	if (!AtlasLoadRelief(FPaths::Combine(FPaths::ProjectDir(), TEXT("Data/Ui"), FString::Printf(TEXT("atlas_%s.bin"), *RegionId)), *Region)) return nullptr;
	Regions.Add(MoveTemp(Region));
	return Regions.Last().Get();
}
