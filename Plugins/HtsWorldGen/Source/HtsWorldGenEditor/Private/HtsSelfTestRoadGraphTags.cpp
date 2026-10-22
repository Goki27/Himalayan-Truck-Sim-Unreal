#include "HtsSelfTest.h"
#include "HtsRoadGraph.h"

/**
 * Road graph scenarios for the tags of the data (step 2 of stage N14): one-way streets (lanes and connectors only along the flow), one-way pieces through the welding of a road (only where the flow and the speed limit agree),
 * way ids and offsets through the splitting of crossing roads (also for a road whose points run against its way), posted speed limits, access and weight limits, traffic signals, stop and give-way signs on the arms of
 * junctions (by way id and by distance), crossings, traffic calming, toll booths, gates and level crossings as places. Every scenario is also built turned by 37 degrees and mirrored and turned by 90 degrees (see
 * HtsSelfTest.cpp): the positions of the control nodes are worked out from the roads of the scenario (Tweak reads the network it is given), so they turn with the map; the checks of the invariants (T01-T20) run on every copy.
 */
using namespace HtsSelfTest;
using namespace HtsGraph;

namespace
{
	const FHtsRoad* NetRoad(const FHtsRoadNetwork& N, int32 Uid)
	{
		for (const FHtsRoad& R : N.Roads) { if (R.Uid == Uid) return &R; }
		return nullptr;
	}

	/** Point at arc length D along the points of a road, shifted Lateral metres to the left of the direction of travel (the engine's frame: x east, y south, the left of (dx, dy) is (dy, -dx)). */
	FVector2d AlongRoad(const FHtsRoad& R, double D, double Lateral)
	{
		double Acc = 0.0;
		for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
		{
			const FVector2d A(R.Pts[i].X, R.Pts[i].Y), B(R.Pts[i + 1].X, R.Pts[i + 1].Y);
			const double L = FVector2d::Distance(A, B);
			if (Acc + L >= D || i + 2 == R.Pts.Num())
			{
				const double T = L > 1e-9 ? FMath::Clamp((D - Acc) / L, 0.0, 1.0) : 0.0;
				const FVector2d Dir = L > 1e-9 ? (B - A) / L : FVector2d(1.0, 0.0);
				return A + (B - A) * T + FVector2d(Dir.Y, -Dir.X) * Lateral;
			}
			Acc += L;
		}
		return FVector2d::ZeroVector;
	}

	FHtsRoadControl Control(const FVector2d& P, EControlKind Kind, std::initializer_list<int64> Ways = {})
	{
		FHtsRoadControl C;
		C.X = P.X; C.Y = P.Y; C.Kind = Kind;
		for (int64 W : Ways) C.Ways.Add(W);
		return C;
	}

	const FHtsGraphRoad* ByKey(const FHtsRoadGraph& G, const TCHAR* Key)
	{
		for (const FHtsGraphRoad& R : G.Roads) { if (R.Key == Key) return &R; }
		return nullptr;
	}

	int32 JunctionIndexAt(const FHtsRoadGraph& G, const FVector2d& P, double Within, int32 MinArms)
	{
		int32 Best = -1;
		double BestD = 1e30;
		for (int32 j = 0; j < G.Junctions.Num(); ++j)
		{
			if (G.Junctions[j].Arms.Num() < MinArms) continue;
			const double D = FVector2d::Distance(FVector2d(G.Junctions[j].X, G.Junctions[j].Y), P);
			if (D < Within && D < BestD) { BestD = D; Best = j; }
		}
		return Best;
	}

	int32 CountPlaces(const FHtsRoadGraph& G, EPlaceKind K)
	{
		int32 N = 0;
		for (const FHtsGraphPlace& P : G.Places) { if (P.Kind == K) ++N; }
		return N;
	}

	bool HaveGraph(FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		const bool bOk = R.Graph.IsValid() && R.Graph->Roads.Num() > 0;
		C.Expect(bOk, S.Name + TEXT(": the road graph is drawn"));
		return bOk;
	}

	FString FileText(const FHtsRoadGraph& G)
	{
		TArray<uint8> Bytes;
		HtsRoadGraphIo::WriteJson(G, Bytes);
		Bytes.Add(0);
		return FString(UTF8_TO_TCHAR(reinterpret_cast<const char*>(Bytes.GetData())));
	}
}

// ============================================================================================================================ one-way streets
HTS_SCENARIO(roadgraph_oneway_streets)
{
	// a state highway (two-way, east-west) crossed by a one-way street that runs south: north of the crossing the street flows towards the junction, south of it away from it. The crossing splits the street in two pieces that
	// keep the way id, the one-way direction and (through the split) the offset along the way. Connectors only along the flow: W, E and N arrive, W, E and S depart, so 3 x 3 - 2 = 7 movements
	FScenario Sc(TEXT("roadgraph_oneway_streets"));
	AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 3, 5.6, Line(FVector2d(0, -200), FVector2d(0, 200)));
	Road(Sc, 1).WayId = 7001; Road(Sc, 1).RealMetres = 380.0;
	Road(Sc, 2).WayId = 7002; Road(Sc, 2).RealMetres = 380.0; Road(Sc, 2).OneWayDir = 1; Road(Sc, 2).MaxKmh = 30;
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		C.Expect(G.Roads.Num() == 4, S.Name + TEXT(": four roads (each of the two is split at the crossing)"), FString::Printf(TEXT("%d"), G.Roads.Num()));
		int32 OneWay = 0;
		for (const FHtsGraphRoad& Rd : G.Roads)
		{
			if (Rd.Cls != 3) { C.Expect(Rd.OneWay == 0 && Rd.LanesFwd == 1 && Rd.LanesBwd == 1, S.Name + TEXT(": the highway is two-way with a lane each way")); continue; }
			++OneWay;
			C.Expect(Rd.OneWay == 1 && Rd.LanesFwd == 1 && Rd.LanesBwd == 0, S.Name + TEXT(": a piece of the street is one-way along its points with one lane and none the other way"), FString::Printf(TEXT("one-way %d, lanes %d / %d"), Rd.OneWay, Rd.LanesFwd, Rd.LanesBwd));
			C.Expect(FMath::Abs(Rd.SpeedKmh - 30.0) < 0.01, S.Name + TEXT(": the posted limit of 30 km/h is the lane speed"), FString::Printf(TEXT("%.1f"), Rd.SpeedKmh));
		}
		C.Expect(OneWay == 2, S.Name + TEXT(": two pieces of the one-way street"), FString::Printf(TEXT("%d"), OneWay));
		C.Expect(ByKey(G, TEXT("W7001@0")) && ByKey(G, TEXT("W7001@190")) && ByKey(G, TEXT("W7002@0")) && ByKey(G, TEXT("W7002@190")), S.Name + TEXT(": the keys name the way and the offset along it (W7001@0, W7001@190, W7002@0, W7002@190)"));
		int32 Ji = JunctionIndexAt(G, FVector2d(0, 0), 16.0, 4);
		C.Expect(Ji >= 0, S.Name + TEXT(": a junction of four arms at the crossing"));
		if (Ji < 0) return;
		const FHtsGraphJunction& J = G.Junctions[Ji];
		C.Expect(J.NumConnectors == 7, S.Name + TEXT(": seven connectors (three streams arrive, three leave)"), FString::Printf(TEXT("%d"), J.NumConnectors));
		// no connector arrives on the street against its flow or leaves on it against the flow (T19 checks the same on every copy)
		int32 AgainstFlow = 0;
		for (int32 c = J.FirstConnector; c < J.FirstConnector + J.NumConnectors; ++c)
		{
			const FHtsGraphConnector& K = G.Connectors[c];
			const FHtsGraphRoad &Ra = G.Roads[K.FromRoad], &Rb = G.Roads[K.ToRoad];
			if ((Ra.OneWay > 0 && K.FromEnd == 0) || (Rb.OneWay > 0 && K.ToEnd == 1)) ++AgainstFlow;
		}
		C.Expect(AgainstFlow == 0, S.Name + TEXT(": no connector runs against the flow of the one-way street"), FString::Printf(TEXT("%d"), AgainstFlow));
		int32 FromStreet = 0, ToStreet = 0;
		for (int32 c = J.FirstConnector; c < J.FirstConnector + J.NumConnectors; ++c)
		{
			const FHtsGraphConnector& K = G.Connectors[c];
			if (G.Roads[K.FromRoad].Cls == 3) ++FromStreet;
			if (G.Roads[K.ToRoad].Cls == 3) ++ToStreet;
		}
		C.Expect(FromStreet == 3 && ToStreet == 3, S.Name + TEXT(": three movements start on the street (the piece that flows in) and three end on it (the piece that flows out)"), FString::Printf(TEXT("%d / %d"), FromStreet, ToStreet));
	};
	return Sc;
}

HTS_SCENARIO(roadgraph_oneway_lanes)
{
	// the same crossing with a one-way street of two lanes that flows north (against its stored points): the lanes tag of OpenStreetMap counts the lanes of the direction of travel. Lane 0, next to the left edge, lies left of the
	// centre line, lane 1 right of it. W, E and S arrive (S on two lanes), W, E and N leave (N on two lanes): S to N takes both lanes, every other movement one connector: 1 + 1 + 2 from S, 1 + 1 from W and from E
	FScenario Sc(TEXT("roadgraph_oneway_lanes"));
	AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 2, 2, 6.6, Line(FVector2d(0, -200), FVector2d(0, 200)));
	Road(Sc, 2).OneWayDir = -1; Road(Sc, 2).Lanes = TEXT("2");
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		int32 Pieces = 0;
		for (const FHtsGraphRoad& Rd : G.Roads)
		{
			if (Rd.Cls != 2) continue;
			++Pieces;
			C.Expect(Rd.OneWay == -1 && Rd.LanesFwd == 0 && Rd.LanesBwd == 2, S.Name + TEXT(": a piece of the street is one-way against its points with two lanes"), FString::Printf(TEXT("one-way %d, lanes %d / %d"), Rd.OneWay, Rd.LanesFwd, Rd.LanesBwd));
		}
		C.Expect(Pieces == 2, S.Name + TEXT(": two pieces of the street"), FString::Printf(TEXT("%d"), Pieces));
		const int32 Ji = JunctionIndexAt(G, FVector2d(0, 0), 16.0, 4);
		C.Expect(Ji >= 0, S.Name + TEXT(": a junction of four arms at the crossing"));
		if (Ji < 0) return;
		const FHtsGraphJunction& J = G.Junctions[Ji];
		C.Expect(J.NumConnectors == 8, S.Name + TEXT(": eight connectors"), FString::Printf(TEXT("%d"), J.NumConnectors));
		// the two lanes of the street are used where it is entered from the south and left to the north: two connectors on the two lanes, side by side
		int32 StreetToStreet = 0;
		TSet<int32> FromLanes, ToLanes;
		for (int32 c = J.FirstConnector; c < J.FirstConnector + J.NumConnectors; ++c)
		{
			const FHtsGraphConnector& K = G.Connectors[c];
			if (G.Roads[K.FromRoad].Cls == 2 && G.Roads[K.ToRoad].Cls == 2) { ++StreetToStreet; FromLanes.Add(K.FromLane); ToLanes.Add(K.ToLane); }
		}
		C.Expect(StreetToStreet == 2 && FromLanes.Num() == 2 && ToLanes.Num() == 2, S.Name + TEXT(": straight on across the junction, the street keeps both its lanes"), FString::Printf(TEXT("%d connectors on %d / %d lanes"), StreetToStreet, FromLanes.Num(), ToLanes.Num()));
	};
	return Sc;
}

// ============================================================================================================================ one-way pieces through the welding of a road
HTS_SCENARIO(roadgraph_oneway_weld)
{
	// five roads, each made of two pieces that meet end to end: the pieces are welded into one road only where the one-way direction (seen along the joint) and the speed limit agree
	//   A: both one-way east                           -> one road
	//   B: one east, the other west                    -> two roads
	//   C: one two-way, the other one-way              -> two roads
	//   D: both one-way east, limits 40 and 60 km/h     -> one road: the weld refuses it (the speed limits differ), the merge of through nodes joins it and takes the limit of the longer piece (60)
	//   E: one east, the other stored the other way round and flowing east against its points -> one road (the welding turns it round)
	FScenario Sc(TEXT("roadgraph_oneway_weld"));
	const double Y[5] = { -240, -120, 0, 120, 240 };
	for (int32 k = 0; k < 5; ++k)
	{
		const int32 Uid1 = 11 + 2 * k, Uid2 = 12 + 2 * k;
		AddRoad(Sc, Uid1, 3, 5.6, Line(FVector2d(-100, Y[k]), FVector2d(0, Y[k])));
		if (k == 4) AddRoad(Sc, Uid2, 3, 5.6, Line(FVector2d(100, Y[k]), FVector2d(0, Y[k])));
		else if (k == 1 || k == 2) AddRoad(Sc, Uid2, 3, 5.6, Line(FVector2d(0, Y[k]), FVector2d(100 * FMath::Cos(FMath::DegreesToRadians(25.0)), Y[k] + 100 * FMath::Sin(FMath::DegreesToRadians(25.0)))));      // B and C leave the joint at a bend of 25 degrees: the pad of a straight two-arm joint is a case of its own (see the register)
		else AddRoad(Sc, Uid2, 3, 5.6, Line(FVector2d(0, Y[k]), FVector2d(100, Y[k])));
		Road(Sc, Uid1).WayId = 8000 + Uid1; Road(Sc, Uid2).WayId = 8000 + Uid2;
		Road(Sc, Uid1).RealMetres = 100.0; Road(Sc, Uid2).RealMetres = 100.0;
		Road(Sc, Uid2).WayOff = 100.0;
		Road(Sc, Uid1).OneWayDir = 1; Road(Sc, Uid2).OneWayDir = 1;
	}
	Road(Sc, 13).OneWayDir = 1; Road(Sc, 14).OneWayDir = -1;         // B: against each other
	Road(Sc, 15).OneWayDir = 0; Road(Sc, 16).OneWayDir = 1;          // C
	Road(Sc, 17).MaxKmh = 40; Road(Sc, 18).MaxKmh = 60; Road(Sc, 18).RealMetres = 150.0;         // D: the second piece is the longer one
	Road(Sc, 20).OneWayDir = -1;                                     // E: stored from east to west, flows east
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		const double Y[5] = { -240, -120, 0, 120, 240 };
		C.Expect(G.Roads.Num() == 7, S.Name + TEXT(": seven roads (A, D and E are one road each, B and C stay in two pieces)"), FString::Printf(TEXT("%d"), G.Roads.Num()));
		auto RoadAtY = [&](double Y0, TArray<const FHtsGraphRoad*>& Out)
		{
			Out.Reset();
			for (const FHtsGraphRoad& Rd : G.Roads) { const int32 M = Rd.Stations() / 2; if (FMath::Abs(Rd.Y[M] - Y0) < 30.0) Out.Add(&Rd); }
		};
		const int32 Want[5] = { 1, 2, 2, 1, 1 };
		const TCHAR* Name[5] = { TEXT("A"), TEXT("B"), TEXT("C"), TEXT("D"), TEXT("E") };
		for (int32 k = 0; k < 5; ++k)
		{
			TArray<const FHtsGraphRoad*> L;
			RoadAtY(Y[k], L);
			C.Expect(L.Num() == Want[k], FString::Printf(TEXT("%s: %s has %d road(s)"), *S.Name, Name[k], Want[k]), FString::Printf(TEXT("%d"), L.Num()));
		}
		// the welded roads: one-way, flowing east (a road that points east has OneWay 1, one that points west -1); the way id is the first piece's
		for (int32 k : { 0, 4 })
		{
			TArray<const FHtsGraphRoad*> L;
			RoadAtY(Y[k], L);
			if (L.Num() != 1) continue;
			const FHtsGraphRoad& Rd = *L[0];
			const bool bPointsEast = FMath::Cos(Rd.Hdg[Rd.Stations() / 2]) > 0.0;
			C.Expect(Rd.OneWay != 0 && ((Rd.OneWay > 0) == bPointsEast), FString::Printf(TEXT("%s: the welded road %s is one-way and flows east"), *S.Name, Name[k]), FString::Printf(TEXT("one-way %d, heading %.2f"), Rd.OneWay, Rd.Hdg[Rd.Stations() / 2]));
			C.Expect(Rd.Length() > 150.0, FString::Printf(TEXT("%s: the welded road %s is the whole 200 m"), *S.Name, Name[k]), FString::Printf(TEXT("%.1f m"), Rd.Length()));
		}
		C.Expect(ByKey(G, TEXT("W8011@0")) != nullptr, S.Name + TEXT(": the welded road A keeps the way id of its first piece"));
		// the pieces that were not welded keep their own way ids and offsets
		C.Expect(ByKey(G, TEXT("W8013@0")) && ByKey(G, TEXT("W8014@100")), S.Name + TEXT(": the pieces of B keep their ways and offsets"));
		// D: one road with the way of its first piece and the speed limit of the longer one
		const FHtsGraphRoad* RdD = ByKey(G, TEXT("W8017@0"));
		C.Expect(RdD != nullptr && FMath::Abs(RdD->SpeedKmh - 60.0) < 0.01 && RdD->OneWay != 0, S.Name + TEXT(": D is one one-way road keyed by its first piece and takes the limit of the longer piece (60 km/h)"), RdD ? FString::Printf(TEXT("%.1f km/h"), RdD->SpeedKmh) : FString(TEXT("no road")));
		TArray<const FHtsGraphRoad*> Lc;
		RoadAtY(Y[2], Lc);
		int32 TwoWay = 0, OneWay = 0;
		for (const FHtsGraphRoad* Rd : Lc) { if (Rd->OneWay == 0) ++TwoWay; else ++OneWay; }
		C.Expect(TwoWay == 1 && OneWay == 1, S.Name + TEXT(": C keeps its two-way piece and its one-way piece"), FString::Printf(TEXT("%d two-way, %d one-way"), TwoWay, OneWay));
	};
	return Sc;
}

// ============================================================================================================================ way ids and offsets through the splitting of crossing roads
HTS_SCENARIO(roadgraph_way_split)
{
	// two roads cross at one level without a node and are cut there. Road 31 runs along its way, road 32 is stored the other way round (its points run against the way: the offset of its first point is the whole length and
	// falls along the points). The pieces carry their offsets: W5001@0 and W5001@190 (half of 380 m), W5002@150 (the half that holds the first points, offsets 300 down to 150) and W5002@0
	FScenario Sc(TEXT("roadgraph_way_split"));
	AddRoad(Sc, 31, 1, 6.6, Line(FVector2d(-200, 0), FVector2d(200, 0)));
	AddRoad(Sc, 32, 1, 6.6, Line(FVector2d(0, 150), FVector2d(0, -150)));
	Road(Sc, 31).WayId = 5001; Road(Sc, 31).RealMetres = 380.0;
	Road(Sc, 32).WayId = 5002; Road(Sc, 32).RealMetres = 300.0; Road(Sc, 32).WayOff = 300.0; Road(Sc, 32).WayDir = -1;
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		C.Expect(G.Roads.Num() == 4, S.Name + TEXT(": four roads"), FString::Printf(TEXT("%d"), G.Roads.Num()));
		for (const TCHAR* Key : { TEXT("W5001@0"), TEXT("W5001@190"), TEXT("W5002@0"), TEXT("W5002@150") })
			C.Expect(ByKey(G, Key) != nullptr, FString::Printf(TEXT("%s: a road with the key %s"), *S.Name, Key));
		// the pieces of the road that runs against its way: the one that holds the first points lies at the end of the way (offset 150), the other at its start
		if (const FHtsGraphRoad* Far = ByKey(G, TEXT("W5002@150")))
		{
			// its points start on the south side (y 150), the way's end: its station 0 lies south of the crossing
			C.Expect(Far->Y[0] > Far->Y.Last(), S.Name + TEXT(": the piece with the higher offsets holds the first points of the road"));
		}
		int32 Distinct = 0;
		TSet<FString> Keys;
		for (const FHtsGraphRoad& Rd : G.Roads) Keys.Add(Rd.Key);
		Distinct = Keys.Num();
		C.Expect(Distinct == 4, S.Name + TEXT(": the four keys differ"), FString::Printf(TEXT("%d"), Distinct));
	};
	return Sc;
}

// ============================================================================================================================ posted speed limits, access and limits through the pipeline
HTS_SCENARIO(roadgraph_speed_limits)
{
	// four isolated state highways: a posted limit of 80 km/h (class value 60), 300 (clamped to 200), 3 (raised to 5) and none (60). The access bits and the weight and height limits of road 44 come through the
	// operations of the pass; the file carries "access" only for that road
	FScenario Sc(TEXT("roadgraph_speed_limits"));
	const double Y[4] = { -200, -80, 40, 160 };
	for (int32 k = 0; k < 4; ++k) { AddRoad(Sc, 41 + k, 1, 6.6, Line(FVector2d(-250, Y[k]), FVector2d(250, Y[k]))); Road(Sc, 41 + k).WayId = 9000 + k; }
	Road(Sc, 41).MaxKmh = 80;
	Road(Sc, 42).MaxKmh = 300;
	Road(Sc, 43).MaxKmh = 3;
	Road(Sc, 44).Access = HtsRoadAccess::NoGoods | HtsRoadAccess::DestOnly; Road(Sc, 44).MaxWeightT = 7.5f; Road(Sc, 44).MaxHeightM = 3.2f;
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		C.Expect(G.Roads.Num() == 4, S.Name + TEXT(": four roads"), FString::Printf(TEXT("%d"), G.Roads.Num()));
		const double Want[4] = { 80.0, 200.0, 5.0, 60.0 };
		for (int32 k = 0; k < 4; ++k)
		{
			const FString Key = FString::Printf(TEXT("W%d@0"), 9000 + k);
			const FHtsGraphRoad* Rd = ByKey(G, *Key);
			C.Expect(Rd != nullptr, FString::Printf(TEXT("%s: the road keyed %s"), *S.Name, *Key));
			if (Rd) C.Expect(FMath::Abs(Rd->SpeedKmh - Want[k]) < 0.01, FString::Printf(TEXT("%s: the lane speed of %s is %.0f km/h"), *S.Name, *Key, Want[k]), FString::Printf(TEXT("%.1f"), Rd->SpeedKmh));
		}
		const FHtsGraphRoad* Rd4 = ByKey(G, TEXT("W9003@0"));
		C.Expect(Rd4 && Rd4->Access == (HtsRoadAccess::NoGoods | HtsRoadAccess::DestOnly), S.Name + TEXT(": road 44 carries the access bits 6"));
		bool bPrepared = false;
		for (const FHtsRoad& P : R.Prepared.Roads) { if (P.WayId == 9003 && FMath::Abs(P.MaxWeightT - 7.5f) < 1e-4f && FMath::Abs(P.MaxHeightM - 3.2f) < 1e-4f && P.Access == 6) bPrepared = true; }
		C.Expect(bPrepared, S.Name + TEXT(": the weight and height limits and the access bits are still on the road after the operations of the pass"));
		const FString Text = FileText(G);
		int32 Count = 0, At = 0;
		while ((At = Text.Find(TEXT("\"access\":"), ESearchCase::CaseSensitive, ESearchDir::FromStart, At)) != INDEX_NONE) { ++Count; At += 9; }
		C.Expect(Count == 1 && Text.Contains(TEXT("\"access\":6")), S.Name + TEXT(": the file has the key access once, for road 44, with the value 6"), FString::Printf(TEXT("%d"), Count));
	};
	return Sc;
}

// ============================================================================================================================ traffic signals, stop and give-way signs
HTS_SCENARIO(roadgraph_controls_junctions)
{
	// a highway (road 1, east-west) with a four-way crossing at x = -150 (road 2), a side road to the south at x = 100 (road 3) and one to the north at x = 220 (road 4):
	//   two signal nodes near the crossing (one plan, all arms signalised, two phases of opposite arms), a stop node on the side road at 12 m from its junction, a give-way node on the north side road,
	//   and a signal node in the open (listed: no junction within reach)
	FScenario Sc(TEXT("roadgraph_controls_junctions"));
	AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(-300, 0), FVector2d(300, 0)));
	AddRoad(Sc, 2, 1, 6.6, Line(FVector2d(-150, -200), FVector2d(-150, 200)));
	AddRoad(Sc, 3, 3, 5.6, Line(FVector2d(100, 0), FVector2d(100, 200)));
	AddRoad(Sc, 4, 3, 5.6, Line(FVector2d(220, 0), FVector2d(220, -200)));
	Sc.Tweak = [](FHtsGenerateOptions& O)
	{
		const FHtsRoad *R1 = NetRoad(*O.NetworkIn, 1), *R3 = NetRoad(*O.NetworkIn, 3), *R4 = NetRoad(*O.NetworkIn, 4);
		if (!R1 || !R3 || !R4) return;
		O.Graph.Controls.Add(Control(AlongRoad(*R1, 150.0, 3.0), EControlKind::Signals));
		O.Graph.Controls.Add(Control(AlongRoad(*R1, 150.0, -3.0), EControlKind::Signals));
		O.Graph.Controls.Add(Control(AlongRoad(*R3, 12.0, 0.0), EControlKind::Stop));
		O.Graph.Controls.Add(Control(AlongRoad(*R4, 12.0, 0.0), EControlKind::GiveWay));
		O.Graph.Controls.Add(Control(AlongRoad(*R1, 500.0, 150.0), EControlKind::Signals));
	};
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		C.Expect(R.GraphStats.ControlsIn == 5 && R.GraphStats.ControlsPlaced == 4 && R.GraphStats.ControlsListed == 1, S.Name + TEXT(": five controls, four placed, one listed"), FString::Printf(TEXT("%d in, %d placed, %d listed"), R.GraphStats.ControlsIn, R.GraphStats.ControlsPlaced, R.GraphStats.ControlsListed));
		C.Expect(G.ControlNotes.Num() == 5 && !G.ControlNotes[4].bPlaced && !G.ControlNotes[4].Why.IsEmpty(), S.Name + TEXT(": the signal node in the open is listed with a reason"));
		const int32 Jx = JunctionIndexAt(G, FVector2d(-150, 0), 16.0, 4);
		C.Expect(Jx >= 0, S.Name + TEXT(": the four-way crossing"));
		if (Jx >= 0)
		{
			const FHtsGraphJunction& J = G.Junctions[Jx];
			bool bArms = true;
			for (const FHtsGraphArm& A : J.Arms) bArms &= A.Control == EControl::Signal;
			C.Expect(J.Control == EControl::Signal && bArms, S.Name + TEXT(": the crossing and all its arms are signalised"));
			C.Expect(G.Signals.Num() == 1 && J.Signal == 0 && G.Signals.Num() == R.GraphStats.SignalsMade, S.Name + TEXT(": one signal plan (the two nodes are one junction)"), FString::Printf(TEXT("%d plans"), G.Signals.Num()));
			if (G.Signals.Num() == 1)
			{
				const FHtsGraphSignal& Sg = G.Signals[0];
				int32 Listed = 0;
				for (const FHtsGraphSignalPhase& P : Sg.Phases) Listed += P.Connectors.Num();
				C.Expect(Sg.Junction == Jx && Sg.Phases.Num() == 2 && Listed == J.NumConnectors, S.Name + TEXT(": two phases (opposite arms together) that list every connector of the crossing once"), FString::Printf(TEXT("%d phases, %d of %d connectors"), Sg.Phases.Num(), Listed, J.NumConnectors));
				C.Expect(FMath::Abs(Sg.Cycle - 60.0) < 1e-6 && Sg.Phases.Num() == 2 && FMath::Abs(Sg.Phases[1].Start - 30.0) < 1e-6, S.Name + TEXT(": a cycle of 60 s, the second phase starts at 30 s"), FString::Printf(TEXT("cycle %.1f"), Sg.Cycle));
			}
		}
		// the stop sign sits on the south side road, the give-way sign on the north one
		auto ArmOf = [&](int32 Cls, double X, EControl& OutControl, int32& OutRank) -> bool
		{
			for (const FHtsGraphJunction& J : G.Junctions)
			{
				if (FMath::Abs(J.X - X) > 20.0 || J.Arms.Num() < 3) continue;
				for (const FHtsGraphArm& A : J.Arms) { if (G.Roads[A.Road].Cls == Cls) { OutControl = A.Control; OutRank = A.Rank; return true; } }
			}
			return false;
		};
		EControl Ctl = EControl::None;
		int32 Rank = -1;
		C.Expect(ArmOf(3, 100.0, Ctl, Rank) && Ctl == EControl::Stop && Rank >= 1, S.Name + TEXT(": the arm of the south side road has the stop control and ranks below the highway"), FString::Printf(TEXT("%s, rank %d"), UTF8_TO_TCHAR(HtsGraph::Name(Ctl)), Rank));
		C.Expect(ArmOf(3, 220.0, Ctl, Rank) && Ctl == EControl::GiveWay && Rank >= 1, S.Name + TEXT(": the arm of the north side road gives way"), FString::Printf(TEXT("%s, rank %d"), UTF8_TO_TCHAR(HtsGraph::Name(Ctl)), Rank));
	};
	return Sc;
}

HTS_SCENARIO(roadgraph_stop_by_way)
{
	// a T junction whose stop node lies on the junction centre, so every arm is about equally near: the way id of the node decides which arm gets the stop. The node names the highway's way, so a highway arm stops
	// and ranks below the side road, which keeps its give-way rule
	FScenario Sc(TEXT("roadgraph_stop_by_way"));
	AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(-300, 0), FVector2d(300, 0)));
	AddRoad(Sc, 2, 3, 5.6, Line(FVector2d(0, 0), FVector2d(0, 200)));
	Road(Sc, 1).WayId = 6001; Road(Sc, 2).WayId = 6002;
	Sc.Tweak = [](FHtsGenerateOptions& O)
	{
		const FHtsRoad* R1 = NetRoad(*O.NetworkIn, 1);
		if (!R1) return;
		O.Graph.Controls.Add(Control(AlongRoad(*R1, 300.0, 0.0), EControlKind::Stop, { 6001 }));
	};
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		const int32 Ji = JunctionIndexAt(G, FVector2d(0, 0), 16.0, 3);
		C.Expect(Ji >= 0, S.Name + TEXT(": a junction of three arms at the origin"));
		if (Ji < 0) return;
		const FHtsGraphJunction& J = G.Junctions[Ji];
		int32 Stops = 0, StopsOnHighway = 0, MaxRankOfOthers = 0, StopRank = -1, SideGivesWay = 0;
		for (const FHtsGraphArm& A : J.Arms)
		{
			if (A.Control == EControl::Stop) { ++Stops; StopRank = A.Rank; if (G.Roads[A.Road].Cls == 1) ++StopsOnHighway; }
			else MaxRankOfOthers = FMath::Max(MaxRankOfOthers, A.Rank);
			if (G.Roads[A.Road].Cls == 3 && A.Control == EControl::GiveWay) ++SideGivesWay;
		}
		C.Expect(Stops == 1 && StopsOnHighway == 1, S.Name + TEXT(": exactly one arm stops, and it is on the highway (the way id of the node)"), FString::Printf(TEXT("%d stops, %d on the highway"), Stops, StopsOnHighway));
		C.Expect(StopRank > MaxRankOfOthers, S.Name + TEXT(": the arm that stops ranks below every other arm"), FString::Printf(TEXT("rank %d, the others up to %d"), StopRank, MaxRankOfOthers));
		C.Expect(SideGivesWay == 1, S.Name + TEXT(": the side road keeps its give-way rule"));
		C.Expect(R.GraphStats.ControlsPlaced == 1 && R.GraphStats.ControlsListed == 0, S.Name + TEXT(": the node is placed"));
	};
	return Sc;
}

// ============================================================================================================================ crossings, calming, toll, gate, level crossing as places
HTS_SCENARIO(roadgraph_controls_places)
{
	// one highway with: a crossing (two nodes 4 m apart, one place), traffic calming, a toll booth, a gate, a level crossing (not written unless asked for), a speed camera (no place) and a node 40 m from the road
	FScenario Sc(TEXT("roadgraph_controls_places"));
	AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(-300, 0), FVector2d(300, 0)));
	Sc.Tweak = [](FHtsGenerateOptions& O)
	{
		const FHtsRoad* R1 = NetRoad(*O.NetworkIn, 1);
		if (!R1) return;
		O.Graph.Controls.Add(Control(AlongRoad(*R1, 150.0, 2.0), EControlKind::Crossing));
		O.Graph.Controls.Add(Control(AlongRoad(*R1, 152.0, -2.0), EControlKind::Crossing));
		O.Graph.Controls.Add(Control(AlongRoad(*R1, 250.0, 0.0), EControlKind::Calming));
		O.Graph.Controls.Add(Control(AlongRoad(*R1, 350.0, 1.0), EControlKind::Toll));
		O.Graph.Controls.Add(Control(AlongRoad(*R1, 420.0, 0.0), EControlKind::Gate));
		O.Graph.Controls.Add(Control(AlongRoad(*R1, 500.0, 0.0), EControlKind::LevelCrossing));
		O.Graph.Controls.Add(Control(AlongRoad(*R1, 300.0, 0.0), EControlKind::Camera));
		O.Graph.Controls.Add(Control(AlongRoad(*R1, 200.0, 40.0), EControlKind::Toll));
	};
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		C.Expect(R.GraphStats.ControlsIn == 8 && R.GraphStats.ControlsPlaced == 5 && R.GraphStats.ControlsListed == 3, S.Name + TEXT(": eight controls, five placed (the second crossing node joins the first), three listed (level crossing, camera, the node in the open)"), FString::Printf(TEXT("%d in, %d placed, %d listed"), R.GraphStats.ControlsIn, R.GraphStats.ControlsPlaced, R.GraphStats.ControlsListed));
		C.Expect(CountPlaces(G, EPlaceKind::Crossing) == 1 && CountPlaces(G, EPlaceKind::SpeedBump) == 1 && CountPlaces(G, EPlaceKind::Toll) == 1 && CountPlaces(G, EPlaceKind::Gate) == 1, S.Name + TEXT(": one place each of crossing, speed bump, toll and gate"),
			FString::Printf(TEXT("%d / %d / %d / %d"), CountPlaces(G, EPlaceKind::Crossing), CountPlaces(G, EPlaceKind::SpeedBump), CountPlaces(G, EPlaceKind::Toll), CountPlaces(G, EPlaceKind::Gate)));
		C.Expect(CountPlaces(G, EPlaceKind::LevelCrossing) == 0, S.Name + TEXT(": no level crossing place unless the option asks for it"));
		const EPlaceKind Kinds[4] = { EPlaceKind::Crossing, EPlaceKind::SpeedBump, EPlaceKind::Toll, EPlaceKind::Gate };
		const double At[4] = { 150.0, 250.0, 350.0, 420.0 };
		const FHtsRoad* R1 = NetRoad(R.Prepared, 1);
		for (int32 k = 0; k < 4; ++k)
		{
			const FHtsGraphPlace* Found = nullptr;
			for (const FHtsGraphPlace& P : G.Places) { if (P.Kind == Kinds[k]) Found = &P; }
			if (!Found) { C.Expect(false, FString::Printf(TEXT("%s: the %s place exists"), *S.Name, UTF8_TO_TCHAR(HtsGraph::Name(Kinds[k])))); continue; }
			// the original frame: the highway runs along y = 0 from x = -300, so a node at arc length d lies at x = d - 300
			C.Expect(FMath::Abs(Found->X - (At[k] - 300.0)) < 4.0 && FMath::Abs(Found->Y) < 1.0 && Found->Side == 'B' && Found->Len > 1.0, FString::Printf(TEXT("%s: the %s place lies at the node, on both sides of the road"), *S.Name, UTF8_TO_TCHAR(HtsGraph::Name(Kinds[k]))), FString::Printf(TEXT("(%.1f, %.1f)"), Found->X, Found->Y));
		}
		(void)R1;
		bool bWhy = true;
		for (int32 i : { 5, 6, 7 }) bWhy &= G.ControlNotes.IsValidIndex(i) && !G.ControlNotes[i].bPlaced && !G.ControlNotes[i].Why.IsEmpty();
		C.Expect(bWhy, S.Name + TEXT(": the three listed controls carry their reason"));
	};
	return Sc;
}

HTS_SCENARIO(roadgraph_controls_levelcrossing)
{
	// the same with the option on: a level crossing is a place of kind levelcrossing, and the file names the kind
	FScenario Sc(TEXT("roadgraph_controls_levelcrossing"));
	AddRoad(Sc, 1, 1, 6.6, Line(FVector2d(-300, 0), FVector2d(300, 0)));
	Sc.Tweak = [](FHtsGenerateOptions& O)
	{
		const FHtsRoad* R1 = NetRoad(*O.NetworkIn, 1);
		if (!R1) return;
		O.Graph.bLevelCrossingPlaces = true;
		O.Graph.Controls.Add(Control(AlongRoad(*R1, 300.0, 0.0), EControlKind::LevelCrossing));
	};
	Sc.Expect = [](FChecks& C, const FScenario& S, const FHtsGenerateResult& R)
	{
		if (!HaveGraph(C, S, R)) return;
		const FHtsRoadGraph& G = *R.Graph;
		C.Expect(CountPlaces(G, EPlaceKind::LevelCrossing) == 1 && R.GraphStats.ControlsPlaced == 1, S.Name + TEXT(": one level crossing place"), FString::Printf(TEXT("%d places, %d placed"), CountPlaces(G, EPlaceKind::LevelCrossing), R.GraphStats.ControlsPlaced));
		C.Expect(FileText(G).Contains(TEXT("\"kind\":\"levelcrossing\"")), S.Name + TEXT(": the file names the place kind levelcrossing"));
	};
	return Sc;
}
