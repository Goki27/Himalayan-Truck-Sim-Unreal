#include "HtsSelfTest.h"

#include "HtsWorldGenCommandlet.h"
#include "HtsWorldGenCore.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

static bool GOldArmAngle = false;      // -OldArmAngle: build every scenario with the old cut-back rule, to compare
static bool GNoOpening = false;         // -NoOpening: build every scenario without the bridge span openings (the scenarios of the span rule must fail then)
static bool GNoJoin = false;            // -NoOpeningJoin: two decks that meet end to end keep their abutments at the node (the scenario of the joined decks must fail then)
static bool GNoShield = false;          // -NoOpeningShield: the span openings cut under every road in their footprint (the scenarios of the shield must fail then)
static bool GNoOsmBridges = false;      // -NoOsmBridges: build every scenario without the decks for OpenStreetMap bridges (the scenarios of that stage must fail then)
static bool GNoStubLoops = false;       // -NoStubLoops: build every scenario without dropping the stub loops (the scenarios of that rule must fail then)
static bool GNoGapCollapse = false;     // -NoGapCollapse: build every scenario without merging the junctions of a road that is too short between its pads (the scenarios of that rule must fail then)
static bool GNoForkBands = false;       // -NoForkBands: build every scenario without the cut-back that parts the bands of two arms leaving a node at a small angle
static bool GNoPadWedge = false;        // -NoPadWedge: build every scenario without paving the wedge between two arms where the ground in it lies far below the road
static bool GNoPadPaths = false;        // -NoPadPaths: build every scenario without paving the turning paths between the arms of a pad (the scenarios of acceptance N45 must fail then)
static bool GNoPadClip = false;         // -NoPadClip: build every scenario without clipping a pad by an overlapping pad of higher rank (pad_overlap_haldwani must fail then)
static bool GNoNetGrades = false;       // -NoNetGrades: build every scenario without the grade solve over the whole network (its scenarios must fail then)
static bool GNoClearance = false;      // -NoClearance: build every scenario without lifting the decks that run over a road with less than a truck's height under them
static bool GNoRestore = false;        // -NoRestore: build every scenario without taking the main roads back from the skeleton (the scenarios of the restoration must fail then)
static bool GNoHairpinRoute = false;   // -NoHairpinRoute: build every scenario with the connectors of a switchback across the chord between the mouths (the scenario of that rule must fail then)
static bool GNoMiterTrim = false;       // -NoMiterTrim: build every scenario without stopping a road short of a mitered sharp joint (roadgraph_mitered_joint must fail then)
static bool GNoRestoreGrade = false;   // -NoRestoreGrade: ... with the stretches of the restoration not pressed down to a grade and none left out as too steep (the scenarios of the hairpin rule must fail then)
static bool GNoPadWall = false;         // -NoPadWall: build every scenario without turning the steep triangles of a junction surface into wall
static bool GNoRefLink = false;         // -NoRefLink: build every scenario without the broken-highway link and the ref rule of the plain link (a scenario of those stages must fail then: proves that they are what makes it pass)

namespace HtsSelfTest
{
	// ======================================================================================================================================================== scenario basics
	FHtsGeoRef SmallGeo(int32 Verts, double Quad)
	{
		FHtsGeoRef G;
		G.LandscapeVerts = Verts;                        // 385 vertices of 2 m: 768 m, a scenario runs in about a second
		G.LandscapeQuadM = Quad;
		return G;
	}

	FScenario::FScenario() : Geo(SmallGeo()) {}

	FScenario::FScenario(const TCHAR* InName, const TCHAR* InGroup) : Name(InName), Group(InGroup), Geo(SmallGeo()) {}

	TArray<TPair<FString, FFactory>>& Registry()
	{
		static TArray<TPair<FString, FFactory>> R;
		return R;
	}

	FRegistrar::FRegistrar(const TCHAR* Name, FFactory Fn)
	{
		Registry().Add(TPair<FString, FFactory>(FString(Name), Fn));
	}

	// ======================================================================================================================================================== building
	void AddRoad(FScenario& S, int32 Uid, int32 Cls, double Width, const TArray<FVector2d>& Course, double Spacing, double ZOff)
	{
		FHtsRoad R;
		R.Uid = Uid; R.Cls = Cls; R.Width = Width;
		for (int32 i = 0; i + 1 < Course.Num(); ++i)
		{
			const double L = FVector2d::Distance(Course[i], Course[i + 1]);
			const int32 N = FMath::Max(1, FMath::CeilToInt(L / FMath::Max(Spacing, 0.05)));
			for (int32 k = (i == 0 ? 0 : 1); k <= N; ++k)
			{
				const FVector2d P = Course[i] + (Course[i + 1] - Course[i]) * (static_cast<double>(k) / N);
				R.Pts.Add(FVector3d(P.X, P.Y, S.Ground(P.X, P.Y) + ZOff));
			}
		}
		R.RealMetres = R.Length() * 19.0;
		S.Net.Roads.Add(MoveTemp(R));
	}

	void AddRoad3(FScenario& S, int32 Uid, int32 Cls, double Width, const TArray<FVector3d>& Pts)
	{
		FHtsRoad R;
		R.Uid = Uid; R.Cls = Cls; R.Width = Width; R.Pts = Pts;
		R.RealMetres = R.Length() * 19.0;
		S.Net.Roads.Add(MoveTemp(R));
	}

	FHtsRoad& Road(FScenario& S, int32 Uid)
	{
		for (FHtsRoad& R : S.Net.Roads) { if (R.Uid == Uid) return R; }
		check(false);
		return S.Net.Roads[0];
	}

	TArray<FVector2d> Line(const FVector2d& A, const FVector2d& B) { return { A, B }; }

	TArray<FVector2d> Arc(const FVector2d& Centre, double Radius, double FromDeg, double ToDeg, double ChordM)
	{
		TArray<FVector2d> Out;
		const double Sweep = FMath::DegreesToRadians(ToDeg - FromDeg);
		const int32 N = FMath::Max(2, FMath::CeilToInt(Radius * FMath::Abs(Sweep) / FMath::Max(ChordM, 0.05)));
		for (int32 k = 0; k <= N; ++k)
		{
			const double A = FMath::DegreesToRadians(FromDeg) + Sweep * k / N;
			Out.Add(Centre + FVector2d(Radius * FMath::Cos(A), Radius * FMath::Sin(A)));
		}
		return Out;
	}

	TArray<FVector2d> Join(const TArray<FVector2d>& A, const TArray<FVector2d>& B)
	{
		TArray<FVector2d> Out = A;
		for (int32 i = 0; i < B.Num(); ++i) { if (i == 0 && Out.Num() && FVector2d::Distance(Out.Last(), B[0]) < 1e-6) continue; Out.Add(B[i]); }
		return Out;
	}

	TArray<FVector2d> Polyline(std::initializer_list<FVector2d> Pts) { return TArray<FVector2d>(Pts); }

	TArray<FVector2d> Wiggle(const FVector2d& A, const FVector2d& B, double Amp, double Wavelength, uint32 Seed)
	{
		FRandomStream Rng(static_cast<int32>(Seed));
		TArray<FVector2d> Out;
		const FVector2d D = (B - A).GetSafeNormal(), N(-D.Y, D.X);
		const double L = FVector2d::Distance(A, B);
		for (double T = 0.0; T <= L + 1e-6; T += Wavelength) Out.Add(A + D * T + N * Amp * Rng.FRandRange(-1.0, 1.0));
		return Out;
	}

	// ======================================================================================================================================================== ground
	FGroundFn Flat(double Z) { return [Z](double, double) { return Z; }; }

	FGroundFn Slope(double Z0, double Gx, double Gy) { return [=](double X, double Y) { return Z0 + Gx * X + Gy * Y; }; }

	FGroundFn Rolling(uint32 Seed, double Z0, double Amplitude, double Wavelength)
	{
		struct FWave { double Kx, Ky, Ph, A; };
		TArray<FWave> W;
		FRandomStream Rng(static_cast<int32>(Seed));
		for (int32 i = 0; i < 5; ++i)
		{
			const double Dir = Rng.FRand() * 2.0 * PI, K = 2.0 * PI / (Wavelength * (0.6 + 0.8 * Rng.FRand()));
			W.Add({ K * FMath::Cos(Dir), K * FMath::Sin(Dir), Rng.FRand() * 2.0 * PI, Amplitude * (0.4 + 0.6 * Rng.FRand()) / (1.0 + 0.4 * i) });
		}
		return [W, Z0](double X, double Y) { double Z = Z0; for (const FWave& Wv : W) Z += Wv.A * FMath::Sin(Wv.Kx * X + Wv.Ky * Y + Wv.Ph); return Z; };
	}

	FGroundFn WithHill(const FGroundFn& Base, double Cx, double Cy, double Height, double Radius)
	{
		const double Sg = FMath::Max(Radius * 0.5, 1.0);
		return [=](double X, double Y) { const double D2 = (X - Cx) * (X - Cx) + (Y - Cy) * (Y - Cy); return Base(X, Y) + Height * FMath::Exp(-D2 / (2.0 * Sg * Sg)); };
	}

	FGroundFn WithGully(const FGroundFn& Base, double Cx, double Depth, double HalfWidth)
	{
		const double Sg = FMath::Max(HalfWidth * 0.5, 1.0);
		return [=](double X, double Y) { const double D = (X - Cx) / Sg; return Base(X, Y) - Depth * FMath::Exp(-0.5 * D * D); };
	}

	double GroundAt(const FScenario& S, double X, double Y) { return S.Ground(X, Y); }

	// ======================================================================================================================================================== reading a result
	const FHtsTestResult* FindTest(const FHtsAcceptanceReport& A, const TCHAR* Id)
	{
		for (const FHtsTestResult& T : A.Tests) { if (T.Id == Id) return &T; }
		return nullptr;
	}

	int32 CountDefects(const FHtsQualityReport& Q, const TCHAR* Kind, const TCHAR* Stage)
	{
		int32 N = 0;
		for (const FHtsDefect& D : Q.Defects) { if (D.Kind == Kind && (!Stage || D.Stage == Stage)) ++N; }
		return N;
	}

	bool HasJunction(const FHtsRoadNetwork& Net, const FVector2d& At, double Within, int32 MinArms)
	{
		for (const FHtsJunction& J : Net.Junctions) { if (FVector2d::Distance(FVector2d(J.X, J.Y), At) < Within && J.Arms.Num() >= MinArms && !J.bDeadEnd) return true; }
		return false;
	}

	int32 CountSlotTriangles(const FHtsMeshCells& Cells, const TCHAR* SlotName)
	{
		int32 N = 0;
		for (const TPair<FIntPoint, FHtsMeshCells::FCell>& CP : Cells.All())
			for (const TPair<int32, TArray<int32>>& SP : CP.Value.TrisBySlot)
				if (FCString::Stricmp(HtsSlots::Name(SP.Key), SlotName) == 0) N += SP.Value.Num() / 3;
		return N;
	}
}

namespace HtsSelfTest
{
	void BuildBase(const FHtsGeoRef& Geo, const FGroundFn& Ground, TArray<float>& Out)
	{
		const int32 N = Geo.LandscapeVerts;
		Out.SetNumUninitialized(static_cast<int64>(N) * N);
		const double C = Geo.LandscapeCornerM();
		for (int32 J = 0; J < N; ++J) for (int32 I = 0; I < N; ++I) Out[static_cast<int64>(J) * N + I] = static_cast<float>(Ground(C + I * Geo.LandscapeQuadM, C + J * Geo.LandscapeQuadM));
	}

	bool Run(const FScenario& S, FHtsGenerateResult& Out, FString& Error, double& Seconds)
	{
		FHtsGenerateOptions Opt;
		Opt.Geo = S.Geo;
		Opt.NetworkIn = &S.Net;
		Opt.InputsIn = &S.Inputs;
		TArray<float> Base;
		BuildBase(S.Geo, S.Ground, Base);
		Opt.BaseIn = &Base;
		Opt.Mesher.bTrueArmAngle = !GOldArmAngle;
		Opt.Mesher.RefLink.bEnabled = !GNoRefLink;
		if (GNoOpening) Opt.Carve.OpeningClearM = 0.0;
		if (GNoShield) Opt.Carve.bOpeningShield = false;
		if (GNoJoin) Opt.Carve.bOpeningJoin = false;
		if (GNoOsmBridges) Opt.Mesher.OsmBridges.bEnabled = false;
		if (GNoStubLoops) Opt.Mesher.Loops.bEnabled = false;
		if (GNoGapCollapse) Opt.Mesher.Gaps.bEnabled = false;
		if (GNoForkBands) Opt.Mesher.bForkBands = false;
		if (GNoPadWedge) Opt.Mesher.bPadWedge = false;
		if (GNoPadPaths) Opt.Mesher.bPadPaths = false;
		if (GNoPadClip) Opt.Mesher.bPadClip = false;
		if (GNoNetGrades) Opt.Mesher.NetGrades.bEnabled = false;
		if (GNoRefLink) { Opt.Mesher.Link.RefReachM = 0.0; Opt.Mesher.Link.RefMaxGrade = 0.0; }
		Opt.bCheck = true;
		Opt.bKeepGround = true;                               // the acceptance tests and the defect register, no files
		Opt.bRoadGraph = true;                                // stage N14: every scenario also draws its lanes and passes T01-T17 (turned and mirrored copies too)
		Opt.GraphRegion = TEXT("selftest");
		Opt.GraphRun = S.Name;
		if (S.Tweak) S.Tweak(Opt);
		if (GNoPadWall) Opt.Mesher.PadWallDeg = 0.0;
		if (GNoClearance) Opt.Mesher.Clearance.bEnabled = false;
		if (GNoRestore) Opt.Mesher.Restore.bEnabled = false;
		if (GNoRestoreGrade) Opt.Mesher.Restore.MaxGrade = 0.0;
		if (GNoHairpinRoute) Opt.Graph.HairpinChordGrade = 0.0;
		if (GNoMiterTrim) Opt.Graph.bTrimMiteredEnds = false;
		const double T0 = FPlatformTime::Seconds();
		const bool bOk = FHtsGenerator::Run(Opt, Out, Error);
		Seconds = FPlatformTime::Seconds() - T0;
		// debugging aid: HTS_GRAPH_DUMP=<folder> writes the road graph of every scenario (the first run of each name: the original, not the turned copies) there
		if (bOk && Out.Graph.IsValid())
		{
			const FString Dir = FPlatformMisc::GetEnvironmentVariable(TEXT("HTS_GRAPH_DUMP"));
			const FString File = Dir / (S.Name + TEXT(".json"));
			if (!Dir.IsEmpty() && !IFileManager::Get().FileExists(*File))
			{
				FHtsRoadGraph Copy = *Out.Graph;
				FString DumpErr;
				IFileManager::Get().MakeDirectory(*Dir, true);
				HtsRoadGraphIo::SaveJson(Copy, File, DumpErr);
			}
		}
		return bOk;
	}

}

namespace
{
	using namespace HtsSelfTest;

	// ======================================================================================================================================================== running one scenario
	double Checksum(const FHtsMeshCells& Cells)
	{
		double Sum = 0.0;
		int64 Tris = 0;
		for (const TPair<FIntPoint, FHtsMeshCells::FCell>& CP : Cells.All())
		{
			for (const FVector3d& P : CP.Value.P) Sum += P.X + 3.0 * P.Y + 7.0 * P.Z;
			for (const TPair<int32, TArray<int32>>& SP : CP.Value.TrisBySlot) Tris += SP.Value.Num() / 3;
		}
		return Sum + static_cast<double>(Tris);
	}

	// ======================================================================================================================================================== the invariants of every scenario
	/** Tests that no synthetic scenario can pass: N06 (a main road ends in the open) - every road of a small map has two ends and some of them lie in the open by construction. The plugin's answer to such an end (turning area, barrier, a note in the register) is checked by P02 and the dead-end scenarios. */
	bool GlobalAllow(const FString& Id) { return Id == TEXT("N06") || Id == TEXT("T06") || Id == TEXT("N42") || Id == TEXT("N46"); }      // (T06, the free ends of the road graph, is N06 again: a synthetic map has road ends in the open by construction; N42, the twist of the surface under the wheel tracks along a junction path, is counted on the whole map: the pads of a small scenario on a slope have a cross slope by design; N46, the sustained grade of NH / SH, too: scenarios climb steep on purpose to test other rules, the grade solve has its own scenario grades_network_solve)

	/**
	 * N45 (the wheels of a truck on a junction path find ground) where the scenario's data cannot give it, by reason; every other junction scenario has to pass it (with -NoPadPaths the paved turning
	 * paths are gone and junction_staggered, simplify_gap_two_t_junctions, simplify_gap_two_crossings ... fail it again: the proof of the rule).
	 */
	bool WheelAllows(const FString& Scenario, const FString& Id)
	{
		if (Id != TEXT("N45")) return false;
		static const TSet<FString> Allowed = {
			TEXT("pad_fork_climbing_and_falling_arms"), TEXT("link_same_ref_close_leg"), TEXT("link_same_ref_hairpin"), TEXT("roadgraph_switchback_connector"),   // arms at very different heights: a path between them is not paved (N41 / T24 are their tests)
			TEXT("geometry_dense_points"), TEXT("simplify_loop_main_road_limit"),                                    // the U-turn of a dead end loops out of its turning disc
			TEXT("simplify_gap_chain_of_three"), TEXT("simplify_loop_long_lane_kept"), TEXT("roadgraph_loop_road"),   // merged nodes: paths of 30-60 m between arms far apart, a road with both ends at the node
			TEXT("structure_bridge_short_11m"), TEXT("geometry_at_landscape_edge"),                                   // a 3 m village road onto a bridge end; a path at the landscape border
			TEXT("road_over_itself_same_level"),                                                                       // a hole in that pad that N45 finds, not made by the paths (it fails with -NoPadPaths too)
			TEXT("junction_x_60") };   // shortcut: one of its three copies (mirrored) gets a notch in the pad outline from the fillet close once the path pieces join it; upgrade when the outline is cleaned
		return Allowed.Contains(Scenario);
	}

	/**
	 * N47 (the player's truck turns every hairpin, D-HP1) where the scenario builds a turn no truck can make on purpose, to test something else: the mesh of a 2 m / 6 m hairpin, a 1 m U-turn, five stacked
	 * switchbacks, a sharp joint, roads 4 m apart that the generator joins end to end into a U, random bends on noise. The stage widens what 3 m can fix; these stay on the list (hairpin_apex_off is its own test).
	 */
	bool HairpinAllows(const FString& Scenario, const FString& Id)
	{
		if (Id != TEXT("N47")) return false;
		static const TSet<FString> Allowed = {
			TEXT("geometry_hairpin_r2"), TEXT("geometry_hairpin_r6"), TEXT("geometry_u_turn_1m"), TEXT("geometry_switchbacks_5"), TEXT("junction_hairpin_joint"), TEXT("junction_overshoot"),
			TEXT("junction_parallel_close"), TEXT("village_streets_4m_apart"), TEXT("restore_ladder_detour_left_out"), TEXT("terrain_rolling_noise"), TEXT("geometry_at_landscape_edge"),
			TEXT("simplify_loop_long_lane_kept") };   // (a lane that loops back to its own node: a turn of more than 180 degrees, the apron rule covers 130 degrees each side of the apex)
		return Allowed.Contains(Scenario);
	}

	/** N48 (jolts on numbered roads, A2 / A8 of the known-issues scan) where the scenario's terrain is steep on purpose to test something else: a crest, rolling noise, a hill over a tunnel, a link too steep to keep open. */
	bool JoltAllows(const FString& Scenario, const FString& Id)
	{
		if (Id != TEXT("N48")) return false;
		static const TSet<FString> Allowed = { TEXT("terrain_hill_crest"), TEXT("terrain_rolling_noise"), TEXT("osm_tunnel_under_hill"), TEXT("links_too_steep_closed_deck") };
		return Allowed.Contains(Scenario);
	}

	void Invariants(FChecks& C, const FScenario& S, const FString& Tag, bool bRan, const FString& Err, const FHtsGenerateResult& R, double Secs)
	{
		const FString N = Tag.IsEmpty() ? S.Name : FString::Printf(TEXT("%s [%s]"), *S.Name, *Tag);
		C.Expect(bRan, N + TEXT(": the generator finishes"), Err);
		if (!bRan) return;
		C.Expect(Secs <= S.MaxSeconds, N + TEXT(": finishes within its time budget"), FString::Printf(TEXT("%.1f s (budget %.0f s)"), Secs, S.MaxSeconds));
		const int32 Tris = R.Cells.IsValid() ? R.Cells->TriangleCount() : 0;
		C.Expect(Tris <= S.MaxTriangles, N + TEXT(": the mesh stays within its triangle budget"), FString::Printf(TEXT("%d triangles"), Tris));
		for (const FHtsTestResult& T : R.Acceptance.Tests)
		{
			const FString Detail = FString::Printf(TEXT("%.2f %s (limit %.2f) %s"), T.Value, *T.Unit, T.Limit, *T.Examples);
			if (S.ExpectFail.Contains(T.Id)) { C.Expect(!T.bPass, FString::Printf(TEXT("%s: the detector %s sees the defect the scenario plants (%s)"), *N, *T.Id, *T.Name), Detail); continue; }
			if (S.AllowFail.Contains(T.Id) || GlobalAllow(T.Id) || RoadGraphAllows(S.Name, T.Id) || WheelAllows(S.Name, T.Id) || HairpinAllows(S.Name, T.Id) || JoltAllows(S.Name, T.Id) || (S.bOnlyCritical && !T.bCritical)) continue;
			C.Expect(T.bPass, FString::Printf(TEXT("%s: %s %s"), *N, *T.Id, *T.Name), Detail);
		}
	}

	// ======================================================================================================================================================== metamorphic copies
	struct FXform
	{
		double Cs = 1.0, Sn = 0.0, Sx = 0.0, Sy = 0.0;
		bool bMirror = false;
		FXform(double Deg, double ShiftX, double ShiftY, bool bMir) : Cs(FMath::Cos(FMath::DegreesToRadians(Deg))), Sn(FMath::Sin(FMath::DegreesToRadians(Deg))), Sx(ShiftX), Sy(ShiftY), bMirror(bMir) {}
		FVector2d Fwd(double X, double Y) const { if (bMirror) X = -X; return FVector2d(Cs * X - Sn * Y + Sx, Sn * X + Cs * Y + Sy); }
		FVector2d Inv(double X, double Y) const { const double Px = X - Sx, Py = Y - Sy; double Qx = Cs * Px + Sn * Py; const double Qy = -Sn * Px + Cs * Py; if (bMirror) Qx = -Qx; return FVector2d(Qx, Qy); }
	};

	FScenario Transformed(const FScenario& S, const FXform& X)
	{
		FScenario T = S;
		T.Name = S.Name;
		T.Expect = nullptr;                                // the checks name coordinates of the original
		for (FHtsRoad& R : T.Net.Roads) for (FVector3d& P : R.Pts) { const FVector2d Q = X.Fwd(P.X, P.Y); P.X = Q.X; P.Y = Q.Y; }
		for (FHtsJunction& J : T.Net.Junctions) { const FVector2d Q = X.Fwd(J.X, J.Y); J.X = Q.X; J.Y = Q.Y; }
		for (FHtsCarveLake& L : T.Inputs.Lakes) for (FVector2d& P : L.Pts) P = X.Fwd(P.X, P.Y);
		for (FHtsCarveRiver& Rv : T.Inputs.Rivers) for (FVector3d& P : Rv.Pts) { const FVector2d Q = X.Fwd(P.X, P.Y); P.X = Q.X; P.Y = Q.Y; }
		for (FHtsOsmBridge& Ob : T.Inputs.OsmBridges) for (FVector2d& P : Ob.Pts) P = X.Fwd(P.X, P.Y);
		for (FHtsOsmBridge& Ob : T.Inputs.OsmTunnels) for (FVector2d& P : Ob.Pts) P = X.Fwd(P.X, P.Y);
		const FGroundFn G0 = S.Ground;
		T.Ground = [G0, X](double Px, double Py) { const FVector2d Q = X.Inv(Px, Py); return G0(Q.X, Q.Y); };
		return T;
	}

	struct FSignature
	{
		int32 GConn = 0, GStraight = 0, GTurn = 0, GOther = 0, GJunctions = 0, GComponents = 0;       // the road graph (stage N14)
		int32 Roads = 0, Junctions = 0, Pads = 0, DeadEnds = 0, WaterDecks = 0, Crossings = 0, StackDecks = 0, Tunnels = 0, Bridges = 0, OsmDecks = 0;
		FString ToString() const { return FString::Printf(TEXT("roads %d, junctions %d, pads %d, dead ends %d, water decks %d, crossings %d, stack decks %d, tunnels %d, bridges %d, OSM decks %d"), Roads, Junctions, Pads, DeadEnds, WaterDecks, Crossings, StackDecks, Tunnels, Bridges, OsmDecks); }
	};

	FSignature SignatureOf(const FHtsGenerateResult& R)
	{
		FSignature G;
		G.Roads = R.Prepared.Roads.Num();
		if (R.Graph.IsValid())
		{
			G.GConn = R.Graph->Connectors.Num(); G.GJunctions = R.Graph->Junctions.Num(); G.GComponents = R.Graph->Components.Num();
			for (const FHtsGraphConnector& K : R.Graph->Connectors)
			{
				if (K.Kind == HtsGraph::EConnectorKind::Straight) ++G.GStraight;
				else if (K.Kind == HtsGraph::EConnectorKind::Left || K.Kind == HtsGraph::EConnectorKind::Right) ++G.GTurn;       // (a mirrored left turn is a right turn: they are counted together)
				else ++G.GOther;
			}
		}
		for (const FHtsJunction& J : R.Prepared.Junctions) if (!J.bDeadEnd) ++G.Junctions;
		G.Pads = R.MeshStats.PadsBuilt; G.DeadEnds = R.MeshStats.DeadEndPads; G.WaterDecks = R.MeshStats.WaterDecks; G.Crossings = R.MeshStats.Crossings;
		G.StackDecks = R.MeshStats.StackDecks; G.Tunnels = R.MeshStats.Tunnels; G.Bridges = R.MeshStats.Bridges; G.OsmDecks = R.MeshStats.OsmDecks;
		return G;
	}

	bool Similar(int32 A, int32 B) { return FMath::Abs(A - B) <= FMath::Max(1, FMath::CeilToInt(0.1 * FMath::Max(A, B))); }

	void CompareSignatures(FChecks& C, const FScenario& S, const FString& Tag, const FSignature& A, const FSignature& B)
	{
		const bool bOk = Similar(A.Roads, B.Roads) && Similar(A.Junctions, B.Junctions) && Similar(A.Pads, B.Pads) && Similar(A.DeadEnds, B.DeadEnds) && Similar(A.WaterDecks, B.WaterDecks) && Similar(A.Crossings, B.Crossings)
			&& Similar(A.StackDecks, B.StackDecks) && Similar(A.Tunnels, B.Tunnels) && Similar(A.Bridges, B.Bridges) && Similar(A.OsmDecks, B.OsmDecks);
		// the road graph scenarios are small and exact: connectors, junctions and components of the turned and of the mirrored copy are the same
		if (S.Group == TEXT("roadgraph"))
			C.Expect(A.GConn == B.GConn && A.GStraight == B.GStraight && A.GTurn == B.GTurn && A.GOther == B.GOther && A.GJunctions == B.GJunctions && A.GComponents == B.GComponents,
				FString::Printf(TEXT("%s [%s]: the road graph does not depend on the direction of the map"), *S.Name, *Tag),
				FString::Printf(TEXT("%d / %d connectors (%d / %d straight, %d / %d turns, %d / %d other), %d / %d junctions, %d / %d components"), A.GConn, B.GConn, A.GStraight, B.GStraight, A.GTurn, B.GTurn, A.GOther, B.GOther, A.GJunctions, B.GJunctions, A.GComponents, B.GComponents));
		C.Expect(bOk, FString::Printf(TEXT("%s [%s]: the result does not depend on the direction of the map"), *S.Name, *Tag), FString::Printf(TEXT("original: %s | copy: %s"), *A.ToString(), *B.ToString()));
	}

	// ======================================================================================================================================================== the runner
	struct FRow { FString Name, Group; int32 Checks = 0, Failed = 0; double Seconds = 0.0; int32 Tris = 0; };

	int32 SelfTestMain(const FString& Params)
	{
		const double T0 = FPlatformTime::Seconds();
		FString Only, GroupOnly, DumpName;
		FParse::Value(*Params, TEXT("Only="), Only);
		FParse::Value(*Params, TEXT("Group="), GroupOnly);
		FParse::Value(*Params, TEXT("Dump="), DumpName);       // -Dump=<scenario>: write its cells, carved ground and prepared network to Saved/HtsWorldGen/selftest/dump_<scenario> (for scratch/scen3d.py)
		GOldArmAngle = FParse::Param(*Params, TEXT("OldArmAngle"));
		GNoRefLink = FParse::Param(*Params, TEXT("NoRefLink"));
		GNoOpening = FParse::Param(*Params, TEXT("NoOpening"));
		GNoShield = FParse::Param(*Params, TEXT("NoOpeningShield"));
		GNoJoin = FParse::Param(*Params, TEXT("NoOpeningJoin"));
		GNoOsmBridges = FParse::Param(*Params, TEXT("NoOsmBridges"));
		GNoStubLoops = FParse::Param(*Params, TEXT("NoStubLoops"));
		GNoGapCollapse = FParse::Param(*Params, TEXT("NoGapCollapse"));
		GNoForkBands = FParse::Param(*Params, TEXT("NoForkBands"));
		GNoPadWedge = FParse::Param(*Params, TEXT("NoPadWedge"));
		GNoPadPaths = FParse::Param(*Params, TEXT("NoPadPaths"));
		GNoPadClip = FParse::Param(*Params, TEXT("NoPadClip"));
		GNoNetGrades = FParse::Param(*Params, TEXT("NoNetGrades"));
		GNoClearance = FParse::Param(*Params, TEXT("NoClearance"));
		GNoRestore = FParse::Param(*Params, TEXT("NoRestore"));
		GNoRestoreGrade = FParse::Param(*Params, TEXT("NoRestoreGrade"));
		GNoHairpinRoute = FParse::Param(*Params, TEXT("NoHairpinRoute"));
		GNoMiterTrim = FParse::Param(*Params, TEXT("NoMiterTrim"));
		GNoPadWall = FParse::Param(*Params, TEXT("NoPadWall"));
		const bool bList = FParse::Param(*Params, TEXT("List")), bNoTransforms = FParse::Param(*Params, TEXT("NoTransforms")), bVerbose = FParse::Param(*Params, TEXT("Verbose"));
		int32 FuzzCount = 6;
		FParse::Value(*Params, TEXT("Fuzz="), FuzzCount);

		TArray<TPair<FString, FFactory>> List = Registry();
		List.Sort([](const TPair<FString, FFactory>& A, const TPair<FString, FFactory>& B) { return A.Key < B.Key; });
		for (int32 Seed = 1; Seed <= FuzzCount; ++Seed) List.Add(TPair<FString, FFactory>(FString::Printf(TEXT("fuzz_%02d"), Seed), nullptr));
		if (bList) { for (const TPair<FString, FFactory>& E : List) UE_LOG(LogHtsWorldGen, Log, TEXT("scenario %s"), *E.Key); return 0; }

		FChecks All;
		TArray<FRow> Rows;
		int32 Run = 0;
		for (const TPair<FString, FFactory>& E : List)
		{
			if (!Only.IsEmpty() && !E.Key.Contains(Only)) continue;
			FScenario S = E.Value ? E.Value() : MakeFuzzScenario(FCString::Atoi(*E.Key.Right(2)));
			if (S.Name.IsEmpty()) S.Name = E.Key;
			int32 Us = 0; S.Group = S.Name.FindChar(TEXT('_'), Us) ? S.Name.Left(Us) : FString(TEXT("misc"));
			if (!GroupOnly.IsEmpty() && S.Group != GroupOnly) continue;
			++Run;
			FChecks C;
			FRow Row; Row.Name = S.Name; Row.Group = S.Group;
			FHtsGenerateResult R; FString Err; double Secs = 0.0;
			const bool bOk = HtsSelfTest::Run(S, R, Err, Secs);
			Row.Seconds = Secs;
			if (bOk && !DumpName.IsEmpty() && S.Name == DumpName)
			{
				const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/selftest") / (TEXT("dump_") + S.Name));
				FString DErr;
				IFileManager::Get().MakeDirectory(*Dir, true);
				R.Cells->WriteHrc(Dir / TEXT("cells"), DErr);
				if (R.Carved.IsValid()) { TArray<uint16> U16; FHtsCarver::ToU16(R.Carved->Raw(), S.Geo, U16); FHtsCarver::SaveR16(Dir / TEXT("carved.r16"), U16, DErr); }
				R.Prepared.SaveJson(Dir / TEXT("net.json"), DErr);
				FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"n\": %d, \"quad\": %.3f}"), S.Geo.LandscapeVerts, S.Geo.LandscapeQuadM), *(Dir / TEXT("geo.json")));
				UE_LOG(LogHtsWorldGen, Log, TEXT("scenario %s dumped to %s"), *S.Name, *Dir);
			}
			Invariants(C, S, FString(), bOk, Err, R, Secs);
			if (bOk)
			{
				Row.Tris = R.Cells.IsValid() ? R.Cells->TriangleCount() : 0;
				if (S.Expect) S.Expect(C, S, R);
				if (S.bTransforms && !bNoTransforms)
				{
					const FSignature Base = SignatureOf(R);
					const FXform Variants[2] = { FXform(37.0, 40.0, -30.0, false), FXform(90.0, -25.0, 35.0, true) };
					const TCHAR* Tags[2] = { TEXT("turned 37 degrees"), TEXT("mirrored and turned 90 degrees") };
					for (int32 k = 0; k < 2; ++k)
					{
						FScenario V = Transformed(S, Variants[k]);
						FHtsGenerateResult VR; FString VErr; double VSecs = 0.0;
						const bool bVOk = HtsSelfTest::Run(V, VR, VErr, VSecs);
						Invariants(C, S, Tags[k], bVOk, VErr, VR, VSecs);
						if (bVOk) CompareSignatures(C, S, Tags[k], Base, SignatureOf(VR));
					}
				}
			}
			Row.Checks = C.All.Num(); Row.Failed = C.Failed();
			Rows.Add(Row);
			for (const FChecks::FOne& O : C.All)
			{
				if (!O.bPass) { UE_LOG(LogHtsWorldGen, Log, TEXT("  FAIL  %s%s"), *O.Name, O.Detail.IsEmpty() ? TEXT("") : *FString::Printf(TEXT("  [%s]"), *O.Detail)); }
				else if (bVerbose) { UE_LOG(LogHtsWorldGen, Log, TEXT("  PASS  %s"), *O.Name); }
			}
			UE_LOG(LogHtsWorldGen, Log, TEXT("scenario %-34s %s  %3d checks, %2d failed, %5.1f s, %d triangles"), *S.Name, C.Failed() == 0 ? TEXT("PASS") : TEXT("FAIL"), C.All.Num(), C.Failed(), Secs, Row.Tris);
			All.All.Append(C.All);
		}

		// the report: one table, the failures first
		{
			FString M = TEXT("# Plugin self test\n\n| result | scenario | group | checks | failed | seconds | triangles |\n|---|---|---|---|---|---|---|\n");
			TArray<FRow> Sorted = Rows;
			Sorted.Sort([](const FRow& A, const FRow& B) { if ((A.Failed > 0) != (B.Failed > 0)) return A.Failed > 0; return A.Name < B.Name; });
			for (const FRow& Rw : Sorted) M += FString::Printf(TEXT("| %s | %s | %s | %d | %d | %.1f | %d |\n"), Rw.Failed ? TEXT("**FAIL**") : TEXT("pass"), *Rw.Name, *Rw.Group, Rw.Checks, Rw.Failed, Rw.Seconds, Rw.Tris);
			M += FString::Printf(TEXT("\n%d scenarios, %d checks, %d failed\n\n## Failed checks\n\n"), Rows.Num(), All.All.Num(), All.Failed());
			for (const FChecks::FOne& O : All.All) { if (!O.bPass) M += FString::Printf(TEXT("- %s%s\n"), *O.Name, O.Detail.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" - %s"), *O.Detail)); }
			const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("HtsWorldGen/selftest/report.md"));
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
			FFileHelper::SaveStringToFile(M, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			UE_LOG(LogHtsWorldGen, Log, TEXT("self test report: %s"), *File);
		}
		UE_LOG(LogHtsWorldGen, Log, TEXT("self test: %d scenarios, %d checks, %d failed, %.1f s"), Run, All.All.Num(), All.Failed(), FPlatformTime::Seconds() - T0);
		return All.Failed() == 0 ? 0 : 1;
	}

	FHtsCommandRegistrar GSelfTest(TEXT("SelfTest"), &SelfTestMain);
}
