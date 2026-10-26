#include "HtsTrafficGround.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"

bool HtsTrafficGround::Trace(UWorld* World, const FVector& At, const AActor* Ignore, float& OutZ)
{
	if (!World || At.ContainsNaN()) return false;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(HtsTrafficGroundSnap), false);
	if (Ignore) QueryParams.AddIgnoredActor(Ignore);
	static const FVector2D Windows[] = { FVector2D(200.0, 400.0), FVector2D(800.0, 1200.0) }; // cm above, cm below: near first, then wide
	for (const FVector2D& W : Windows)
	{
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, At + FVector(0.0, 0.0, W.X), At - FVector(0.0, 0.0, W.Y), ECC_Visibility, QueryParams) && !Hit.bStartPenetrating)
		{
			OutZ = static_cast<float>(Hit.Location.Z);
			return true;
		}
	}
	return false;
}
