#pragma once

#include "CoreMinimal.h"
#include "HtsHeightField.h"
#include "HtsMeshCells.h"
#include "HtsStrip.h"

/** What the tunnel builder did at the portals; the acceptance tests read it (M12). */
struct HTSWORLDGENCORE_API FHtsTunnelStats
{
	int32 Portals = 0;
	int32 WingWalls = 0;                   // retaining walls beside the headwalls that were built
	int32 WingsShortened = 0;              // cut short where the road beyond the portal bends toward them
	int32 WingsDropped = 0;                // not built: the ground beside the headwall is down to the road already
	int32 ClosedEnds = 0;                  // tunnel ends that no road leads out of: closed inside the hill by an end wall, no portal in the open
	TArray<TArray<FVector3d>> WingLines;   // the inner face of every wing wall at road level, for the check that none stands in a road
};

/** Bridge decks and tunnels (port of add_bridge / add_tunnel in Tools/roads/gen_roads.py): the deck underside with its girder fascia, parapet rails, piers where the deck stands high above the ground
 *  (never on another road), abutments; a lined tunnel tube with a headwall around each portal. */
class HTSWORLDGENCORE_API FHtsStructures
{
public:
	/** Prepares the hash of all road centre lines: a pier is never built on another road (a deck over a hairpin leg). */
	void BuildPierBlock(const TArray<FHtsStrip>& Strips);

	int32 AddBridge(FHtsMeshCells& Cells, const FHtsStrip& St, int32 StripIndex, const FHtsHeightField* Ground, bool bContinuesAtStart = false, bool bContinuesAtEnd = false) const;   // bContinues*: another deck goes on at that end (a node of two decks): the deck is over the ground there, no abutment
	/** bClosedStart / bClosedEnd: no road leads out of that end of the tunnel (a dead end of the data that could not be linked): the tube is closed inside the hill by an end wall instead of a portal. */
	int32 AddTunnel(FHtsMeshCells& Cells, const FHtsStrip& St, int32 StripIndex, const FHtsHeightField* Ground, FHtsTunnelStats* Stats = nullptr, bool bClosedStart = false, bool bClosedEnd = false) const;

private:
	struct FSample { int32 Strip; double X, Y, Half; };
	TMap<FIntPoint, TArray<FSample>> PierHash;
	bool PierBlocked(int32 StripIndex, double X, double Y, double Margin = 2.4) const;
};
