#pragma once

#include "CoreMinimal.h"

/** Small shared helpers (one definition for all translation units: the build may merge the .cpp files). */
FORCEINLINE FVector2d HtsXy(const FVector3d& P) { return FVector2d(P.X, P.Y); }
