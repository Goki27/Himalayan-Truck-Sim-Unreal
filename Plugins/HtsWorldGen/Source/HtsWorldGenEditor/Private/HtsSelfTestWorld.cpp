#include "HtsSelfTest.h"
#include "HtsRoadClasses.h"

/**
 * Structures and water: bridges, viaducts, tunnels, lakes and rivers. A bridge or tunnel is a road of the data that carries a flag (bBridge / bTunnel and a structure name); the terrain has to stay
 * under a bridge and over a tunnel, the ends have to meet the roads that lead to them, and the junction surfaces next to them must not wrap around them.
 */
using namespace HtsSelfTest;

namespace
{
	/** A road along a plan course at one height, with a point every Spacing metres. */
	void AddRoadZ(FScenario& S, int32 Uid, int32 Cls, double Width, const TArray<FVector2d>& Course, double Z, double Spacing = 5.0)
	{
		TArray<FVector3d> P;
		for (int32 i = 0; i + 1 < Course.Num(); ++i)
		{
			const double L = FVector2d::Distance(Course[i], Course[i + 1]);
			const int32 N = FMath::Max(1, FMath::CeilToInt(L / Spacing));
			for (int32 k = (i == 0 ? 0 : 1); k <= N; ++k) { const FVector2d Q = Course[i] + (Course[i + 1] - Course[i]) * (static_cast<double>(k) / N); P.Add(FVector3d(Q.X, Q.Y, Z)); }
		}
		AddRoad3(S, Uid, Cls, Width, P);
	}

	/** A road over a stream: approach roads on the ground and a bridge deck of the given length between them at a fixed height. */
	void AddBridgeRoad(FScenario& S, int32 UidBase, int32 Cls, double Width, double X0, double X1, double Y, double DeckX0, double DeckX1, double DeckZ)
	{
		AddRoad(S, UidBase, Cls, Width, Line(FVector2d(X0, Y), FVector2d(DeckX0, Y)));
		TArray<FVector3d> Deck;
		for (double X = DeckX0; X <= DeckX1 + 1e-6; X += FMath::Max(1.0, (DeckX1 - DeckX0) / 4.0)) Deck.Add(FVector3d(X, Y, DeckZ));
		if (Deck.Last().X < DeckX1 - 1e-6) Deck.Add(FVector3d(DeckX1, Y, DeckZ));
		AddRoad3(S, UidBase + 1, Cls, Width, Deck);
		FHtsRoad& D = Road(S, UidBase + 1);
		D.bBridge = true; D.Structure = TEXT("river");
		AddRoad(S, UidBase + 2, Cls, Width, Line(FVector2d(DeckX1, Y), FVector2d(X1, Y)));
	}

	/** A hill with a tunnel through it along y = 0: the tunnel road is flagged, the approaches follow the ground. */
	void AddTunnelRoad(FScenario& S, int32 UidBase, int32 Cls, double Width, double TunnelX0, double TunnelX1, double Z, double Y = 0.0)
	{
		AddRoad3(S, UidBase, Cls, Width, { FVector3d(-200, Y, Z), FVector3d(TunnelX0, Y, Z) });
		TArray<FVector3d> Tube;
		for (double X = TunnelX0; X <= TunnelX1 + 1e-6; X += 5.0) Tube.Add(FVector3d(X, Y, Z));
		AddRoad3(S, UidBase + 1, Cls, Width, Tube);
		FHtsRoad& T = Road(S, UidBase + 1);
		T.bTunnel = true; T.Structure = TEXT("tunnel");
		AddRoad3(S, UidBase + 2, Cls, Width, { FVector3d(TunnelX1, Y, Z), FVector3d(200, Y, Z) });
		// the approach roads need points every few metres like the data has them
		for (int32 U : { UidBase, UidBase + 2 })
		{
			FHtsRoad& R = Road(S, U);
			const FVector3d A = R.Pts[0], B = R.Pts.Last();
			R.Pts.Reset();
			const int32 N = FMath::Max(1, FMath::CeilToInt(FVector3d::Distance(A, B) / 5.0));
			for (int32 k = 0; k <= N; ++k) R.Pts.Add(A + (B - A) * (static_cast<double>(k) / N));
		}
	}

	void ExpectTunnelCovered(FChecks& C, const FScenario& S, const FHtsGenerateResult& R, double X, double Y, double RoadZ, double RoofM)
	{
		const double G = CarvedAt(R, X, Y);
		C.Expect(G >= RoadZ + RoofM, FString::Printf(TEXT("%s: the hill stays over the tunnel at (%.0f, %.0f)"), *S.Name, X, Y), FString::Printf(TEXT("ground %.1f m, road %.1f m, wanted %.1f m of rock"), G, RoadZ, RoofM));
	}
}

// ============================================================================================================================ bridges
HTS_SCENARIO(structure_bridge_river)
{
	FScenario Sc(TEXT("structure_bridge_river"));
	Sc.Ground = WithGully(Flat(100.0), 0.0, 6.0, 12.0);
	AddBridgeRoad(Sc, 1, 1, 6.0, -200, 200, 0, -22, 22, 100.3);
	FHtsCarveRiver Rv;
	Rv.Name = TEXT("test stream"); Rv.Width = 6.0;
	Rv.Pts = { FVector3d(0, -250, 94.2), FVector3d(0, 250, 94.2) };
	Sc.Inputs.Rivers.Add(Rv);
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the bridge is built"), R.MeshStats.Bridges, 1);
		ExpectAtLeast(C, S, TEXT("the bridge has its parapets and piers (structure triangles)"), CountSlotTriangles(*R.Cells, TEXT("STRUCT")), 20);
	};
	return Sc;
}

HTS_SCENARIO(structure_bridge_short_11m)
{
	// the site the producer circled (2026-10-20, SH 09 near x -4700): an 11 m bridge between two nodes, a side road joining at one end
	FScenario Sc(TEXT("structure_bridge_short_11m"));
	Sc.Ground = WithGully(Flat(100.0), 0.0, 4.0, 8.0);
	AddBridgeRoad(Sc, 1, 1, 6.0, -200, 200, 0, -5.5, 5.5, 100.3);
	AddRoad(Sc, 10, 4, 3.0, Line(FVector2d(-8, 0), FVector2d(-70, 80)));         // the village road leaves the highway just before the bridge, up the west bank
	Sc.AllowFail = { TEXT("N10"), TEXT("G01") };                                   // the approach roads follow a 4 m gully down to the deck: steep and partly under the bank (the data's doing)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the bridge is built"), R.MeshStats.Bridges, 1);
		ExpectJunction(C, S, R, -8, 0, 3, 16.0);
	};
	return Sc;
}

HTS_SCENARIO(structure_bridge_between_junctions)
{
	// a bridge with a side road at each end: both ends are junctions, the deck is shorter than the two surfaces are wide
	FScenario Sc(TEXT("structure_bridge_between_junctions"));
	Sc.Ground = WithGully(Flat(100.0), 0.0, 4.0, 8.0);
	AddBridgeRoad(Sc, 1, 1, 6.0, -200, 200, 0, -7, 7, 100.3);
	AddRoad(Sc, 10, 3, 4.8, Line(FVector2d(-12, 0), FVector2d(-12, 120)));
	AddRoad(Sc, 11, 3, 4.8, Line(FVector2d(12, 0), FVector2d(12, -120)));
	Sc.AllowFail = { TEXT("M04") };                                                // known: a pad corner overlaps the end of the deck by a few square metres (see the plugin document)
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectAtLeast(C, S, TEXT("the bridge is built"), R.MeshStats.Bridges, 1); };
	return Sc;
}

HTS_SCENARIO(structure_bridge_free_end)
{
	FScenario Sc(TEXT("structure_bridge_free_end"));
	Sc.Ground = WithGully(Flat(100.0), 0.0, 6.0, 12.0);
	AddRoad(Sc, 1, 1, 6.0, Line(FVector2d(-200, 0), FVector2d(-22, 0)));
	TArray<FVector3d> Deck = { FVector3d(-22, 0, 100.3), FVector3d(-11, 0, 100.3), FVector3d(0, 0, 100.3), FVector3d(11, 0, 100.3), FVector3d(22, 0, 100.3) };
	AddRoad3(Sc, 2, 1, 6.0, Deck);
	Road(Sc, 2).bBridge = true; Road(Sc, 2).Structure = TEXT("river");          // the bridge ends in the open: no road behind it
	Sc.Tweak = [](FHtsGenerateOptions& O) { O.Mesher.Stubs.bEnabled = false; O.Mesher.DeckEnds.bEnabled = false; };            // (the detector test: without the road beyond the deck, N07 must see the end)
	Sc.ExpectFail = { TEXT("N07") };
	return Sc;
}

// ============================================================================================================================ tunnels
HTS_SCENARIO(structure_tunnel_straight_80m)
{
	FScenario Sc(TEXT("structure_tunnel_straight_80m"));
	Sc.Ground = WithHill(Flat(100.0), 0.0, 0.0, 40.0, 60.0);
	AddTunnelRoad(Sc, 1, 1, 6.0, -45, 45, 100.3);
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the tunnel is built"), R.MeshStats.Tunnels, 1);
		ExpectAtLeast(C, S, TEXT("the tunnel has its tube and portals (structure triangles)"), CountSlotTriangles(*R.Cells, TEXT("STRUCT")), 200);
		ExpectTunnelCovered(C, S, R, 0.0, 0.0, 100.3, 8.0);
		ExpectTunnelCovered(C, S, R, 20.0, 0.0, 100.3, 3.0);
	};
	return Sc;
}

HTS_SCENARIO(structure_tunnel_short_15m)
{
	FScenario Sc(TEXT("structure_tunnel_short_15m"));
	Sc.Ground = WithHill(Flat(100.0), 0.0, 0.0, 14.0, 20.0);
	AddTunnelRoad(Sc, 1, 2, 5.4, -7.5, 7.5, 100.3);
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectAtLeast(C, S, TEXT("the tunnel is built"), R.MeshStats.Tunnels, 1); };
	return Sc;
}

HTS_SCENARIO(structure_tunnel_curved)
{
	FScenario Sc(TEXT("structure_tunnel_curved"));
	Sc.Ground = WithHill(Flat(100.0), 38.0, 10.0, 42.0, 50.0);
	const FVector2d Centre(0, 90);
	AddRoadZ(Sc, 1, 1, 6.0, Line(FVector2d(-180, 0), FVector2d(0, 0)), 100.3);
	AddRoadZ(Sc, 2, 1, 6.0, Arc(Centre, 90.0, -90.0, -40.0, 3.0), 100.3);
	Road(Sc, 2).bTunnel = true; Road(Sc, 2).Structure = TEXT("tunnel");
	const FVector2d ArcEnd = Centre + FVector2d(90.0 * FMath::Cos(FMath::DegreesToRadians(-20.0)), 90.0 * FMath::Sin(FMath::DegreesToRadians(-20.0)));
	const FVector2d Tangent(-FMath::Sin(FMath::DegreesToRadians(-20.0)), FMath::Cos(FMath::DegreesToRadians(-20.0)));       // the road goes on in the direction it left the arc in
	AddRoadZ(Sc, 3, 1, 6.0, Join(Arc(Centre, 90.0, -40.0, -20.0, 3.0), Line(ArcEnd, ArcEnd + Tangent * 110.0)), 100.3);
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the curved tunnel is built"), R.MeshStats.Tunnels, 1);
		ExpectTunnelCovered(C, S, R, 38.0, 8.0, 100.3, 6.0);
	};
	return Sc;
}

HTS_SCENARIO(structure_tunnel_hairpin_exit)
{
	// the road bends sharply (14 m radius) right after the portal: the wing wall on the inside of the bend must stop before it stands in the road, the other wing may run its full length
	FScenario Sc(TEXT("structure_tunnel_hairpin_exit"));
	Sc.Ground = WithHill(Flat(100.0), 0.0, 0.0, 40.0, 60.0);
	AddTunnelRoad(Sc, 1, 1, 6.0, -45, 45, 100.3);
	Sc.Net.Roads.RemoveAll([](const FHtsRoad& R) { return R.Uid == 3; });
	const FVector2d Centre(45, 14);
	const double EndAng = 10.0;
	const FVector2d ArcEnd = Centre + FVector2d(14.0 * FMath::Cos(FMath::DegreesToRadians(EndAng)), 14.0 * FMath::Sin(FMath::DegreesToRadians(EndAng)));
	const FVector2d Dir(-FMath::Sin(FMath::DegreesToRadians(EndAng)), FMath::Cos(FMath::DegreesToRadians(EndAng)));
	AddRoadZ(Sc, 3, 1, 6.0, Join(Arc(Centre, 14.0, -90.0, EndAng, 2.0), Line(ArcEnd, ArcEnd + Dir * 110.0)), 100.3);
	Sc.AllowFail = { TEXT("N12"), TEXT("N19"), TEXT("N10") };                                            // a 14 m bend is tighter than the half width allows: the data's doing, not the portal's
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the tunnel has its two portals"), R.MeshStats.Tunnel.Portals, 2);
		ExpectAtLeast(C, S, TEXT("wing walls are built where there is room"), R.MeshStats.Tunnel.WingWalls, 1);
		C.Expect(FindTest(R.Acceptance, TEXT("M12")) == nullptr || FindTest(R.Acceptance, TEXT("M12"))->bPass, FString::Printf(TEXT("%s: no wing wall stands in the road"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(structure_tunnel_two_in_row)
{
	FScenario Sc(TEXT("structure_tunnel_two_in_row"));
	Sc.Ground = WithHill(WithHill(Flat(100.0), -60.0, 0.0, 36.0, 45.0), 60.0, 0.0, 36.0, 45.0);
	AddRoad3(Sc, 1, 1, 6.0, { FVector3d(-200, 0, 100.3), FVector3d(-95, 0, 100.3) });
	auto Tube = [&](int32 Uid, double X0, double X1) { TArray<FVector3d> T; for (double X = X0; X <= X1 + 1e-6; X += 5.0) T.Add(FVector3d(X, 0, 100.3)); AddRoad3(Sc, Uid, 1, 6.0, T); Road(Sc, Uid).bTunnel = true; Road(Sc, Uid).Structure = TEXT("tunnel"); };
	Tube(2, -95, -25);
	AddRoad3(Sc, 3, 1, 6.0, { FVector3d(-25, 0, 100.3), FVector3d(25, 0, 100.3) });
	Tube(4, 25, 95);
	AddRoad3(Sc, 5, 1, 6.0, { FVector3d(95, 0, 100.3), FVector3d(200, 0, 100.3) });
	for (int32 U : { 1, 3, 5 }) { FHtsRoad& R = Road(Sc, U); const FVector3d A = R.Pts[0], B = R.Pts.Last(); R.Pts.Reset(); const int32 N = FMath::Max(1, FMath::CeilToInt(FVector3d::Distance(A, B) / 5.0)); for (int32 k = 0; k <= N; ++k) R.Pts.Add(A + (B - A) * (static_cast<double>(k) / N)); }
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectAtLeast(C, S, TEXT("both tunnels are built"), R.MeshStats.Tunnels, 2); };
	return Sc;
}

HTS_SCENARIO(structure_tunnel_portal_junction)
{
	FScenario Sc(TEXT("structure_tunnel_portal_junction"));
	Sc.Ground = WithHill(Flat(100.0), 0.0, 0.0, 40.0, 60.0);
	AddTunnelRoad(Sc, 1, 1, 6.0, -45, 45, 100.3);
	AddRoad3(Sc, 10, 3, 4.8, { FVector3d(-62, 0, 100.3), FVector3d(-62, 40, 100.3), FVector3d(-62, 80, 100.3), FVector3d(-62, 120, 100.3) });   // a village road joins the highway 17 m before the portal
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectAtLeast(C, S, TEXT("the tunnel is built"), R.MeshStats.Tunnels, 1); ExpectJunction(C, S, R, -62, 0, 3, 16.0); };
	return Sc;
}

HTS_SCENARIO(structure_tunnel_steep_grade)
{
	FScenario Sc(TEXT("structure_tunnel_steep_grade"));
	Sc.Ground = WithHill(Slope(100.0, 0.0, 0.0), 0.0, 0.0, 60.0, 70.0);
	AddRoad3(Sc, 1, 1, 6.0, { FVector3d(-200, 0, 100.3), FVector3d(-45, 0, 100.3) });
	TArray<FVector3d> Tube;
	for (double X = -45.0; X <= 45.0 + 1e-6; X += 5.0) Tube.Add(FVector3d(X, 0, 100.3 + 0.10 * (X + 45.0)));   // a 10 % climb through the hill
	AddRoad3(Sc, 2, 1, 6.0, Tube);
	Road(Sc, 2).bTunnel = true; Road(Sc, 2).Structure = TEXT("tunnel");
	AddRoad3(Sc, 3, 1, 6.0, { FVector3d(45, 0, 109.3), FVector3d(200, 0, 109.3) });
	for (int32 U : { 1, 3 }) { FHtsRoad& R = Road(Sc, U); const FVector3d A = R.Pts[0], B = R.Pts.Last(); R.Pts.Reset(); const int32 N = FMath::Max(1, FMath::CeilToInt(FVector3d::Distance(A, B) / 5.0)); for (int32 k = 0; k <= N; ++k) R.Pts.Add(A + (B - A) * (static_cast<double>(k) / N)); }
	Sc.AllowFail = { TEXT("N10") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectAtLeast(C, S, TEXT("the tunnel is built"), R.MeshStats.Tunnels, 1); };
	return Sc;
}

HTS_SCENARIO(structure_tunnel_no_hill)
{
	// a tunnel that the terrain does not need: a flag in the data on flat ground must not break the build
	FScenario Sc(TEXT("structure_tunnel_no_hill"));
	AddTunnelRoad(Sc, 1, 2, 5.4, -30, 30, 100.3);
	Sc.AllowFail = { TEXT("G03"), TEXT("G01") };
	Sc.ExpectFail = { TEXT("S01") };                                       // the detector has to see it: a tube on flat ground pokes out of it
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectAtLeast(C, S, TEXT("the tunnel is built"), R.MeshStats.Tunnels, 1); };
	return Sc;
}

// ============================================================================================================================ water
HTS_SCENARIO(water_lake_cross)
{
	FScenario Sc(TEXT("water_lake_cross"));
	AddRoad(Sc, 1, 1, 6.0, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	FHtsCarveLake Lk;
	Lk.Name = TEXT("test lake"); Lk.Z = 100.6; Lk.Depth = 3.0;
	Lk.Pts = { FVector2d(-60, -60), FVector2d(60, -60), FVector2d(60, 60), FVector2d(-60, 60) };
	Sc.Inputs.Lakes.Add(Lk);
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectAtLeast(C, S, TEXT("a road through a lake becomes a deck"), R.MeshStats.WaterDecks, 1); };
	return Sc;
}

HTS_SCENARIO(water_river_cross_90)
{
	FScenario Sc(TEXT("water_river_cross_90"));
	AddRoad(Sc, 1, 1, 6.0, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	FHtsCarveRiver Rv;
	Rv.Name = TEXT("test river"); Rv.Width = 8.0;
	Rv.Pts = { FVector3d(0, -250, 100.2), FVector3d(0, 250, 100.2) };
	Sc.Inputs.Rivers.Add(Rv);
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectAtLeast(C, S, TEXT("a road over a river becomes a deck"), R.MeshStats.WaterDecks, 1); };
	return Sc;
}

HTS_SCENARIO(water_river_cross_30deg)
{
	FScenario Sc(TEXT("water_river_cross_30deg"));
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	FHtsCarveRiver Rv;
	Rv.Name = TEXT("test river"); Rv.Width = 8.0;
	const double A = FMath::DegreesToRadians(30.0);
	Rv.Pts = { FVector3d(-250 * FMath::Sin(A), -250 * FMath::Cos(A), 100.2), FVector3d(250 * FMath::Sin(A), 250 * FMath::Cos(A), 100.2) };
	Sc.Inputs.Rivers.Add(Rv);
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectAtLeast(C, S, TEXT("a road over an oblique river becomes a deck"), R.MeshStats.WaterDecks, 1); };
	return Sc;
}

HTS_SCENARIO(water_river_parallel_5m)
{
	FScenario Sc(TEXT("water_river_parallel_5m"));
	AddRoad(Sc, 1, 2, 5.4, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	FHtsCarveRiver Rv;
	Rv.Name = TEXT("test river"); Rv.Width = 6.0;
	Rv.Pts = { FVector3d(-250, 9, 99.0), FVector3d(250, 9, 99.0) };
	Sc.Inputs.Rivers.Add(Rv);
	return Sc;
}

HTS_SCENARIO(water_lake_shore)
{
	FScenario Sc(TEXT("water_lake_shore"));
	AddRoad(Sc, 1, 2, 5.4, Arc(FVector2d(0, 0), 70.0, 200.0, 340.0));                 // a road round the south shore of a lake
	FHtsCarveLake Lk;
	Lk.Name = TEXT("shore lake"); Lk.Z = 99.5; Lk.Depth = 3.0;
	for (int32 k = 0; k < 16; ++k) { const double A = 2.0 * PI * k / 16.0; Lk.Pts.Add(FVector2d(60.0 * FMath::Cos(A), 60.0 * FMath::Sin(A))); }
	Sc.Inputs.Lakes.Add(Lk);
	return Sc;
}

HTS_SCENARIO(water_road_ends_in_lake)
{
	FScenario Sc(TEXT("water_road_ends_in_lake"));
	AddRoad(Sc, 1, 3, 4.8, Line(FVector2d(-200, 0), FVector2d(-20, 0)));
	FHtsCarveLake Lk;
	Lk.Name = TEXT("test lake"); Lk.Z = 100.0; Lk.Depth = 3.0;
	Lk.Pts = { FVector2d(-60, -60), FVector2d(60, -60), FVector2d(60, 60), FVector2d(-60, 60) };
	Sc.Inputs.Lakes.Add(Lk);
	Sc.AllowFail = { TEXT("N06"), TEXT("N07"), TEXT("N08"), TEXT("N15"), TEXT("P02") };                // the road ends in the water, nothing is removed any more (producer 2026-10-23): N15 sees the 35 m in the lake, open: a shore turning area / boat ramp
	return Sc;
}

HTS_SCENARIO(water_two_rivers)
{
	FScenario Sc(TEXT("water_two_rivers"));
	AddRoad(Sc, 1, 1, 6.0, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	for (int32 k = 0; k < 2; ++k)
	{
		FHtsCarveRiver Rv;
		Rv.Name = FString::Printf(TEXT("river %d"), k); Rv.Width = 7.0;
		const double X = k == 0 ? -70.0 : 80.0;
		Rv.Pts = { FVector3d(X, -250, 100.2), FVector3d(X, 250, 100.2) };
		Sc.Inputs.Rivers.Add(Rv);
	}
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectAtLeast(C, S, TEXT("both rivers get a deck"), R.MeshStats.WaterDecks, 2); };
	return Sc;
}

HTS_SCENARIO(water_wide_river_30m)
{
	FScenario Sc(TEXT("water_wide_river_30m"));
	AddRoad(Sc, 1, 1, 6.0, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	FHtsCarveRiver Rv;
	Rv.Name = TEXT("wide river"); Rv.Width = 30.0;
	Rv.Pts = { FVector3d(0, -250, 100.2), FVector3d(0, 250, 100.2) };
	Sc.Inputs.Rivers.Add(Rv);
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectAtLeast(C, S, TEXT("the road over the wide river becomes a deck"), R.MeshStats.WaterDecks, 1); };
	return Sc;
}

HTS_SCENARIO(water_short_road_between_decks)
{
	// a 6 m piece of road lies wholly inside the margin of a river crossing (a road cut into pieces by the junctions of the data, a different class beside it so the weld keeps it a piece of
	// its own): it must become a deck too, not stay a stretch of road across the river (16 of these on the Uttarakhand map failed N16)
	FScenario Sc(TEXT("water_short_road_between_decks"));
	AddRoad(Sc, 1, 1, 6.0, Line(FVector2d(-200, 0), FVector2d(-23, 0)));
	AddRoad(Sc, 2, 3, 5.4, Line(FVector2d(-23, 0), FVector2d(-17, 0)));
	AddRoad(Sc, 3, 1, 6.0, Line(FVector2d(-17, 0), FVector2d(200, 0)));
	FHtsCarveRiver Rv;
	Rv.Name = TEXT("test river"); Rv.Width = 8.0;
	Rv.Pts = { FVector3d(-20, -250, 100.2), FVector3d(-20, 250, 100.2) };
	Sc.Inputs.Rivers.Add(Rv);
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		FHtsRoadNetwork N = S.Net;
		HtsNetworkOps::MarkWaterCrossings(N, S.Inputs);
		int32 Open = 0;
		for (const FHtsRoad& Rd : N.Roads) { if (Rd.Length() < 12.0 && !Rd.bBridge && Rd.Structure.IsEmpty()) ++Open; }
		ExpectAtMost(C, S, TEXT("the short piece of road over the river is a deck"), Open, 0);
		ExpectAtLeast(C, S, TEXT("the crossing is built as a deck"), R.MeshStats.WaterDecks, 1);
	};
	return Sc;
}

HTS_SCENARIO(link_same_ref_hairpin)
{
	// the two legs of a hairpin: the lower leg ends at the apex and the upper leg starts 41 m beside it, 12 m higher (29 %) and runs back the way the lower came. The plain link refuses both ways (it may turn
	// by 80 degrees, here 90 and 104), the broken-highway link joins the two ends by a U-turn. The NH109 above Kathgodam ended in the open at such a gap (hairpin squeezed by 1:19, two levels, no router path)
	FScenario Sc(TEXT("link_same_ref_hairpin"));
	TArray<FVector3d> Lower, Upper;
	for (double X = -200.0; X <= 0.0 + 1e-6; X += 20.0) Lower.Add(FVector3d(X, 0, 100.3));
	for (double X = 10.0; X >= -390.0 - 1e-6; X -= 20.0) Upper.Add(FVector3d(X, 40, 112.3));         // the upper leg is longer: the far ends of the two legs are out of reach of each other (194 m)
	AddRoad3(Sc, 1, 0, 7.2, Lower);
	AddRoad3(Sc, 2, 0, 7.2, Upper);
	Road(Sc, 1).Ref = TEXT("NH9");
	Road(Sc, 2).Ref = TEXT("NH 9");                                                              // the refs are compared without spaces
	Sc.AllowFail = { TEXT("N06"), TEXT("N10"), TEXT("N12"), TEXT("N19"), TEXT("G01"), TEXT("G03"), TEXT("M04"), TEXT("M08"), TEXT("M07"), TEXT("M03") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the broken highway is joined"), R.MeshStats.RefLink.Linked, 1);
		// the ends that touch no other road end: without the join the two middle ends are open as well (four), with it only the two outer ends of the highway are
		int32 Open = 0;
		const TArray<FHtsRoad>& Rs = R.Prepared.Roads;
		for (int32 a = 0; a < Rs.Num(); ++a)
		{
			if (Rs[a].Pts.Num() < 2) continue;
			for (int32 k = 0; k < 2; ++k)
			{
				const FVector3d& E = k == 0 ? Rs[a].Pts[0] : Rs[a].Pts.Last();
				bool bTouch = false;
				for (int32 b = 0; b < Rs.Num() && !bTouch; ++b)
				{
					if (b == a || Rs[b].Pts.Num() < 2) continue;
					for (int32 m = 0; m < 2; ++m)
					{
						const FVector3d& F = m == 0 ? Rs[b].Pts[0] : Rs[b].Pts.Last();
						if (FVector2d::Distance(FVector2d(E.X, E.Y), FVector2d(F.X, F.Y)) <= 3.5) bTouch = true;
					}
				}
				if (!bTouch) ++Open;
			}
		}
		ExpectAtMost(C, S, TEXT("only the two outer ends of the highway are left in the open (the middle ends are joined)"), Open, 2);
	};
	return Sc;
}

HTS_SCENARIO(link_same_ref_steep)
{
	// the end of a highway stands 100 m from the side of another road of its own ref, 22 m higher (22 %): the plain link refuses it (16 % for a main road), the highway takes the steeper link,
	// as a highway that ends in the open is worse than a steep one (the NH109 above Kathgodam: 25 % over 120 m to the junction of its other half)
	FScenario Sc(TEXT("link_same_ref_steep"));
	TArray<FVector3d> Stem, Cross;
	for (double Y = 260.0; Y >= 100.0 - 1e-6; Y -= 20.0) Stem.Add(FVector3d(0, Y, 100.3));
	for (double X = -75.0; X <= 75.0 + 1e-6; X += 25.0) Cross.Add(FVector3d(X, 0, 122.3));          // short: no point of it is far enough from the stem end for a plain grade
	AddRoad3(Sc, 1, 0, 7.2, Stem);
	AddRoad3(Sc, 2, 0, 7.2, Cross);
	Road(Sc, 1).Ref = TEXT("NH9");
	Road(Sc, 2).Ref = TEXT("NH 9");
	Sc.AllowFail = { TEXT("N06"), TEXT("N10"), TEXT("N12"), TEXT("N19"), TEXT("G01"), TEXT("G03"), TEXT("M04"), TEXT("M08"), TEXT("M07"), TEXT("M03"), TEXT("N26") };       // N26: the 22 m steep link leaves a pit beside its deck
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the highway end joins the highway beside it by the steeper link"), R.MeshStats.Link.RefLinked, 1);
	};
	return Sc;
}

HTS_SCENARIO(link_other_ref_steep_refused)
{
	// the same geometry with another highway beside it: the longer reach and the steeper grade are for a road of the highway's own ref only
	FScenario Sc(TEXT("link_other_ref_steep_refused"));
	TArray<FVector3d> Stem, Cross;
	for (double Y = 260.0; Y >= 100.0 - 1e-6; Y -= 20.0) Stem.Add(FVector3d(0, Y, 100.3));
	for (double X = -75.0; X <= 75.0 + 1e-6; X += 25.0) Cross.Add(FVector3d(X, 0, 122.3));          // short: no point of it is far enough from the stem end for a plain grade
	AddRoad3(Sc, 1, 0, 7.2, Stem);
	AddRoad3(Sc, 2, 0, 7.2, Cross);
	Road(Sc, 1).Ref = TEXT("NH9");
	Road(Sc, 2).Ref = TEXT("NH10");
	Sc.AllowFail = { TEXT("N06"), TEXT("N10"), TEXT("N12"), TEXT("N19"), TEXT("G01"), TEXT("G03"), TEXT("M04"), TEXT("M08"), TEXT("M07"), TEXT("M03") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtMost(C, S, TEXT("a steep link to the side of another highway is refused"), R.MeshStats.Link.Linked, 0);
	};
	return Sc;
}

HTS_SCENARIO(link_same_ref_close_leg)
{
	// a highway end that has to join its own highway at a shallow angle: the link runs beside the other road for a stretch, 8 m below it. The plain closeness rule (the carve needs the width of both roads plus
	// the height difference in plan between them) refuses that for a link to any road; a link to a road of its own ref may come 30 % closer (the NH109 above Kathgodam: 15 m from its other leg, 5 m below it)
	FScenario Sc(TEXT("link_same_ref_close_leg"));
	TArray<FVector3d> Stem, Cross;
	for (double X = 700.0; X >= 0.0 - 1e-6; X -= 25.0) Stem.Add(FVector3d(X, 24, 100.3));                  // the stem comes from far away: only its west end is near the highway
	for (double X = -250.0; X <= 250.0 + 1e-6; X += 25.0) Cross.Add(FVector3d(X, 0, 108.3));
	AddRoad3(Sc, 1, 0, 7.2, Stem);
	AddRoad3(Sc, 2, 0, 7.2, Cross);
	Road(Sc, 1).Ref = TEXT("NH9");
	Road(Sc, 2).Ref = TEXT("NH 9");
	Sc.AllowFail = { TEXT("N06"), TEXT("N10"), TEXT("N12"), TEXT("N19"), TEXT("G01"), TEXT("G03"), TEXT("G06"), TEXT("M04"), TEXT("M08"), TEXT("M07"), TEXT("M03") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the highway end joins its highway although the link runs close beside it"), R.MeshStats.Link.RefLinked, 1);
	};
	return Sc;
}

HTS_SCENARIO(link_deck_end_to_road)
{
	// the data lost the road beyond a bridge: its far end stands 48 m before the side of another road. The end links to that road like any free end (the bridge is never lengthened: the link is a
	// road of its own that starts at the end of the deck), so no bridge ends in the open (N07, 27 bridges of the Uttarakhand map did)
	FScenario Sc(TEXT("link_deck_end_to_road"));
	Sc.Ground = WithGully(Flat(100.0), 0.0, 6.0, 12.0);
	AddRoad(Sc, 1, 3, 5.4, Line(FVector2d(-200, 0), FVector2d(-22, 0)));
	TArray<FVector3d> Deck = { FVector3d(-22, 0, 100.3), FVector3d(-11, 0, 100.3), FVector3d(0, 0, 100.3), FVector3d(11, 0, 100.3), FVector3d(22, 0, 100.3) };
	AddRoad3(Sc, 2, 3, 5.4, Deck);
	Road(Sc, 2).bBridge = true; Road(Sc, 2).Structure = TEXT("river");
	AddRoad(Sc, 3, 3, 5.4, Line(FVector2d(70, -150), FVector2d(70, 150)));
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the end of the bridge is linked to the road beyond it"), R.MeshStats.Link.DeckLinked, 1);
		C.Expect(FindTest(R.Acceptance, TEXT("N07")) == nullptr || FindTest(R.Acceptance, TEXT("N07"))->bPass, FString::Printf(TEXT("%s: no bridge ends in the open"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(link_tunnel_end_to_road)
{
	// a tunnel whose far portal has no road behind it, another road 40 m ahead: the end links to it (a tunnel with a free end was a portal in the open, 2 of 26 on the Uttarakhand map)
	FScenario Sc(TEXT("link_tunnel_end_to_road"));
	Sc.Ground = WithHill(Flat(100.0), 0.0, 0.0, 40.0, 60.0);
	AddTunnelRoad(Sc, 1, 3, 5.4, -45, 45, 100.3);
	Sc.Net.Roads.RemoveAll([](const FHtsRoad& R) { return R.Uid == 3; });                            // no road behind the far portal
	AddRoad(Sc, 5, 3, 5.4, Line(FVector2d(85, -150), FVector2d(85, 150)));
	Sc.AllowFail = { TEXT("N12"), TEXT("N19"), TEXT("N10") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the end of the tunnel is linked to the road ahead"), R.MeshStats.Link.DeckLinked, 1);
		ExpectAtLeast(C, S, TEXT("the tunnel is built"), R.MeshStats.Tunnels, 1);
		C.Expect(FindTest(R.Acceptance, TEXT("N07")) == nullptr || FindTest(R.Acceptance, TEXT("N07"))->bPass, FString::Printf(TEXT("%s: no tunnel ends in the open"), *S.Name));
	};
	return Sc;
}

HTS_SCENARIO(water_dead_end_deck_kept)
{
	// a lane that ends inside the margin of a river: the water step makes a deck of its last stretch, and the deck would end in the open (nothing beyond it). Nothing is removed (producer, 2026-10-23); N07 sees
	// the deck end, the whole lane stays
	FScenario Sc(TEXT("water_dead_end_deck_kept"));
	AddRoad(Sc, 1, 4, 4.8, Line(FVector2d(-250, 0), FVector2d(4, 0)));
	FHtsCarveRiver Rv;
	Rv.Name = TEXT("test river"); Rv.Width = 8.0;
	Rv.Pts = { FVector3d(0, -300, 100.2), FVector3d(0, 300, 100.2) };
	Sc.Inputs.Rivers.Add(Rv);
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtMost(C, S, TEXT("nothing was removed"), R.MeshStats.StubsDropped, 0);
		const FHtsTestResult* N40 = FindTest(R.Acceptance, TEXT("N40"));
		C.Expect(N40 && N40->bPass, FString::Printf(TEXT("%s: no road of the data is missing (N40 %.0f m)"), *S.Name, N40 ? N40->Value : -1.0));
	};
	return Sc;
}

HTS_SCENARIO(tunnel_plan_deep_cut)
{
	// a district road runs at one height through a hill that stands 45 m over it: the cut would be a canyon (the road climbs nothing), so the terrain asks for a tunnel; the plan finds the run,
	// the road is cut into road - tunnel - road, the hill stays over the tube (S01) and the portals stand where the cut is only 10 m deep
	FScenario Sc(TEXT("tunnel_plan_deep_cut"));
	Sc.Ground = WithHill(Flat(100.0), 0.0, 0.0, 45.0, 90.0);
	AddRoadZ(Sc, 1, 2, 6.0, Line(FVector2d(-300, 0), FVector2d(300, 0)), 100.3);
	Sc.AllowFail = { TEXT("N06"), TEXT("N12"), TEXT("N19"), TEXT("N10") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		ExpectAtLeast(C, S, TEXT("the deep cut is planned as a tunnel"), R.TunnelPlan.Tunnels, 1);
		ExpectAtLeast(C, S, TEXT("the tunnel is built"), R.MeshStats.Tunnels, 1);
		ExpectAtLeast(C, S, TEXT("the tunnel has its two portals"), R.MeshStats.Tunnel.Portals, 2);
		C.Expect(FindTest(R.Acceptance, TEXT("S01")) == nullptr || FindTest(R.Acceptance, TEXT("S01"))->bPass, FString::Printf(TEXT("%s: the hill stays over the tunnel"), *S.Name));
		ExpectTunnelCovered(C, S, R, 0.0, 0.0, 100.3, 8.0);
	};
	return Sc;
}

HTS_SCENARIO(tunnel_plan_shallow_cut_stays)
{
	// the same hill only 10 m high (the planner wants a tunnel from 12 m over the road): a cutting is fine, no tunnel is planned
	FScenario Sc(TEXT("tunnel_plan_shallow_cut_stays"));
	Sc.Ground = WithHill(Flat(100.0), 0.0, 0.0, 10.0, 90.0);
	AddRoadZ(Sc, 1, 2, 6.0, Line(FVector2d(-300, 0), FVector2d(300, 0)), 100.3);
	Sc.AllowFail = { TEXT("N06") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectAtMost(C, S, TEXT("a shallow cut is no tunnel"), R.TunnelPlan.Tunnels, 0); };
	return Sc;
}

HTS_SCENARIO(tunnel_plan_near_junction_stays)
{
	// a deep cut that reaches to a junction: the portal would stand in the fork, so the cut stays a cutting (no tunnel within 24 m of a node)
	FScenario Sc(TEXT("tunnel_plan_near_junction_stays"));
	Sc.Ground = WithHill(Flat(100.0), -60.0, 0.0, 45.0, 90.0);
	AddRoadZ(Sc, 1, 2, 6.0, Line(FVector2d(-300, 0), FVector2d(300, 0)), 100.3);
	AddRoadZ(Sc, 2, 3, 4.8, Line(FVector2d(-70, 0), FVector2d(-70, 200)), 100.3);                  // a side road leaves in the middle of the cut
	Sc.AllowFail = { TEXT("N06"), TEXT("N12"), TEXT("N19"), TEXT("N10") };
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R) { ExpectAtMost(C, S, TEXT("no tunnel over a fork"), R.TunnelPlan.Tunnels, 0); };
	return Sc;
}

HTS_SCENARIO(water_river_under_junction)
{
	FScenario Sc(TEXT("water_river_under_junction"));
	AddRoad(Sc, 1, 1, 6.0, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 3, 4.8, Line(FVector2d(0, 0), FVector2d(0, 150)));
	FHtsCarveRiver Rv;
	Rv.Name = TEXT("test river"); Rv.Width = 8.0;
	Rv.Pts = { FVector3d(-250, 12, 100.2), FVector3d(250, 12, 100.2) };               // the river runs along the highway and under the side road
	Sc.Inputs.Rivers.Add(Rv);
	Sc.AllowFail = { TEXT("M08"), TEXT("N26") };                                    // the side road dips to the water level beside its junction: a few steep triangles; the river bed lies far below the deck there (N26)
	return Sc;
}
