#pragma once

// Believable paint on the catalogue (Indian) traffic bodies. The colour of a traffic car is not varied anywhere in code: it is the flat
// DiffuseColor the FBX import baked into the body's paint material (playtest 2026-10-26, shot_84: the lime hatchback is
// Car_Hatch_A/M_Car_Hatch_A_02, DiffuseColor 0.235 1.0 0.0; Car_Hatch_C/M_Car_Hatch_C_00 holds the same). The paint slots are the material
// slots with at least 15 % of the LOD-0 triangles (lamps, glass and trim are small and keep their saturated colours); when a flat colour fails
// Hts::IsUnbelievablePaint it is replaced, on a dynamic instance shared by every car with that material, by Hts::BelievablePaint.

#include "CoreMinimal.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;
class UStaticMesh;

namespace HtsTrafficPaint
{
	/** The material slots that hold at least MinShare of the LOD-0 triangles (the body paint), empty without render data. */
	HTSTRAFFIC_API TArray<int32> PaintSlotsOf(const UStaticMesh* Mesh, float MinShare = 0.15f);

	/** Tones the paint slots of Comp down where they are neon (see the file comment). Cache: source material -> its toned-down instance,
	 *  owned by the caller so one instance serves every car. True when a slot was changed. Logs each material it looks at once. */
	HTSTRAFFIC_API bool Apply(UMeshComponent* Comp, const UStaticMesh* Mesh, TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInstanceDynamic>>& Cache);
}
