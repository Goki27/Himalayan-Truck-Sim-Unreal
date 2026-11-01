#pragma once

// The lane graph v2 of the 1:1 corridor (graph_v2.json of road's -Task=CorridorBuild, schema 2, agreed with road-real-scale 30 Oct 2026) read into the
// traffic's road graph (HtsGraph.h), so the corridor map drives on the same network, negotiation and spawner as the old map (head order 31 Oct 2026).
//
// The file: OSM ways ("roads") with samples [s, x, y, z, hw, curv, ml, mr, gl, gr] in grid metres (x east, y north, z EGM96), the width record, lanes,
// oneway, bridge / tunnel, edge kinds per side (edge_l / edge_r runs: open / wall / drop / structure / unknown, DEM-derived, low confidence), and the OSM
// nodes two or more ways share ("junctions": node -> (road, s) list). It has no lanes of its own, no junction boxes and no connectors.
//
// The reader:
//   - cuts every way at the nodes it shares (with another way or with itself) into roads; a node with one road end is a free end, two ends a joint, three
//     or more a junction (T, X, N by the number of arms);
//   - brings the stations into the level's metres (Unreal x east, y south): x = grid x, y = -grid y, z unchanged. Road's HtsCorridorRoads::FFrame "game" frame (x - OffX,
//     -y - OffY) plus the offset its road cells are placed with (1 Nov 2026: the traffic used the game frame and drove 4 m beside the corridor's roads);
//   - lane half width hw = min(hw, ml, mr) per station (the agreement with road: the mesh pulls its inner edge in at OSM corners), drivable edge = hw (the
//     corridor builds no paved shoulder), what lies beyond from the edge kinds, a drop's height from gl / gr;
//   - class, lanes and speed by the world builder's own rules (HtsRoadClasses.cpp table, HtsRoadGraph.cpp LaneCounts and speed table);
//   - steps back each road end from a junction's node by the junction's room and joins the arms with connectors (every arm to every other, no U-turn),
//     ranks (the main road through has priority, side roads give way) and conflicts;
//   - curvature, heading and grade from the game-frame stations; the sight distances are a geometric proxy (see GraphV2Options::SightCapM);
//   - components and their spawn flag;
//   - then writes the graph as road_graph.json text and reads it back with LoadRoadGraph, so the v1 reader's full set of checks applies unchanged.
//
// Never trusts the file: every length, index and number is checked; a file with errors is refused with a readable fault list and an empty graph.

#include "HtsGraph.h"

#include <string>
#include <string_view>

namespace Hts
{
	/** Road's HtsCorridorRoads::FFrame offset of the square (grid -> game: x - OffX, -y - OffY); the level's metres are game + offset, so the stations need none. */
	struct GraphV2Frame
	{
		double OffX = 0.0, OffY = 0.0;
	};

	/** The frame of a corridor terrain.json (verts, quad_m, x0_m, y0_m): OffX = x0 + half, OffY = -y0 + half, half = (verts - 1) quad / 2 (road's MakeFrame). */
	HTSTRAFFICCORE_API bool FrameFromTerrainJson(std::string_view Text, GraphV2Frame& Out, std::string& OutError);

	struct GraphV2Options
	{
		/** A node this close to a way's end (metres) is that end, not a cut in the middle of the way. */
		double EndSnapM = 0.5;
		/** Room of a junction: each arm steps back from the node until it clears its neighbours (the carriageway edges no longer overlap), at least the widest
		 *  half width + JunctionPadM and at most JunctionMaxR. DESIGN VALUES (no source; road's corridor junction pads are of this size, HtsCorridorRoads.cpp
		 *  J.R 2.5 / CoreR 3.0 plus the arms' widths); risk: a connector cuts a corner of the drawn pad, or starts short of it. */
		double JunctionPadM = 1.0;
		double JunctionMaxR = 15.0;
		/** A joint (two road ends at one node) steps each end back this far: room for the connector, not a junction. Design value. */
		double JointStepM = 0.75;
		/** A road end never steps back more than this share of the road's length (short pieces between close nodes keep a length). Design value. */
		double MaxStepShare = 0.3;
		/** Usable ground beyond an "open" edge (vl / vr), metres. The game does not let the AI use verges (D75: VergeUsableMax 0), so this only feeds the
		 *  network's verge map. Design value. */
		double OpenVergeM = 0.5;
		/** The sight distance proxy: from a station along the road, the line of sight to a later centreline point is clear while the centreline between them
		 *  stays within hw + clearance of that line, the clearance by what lies on the inside of the bend: SightWallM beside a wall or a cut, SightOpenM beside
		 *  open ground or a drop. Capped at SightCapM and at the road's end. DESIGN VALUES (no measured sight lines on the corridor yet; the old map measured
		 *  them on the carved ground). Risk: a crest is not seen (no vertical sight), trees and houses are not seen. */
		double SightWallM = 0.5;
		double SightOpenM = 3.0;
		double SightCapM = 500.0;
		/** A connected set of roads shorter than this takes no traffic (spawn flag false). Design value. */
		double SpawnComponentMinM = 200.0;
		/** A road whose steepest station grade is above this is counted in GraphV2Stats::SteepRoads (the world keeps every vehicle that cannot climb it off
		 *  it, TrafficWorld::CanClimb); the graph keeps it. 0.35 = the top of what road's acceptance treats as a plausible grade (C06). */
		double SteepGrade = 0.35;
	};

	struct GraphV2Stats
	{
		int Ways = 0;
		int NarrowWays = 0;  // final width under 5.4 m (two 2.7 m lanes, the narrowest two-lane carriageway the negotiation treats as two-way)
		int Roads = 0;
		int Junctions = 0;   // three arms or more
		int Joints = 0;      // two arms
		int FreeEnds = 0;   // road ends at no junction (dead ends and the map's edge)
		int SteepRoads = 0;
		int NarrowedStations = 0; // stations where ml / mr pulled the lanes in by more than 1 cm
		int DuplicateStations = 0; // a station repeated within 1 mm of s (merged into one)
	};

	/**
	 * Reads graph_v2.json text into Out. True when there is no error-level fault; the graph is then complete and has passed LoadRoadGraph's checks. With any
	 * error the graph is left empty. Never throws on bad input.
	 */
	HTSTRAFFICCORE_API bool LoadGraphV2(std::string_view Text, const GraphV2Frame& Frame, RoadGraph& Out, FaultList& Faults, GraphV2Stats* OutStats = nullptr,
		const GraphV2Options& Options = GraphV2Options());
}
