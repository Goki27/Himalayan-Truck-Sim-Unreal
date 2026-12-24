#include "HtsCorridorRoads.h"
#include "HtsBridgeGlue.h"

#include "HtsHeightField.h"
#include "HtsWorldGenCore.h"
#include "HtsRoadClasses.h"
#include "HtsStrip.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	double RdsLen2(const FVector3d& A, const FVector3d& B) { return FVector2d(B.X - A.X, B.Y - A.Y).Size(); }

	/** Where each OSM vertex of a corridor road lies on its processed centreline (the build's fitted plan); empty when the centreline is not the build's. */
	bool RdsVertexAt(const HtsCorridor::FCorridor& C, const HtsCorridor::FRoad& R, TArray<int32>& OutAt)
	{
		TArray<FVector2d> Dense;
		HtsCorridor::PlanOf(R, C.Spec.StepM, Dense, &OutAt);
		return R.Centre.Num() >= 2 && Dense.Num() == R.Centre.Num() && OutAt.Num() == R.NodeIds.Num();
	}


	/** The shoulder beyond the carriageway edge, by class. IRC:52-2019 Table 6.2 (mountainous and steep terrain, NH / SH): 1.5 m on the hill side and 1.5 m on the valley side, "exclusive of parapets on valley
	 *  side and side drains on hill side" (IRC:SP:73-2018 Table 2.3 adds 1.0 m earthen on the valley side); the roadway is carriageway + shoulders, exclusive of the 0.6 m parapet and the 0.6 m drain (cl. 2.14,
	 *  Table 6.2 Note 5). The MDR / ODR / VR cells of Table 6.2 did not survive the text extraction: 1.0 m (SP:73 Table 2.3's earthen width as the proxy) and 0.75 m are design values, tracks 0.5 m a design value.
	 *  Risk: the real NH109 shoulders look narrower than 1.5 m in the photos (an existing road, not a new design): to measure. */
	double RdsShoulderM(double WidthM, const FString& Highway)
	{
		(void)WidthM;
		if (Highway.StartsWith(TEXT("track")) || Highway == TEXT("service") || Highway == TEXT("living_street")) return 0.5;
		if (Highway.StartsWith(TEXT("trunk")) || Highway.StartsWith(TEXT("primary")) || Highway.StartsWith(TEXT("secondary"))) return 1.5;
		if (Highway.StartsWith(TEXT("tertiary")) || Highway == TEXT("unclassified")) return 1.0;
		return 0.75;
	}

	/**
	 * Seats every road and junction surface on the carved ground: each landscape cell that holds a point of a surface gets its four vertices at most that point's height - SinkM (the carve's).
	 * The carve sets the vertices whose own position is in a road's band; on a 4 m grid a 3 m road can have none, and the bilinear ground at its edge then mixes in the vertex beyond
	 * it, which a neighbouring road's fill or a hillside holds up (corridor A: 4.75 m over an edge). Lowers only, never raises; bridges and tunnels are left to the carve's spans.
	 */
	constexpr double SeatDeckEndsM = 2.5;      // G14j: a deck's abutment zone that is seated like a road: the carve's OpeningInsetM 1.5 m plus one metre
	void RdsSeat(const FHtsGeoRef& Geo, const FHtsRoadNetwork& Net, const FHtsMeshedStrips& Strips, const TArray<FHtsPadHull>& Hulls, double SinkM, TArray<float>& Z, int64& OutLowered, double& OutMaxM)
	{
		const int32 N = Geo.LandscapeVerts;
		const double Corner = Geo.LandscapeCornerM(), Q = Geo.LandscapeQuadM;
		TArray<float> Cap; Cap.Init(TNumericLimits<float>::Max(), Z.Num());
		auto Hold = [&](double X, double Y, double SurfaceZ)
		{
			const int32 I = FMath::FloorToInt32((X - Corner) / Q), J = FMath::FloorToInt32((Y - Corner) / Q);
			const float C = float(SurfaceZ - SinkM - Geo.LandscapeZScale / 12800.0);      // one 16-bit height step more: ToU16 and the landscape round, and a seat of 5 cm came out as 2.7 cm on the square (one trace of 12,074 touched the landscape)
			for (int32 dj = 0; dj <= 1; ++dj) for (int32 di = 0; di <= 1; ++di)
			{
				const int32 Ii = I + di, Jj = J + dj;
				if (Ii < 0 || Jj < 0 || Ii >= N || Jj >= N) continue;
				float& V = Cap[int64(Jj) * N + Ii];
				V = FMath::Min(V, C);
			}
		};
		const double Step = 0.5 * Q;                 // samples closer than half a cell: every cell the surface crosses holds one
		for (int32 i = 0; i < Strips.Strips.Num(); ++i)
		{
			const FHtsStrip& St = Strips.Strips[i];
			if (St.Stations() < 2 || !Net.Roads.IsValidIndex(i) || Net.Roads[i].bTunnel) continue;
			const bool bDeck = Net.Roads[i].bBridge;      // G14j: a deck is seated only inside its abutment zones (its first and last SeatDeckEndsM: the carve's span opening starts 1.5 m in; look20's probes found the landscape 15-55 cm above the deck there)
			double Sacc = 0.0, Stot = 0.0; if (bDeck) for (int32 s = 0; s + 1 < St.Stations(); ++s) Stot += RdsLen2(St.Vert(s, 0), St.Vert(s + 1, 0));
			const int32 Nc = St.Columns();
			for (int32 s = 0; s + 1 < St.Stations(); ++s)
			{
				const FVector3d A0 = St.Vert(s, 0), A1 = St.Vert(s, Nc - 1), B0 = St.Vert(s + 1, 0), B1 = St.Vert(s + 1, Nc - 1);
				if (bDeck) { const double S0 = Sacc; Sacc += RdsLen2(A0, B0); if (S0 > SeatDeckEndsM && Stot - Sacc > SeatDeckEndsM) continue; }      // outside both abutment zones: the opening
				const int32 Na = FMath::Max(1, FMath::CeilToInt32(FMath::Max(RdsLen2(A0, B0), RdsLen2(A1, B1)) / Step));
				const int32 Nl = FMath::Max(1, FMath::CeilToInt32(FMath::Max(RdsLen2(A0, A1), RdsLen2(B0, B1)) / Step));
				for (int32 a = 0; a <= Na; ++a)
				{
					const double Ta = double(a) / Na;
					const FVector3d L = A0 + (B0 - A0) * Ta, R = A1 + (B1 - A1) * Ta;
					for (int32 l = 0; l <= Nl; ++l) { const FVector3d P = L + (R - L) * (double(l) / Nl); Hold(P.X, P.Y, P.Z); }      // (linear between the edges: under the crown)
				}
			}
		}
		for (const FHtsPadHull& H : Hulls)
		{
			if (H.bSpan || H.Pts.Num() < 3 || H.GridNx < 1 || H.GridNy < 1 || H.GridZ.Num() != H.GridNx * H.GridNy) continue;
			for (int32 gy = 0; gy < H.GridNy; ++gy) for (int32 gx = 0; gx < H.GridNx; ++gx)
			{
				const FVector2d P(H.GridX0 + gx * H.GridStep, H.GridY0 + gy * H.GridStep);
				bool bIn = false;                            // even-odd test against the ground plan
				for (int32 k = 0, m = H.Pts.Num() - 1; k < H.Pts.Num(); m = k++)
				{
					const FVector2d& U = H.Pts[k]; const FVector2d& W = H.Pts[m];
					if ((U.Y > P.Y) != (W.Y > P.Y) && P.X < (W.X - U.X) * (P.Y - U.Y) / (W.Y - U.Y) + U.X) bIn = !bIn;
				}
				if (bIn) Hold(P.X, P.Y, H.GridZ[gy * H.GridNx + gx]);
			}
		}
		OutLowered = 0; OutMaxM = 0.0;
		for (int64 v = 0; v < Z.Num(); ++v)
		{
			if (Z[v] <= Cap[v]) continue;
			OutMaxM = FMath::Max<double>(OutMaxM, Z[v] - Cap[v]);
			Z[v] = Cap[v];
			++OutLowered;
		}
	}
}

double HtsCorridorRoads::ShoulderM(double WidthM, const FString& Highway)
{
	return RdsShoulderM(WidthM, Highway);
}

bool HtsCorridorRoads::LoadKeepOutFile(const FString& File, TArray<FHtsFurnitureKeepOut>& Out, TArray<FVector2d>& OutXY, FString& OutMessages)
{
	Out.Reset(); OutXY.Reset(); OutMessages.Reset();
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *File)) { OutMessages = FString::Printf(TEXT("cannot read %s"), *File); return false; }
	TSharedPtr<FJsonValue> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid()) { OutMessages = FString::Printf(TEXT("%s is not JSON: %s"), *File, *Reader->GetErrorMessage()); return false; }
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (Root->Type == EJson::Array) Root->TryGetArray(List);
	else if (Root->Type == EJson::Object) Root->AsObject()->TryGetArrayField(TEXT("headwalls"), List);
	if (!List) { OutMessages = FString::Printf(TEXT("%s holds no list (a bare list, or an object with \"headwalls\")"), *File); return false; }
	int32 Skipped = 0;
	for (const TSharedPtr<FJsonValue>& V : *List)
	{
		const TSharedPtr<FJsonObject>* Obj = nullptr;
		double Way = 0.0, S = 0.0, X = 0.0, Y = 0.0, Along = 3.6;
		if (!V.IsValid() || !V->TryGetObject(Obj) || !Obj || !(*Obj)->TryGetNumberField(TEXT("way"), Way) || !(*Obj)->TryGetNumberField(TEXT("s"), S)) { ++Skipped; continue; }
		(*Obj)->TryGetNumberField(TEXT("x"), X); (*Obj)->TryGetNumberField(TEXT("y"), Y); (*Obj)->TryGetNumberField(TEXT("along_m"), Along);
		FHtsFurnitureKeepOut K; K.Way = int64(Way); K.S = S; K.HalfM = FMath::Max(2.5, 0.5 * Along + 0.7); K.bFullWidth = false;   // one headwall on one side: the disc around its spot cuts, not the whole cross-section
		Out.Add(K); OutXY.Add(FVector2d(X, Y));
	}
	if (Skipped > 0) OutMessages = FString::Printf(TEXT("%d skipped (no numeric way or s)"), Skipped);
	return true;
}

int32 HtsCorridorRoads::DropKeepOutsOffRoad(const HtsCorridor::FCorridor& C, TArray<FHtsFurnitureKeepOut>& KeepOut, TArray<FVector2d>& XY, double TolM, FString& OutMessages)
{
	OutMessages.Reset();
	TMultiMap<int64, int32> RoadsOfWay;          // every corridor road of a way: 11 of the square's 624 ways are split into 2-6 roads (a way that leaves the square and comes back), each with its own chainage
	for (int32 r = 0; r < C.Roads.Num(); ++r) if (C.Roads[r].Source) RoadsOfWay.Add(C.Roads[r].Source->Id, r);
	int32 Dropped = 0;
	for (int32 k = KeepOut.Num() - 1; k >= 0; --k)
	{
		TArray<int32> Pieces; RoadsOfWay.MultiFind(KeepOut[k].Way, Pieces);
		// the entry's (x, y) is the headwall's own spot at the road EDGE (the first template run of 31 Oct refused 372 of 2,358 entries with a plain 5 m radius): project it onto the way's
		// centreline (the nearest segment of the nearest piece), then the CHAINAGE there must be within TolM of the entry's s (the frame check) and the lateral distance within 15 m (a spot
		// farther out is not at this road). A keep-out is matched by (way, chainage) downstream, so on a split way it may also cut the other piece at the same chainage: a known limit
		bool bOn = false;
		double NearS = 0.0, Lat = 1e300;
		if (Pieces.Num() && XY.IsValidIndex(k))
		{
			for (int32 Ri : Pieces)
			{
				const TArray<FVector3d>& P = C.Roads[Ri].Centre;
				double Acc = 0.0, PieceLat = 1e300, PieceS = 0.0;
				for (int32 i = 1; i < P.Num(); ++i)
				{
					const FVector2d A(P[i - 1].X, P[i - 1].Y), B(P[i].X, P[i].Y), D = B - A;
					const double Len2 = D.SizeSquared();
					const double F = Len2 > 1e-12 ? FMath::Clamp(FVector2d::DotProduct(XY[k] - A, D) / Len2, 0.0, 1.0) : 0.0;
					const double Dist = FVector2d::Distance(XY[k], A + D * F);
					if (Dist < PieceLat) { PieceLat = Dist; PieceS = Acc + F * FMath::Sqrt(Len2); }
					Acc += FMath::Sqrt(Len2);
				}
				if (PieceLat < Lat) { Lat = PieceLat; NearS = PieceS; }
				if (P.Num() >= 2 && PieceLat <= 15.0 && FMath::Abs(PieceS - KeepOut[k].S) <= TolM) { bOn = true; break; }
			}
		}
		if (bOn) continue;
		if (++Dropped <= 6) OutMessages += FString::Printf(TEXT("%sway %lld s %.1f at (%.1f, %.1f): %s"), Dropped > 1 ? TEXT("; ") : TEXT(""), KeepOut[k].Way, KeepOut[k].S, XY.IsValidIndex(k) ? XY[k].X : 0.0, XY.IsValidIndex(k) ? XY[k].Y : 0.0,
			Pieces.IsEmpty() ? TEXT("no such way") : (Lat > 15.0 ? *FString::Printf(TEXT("%.1f m beside the road"), Lat) : *FString::Printf(TEXT("its spot is at s %.1f on that way"), NearS)));
		KeepOut.RemoveAt(k);
		if (XY.IsValidIndex(k)) XY.RemoveAt(k);
	}
	return Dropped;
}

HtsCorridorRoads::FFrame HtsCorridorRoads::MakeFrame(const HtsCorridor::FTerrain& T)
{
	FFrame F;
	F.Geo.HScale = 1.0;
	F.Geo.VScale = 1.0;
	F.Geo.LandscapeVerts = T.Verts;
	F.Geo.LandscapeQuadM = T.QuadM;
	F.Geo.LandscapeActorZM = T.ActorZM;
	F.Geo.LandscapeZScale = T.ZScale;
	const double Half = 0.5 * (T.Verts - 1) * T.QuadM;
	F.OffX = T.X0 + Half;
	F.OffY = -T.Y0 + Half;
	return F;
}

void HtsCorridorRoads::ToNetwork(const HtsCorridor::FCorridor& C, const FFrame& F, FHtsRoadNetwork& Out, FNetStats& Stats)
{
	Out = FHtsRoadNetwork();
	Stats = FNetStats();
	const int32 NR = C.Roads.Num();
	TArray<TArray<int32>> VAt; VAt.SetNum(NR);
	TArray<bool> Ok; Ok.Init(false, NR);
	TMap<int64, int32> Uses;                                    // passes of corridor roads through each node
	for (int32 r = 0; r < NR; ++r)
	{
		Ok[r] = RdsVertexAt(C, C.Roads[r], VAt[r]);
		if (!Ok[r])
		{
			++Stats.Skipped;
			UE_LOG(LogHtsWorldGen, Warning, TEXT("corridor roads: way %lld skipped: %d centre points, %d OSM vertices, %d found on the centreline"), C.Roads[r].Source ? C.Roads[r].Source->Id : 0ll, C.Roads[r].Centre.Num(), C.Roads[r].NodeIds.Num(), VAt[r].Num());
			continue;
		}
		for (int64 Id : C.Roads[r].NodeIds) Uses.FindOrAdd(Id)++;
	}
	struct FEnd { int64 Node; int32 Uid; int32 Side; };
	TArray<FEnd> Ends;
	for (int32 r = 0; r < NR; ++r)
	{
		if (!Ok[r]) continue;
		const HtsCorridor::FRoad& R = C.Roads[r];
		const int32 N = R.Centre.Num();
		TMap<int32, int64> NodeAt;                               // centre index -> OSM node
		TArray<int32> Cuts = { 0, N - 1 };
		for (int32 k = 0; k < R.NodeIds.Num(); ++k)
		{
			NodeAt.Add(VAt[r][k], R.NodeIds[k]);
			if (Uses.FindRef(R.NodeIds[k]) >= 2) Cuts.AddUnique(VAt[r][k]);
		}
		Cuts.Sort();
		const int32 Cls = FHtsRoadClasses::FromHighway(R.Highway);
		double S = 0.0;
		for (int32 c = 0; c + 1 < Cuts.Num(); ++c)
		{
			const int32 A = Cuts[c], B = Cuts[c + 1];
			if (B <= A) continue;
			FHtsRoad P;
			P.Uid = Out.Roads.Num();
			P.Cls = Cls < 0 ? 5 : Cls;
			P.Width = R.Width.FinalM;
			P.ShoulderM = RdsShoulderM(R.Width.FinalM, R.Highway);
			P.ShoulderM = 0.0;
			P.bBridge = R.bBridge;
			P.bTunnel = R.bTunnel;
			P.Structure = R.bBridge ? TEXT("osm") : (R.bTunnel ? TEXT("tunnel") : TEXT(""));
			// G14: a bridge way of a culvert span (the glue builds a box culvert there) is a plain road piece: meshed, carved and seated like any road, so the road surface continues over the culvert
			// (head 31 Oct); the kit's box and headwalls sit under and beside it. Only span bridges leave the ground to the carve and the deck to the kit.
			if (R.bBridge && !R.bTunnel && R.Centre.Num() >= 2 && HtsBridgeGlue::IsCulvertSpan(FVector2d(R.Centre.Last().X - R.Centre[0].X, R.Centre.Last().Y - R.Centre[0].Y).Size()))
			{
				P.bBridge = false; P.Structure = TEXT("");
				const int64 WayId = R.Source ? R.Source->Id : 0;
				if (!Stats.CulvertWays.Contains(WayId)) { ++Stats.Culverts; Stats.CulvertWays.Add(WayId); }
			}
			if (R.Source)
			{
				P.WayId = R.Source->Id;
				if (const FString* V = R.Source->Tags.Find(TEXT("ref"))) P.Ref = *V;
				if (const FString* V = R.Source->Tags.Find(TEXT("name"))) P.Name = *V;
				if (const FString* V = R.Source->Tags.Find(TEXT("surface"))) P.Surface = *V;
				if (const FString* V = R.Source->Tags.Find(TEXT("lanes"))) P.Lanes = *V;
			}
			P.WayOff = S;
			P.WayDir = 1;
			P.OneWayDir = R.bOneway ? 1 : 0;
			for (int32 i = A; i <= B; ++i) { P.Pts.Add(F.GridToGame(R.Centre[i])); if (i > A) S += RdsLen2(R.Centre[i - 1], R.Centre[i]); }
			P.RealMetres = S - P.WayOff;
			Stats.RoadOf.Add(r); Stats.NodeA.Add(NodeAt.FindRef(A)); Stats.NodeB.Add(NodeAt.FindRef(B));
			if (const int64* Na = NodeAt.Find(A)) Ends.Add({ *Na, P.Uid, 0 });
			if (const int64* Nb = NodeAt.Find(B)) Ends.Add({ *Nb, P.Uid, 1 });
			Out.Roads.Add(MoveTemp(P));
		}
	}
	Out.Reindex();
	TMap<int64, TArray<int32>> ByNode;
	for (int32 e = 0; e < Ends.Num(); ++e) ByNode.FindOrAdd(Ends[e].Node).Add(e);
	TArray<int64> Nodes; ByNode.GetKeys(Nodes); Nodes.Sort();
	for (int64 Nd : Nodes)
	{
		const TArray<int32>& L = ByNode[Nd];
		if (L.Num() == 2)
		{
			++Stats.Joints;
			// G14e: a deck / plain-road joint is recorded with its bend (the deck's direction into the deck against the road's direction away from the node, by the pieces' end chords: the one
			// measure the mesher, the detection and the check share); too sharp for the deck-line rule, it becomes a junction with a pad (green step)
			const int32 Ra = Out.FindRoad(Ends[L[0]].Uid), Rb = Out.FindRoad(Ends[L[1]].Uid);
			if (Ra != INDEX_NONE && Rb != INDEX_NONE && Out.Roads[Ra].bBridge != Out.Roads[Rb].bBridge && !Out.Roads[Ra].bTunnel && !Out.Roads[Rb].bTunnel)
			{
				const bool bDeckA = Out.Roads[Ra].bBridge;
				const FHtsRoad& D = Out.Roads[bDeckA ? Ra : Rb]; const FHtsRoad& Rd = Out.Roads[bDeckA ? Rb : Ra];
				const int32 Ds = Ends[L[bDeckA ? 0 : 1]].Side, Rs = Ends[L[bDeckA ? 1 : 0]].Side;
				if (D.Pts.Num() >= 2 && Rd.Pts.Num() >= 2)
				{
					FDeckJoint Jd; Jd.Node = Nd; Jd.DeckWay = D.WayId; Jd.RoadWay = Rd.WayId;
					const FVector3d& Dn = Ds == 0 ? D.Pts[0] : D.Pts.Last(); const FVector3d& Dn1 = Ds == 0 ? D.Pts[1] : D.Pts[D.Pts.Num() - 2];
					const FVector3d& Rn = Rs == 0 ? Rd.Pts[0] : Rd.Pts.Last(); const FVector3d& Rn1 = Rs == 0 ? Rd.Pts[1] : Rd.Pts[Rd.Pts.Num() - 2];
					Jd.At = FVector2d(Dn.X, Dn.Y);
					Jd.Into = FVector2d(Dn1.X - Dn.X, Dn1.Y - Dn.Y).GetSafeNormal();
					Jd.RoadOut = FVector2d(Rn1.X - Rn.X, Rn1.Y - Rn.Y).GetSafeNormal();
					Jd.BendDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2d::DotProduct(Jd.Into, -Jd.RoadOut), -1.0, 1.0)));      // 0 = straight through
					double RoadLen = 0.0; for (int32 k = 1; k < Rd.Pts.Num(); ++k) RoadLen += FVector2d(Rd.Pts[k].X - Rd.Pts[k - 1].X, Rd.Pts[k].Y - Rd.Pts[k - 1].Y).Size();
					// G14g: the ONE decision for this joint (the mesher follows it): the limit on the piece less the cut-backs a junction surface may take at each end (CoreR 3 m), so the strip the mesher turns is never shorter than assumed
					Jd.bPad = Jd.BendDeg > FHtsRoadMesher::DeckLineMaxTurnDeg(MesherOptions(), FMath::Max(3.0, RoadLen - 6.0), 0.5 * Rd.Width);
					if (Jd.bPad)
					{
						// too sharp for the deck-line rule: a junction surface fills the corner (the pad builder cuts it on the deck line and the strips back under it)
						FHtsJunction J;
						J.X = Dn.X; J.Y = Dn.Y; J.Z = Dn.Z;
						J.R = 2.5; J.CoreR = 3.0; J.Cls = FMath::Min(D.Cls, Rd.Cls); J.W = FMath::Max(D.Width, Rd.Width);
						J.Arms.Add({ Ends[L[0]].Uid, Ends[L[0]].Side }); J.Arms.Add({ Ends[L[1]].Uid, Ends[L[1]].Side });
						J.bDeckPad = true;
						Out.Junctions.Add(MoveTemp(J));
						++Stats.DeckPads;
					}
					Stats.DeckJoints.Add(Jd);
				}
			}
			continue;
		}
		if (L.Num() < 3) continue;
		FHtsJunction J;
		const FHtsRoad& R0 = Out.Roads[Out.FindRoad(Ends[L[0]].Uid)];
		const FVector3d& P0 = Ends[L[0]].Side == 0 ? R0.Pts[0] : R0.Pts.Last();
		J.X = P0.X; J.Y = P0.Y; J.Z = P0.Z;
		J.R = 2.5; J.CoreR = 3.0; J.Cls = 99;
		for (int32 e : L)
		{
			const FHtsRoad& R = Out.Roads[Out.FindRoad(Ends[e].Uid)];
			J.Arms.Add({ Ends[e].Uid, Ends[e].Side });
			J.W = FMath::Max(J.W, R.Width);
			J.Cls = FMath::Min(J.Cls, R.Cls);
		}
		Out.Junctions.Add(MoveTemp(J));
	}
	Stats.Pieces = Out.Roads.Num();
	Stats.Junctions = Out.Junctions.Num();
}

FHtsFurnitureOptions HtsCorridorRoads::FurnitureOptions()
{
	FHtsFurnitureOptions O;
	// 1:1 metres, the warrants from the IRC texts (31 Oct 2026). Valley side: the ground 7 m beyond the furniture line 3 m or more below it = a fill of 3 m or more at the carve's 2H:1V (IRC:SP:73-2018
	// cl. 9.7.1(i): "all embankments with height 3 m or more shall have safety barriers at the edge of formation"; IRC:119-2015 cl. 4.3.1 warrants by height and slope, its Fig. 4 is an image), or a natural drop
	// that steep within 7 m (IRC:119-2015 Table 1: a drop-off steeper than 1:1 and higher than 0.6 m needs a barrier; risk: the 30 m DEM shows no step shorter than its post spacing). Hill side: a cut face
	// rising 3.0 m or more there gets a breast wall (no height trigger in the codes: a design value; IRC:SP:73-2018 cl. 13.11.1 warrants walls where cutting is essential). Nothing within 6 m of a junction surface.
	O.ValleyDropM = 3.0;
	O.FarProbeFudgeM = 0.0;
	O.HillRiseM = 3.0;
	O.bEndBarriers = false;             // the square's roads are cut at its edge, not dead ends
	O.OutsideM = 0.3;                   // the furniture line beyond the road's own shoulder (FSamples::Shoulder): the middle of the 0.6 m parapet band outside the shoulder (IRC:52-2019 Table 6.2 Note 5)
	O.CurveMainRadiusM = 450.0;         // IRC:SP:73-2018 cl. 9.7.1(i): W-beam along all curves of R <= 450 m, 20 m before and after (CurveMainExtendM)
	O.CurveSharpRadiusM = 150.0;        // IRC:SP:48-2023 cl. 10.9.3(c): the valley side at all sharp curves; "sharp" read as R < 150 m (SP:48 cl. 11.5.4's threshold: a design reading), 100 m beyond (IRC:119-2015 cl. 4.3.7)
	O.MinBarrierM = 50.0;               // IRC:119-2015 cl. 4.9
	O.bNoGapsOnMain = true;             // a warranted run on NH / SH always gets a barrier (the codes); the kinds' mix stays the generator's design value
	return O;
}

FHtsCarveOptions HtsCorridorRoads::CarveOptions()
{
	// a hill road's formation, not the 19:1 tools' raised shelf (0.45 m under the road, 2.2 m flat verge). From the IRC texts (31 Oct 2026): roadway = carriageway + shoulders (RdsShoulderM: 1.5 m each side on
	// NH / SH, IRC:52-2019 Table 6.2), exclusive of the 0.6 m lined side drain on the hill side and the 0.6 m parapet on the valley side (Table 6.2 Note 5; the drain 60 x 60 cm, IRC:SP:48-2023 cl. 2.4.2(a)).
	FHtsCarveOptions O;
	O.SinkM = 0.05;                     // the ground just under the road surface (the mesh lies on it; the seat keeps the 4 m grid under it)
	O.VergeM = 0.6;                     // the lined side drain beyond the shoulder (IRC:52 summary: 0.6 x 0.6 m), at road level; the shoulder itself is per road (RdsShoulderM, ToNetwork): shoulder + drain = the cut's 1.5 m toe setback on a two-lane road
	O.CutSlope = 1.0 / 0.75;            // the carve's cut is a thickness wedge that thins at this rate from the band edge (carve.py face_bounds), so the FACE is steeper than the natural hillside by it: 53 deg on flat
	                                    // ground, about 63 deg on a 31 deg sidehill. IRC:SP:48-2023 cl. 1.4.1: ordinary soil 1:1 (H:V) to a steeper figure the OCR lost, soft rock 1/4:1 to 1/8:1, hard rock 80-90 deg:
	                                    // the corridor's faces lie inside that range; one value for soil and rock alike is a design choice (no material map; risk: hard-rock stretches should stand steeper)
	O.FillSlope = 1.0 / 2.0;            // fill 2H : 1V: "side slopes shall not be steeper than 2H:1V unless soil is retained by suitable soil retaining structures" (IRC:SP:73-2018 cl. 4.2.3.2); was 1:1.5
	O.bBedsThroughFill = true;          // 23 Dec 2026: fill of a road beside a river buried the river (11 places, the Kosi bridge among them); the bank left standing reads as the road's retaining wall
	O.CutSlopeRock = 4.0;               // R2e (producer 31 Oct, Kakrighat): the cut face in rock 1/4:1 H:V, 4 m up per metre out (IRC:SP:48-2023 cl. 1.4.1(b): soft rock 1/4:1 to 1/8:1; hard rock 80-90 deg): the gentler end, a design value
	O.RockCrossSlope = 0.60;            // ... where the natural ground beyond the band rises 0.60 per metre or more (IRC:52-2019 cl. 2.1: steep terrain, read as rock: a geology proxy; no material map on disk: risk, deep soil that steep is cut too steep)
	return O;
}

FHtsMesherOptions HtsCorridorRoads::MesherOptions()
{
	FHtsMesherOptions O;
	O.bSkipPreparation = true;          // nothing moved, merged, widened, rounded or lengthened
	O.bDeadEnds = false;                // no turning area that the data does not have
	O.bFreeEnds = false;                // no tip (narrowing) or cap (bulb) at a free end
	O.bStructures = false;              // G14i: no 19:1 generic bridge structures (95 cm rails along every deck edge, piers every 14 m): the kit builds the bridges; on a narrow deck the rails met the centreline (look18: a "road surface" 98 cm over the 12 m deck of way 636624370)
	O.bDeckLineJoints = true;           // G14: a plain road meets a deck on the deck's own start line (the kit's abutment stands there), not on the bisector: no road mesh over a deck's footprint
	O.DeckLineMaxBendDeg = 70.0;        // G14b: ... for bends up to 70 deg and while the road's end blend can turn that far without folding (DeckLineMaxTurnDeg); the square has 7 joints over 75 deg (the road turns onto the bridge at the abutment node): the bisector stays there, the overrun is named sharp
	O.bPadPaths = false;                // a junction is the union of its roads plus the kerb returns, no paved turning paths
	O.bPadWedge = false;
	O.bApexes = false;
	O.bCondition = false;               // no potholes or crumbled edges: OSM maps no smoothness here, so damage would be invented
	// K40 (producer 1 Nov: "the road is too above from the ground"): the strip edge goes on over the carve's flat verge at road level and down its fill slope to the ground, the formation the
	// carve cut; the vertical apron showed as a brown wall wherever the 4 m landscape grid could not hold the 0.6 m verge
	O.VergeBandM = CarveOptions().VergeM;
	O.VergeBankH = 1.0 / CarveOptions().FillSlope;
	return O;
}

void HtsCorridorRoads::ToCarveWater(const HtsCorridorWater::FResult& W, const FFrame& F, double QuadM, FHtsCarveInputs& Out)
{
	for (const HtsCorridorWater::FRiver& R : W.Rivers)
	{
		if (R.bCulvert || R.Pts.Num() < 2) continue;
		// a road's fill in a bed is wrong beside the road, right where the road lies over the water without a bridge (a pipe runs through the bank)
		TArray<bool> Through; Through.Init(true, R.Pts.Num());
		for (int32 i = 0; i < R.Pts.Num(); ++i)
			if (R.Covered.IsValidIndex(i) && R.Covered[i])
				for (int32 Step : { -1, 1 })
				{
					double Along = 0.0;
					for (int32 j = i; R.Pts.IsValidIndex(j) && Along <= 60.0; j += Step)      // 60 m: a design value, the reach of a 28 m bank at 2 : 1
					{
						Through[j] = false;
						if (R.Pts.IsValidIndex(j + Step)) Along += FVector2d(R.Pts[j + Step] - R.Pts[j]).Size();
					}
				}
		int32 A = 0;
		while (A + 1 < R.Pts.Num())
		{
			int32 B = A + 1;
			while (B + 1 < R.Pts.Num() && FMath::Abs(R.Width[B] - R.Width[A]) <= 2.0) ++B;
			FHtsCarveRiver Cr;
			Cr.Name = R.Name;
			Cr.DepthM = R.DepthM;
			for (int32 i = A; i <= B; ++i) { Cr.Width = FMath::Max(Cr.Width, R.Width[i]); Cr.Pts.Add(F.GridToGame(R.Pts[i])); Cr.ThroughFill.Add(Through[i]); }
			Cr.HalfBedM = FMath::Max(0.5 * Cr.Width - 1.5 * Cr.DepthM, 0.5 * QuadM);      // banks 1 : 1.5 (the carve's BankSlope): the water's edge at width / 2
			Out.Rivers.Add(MoveTemp(Cr));
			A = B;
		}
	}
	for (const HtsCorridorWater::FLake& L : W.Lakes)
	{
		FHtsCarveLake Cl;
		Cl.Name = L.Name; Cl.Z = L.Z; Cl.Depth = L.DepthM;
		for (const FVector2d& P : L.Ring) { const FVector3d G = F.GridToGame(FVector3d(P.X, P.Y, 0.0)); Cl.Pts.Add(FVector2d(G.X, G.Y)); }
		Out.Lakes.Add(MoveTemp(Cl));
	}
}

bool HtsCorridorRoads::Build(const HtsCorridor::FCorridor& C, const HtsCorridor::FTerrain& T, FResult& Out, FString& OutError, const HtsCorridorWater::FResult* Water, const TArray<FHtsFurnitureKeepOut>* FurnitureKeepOut, bool bFurniture)
{
	Out = FResult();
	if (T.Verts < 2 || T.R16.Num() != int64(T.Verts) * T.Verts || !(T.QuadM > 0.0) || !(T.ZScale > 0.0)) { OutError = TEXT("empty or broken terrain"); return false; }
	if (C.Roads.Num() == 0) { OutError = TEXT("no roads in the corridor"); return false; }
	for (const HtsCorridor::FRoad& R : C.Roads)
	{
		bool bFinite = FMath::IsFinite(R.Width.FinalM) && R.Width.FinalM > 0.0;
		for (const FVector3d& P : R.Centre) bFinite &= FMath::IsFinite(P.X) && FMath::IsFinite(P.Y) && FMath::IsFinite(P.Z);
		if (!bFinite) { OutError = FString::Printf(TEXT("road (way %lld) has a NaN or infinite point or width"), R.Source ? R.Source->Id : 0ll); return false; }
	}
	Out.Frame = MakeFrame(T);
	const FHtsGeoRef& Geo = Out.Frame.Geo;
	ToNetwork(C, Out.Frame, Out.Net, Out.NetStats);
	if (Out.Net.Roads.Num() == 0) { OutError = TEXT("no road of the corridor could be meshed"); return false; }
	TArray<float> Base;
	Base.SetNumUninitialized(T.R16.Num());
	for (int64 i = 0; i < T.R16.Num(); ++i) Base[i] = static_cast<float>(Geo.U16ToGameZ(T.R16[i]));
	const FHtsMesherOptions MO = MesherOptions();
	// 1. the junctions' ground plans from a mesh on the natural ground (as -Task=Generate)
	TArray<FHtsPadHull> Hulls;
	FHtsMeshedStrips FirstStrips;
	FHtsCarveInputs Inputs;
	{
		const FHtsHeightField Natural(Geo, TArray<float>(Base));
		FHtsMesherOptions First = MO;
		First.bCondition = false;
		First.bStructures = false;
		FHtsMeshCells Scratch(Geo);
		FHtsMesherStats S;
		FHtsRoadMesher::Build(Out.Net, Geo, &Natural, First, Scratch, S, nullptr, &Hulls, &FirstStrips);
		FHtsRoadMesher::FlagSpanPads(Out.Net, Hulls);
		for (const FHtsPadHull& H : Hulls) { FHtsCarvePadHull Ph; Ph.bSpan = H.bSpan; Ph.Pts = H.Pts; Ph.Z = H.Z; Ph.GridX0 = H.GridX0; Ph.GridY0 = H.GridY0; Ph.GridStep = H.GridStep; Ph.GridNx = H.GridNx; Ph.GridNy = H.GridNy; Ph.GridZ = H.GridZ; Inputs.PadHulls.Add(MoveTemp(Ph)); }
	}
	Out.Pads = Hulls;
	// 2. the carve (river beds and lakes first, then ground SinkM under every road, verge, cut / fill faces, bridge openings)
	if (Water) ToCarveWater(*Water, Out.Frame, T.QuadM, Inputs);
	TArray<float> Carved;
	const FHtsCarveOptions CO = CarveOptions();
	if (!FHtsCarver::Carve(Out.Net, Inputs, Base, Carved, Out.Carve, Geo, CO)) { OutError = TEXT("carve failed"); return false; }
	RdsSeat(Geo, Out.Net, FirstStrips, Hulls, CO.SinkM, Carved, Out.SeatLowered, Out.SeatMaxM);
	// 3. the final mesh on the carved ground
	Out.Cells = MakeUnique<FHtsMeshCells>(Geo);
	const FHtsHeightField Ground(Geo, TArray<float>(Carved));
	FHtsRoadMesher::Build(Out.Net, Geo, &Ground, MO, *Out.Cells, Out.Mesh, nullptr, nullptr, &Out.Strips);
	Out.DeckOverruns = DeckOverruns(Out, Out.DeckOverrunWorstM, Out.DeckOverrunNames, Out.DeckOverrunsSharp);      // G14: no plain road mesh and no junction surface over a deck's footprint
	// 3b. the roadside furniture on the final strips (barriers on the valley side, breast walls on the hill side, never on a road), merged into the road cells under its own slots
	{
		FHtsMeshCells Furniture(Geo);
		FHtsFurnitureOptions FO = FurnitureOptions();
		FO.bEnabled = bFurniture;      // 31 Oct: the corridor command passes false (env-gap owns the roadside: P2 parapet blocks on the valley side, W2 drains); the generator keeps its furniture
		for (const HtsCorridor::FRoad& Rr : C.Roads) if (Rr.bOnRoute && Rr.Source) FO.RouteWays.Add(Rr.Source->Id);      // R2e: the route's sides accounted apart
		if (FurnitureKeepOut) FO.KeepOut = *FurnitureKeepOut;          // the culvert headwalls: the runs leave a gap there
		FHtsFurniture::Build(Out.Net, Out.Strips, Ground, FO, Furniture, Out.FurnitureStats);
		Out.FurnitureInKeepOut = Out.FurnitureStats.InKeepOut;
		Out.FurnitureStats.RemovedOnRoad = FHtsFurniture::RemoveOnRoad(Furniture, *Out.Cells, Out.FurnitureStats.EndSpots);
		TArray<FVector3d> OnRoadAt;
		Out.FurnitureOnRoad = FHtsFurniture::AuditOnRoad(Furniture, *Out.Cells, Out.FurnitureStats.EndSpots, OnRoadAt, 8);
		Out.FurnitureTriangles = Furniture.TriangleCount();
		for (const auto& Cell : Furniture.All())
			for (const auto& Sl : Cell.Value.TrisBySlot)
			{
				FHtsMeshBatch B; TMap<int32, int32> Remap;
				for (int32 t = 0; t + 2 < Sl.Value.Num(); t += 3)
				{
					FIntVector Tri;
					for (int32 k = 0; k < 3; ++k)
					{
						const int32 Src = Sl.Value[t + k];
						int32* Dst = Remap.Find(Src);
						if (!Dst) { Dst = &Remap.Add(Src, B.P.Num()); B.P.Add(Cell.Value.P[Src]); B.N.Add(Cell.Value.N.IsValidIndex(Src) ? Cell.Value.N[Src] : FVector3f::UpVector); B.UV.Add(Cell.Value.UV.IsValidIndex(Src) ? Cell.Value.UV[Src] : FVector2f::ZeroVector); B.C.Add(Cell.Value.C.IsValidIndex(Src) ? Cell.Value.C[Src] : FColor::White); }
						Tri[k] = *Dst;
					}
					B.Tris.Add(Tri);
				}
				if (B.Tris.Num()) Out.Cells->Add(Cell.Key, B, Sl.Key);
			}
	}
	// 4. the carved terrain in the corridor's encoding
	Out.Carved = T;
	FHtsCarver::ToU16(Carved, Geo, Out.Carved.R16);
	Out.Carved.ZMin = TNumericLimits<double>::Max(); Out.Carved.ZMax = -TNumericLimits<double>::Max();
	for (int64 i = 0; i < Carved.Num(); ++i)
	{
		Out.Carved.ZMin = FMath::Min<double>(Out.Carved.ZMin, Carved[i]); Out.Carved.ZMax = FMath::Max<double>(Out.Carved.ZMax, Carved[i]);
		Out.CarveMovedMaxM = FMath::Max<double>(Out.CarveMovedMaxM, FMath::Abs(Carved[i] - Base[i]));
	}
	// 4b. the ground-use layer: the material's road-distance field and the bare faces, from the same roads, surfaces and carve
	BuildGroundUse(C, T, Base, Carved, Out.Pads, Out.Frame, Out.GroundUse);
	{
		TArray<int32> Uids; for (const FHtsRoad& Rd : Out.Net.Roads) Uids.Add(Rd.Uid);
		MeasureMouths(Out.Strips, Uids, Out.Pads, Out.MouthsUnderPad, Out.MouthAboveWorstM, Out.MouthBelowWorstM, &Out.MouthAboveAt, &Out.MouthAboveStrip, &Out.MouthSpots);
	}
	// 5. the checks: the carriageway is the record's width at every station; the ground stays under both edges
	Out.BuriedWorstM = -TNumericLimits<double>::Max();
	for (int32 i = 0; i < Out.Strips.Strips.Num(); ++i)
	{
		const FHtsStrip& St = Out.Strips.Strips[i];
		if (St.Stations() < 2 || !Out.Net.Roads.IsValidIndex(i)) continue;
		const FHtsRoad& Road = Out.Net.Roads[i];
		const double Want = Road.Width;
		const int32 Nc = St.Columns();
		FResult::FSpot Narrow, Buried;
		Narrow.Value = 1e30; Buried.Value = -1e30;
		for (int32 s = 0; s < St.Stations(); ++s)
		{
			const FVector3d& L = St.Vert(s, 0);
			const FVector3d& R = St.Vert(s, Nc - 1);
			const double W = RdsLen2(L, R);
			const double D = W - Want;
			Out.WidthWorstM = FMath::Max(Out.WidthWorstM, FMath::Abs(D));
			if (D < -1e-3) ++Out.NarrowedStations;
			if (W < Narrow.Value) { Narrow.Value = W; Narrow.S = Road.WayOff + St.S[s]; Narrow.Grid = Out.Frame.GameToGrid(St.P[s]); }
			++Out.Stations;
			if (St.bBridge || Road.bTunnel) continue;
			const double Over = FMath::Max(Ground.At(L.X, L.Y) - L.Z, Ground.At(R.X, R.Y) - R.Z);
			Out.BuriedWorstM = FMath::Max(Out.BuriedWorstM, Over);
			if (Over > Buried.Value) { Buried.Value = Over; Buried.S = Road.WayOff + St.S[s]; Buried.Grid = Out.Frame.GameToGrid(St.P[s]); }
		}
		Narrow.Way = Buried.Way = Road.WayId; Narrow.Want = Buried.Want = Want;
		if (Narrow.Value < Want - 1e-3) Out.NarrowSpots.Add(Narrow);
		if (Buried.Value > 0.0) Out.BuriedSpots.Add(Buried);
	}
	Out.NarrowSpots.Sort([](const FResult::FSpot& A, const FResult::FSpot& B) { return A.Value - A.Want < B.Value - B.Want; });
	Out.BuriedSpots.Sort([](const FResult::FSpot& A, const FResult::FSpot& B) { return A.Value > B.Value; });
	return true;
}

int32 HtsCorridorRoads::DeckOverruns(const FResult& R, double& OutWorstM, TArray<FString>& OutNames, int32& OutSharp)
{
	OutWorstM = 0.0; OutNames.Reset(); OutSharp = 0;
	constexpr double Tol = 0.01;
	struct FOver { double Depth; FString Name; bool bSharp; };
	TArray<FOver> L;
	const TArray<FHtsStrip>& Strips = R.Strips.Strips;
	auto WayOf = [&](int32 i) -> int64 { return R.Net.Roads.IsValidIndex(i) ? R.Net.Roads[i].WayId : 0; };
	for (int32 d = 0; d < Strips.Num(); ++d)
	{
		const FHtsStrip& Sd = Strips[d];
		if (!Sd.bBridge || Sd.Stations() < 2 || Sd.Columns() < 2) continue;
		const FVector2d A(Sd.P[0].X, Sd.P[0].Y), B(Sd.P.Last().X, Sd.P.Last().Y);
		const FVector2d D = B - A; const double Len = D.Size();
		if (Len < 1e-6) continue;
		const FVector2d U = D / Len, N(-U.Y, U.X);
		const double Hw = Sd.Hw;
		auto Reach = [&](const FVector2d& P) -> double      // how far inside the footprint, from the nearer deck end; 0 = outside
		{
			const FVector2d Q = P - A;
			const double Sa = FVector2d::DotProduct(Q, U), Ta = FVector2d::DotProduct(Q, N);
			if (Sa <= Tol || Sa >= Len - Tol || FMath::Abs(Ta) >= Hw - Tol) return 0.0;
			return FMath::Min(Sa, Len - Sa);
		};
		for (int32 i = 0; i < Strips.Num(); ++i)
		{
			const FHtsStrip& Si = Strips[i];
			if (i == d || Si.bBridge || Si.Stations() < 1) continue;
			double Worst = 0.0;
			for (int32 s = 0; s < Si.Stations(); ++s) for (int32 c = 0; c < Si.Columns(); ++c) { const FVector3d V = Si.Vert(s, c); Worst = FMath::Max(Worst, Reach(FVector2d(V.X, V.Y))); }
			if (Worst > 0.0)
			{
				// the bend at the shared node: the road's natural direction through the node against the deck's axis, in one travel sense (the station centres are untouched by the mitre)
				double BendDeg = 0.0;
				if (Si.Stations() >= 2)
				{
					const FVector2d S0(Si.P[0].X, Si.P[0].Y), S1(Si.P.Last().X, Si.P.Last().Y);
					const FVector2d RoadIn[2] = { -(FVector2d(Si.P[1].X, Si.P[1].Y) - S0).GetSafeNormal(), (S1 - FVector2d(Si.P[Si.Stations() - 2].X, Si.P[Si.Stations() - 2].Y)).GetSafeNormal() };   // arriving at the node from the road's start (backwards along it) / at its end
					const FVector2d RoadEnds[2] = { S0, S1 }, DeckEnds[2] = { A, B }, DeckOut[2] = { U, -U };     // the deck's direction continuing the travel: toward its far end (+U from its start, -U from its end); G14d: was mirrored
					double Best = 1.5; FVector2d Road = FVector2d::ZeroVector, Deck = FVector2d::ZeroVector;
					for (int32 e = 0; e < 2; ++e) for (int32 r = 0; r < 2; ++r) { const double Dd = FVector2d::Distance(DeckEnds[e], RoadEnds[r]); if (Dd < Best) { Best = Dd; Road = RoadIn[r]; Deck = DeckOut[e]; } }
					if (Best < 1.5) BendDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2d::DotProduct(Road, Deck), -1.0, 1.0)));
				}
				bool bSharp = false;      // G14e: the joint's own record decides (one measure: the network's), a padded joint is the sharp class
				for (const FDeckJoint& Jd : R.NetStats.DeckJoints) if (Jd.DeckWay == WayOf(d) && Jd.RoadWay == WayOf(i)) { bSharp = Jd.bPad; if (FMath::Abs(BendDeg) < 1e-9) BendDeg = Jd.BendDeg; break; }
				L.Add({ Worst, FString::Printf(TEXT("way %lld over deck %lld by %.2f m (bend %.0f deg%s)"), WayOf(i), WayOf(d), Worst, BendDeg, bSharp ? TEXT(": a corner at the abutment, the bisector stays") : TEXT("")), bSharp });
			}
		}
		for (int32 p = 0; p < R.Pads.Num(); ++p)
		{
			double Worst = 0.0;
			for (const auto& Pp : R.Pads[p].Pts) Worst = FMath::Max(Worst, Reach(FVector2d(Pp.X, Pp.Y)));
			if (Worst > 0.0) L.Add({ Worst, FString::Printf(TEXT("pad %d over deck %lld by %.2f m"), p, WayOf(d), Worst), false });
		}
	}
	L.Sort([](const FOver& X, const FOver& Y) { return X.Depth > Y.Depth; });
	for (int32 k = 0; k < L.Num(); ++k) { OutWorstM = FMath::Max(OutWorstM, L[k].Depth); OutSharp += L[k].bSharp; if (k < 20) OutNames.Add(L[k].Name); }
	return L.Num();
}

bool HtsCorridorRoads::SaveDeckJoints(const FResult& R, const FString& File, FString& OutError)
{
	FString O = TEXT("{\"schema\":\"hts_deck_joints/1\",\"frame\":\"game metres (x east, y south); into = the deck\\u0027s direction into the deck from the node, road_out = the road\\u0027s direction away from the node\",\"joints\":[");
	for (int32 i = 0; i < R.NetStats.DeckJoints.Num(); ++i)
	{
		const FDeckJoint& J = R.NetStats.DeckJoints[i];
		O += FString::Printf(TEXT("%s\n{\"node\":%lld,\"deck_way\":%lld,\"road_way\":%lld,\"bend_deg\":%.1f,\"pad\":%s,\"at\":[%.3f,%.3f],\"into\":[%.6f,%.6f],\"road_out\":[%.6f,%.6f]}"), i ? TEXT(",") : TEXT(""), J.Node, J.DeckWay, J.RoadWay, J.BendDeg, J.bPad ? TEXT("true") : TEXT("false"), J.At.X, J.At.Y, J.Into.X, J.Into.Y, J.RoadOut.X, J.RoadOut.Y);
	}
	O += TEXT("]}\n");
	if (!FFileHelper::SaveStringToFile(O, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { OutError = FString::Printf(TEXT("cannot write %s"), *File); return false; }
	return true;
}

namespace
{
	FString RdsQuotedList(const TArray<FString>& L)
	{
		FString O;
		for (int32 i = 0; i < L.Num(); ++i) O += FString::Printf(TEXT("%s\"%s\""), i ? TEXT(",") : TEXT(""), *L[i].Replace(TEXT("\""), TEXT("'")));
		return O;
	}
}

namespace
{
	int32 RdsBridgeStrips(const HtsCorridorRoads::FResult& R) { int32 N = 0; for (const FHtsStrip& St : R.Strips.Strips) N += St.bBridge && St.Stations() >= 2; return N; }      // G14i: the deck strips (the mesher counts bridges only when it builds its generic structures)
}

FString HtsCorridorRoads::Report(const FResult& R)
{
	const FHtsMesherStats& M = R.Mesh;
	const FHtsCarveOptions CO = CarveOptions();
	return FString::Printf(TEXT("{\"offset_m\":[%.3f,%.3f],\"pieces\":%d,\"junctions\":%d,\"joints\":%d,\"skipped\":%d,\"strips\":%d,\"stations\":%d,\"width_worst_m\":%.4f,\"narrowed_stations\":%d,")
		TEXT("\"buried_worst_m\":%.3f,\"edge_m\":%.0f,\"edge_raised_m\":%.0f,\"edge_wall_m\":%.0f,\"pads\":%d,\"pads_built\":%d,\"bridges\":%d,\"tunnels\":%d,\"tips\":%d,\"dead_end_pads\":%d,\"widened\":%d,\"tight_spots\":%d,\"triangles\":%d,\"cells\":%d,")
		TEXT("\"carve_roads\":%d,\"carve_moved_max_m\":%.2f,\"carve_moved_over_05\":%lld,\"seat_lowered\":%lld,\"seat_max_m\":%.2f,\"terrain_min_m\":%.2f,\"terrain_max_m\":%.2f,")
		TEXT("\"mouths_under_pad\":%d,\"mouth_above_pad_worst_m\":%.3f,\"mouth_below_pad_worst_m\":%.3f,\"furniture\":\"%s\",\"furniture_triangles\":%d,\"furniture_on_road\":%d,\"furniture_in_keepout\":%d,\"culvert_ways\":%d,\"deck_joints\":%d,\"deck_pads\":%d,\"deck_overruns\":%d,\"deck_overruns_sharp\":%d,\"deck_overrun_worst_m\":%.2f,\"deck_overrun_names\":[%s],")
		TEXT("\"ground_use\":{\"size\":%d,\"texel_m\":%.3f,\"road_texels\":%lld,\"bare_texels\":%lld},\"design_values\":\"kerb returns FilletM by class; carve: ground %.2f m under the road, drain / parapet band %.1f m at road level beyond the shoulder (1.5 / 1.0 / 0.75 / 0.5 m by class, IRC:52 Table 6.2), cut wedge 1:%.2f (faces 53-63 deg), fill 1:%.2f (SP:73 4.2.3.2), faces up to 50 m; barriers: fill >= 3 m (SP:73 9.7.1), curves R <= 450 m NH/SH + 20 m, R <= 150 m + 100 m, runs >= 50 m (IRC:119)\"}"),
		R.Frame.OffX, R.Frame.OffY, R.NetStats.Pieces, R.NetStats.Junctions, R.NetStats.Joints, R.NetStats.Skipped, M.Strips, R.Stations, R.WidthWorstM, R.NarrowedStations,
		R.BuriedWorstM, M.EdgeM, M.RaisedEdgeM, M.WallEdgeM, M.Pads, M.PadsBuilt, RdsBridgeStrips(R), M.Tunnels, M.Tips, M.DeadEndPads, M.Widened, M.TightSpots.Num(), R.Cells.IsValid() ? R.Cells->TriangleCount() : 0, R.Cells.IsValid() ? R.Cells->CellCount() : 0,
		R.Carve.Roads, R.CarveMovedMaxM, R.Carve.VerticesMovedOver05, R.SeatLowered, R.SeatMaxM, R.Carved.ZMin, R.Carved.ZMax,
		R.MouthsUnderPad, R.MouthAboveWorstM, R.MouthBelowWorstM, *R.FurnitureStats.ToString().Replace(TEXT("\""), TEXT("'")), R.FurnitureTriangles, R.FurnitureOnRoad, R.FurnitureInKeepOut, R.NetStats.Culverts, R.NetStats.DeckJoints.Num(), R.NetStats.DeckPads, R.DeckOverruns, R.DeckOverrunsSharp, R.DeckOverrunWorstM, *RdsQuotedList(R.DeckOverrunNames), R.GroundUse.Size, R.GroundUse.TexelM, R.GroundUse.RoadTexels, R.GroundUse.BareTexels, CO.SinkM, CO.VergeM, 1.0 / CO.CutSlope, 1.0 / CO.FillSlope);
}

void HtsCorridorRoads::MeshEdges(const HtsCorridor::FCorridor& C, const FResult& R, TArray<TArray<FVector2d>>& Out)
{
	Out.Reset();
	Out.SetNum(C.Roads.Num());
	TArray<TArray<int32>> Pieces; Pieces.SetNum(C.Roads.Num());
	for (int32 p = 0; p < R.NetStats.RoadOf.Num() && p < R.Strips.Strips.Num(); ++p) if (Pieces.IsValidIndex(R.NetStats.RoadOf[p])) Pieces[R.NetStats.RoadOf[p]].Add(p);
	for (int32 r = 0; r < C.Roads.Num(); ++r)
	{
		const HtsCorridor::FRoad& Rd = C.Roads[r];
		const double Hw = 0.5 * Rd.Width.FinalM;
		const int32 N = Rd.Centre.Num();
		Out[r].Init(FVector2d(Hw, Hw), N);
		if (N < 2) continue;
		for (int32 i = 0; i < N; ++i)
		{
			const FVector3d& G = Rd.Centre[i];
			const FVector3d& A = Rd.Centre[FMath::Max(i - 1, 0)];
			const FVector3d& B = Rd.Centre[FMath::Min(i + 1, N - 1)];
			FVector2d T(B.X - A.X, B.Y - A.Y);
			if (T.Size() < 1e-9) continue;
			T /= T.Size();
			const FVector2d Nl(-T.Y, T.X);                              // grid left of the sample order (the game frame mirrors y: sides come from geometry, not from the strip's columns)
			const FHtsStrip* Best = nullptr; int32 BestK = 0; double BestD = 3.0;      // no station within 3 m: the sample lies under a junction surface, hw stays
			for (int32 p : Pieces[r])
			{
				const FHtsStrip& St = R.Strips.Strips[p];
				for (int32 k = 0; k < St.Stations(); ++k)
				{
					const FVector3d Sg = R.Frame.GameToGrid(St.P[k]);
					const double D = FVector2d(Sg.X - G.X, Sg.Y - G.Y).Size();
					if (D < BestD) { BestD = D; Best = &St; BestK = k; }
				}
			}
			if (!Best) continue;
			const FVector3d L = R.Frame.GameToGrid(Best->Vert(BestK, 0)), Rv = R.Frame.GameToGrid(Best->Vert(BestK, Best->Columns() - 1));
			const double DL = FVector2d::DotProduct(FVector2d(L.X - G.X, L.Y - G.Y), Nl), DR = FVector2d::DotProduct(FVector2d(Rv.X - G.X, Rv.Y - G.Y), Nl);
			auto Side = [Hw](double M) { return Hw - M < 1e-3 ? Hw : FMath::Max(0.0, M); };
			Out[r][i] = FVector2d(Side(FMath::Max(DL, DR)), Side(-FMath::Min(DL, DR)));
		}
	}
}

TArray<uint8> HtsCorridorRoads::MinimapBytes(const HtsCorridor::FCorridor& C, double TolM)
{
	// the pieces in the level's own metres: a frame without offsets turns grid (x, y) into (x, -y)
	FFrame World;
	FHtsRoadNetwork Net; FNetStats S;
	ToNetwork(C, World, Net, S);
	TArray<uint8> B;
	auto Put = [&B](const void* P, int32 N) { B.Append(static_cast<const uint8*>(P), N); };
	Put("HMM1", 4);
	uint32 Count = 0;
	const int32 CountAt = B.Num();
	Put(&Count, 4);
	TMap<int64, int32> Jid;
	auto IdOf = [&Jid](int64 Node) { if (const int32* J = Jid.Find(Node)) return *J; const int32 New = Jid.Num(); Jid.Add(Node, New); return New; };
	for (int32 p = 0; p < Net.Roads.Num(); ++p)
	{
		const FHtsRoad& R = Net.Roads[p];
		const int32 N = R.Pts.Num();
		if (N < 2) continue;
		// Douglas-Peucker on the plan (the minimap draws lines; heights are not in the file)
		TArray<bool> Keep; Keep.Init(false, N); Keep[0] = Keep[N - 1] = true;
		TArray<TPair<int32, int32>> Stack; Stack.Add({ 0, N - 1 });
		while (Stack.Num())
		{
			const TPair<int32, int32> Sp = Stack.Pop();
			const FVector2d A(R.Pts[Sp.Key].X, R.Pts[Sp.Key].Y), E(R.Pts[Sp.Value].X, R.Pts[Sp.Value].Y);
			const FVector2d D = E - A; const double L2 = D.SizeSquared();
			double Far = -1.0; int32 At = -1;
			for (int32 i = Sp.Key + 1; i < Sp.Value; ++i)
			{
				const FVector2d Q(R.Pts[i].X, R.Pts[i].Y);
				const double T = L2 > 1e-18 ? FMath::Clamp(FVector2d::DotProduct(Q - A, D) / L2, 0.0, 1.0) : 0.0;
				const double Dist = (Q - (A + D * T)).Size();
				if (Dist > Far) { Far = Dist; At = i; }
			}
			if (At >= 0 && Far > TolM) { Keep[At] = true; Stack.Add({ Sp.Key, At }); Stack.Add({ At, Sp.Value }); }
		}
		const uint8 Cls = static_cast<uint8>(FMath::Clamp(R.Cls, 0, 255));
		const uint8 Width = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(R.Width), 1, 255));
		const int32 From = IdOf(S.NodeA.IsValidIndex(p) ? S.NodeA[p] : -1 - p * 2), To = IdOf(S.NodeB.IsValidIndex(p) ? S.NodeB[p] : -2 - p * 2);
		const float Length = static_cast<float>(R.RealMetres);
		uint32 Np = 0; for (bool K : Keep) Np += K ? 1 : 0;
		Put(&Cls, 1); Put(&Width, 1); Put(&From, 4); Put(&To, 4); Put(&Length, 4); Put(&Np, 4);
		for (int32 i = 0; i < N; ++i)
		{
			if (!Keep[i]) continue;
			const float X = static_cast<float>(R.Pts[i].X), Y = static_cast<float>(R.Pts[i].Y);
			Put(&X, 4); Put(&Y, 4);
		}
		++Count;
	}
	FMemory::Memcpy(B.GetData() + CountAt, &Count, 4);
	return B;
}

namespace
{
	double RdsPadZ(const FHtsPadHull& H, double X, double Y)      // the pad surface from its height grid (FHtsCarvePadHull::ZAt), the flat Z without one
	{
		if (H.GridNx < 2 || H.GridNy < 2 || H.GridZ.Num() < H.GridNx * H.GridNy) return H.Z;
		const double Fx = FMath::Clamp((X - H.GridX0) / H.GridStep, 0.0, H.GridNx - 1.000001), Fy = FMath::Clamp((Y - H.GridY0) / H.GridStep, 0.0, H.GridNy - 1.000001);
		const int32 I = static_cast<int32>(Fx), J = static_cast<int32>(Fy);
		const double Tx = Fx - I, Ty = Fy - J;
		const double A = H.GridZ[J * H.GridNx + I] * (1.0 - Tx) + H.GridZ[J * H.GridNx + I + 1] * Tx, B = H.GridZ[(J + 1) * H.GridNx + I] * (1.0 - Tx) + H.GridZ[(J + 1) * H.GridNx + I + 1] * Tx;
		return A * (1.0 - Ty) + B * Ty;
	}
	bool RdsInside(const TArray<FVector2d>& Ring, double X, double Y)
	{
		bool bIn = false;
		for (int32 i = 0, j = Ring.Num() - 1; i < Ring.Num(); j = i++)
			if ((Ring[i].Y > Y) != (Ring[j].Y > Y) && X < (Ring[j].X - Ring[i].X) * (Y - Ring[i].Y) / (Ring[j].Y - Ring[i].Y) + Ring[i].X) bIn = !bIn;
		return bIn;
	}
}

void HtsCorridorRoads::MeasureMouths(const FHtsMeshedStrips& Strips, const TArray<int32>& StripUids, const TArray<FHtsPadHull>& Pads, int32& OutUnder, double& OutAboveWorstM, double& OutBelowWorstM, FVector3d* OutAboveAt, int32* OutAboveStrip, TArray<FResult::FMouthSpot>* OutSpots)
{
	OutUnder = 0; OutAboveWorstM = -1e9; OutBelowWorstM = -1e9;
	if (OutSpots) OutSpots->Reset();
	struct FBox { double X0, Y0, X1, Y1; };
	TArray<FBox> Boxes;
	for (const FHtsPadHull& H : Pads)
	{
		FBox B{ 1e300, 1e300, -1e300, -1e300 };
		for (const FVector2d& P : H.Pts) { B.X0 = FMath::Min(B.X0, P.X); B.Y0 = FMath::Min(B.Y0, P.Y); B.X1 = FMath::Max(B.X1, P.X); B.Y1 = FMath::Max(B.Y1, P.Y); }
		Boxes.Add(B);
	}
	for (int32 p = 0; p < Strips.Strips.Num(); ++p)
	{
		const FHtsStrip& St = Strips.Strips[p];
		const int32 NS = St.Stations(), NC = St.Columns();
		const int32 Uid = StripUids.IsValidIndex(p) ? StripUids[p] : -1;       // only the strip's own junctions: a pad of another road over or under it (a viaduct) is no seam
		TSet<int32> Mouth;
		for (int32 k = 0; k < 3; ++k) { if (k < NS) Mouth.Add(k); if (NS - 1 - k >= 0) Mouth.Add(NS - 1 - k); }
		for (int32 s : Mouth) for (int32 c = 0; c < NC; ++c)
		{
			const FVector3d& V = St.Vert(s, c);
			for (int32 q = 0; q < Pads.Num(); ++q)
			{
				const FBox& B = Boxes[q];
				if (V.X < B.X0 || V.X > B.X1 || V.Y < B.Y0 || V.Y > B.Y1 || Pads[q].Pts.Num() < 3 || !Pads[q].ArmUids.Contains(Uid) || !RdsInside(Pads[q].Pts, V.X, V.Y)) continue;
				++OutUnder;
				const double Dz = V.Z - RdsPadZ(Pads[q], V.X, V.Y);
				if (Dz > OutAboveWorstM) { OutAboveWorstM = Dz; if (OutAboveAt) *OutAboveAt = V; if (OutAboveStrip) *OutAboveStrip = p; }
				if (OutSpots && Dz > 0.3) { FResult::FMouthSpot Sp; Sp.Strip = p; Sp.At = V; Sp.AboveM = Dz; OutSpots->Add(Sp); }
				OutBelowWorstM = FMath::Max(OutBelowWorstM, -Dz);
				break;
			}
		}
	}
	if (OutUnder == 0) { OutAboveWorstM = 0.0; OutBelowWorstM = 0.0; }
	if (OutSpots) OutSpots->Sort([](const FResult::FMouthSpot& A, const FResult::FMouthSpot& B) { return A.AboveM > B.AboveM; });
}

bool HtsCorridorRoads::SaveSurfaces(const HtsCorridor::FCorridor& C, const FResult& R, const FString& File, FString& OutError)
{
	auto WayOfPiece = [&](int32 Piece) -> int64 { const int32 Ri = R.NetStats.RoadOf.IsValidIndex(Piece) ? R.NetStats.RoadOf[Piece] : INDEX_NONE; return C.Roads.IsValidIndex(Ri) && C.Roads[Ri].Source ? C.Roads[Ri].Source->Id : 0; };
	auto Pt = [&](double X, double Y, double Z) { const FVector3d G = R.Frame.GameToGrid(FVector3d(X, Y, Z)); return FString::Printf(TEXT("[%.3f,%.3f,%.3f]"), G.X, G.Y, G.Z); };
	FString O = TEXT("{\"frame\":\"grid metres x east, y north (graph_v2's), z EGM96 m\",\"junctions\":\"outline = the junction surface's ground plan with the surface height at each vertex; ways = the OSM way of each arm\",")
		TEXT("\"decks\":\"outline = the bridge strip's left edge forward then its right edge back\",\n\"junctions\":[");
	for (int32 p = 0; p < R.Pads.Num(); ++p)
	{
		const FHtsPadHull& H = R.Pads[p];
		O += FString::Printf(TEXT("%s\n{\"z\":%.3f,\"deck_arm\":%s,\"span\":%s,\"ways\":["), p ? TEXT(",") : TEXT(""), H.Z, H.bDeckArm ? TEXT("true") : TEXT("false"), H.bSpan ? TEXT("true") : TEXT("false"));
		for (int32 a = 0; a < H.ArmUids.Num(); ++a) O += FString::Printf(TEXT("%s%lld"), a ? TEXT(",") : TEXT(""), WayOfPiece(R.Net.FindRoad(H.ArmUids[a])));
		O += TEXT("],\"outline\":[");
		for (int32 i = 0; i < H.Pts.Num(); ++i) O += (i ? TEXT(",") : TEXT("")) + Pt(H.Pts[i].X, H.Pts[i].Y, RdsPadZ(H, H.Pts[i].X, H.Pts[i].Y));
		O += TEXT("]}");
	}
	O += TEXT("],\n\"decks\":[");
	int32 Decks = 0;
	for (int32 p = 0; p < R.Strips.Strips.Num(); ++p)
	{
		const FHtsStrip& St = R.Strips.Strips[p];
		if (!St.bBridge || St.Stations() < 2 || St.Columns() < 2) continue;
		O += FString::Printf(TEXT("%s\n{\"way\":%lld,\"length_m\":%.2f,\"width_m\":%.2f,\"outline\":["), Decks++ ? TEXT(",") : TEXT(""), WayOfPiece(p), St.Length, 2.0 * St.Hw);
		int32 n = 0;
		for (int32 s = 0; s < St.Stations(); ++s) { const FVector3d& V = St.Vert(s, 0); O += (n++ ? TEXT(",") : TEXT("")) + Pt(V.X, V.Y, V.Z); }
		for (int32 s = St.Stations() - 1; s >= 0; --s) { const FVector3d& V = St.Vert(s, St.Columns() - 1); O += (n++ ? TEXT(",") : TEXT("")) + Pt(V.X, V.Y, V.Z); }
		O += TEXT("]}");
	}
	O += TEXT("]}\n");
	if (!FFileHelper::SaveStringToFile(O, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { OutError = FString::Printf(TEXT("cannot write %s"), *File); return false; }
	return true;
}

// ---- the ground-use layer (FGroundUse) -----------------------------------------------------------------------------------------------------------------------------------------------------------------------

namespace
{
	constexpr double GuRangeM = 28.0;        // a road's stamp reaches this far from its edge (the encoding's top: 255 = 28 m and beyond)
	constexpr double GuBareFaceM = 0.5;      // design value: ground the carve moved by this much or more, outside the carriageway, is a bare cut / fill face (A = 255); risk: an old, grassed-over bank reads bare
}

double HtsCorridorRoads::FGroundUse::DistAt(double X, double Y) const
{
	if (Size < 2 || Rgba.Num() < int64(Size) * Size * 4) return 1e9;
	const double Fx = FMath::Clamp((X - X0) / TexelM - 0.5, 0.0, double(Size - 1)), Fy = FMath::Clamp((Y0 - Y) / TexelM - 0.5, 0.0, double(Size - 1));
	const int32 C0 = FMath::Min(int32(Fx), Size - 2), R0 = FMath::Min(int32(Fy), Size - 2);
	const double Tx = Fx - C0, Ty = Fy - R0;
	auto R = [&](int32 c, int32 r) { return double(Rgba[4 * (int64(r) * Size + c)]); };
	return Decode(FMath::Lerp(FMath::Lerp(R(C0, R0), R(C0 + 1, R0), Tx), FMath::Lerp(R(C0, R0 + 1), R(C0 + 1, R0 + 1), Tx), Ty));
}

namespace
{
	double GuSegDist(const FVector2d& P, const FVector2d& A, const FVector2d& B)
	{
		const FVector2d Ab = B - A;
		const double L2 = Ab.SquaredLength();
		const double t = L2 > 1e-12 ? FMath::Clamp(FVector2d::DotProduct(P - A, Ab) / L2, 0.0, 1.0) : 0.0;
		return (P - (A + Ab * t)).Size();
	}

	/** Signed distance to a polygon: negative inside (ray parity), the distance to the nearest edge. */
	double GuPolyDist(const FVector2d& P, const TArray<FVector2d>& Poly)
	{
		double D = 1e30; bool bIn = false;
		for (int32 i = 0, j = Poly.Num() - 1; i < Poly.Num(); j = i++)
		{
			D = FMath::Min(D, GuSegDist(P, Poly[j], Poly[i]));
			if ((Poly[i].Y > P.Y) != (Poly[j].Y > P.Y) && P.X < (Poly[j].X - Poly[i].X) * (P.Y - Poly[i].Y) / (Poly[j].Y - Poly[i].Y) + Poly[i].X) bIn = !bIn;
		}
		return bIn ? -D : D;
	}
}

void HtsCorridorRoads::BuildGroundUse(const HtsCorridor::FCorridor& C, const HtsCorridor::FTerrain& T, const TArray<float>& BaseZ, const TArray<float>& CarvedZ, const TArray<FHtsPadHull>& Pads, const FFrame& F, FGroundUse& Out)
{
	Out = FGroundUse();
	if (T.Verts < 2 || !(T.QuadM > 0.0) || BaseZ.Num() != CarvedZ.Num() || BaseZ.Num() != int64(T.Verts) * T.Verts) return;
	Out.Size = int32(FMath::Max<uint32>(4u, FMath::RoundUpToPowerOfTwo(uint32(T.Verts - 1))));
	Out.TexelM = (T.Verts - 1) * T.QuadM / Out.Size;
	Out.X0 = T.X0; Out.Y0 = T.Y0;
	const int32 N = Out.Size;
	TArray<float> Dist; Dist.Init(1e9f, int64(N) * N);
	// every texel centre within GuRangeM of a shape takes the smaller of its distance so far and the distance to that shape
	auto Stamp = [&](double MinX, double MaxX, double MinY, double MaxY, auto&& DistTo)
	{
		const int32 C0 = FMath::Clamp(int32(FMath::FloorToDouble((MinX - GuRangeM - Out.X0) / Out.TexelM)), 0, N - 1), C1 = FMath::Clamp(int32(FMath::CeilToDouble((MaxX + GuRangeM - Out.X0) / Out.TexelM)), 0, N - 1);
		const int32 R0 = FMath::Clamp(int32(FMath::FloorToDouble((Out.Y0 - MaxY - GuRangeM) / Out.TexelM)), 0, N - 1), R1 = FMath::Clamp(int32(FMath::CeilToDouble((Out.Y0 - MinY + GuRangeM) / Out.TexelM)), 0, N - 1);
		for (int32 r = R0; r <= R1; ++r) for (int32 c = C0; c <= C1; ++c)
		{
			const FVector2d P(Out.X0 + (c + 0.5) * Out.TexelM, Out.Y0 - (r + 0.5) * Out.TexelM);
			float& D = Dist[int64(r) * N + c];
			D = FMath::Min(D, float(DistTo(P)));
		}
	};
	// the roads: a capsule of the carriageway half width around every centreline segment (their union is the road's outline; inside, the depth to the nearest segment)
	for (const HtsCorridor::FRoad& Rd : C.Roads)
	{
		const double Hw = 0.5 * Rd.Width.FinalM;
		for (int32 i = 0; i + 1 < Rd.Centre.Num(); ++i)
		{
			const FVector2d A(Rd.Centre[i].X, Rd.Centre[i].Y), B(Rd.Centre[i + 1].X, Rd.Centre[i + 1].Y);
			Stamp(FMath::Min(A.X, B.X) - Hw, FMath::Max(A.X, B.X) + Hw, FMath::Min(A.Y, B.Y) - Hw, FMath::Max(A.Y, B.Y) + Hw, [&](const FVector2d& P) { return GuSegDist(P, A, B) - Hw; });
		}
	}
	// the junction surfaces (ground plans in the game frame -> grid)
	for (const FHtsPadHull& H : Pads)
	{
		if (H.Pts.Num() < 3) continue;
		TArray<FVector2d> Poly; Poly.Reserve(H.Pts.Num());
		double MinX = 1e30, MaxX = -1e30, MinY = 1e30, MaxY = -1e30;
		for (const FVector2d& Pg : H.Pts)
		{
			const FVector3d G = F.GameToGrid(FVector3d(Pg.X, Pg.Y, 0.0));
			Poly.Add(FVector2d(G.X, G.Y));
			MinX = FMath::Min(MinX, G.X); MaxX = FMath::Max(MaxX, G.X); MinY = FMath::Min(MinY, G.Y); MaxY = FMath::Max(MaxY, G.Y);
		}
		Stamp(MinX, MaxX, MinY, MaxY, [&](const FVector2d& P) { return GuPolyDist(P, Poly); });
	}
	Out.Rgba.SetNumZeroed(int64(N) * N * 4);
	for (int32 r = 0; r < N; ++r) for (int32 c = 0; c < N; ++c)
	{
		const int64 i = int64(r) * N + c;
		const double D = Dist[i];
		Out.Rgba[4 * i] = FGroundUse::Encode(D);
		// A: the carve moved the ground around the texel centre (the 2 x 2 terrain vertices of its cell: a face is one or two vertices wide on the 4 m grid), outside the carriageway
		const int32 Col = FMath::Clamp(int32(FMath::FloorToDouble((c + 0.5) * Out.TexelM / T.QuadM)), 0, T.Verts - 2), Row = FMath::Clamp(int32(FMath::FloorToDouble((r + 0.5) * Out.TexelM / T.QuadM)), 0, T.Verts - 2);
		double Moved = 0.0;
		for (int32 dr = 0; dr <= 1; ++dr) for (int32 dc = 0; dc <= 1; ++dc) { const int64 v = int64(Row + dr) * T.Verts + Col + dc; Moved = FMath::Max(Moved, FMath::Abs(double(CarvedZ[v]) - double(BaseZ[v]))); }
		const bool bFace = D > 0.0 && Moved >= GuBareFaceM;
		Out.Rgba[4 * i + 3] = bFace ? 255 : 0;
		Out.RoadTexels += D <= 0.0 ? 1 : 0;
		Out.BareTexels += bFace ? 1 : 0;
	}
}

bool HtsCorridorRoads::SaveGroundUse(const FGroundUse& G, const FString& RawFile, const FString& JsonFile, FString& OutError)
{
	if (G.Size <= 0 || G.Rgba.Num() != int64(G.Size) * G.Size * 4) { OutError = TEXT("no ground-use layer to save"); return false; }
	if (!FFileHelper::SaveArrayToFile(G.Rgba, *RawFile)) { OutError = FString::Printf(TEXT("cannot write %s"), *RawFile); return false; }
	const FString J = FString::Printf(TEXT("{\"size\":%d,\"texel_m\":%.6f,\"x0_m\":%.3f,\"y0_m\":%.3f,\"file\":\"%s\",\"road_texels\":%lld,\"bare_texels\":%lld,\n\"layout\":\"RGBA8 row-major, row 0 = north edge (y0), columns east from x0, texel centres at x0 + (c + 0.5) texel; R = (d + 4) / 32: d = signed distance from the nearest carriageway edge or junction surface, m (negative on the road; 255 = 28 m and beyond); G farmland 0, B built-up 0 (no land-cover layer yet); A 255 = ground the carve moved %.1f m or more outside the carriageway (a cut or fill face, bare)\"}\n"),
		G.Size, G.TexelM, G.X0, G.Y0, *FPaths::GetCleanFilename(RawFile), G.RoadTexels, G.BareTexels, GuBareFaceM);
	if (!FFileHelper::SaveStringToFile(J, *JsonFile)) { OutError = FString::Printf(TEXT("cannot write %s"), *JsonFile); return false; }
	return true;
}

bool HtsCorridorRoads::LoadGroundUse(const FString& JsonFile, FGroundUse& Out, FString& OutError)
{
	Out = FGroundUse();
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *JsonFile)) { OutError = FString::Printf(TEXT("cannot read %s"), *JsonFile); return false; }
	TSharedPtr<FJsonObject> J;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid()) { OutError = FString::Printf(TEXT("%s is not JSON"), *JsonFile); return false; }
	FString File;
	if (!J->TryGetNumberField(TEXT("size"), Out.Size) || !J->TryGetNumberField(TEXT("texel_m"), Out.TexelM) || !J->TryGetNumberField(TEXT("x0_m"), Out.X0) || !J->TryGetNumberField(TEXT("y0_m"), Out.Y0) || !J->TryGetStringField(TEXT("file"), File) || Out.Size < 2 || !(Out.TexelM > 0.0))
	{
		OutError = FString::Printf(TEXT("%s lacks size / texel_m / x0_m / y0_m / file"), *JsonFile); return false;
	}
	J->TryGetNumberField(TEXT("road_texels"), Out.RoadTexels); J->TryGetNumberField(TEXT("bare_texels"), Out.BareTexels);
	const FString Raw = FPaths::GetPath(JsonFile) / File;
	if (!FFileHelper::LoadFileToArray(Out.Rgba, *Raw) || Out.Rgba.Num() != int64(Out.Size) * Out.Size * 4)
	{
		OutError = FString::Printf(TEXT("%s is not %d x %d RGBA8 (%lld bytes)"), *Raw, Out.Size, Out.Size, int64(Out.Rgba.Num())); Out = FGroundUse(); return false;
	}
	return true;
}
