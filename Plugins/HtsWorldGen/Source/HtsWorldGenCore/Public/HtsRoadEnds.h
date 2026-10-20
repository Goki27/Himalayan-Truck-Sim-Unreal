#pragma once

#include "CoreMinimal.h"
#include "HtsHeightField.h"
#include "HtsMeshCells.h"
#include "HtsStrip.h"

/** End treatments of roads that stop in the open (never a square cut): lanes and tracks narrow to a point and settle into the ground, highways get a rounded turning bulb. */
namespace HtsRoadEnds
{
	/** Class 3 and below: the surface narrows over TipLenM, its edges turn to dirt, the wear fades. Returns the triangle count. */
	HTSWORLDGENCORE_API int32 AddTip(FHtsMeshCells& Cells, const FHtsStrip& St, bool bAtStart, const FHtsHeightField* Ground);
	/** Main roads: a half disc of the road's own material with a skirt around the rim. */
	HTSWORLDGENCORE_API int32 AddCap(FHtsMeshCells& Cells, const FHtsStrip& St, bool bAtStart, const FHtsHeightField* Ground);
}
