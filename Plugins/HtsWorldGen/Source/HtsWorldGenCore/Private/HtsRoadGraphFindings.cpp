#include "HtsRoadGraph.h"

#include "Async/ParallelFor.h"
#include "HtsRoadClasses.h"
#include "HtsRoadGraphMath.h"
#include "HtsWorldGenCore.h"

using namespace HtsRoadGraphMath;
using namespace HtsGraph;

/**
 * Acceptance tests T21-T24 of the road graph (what the traffic core found when it drove 300-600 vehicles on the real graph):
 *  T21 the speed limit of every connector follows from the bend of its path (worked out here from a polyline of 64 segments, the bend averaged over a vehicle length) and stays between the floor and the roads' limits; no path
 *      loops (length at most twice the chord);
 *  T22 no road has both ends at one junction (a loop: a vehicle on it is its own rival at the junction);
 *  T23 a joint is marked "through" exactly when it is the plain continuation of one road into the other (worked out again from the roads' lanes and headings);
 *  T24 no connector climbs more than 35 % over any 5 m of its path (the lane drive of the whole map stopped at a left turn of 5 m over 3.6 m of rise: the chord between the mouths of two switchback legs).
 */
namespace
{
	struct FHits
	{
		int32 Count = 0;
		TArray<FVector3d> At;
		TArray<FString> Text;
		TArray<int32> Road;
		int32 Keep = 40;
		void Hit(const FVector3d& P, const FString& T, int32 RoadUid = -1)
		{
			++Count;
			if (At.Num() < Keep) { At.Add(P); Text.Add(T); Road.Add(RoadUid); }
		}
		void Merge(const FHits& O)
		{
			Count += O.Count;
			for (int32 i = 0; i < O.At.Num() && At.Num() < Keep; ++i) { At.Add(O.At[i]); Text.Add(O.Text[i]); Road.Add(O.Road[i]); }
		}
	};

	void Finish(FHtsAcceptanceReport& Out, FHtsQualityReport* Q, const TCHAR* Id, const TCHAR* Name, const TCHAR* Unit, const FHits& H, int32 Severity, const TCHAR* Kind)
	{
		FHtsTestResult T;
		T.Id = Id; T.Group = TEXT("graph"); T.Name = Name; T.Value = H.Count; T.Limit = 0; T.Unit = Unit; T.bCritical = false;
		T.bPass = H.Count == 0;
		for (int32 i = 0; i < FMath::Min(3, H.At.Num()); ++i) T.Examples += FString::Printf(TEXT("%s(%.0f, %.0f) "), i ? TEXT("; ") : TEXT(""), H.At[i].X, H.At[i].Y);
		if (!T.bPass && H.Text.Num() > 0) T.Examples += FString::Printf(TEXT(" -- %s"), *H.Text[0].Left(230));
		Out.Tests.Add(T);
		if (!T.bPass && Q)
		{
			for (int32 i = 0; i < H.At.Num(); ++i) Q->Add(Kind, Severity, H.At[i], TEXT("test"), FString::Printf(TEXT("[%s] %s"), Id, *H.Text[i]), 0.0, H.Road[i]);
		}
	}

	/** Lanes that arrive at (bArrival) or leave from one end of a road, counted from the road's lane counts. */
	int32 LanesAt(const FHtsGraphRoad& R, int32 End, bool bArrival)
	{
		const bool bForward = (End == 1) == bArrival;
		return bForward ? R.LanesFwd : R.LanesBwd;
	}

	/** The speed a path allows: the largest turning (sum of the heading changes) over a window of TurnWindowM (a vehicle's length) along the path, 3 m/s2 lateral; worked out from a polyline of 64 segments whose segment headings (at the segments' middles) are
	 *  unwrapped and interpolated at the window's ends. A path shorter than TurnMinPathM has no bend. */
	double WindowedSpeedKmh(const FHtsGraphConnector& C, const FHtsRoadGraphOptions& O, double& OutLen, double& OutChord)
	{
		const int32 Ns = 64;
		TArray<FVector2d> P;
		P.SetNumUninitialized(Ns + 1);
		for (int32 i = 0; i <= Ns; ++i) { const FVector3d Q = Bezier(C.Bez, static_cast<double>(i) / Ns); P[i] = FVector2d(Q.X, Q.Y); }
		TArray<double> Mid, Un;
		Mid.SetNumUninitialized(Ns); Un.SetNumUninitialized(Ns);
		double Acc = 0.0, Prev = 0.0;
		for (int32 i = 0; i < Ns; ++i)
		{
			const FVector2d D = P[i + 1] - P[i];
			const double H = FMath::Atan2(D.Y, D.X);
			Mid[i] = Acc + 0.5 * D.Size();
			Un[i] = i == 0 ? 0.0 : Un[i - 1] + FMath::Abs(WrapPi(H - Prev));
			Prev = H;
			Acc += D.Size();
		}
		OutLen = Acc;
		OutChord = FVector2d::Distance(P[0], P[Ns]);
		const double Span = Mid[Ns - 1] - Mid[0];
		if (Acc < O.TurnMinPathM || Span < 1e-6) return 1e9;
		const double Window = FMath::Min(O.TurnWindowM, Span);
		int32 J = 0;
		auto UnAt = [&](double Sx)
		{
			while (J + 1 < Ns - 1 && Mid[J + 1] < Sx) ++J;
			const double Den = Mid[J + 1] - Mid[J];
			return Un[J] + (Un[J + 1] - Un[J]) * (Den > 1e-9 ? FMath::Clamp((Sx - Mid[J]) / Den, 0.0, 1.0) : 0.0);
		};
		double MaxK = 0.0;
		for (int32 i = 0; i < Ns; ++i)
		{
			const double S1 = Mid[i] + Window;
			if (S1 > Mid[Ns - 1] + 1e-9) break;
			MaxK = FMath::Max(MaxK, FMath::Abs(UnAt(S1) - Un[i]) / Window);
		}
		J = 0;
		MaxK = FMath::Max(MaxK, FMath::Abs(Un[Ns - 1] - UnAt(Mid[Ns - 1] - Window)) / Window);
		return MaxK > 1e-6 ? 3.6 * FMath::Sqrt(O.LateralAccel / MaxK) : 1e9;
	}
}

void HtsRoadGraphAudit::RunFindings(const FHtsAcceptanceInputs& In, FHtsAcceptanceReport& Out, FHtsQualityReport* Q)
{
	if (!In.Graph || !In.GraphInputs) return;
	const FHtsRoadGraph& G = *In.Graph;
	const FHtsRoadGraphOptions& O = In.GraphInputs->Options;
	const int32 NR = G.Roads.Num(), NC = G.Connectors.Num(), NJ = G.Junctions.Num();
	const int32 Keep = FMath::Max(40, FHtsAcceptance::GetMaxExamples());
	auto NewHits = [&]() { FHits H; H.Keep = Keep; return H; };

	// ======================================================================================= T21 connector speeds follow from the bend, no path loops
	{
		TArray<FHits> Per;
		Per.SetNum(NC);
		ParallelFor(NC, [&](int32 c)
		{
			const FHtsGraphConnector& C = G.Connectors[c];
			if (!G.Roads.IsValidIndex(C.FromRoad) || !G.Roads.IsValidIndex(C.ToRoad)) return;
			Per[c].Keep = Keep;
			const FVector3d At(C.Bez[0], C.Bez[1], C.Bez[2]);
			double Len = 0.0, Chord = 0.0;
			const double Expected = WindowedSpeedKmh(C, O, Len, Chord);
			const double Vroads = FMath::Min(G.Roads[C.FromRoad].SpeedKmh, G.Roads[C.ToRoad].SpeedKmh);
			// a path may be longer than twice its chord where it goes through the node because the chord would climb a cliff (the switchback rule of the connectors, HairpinChordGrade): up to 1.5 x the way over the node
			double Allowed = 2.0 * Chord;
			if (O.HairpinChordGrade > 0.0 && G.Junctions.IsValidIndex(C.J) && FMath::Abs(C.Bez[11] - C.Bez[2]) > O.HairpinChordGrade * Chord
				&& FMath::Abs(WrapPi(FMath::Atan2(C.Bez[10] - C.Bez[7], C.Bez[9] - C.Bez[6]) - FMath::Atan2(C.Bez[4] - C.Bez[1], C.Bez[3] - C.Bez[0]))) > FMath::DegreesToRadians(O.HairpinTurnDeg))
			{
				const FVector2d Cn(G.Junctions[C.J].X, G.Junctions[C.J].Y);
				Allowed = FMath::Max(Allowed, 1.5 * (FVector2d::Distance(FVector2d(C.Bez[0], C.Bez[1]), Cn) + FVector2d::Distance(Cn, FVector2d(C.Bez[9], C.Bez[10]))));
			}
			double V = FMath::Min(Vroads, Expected);
			if (C.Kind == EConnectorKind::UTurn) V = FMath::Min(V, O.UTurnMaxKmh);
			V = FMath::Max(V, FMath::Min(O.MinTurnKmh, Vroads));
			if (FMath::Abs(C.VmaxKmh - V) > FMath::Max(2.0, 0.3 * V))
				Per[c].Hit(At, FString::Printf(TEXT("connector %d (%s, junction %d): speed limit %.1f km/h, the bend of its path allows %.1f km/h (roads %.0f km/h, floor %.0f km/h)"), c, UTF8_TO_TCHAR(HtsGraph::Name(C.Kind)), C.J, C.VmaxKmh, V, Vroads, O.MinTurnKmh));
			else if (C.VmaxKmh > Vroads + 1e-6 || C.VmaxKmh < 1.0)
				Per[c].Hit(At, FString::Printf(TEXT("connector %d: speed limit %.1f km/h with roads at %.0f km/h"), c, C.VmaxKmh, Vroads));
			else if (C.Kind != EConnectorKind::UTurn && Chord >= 3.0 && Len > Allowed)
				Per[c].Hit(At, FString::Printf(TEXT("connector %d (%s, junction %d): the path is %.1f m long between points %.1f m apart (it loops)"), c, UTF8_TO_TCHAR(HtsGraph::Name(C.Kind)), C.J, Len, Chord));
		});
		FHits H = NewHits();
		for (int32 c = 0; c < NC; ++c) H.Merge(Per[c]);
		Finish(Out, Q, TEXT("T21"), TEXT("connector speed limits follow from the bend of the path (averaged over a vehicle length, 3 m/s2, floor and road limits) and no path loops (length at most twice the chord)"), TEXT("connectors"), H, 2, TEXT("graph_connector_speed"));
	}

	// ======================================================================================= T22 no road has both ends at one junction
	{
		FHits H = NewHits();
		for (int32 g = 0; g < NR; ++g)
		{
			const FHtsGraphRoad& R = G.Roads[g];
			if (R.FromJ >= 0 && R.FromJ == R.ToJ)
				H.Hit(FVector3d(R.X[R.Stations() / 2], R.Y[R.Stations() / 2], R.Z[R.Stations() / 2]), FString::Printf(TEXT("%s road %d is a loop of %.1f m: both ends are at junction %d"), *FHtsRoadClasses::Get(R.Cls).Name, R.Uid, R.Length(), R.FromJ), R.Uid);
		}
		Finish(Out, Q, TEXT("T22"), TEXT("(note) no road has both ends at one junction (a vehicle on such a loop is its own rival at the junction)"), TEXT("roads"), H, 1, TEXT("graph_loop_road"));
	}

	// ======================================================================================= T23 a joint is "through" exactly when it is the plain continuation of one road into the other
	{
		FHits H = NewHits();
		const double MaxTurn = FMath::DegreesToRadians(O.ThroughMaxTurnDeg);
		for (int32 j = 0; j < NJ; ++j)
		{
			const FHtsGraphJunction& J = G.Junctions[j];
			const FVector3d At(J.X, J.Y, J.Z);
			bool bExpected = false;
			if (J.Kind == EJunctionKind::Joint && J.Arms.Num() == 2 && J.Arms[0].Road != J.Arms[1].Road && G.Roads.IsValidIndex(J.Arms[0].Road) && G.Roads.IsValidIndex(J.Arms[1].Road))
			{
				const FHtsGraphArm &A = J.Arms[0], &B = J.Arms[1];
				const FHtsGraphRoad &Ra = G.Roads[A.Road], &Rb = G.Roads[B.Road];
				// the heading of the way a vehicle leaves the junction over B, from the road itself (the end station), not from the arm record
				const int32 Ma = A.End == 1 ? Ra.Stations() - 1 : 0, Mb = B.End == 1 ? Rb.Stations() - 1 : 0;
				const double HIntoA = A.End == 1 ? Ra.Hdg[Ma] : Ra.Hdg[Ma] + PI;               // heading of the direction into the junction over A
				const double HOutB = B.End == 0 ? Rb.Hdg[Mb] : Rb.Hdg[Mb] + PI;                 // heading of the direction out of the junction over B
				bExpected = Ra.bRoundabout == Rb.bRoundabout
					&& LanesAt(Ra, A.End, true) == LanesAt(Rb, B.End, false) && LanesAt(Rb, B.End, true) == LanesAt(Ra, A.End, false) && LanesAt(Ra, A.End, true) + LanesAt(Rb, B.End, true) > 0
					&& FMath::Abs(WrapPi(HOutB - HIntoA)) <= MaxTurn;
			}
			if (J.bThrough != bExpected)
				H.Hit(At, FString::Printf(TEXT("junction %d (%s, %d arms): marked through %d, the roads' lanes and headings say %d"), j, UTF8_TO_TCHAR(HtsGraph::Name(J.Kind)), J.Arms.Num(), J.bThrough ? 1 : 0, bExpected ? 1 : 0));
		}
		Finish(Out, Q, TEXT("T23"), TEXT("a joint is marked through exactly when it is the plain continuation of one road into the other (same lanes, one-way and roundabout flags, a turn of at most 35 degrees)"), TEXT("junctions"), H, 3, TEXT("graph_through"));
	}
	// ======================================================================================= T24 no connector climbs more than PathGradeMax over any PathGradeWindowM of its path
	{
		TArray<FHits> Per;
		Per.SetNum(NC);
		ParallelFor(NC, [&](int32 c)
		{
			const FHtsGraphConnector& C = G.Connectors[c];
			Per[c].Keep = Keep;
			const int32 Ns = 32;
			FVector3d P[Ns + 1];
			double S[Ns + 1];
			S[0] = 0.0;
			for (int32 i = 0; i <= Ns; ++i) { P[i] = Bezier(C.Bez, static_cast<double>(i) / Ns); if (i) S[i] = S[i - 1] + FVector2d::Distance(FVector2d(P[i].X, P[i].Y), FVector2d(P[i - 1].X, P[i - 1].Y)); }
			if (S[Ns] < 2.0) return;                                                 // (a joint whose road ends coincide has no path to climb)
			const double Window = FMath::Min(O.PathGradeWindowM, S[Ns]);
			double Worst = 0.0;
			int32 WorstAt = 0;
			for (int32 a = 0, b = 0; a <= Ns; ++a)
			{
				while (b < Ns && S[b] - S[a] < Window) ++b;
				if (S[b] - S[a] < 0.5 * Window) break;
				const double Grade = FMath::Abs(P[b].Z - P[a].Z) / (S[b] - S[a]);
				if (Grade > Worst) { Worst = Grade; WorstAt = a; }
			}
			if (Worst > O.PathGradeMax)
				Per[c].Hit(P[WorstAt], FString::Printf(TEXT("connector %d (%s, junction %d): the path climbs %.0f %% over %.1f m (%.1f m long, from %.2f to %.2f m)"), c, UTF8_TO_TCHAR(HtsGraph::Name(C.Kind)), C.J, 100.0 * Worst, Window, S[Ns], C.Bez[2], C.Bez[11]));
		});
		FHits H = NewHits();
		for (int32 c = 0; c < NC; ++c) H.Merge(Per[c]);
		Finish(Out, Q, TEXT("T24"), TEXT("no connector climbs more than 35 % over any 5 m of its path (a vehicle on the lane stops at the wall between the mouths of two arms at different heights)"), TEXT("connectors"), H, 2, TEXT("graph_connector_grade"));
	}
	// ======================================================================================= T25 a path between two roads that turn leaves and enters along their courses, with a length of its own
	// (D82: at a sharp joint the end rows of the two strips were turned to the miter while their centre lines ran on to the corner; the lanes met on the miter line and the path between them was a few
	// centimetres long, heading neither way, for a turn of up to 120 degrees: a bus pivoted 117 degrees in 0.3 s, and the traffic core's lane ended 1-2 m from where the path began)
	{
		// the direction of increasing s at one end of a road: the chord of its centre line over the last 4 m (half the road if shorter), as the strip takes its end tangent (HtsStripMath::Tangents); not the station heading, which a miter turns
		auto CourseAtEnd = [](const FHtsGraphRoad& R, int32 End) -> FVector2d
		{
			const int32 N = R.Stations();
			if (N < 2) return FVector2d(1.0, 0.0);
			const int32 A = End == 0 ? 0 : N - 1, Step = End == 0 ? 1 : -1;
			int32 B = A + Step;
			const double Reach = FMath::Min(4.0, 0.5 * R.Length());
			while (B + Step >= 0 && B + Step < N && FMath::Abs(R.S[B] - R.S[A]) < Reach) B += Step;
			const FVector2d D(R.X[B] - R.X[A], R.Y[B] - R.Y[A]);
			return (End == 0 ? D : -D).GetSafeNormal();
		};
		auto Deg = [](const FVector2d& A, const FVector2d& B) { return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2d::DotProduct(A.GetSafeNormal(), B.GetSafeNormal()), -1.0, 1.0))); };
		TArray<FHits> Per;
		Per.SetNum(NC);
		ParallelFor(NC, [&](int32 c)
		{
			const FHtsGraphConnector& C = G.Connectors[c];
			if (C.Kind == EConnectorKind::UTurn || !G.Roads.IsValidIndex(C.FromRoad) || !G.Roads.IsValidIndex(C.ToRoad)) return;
			Per[c].Keep = Keep;
			const FVector2d In = CourseAtEnd(G.Roads[C.FromRoad], C.FromEnd) * (C.FromEnd == 1 ? 1.0 : -1.0);          // the way of travel into the junction and out of it
			const FVector2d Away = CourseAtEnd(G.Roads[C.ToRoad], C.ToEnd) * (C.ToEnd == 0 ? 1.0 : -1.0);
			const double Turn = Deg(In, Away);
			if (Turn < 30.0) return;
			const FVector2d P0(C.Bez[0], C.Bez[1]), P1(C.Bez[3], C.Bez[4]), P2(C.Bez[6], C.Bez[7]), P3(C.Bez[9], C.Bez[10]);
			const FVector2d T0 = (P1 - P0).SizeSquared() > 1e-6 ? P1 - P0 : P3 - P0, T3 = (P3 - P2).SizeSquared() > 1e-6 ? P3 - P2 : P3 - P0;
			double Len = 0.0;
			FVector3d Prev = Bezier(C.Bez, 0.0);
			for (int32 i = 1; i <= 32; ++i) { const FVector3d Qp = Bezier(C.Bez, i / 32.0); Len += FVector2d::Distance(FVector2d(Qp.X, Qp.Y), FVector2d(Prev.X, Prev.Y)); Prev = Qp; }
			const double Dev0 = Deg(T0, In), Dev3 = Deg(T3, Away);
			if (Len < 1.5 || Dev0 > 20.0 || Dev3 > 20.0)
				Per[c].Hit(FVector3d(P0.X, P0.Y, C.Bez[2]), FString::Printf(TEXT("connector %d (%s, junction %d): the roads turn %.0f degrees, the path is %.2f m long and leaves %.0f / enters %.0f degrees off their courses"), c, UTF8_TO_TCHAR(HtsGraph::Name(C.Kind)), C.J, Turn, Len, Dev0, Dev3));
		});
		FHits H = NewHits();
		for (int32 c = 0; c < NC; ++c) H.Merge(Per[c]);
		Finish(Out, Q, TEXT("T25"), TEXT("a path between two roads that turn 30 degrees or more leaves and enters along their courses (within 20 degrees) and is at least 1.5 m long (a vehicle turns with the road, it does not pivot at a joint)"), TEXT("connectors"), H, 2, TEXT("graph_connector_kink"));
	}
}
