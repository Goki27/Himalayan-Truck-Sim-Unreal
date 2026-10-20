#pragma once

#include "CoreMinimal.h"
#include "HtsHeightField.h"
#include "HtsMeshCells.h"
#include "HtsStrip.h"

/** Bridge decks and tunnels (port of add_bridge / add_tunnel in Tools/roads/gen_roads.py): the deck underside with its girder fascia, parapet rails, piers where the deck stands high above the ground
 *  (never on another road), abutments; a lined tunnel tube with a headwall around each portal. */
class HTSWORLDGENCORE_API FHtsStructures
{
public:
	/** Prepares the hash of all road centre lines: a pier is never built on another road (a deck over a hairpin leg). */
	void BuildPierBlock(const TArray<FHtsStrip>& Strips);

	int32 AddBridge(FHtsMeshCells& Cells, const FHtsStrip& St, int32 StripIndex, const FHtsHeightField* Ground) const;
	int32 AddTunnel(FHtsMeshCells& Cells, const FHtsStrip& St, const FHtsHeightField* Ground) const;

private:
	struct FSample { int32 Strip; double X, Y, Half; };
	TMap<FIntPoint, TArray<FSample>> PierHash;
	bool PierBlocked(int32 StripIndex, double X, double Y, double Margin = 2.4) const;
};
