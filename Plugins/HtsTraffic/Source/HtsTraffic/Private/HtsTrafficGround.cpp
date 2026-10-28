#include "HtsTrafficGround.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"

bool HtsTrafficGround::Trace(UWorld* World, const FVector& At, const AActor* Ignore, float& OutZ)
{
	if (!World || At.ContainsNaN()) return false;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(HtsTrafficGroundSnap), false);
	if (Ignore) QueryParams.AddIgnoredActor(Ignore);
	// every static surface on the line, not the first one from above (2026-10-28: a parapet, a sign or a tree's crown lifted the wheel onto its
	// top): an object-type multi trace reports them all. The ground is the face nearest the core's own height, a face above it counting
	// double (a road in a cut above the core is rarer than a thing standing over the road); a wall or a steep face is no ground.
	TArray<FHitResult> Hits;
	World->LineTraceMultiByObjectType(Hits, At + FVector(0.0, 0.0, 800.0), At - FVector(0.0, 0.0, 1200.0), FCollisionObjectQueryParams(ECC_WorldStatic), QueryParams);
	double Best = TNumericLimits<double>::Max();
	for (const FHitResult& Hit : Hits)
	{
		if (Hit.bStartPenetrating || Hit.ImpactNormal.Z < 0.3) continue;
		const double Dz = Hit.Location.Z - At.Z;
		const double Cost = Dz > 0.0 ? 2.0 * Dz : -Dz;
		if (Cost < Best)
		{
			Best = Cost;
			OutZ = static_cast<float>(Hit.Location.Z);
		}
	}
	return Best < TNumericLimits<double>::Max();
}
