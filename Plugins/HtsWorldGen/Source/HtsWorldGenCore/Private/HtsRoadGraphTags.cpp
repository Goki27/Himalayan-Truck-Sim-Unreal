#include "HtsRoadGraph.h"

#include "HtsRoadGraphMath.h"
#include "HtsWorldGenCore.h"

using namespace HtsRoadGraphMath;
using namespace HtsGraph;

/**
 * Acceptance tests T18-T20 of the road graph (the tags of the data on the lane graph):
 *  T18 every traffic control node of the input is placed within reach of its junction or road, or listed with the reason, and a node that is listed really has nothing within reach (brute force over every junction / road);
 *  T19 one-way roads have no lane and no connector against the flow, and agree with the one-way direction of the network;
 *  T20 the road keys are unique, a road with a way id is keyed W<id>@<offset>, and the build on one thread (T12) makes the same keys.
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

	/** Distance of a point to the centre line of a road (stations). */
	double DistToRoad(const FHtsGraphRoad& R, const FVector2d& Q)
	{
		double Best = 1e30;
		for (int32 k = 0; k + 1 < R.Stations(); ++k) Best = FMath::Min(Best, PointSegment(Q, FVector2d(R.X[k], R.Y[k]), FVector2d(R.X[k + 1], R.Y[k + 1])));
		return Best;
	}

	EPlaceKind ExpectedPlace(EControlKind K)
	{
		switch (K)
		{
		case EControlKind::Crossing: return EPlaceKind::Crossing;
		case EControlKind::Calming: return EPlaceKind::SpeedBump;
		case EControlKind::Toll: return EPlaceKind::Toll;
		case EControlKind::Gate: return EPlaceKind::Gate;
		default: return EPlaceKind::LevelCrossing;
		}
	}
}

void HtsRoadGraphAudit::RunTags(const FHtsAcceptanceInputs& In, FHtsAcceptanceReport& Out, FHtsQualityReport* Q, const TArray<FString>* SecondKeys)
{
	if (!In.Graph || !In.GraphInputs || !In.GraphInputs->Net) return;
	const FHtsRoadGraph& G = *In.Graph;
	const FHtsRoadGraphInputs& GI = *In.GraphInputs;
	const FHtsRoadGraphOptions& O = GI.Options;
	const FHtsRoadNetwork& Net = *GI.Net;
	const int32 NR = G.Roads.Num(), NC = G.Connectors.Num();
	const int32 Keep = FMath::Max(40, FHtsAcceptance::GetMaxExamples());
	auto NewHits = [&]() { FHits H; H.Keep = Keep; return H; };

	// ======================================================================================= T18 every control is placed within reach of its road, or listed with the reason
	{
		FHits H = NewHits();
		const TArray<FHtsRoadControl>& Controls = O.Controls;
		if (G.ControlNotes.Num() != Controls.Num()) H.Hit(FVector3d::ZeroVector, FString::Printf(TEXT("%d controls in the input, %d accounted for (placed or listed)"), Controls.Num(), G.ControlNotes.Num()));
		for (int32 i = 0; i < Controls.Num() && i < G.ControlNotes.Num(); ++i)
		{
			const FHtsRoadControl& C = Controls[i];
			const FHtsGraphControlNote& N = G.ControlNotes[i];
			const FVector3d At(C.X, C.Y, 0.0);
			const TCHAR* Kind = UTF8_TO_TCHAR(HtsGraph::Name(C.Kind));
			if (N.Index != i || N.Kind != C.Kind) { H.Hit(At, FString::Printf(TEXT("control %d (%s): the report names control %d of kind %s"), i, Kind, N.Index, UTF8_TO_TCHAR(HtsGraph::Name(N.Kind)))); continue; }
			const bool bJunctionKind = C.Kind == EControlKind::Signals || C.Kind == EControlKind::Stop || C.Kind == EControlKind::GiveWay;
			if (N.bPlaced && bJunctionKind)
			{
				if (!G.Junctions.IsValidIndex(N.Junction)) { H.Hit(At, FString::Printf(TEXT("control %d (%s) is placed on junction %d, which does not exist"), i, Kind, N.Junction)); continue; }
				const FHtsGraphJunction& J = G.Junctions[N.Junction];
				const double D = FVector2d::Distance(FVector2d(J.X, J.Y), FVector2d(C.X, C.Y));
				if (D > J.R + O.ControlPadM + 1e-6) { H.Hit(At, FString::Printf(TEXT("control %d (%s) is %.1f m from the centre of its junction, whose pad radius is %.1f m (reach %.1f m)"), i, Kind, D, J.R, J.R + O.ControlPadM)); continue; }
				if (J.Arms.Num() < 3) { H.Hit(At, FString::Printf(TEXT("control %d (%s) is placed on a junction of %d arms"), i, Kind, J.Arms.Num())); continue; }
				if (C.Kind == EControlKind::Signals)
				{
					bool bAll = J.Control == EControl::Signal && G.Signals.IsValidIndex(J.Signal) && G.Signals[J.Signal].Junction == N.Junction;
					for (const FHtsGraphArm& A : J.Arms) bAll &= A.Control == EControl::Signal;
					if (!bAll) H.Hit(At, FString::Printf(TEXT("control %d (signals): junction %d does not carry a signal plan and the signal control on all its arms"), i, N.Junction));
				}
				else
				{
					if (!J.Arms.IsValidIndex(N.Arm)) { H.Hit(At, FString::Printf(TEXT("control %d (%s) names arm %d of a junction of %d arms"), i, Kind, N.Arm, J.Arms.Num())); continue; }
					const FHtsGraphArm& A = J.Arms[N.Arm];
					const EControl Want = C.Kind == EControlKind::Stop ? EControl::Stop : EControl::GiveWay;
					const bool bOk = A.Control == Want || A.Control == EControl::Signal || (Want == EControl::GiveWay && A.Control == EControl::Stop);
					if (!bOk) H.Hit(At, FString::Printf(TEXT("control %d (%s): the arm it was placed on has the control %s"), i, Kind, UTF8_TO_TCHAR(HtsGraph::Name(A.Control))));
					else if (FHtsRoadGraphBuilder::LaneCount(G.Roads[A.Road], A.End, true) <= 0) H.Hit(At, FString::Printf(TEXT("control %d (%s) is placed on an arm that traffic cannot arrive on"), i, Kind));
				}
			}
			else if (N.bPlaced)
			{
				if (!G.Roads.IsValidIndex(N.Road)) { H.Hit(At, FString::Printf(TEXT("control %d (%s) is placed on road %d, which does not exist"), i, Kind, N.Road)); continue; }
				const FHtsGraphRoad& R = G.Roads[N.Road];
				const double D = DistToRoad(R, FVector2d(C.X, C.Y));
				if (D > O.ControlRoadM + 1e-6) { H.Hit(At, FString::Printf(TEXT("control %d (%s) is %.1f m from the road it was placed on (reach %.1f m)"), i, Kind, D, O.ControlRoadM), R.Uid); continue; }
				if (R.IsDeck()) { H.Hit(At, FString::Printf(TEXT("control %d (%s) was placed on a bridge or tunnel"), i, Kind), R.Uid); continue; }
				bool bFound = false;
				const EPlaceKind Want = ExpectedPlace(C.Kind);
				for (const FHtsGraphPlace& P : G.Places) { if (P.Road == N.Road && P.Kind == Want && FVector2d::Distance(FVector2d(P.X, P.Y), FVector2d(C.X, C.Y)) <= O.ControlRoadM + P.Len + 1e-6) { bFound = true; break; } }
				if (!bFound) H.Hit(At, FString::Printf(TEXT("control %d (%s): road %d has no %s place near it"), i, Kind, R.Uid, UTF8_TO_TCHAR(HtsGraph::Name(Want))), R.Uid);
			}
			else
			{
				// listed: a reason, and nothing within reach (a second computation over every junction / road)
				if (N.Why.IsEmpty()) { H.Hit(At, FString::Printf(TEXT("control %d (%s) is neither placed nor listed with a reason"), i, Kind)); continue; }
				if (bJunctionKind && N.Why.StartsWith(TEXT("no junction")))
				{
					double D = 0.0;
					const int32 J = HtsRoadGraphControls::NearestJunction(G, C, O.ControlPadM, 3, &D);
					if (J >= 0) H.Hit(At, FString::Printf(TEXT("control %d (%s) is listed (%s) but junction %d is %.1f m away (reach %.1f m)"), i, Kind, *N.Why, J, D, G.Junctions[J].R + O.ControlPadM));
				}
				else if (!bJunctionKind && (N.Why.StartsWith(TEXT("no road")) || N.Why.StartsWith(TEXT("only a bridge"))))
				{
					double D = 0.0;
					const int32 R = HtsRoadGraphControls::NearestRoad(G, C, O.ControlRoadM, &D);
					if (R >= 0) H.Hit(At, FString::Printf(TEXT("control %d (%s) is listed (%s) but road %d is %.1f m away (reach %.1f m)"), i, Kind, *N.Why, G.Roads[R].Uid, D, O.ControlRoadM), G.Roads[R].Uid);
				}
			}
		}
		Finish(Out, Q, TEXT("T18"), TEXT("every traffic control node (signals, stop, give way, crossing, calming, toll, gate, level crossing) is placed within reach of its junction or road, or listed with the reason"), TEXT("controls"), H, 2, TEXT("graph_control"));
	}

	// ======================================================================================= T19 one-way roads have no lane and no connector against the flow
	{
		FHits H = NewHits();
		for (int32 g = 0; g < NR; ++g)
		{
			const FHtsGraphRoad& R = G.Roads[g];
			const FVector3d At(R.X[0], R.Y[0], R.Z[0]);
			if (R.NetIndex >= 0 && R.NetIndex < Net.Roads.Num())
			{
				const FHtsRoad& NRd = Net.Roads[R.NetIndex];
				const int32 Want = NRd.bDual ? 0 : FMath::Clamp(static_cast<int32>(NRd.OneWayDir), -1, 1);
				if (R.OneWay != Want) H.Hit(At, FString::Printf(TEXT("road %d: one-way %d in the graph, %d in the network"), R.Uid, R.OneWay, Want), R.Uid);
				if (R.Access != NRd.Access) H.Hit(At, FString::Printf(TEXT("road %d: access %d in the graph, %d in the network"), R.Uid, R.Access, NRd.Access), R.Uid);
			}
			if (R.OneWay > 0 && (R.LanesBwd != 0 || R.LanesFwd < 1)) H.Hit(At, FString::Printf(TEXT("road %d is one-way along its points and has %d / %d lanes"), R.Uid, R.LanesFwd, R.LanesBwd), R.Uid);
			if (R.OneWay < 0 && (R.LanesFwd != 0 || R.LanesBwd < 1)) H.Hit(At, FString::Printf(TEXT("road %d is one-way against its points and has %d / %d lanes"), R.Uid, R.LanesFwd, R.LanesBwd), R.Uid);
			if (R.OneWay == 0 && (R.LanesFwd < 1 || R.LanesBwd < 1)) H.Hit(At, FString::Printf(TEXT("road %d is two-way and has %d / %d lanes"), R.Uid, R.LanesFwd, R.LanesBwd), R.Uid);
		}
		for (int32 c = 0; c < NC; ++c)
		{
			const FHtsGraphConnector& C = G.Connectors[c];
			if (!G.Roads.IsValidIndex(C.FromRoad) || !G.Roads.IsValidIndex(C.ToRoad)) continue;
			const FHtsGraphRoad &Ra = G.Roads[C.FromRoad], &Rb = G.Roads[C.ToRoad];
			const FVector3d At(C.Bez[0], C.Bez[1], C.Bez[2]);
			// arriving at the start of a road is travelling against its points; leaving it from its end is travelling against them too
			if ((Ra.OneWay > 0 && C.FromEnd == 0) || (Ra.OneWay < 0 && C.FromEnd == 1)) H.Hit(At, FString::Printf(TEXT("connector %d arrives on one-way road %d against the flow"), c, Ra.Uid), Ra.Uid);
			if ((Rb.OneWay > 0 && C.ToEnd == 1) || (Rb.OneWay < 0 && C.ToEnd == 0)) H.Hit(FVector3d(C.Bez[9], C.Bez[10], C.Bez[11]), FString::Printf(TEXT("connector %d leaves on one-way road %d against the flow"), c, Rb.Uid), Rb.Uid);
		}
		for (const FHtsGraphPlace& P : G.Places)
		{
			if (P.Kind == EPlaceKind::Passing && G.Roads.IsValidIndex(P.Road) && G.Roads[P.Road].OneWay != 0) H.Hit(FVector3d(P.X, P.Y, P.Z), FString::Printf(TEXT("a passing place on one-way road %d"), G.Roads[P.Road].Uid), G.Roads[P.Road].Uid);
		}
		Finish(Out, Q, TEXT("T19"), TEXT("one-way roads have no lane and no connector against the flow, and agree with the network (no passing places on them)"), TEXT("faults"), H, 3, TEXT("graph_oneway"));
	}

	// ======================================================================================= T20 keys are unique, a way id gives the key W<id>@<offset>, and a second build makes the same keys
	{
		FHits H = NewHits();
		TSet<FString> Seen;
		for (int32 g = 0; g < NR; ++g)
		{
			const FHtsGraphRoad& R = G.Roads[g];
			const FVector3d At(R.X[0], R.Y[0], R.Z[0]);
			if (R.Key.IsEmpty()) { H.Hit(At, FString::Printf(TEXT("road %d has no key"), R.Uid), R.Uid); continue; }
			if (Seen.Contains(R.Key)) H.Hit(At, FString::Printf(TEXT("the key %s is used by more than one road (road %d)"), *R.Key, R.Uid), R.Uid);
			Seen.Add(R.Key);
			if (R.NetIndex >= 0 && R.NetIndex < Net.Roads.Num() && Net.Roads[R.NetIndex].WayId != 0)
			{
				const FHtsRoad& NRd = Net.Roads[R.NetIndex];
				const FString Base = FString::Printf(TEXT("W%lld@%d"), NRd.WayId, FMath::RoundToInt(NRd.WayLow()));
				bool bOk = R.Key == Base;
				if (!bOk && R.Key.StartsWith(Base + TEXT(".")))
				{
					const FString Tail = R.Key.Mid(Base.Len() + 1);
					bOk = Tail.Len() > 0 && Tail.IsNumeric() && !Tail.Contains(TEXT("-")) && !Tail.Contains(TEXT("."));
				}
				if (!bOk) H.Hit(At, FString::Printf(TEXT("road %d has the key %s, its way %lld at offset %.1f m asks for %s"), R.Uid, *R.Key, NRd.WayId, NRd.WayLow(), *Base), R.Uid);
			}
		}
		if (SecondKeys)
		{
			if (SecondKeys->Num() != NR) H.Hit(FVector3d::ZeroVector, FString::Printf(TEXT("the build on one thread has %d roads, the first %d"), SecondKeys->Num(), NR));
			else
			{
				for (int32 g = 0; g < NR; ++g)
				{
					if ((*SecondKeys)[g] != G.Roads[g].Key) H.Hit(FVector3d(G.Roads[g].X[0], G.Roads[g].Y[0], G.Roads[g].Z[0]), FString::Printf(TEXT("road %d: the key is %s, the build on one thread made %s"), G.Roads[g].Uid, *G.Roads[g].Key, *(*SecondKeys)[g]), G.Roads[g].Uid);
				}
			}
		}
		Finish(Out, Q, TEXT("T20"), TEXT("road keys are unique, a road with a way id is keyed W, the way id, @ and the offset in metres, and a second build makes the same keys"), TEXT("faults"), H, 3, TEXT("graph_key"));
	}
}
