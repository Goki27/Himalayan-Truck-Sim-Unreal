#pragma once

// The road surface under a traffic wheel. The core's own height and the rendered road can disagree by metres in places (the graph and the
// level are built by different steps; the squeeze makes 28 % grades): playtest round 2, 2026-10-26, a van hovered with its wheels in the
// air at a -28 % grade. A near window first (the road a little above or below the core's height), then once a wide one, so a deck or a
// road above is only taken when nothing is found near the core's own height.

#include "CoreMinimal.h"

class AActor;
class UWorld;

namespace HtsTrafficGround
{
	/** The Z (cm) of the first surface under At (world cm) on the Visibility channel, ignoring Ignore; false when there is none within
	 *  8 m above and 12 m below. A hit the trace started inside of (the core's height below the road) is no surface. */
	HTSTRAFFIC_API bool Trace(UWorld* World, const FVector& At, const AActor* Ignore, float& OutZ);
}
