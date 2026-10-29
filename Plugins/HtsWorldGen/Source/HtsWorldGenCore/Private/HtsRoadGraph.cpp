#include "HtsRoadGraph.h"

#include "Algo/Reverse.h"
#include "Async/ParallelFor.h"
#include "HtsMath.h"
#include "HtsRoadClasses.h"
#include "HtsRoadGraphMath.h"
#include "HtsWorldGenCore.h"

using namespace HtsRoadGraphMath;

// ============================================================================================================================================================ names
namespace
{
	const char* const GStructureNames[] = { "none", "bridge", "tunnel", "viaduct", "river", "ford" };
	const char* const GKindNames[] = { "T", "X", "Y", "N", "roundabout", "merge", "joint", "deadend" };
	const char* const GControlNames[] = { "priority", "giveway", "stop", "signal", "none" };
	const char* const GConnectorNames[] = { "straight", "left", "right", "uturn", "merge", "diverge" };
	const char* const GConflictNames[] = { "cross", "merge", "diverge" };
	const char* const GPlaceNames[] = { "passing", "busstop", "busbay", "toll", "gate", "fuel", "turnarea", "speedbump", "crossing", "checkpoint", "parking", "levelcrossing" };

	template <typename E, int32 N>
	bool LookupName(const char* S, const char* const (&Names)[N], E& Out)
	{
		if (!S) return false;
		for (int32 i = 0; i < N; ++i) { if (FCStringAnsi::Strcmp(S, Names[i]) == 0) { Out = static_cast<E>(i); return true; } }
		return false;
	}
}

const char* HtsGraph::Name(EStructure V) { return GStructureNames[static_cast<int32>(V)]; }
const char* HtsGraph::Name(EJunctionKind V) { return GKindNames[static_cast<int32>(V)]; }
const char* HtsGraph::Name(EControl V) { return GControlNames[static_cast<int32>(V)]; }
const char* HtsGraph::Name(EConnectorKind V) { return GConnectorNames[static_cast<int32>(V)]; }
const char* HtsGraph::Name(EConflictKind V) { return GConflictNames[static_cast<int32>(V)]; }
const char* HtsGraph::Name(EPlaceKind V) { return GPlaceNames[static_cast<int32>(V)]; }
bool HtsGraph::FromName(const char* S, EStructure& Out) { return LookupName(S, GStructureNames, Out); }
bool HtsGraph::FromName(const char* S, EJunctionKind& Out) { return LookupName(S, GKindNames, Out); }
bool HtsGraph::FromName(const char* S, EControl& Out) { return LookupName(S, GControlNames, Out); }
bool HtsGraph::FromName(const char* S, EConnectorKind& Out) { return LookupName(S, GConnectorNames, Out); }
bool HtsGraph::FromName(const char* S, EConflictKind& Out) { return LookupName(S, GConflictNames, Out); }
bool HtsGraph::FromName(const char* S, EPlaceKind& Out) { return LookupName(S, GPlaceNames, Out); }

using namespace HtsGraph;

int32 FHtsRoadGraph::FindRoadByUid(int32 Uid) const
{
	for (int32 i = 0; i < Roads.Num(); ++i) { if (Roads[i].Uid == Uid) return i; }
	return INDEX_NONE;
}

FString FHtsRoadGraphStats::ToString() const
{
	return FString::Printf(TEXT("%d roads (%d without a strip skipped, %d closed to vehicles left out), %d stations, %.1f km of road, %.1f lane-km; %d junctions (%d from the network, %d joints made, %d dead ends, %d free road ends, %d arms dropped), %d connectors (straight %d, left %d, right %d, u-turn %d, merge %d, diverge %d) with %d conflicts, %d arm pairs; %d places (%d passing, %d turn areas), %d narrow roads without a place within 500 m; %d components (%d to spawn on, %.1f km); %.1f s (stations %.1f, junctions %.1f, places %.1f, other %.1f)"),
		Roads, RoadsSkipped, RoadsClosed, Stations, RoadKm, LaneKm, Junctions, JunctionsFromNet, JointsMade, DeadEnds, FreeEnds, ArmsDropped, Connectors, ConnectorsByKind[0], ConnectorsByKind[1], ConnectorsByKind[2], ConnectorsByKind[3], ConnectorsByKind[4], ConnectorsByKind[5], Conflicts, ArmPairs,
		Places, PlacesByKind[0], PlacesByKind[6], NarrowRoadsWithoutPlace, Components, SpawnComponents, SpawnKm, SecondsTotal, SecondsStations, SecondsJunctions, SecondsPlaces, SecondsMisc);
}

// ============================================================================================================================================================ lanes
int32 FHtsRoadGraphBuilder::LaneCount(const FHtsGraphRoad& R, int32 End, bool bArrival)
{
	const bool bForward = (End == 1) == bArrival;           // arriving at the end of a road or leaving from its start: the lanes of increasing s
	return bForward ? R.LanesFwd : R.LanesBwd;
}

void FHtsRoadGraphBuilder::LanePoint(const FHtsGraphRoad& R, int32 End, int32 Lane, bool bArrival, FVector3d& OutP, FVector2d& OutDir)
{
	const int32 M = End == 0 ? 0 : R.Stations() - 1;
	const bool bForward = (End == 1) == bArrival;
	const FVector2d T = Dir(R.Hdg[M]);
	const FVector2d Left = LeftOf(T);
	const int32 Lanes = FMath::Max(1, bForward ? R.LanesFwd : R.LanesBwd);
	const double Ln = static_cast<double>(FMath::Clamp(Lane, 0, Lanes - 1));
	// the lanes span d = -hw .. +hw, packed from the left edge, all of one width: the forward lanes first (lane 0 next to the left edge), then the backward lanes (lane 0 next to the right edge)
	const double Hw = R.Hw[M];
	const double Lw = 2.0 * Hw / FMath::Max(1, R.LanesFwd + R.LanesBwd);
	const double D = bForward ? Hw - (Ln + 0.5) * Lw : -Hw + (Ln + 0.5) * Lw;
	OutDir = bForward ? T : -T;
	const double Crown = FHtsRoadClasses::Get(R.Cls).Crown;
	OutP = FVector3d(R.X[M] + Left.X * D, R.Y[M] + Left.Y * D, R.Z[M] - Crown * FMath::Min(FMath::Abs(D), Hw));
}

FVector3d FHtsRoadGraphBuilder::BezierAt(const double B[12], double T) { return HtsRoadGraphMath::Bezier(B, T); }

double FHtsRoadGraphBuilder::OutlineMinWidth(const TArray<FVector2d>& Outline)
{
	const int32 N = Outline.Num();
	if (N < 3) return 0.0;
	double Best = 1e30;
	for (int32 i = 0; i < N; ++i)
	{
		const FVector2d E = Outline[(i + 1) % N] - Outline[i];
		const double L = E.Size();
		if (L < 1e-6) continue;
		const FVector2d Nrm(-E.Y / L, E.X / L);
		double Lo = 1e30, Hi = -1e30;
		for (const FVector2d& P : Outline) { const double D = FVector2d::DotProduct(P - Outline[i], Nrm); Lo = FMath::Min(Lo, D); Hi = FMath::Max(Hi, D); }
		Best = FMath::Min(Best, Hi - Lo);
	}
	return Best > 1e29 ? 0.0 : Best;
}

// ============================================================================================================================================================ one road: stations
namespace
{
	constexpr double MinHwM = 0.25;             // the limits of the file (the reader of the traffic plugin refuses values outside them)
	constexpr double MaxCurvature = 5.0;
	constexpr double MaxGrade = 1.5;
	constexpr double MinConnectorLenM = 0.01;

	/** The structure kind of a road of the prepared network (the flags decide; the text says which kind of deck). */
	EStructure StructureOf(const FHtsRoad& R)
	{
		if (R.bTunnel) return EStructure::Tunnel;
		if (R.Structure == TEXT("ford")) return EStructure::Ford;                // a causeway: the road lies on the ground, no deck
		if (R.Structure == TEXT("culvert") && !R.bBridge) return EStructure::None;   // a culvert: no deck, the road is unchanged
		if (R.bBridge || !R.Structure.IsEmpty())
		{
			if (R.Structure == TEXT("viaduct")) return EStructure::Viaduct;
			if (R.Structure == TEXT("river")) return EStructure::River;
			return EStructure::Bridge;                                   // "osm", "water" (a deck over a lake)
		}
		return EStructure::None;
	}

	/** One-way direction of a road along its stored points (0 two-way). A divided road is one road for both carriageways of OpenStreetMap, so it is always two-way here. */
	int32 OneWayOf(const FHtsRoad& R) { return R.bDual ? 0 : FMath::Clamp(static_cast<int32>(R.OneWayDir), -1, 1); }

	void LaneCounts(const FHtsRoad& R, int32& Fwd, int32& Bwd)
	{
		const int32 OneWay = OneWayOf(R);
		if (OneWay != 0)
		{
			// a one-way road has its lanes in the direction of travel only; the lanes tag of OpenStreetMap then counts the lanes of that direction (at most three)
			const int32 N = FCString::Atoi(*R.Lanes);
			const int32 Lanes = N >= 2 ? FMath::Min(N, 3) : 1;
			Fwd = OneWay > 0 ? Lanes : 0;
			Bwd = OneWay > 0 ? 0 : Lanes;
			return;
		}
		int32 Per = 1;
		if (R.bDual) Per = 2;                                            // the 14 m carriageways of divided roads
		else { const int32 N = FCString::Atoi(*R.Lanes); if (N >= 4) Per = N / 2; }
		Fwd = Per; Bwd = Per;
	}

	struct FLaneLine
	{
		TArray<FVector2d> P;
		TArray<double> Z;
	};

	/** Ground along the straight line of sight between two points: blocked when the carved ground is higher than the line. */
	bool TerrainClear(const FHtsHeightField& Ground, const FVector2d& A, double Az, const FVector2d& B, double Bz, double StepM)
	{
		const double Len = FVector2d::Distance(A, B);
		const int32 M = FMath::Max(1, FMath::CeilToInt(Len / StepM));
		for (int32 q = 1; q < M; ++q)
		{
			const double T = static_cast<double>(q) / M;
			if (Ground.At(A.X + (B.X - A.X) * T, A.Y + (B.Y - A.Y) * T) > Az + (Bz - Az) * T) return false;
		}
		return true;
	}

	/** Inside a tunnel the walls are the occluders: the line of sight must stay inside the tube (the lane points between the two ends stay within CorridorHalf of the line). */
	bool CorridorClear(const FLaneLine& Lane, int32 K, int32 J, double CorridorHalf)
	{
		const int32 Lo = FMath::Min(K, J), Hi = FMath::Max(K, J);
		const FVector2d A = Lane.P[K], B = Lane.P[J];
		for (int32 m = Lo + 1; m < Hi; ++m) { if (PointSegment(Lane.P[m], A, B) > CorridorHalf) return false; }
		return true;
	}

	/** How far a lane line can be seen from station K, looking along the line (Dir +1 or -1 in the order of its stations; S = distance along it): eye above the lane, object on it, over the carved ground and the line's own crests. MaxD is the longest look. */
	double SightOnLine(const TArray<double>& S, const FLaneLine& Lane, int32 K, int32 Dir, double MaxD, double CorridorHalf, bool bCorridor, const FHtsRoadGraphOptions& O, const FHtsHeightField* Ground)
	{
		const int32 N = S.Num();
		const double S0 = S[K];
		if (MaxD <= 1e-9) return 0.0;
		const double Ez = Lane.Z[K] + O.EyeM;
		const FVector2d E = Lane.P[K];
		double MaxSlope = -1e30, Seen = 0.0;
		bool bBlocked = false;
		for (int32 J = K + Dir; J >= 0 && J < N; J += Dir)
		{
			const double D = FMath::Abs(S[J] - S0);
			if (D > MaxD + 1e-9) break;
			if (D < 0.05) continue;                                                  // a point on top of the eye (a connector of no length) has no slope
			const double SlopeSurface = (Lane.Z[J] - Ez) / D;
			const double SlopeObject = (Lane.Z[J] + O.ObjectM - Ez) / D;
			bool bVisible = SlopeObject >= MaxSlope - 1e-9;                          // the road surface between the two points (a crest) does not hide the object
			if (bVisible && D > 5.0)
			{
				if (bCorridor) bVisible = CorridorClear(Lane, K, J, CorridorHalf);
				else if (Ground && Ground->IsValid()) bVisible = TerrainClear(*Ground, E, Ez, Lane.P[J], Lane.Z[J] + O.ObjectM, O.SightChordStepM);
			}
			if (!bVisible) { bBlocked = true; break; }
			Seen = D;
			MaxSlope = FMath::Max(MaxSlope, SlopeSurface);
		}
		return bBlocked ? Seen : MaxD;
	}

	/**
	 * The same look as SightOnLine (Dir +1, K to the end of the line) for the long looks of the pass through the junctions, about 100 points each. Phase 1: the first point the line's own crests hide (cheap). Phase 2: the first point
	 * the ground hides. Along one ray from the eye the ground hides a point when the running maximum of the elevation angle of the samples before it (every SightChordStepM) is above the slope to the point, so the profile of
	 * one ray serves every point whose lateral offset from it is at most SightGroupLateralM + SightGroupAngle * distance; a point further off starts a new ray. The answer is the distance of the point before the first hidden one.
	 */
	double SightOnLineFast(const TArray<double>& S, const FLaneLine& Lane, int32 K, double MaxD, const FHtsRoadGraphOptions& O, const FHtsHeightField* Ground)
	{
		const int32 N = S.Num();
		const double S0 = S[K];
		if (MaxD <= 1e-9) return 0.0;
		const double Ez = Lane.Z[K] + O.EyeM;
		const FVector2d E = Lane.P[K];
		// phase 1
		int32 JLim = K, FirstHidden = -1;
		double MaxSlope = -1e30;
		for (int32 J = K + 1; J < N; ++J)
		{
			const double D = S[J] - S0;
			if (D > MaxD + 1e-9) break;
			JLim = J;
			if (D < 0.05) continue;
			if ((Lane.Z[J] + O.ObjectM - Ez) / D < MaxSlope - 1e-9) { FirstHidden = J; break; }
			MaxSlope = FMath::Max(MaxSlope, (Lane.Z[J] - Ez) / D);
		}
		// phase 2
		if (Ground && Ground->IsValid())
		{
			const int32 Last = FirstHidden >= 0 ? FirstHidden - 1 : JLim;
			const double Step = O.SightChordStepM;
			TArray<double> Prof;                                               // Prof[q - 1]: the largest elevation angle of the ground samples 1..q (at q * Step) along the current ray
			FVector2d U = FVector2d::ZeroVector;
			bool bRay = false;
			for (int32 J = K + 1; J <= Last; ++J)
			{
				const double D = S[J] - S0;
				if (D <= 5.0) continue;
				const FVector2d V = Lane.P[J] - E;
				const double L = V.Size();
				if (L < 1e-6) continue;
				if (!bRay || FMath::Abs(V.X * U.Y - V.Y * U.X) > O.SightGroupLateralM + O.SightGroupAngle * L || FVector2d::DotProduct(V, U) <= 0.0) { U = V / L; Prof.Reset(); bRay = true; }
				const int32 Need = FMath::CeilToInt(L / Step) - 1;                  // the samples nearer than the point
				while (Prof.Num() < Need)
				{
					const int32 q = Prof.Num() + 1;
					const double R = q * Step;
					const double A = (Ground->At(E.X + U.X * R, E.Y + U.Y * R) - Ez) / R;
					Prof.Add(q == 1 ? A : FMath::Max(Prof.Last(), A));
				}
				if (Need >= 1 && Prof[Need - 1] > (Lane.Z[J] + O.ObjectM - Ez) / L) { FirstHidden = J; break; }
			}
		}
		if (FirstHidden < 0) return MaxD;
		return FirstHidden - 1 > K ? FMath::Max(0.0, S[FirstHidden - 1] - S0) : 0.0;
	}

	/** How far the road can be seen from station K along its lane (Dir +1 forward, -1 backward), up to the end of the road. bToEnd: nothing hid the road up to its end and the end lies within the sight cap, so the look can go on through the junction there. */
	double SightAlong(const FHtsGraphRoad& G, const FLaneLine& Lane, int32 K, int32 Dir, double CorridorHalf, bool bCorridor, const FHtsRoadGraphOptions& O, const FHtsHeightField* Ground, bool& bToEnd)
	{
		const double ToEnd = Dir > 0 ? G.S.Last() - G.S[K] : G.S[K];
		const double MaxD = FMath::Min(O.SightCapM, ToEnd);
		const double V = SightOnLine(G.S, Lane, K, Dir, MaxD, CorridorHalf, bCorridor, O, Ground);
		bToEnd = ToEnd < O.SightCapM - 1e-9 && V >= MaxD - 1e-9;
		return V;
	}

	/** Beside one edge of a road: how wide the ground a vehicle can stand on is, and what lies beyond it (open ground, a rock cut, a drop with its height). */
	void SampleSide(const FHtsHeightField& Ground, const FVector2d& Outer, const FVector2d& Out, double ZVergeLevel, double ZRoad, const FHtsRoadGraphOptions& O, double& OutExtra, EBeyond& OutBeyond, double& OutDrop)
	{
		double Extra = 0.0, Prev = ZVergeLevel;
		for (double Off = 0.5; Off <= O.VergeScanM + 1e-9; Off += 0.5)
		{
			const double G = Ground.At(Outer.X + Out.X * Off, Outer.Y + Out.Y * Off);
			if (FMath::Abs(G - ZVergeLevel) > O.VergeBandM || FMath::Abs(G - Prev) / 0.5 > O.VergeSlope) break;
			Extra = Off;
			Prev = G;
		}
		double Rise = -1e30, Fall = -1e30;
		for (double Off = Extra + 0.5; Off <= Extra + 10.0 + 1e-9; Off += 0.5)
		{
			const double G = Ground.At(Outer.X + Out.X * Off, Outer.Y + Out.Y * Off);
			if (Off <= Extra + 4.0 + 1e-9) Rise = FMath::Max(Rise, G - ZRoad);
			Fall = FMath::Max(Fall, ZRoad - G);
		}
		OutExtra = Extra;
		OutBeyond = EBeyond::Open;
		OutDrop = 0.0;
		const bool bCut = Rise >= O.CutRiseM, bDrop = Fall >= O.DropFallM;
		if (bCut && (!bDrop || Rise >= Fall)) OutBeyond = EBeyond::Cut;
		else if (bDrop) { OutBeyond = EBeyond::Drop; OutDrop = FMath::Min(Fall, 60.0); }
	}

	/** What the sight pass after the junctions needs of a road: its two lane lines (centre of lane 0 of each direction) and the stations from which the look along a lane reached the end of the road. */
	struct FRoadAux
	{
		FLaneLine Fwd, Bwd;
		TArray<uint8> ToEndF, ToEndB;
		double Corridor = 1.0;
		bool bTunnel = false;
	};

	/** The stations of one road, from its strip. Graph stations are placed along the strip's centre line by an equal share of "how many stations this stretch wants" (a bend wants more), so the spacing is never above StepM and never below about half of what the bend asks. */
	void BuildStations(const FHtsStrip& St, const FHtsRoad& R, const FHtsRoadGraphOptions& O, const FHtsHeightField* Ground, FHtsGraphRoad& G, FRoadAux& Aux)
	{
		const int32 Ns = St.P.Num(), Nc = St.Lat.Num();
		TArray<double> Cs;
		Cs.SetNumUninitialized(Ns);
		Cs[0] = 0.0;
		for (int32 i = 1; i < Ns; ++i) Cs[i] = Cs[i - 1] + FVector2d::Distance(HtsXy(St.P[i]), HtsXy(St.P[i - 1]));
		const double L = Cs.Last();
		// curvature at the strip stations: the formula of the strip's fold guard (positive: turning right)
		TArray<double> K;
		K.Init(0.0, Ns);
		if (Ns >= 3)
		{
			TArray<double> Kap;
			Kap.SetNumUninitialized(Ns - 1);
			for (int32 i = 0; i + 1 < Ns; ++i)
			{
				const double Cr = St.T[i].X * St.T[i + 1].Y - St.T[i].Y * St.T[i + 1].X;
				const double Dt = St.T[i].X * St.T[i + 1].X + St.T[i].Y * St.T[i + 1].Y;
				const double SegL = FMath::Max(FVector2d::Distance(HtsXy(St.P[i + 1]), HtsXy(St.P[i])), 0.05);
				Kap[i] = FMath::Atan2(Cr, Dt) / SegL;
			}
			for (int32 i = 1; i + 1 < Ns; ++i) K[i] = 0.5 * (Kap[i - 1] + Kap[i]);
			K[0] = Kap[0];
			K[Ns - 1] = Kap[Ns - 2];
		}
		// the edges of the carriageway and of the strip as built (the fold guard pulls the inside of a tight bend in)
		TArray<double> StEdgeL, StEdgeR, StOuterL, StOuterR;
		StEdgeL.SetNumUninitialized(Ns); StEdgeR.SetNumUninitialized(Ns); StOuterL.SetNumUninitialized(Ns); StOuterR.SetNumUninitialized(Ns);
		for (int32 i = 0; i < Ns; ++i)
		{
			const FVector2d C = HtsXy(St.P[i]);
			StEdgeL[i] = FVector2d::Distance(HtsXy(St.Vert(i, 1)), C);
			StEdgeR[i] = FVector2d::Distance(HtsXy(St.Vert(i, Nc - 2)), C);
			StOuterL[i] = FVector2d::Distance(HtsXy(St.Vert(i, 0)), C);
			StOuterR[i] = FVector2d::Distance(HtsXy(St.Vert(i, Nc - 1)), C);
		}
		// a sharp joint (two strip ends that meet without a pad, FHtsStrip::SetEndTangent): the end rows are turned towards the bisector over the last metres while the centre line runs on to the
		// corner. Lanes along those rows met on the miter line, and the path between them was a few centimetres long for a turn of up to 120 degrees (D82: a bus pivoted 117 degrees in 0.3 s; 390 such
		// paths on the rb13 map, acceptance T25). The road stops where its rows turn away from the strip's own tangents (at most MiterTrimMaxM, at least MiterKeepM of road left): the connector
		// turns the corner over that stretch, on the strips' surface.
		int32 I0 = 0, I1 = Ns - 1;
		if (O.bTrimMiteredEnds && Ns >= 3)
		{
			constexpr double MiterMinDeg = 15.0, MiterDoneDeg = 2.0, MiterTrimMaxM = 6.0, MiterKeepM = 4.0;
			TArray<FVector2d> Natural;
			HtsStripMath::Tangents(St.P, Natural);
			auto RowOff = [&](int32 i) { return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2d::DotProduct(Natural[i], St.T[i]), -1.0, 1.0))); };
			if (RowOff(Ns - 1) >= MiterMinDeg) { int32 i = Ns - 1; while (i > 1 && RowOff(i) >= MiterDoneDeg && L - Cs[i - 1] <= MiterTrimMaxM) --i; I1 = i; }
			if (RowOff(0) >= MiterMinDeg) { int32 i = 0; while (i + 1 < I1 && RowOff(i) >= MiterDoneDeg && Cs[i + 1] <= MiterTrimMaxM) ++i; I0 = i; }
			if (Cs[I1] - Cs[I0] < FMath::Min(MiterKeepM, 0.5 * L)) { I0 = 0; I1 = Ns - 1; }           // (a short road keeps its whole length)
		}
		const double S0 = Cs[I0], S1 = Cs[I1];
		G.TrimStart = S0; G.TrimEnd = L - S1;
		// how many stations each stretch wants
		TArray<double> H, Uc;
		H.SetNumUninitialized(Ns); Uc.SetNumUninitialized(Ns);
		for (int32 i = 0; i < Ns; ++i) H[i] = FMath::Clamp(O.BendStepFactor / FMath::Max(FMath::Abs(K[i]), 1e-4), O.MinStepM, O.StepM);
		Uc[0] = 0.0;
		for (int32 i = 0; i + 1 < Ns; ++i) Uc[i + 1] = Uc[i] + (Cs[i + 1] - Cs[i]) / (0.5 * (H[i] + H[i + 1]));
		const double U0 = Uc[I0], U = Uc[I1] - U0;
		const int32 Nst = FMath::Max(1, FMath::CeilToInt(U - 1e-9));
		const int32 Count = Nst + 1;
		G.S.SetNumUninitialized(Count); G.X.SetNumUninitialized(Count); G.Y.SetNumUninitialized(Count); G.Z.SetNumUninitialized(Count);
		G.Hdg.SetNumUninitialized(Count); G.Curv.SetNumUninitialized(Count); G.Grade.SetNumUninitialized(Count);
		G.Hw.SetNumUninitialized(Count); G.El.SetNumUninitialized(Count); G.Er.SetNumUninitialized(Count); G.Vl.SetNumUninitialized(Count); G.Vr.SetNumUninitialized(Count);
		G.Dl.Init(0.0, Count); G.Dr.Init(0.0, Count); G.Sf.Init(0.0, Count); G.Sb.Init(0.0, Count);
		G.Bl.Init(0, Count); G.Br.Init(0, Count);
		TArray<double> EdgeL, EdgeR;                                     // edge of the carriageway (the lanes) at every graph station, as built
		EdgeL.SetNumUninitialized(Count); EdgeR.SetNumUninitialized(Count);
		int32 Seg = I0;
		for (int32 k = 0; k < Count; ++k)
		{
			double T;
			if (k == Count - 1) { Seg = I1 - 1; T = 1.0; }
			else if (k == 0) { Seg = I0; T = 0.0; }
			else
			{
				const double Target = U0 + U * k / Nst;
				while (Seg + 1 < I1 && Uc[Seg + 1] < Target) ++Seg;
				T = FMath::Clamp((Target - Uc[Seg]) / FMath::Max(Uc[Seg + 1] - Uc[Seg], 1e-12), 0.0, 1.0);
			}
			const FVector3d P = St.P[Seg] + (St.P[Seg + 1] - St.P[Seg]) * T;
			FVector2d Tg = St.T[Seg] * (1.0 - T) + St.T[Seg + 1] * T;
			const double Tn = Tg.Size();
			Tg = Tn > 1e-9 ? Tg / Tn : St.T[Seg];
			G.S[k] = (k == Count - 1 ? S1 : Cs[Seg] + (Cs[Seg + 1] - Cs[Seg]) * T) - S0;
			G.X[k] = P.X; G.Y[k] = P.Y; G.Z[k] = P.Z;
			G.Hdg[k] = FMath::Atan2(Tg.Y, Tg.X);
			G.Curv[k] = FMath::Clamp(K[Seg] + (K[Seg + 1] - K[Seg]) * T, -MaxCurvature, MaxCurvature);
			EdgeL[k] = StEdgeL[Seg] + (StEdgeL[Seg + 1] - StEdgeL[Seg]) * T;
			EdgeR[k] = StEdgeR[Seg] + (StEdgeR[Seg + 1] - StEdgeR[Seg]) * T;
			G.El[k] = StOuterL[Seg] + (StOuterL[Seg + 1] - StOuterL[Seg]) * T;           // the drivable surface reaches to the outer edge of the strip (the paved shoulder)
			G.Er[k] = StOuterR[Seg] + (StOuterR[Seg + 1] - StOuterR[Seg]) * T;
			G.Hw[k] = FMath::Max(MinHwM, FMath::Min(EdgeL[k], EdgeR[k]));                // the lanes are symmetric about the centre line: where a tight bend pulls the inside edge in, the narrower side rules (a mesh that pinches shut keeps 25 cm: nothing drives there)
			if (G.El[k] < G.Hw[k]) G.El[k] = G.Hw[k];
			if (G.Er[k] < G.Hw[k]) G.Er[k] = G.Hw[k];
		}
		G.S[0] = 0.0;
		// grade over 6 m (the strip's height profile)
		auto ZAtS = [&](double s) -> double
		{
			if (s <= 0.0) return St.P[0].Z;
			if (s >= L) return St.P.Last().Z;
			int32 Lo = 0, Hi = Ns - 1;
			while (Hi - Lo > 1) { const int32 M = (Lo + Hi) / 2; if (Cs[M] <= s) Lo = M; else Hi = M; }
			return St.P[Lo].Z + (St.P[Hi].Z - St.P[Lo].Z) * ((s - Cs[Lo]) / FMath::Max(Cs[Hi] - Cs[Lo], 1e-12));
		};
		for (int32 k = 0; k < Count; ++k)
		{
			const double Smin = FMath::Max(0.0, S0 + G.S[k] - 3.0), Smax = FMath::Min(L, S0 + G.S[k] + 3.0);
			G.Grade[k] = Smax - Smin > 1e-6 ? FMath::Clamp((ZAtS(Smax) - ZAtS(Smin)) / (Smax - Smin), -MaxGrade, MaxGrade) : 0.0;
		}
		// verge, what lies beyond it, the lane lines for the sight distances
		const bool bDeck = G.IsDeck();
		const bool bTunnel = G.Structure == EStructure::Tunnel;
		const double Crown = St.Crown, Hw = St.Hw, Half = St.Half;
		FLaneLine Fwd, Bwd;
		Fwd.P.SetNumUninitialized(Count); Fwd.Z.SetNumUninitialized(Count); Bwd.P.SetNumUninitialized(Count); Bwd.Z.SetNumUninitialized(Count);
		const bool bGround = Ground && Ground->IsValid();
		for (int32 k = 0; k < Count; ++k)
		{
			const FVector2d C(G.X[k], G.Y[k]);
			const FVector2d Tg = Dir(G.Hdg[k]);
			const FVector2d Left = LeftOf(Tg);
			double Vg[2] = { 0.0, 0.0 };
			EBeyond Bg[2] = { EBeyond::Open, EBeyond::Open };
			double Dg[2] = { 0.0, 0.0 };
			if (bDeck) { Bg[0] = EBeyond::Wall; Bg[1] = EBeyond::Wall; }                                    // a deck has its rails, a tunnel its walls: no verge beyond the shoulder
			else if (bGround)
			{
				const double ZVerge = G.Z[k] - O.SinkM;
				for (int32 Side = 0; Side < 2; ++Side)
				{
					const FVector2d Out = Side == 0 ? Left : -Left;
					const FVector2d Outer = C + Out * (Side == 0 ? G.El[k] : G.Er[k]);
					double Extra = 0.0, Drop = 0.0;
					EBeyond B = EBeyond::Open;
					SampleSide(*Ground, Outer, Out, ZVerge, G.Z[k], O, Extra, B, Drop);
					Vg[Side] = Extra;
					Bg[Side] = B; Dg[Side] = Drop;
				}
			}
			G.Vl[k] = Vg[0]; G.Vr[k] = Vg[1];
			G.Bl[k] = static_cast<uint8>(Bg[0]); G.Br[k] = static_cast<uint8>(Bg[1]);
			G.Dl[k] = Dg[0]; G.Dr[k] = Dg[1];
			const double Lw = 2.0 * G.Hw[k] / FMath::Max(1, G.LanesFwd + G.LanesBwd);
			const double Df = G.Hw[k] - 0.5 * Lw, Db = -G.Hw[k] + 0.5 * Lw;                // centre of lane 0 of each direction
			Fwd.P[k] = C + Left * Df; Fwd.Z[k] = G.Z[k] - Crown * FMath::Min(FMath::Abs(Df), Hw);
			Bwd.P[k] = C + Left * Db; Bwd.Z[k] = G.Z[k] - Crown * FMath::Min(FMath::Abs(Db), Hw);
		}
		Aux.ToEndF.Init(0, Count); Aux.ToEndB.Init(0, Count);
		Aux.bTunnel = bTunnel;
		Aux.Fwd = Fwd; Aux.Bwd = Bwd;
		if (O.bSight)
		{
			const double Corridor = FMath::Max(Half - 0.3, 1.0);
			Aux.Corridor = Corridor;
			for (int32 k = 0; k < Count; ++k)
			{
				bool bEnd = false;
				G.Sf[k] = SightAlong(G, Fwd, k, +1, Corridor, bTunnel, O, Ground, bEnd); Aux.ToEndF[k] = bEnd ? 1 : 0;
				G.Sb[k] = SightAlong(G, Bwd, k, -1, Corridor, bTunnel, O, Ground, bEnd); Aux.ToEndB[k] = bEnd ? 1 : 0;
			}
		}
	}

	/** Mean absolute grade over the length of the road. */
	double MeanAbsGrade(const FHtsGraphRoad& G)
	{
		const int32 N = G.S.Num();
		if (N < 2) return 0.0;
		double Sum = 0.0;
		for (int32 k = 0; k + 1 < N; ++k) Sum += 0.5 * (FMath::Abs(G.Grade[k]) + FMath::Abs(G.Grade[k + 1])) * (G.S[k + 1] - G.S[k]);
		return Sum / FMath::Max(G.S.Last(), 1e-6);
	}
}

// ============================================================================================================================================================ junctions
namespace
{
	struct FEndPos { int32 Road; int32 End; FVector2d Pos; };

	uint64 EndKey(int32 Road, int32 End) { return (static_cast<uint64>(Road) << 1) | static_cast<uint64>(End); }

	FIntPoint CellOf(const FVector2d& P, double Size) { return FIntPoint(FMath::FloorToInt(P.X / Size), FMath::FloorToInt(P.Y / Size)); }

	double HullArea(const TArray<FVector2d>& P)
	{
		double A = 0.0;
		for (int32 i = 0; i < P.Num(); ++i) { const FVector2d &a = P[i], &b = P[(i + 1) % P.Num()]; A += a.X * b.Y - b.X * a.Y; }
		return 0.5 * A;
	}

	bool InsideOrNear(const TArray<FVector2d>& Poly, const FVector2d& Q, double Tol)
	{
		if (Poly.Num() < 3) return false;
		bool bIn = false;
		double Best = 1e30;
		for (int32 a = 0, b = Poly.Num() - 1; a < Poly.Num(); b = a++)
		{
			if ((Poly[a].Y > Q.Y) != (Poly[b].Y > Q.Y) && Q.X < (Poly[b].X - Poly[a].X) * (Q.Y - Poly[a].Y) / (Poly[b].Y - Poly[a].Y) + Poly[a].X) bIn = !bIn;
			Best = FMath::Min(Best, PointSegment(Q, Poly[a], Poly[b]));
		}
		return bIn || Best <= Tol;
	}

	double PadZAt(const FHtsPadHull& H, double X, double Y)
	{
		if (H.GridNx < 2 || H.GridNy < 2) return H.Z;
		const double Fx = FMath::Clamp((X - H.GridX0) / H.GridStep, 0.0, H.GridNx - 1.000001), Fy = FMath::Clamp((Y - H.GridY0) / H.GridStep, 0.0, H.GridNy - 1.000001);
		const int32 I = static_cast<int32>(Fx), J = static_cast<int32>(Fy);
		const double Tx = Fx - I, Ty = Fy - J;
		const double A = H.GridZ[J * H.GridNx + I] * (1.0 - Tx) + H.GridZ[J * H.GridNx + I + 1] * Tx, B = H.GridZ[(J + 1) * H.GridNx + I] * (1.0 - Tx) + H.GridZ[(J + 1) * H.GridNx + I + 1] * Tx;
		return A * (1.0 - Ty) + B * Ty;
	}

	/** T when two arms lie opposite each other and the third leaves at a wide angle to both, Y otherwise (a fork); four arms X; five or more N. */
	EJunctionKind ClassifyJunction(const TArray<FHtsGraphArm>& Arms, bool bRoundabout)
	{
		const int32 N = Arms.Num();
		if (bRoundabout && N >= 3) return EJunctionKind::Roundabout;
		if (N <= 1) return EJunctionKind::DeadEnd;
		if (N == 2) return EJunctionKind::Joint;
		if (N == 3)
		{
			// the angle between two arms as seen from the junction (the headings into it differ by the same angle): 0 when they leave on the same side, pi when they are opposite
			auto Angle = [&](int32 a, int32 b) { return FMath::Abs(WrapPi(Arms[a].Hdg - Arms[b].Hdg)); };
			for (int32 a = 0; a < 3; ++a)
			{
				const int32 b = (a + 1) % 3, c = (a + 2) % 3;
				if (Angle(a, b) >= FMath::DegreesToRadians(155.0) && Angle(c, a) >= FMath::DegreesToRadians(50.0) && Angle(c, b) >= FMath::DegreesToRadians(50.0)) return EJunctionKind::T;
			}
			return EJunctionKind::Y;
		}
		return N == 4 ? EJunctionKind::X : EJunctionKind::N;
	}
}

// ============================================================================================================================================================ connectors
namespace
{
	/** A connector from arrival lane `La` of arm `A` to departure lane `Lb` of arm `B` (the ends of the cubic Bezier lie on the lane centres of the two end rows, the inner control points on the pad's surface). */
	void MakeConnector(const FHtsRoadGraph& Graph, const FHtsGraphJunction& J, int32 JIndex, int32 Ia, int32 Ib, int32 La, int32 Lb, EConnectorKind Kind, const FHtsPadHull* Hull, double PadWidthM, const FHtsRoadGraphOptions& O, FHtsGraphConnector& C)
	{
		const FHtsGraphArm &A = J.Arms[Ia], &B = J.Arms[Ib];
		const FHtsGraphRoad &Ra = Graph.Roads[A.Road], &Rb = Graph.Roads[B.Road];
		FVector3d P0, P3;
		FVector2d D0, D3;
		FHtsRoadGraphBuilder::LanePoint(Ra, A.End, La, true, P0, D0);
		FHtsRoadGraphBuilder::LanePoint(Rb, B.End, Lb, false, P3, D3);
		const double Chord = FVector2d::Distance(FVector2d(P0.X, P0.Y), FVector2d(P3.X, P3.Y));
		const double Theta = FMath::Abs(WrapPi(FMath::Atan2(D3.Y, D3.X) - FMath::Atan2(D0.Y, D0.X)));
		double Handle = Chord * (1.0 / 3.0 + (1.0 / 3.0) * Theta / PI);
		if (Kind == EConnectorKind::UTurn) Handle = FMath::Clamp(0.35 * FMath::Max(PadWidthM, Chord), 0.667 * Chord, 12.0);
		double Handle0 = Handle, Handle3 = Handle;
		if (O.HairpinChordGrade > 0.0 && Kind != EConnectorKind::UTurn && Chord > 0.5 && Theta > FMath::DegreesToRadians(O.HairpinTurnDeg) && FMath::Abs(P3.Z - P0.Z) > O.HairpinChordGrade * Chord)
		{
			// the two arms of a switchback leave the node side by side at heights that part with every metre: the chord between their mouths is a few metres long and climbs the whole difference (a lane drive stopped at one: 3.6 m of rise
			// over 5 m of chord, the cliff between the legs), while the road itself goes through the node. The handles reach for the node, the cubic loops round it (game 882, 3488: 8 m long, 46 %, becomes 25 m, 17 %)
			const FVector2d Cn(J.X, J.Y), Q0(P0.X, P0.Y), Q3(P3.X, P3.Y);
			Handle0 = FMath::Max(Handle, FMath::Min(1.2 * FVector2d::DotProduct(Cn - Q0, D0), O.HairpinHandleMaxM));
			Handle3 = FMath::Max(Handle, FMath::Min(1.2 * FVector2d::DotProduct(Q3 - Cn, D3), O.HairpinHandleMaxM));
		}
		C.J = JIndex;
		C.FromRoad = A.Road; C.FromEnd = A.End; C.FromLane = La;
		C.ToRoad = B.Road; C.ToEnd = B.End; C.ToLane = Lb;
		C.Kind = Kind;
		C.Rank = A.Rank;
		const FVector2d P1 = FVector2d(P0.X, P0.Y) + D0 * Handle0, P2 = FVector2d(P3.X, P3.Y) - D3 * Handle3;
		// heights of the inner control points: the curve follows the junction surface (a pad's height grid, else a straight ramp between the two end rows)
		double Z1, Z2;
		{
			// the z of the two inner control points: the cubic is fitted (least squares over nine samples) to the pad surface under the path, or to a ramp between the two end rows where the pad has no height grid
			const double Pl[12] = { P0.X, P0.Y, 0.0, P1.X, P1.Y, 0.0, P2.X, P2.Y, 0.0, P3.X, P3.Y, 0.0 };
			// (a path whose two mouths lie off the pad - the corner of two roads that meet beside it, D82 - runs on the strips: the pad's grid clamped at its edge says nothing about it)
			const bool bOnPad = Hull && Hull->GridNx >= 2 && (InsideOrNear(Hull->Pts, FVector2d(P0.X, P0.Y), 1.0) || InsideOrNear(Hull->Pts, FVector2d(P3.X, P3.Y), 1.0));
			double A11 = 0.0, A12 = 0.0, A22 = 0.0, B1 = 0.0, B2 = 0.0;
			for (int32 q = 1; q <= 9; ++q)
			{
				const double T = 0.1 * q, U = 1.0 - T;
				const double B0w = U * U * U, B1w = 3.0 * U * U * T, B2w = 3.0 * U * T * T, B3w = T * T * T;
				const FVector3d Q = HtsRoadGraphMath::Bezier(Pl, T);
				const bool bPadUnder = bOnPad || (Hull && Hull->GridNx >= 2 && InsideOrNear(Hull->Pts, FVector2d(Q.X, Q.Y), 0.0));      // (off-pad mouths: the pad where the path crosses it, rb14 T01h)
				const double Zs = bPadUnder ? PadZAt(*Hull, Q.X, Q.Y) : P0.Z + (P3.Z - P0.Z) * T;
				const double Res = Zs - B0w * P0.Z - B3w * P3.Z;
				A11 += B1w * B1w; A12 += B1w * B2w; A22 += B2w * B2w; B1 += B1w * Res; B2 += B2w * Res;
			}
			const double Det = A11 * A22 - A12 * A12;
			if (FMath::Abs(Det) > 1e-9) { Z1 = (B1 * A22 - B2 * A12) / Det; Z2 = (A11 * B2 - A12 * B1) / Det; }
			else { Z1 = P0.Z + (P3.Z - P0.Z) / 3.0; Z2 = P0.Z + 2.0 * (P3.Z - P0.Z) / 3.0; }
		}
		const double Bz[12] = { P0.X, P0.Y, P0.Z, P1.X, P1.Y, Z1, P2.X, P2.Y, Z2, P3.X, P3.Y, P3.Z };
		for (int32 i = 0; i < 12; ++i) C.Bez[i] = Bz[i];
		// the length, and the speed the bend allows: the turning over a window of TurnWindowM (the length of a vehicle) at the sharpest place, not the Bezier's curvature at one point (the ends of the cubic peak much tighter than any vehicle drives)
		{
			const int32 Ns = FMath::Max(8, O.ConnectorSamples);
			TArray<double> Sd, Hd;
			Sd.SetNumUninitialized(Ns + 1); Hd.SetNumUninitialized(Ns + 1);
			double Len = 0.0, LenXY = 0.0;                                           // the length (3D, as written) and the length in plan (the bend is a matter of the plan)
			FVector3d Prev = HtsRoadGraphMath::Bezier(C.Bez, 0.0);
			Sd[0] = 0.0;
			for (int32 i = 0; i <= Ns; ++i)
			{
				const double T = static_cast<double>(i) / Ns;
				const FVector3d Q = HtsRoadGraphMath::Bezier(C.Bez, T);
				if (i) { Len += FVector3d::Distance(Q, Prev); LenXY += FVector2d::Distance(FVector2d(Q.X, Q.Y), FVector2d(Prev.X, Prev.Y)); Sd[i] = LenXY; }
				Prev = Q;
				FVector2d D1, D2;
				HtsRoadGraphMath::BezierDerivs(C.Bez, T, D1, D2);
				Hd[i] = FMath::Atan2(D1.Y, D1.X);
			}
			C.Len = FMath::Max(Len, MinConnectorLenM);
			double MaxK = 0.0;
			if (Sd[Ns] >= O.TurnMinPathM)                                            // (a connector of no length has no bend)
			{
				TArray<double> Un;                                                   // the turning along the path, summed (an S-shaped path turns twice, it does not turn back to where it started)
				Un.SetNumUninitialized(Ns + 1);
				Un[0] = 0.0;
				for (int32 i = 1; i <= Ns; ++i) Un[i] = Un[i - 1] + FMath::Abs(WrapPi(Hd[i] - Hd[i - 1]));
				const double Window = FMath::Min(O.TurnWindowM, Sd[Ns]);
				int32 W = 0;
				auto UnAt = [&](double Sx)
				{
					while (W + 1 < Ns && Sd[W + 1] < Sx) ++W;
					const double Den = Sd[W + 1] - Sd[W];
					return Un[W] + (Un[W + 1] - Un[W]) * (Den > 1e-9 ? FMath::Clamp((Sx - Sd[W]) / Den, 0.0, 1.0) : 0.0);
				};
				for (int32 i = 0; i <= Ns; ++i)
				{
					const double S1 = Sd[i] + Window;
					if (S1 > Sd[Ns] + 1e-9) break;
					MaxK = FMath::Max(MaxK, FMath::Abs(UnAt(S1) - Un[i]) / Window);
				}
				W = 0;
				MaxK = FMath::Max(MaxK, FMath::Abs(Un[Ns] - UnAt(Sd[Ns] - Window)) / Window);   // the window that ends where the path ends
			}
			const double Vroads = FMath::Min(Ra.SpeedKmh, Rb.SpeedKmh);
			double V = Vroads;
			if (MaxK > 1e-6) V = FMath::Min(Vroads, 3.6 * FMath::Sqrt(O.LateralAccel / MaxK));
			if (Kind == EConnectorKind::UTurn) V = FMath::Min(V, O.UTurnMaxKmh);
			C.VmaxKmh = FMath::Max(V, FMath::Min(O.MinTurnKmh, Vroads));
		}
	}
}

// ============================================================================================================================================================ the builder
namespace
{
	struct FLaneLink { int32 From, To; };

	/** The lane pairs a movement uses. Lane 0 is the lane next to the edge on the driver's left: a left turn goes from lane 0 to lane 0, a right turn from the innermost lane to the innermost lane, straight on lane by lane. */
	void LanePairs(EConnectorKind Kind, int32 La, int32 Lb, TArray<FLaneLink, TInlineAllocator<4>>& Out)
	{
		Out.Reset();
		switch (Kind)
		{
		case EConnectorKind::Left: Out.Add({ 0, 0 }); break;
		case EConnectorKind::Right: case EConnectorKind::UTurn: Out.Add({ La - 1, Lb - 1 }); break;
		default:
			for (int32 k = 0; k < La; ++k) Out.Add({ k, FMath::Min(k, Lb - 1) });
			break;
		}
	}
}

// ============================================================================================================================================================ sight through the junctions
namespace
{
	/** The turn of a connector: the heading change between its first and its last tangent. */
	double ConnectorTurn(const FHtsGraphConnector& C)
	{
		const double H0 = FMath::Atan2(C.Bez[4] - C.Bez[1], C.Bez[3] - C.Bez[0]), H1 = FMath::Atan2(C.Bez[10] - C.Bez[7], C.Bez[9] - C.Bez[6]);
		return FMath::Abs(WrapPi(H1 - H0));
	}

	/** For every road end (graph road * 2 + end) the connector a driver looking straight ahead follows through the junction: of the connectors that start in arrival lane 0, U-turns left out, the one that turns least (the first of equals); where lane 0 has none (the arm of a divided road that only turns right), of the connectors of the other lanes. -1 where there is none (dead end, free end). */
	void ContinuationTable(const FHtsRoadGraph& G, TArray<int32>& Cont)
	{
		Cont.Init(-1, G.Roads.Num() * 2);
		TArray<double> Best;
		Best.Init(1e30, G.Roads.Num() * 2);
		TArray<uint8> Tier;                                                      // 0: the connector starts in lane 0, 1: in another lane
		Tier.Init(2, G.Roads.Num() * 2);
		for (int32 c = 0; c < G.Connectors.Num(); ++c)
		{
			const FHtsGraphConnector& C = G.Connectors[c];
			if (C.Kind == EConnectorKind::UTurn) continue;
			const int32 Slot = C.FromRoad * 2 + C.FromEnd;
			const uint8 T0 = C.FromLane == 0 ? 0 : 1;
			const double T = ConnectorTurn(C);
			if (T0 < Tier[Slot] || (T0 == Tier[Slot] && T < Best[Slot] - 1e-9)) { Tier[Slot] = T0; Best[Slot] = T; Cont[Slot] = c; }
		}
	}

	/**
	 * The sight of the last stations of a road used to stop at the end of the road. A driver looks on through the junction: the line of sight of every station from which the road was seen to its end (and the end lies within the cap) is
	 * continued along the straightest connector of arrival lane 0 and onto the road it leads to, and on through the next junction, up to the sight cap, with the same eye, object, carved ground and crest rules. Tunnels keep the end of the tube.
	 */
	void ExtendSight(FHtsRoadGraph& G, const TArray<FRoadAux>& Aux, const FHtsRoadGraphOptions& O, const FHtsHeightField* Ground, EParallelForFlags Flags, int32& OutExtended)
	{
		const int32 NG = G.Roads.Num();
		TArray<int32> Cont;
		ContinuationTable(G, Cont);
		TArray<int32> Counts;
		Counts.Init(0, NG * 2);
		ParallelFor(NG * 2, [&](int32 Slot)
		{
			const int32 g = Slot / 2, e = Slot % 2;
			FHtsGraphRoad& R = G.Roads[g];
			const FRoadAux& A = Aux[g];
			if (A.bTunnel || Cont[Slot] < 0) return;
			const TArray<uint8>& Flag = e == 1 ? A.ToEndF : A.ToEndB;
			const int32 N = R.Stations();
			bool bAny = false;
			for (int32 k = 0; k < N && !bAny; ++k) bAny = Flag[k] != 0;
			if (!bAny) return;
			const FLaneLine& Own = e == 1 ? A.Fwd : A.Bwd;
			// the stations of this road within the cap of the end, in the order of travel
			TArray<int32> Idx;
			if (e == 1) { int32 i0 = N - 1; while (i0 > 0 && R.S.Last() - R.S[i0 - 1] <= O.SightCapM) --i0; for (int32 i = i0; i < N; ++i) Idx.Add(i); }
			else { int32 i1 = 0; while (i1 + 1 < N && R.S[i1 + 1] <= O.SightCapM) ++i1; for (int32 i = i1; i >= 0; --i) Idx.Add(i); }
			TArray<double> S;
			FLaneLine L;
			for (const int32 i : Idx) { S.Add(FMath::Abs(R.S[i] - R.S[Idx[0]])); L.P.Add(Own.P[i]); L.Z.Add(Own.Z[i]); }
			const double OwnLen = S.Last();
			double Acc = OwnLen;
			FVector2d PrevP = L.P.Last();
			int32 CurG = g, CurE = e;
			for (int32 Hop = 0; Hop < O.SightHops && Acc - OwnLen < O.SightCapM; ++Hop)
			{
				const int32 CI = Cont[CurG * 2 + CurE];
				if (CI < 0) break;
				const FHtsGraphConnector& C = G.Connectors[CI];
				const int32 Ns = FMath::Max(2, FMath::CeilToInt(C.Len / 2.5));
				for (int32 q = 1; q <= Ns; ++q)
				{
					const FVector3d Q = HtsRoadGraphMath::Bezier(C.Bez, static_cast<double>(q) / Ns);
					const FVector2d P(Q.X, Q.Y);
					Acc += FVector2d::Distance(PrevP, P);
					PrevP = P;
					S.Add(Acc); L.P.Add(P); L.Z.Add(Q.Z);
				}
				const int32 NextG = C.ToRoad, NextE = C.ToEnd;
				const FHtsGraphRoad& Rn = G.Roads[NextG];
				const FLaneLine& NL = NextE == 0 ? Aux[NextG].Fwd : Aux[NextG].Bwd;
				const int32 Nn = Rn.Stations();
				int32 m = 1;                                                         // station 0 of the order of travel lies where the connector ends
				for (; m < Nn && Acc - OwnLen < O.SightCapM; ++m)
				{
					const int32 si = NextE == 0 ? m : Nn - 1 - m;
					Acc += FVector2d::Distance(PrevP, NL.P[si]);
					PrevP = NL.P[si];
					S.Add(Acc); L.P.Add(NL.P[si]); L.Z.Add(NL.Z[si]);
				}
				if (m < Nn) break;                                                   // the cap was reached inside this road
				CurG = NextG; CurE = 1 - NextE;
			}
			for (int32 m = 0; m < Idx.Num(); ++m)
			{
				const int32 k = Idx[m];
				if (!Flag[k]) continue;
				const double MaxD = FMath::Min(O.SightCapM, S.Last() - S[m]);
				const double V = SightOnLineFast(S, L, m, MaxD, O, Ground);
				if (e == 1) R.Sf[k] = V; else R.Sb[k] = V;
				++Counts[Slot];
			}
		}, Flags);
		OutExtended = 0;
		for (const int32 C : Counts) OutExtended += C;
	}
}

bool FHtsRoadGraphBuilder::Build(const FHtsRoadGraphInputs& In, FHtsRoadGraph& Out, FHtsRoadGraphStats& Stats)
{
	const double T0 = FPlatformTime::Seconds();
	Out = FHtsRoadGraph();
	Stats = FHtsRoadGraphStats();
	if (!In.Net || !In.Strips || In.Strips->Strips.Num() != In.Net->Roads.Num())
	{
		UE_LOG(LogHtsWorldGen, Error, TEXT("road graph: no network or no strips of it (%d strips for %d roads)"), In.Strips ? In.Strips->Strips.Num() : -1, In.Net ? In.Net->Roads.Num() : -1);
		return false;
	}
	const FHtsRoadNetwork& Net = *In.Net;
	const TArray<FHtsStrip>& Strips = In.Strips->Strips;
	const FHtsRoadGraphOptions& O = In.Options;
	const int32 NR = Net.Roads.Num();
	Out.Region = In.Region; Out.Run = In.Run; Out.DriveSide = TEXT("left");
	Out.BorderMin = In.Geo.LandscapeCornerM(); Out.BorderMax = In.Geo.LandscapeCornerM() + In.Geo.LandscapeExtentM();
	const EParallelForFlags Flags = O.bSingleThread ? EParallelForFlags::ForceSingleThread : EParallelForFlags::None;

	// ---------------------------------------------------------------------------------------------------------------- roads and stations
	TArray<int32> NetToGraph;
	NetToGraph.Init(-1, NR);
	for (int32 i = 0; i < NR; ++i)
	{
		const FHtsStrip& St = Strips[i];
		if (St.P.Num() < 2 || St.Lat.Num() < 4 || St.V.Num() != St.P.Num() * St.Lat.Num()) { ++Stats.RoadsSkipped; continue; }
		if (Net.Roads[i].Access & HtsRoadAccess::Closed) { ++Stats.RoadsClosed; continue; }      // closed to vehicles (a made link too steep to climb): no lanes, no traffic, no route
		NetToGraph[i] = Out.Roads.Num();
		FHtsGraphRoad& G = Out.Roads.AddDefaulted_GetRef();
		const FHtsRoad& R = Net.Roads[i];
		G.Uid = R.Uid; G.Ref = R.Ref; G.Name = R.Name; G.Cls = R.Cls; G.Width = 2.0 * St.Hw;
		G.Structure = StructureOf(R); G.bDual = R.bDual; G.bRoundabout = R.bRoundabout; G.OneWay = OneWayOf(R); G.Access = R.Access;
		LaneCounts(R, G.LanesFwd, G.LanesBwd);
		if (G.OneWay != 0) ++Stats.OneWayRoads;
		if (R.MaxKmh > 0) ++Stats.RoadsWithSpeedLimit;
		if (R.Access != 0) ++Stats.RoadsWithAccess;
		G.NetIndex = i;
	}
	const int32 NG = Out.Roads.Num();
	TArray<FRoadAux> Aux;
	Aux.SetNum(NG);
	ParallelFor(NG, [&](int32 g) { const int32 I = Out.Roads[g].NetIndex; BuildStations(Strips[I], Net.Roads[I], O, In.Ground, Out.Roads[g], Aux[g]); }, Flags);
	for (FHtsGraphRoad& G : Out.Roads)
	{
		double SumHw = 0.0;
		for (double H : G.Hw) SumHw += H;
		G.Width = 2.0 * SumHw / FMath::Max(1, G.Hw.Num());
		// the lane speed limit: by class and by how steep the road is on the whole; decks and tunnels are capped
		const bool bHill = MeanAbsGrade(G) > O.HillGrade;
		const int32 C = FMath::Clamp(G.Cls, 0, 5);
		double V = bHill ? O.HillKmh[C] : O.PlainKmh[C];
		const int32 Posted = Net.Roads[G.NetIndex].MaxKmh;                  // the limit of the data replaces the class value (decks and tunnels are still capped below)
		if (Posted > 0) V = FMath::Clamp(static_cast<double>(Posted), O.MinLimitKmh, O.MaxLimitKmh);
		if (G.Structure == EStructure::Tunnel) V = FMath::Min(V, O.TunnelCapKmh);
		else if (G.IsDeck()) V = FMath::Min(V, O.BridgeCapKmh);
		G.SpeedKmh = V;
		Stats.Stations += G.Stations();
		Stats.RoadKm += G.Length() / 1000.0;
		Stats.LaneKm += (G.LanesFwd + G.LanesBwd) * G.Length() / 1000.0;
		Stats.LaneStations += static_cast<int64>(G.Stations()) * (G.LanesFwd + G.LanesBwd);
	}
	Stats.Roads = NG;
	Stats.SecondsStations = FPlatformTime::Seconds() - T0;
	const double T1 = FPlatformTime::Seconds();

	// ---------------------------------------------------------------------------------------------------------------- junctions: the network's records, then the road ends that no record names
	TArray<FEndPos> Ends;                                                // every end of every graph road
	TMap<FIntPoint, TArray<int32>> EndGrid;
	TArray<int32> EndOf;                                                 // (graph road * 2 + end) -> index in Ends
	EndOf.Init(-1, NG * 2);
	for (int32 g = 0; g < NG; ++g)
	{
		const FHtsGraphRoad& R = Out.Roads[g];
		for (int32 e = 0; e < 2; ++e)
		{
			const FHtsStrip& St = Strips[R.NetIndex];
			FEndPos P; P.Road = g; P.End = e; P.Pos = HtsXy(e == 0 ? St.P[0] : St.P.Last());          // where the strip ends (a road left off before a mitered joint still meets the other road there)
			EndOf[g * 2 + e] = Ends.Num();
			EndGrid.FindOrAdd(CellOf(P.Pos, 8.0)).Add(Ends.Num());
			Ends.Add(P);
		}
	}
	TArray<int32> EndJunction;                                           // junction of an end, -1 none yet
	EndJunction.Init(-1, Ends.Num());
	TArray<TArray<int32>> OrigArmUids;                                   // sorted uids of the network arms of a junction made from a record (to find its pad)
	auto NewJunction = [&]() -> FHtsGraphJunction& { OrigArmUids.AddDefaulted(); return Out.Junctions.AddDefaulted_GetRef(); };
	const TArray<double>& CutStart = In.Strips->CutStart;
	const TArray<double>& CutEnd = In.Strips->CutEnd;

	// 1. the network's junction records: the arms the mesher takes into the pad (an arm whose road end stops far from the centre is not part of it)
	for (int32 ji = 0; ji < Net.Junctions.Num(); ++ji)
	{
		const FHtsJunction& NJ = Net.Junctions[ji];
		TArray<int32> Arms;
		TArray<int32> Uids;
		for (const FHtsJunctionArm& A : NJ.Arms)
		{
			Uids.Add(A.Uid);
			const int32 Ri = Net.FindRoad(A.Uid);
			if (Ri == INDEX_NONE || NetToGraph[Ri] < 0) { ++Stats.ArmsDropped; continue; }
			const int32 End = A.Side == 0 ? 0 : 1;
			const int32 Ei = EndOf[NetToGraph[Ri] * 2 + End];
			if (EndJunction[Ei] >= 0) continue;
			const double Extra = End == 0 ? CutStart[Ri] : CutEnd[Ri];
			const double Reach = FVector2d::Distance(Ends[Ei].Pos, FVector2d(NJ.X, NJ.Y));
			if (Reach > FMath::Min(54.0, NJ.R + 8.0 + Extra)) { ++Stats.ArmsDropped; continue; }
			Arms.Add(Ei);
		}
		if (Arms.Num() < 2) continue;                                    // one arm left: a free end (the mesher builds no pad for it either)
		Uids.Sort();
		const int32 Jn = Out.Junctions.Num();
		FHtsGraphJunction& J = NewJunction();
		OrigArmUids.Last() = Uids;
		J.NetJunction = ji;
		J.X = NJ.X; J.Y = NJ.Y; J.Z = NJ.Z; J.R = NJ.R;
		for (int32 Ei : Arms) { EndJunction[Ei] = Jn; FHtsGraphArm Arm; Arm.Road = Ends[Ei].Road; Arm.End = Ends[Ei].End; J.Arms.Add(Arm); }
	}
	Stats.JunctionsFromNet = Out.Junctions.Num();
	// 2. road ends that lie inside the pad of a record without being named by it (the mesher paves them too): the nearest junction takes them
	{
		TMap<FIntPoint, TArray<int32>> JGrid;
		for (int32 j = 0; j < Out.Junctions.Num(); ++j) JGrid.FindOrAdd(CellOf(FVector2d(Out.Junctions[j].X, Out.Junctions[j].Y), 16.0)).Add(j);
		for (int32 Ei = 0; Ei < Ends.Num(); ++Ei)
		{
			if (EndJunction[Ei] >= 0) continue;
			const FIntPoint C = CellOf(Ends[Ei].Pos, 16.0);
			int32 Best = -1; double BestD = 1e30;
			for (int32 dx = -3; dx <= 3; ++dx) for (int32 dy = -3; dy <= 3; ++dy)
			{
				const TArray<int32>* L = JGrid.Find(FIntPoint(C.X + dx, C.Y + dy));
				if (!L) continue;
				for (int32 j : *L)
				{
					const FHtsGraphJunction& J = Out.Junctions[j];
					const double D = FVector2d::Distance(Ends[Ei].Pos, FVector2d(J.X, J.Y));
					if (D <= J.R + 1.0 && (D < BestD - 1e-9 || (FMath::Abs(D - BestD) <= 1e-9 && j < Best))) { Best = j; BestD = D; }
				}
			}
			if (Best >= 0) { EndJunction[Ei] = Best; FHtsGraphArm Arm; Arm.Road = Ends[Ei].Road; Arm.End = Ends[Ei].End; Out.Junctions[Best].Arms.Add(Arm); }
		}
	}
	// 3. road ends that meet within 1.5 m with no record: a joint (two ends: the strips meet end to end), or an unlisted junction
	{
		TArray<int32> Free;
		for (int32 Ei = 0; Ei < Ends.Num(); ++Ei) { if (EndJunction[Ei] < 0) Free.Add(Ei); }
		TArray<int32> Parent;
		Parent.SetNum(Ends.Num());
		for (int32 i = 0; i < Ends.Num(); ++i) Parent[i] = i;
		auto Find = [&](int32 x) { while (Parent[x] != x) { Parent[x] = Parent[Parent[x]]; x = Parent[x]; } return x; };
		for (int32 Ei : Free)
		{
			const FIntPoint C = CellOf(Ends[Ei].Pos, 8.0);
			for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
			{
				const TArray<int32>* L = EndGrid.Find(FIntPoint(C.X + dx, C.Y + dy));
				if (!L) continue;
				for (int32 Ej : *L)
				{
					if (Ej == Ei || EndJunction[Ej] >= 0 || Ends[Ej].Road == Ends[Ei].Road) continue;
					if (FVector2d::Distance(Ends[Ei].Pos, Ends[Ej].Pos) <= 1.5) { const int32 A = Find(Ei), B = Find(Ej); if (A != B) Parent[FMath::Max(A, B)] = FMath::Min(A, B); }
				}
			}
		}
		TMap<int32, TArray<int32>> Groups;
		TArray<int32> GroupOrder;
		for (int32 Ei : Free)
		{
			const int32 Rt = Find(Ei);
			if (!Groups.Contains(Rt)) GroupOrder.Add(Rt);
			Groups.FindOrAdd(Rt).Add(Ei);
		}
		GroupOrder.Sort();
		for (int32 Rt : GroupOrder)
		{
			const TArray<int32>& Members = Groups[Rt];
			if (Members.Num() < 2) continue;
			const int32 Jn = Out.Junctions.Num();
			FHtsGraphJunction& J = NewJunction();
			FVector2d Mid = FVector2d::ZeroVector;
			double Zs = 0.0;
			for (int32 Ei : Members)
			{
				EndJunction[Ei] = Jn;
				FHtsGraphArm Arm; Arm.Road = Ends[Ei].Road; Arm.End = Ends[Ei].End; J.Arms.Add(Arm);
				const FHtsGraphRoad& R = Out.Roads[Ends[Ei].Road];
				Mid += Ends[Ei].Pos; Zs += R.Z[Ends[Ei].End == 0 ? 0 : R.Stations() - 1];
				OrigArmUids.Last().Add(R.Uid);
			}
			OrigArmUids.Last().Sort();
			J.X = Mid.X / Members.Num(); J.Y = Mid.Y / Members.Num(); J.Z = Zs / Members.Num(); J.R = 2.0;
			++Stats.JointsMade;
		}
	}
	// 4. free ends: a dead end with its turning area where the mesher built one (a pad with one arm), else a free end
	TMap<int32, TArray<int32>> HullsOfUid;
	const TArray<FHtsPadHull> NoHulls;
	const TArray<FHtsPadHull>& Hulls = In.Hulls ? *In.Hulls : NoHulls;
	for (int32 h = 0; h < Hulls.Num(); ++h) { for (int32 Uid : Hulls[h].ArmUids) HullsOfUid.FindOrAdd(Uid).AddUnique(h); }
	TSet<int32> ClosedUids;                                               // (the turning area where an open road meets a closed one is a pad of two arms, one of them closed)
	for (const FHtsRoad& Rd : Net.Roads) { if (Rd.Access & HtsRoadAccess::Closed) ClosedUids.Add(Rd.Uid); }
	TArray<int32> HullOfJunction;                                         // junction -> hull index (-1 none)
	HullOfJunction.Init(-1, Out.Junctions.Num());
	for (int32 Ei = 0; Ei < Ends.Num(); ++Ei)
	{
		if (EndJunction[Ei] >= 0) continue;
		const FHtsGraphRoad& R = Out.Roads[Ends[Ei].Road];
		int32 BestHull = -1; double BestD = 1e30;
		if (const TArray<int32>* L = HullsOfUid.Find(R.Uid))
		{
			for (int32 h : *L)
			{
				const FHtsPadHull& H = Hulls[h];
				int32 OpenArms = 0;
				for (int32 Uid : H.ArmUids) OpenArms += ClosedUids.Contains(Uid) ? 0 : 1;
				if (OpenArms != 1) continue;
				if (!InsideOrNear(H.Pts, Ends[Ei].Pos, 4.0)) continue;
				FVector2d Cn = FVector2d::ZeroVector;
				for (const FVector2d& P : H.Pts) Cn += P;
				Cn /= FMath::Max(1, H.Pts.Num());
				const double D = FVector2d::Distance(Cn, Ends[Ei].Pos);
				if (D < BestD) { BestD = D; BestHull = h; }
			}
		}
		const bool bBorder = Ends[Ei].Pos.X <= Out.BorderMin + 3.0 || Ends[Ei].Pos.Y <= Out.BorderMin + 3.0 || Ends[Ei].Pos.X >= Out.BorderMax - 3.0 || Ends[Ei].Pos.Y >= Out.BorderMax - 3.0;
		if (BestHull < 0 || bBorder) { ++Stats.FreeEnds; continue; }
		const FHtsPadHull& H = Hulls[BestHull];
		const int32 Jn = Out.Junctions.Num();
		FHtsGraphJunction& J = NewJunction();
		HullOfJunction.Add(BestHull);
		J.Hull = BestHull;
		FVector2d Cn = FVector2d::ZeroVector;
		for (const FVector2d& P : H.Pts) Cn += P;
		Cn /= FMath::Max(1, H.Pts.Num());
		double Rad = 0.0;
		for (const FVector2d& P : H.Pts) Rad = FMath::Max(Rad, FVector2d::Distance(P, Cn));
		J.X = Cn.X; J.Y = Cn.Y; J.Z = R.Z[Ends[Ei].End == 0 ? 0 : R.Stations() - 1]; J.R = Rad;
		J.Outline = H.Pts;
		EndJunction[Ei] = Jn;
		FHtsGraphArm Arm; Arm.Road = Ends[Ei].Road; Arm.End = Ends[Ei].End; J.Arms.Add(Arm);
		OrigArmUids.Last().Add(R.Uid);
		++Stats.DeadEnds;
	}
	// 5. the pad of every junction made from a record or a joint: the hull with the same arm roads that lies on it
	for (int32 j = 0; j < Out.Junctions.Num(); ++j)
	{
		FHtsGraphJunction& J = Out.Junctions[j];
		if (J.Outline.Num() > 0 || OrigArmUids[j].Num() == 0) continue;
		const TArray<int32>* L = HullsOfUid.Find(OrigArmUids[j][0]);
		if (!L) continue;
		int32 Best = -1; double BestD = 1e30;
		for (int32 h : *L)
		{
			const FHtsPadHull& H = Hulls[h];
			TArray<int32> Sorted = H.ArmUids;
			Sorted.Sort();
			if (Sorted != OrigArmUids[j]) continue;
			if (!InsideOrNear(H.Pts, FVector2d(J.X, J.Y), 6.0)) continue;
			FVector2d Cn = FVector2d::ZeroVector;
			for (const FVector2d& P : H.Pts) Cn += P;
			Cn /= FMath::Max(1, H.Pts.Num());
			const double D = FVector2d::Distance(Cn, FVector2d(J.X, J.Y));
			if (D < BestD) { BestD = D; Best = h; }
		}
		if (Best >= 0) { HullOfJunction[j] = Best; J.Hull = Best; J.Outline = Hulls[Best].Pts; }
	}
	// outlines run the same way round (negative shoelace area in x east / y south: counter-clockwise on a map with north up)
	for (FHtsGraphJunction& J : Out.Junctions) { if (J.Outline.Num() >= 3 && HullArea(J.Outline) > 0.0) Algo::Reverse(J.Outline); }

	// arms: heading into the junction, width, stop line, rank and control; the junction's kind
	for (int32 j = 0; j < Out.Junctions.Num(); ++j)
	{
		FHtsGraphJunction& J = Out.Junctions[j];
		int32 BestCls = 99;
		TArray<int32> Classes;
		bool bRound = false;
		for (FHtsGraphArm& A : J.Arms)
		{
			const FHtsGraphRoad& R = Out.Roads[A.Road];
			const int32 M = A.End == 0 ? 0 : R.Stations() - 1;
			A.Width = 2.0 * R.Hw[M];
			A.Hdg = A.End == 1 ? R.Hdg[M] : WrapPi(R.Hdg[M] + PI);
			BestCls = FMath::Min(BestCls, R.Cls);
			Classes.AddUnique(R.Cls);
			bRound |= R.bRoundabout;
		}
		Classes.Sort();
		const int32 N = J.Arms.Num();
		for (FHtsGraphArm& A : J.Arms)
		{
			A.Rank = Classes.IndexOfByKey(Out.Roads[A.Road].Cls);
			A.Control = (N >= 3 && A.Rank > 0) ? EControl::GiveWay : EControl::Priority;          // a joining road gives way (Reg 15); equal ranks share (the vehicle from the right goes first, Reg 9)
		}
		J.Kind = ClassifyJunction(J.Arms, bRound);
		J.Control = N >= 3 ? EControl::Priority : EControl::None;
		J.Signal = -1;
		for (const FHtsGraphArm& A : J.Arms) { Out.Roads[A.Road].FromJ = A.End == 0 ? j : Out.Roads[A.Road].FromJ; Out.Roads[A.Road].ToJ = A.End == 1 ? j : Out.Roads[A.Road].ToJ; }
		Stats.JunctionsByKind[static_cast<int32>(J.Kind)]++;
	}
	Stats.Junctions = Out.Junctions.Num();
	HtsRoadGraphControls::AttachToJunctions(In, Out, Stats);                 // signals, stop and give-way nodes: the junction and its arm (before the connectors: the rank of an arm that gives way goes into them)

	// ---------------------------------------------------------------------------------------------------------------- connectors
	{
		const int32 NJ = Out.Junctions.Num();
		TArray<TArray<FHtsGraphConnector>> PerJ;
		PerJ.SetNum(NJ);
		ParallelFor(NJ, [&](int32 j)
		{
			const FHtsGraphJunction& J = Out.Junctions[j];
			const FHtsPadHull* Hull = HullOfJunction[j] >= 0 ? &Hulls[HullOfJunction[j]] : nullptr;
			const int32 N = J.Arms.Num();
			const double PadW = J.Kind == EJunctionKind::DeadEnd ? 2.0 * J.R : FHtsRoadGraphBuilder::OutlineMinWidth(J.Outline);
			TArray<FHtsGraphConnector>& L = PerJ[j];
			TArray<FLaneLink, TInlineAllocator<4>> Pairs;
			for (int32 a = 0; a < N; ++a)
			{
				const FHtsGraphArm& A = J.Arms[a];
				const int32 La = FHtsRoadGraphBuilder::LaneCount(Out.Roads[A.Road], A.End, true);
				if (La <= 0) continue;
				for (int32 b = 0; b < N; ++b)
				{
					if (a == b) continue;
					const FHtsGraphArm& B = J.Arms[b];
					const int32 Lb = FHtsRoadGraphBuilder::LaneCount(Out.Roads[B.Road], B.End, false);
					if (Lb <= 0) continue;
					const double Theta = WrapPi(WrapPi(B.Hdg + PI) - A.Hdg);          // the turn: heading out along arm b minus heading in along arm a (positive: to the right)
					const double Abs = FMath::Abs(Theta);
					EConnectorKind Kind;
					if (Abs <= FMath::DegreesToRadians(O.StraightDeg)) Kind = EConnectorKind::Straight;
					else if (Abs <= FMath::DegreesToRadians(O.ShallowDeg)) Kind = N >= 3 ? (A.Rank <= B.Rank ? EConnectorKind::Diverge : EConnectorKind::Merge) : EConnectorKind::Straight;
					else Kind = Theta > 0.0 ? EConnectorKind::Right : EConnectorKind::Left;
					LanePairs(Kind, La, Lb, Pairs);
					for (const FLaneLink& P : Pairs) MakeConnector(Out, J, j, a, b, P.From, P.To, Kind, Hull, PadW, O, L.AddDefaulted_GetRef());
				}
			}
			// turning round: at a dead end (the turning area is the junction) and on a pad wide enough for a vehicle to swing round
			if (J.Kind == EJunctionKind::DeadEnd || PadW >= O.UTurnPadM)
			{
				for (int32 a = 0; a < N; ++a)
				{
					const FHtsGraphArm& A = J.Arms[a];
					const int32 La = FHtsRoadGraphBuilder::LaneCount(Out.Roads[A.Road], A.End, true), Lb = FHtsRoadGraphBuilder::LaneCount(Out.Roads[A.Road], A.End, false);
					if (La <= 0 || Lb <= 0) continue;
					MakeConnector(Out, J, j, a, a, La - 1, Lb - 1, EConnectorKind::UTurn, Hull, PadW, O, L.AddDefaulted_GetRef());
				}
			}
		}, Flags);
		for (int32 j = 0; j < NJ; ++j)
		{
			FHtsGraphJunction& J = Out.Junctions[j];
			J.FirstConnector = Out.Connectors.Num();
			J.NumConnectors = PerJ[j].Num();
			for (FHtsGraphConnector& C : PerJ[j]) { Stats.ConnectorsByKind[static_cast<int32>(C.Kind)]++; Out.Connectors.Add(MoveTemp(C)); }
			const int32 N = J.Arms.Num();
			int32 Pairs = 0;
			for (int32 a = 0; a < N; ++a) for (int32 b = 0; b < N; ++b) { if (a != b && FHtsRoadGraphBuilder::LaneCount(Out.Roads[J.Arms[a].Road], J.Arms[a].End, true) > 0 && FHtsRoadGraphBuilder::LaneCount(Out.Roads[J.Arms[b].Road], J.Arms[b].End, false) > 0) ++Pairs; }
			Stats.ArmPairs += Pairs;
		}
		Stats.Connectors = Out.Connectors.Num();
		HtsRoadGraphControls::BuildSignals(In, Out, Stats);                  // the phases list connectors, so the plans are made once the connectors exist

		// conflicts: where two paths of one junction cross, join or part
		ParallelFor(NJ, [&](int32 j)
		{
			const FHtsGraphJunction& J = Out.Junctions[j];
			const int32 C0 = J.FirstConnector, Nc = J.NumConnectors;
			if (Nc < 2) return;
			TArray<FPolyline> Poly;
			Poly.SetNum(Nc);
			TArray<FBox2D> Box;
			Box.SetNum(Nc);
			for (int32 i = 0; i < Nc; ++i)
			{
				Poly[i].Build(Out.Connectors[C0 + i].Bez, O.ConnectorSamples);
				Box[i] = FBox2D(Poly[i].P);
			}
			auto Add = [&](int32 p, int32 q, double Sp, double Sq, EConflictKind Kind)
			{
				FHtsGraphConflict A; A.Other = C0 + q; A.S = Sp; A.So = Sq; A.Kind = Kind;
				FHtsGraphConflict B; B.Other = C0 + p; B.S = Sq; B.So = Sp; B.Kind = Kind;
				Out.Connectors[C0 + p].Conflicts.Add(A);
				Out.Connectors[C0 + q].Conflicts.Add(B);
			};
			for (int32 p = 0; p < Nc; ++p) for (int32 q = p + 1; q < Nc; ++q)
			{
				const FHtsGraphConnector &Cp = Out.Connectors[C0 + p], &Cq = Out.Connectors[C0 + q];
				if (!Box[p].ExpandBy(O.ConflictSepM).Intersect(Box[q])) continue;
				const bool bSameFrom = Cp.FromRoad == Cq.FromRoad && Cp.FromEnd == Cq.FromEnd && Cp.FromLane == Cq.FromLane;
				const bool bSameTo = Cp.ToRoad == Cq.ToRoad && Cp.ToEnd == Cq.ToEnd && Cp.ToLane == Cq.ToLane;
				const FPolyline &Lp = Poly[p], &Lq = Poly[q];
				const double ZoneM = 1.0;
				// zones another conflict of the pair covers, so a crossing inside is not listed again: next to a shared start (up to Diverge..), next to a shared end (from Merge.. on), along a stretch the two run together (Shared)
				double DivergeSp = -1.0, DivergeSq = -1.0, MergeSp = 1e30, MergeSq = 1e30;
				FOverlap Shared;
				if (bSameFrom)
				{
					// they leave the same lane: the paths part where they are more than a vehicle width apart
					int32 Ip = Lp.P.Num() - 1, Iq = Lq.P.Num() - 1;
					for (int32 i = 0; i < Lp.P.Num(); ++i) { if (PointPolyline(Lp.P[i], Lq) > O.ConflictSepM) { Ip = i; break; } }
					for (int32 i = 0; i < Lq.P.Num(); ++i) { if (PointPolyline(Lq.P[i], Lp) > O.ConflictSepM) { Iq = i; break; } }
					DivergeSp = Lp.S[Ip]; DivergeSq = Lq.S[Iq];
					Add(p, q, DivergeSp, DivergeSq, EConflictKind::Diverge);
				}
				if (bSameTo)
				{
					// they enter the same lane: the paths join where they come within a vehicle width of each other
					int32 Ip = 0, Iq = 0;
					for (int32 i = Lp.P.Num() - 1; i >= 0; --i) { if (PointPolyline(Lp.P[i], Lq) > O.ConflictSepM) { Ip = FMath::Min(i + 1, Lp.P.Num() - 1); break; } }
					for (int32 i = Lq.P.Num() - 1; i >= 0; --i) { if (PointPolyline(Lq.P[i], Lp) > O.ConflictSepM) { Iq = FMath::Min(i + 1, Lq.P.Num() - 1); break; } }
					MergeSp = Lp.S[Ip]; MergeSq = Lq.S[Iq];
					Add(p, q, MergeSp, MergeSq, EConflictKind::Merge);
				}
				if (!bSameFrom && !bSameTo)
				{
					// two paths that share no lane but run along each other the same way (arms close together in a crowded pad): the stretch is a shared space, listed as a merge where it starts
					Shared = SameWayOverlap(Lp, Lq, 0.5);
					if (Shared.Length > 1.0) Add(p, q, Shared.FirstSp, Shared.FirstSq, EConflictKind::Merge);
					else Shared = FOverlap();
				}
				// crossings
				TArray<TPair<double, double>, TInlineAllocator<4>> Found;
				for (int32 i = 0; i + 1 < Lp.P.Num(); ++i) for (int32 k = 0; k + 1 < Lq.P.Num(); ++k)
				{
					double T, U;
					if (!SegmentCross(Lp.P[i], Lp.P[i + 1], Lq.P[k], Lq.P[k + 1], T, U)) continue;
					const double Sp = Lp.S[i] + (Lp.S[i + 1] - Lp.S[i]) * T, Sq = Lq.S[k] + (Lq.S[k + 1] - Lq.S[k]) * U;
					if (bSameFrom && (Sp <= FMath::Max(DivergeSp + ZoneM, O.ConflictSepM * 2.0) || Sq <= FMath::Max(DivergeSq + ZoneM, O.ConflictSepM * 2.0))) continue;
					if (bSameTo && (Sp >= FMath::Min(MergeSp - ZoneM, Lp.Length() - O.ConflictSepM * 2.0) || Sq >= FMath::Min(MergeSq - ZoneM, Lq.Length() - O.ConflictSepM * 2.0))) continue;
					if (Shared.Length > 0.0 && ((Sp >= Shared.FirstSp - ZoneM && Sp <= Shared.LastSp + ZoneM) || (Sq >= Shared.FirstSq - ZoneM && Sq <= Shared.LastSq + ZoneM))) continue;
					bool bDup = false;
					for (const TPair<double, double>& F : Found) { if (FMath::Abs(F.Key - Sp) < 1.0 && FMath::Abs(F.Value - Sq) < 1.0) { bDup = true; break; } }
					if (!bDup) Found.Add(TPair<double, double>(Sp, Sq));
				}
				for (const TPair<double, double>& F : Found) Add(p, q, F.Key, F.Value, EConflictKind::Cross);
			}
			for (int32 i = 0; i < Nc; ++i)
			{
				Out.Connectors[C0 + i].Conflicts.Sort([](const FHtsGraphConflict& A, const FHtsGraphConflict& B) { if (A.S != B.S) return A.S < B.S; if (A.Other != B.Other) return A.Other < B.Other; return static_cast<int32>(A.Kind) < static_cast<int32>(B.Kind); });
			}
		}, Flags);
		for (const FHtsGraphConnector& C : Out.Connectors) Stats.Conflicts += C.Conflicts.Num();
	}
	// the look from the last stations of a road goes on through the junction
	if (O.bSight && O.bSightThroughJunctions) ExtendSight(Out, Aux, O, In.Ground, Flags, Stats.SightExtended);
	// joints that are the plain continuation of one road into the other: one lane count, one-way and roundabout flag on both sides, the roads turn by no more than ThroughMaxTurnDeg
	{
		const double MaxTurn = FMath::DegreesToRadians(O.ThroughMaxTurnDeg);
		for (FHtsGraphJunction& J : Out.Junctions)
		{
			if (J.Kind != EJunctionKind::Joint || J.Arms.Num() != 2) continue;
			const FHtsGraphArm &A = J.Arms[0], &B = J.Arms[1];
			if (A.Road == B.Road) continue;
			const FHtsGraphRoad &Ra = Out.Roads[A.Road], &Rb = Out.Roads[B.Road];
			if (Ra.bRoundabout != Rb.bRoundabout) continue;
			const int32 LaneAB = FHtsRoadGraphBuilder::LaneCount(Ra, A.End, true), LaneBA = FHtsRoadGraphBuilder::LaneCount(Rb, B.End, true);
			if (LaneAB != FHtsRoadGraphBuilder::LaneCount(Rb, B.End, false) || LaneBA != FHtsRoadGraphBuilder::LaneCount(Ra, A.End, false) || LaneAB + LaneBA == 0) continue;
			if (FMath::Abs(WrapPi(B.Hdg + PI - A.Hdg)) > MaxTurn) continue;
			J.bThrough = true;
			++Stats.ThroughJoints;
		}
	}
	for (const FHtsGraphRoad& R : Out.Roads) { if (R.FromJ >= 0 && R.FromJ == R.ToJ) ++Stats.LoopRoads; }
	Stats.SecondsJunctions = FPlatformTime::Seconds() - T1;
	const double T2 = FPlatformTime::Seconds();

	// ---------------------------------------------------------------------------------------------------------------- passing places
	{
		TArray<TArray<FHtsGraphPlace>> PerRoad;
		PerRoad.SetNum(NG);
		ParallelFor(NG, [&](int32 g)
		{
			const FHtsGraphRoad& R = Out.Roads[g];
			if (R.IsDeck() || R.OneWay != 0) return;                         // (nobody meets head-on on a one-way road: no passing places)
			const int32 N = R.Stations();
			// the bends, crests and blind stretches a vehicle must not wait in
			TArray<double> BendWin, DGrade;
			BendWin.SetNumUninitialized(N); DGrade.SetNumUninitialized(N);
			for (int32 k = 0; k < N; ++k)
			{
				double Mx = 0.0;
				for (int32 m = k; m >= 0 && R.S[k] - R.S[m] <= 8.0; --m) Mx = FMath::Max(Mx, FMath::Abs(R.Curv[m]));
				for (int32 m = k; m < N && R.S[m] - R.S[k] <= 8.0; ++m) Mx = FMath::Max(Mx, FMath::Abs(R.Curv[m]));
				BendWin[k] = Mx;
				int32 Kb = k, Ka = k;
				while (Kb > 0 && R.S[k] - R.S[Kb] < 10.0) --Kb;
				while (Ka + 1 < N && R.S[Ka] - R.S[k] < 10.0) ++Ka;
				DGrade[k] = R.Grade[Kb] - R.Grade[Ka];                    // the grade falls along the road: a crest
			}
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const TArray<double>& Edge = Side == 0 ? R.El : R.Er;
				const TArray<double>& V = Side == 0 ? R.Vl : R.Vr;
				const TArray<uint8>& B = Side == 0 ? R.Bl : R.Br;
				TArray<double> Wd;                                          // room beside the lanes: the paved shoulder and the verge beyond it
				Wd.SetNumUninitialized(N);
				TArray<uint8> Ok;
				Ok.Init(0, N);
				for (int32 k = 0; k < N; ++k)
				{
					Wd[k] = (Edge[k] - R.Hw[k]) + V[k];
					// a blind stretch is one where the road cannot be seen for PassMinSightM (a road end within that distance does not count against it)
					const bool bSeen = R.Sf[k] >= FMath::Min(O.PassMinSightM, R.Length() - R.S[k]) - 1e-6 && R.Sb[k] >= FMath::Min(O.PassMinSightM, R.S[k]) - 1e-6;
					Ok[k] = (Wd[k] >= O.PassCarM && B[k] != static_cast<uint8>(EBeyond::Drop) && BendWin[k] <= O.PassBendCurv && DGrade[k] <= O.PassCrestDGrade && bSeen) ? 1 : 0;
				}
				int32 k = 0;
				while (k < N)
				{
					if (!Ok[k]) { ++k; continue; }
					int32 A = k;
					while (k + 1 < N && Ok[k + 1]) ++k;
					const int32 Bi = k;
					++k;
					// the stretch, cut into places of at most PassMaxLenM
					int32 Pa = A;
					while (Pa < Bi)
					{
						int32 Pb = Pa;
						while (Pb + 1 <= Bi && R.S[Pb + 1] - R.S[Pa] <= O.PassMaxLenM) ++Pb;
						if (Bi - Pb > 0 && R.S[Bi] - R.S[Pb] < O.PassMinLenM) Pb = Bi;               // a short remainder joins this place
						const double Len = R.S[Pb] - R.S[Pa];
						if (Len >= O.PassMinLenM)
						{
							double MinV = 1e30;
							for (int32 m = Pa; m <= Pb; ++m) MinV = FMath::Min(MinV, Wd[m]);
							// the place has to be seen from both approaches
							int32 Kb = Pa, Ka = Pb;
							while (Kb > 0 && R.S[Pa] - R.S[Kb] < O.PassSeeM) --Kb;
							while (Ka + 1 < N && R.S[Ka] - R.S[Pb] < O.PassSeeM) ++Ka;
							const bool bSeen = R.Sf[Kb] >= (R.S[Pa] - R.S[Kb]) + 0.5 * Len && R.Sb[Ka] >= (R.S[Ka] - R.S[Pb]) + 0.5 * Len;
							if (bSeen)
							{
								FHtsGraphPlace P;
								P.Kind = EPlaceKind::Passing; P.Road = g; P.S = R.S[Pa]; P.Len = Len; P.Side = Side == 0 ? 'L' : 'R'; P.Width = MinV;
								const int32 Mid = (Pa + Pb) / 2;
								P.X = R.X[Mid]; P.Y = R.Y[Mid]; P.Z = R.Z[Mid];
								PerRoad[g].Add(P);
							}
						}
						Pa = Pb;
						if (Pa >= Bi) break;
					}
				}
			}
		}, Flags);
		// pads: the mouth of a side road is a place to wait on a narrow road; the turning area at a dead end
		for (int32 j = 0; j < Out.Junctions.Num(); ++j)
		{
			const FHtsGraphJunction& J = Out.Junctions[j];
			const bool bDead = J.Kind == EJunctionKind::DeadEnd;
			if (!bDead && J.Arms.Num() < 3) continue;
			for (const FHtsGraphArm& A : J.Arms)
			{
				const FHtsGraphRoad& R = Out.Roads[A.Road];
				if (!bDead && (R.Width >= O.PassNarrowRoadM || R.OneWay != 0)) continue;
				if (R.IsDeck()) continue;
				const double Len = FMath::Min(bDead ? 2.0 * J.R : 12.0, R.Length());
				FHtsGraphPlace P;
				P.Kind = bDead ? EPlaceKind::TurnArea : EPlaceKind::Passing;
				P.Road = A.Road; P.Len = Len; P.Side = 'B';
				const int32 M = A.End == 0 ? 0 : R.Stations() - 1;
				P.S = A.End == 0 ? 0.0 : R.Length() - Len;
				P.X = R.X[M]; P.Y = R.Y[M]; P.Z = R.Z[M];
				P.Width = FMath::Max(0.0, J.R - 0.5 * A.Width);
				PerRoad[A.Road].Add(P);
			}
		}
		HtsRoadGraphControls::AddPlaces(In, Out, PerRoad, Stats);           // crossings, calming, toll booths, gates, level crossings from the control nodes
		for (int32 g = 0; g < NG; ++g)
		{
			TArray<FHtsGraphPlace>& L = PerRoad[g];
			L.Sort([](const FHtsGraphPlace& A, const FHtsGraphPlace& B) { if (A.S != B.S) return A.S < B.S; if (A.Kind != B.Kind) return static_cast<int32>(A.Kind) < static_cast<int32>(B.Kind); return A.Side < B.Side; });
			FHtsGraphRoad& R = Out.Roads[g];
			if (R.Width < O.PassNarrowRoadM && !R.IsDeck() && R.OneWay == 0)
			{
				double Gap = 0.0, Last = 0.0;
				for (const FHtsGraphPlace& P : L) { if (P.Kind != EPlaceKind::Passing) continue; Gap = FMath::Max(Gap, P.S - Last); Last = FMath::Max(Last, P.S + P.Len); }
				Gap = FMath::Max(Gap, R.Length() - Last);
				R.PassGapM = Gap;
				if (Gap > O.PassSpacingM) { ++Stats.NarrowRoadsWithoutPlace; }
				Stats.NarrowKm += R.Length() / 1000.0;
			}
			for (FHtsGraphPlace& P : L) { Stats.PlacesByKind[static_cast<int32>(P.Kind)]++; Out.Places.Add(MoveTemp(P)); }
		}
		Stats.Places = Out.Places.Num();
	}
	Stats.SecondsPlaces = FPlatformTime::Seconds() - T2;
	const double T3 = FPlatformTime::Seconds();

	// ---------------------------------------------------------------------------------------------------------------- components, stable keys
	{
		TArray<int32> Parent;
		Parent.SetNum(NG);
		for (int32 i = 0; i < NG; ++i) Parent[i] = i;
		auto Find = [&](int32 x) { while (Parent[x] != x) { Parent[x] = Parent[Parent[x]]; x = Parent[x]; } return x; };
		for (const FHtsGraphJunction& J : Out.Junctions)
		{
			for (int32 a = 1; a < J.Arms.Num(); ++a) { const int32 A = Find(J.Arms[0].Road), B = Find(J.Arms[a].Road); if (A != B) Parent[FMath::Max(A, B)] = FMath::Min(A, B); }
		}
		TMap<int32, int32> CompOf;
		for (int32 g = 0; g < NG; ++g)
		{
			const int32 Rt = Find(g);
			int32* C = CompOf.Find(Rt);
			if (!C) { C = &CompOf.Add(Rt, Out.Components.Num()); Out.Components.AddDefaulted(); }
			Out.Roads[g].Comp = *C;
			FHtsGraphComponent& Cp = Out.Components[*C];
			Cp.Roads.Add(g);
			Cp.Length += Out.Roads[g].Length();
		}
		for (FHtsGraphComponent& C : Out.Components)
		{
			C.bSpawn = C.Length >= O.SpawnMinLengthM;
			if (C.bSpawn) { ++Stats.SpawnComponents; Stats.SpawnKm += C.Length / 1000.0; }
		}
		Stats.Components = Out.Components.Num();
	}
	{
		// the stable key: <ref>@<offset> where the offset (10 m steps) is the distance along the chain of roads of one ref from the chain's first free end (the lowest x, then y); roads without a ref: <class>@<x>_<y> of their first point
		TArray<FString> Keys;
		Keys.SetNum(NG);
		TMap<FString, TArray<int32>> ByRef;
		TArray<FString> RefOrder;
		auto Norm = [](const FString& S) { FString R = S; R.ReplaceInline(TEXT(" "), TEXT("")); R.ToUpperInline(); return R; };
		for (int32 g = 0; g < NG; ++g)
		{
			const FHtsGraphRoad& R = Out.Roads[g];
			if (R.NetIndex >= 0 && R.NetIndex < Net.Roads.Num() && Net.Roads[R.NetIndex].WayId != 0)
			{
				// a road that carries an OpenStreetMap way id: W<id>@<whole metres from the start of the way to the lowest point of it that the road covers>; independent of the order of the points and of the chains of a ref
				const FHtsRoad& Tagged = Net.Roads[R.NetIndex];
				Keys[g] = FString::Printf(TEXT("W%lld@%d"), Tagged.WayId, FMath::RoundToInt(Tagged.WayLow()));
				continue;
			}
			const FString Ref = Norm(R.Ref);
			if (Ref.IsEmpty())
			{
				const FHtsRoad& NR0 = Net.Roads[R.NetIndex];
				const FVector3d P0 = NR0.Pts.Num() ? NR0.Pts[0] : FVector3d(R.X[0], R.Y[0], 0.0);
				Keys[g] = FString::Printf(TEXT("%s@%d_%d"), *FHtsRoadClasses::Get(R.Cls).Name, FMath::RoundToInt(P0.X), FMath::RoundToInt(P0.Y));
				continue;
			}
			if (!ByRef.Contains(Ref)) RefOrder.Add(Ref);
			ByRef.FindOrAdd(Ref).Add(g);
		}
		RefOrder.Sort();
		// road ends of every junction, to chain the roads of one ref
		TArray<int32> EndJ;
		EndJ.Init(-1, NG * 2);
		for (int32 j = 0; j < Out.Junctions.Num(); ++j) for (const FHtsGraphArm& A : Out.Junctions[j].Arms) EndJ[A.Road * 2 + A.End] = j;
		for (const FString& Ref : RefOrder)
		{
			const TArray<int32>& Roads = ByRef[Ref];
			// chains: roads joined at a junction
			TMap<int32, int32> Pos;
			for (int32 i = 0; i < Roads.Num(); ++i) Pos.Add(Roads[i], i);
			TArray<int32> Par;
			Par.SetNum(Roads.Num());
			for (int32 i = 0; i < Roads.Num(); ++i) Par[i] = i;
			auto Fd = [&](int32 x) { while (Par[x] != x) { Par[x] = Par[Par[x]]; x = Par[x]; } return x; };
			for (const FHtsGraphJunction& J : Out.Junctions)
			{
				int32 First = -1;
				for (const FHtsGraphArm& A : J.Arms)
				{
					const int32* P = Pos.Find(A.Road);
					if (!P) continue;
					if (First < 0) First = *P; else { const int32 X = Fd(First), Y = Fd(*P); if (X != Y) Par[FMath::Max(X, Y)] = FMath::Min(X, Y); }
				}
			}
			TMap<int32, TArray<int32>> Chains;
			TArray<int32> ChainOrder;
			for (int32 i = 0; i < Roads.Num(); ++i) { const int32 Rt = Fd(i); if (!Chains.Contains(Rt)) ChainOrder.Add(Rt); Chains.FindOrAdd(Rt).Add(Roads[i]); }
			for (int32 Rt : ChainOrder)
			{
				const TArray<int32>& Ch = Chains[Rt];
				const int32 Nn = Ch.Num() * 2;                              // nodes: (chain road, end)
				TMap<int32, int32> Local;
				for (int32 i = 0; i < Ch.Num(); ++i) Local.Add(Ch[i], i);
				// a node is a free end of the chain when no other road of the chain is at its junction
				auto EndPos = [&](int32 Node) { const FHtsGraphRoad& R = Out.Roads[Ch[Node / 2]]; const int32 M = (Node & 1) ? R.Stations() - 1 : 0; return FVector2d(R.X[M], R.Y[M]); };
				auto IsFree = [&](int32 Node)
				{
					const int32 J = EndJ[Ch[Node / 2] * 2 + (Node & 1)];
					if (J < 0) return true;
					for (const FHtsGraphArm& A : Out.Junctions[J].Arms) { if (A.Road != Ch[Node / 2] && Local.Contains(A.Road)) return false; }
					return true;
				};
				int32 Start = -1;
				for (int32 Pass = 0; Pass < 2 && Start < 0; ++Pass)
				{
					for (int32 Nd = 0; Nd < Nn; ++Nd)
					{
						if (Pass == 0 && !IsFree(Nd)) continue;
						const FVector2d P = EndPos(Nd);
						if (Start < 0) { Start = Nd; continue; }
						const FVector2d Q = EndPos(Start);
						const int64 Px = FMath::RoundToInt64(P.X * 100.0), Qx = FMath::RoundToInt64(Q.X * 100.0), Py = FMath::RoundToInt64(P.Y * 100.0), Qy = FMath::RoundToInt64(Q.Y * 100.0);
						if (Px < Qx || (Px == Qx && Py < Qy)) Start = Nd;
					}
				}
				TArray<double> Dist;
				Dist.Init(1e30, Nn);
				TArray<uint8> Done;
				Done.Init(0, Nn);
				Dist[Start] = 0.0;
				for (int32 It = 0; It < Nn; ++It)
				{
					int32 U = -1;
					for (int32 Nd = 0; Nd < Nn; ++Nd) { if (!Done[Nd] && Dist[Nd] < 1e29 && (U < 0 || Dist[Nd] < Dist[U])) U = Nd; }
					if (U < 0) break;
					Done[U] = 1;
					const int32 Other = U ^ 1;
					const double Len = Out.Roads[Ch[U / 2]].Length();
					if (Dist[Other] > Dist[U] + Len) Dist[Other] = Dist[U] + Len;
					const int32 J = EndJ[Ch[U / 2] * 2 + (U & 1)];
					if (J >= 0)
					{
						for (const FHtsGraphArm& A : Out.Junctions[J].Arms)
						{
							const int32* Li = Local.Find(A.Road);
							if (!Li || A.Road == Ch[U / 2]) continue;
							const int32 Nd = *Li * 2 + A.End;
							if (Dist[Nd] > Dist[U]) Dist[Nd] = Dist[U];
						}
					}
				}
				for (int32 i = 0; i < Ch.Num(); ++i)
				{
					const double Off = FMath::Min(Dist[i * 2], Dist[i * 2 + 1]);
					Keys[Ch[i]] = FString::Printf(TEXT("%s@%d"), *Ref, FMath::RoundToInt(Off / 10.0) * 10);
				}
			}
		}
		// equal keys (parallel branches of one ref, the two carriageways): numbered by position
		TMap<FString, TArray<int32>> Same;
		TArray<FString> SameOrder;
		for (int32 g = 0; g < NG; ++g) { if (!Same.Contains(Keys[g])) SameOrder.Add(Keys[g]); Same.FindOrAdd(Keys[g]).Add(g); }
		for (const FString& K : SameOrder)
		{
			TArray<int32>& L = Same[K];
			if (L.Num() < 2) continue;
			L.Sort([&](int32 A, int32 B)
			{
				const FHtsGraphRoad &Ra = Out.Roads[A], &Rb = Out.Roads[B];
				const int64 Ax = FMath::RoundToInt64(Ra.X[0] * 100.0), Bx = FMath::RoundToInt64(Rb.X[0] * 100.0), Ay = FMath::RoundToInt64(Ra.Y[0] * 100.0), By = FMath::RoundToInt64(Rb.Y[0] * 100.0);
				if (Ax != Bx) return Ax < Bx;
				if (Ay != By) return Ay < By;
				return A < B;
			});
			for (int32 i = 1; i < L.Num(); ++i) Keys[L[i]] = FString::Printf(TEXT("%s.%d"), *K, i + 1);
		}
		for (int32 g = 0; g < NG; ++g) Out.Roads[g].Key = Keys[g];
	}
	Stats.SecondsMisc = FPlatformTime::Seconds() - T3;
	Stats.SecondsTotal = FPlatformTime::Seconds() - T0;
	UE_LOG(LogHtsWorldGen, Log, TEXT("road graph: %s"), *Stats.ToString());
	return true;
}
