#include "HtsTrafficPaint.h"

#include "Components/MeshComponent.h"
#include "Engine/StaticMesh.h"
#include "HtsContact.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "StaticMeshResources.h"
#include "UObject/Package.h"

namespace
{
	// the parameter names of Interchange's FBXLegacyPhongSurfaceMaterial, the parent of every imported Indian car material
	const FName DiffuseColorName(TEXT("DiffuseColor"));
	const FName DiffuseMapWeightName(TEXT("DiffuseColorMapWeight"));

	/** The toned-down instance for one source material, or null when it is believable (or textured); logs the verdict. */
	UMaterialInstanceDynamic* MakeFix(UMaterialInterface* Source, const UStaticMesh* Mesh, int32 Slot)
	{
		// a textured paint slot (the map weighs in) is left alone: its colour is in the texture, not in DiffuseColor
		FLinearColor Colour;
		float MapWeight = 0.0f;
		const bool bHasColour = Source->GetVectorParameterValue(FHashedMaterialParameterInfo(DiffuseColorName), Colour);
		Source->GetScalarParameterValue(FHashedMaterialParameterInfo(DiffuseMapWeightName), MapWeight);
		const Hts::PaintRule Rule;
		const Hts::PaintColour Before{ Colour.R, Colour.G, Colour.B };
		if (!bHasColour || MapWeight >= 0.5f || !Hts::IsUnbelievablePaint(Before, Rule))
		{
			UE_LOG(LogTemp, Display, TEXT("Hts.Traffic.Paint: %s slot %d %s colour %s map weight %.2f: kept"), *GetNameSafe(Mesh), Slot, *Source->GetName(),
				bHasColour ? *FString::Printf(TEXT("%.3f %.3f %.3f"), Colour.R, Colour.G, Colour.B) : TEXT("(none)"), MapWeight);
			return nullptr;
		}
		const Hts::PaintColour After = Hts::BelievablePaint(Before, Rule);
		UMaterialInstanceDynamic* Fixed = UMaterialInstanceDynamic::Create(Source, GetTransientPackage());
		Fixed->SetVectorParameterValue(DiffuseColorName, FLinearColor(static_cast<float>(After.R), static_cast<float>(After.G), static_cast<float>(After.B), Colour.A));
		UE_LOG(LogTemp, Display, TEXT("Hts.Traffic.Paint: %s slot %d %s colour %.3f %.3f %.3f is neon, painted %.3f %.3f %.3f"),
			*GetNameSafe(Mesh), Slot, *Source->GetName(), Colour.R, Colour.G, Colour.B, After.R, After.G, After.B);
		return Fixed;
	}
}

TArray<int32> HtsTrafficPaint::PaintSlotsOf(const UStaticMesh* Mesh, float MinShare)
{
	TArray<int32> Out;
	const FStaticMeshRenderData* RenderData = Mesh ? Mesh->GetRenderData() : nullptr;
	if (!RenderData || RenderData->LODResources.Num() == 0) return Out;
	TMap<int32, uint32> TrianglesBySlot;
	uint64 Total = 0;
	for (const FStaticMeshSection& Section : RenderData->LODResources[0].Sections)
	{
		TrianglesBySlot.FindOrAdd(Section.MaterialIndex) += Section.NumTriangles;
		Total += Section.NumTriangles;
	}
	if (Total == 0) return Out;
	for (const TPair<int32, uint32>& Pair : TrianglesBySlot)
		if (static_cast<double>(Pair.Value) >= MinShare * static_cast<double>(Total)) Out.Add(Pair.Key);
	return Out;
}

bool HtsTrafficPaint::Apply(UMeshComponent* Comp, const UStaticMesh* Mesh, TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInstanceDynamic>>& Cache)
{
	if (!Comp) return false;
	bool bChanged = false;
	for (const int32 Slot : PaintSlotsOf(Mesh))
	{
		UMaterialInterface* Source = Comp->GetMaterial(Slot);
		if (!Source || Source->IsA<UMaterialInstanceDynamic>()) continue; // already ours (Apply ran on this component before)
		TObjectPtr<UMaterialInstanceDynamic>* Known = Cache.Find(Source);
		UMaterialInstanceDynamic* Fixed = Known ? Known->Get() : MakeFix(Source, Mesh, Slot);
		if (!Known) Cache.Add(Source, Fixed); // a null entry remembers "looked at, kept"
		if (!Fixed) continue;
		Comp->SetMaterial(Slot, Fixed);
		bChanged = true;
	}
	return bChanged;
}
