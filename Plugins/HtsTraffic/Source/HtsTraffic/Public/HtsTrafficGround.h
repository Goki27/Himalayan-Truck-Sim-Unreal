#pragma once

// The road surface under a traffic wheel. The core's own height and the rendered road can disagree by metres in places (the graph and the
// level are built by different steps; the squeeze makes 28 % grades): playtest round 2, 2026-10-26, a van hovered with its wheels in the
// air at a -28 % grade. Every static surface within 8 m above and 12 m below is seen, and the one nearest the core's own height is the road
// (a surface above counts double), so a deck, a parapet, a sign or a tree's crown is never taken for it (2026-10-28).

#include "CoreMinimal.h"

class AActor;
class UWorld;

namespace HtsTrafficGround
{
	/** The Z (cm) of the road under At (world cm, the core's own height): of the upward faces of WorldStatic objects within 8 m above and
	 *  12 m below, ignoring Ignore, the one nearest At's height (a face above it counting double); false when there is none. A hit the
	 *  trace started inside of is no surface. */
	HTSTRAFFIC_API bool Trace(UWorld* World, const FVector& At, const AActor* Ignore, float& OutZ);
}
