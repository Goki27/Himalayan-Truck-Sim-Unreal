#include "HtsRawNetwork.h"

#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"

namespace
{
	struct FSeg
	{
		int32 Cls = 0;
		bool bDual = false, bTunnel = false, bBridge = false, bRoundabout = false;
		FString Ref, Name, Surface, Lanes;
		int64 A = 0, B = 0;
		TArray<FVector2d> LatLon;

		bool SameKind(const FSeg& O) const { return Cls == O.Cls && bDual == O.bDual && bTunnel == O.bTunnel && bBridge == O.bBridge && Surface == O.Surface; }
	};

	double PolylineRealMetres(const TArray<FVector2d>& LatLon, const FHtsGeoRef& Geo)
	{
		double L = 0.0;
		for (int32 i = 0; i + 1 < LatLon.Num(); ++i)
		{
			const double Dx = (LatLon[i + 1].Y - LatLon[i].Y) * Geo.MetresPerDegLon;
			const double Dy = (LatLon[i + 1].X - LatLon[i].X) * Geo.MetresPerDegLat;
			L += FMath::Sqrt(Dx * Dx + Dy * Dy);
		}
		return L;
	}
}

FString FHtsRawNetworkStats::ToJson(const FHtsGeoRef& Geo) const
{
	auto Arr = [](const int32* V) { return FString::Printf(TEXT("{\"0\": %d, \"1\": %d, \"2\": %d, \"3\": %d, \"4\": %d, \"5\": %d}"), V[0], V[1], V[2], V[3], V[4], V[5]); };
	auto ArrL = [](const int64* V) { return FString::Printf(TEXT("{\"0\": %lld, \"1\": %lld, \"2\": %lld, \"3\": %lld, \"4\": %lld, \"5\": %lld}"), V[0], V[1], V[2], V[3], V[4], V[5]); };
	auto ArrD = [](const double* V, double Div) { return FString::Printf(TEXT("{\"0\": %.3f, \"1\": %.3f, \"2\": %.3f, \"3\": %.3f, \"4\": %.3f, \"5\": %.3f}"), V[0] / Div, V[1] / Div, V[2] / Div, V[3] / Div, V[4] / Div, V[5] / Div); };
	FString S = TEXT("{\n");
	S += FString::Printf(TEXT(" \"highway_ways_in_file\": %d,\n \"ways_kept\": %d,\n \"ways_by_class\": %s,\n \"segments\": %d,\n \"roads\": %d,\n \"roads_by_class\": %s,\n"),
		HighwayWaysInFile, WaysKept, *Arr(WaysByClass), Segments, Roads, *Arr(RoadsByClass));
	S += FString::Printf(TEXT(" \"real_km_by_class\": %s,\n \"game_km_by_class\": %s,\n \"points_by_class\": %s,\n \"junction_nodes\": %d,\n \"dual_roads\": %d,\n \"bridge_roads\": %d,\n \"tunnel_roads\": %d,\n \"build_seconds\": %.2f\n}\n"),
		*ArrD(RealKmByClass, 1000.0), *ArrD(RealKmByClass, 1000.0 * Geo.HScale), *ArrL(PointsByClass), JunctionNodes, DualRoads, BridgeRoads, TunnelRoads, BuildSeconds);
	return S;
}

bool FHtsRawNetwork::BuildRaw(const FHtsOsmData& Osm, const FHtsGeoRef& Geo, const FHtsRawNetworkOptions& Options)
{
	const double T0 = FPlatformTime::Seconds();
	Roads.Reset();
	Stats = FHtsRawNetworkStats();
	Stats.HighwayWaysInFile = Osm.HighwayWays.Num();

	// ---- ways: class, region test, dual carriageway rule
	TArray<const FHtsOsmWay*> Kept;
	TArray<int32> KeptCls;
	TArray<uint8> KeptDual;
	for (const FHtsOsmWay& W : Osm.HighwayWays)
	{
		const int32 Cls = FHtsRoadClasses::FromHighway(W.Highway);
		if (Cls < 0 || !Options.Classes.Contains(Cls)) continue;
		if (Options.bLimitToLandscape)
		{
			bool bInside = false;
			for (const FVector2d& P : W.LatLon)
			{
				const FVector2d G = Geo.LatLonToGame(P.X, P.Y);
				if (FMath::Abs(G.X) <= Options.BoundsHalfM && FMath::Abs(G.Y) <= Options.BoundsHalfM) { bInside = true; break; }
			}
			if (!bInside) continue;
		}
		bool bDual = false;
		const bool bOneway = W.Oneway == TEXT("yes") || W.Oneway == TEXT("1") || W.Oneway == TEXT("true");
		if (Cls <= 2 && bOneway && !W.Highway.EndsWith(TEXT("_link")) && W.Junction != TEXT("roundabout"))
		{
			// the carriageway running against the course of the main direction is dropped: the other one stands for both (twice as wide)
			const double Rx = (W.LatLon.Last().Y - W.LatLon[0].Y) * Geo.MetresPerDegLon;
			const double Ry = (W.LatLon.Last().X - W.LatLon[0].X) * Geo.MetresPerDegLat;
			if (Rx + 0.3 * Ry < 0.0) continue;
			bDual = true;
		}
		Kept.Add(&W);
		KeptCls.Add(Cls);
		KeptDual.Add(bDual ? 1 : 0);
		Stats.WaysByClass[Cls]++;
	}
	Stats.WaysKept = Kept.Num();

	// ---- split at junction nodes (a node used 3+ times; the ends of a way count twice)
	TMap<int64, int32> Deg;
	for (const FHtsOsmWay* W : Kept)
	{
		for (int64 Id : W->NodeIds) Deg.FindOrAdd(Id)++;
		Deg.FindOrAdd(W->NodeIds[0])++;
		Deg.FindOrAdd(W->NodeIds.Last())++;
	}
	TArray<FSeg> Segs;
	for (int32 wi = 0; wi < Kept.Num(); ++wi)
	{
		const FHtsOsmWay& W = *Kept[wi];
		int32 Start = 0;
		for (int32 i = 1; i < W.NodeIds.Num(); ++i)
		{
			if (Deg[W.NodeIds[i]] >= 3 || i == W.NodeIds.Num() - 1)
			{
				FSeg S;
				S.Cls = KeptCls[wi]; S.bDual = KeptDual[wi] != 0; S.bTunnel = W.bTunnel; S.bBridge = W.bBridge; S.bRoundabout = W.Junction == TEXT("roundabout");
				S.Ref = W.Ref; S.Name = W.Name; S.Surface = W.Surface; S.Lanes = W.Lanes;
				S.A = W.NodeIds[Start]; S.B = W.NodeIds[i];
				S.LatLon.Append(W.LatLon.GetData() + Start, i - Start + 1);
				Segs.Add(MoveTemp(S));
				Start = i;
			}
		}
	}
	Stats.Segments = Segs.Num();

	// ---- merge chains: segments that meet at a node used by exactly two segments, of the same kind (class, dual, tunnel, bridge, surface)
	TMap<int64, TArray<int32, TInlineAllocator<4>>> Ends;
	for (int32 i = 0; i < Segs.Num(); ++i)
	{
		Ends.FindOrAdd(Segs[i].A).Add(i);
		Ends.FindOrAdd(Segs[i].B).Add(i);
	}
	TBitArray<> Used(false, Segs.Num());
	for (int32 i = 0; i < Segs.Num(); ++i)
	{
		if (Used[i]) continue;
		Used[i] = true;
		const FSeg& S = Segs[i];
		TArray<FVector2d> Pts = S.LatLon;
		TArray<FVector2d> Front;                     // points added at the A end, in the order they are found (walking away from A)
		int64 A = S.A, B = S.B;
		for (int32 Direction = 0; Direction < 2; ++Direction)
		{
			while (true)
			{
				const int64 Tip = Direction == 0 ? B : A;
				const TArray<int32, TInlineAllocator<4>>* EndList = Ends.Find(Tip);
				if (!EndList || EndList->Num() != 2 || A == B) break;
				int32 NextCount = 0, J = -1;
				for (int32 Cand : *EndList) { if (!Used[Cand]) { ++NextCount; J = Cand; } }
				if (NextCount != 1 || !Segs[J].SameKind(S)) break;
				Used[J] = true;
				const FSeg& SJ = Segs[J];
				const bool bForward = SJ.A == Tip;                           // the neighbour starts at the tip: take its points as they are, else reversed
				const int64 Other = bForward ? SJ.B : SJ.A;
				if (Direction == 0)
				{
					if (bForward) { for (int32 k = 1; k < SJ.LatLon.Num(); ++k) Pts.Add(SJ.LatLon[k]); }
					else { for (int32 k = SJ.LatLon.Num() - 2; k >= 0; --k) Pts.Add(SJ.LatLon[k]); }
					B = Other;
				}
				else
				{
					if (bForward) { for (int32 k = 1; k < SJ.LatLon.Num(); ++k) Front.Add(SJ.LatLon[k]); }
					else { for (int32 k = SJ.LatLon.Num() - 2; k >= 0; --k) Front.Add(SJ.LatLon[k]); }
					A = Other;
				}
			}
		}
		FHtsRawRoad R;
		R.Cls = S.Cls; R.bDual = S.bDual; R.bTunnel = S.bTunnel; R.bBridge = S.bBridge; R.bRoundabout = S.bRoundabout;
		R.Ref = S.Ref; R.Name = S.Name; R.Surface = S.Surface; R.Lanes = S.Lanes;
		R.NodeA = A; R.NodeB = B;
		R.LatLon.Reserve(Front.Num() + Pts.Num());
		for (int32 k = Front.Num() - 1; k >= 0; --k) R.LatLon.Add(Front[k]);
		R.LatLon.Append(Pts);
		Roads.Add(MoveTemp(R));
	}

	// ---- statistics
	Stats.Roads = Roads.Num();
	for (const FHtsRawRoad& R : Roads)
	{
		Stats.RoadsByClass[R.Cls]++;
		Stats.RealKmByClass[R.Cls] += PolylineRealMetres(R.LatLon, Geo);
		Stats.PointsByClass[R.Cls] += R.LatLon.Num();
		Stats.DualRoads += R.bDual ? 1 : 0;
		Stats.BridgeRoads += R.bBridge ? 1 : 0;
		Stats.TunnelRoads += R.bTunnel ? 1 : 0;
	}
	for (const TPair<int64, int32>& P : Deg) Stats.JunctionNodes += P.Value >= 3 ? 1 : 0;
	Stats.BuildSeconds = FPlatformTime::Seconds() - T0;
	UE_LOG(LogHtsWorldGen, Log, TEXT("network: %d ways kept, %d segments, %d roads between junctions, %d junction nodes (%.1f s)"), Stats.WaysKept, Stats.Segments, Stats.Roads, Stats.JunctionNodes, Stats.BuildSeconds);
	return true;
}
