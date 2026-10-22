#include "HtsRoadGraph.h"

#include "HtsRoadGraphMath.h"
#include "HtsWorldGenCore.h"
#include "Misc/FileHelper.h"
#include "RapidJsonIncludes.h"

using namespace HtsRoadGraphMath;
using namespace HtsGraph;

/**
 * Traffic controls on the lane graph (step 2 of stage N14). The extractor writes the control nodes of OpenStreetMap (traffic signals, stop and give-way signs, crossings, toll booths, gates, level crossings,
 * traffic calming) into controls.json in game metres; here every node is snapped to the graph:
 *  - signals: the junction (three arms or more) whose centre is nearest within its pad radius + ControlPadM: the junction and every arm take the control "signal" and a signal plan is made;
 *  - stop, give way: the same junction, then one arm of it: the arm whose road carries one of the node's way ids, else the arm whose end is nearest to the node; the arm takes the control and ranks below the
 *    arms that have none (the rank rule of the junction: the road that gives way has the lower priority);
 *  - crossing, calming, toll, gate, level crossing: a place on the nearest road within ControlRoadM (a deck is never chosen).
 * A node that fits nowhere is listed with the reason (FHtsGraphControlNote); test T18 checks the placing against a second computation. Every choice is a minimum over a fixed order (distance, then index), so the same input gives the same graph.
 */

// ============================================================================================================================================================ names
namespace
{
	const char* const GControlKindNames[] = { "signals", "stop", "give_way", "crossing", "calming", "toll", "gate", "level_crossing", "camera" };
}

const char* HtsGraph::Name(EControlKind V) { return GControlKindNames[static_cast<int32>(V)]; }

bool HtsGraph::FromName(const char* S, EControlKind& Out)
{
	if (!S) return false;
	for (int32 i = 0; i < UE_ARRAY_COUNT(GControlKindNames); ++i) { if (FCStringAnsi::Strcmp(S, GControlKindNames[i]) == 0) { Out = static_cast<EControlKind>(i); return true; } }
	return false;
}

// ============================================================================================================================================================ the file
namespace
{
	bool KindFromText(const FString& In, EControlKind& Out)
	{
		const FString S = In.ToLower();
		struct FAlias { const TCHAR* Text; EControlKind Kind; };
		static const FAlias Aliases[] = {
			{ TEXT("signals"), EControlKind::Signals }, { TEXT("signal"), EControlKind::Signals }, { TEXT("traffic_signals"), EControlKind::Signals },
			{ TEXT("stop"), EControlKind::Stop },
			{ TEXT("give_way"), EControlKind::GiveWay }, { TEXT("giveway"), EControlKind::GiveWay },
			{ TEXT("crossing"), EControlKind::Crossing },
			{ TEXT("calming"), EControlKind::Calming }, { TEXT("traffic_calming"), EControlKind::Calming }, { TEXT("speedbump"), EControlKind::Calming }, { TEXT("speed_bump"), EControlKind::Calming },
			{ TEXT("toll"), EControlKind::Toll }, { TEXT("toll_booth"), EControlKind::Toll }, { TEXT("toll_gantry"), EControlKind::Toll },
			{ TEXT("gate"), EControlKind::Gate }, { TEXT("lift_gate"), EControlKind::Gate },
			{ TEXT("level_crossing"), EControlKind::LevelCrossing }, { TEXT("levelcrossing"), EControlKind::LevelCrossing }, { TEXT("railway_crossing"), EControlKind::LevelCrossing },
			{ TEXT("camera"), EControlKind::Camera }, { TEXT("speed_camera"), EControlKind::Camera },
		};
		for (const FAlias& A : Aliases) { if (S == A.Text) { Out = A.Kind; return true; } }
		return false;
	}

	int64 AsInt64(const rapidjson::Value& V)
	{
		if (V.IsInt64()) return V.GetInt64();
		if (V.IsUint64()) return static_cast<int64>(V.GetUint64());
		return V.IsNumber() ? static_cast<int64>(V.GetDouble()) : 0;
	}
}

bool HtsRoadGraphControls::Load(const FString& File, TArray<FHtsRoadControl>& Out, int32& OutSkipped, FString& OutError)
{
	Out.Reset();
	OutSkipped = 0;
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *File)) { OutError = FString::Printf(TEXT("cannot read %s"), *File); return false; }
	Bytes.Add(0);
	rapidjson::Document Doc;
	Doc.ParseInsitu(reinterpret_cast<char*>(Bytes.GetData()));
	if (Doc.HasParseError()) { OutError = FString::Printf(TEXT("%s: JSON error at byte %d"), *File, static_cast<int32>(Doc.GetErrorOffset())); return false; }
	const rapidjson::Value* List = nullptr;
	if (Doc.IsArray()) List = &Doc;
	else if (Doc.IsObject())
	{
		const auto It = Doc.FindMember("controls");
		if (It != Doc.MemberEnd() && It->value.IsArray()) List = &It->value;
	}
	if (!List) { OutError = FString::Printf(TEXT("%s: no controls array"), *File); return false; }
	Out.Reserve(List->Size());
	for (const rapidjson::Value& E : List->GetArray())
	{
		FHtsRoadControl C;
		const auto X = E.IsObject() ? E.FindMember("x") : E.MemberEnd();
		const auto Y = E.IsObject() ? E.FindMember("y") : E.MemberEnd();
		const auto K = E.IsObject() ? E.FindMember("kind") : E.MemberEnd();
		if (!E.IsObject() || X == E.MemberEnd() || Y == E.MemberEnd() || K == E.MemberEnd() || !X->value.IsNumber() || !Y->value.IsNumber() || !K->value.IsString()) { ++OutSkipped; continue; }
		C.X = X->value.GetDouble(); C.Y = Y->value.GetDouble();
		if (!FMath::IsFinite(C.X) || !FMath::IsFinite(C.Y) || !KindFromText(FString(UTF8_TO_TCHAR(K->value.GetString())), C.Kind)) { ++OutSkipped; continue; }
		const auto D = E.FindMember("dir");
		if (D != E.MemberEnd())
		{
			if (D->value.IsNumber()) C.Dir = FMath::Clamp(static_cast<int32>(D->value.GetDouble()), -1, 1);
			else if (D->value.IsString())
			{
				const FString S = FString(UTF8_TO_TCHAR(D->value.GetString())).ToLower();
				C.Dir = S == TEXT("forward") ? 1 : (S == TEXT("backward") ? -1 : 0);
			}
		}
		const auto Ws = E.FindMember("ways");
		if (Ws != E.MemberEnd() && Ws->value.IsArray()) { for (const rapidjson::Value& W : Ws->value.GetArray()) { if (W.IsNumber()) C.Ways.Add(AsInt64(W)); } }
		const auto Id = E.FindMember("id");
		if (Id != E.MemberEnd() && Id->value.IsNumber()) C.Node = AsInt64(Id->value);
		Out.Add(MoveTemp(C));
	}
	return true;
}

// ============================================================================================================================================================ junction controls
namespace
{
	struct FJunctionGrid
	{
		static constexpr double Cell = 128.0;
		TMap<FIntPoint, TArray<int32>> Cells;
		static FIntPoint CellOf(double X, double Y) { return FIntPoint(FMath::FloorToInt(X / Cell), FMath::FloorToInt(Y / Cell)); }
		void Build(const FHtsRoadGraph& G, int32 MinArms)
		{
			for (int32 j = 0; j < G.Junctions.Num(); ++j) { if (G.Junctions[j].Arms.Num() >= MinArms) Cells.FindOrAdd(CellOf(G.Junctions[j].X, G.Junctions[j].Y)).Add(j); }
		}
		/** The junction with the smallest (distance - radius) among those within radius + PadM; ties go to the nearer centre, then the lower index. */
		int32 Nearest(const FHtsRoadGraph& G, double X, double Y, double PadM, double* OutDist) const
		{
			const FIntPoint C = CellOf(X, Y);
			int32 Best = -1;
			double BestExcess = 1e30, BestD = 1e30;
			for (int32 dx = -1; dx <= 1; ++dx) for (int32 dy = -1; dy <= 1; ++dy)
			{
				const TArray<int32>* L = Cells.Find(FIntPoint(C.X + dx, C.Y + dy));
				if (!L) continue;
				for (int32 j : *L)
				{
					const FHtsGraphJunction& J = G.Junctions[j];
					const double D = FVector2d::Distance(FVector2d(J.X, J.Y), FVector2d(X, Y));
					if (D > J.R + PadM) continue;
					const double Excess = D - J.R;
					if (Excess < BestExcess - 1e-9 || (FMath::Abs(Excess - BestExcess) <= 1e-9 && (D < BestD - 1e-9 || (FMath::Abs(D - BestD) <= 1e-9 && j < Best)))) { Best = j; BestExcess = Excess; BestD = D; }
				}
			}
			if (OutDist) *OutDist = BestD;
			return Best;
		}
	};

	int32 ArrivalLanes(const FHtsRoadGraph& G, const FHtsGraphArm& A) { return FHtsRoadGraphBuilder::LaneCount(G.Roads[A.Road], A.End, true); }

	int32 ArmsWithArrival(const FHtsRoadGraph& G, const FHtsGraphJunction& J)
	{
		int32 N = 0;
		for (const FHtsGraphArm& A : J.Arms) { if (ArrivalLanes(G, A) > 0) ++N; }
		return N;
	}
}

int32 HtsRoadGraphControls::NearestJunction(const FHtsRoadGraph& G, const FHtsRoadControl& C, double PadM, int32 MinArms, double* OutDistM)
{
	int32 Best = -1;
	double BestExcess = 1e30, BestD = 1e30;
	for (int32 j = 0; j < G.Junctions.Num(); ++j)
	{
		const FHtsGraphJunction& J = G.Junctions[j];
		if (J.Arms.Num() < MinArms) continue;
		const double D = FVector2d::Distance(FVector2d(J.X, J.Y), FVector2d(C.X, C.Y));
		if (D > J.R + PadM) continue;
		const double Excess = D - J.R;
		if (Excess < BestExcess - 1e-9 || (FMath::Abs(Excess - BestExcess) <= 1e-9 && D < BestD - 1e-9)) { Best = j; BestExcess = Excess; BestD = D; }
	}
	if (OutDistM) *OutDistM = BestD;
	return Best;
}

int32 HtsRoadGraphControls::NearestRoad(const FHtsRoadGraph& G, const FHtsRoadControl& C, double ReachM, double* OutDistM)
{
	int32 Best = -1;
	double BestD = 1e30;
	const FVector2d Q(C.X, C.Y);
	for (int32 g = 0; g < G.Roads.Num(); ++g)
	{
		const FHtsGraphRoad& R = G.Roads[g];
		if (R.IsDeck()) continue;
		for (int32 k = 0; k + 1 < R.Stations(); ++k)
		{
			const double D = PointSegment(Q, FVector2d(R.X[k], R.Y[k]), FVector2d(R.X[k + 1], R.Y[k + 1]));
			if (D <= ReachM && D < BestD - 1e-9) { Best = g; BestD = D; }
		}
	}
	if (OutDistM) *OutDistM = BestD;
	return Best;
}

void HtsRoadGraphControls::AttachToJunctions(const FHtsRoadGraphInputs& In, FHtsRoadGraph& G, FHtsRoadGraphStats& Stats)
{
	const TArray<FHtsRoadControl>& Controls = In.Options.Controls;
	G.ControlNotes.Reset();
	G.ControlNotes.SetNum(Controls.Num());
	Stats.ControlsIn = Controls.Num();
	for (int32 i = 0; i < Controls.Num(); ++i)
	{
		FHtsGraphControlNote& N = G.ControlNotes[i];
		N.Index = i; N.Kind = Controls[i].Kind; N.X = Controls[i].X; N.Y = Controls[i].Y;
	}
	if (Controls.Num() == 0) return;
	FJunctionGrid Grid;
	Grid.Build(G, 3);
	const FHtsRoadNetwork& Net = *In.Net;
	TSet<int64> Explicit;                                                  // (junction << 8) | arm: arms that a stop or give-way node named
	TArray<int32> Touched;                                                 // junctions that have such an arm, in the order they were found
	for (int32 i = 0; i < Controls.Num(); ++i)
	{
		const FHtsRoadControl& C = Controls[i];
		if (C.Kind != EControlKind::Signals && C.Kind != EControlKind::Stop && C.Kind != EControlKind::GiveWay) continue;
		FHtsGraphControlNote& N = G.ControlNotes[i];
		double D = 0.0;
		const int32 Ji = Grid.Nearest(G, C.X, C.Y, In.Options.ControlPadM, &D);
		if (Ji < 0) { N.Why = FString::Printf(TEXT("no junction of three arms or more within its pad radius + %.0f m"), In.Options.ControlPadM); continue; }
		FHtsGraphJunction& J = G.Junctions[Ji];
		N.Junction = Ji; N.DistM = D;
		if (ArmsWithArrival(G, J) < 3) { N.Junction = -1; N.Why = TEXT("the junction has fewer than three arms that traffic can arrive on (one-way roads)"); continue; }
		if (C.Kind == EControlKind::Signals)
		{
			J.Control = EControl::Signal;
			for (FHtsGraphArm& A : J.Arms) A.Control = EControl::Signal;
			N.bPlaced = true;
			continue;
		}
		// the arm: the road that carries the node (way ids), else the arm whose end is nearest to the node
		auto Pick = [&](bool bByWay) -> int32
		{
			int32 Best = -1;
			double BestD = 1e30;
			int32 BestRank = -1;
			for (int32 a = 0; a < J.Arms.Num(); ++a)
			{
				const FHtsGraphArm& A = J.Arms[a];
				if (ArrivalLanes(G, A) <= 0) continue;
				const FHtsGraphRoad& R = G.Roads[A.Road];
				if (bByWay)
				{
					const int64 Way = R.NetIndex >= 0 && R.NetIndex < Net.Roads.Num() ? Net.Roads[R.NetIndex].WayId : 0;
					if (Way == 0 || !C.Ways.Contains(Way)) continue;
				}
				const int32 M = A.End == 0 ? 0 : R.Stations() - 1;
				const double Dm = FVector2d::Distance(FVector2d(R.X[M], R.Y[M]), FVector2d(C.X, C.Y));
				if (Best < 0 || Dm < BestD - 0.5 || (FMath::Abs(Dm - BestD) <= 0.5 && A.Rank > BestRank)) { Best = a; BestD = Dm; BestRank = A.Rank; }
			}
			return Best;
		};
		int32 Arm = C.Ways.Num() ? Pick(true) : -1;
		if (Arm < 0) Arm = Pick(false);
		if (Arm < 0) { N.Junction = -1; N.Why = TEXT("no arm of the junction can be arrived on"); continue; }
		FHtsGraphArm& A = J.Arms[Arm];
		N.Arm = Arm; N.bPlaced = true;
		if (A.Control != EControl::Signal)
		{
			if (C.Kind == EControlKind::Stop) A.Control = EControl::Stop;
			else if (A.Control != EControl::Stop) A.Control = EControl::GiveWay;
			if (!Explicit.Contains((static_cast<int64>(Ji) << 8) | Arm)) { Explicit.Add((static_cast<int64>(Ji) << 8) | Arm); Touched.AddUnique(Ji); }
		}
	}
	// the arm that gives way ranks below the arms that do not
	for (int32 Ji : Touched)
	{
		FHtsGraphJunction& J = G.Junctions[Ji];
		int32 Top = 0;
		for (int32 a = 0; a < J.Arms.Num(); ++a) { if (!Explicit.Contains((static_cast<int64>(Ji) << 8) | a)) Top = FMath::Max(Top, J.Arms[a].Rank); }
		for (int32 a = 0; a < J.Arms.Num(); ++a) { if (Explicit.Contains((static_cast<int64>(Ji) << 8) | a)) J.Arms[a].Rank = FMath::Max(J.Arms[a].Rank, Top + 1); }
	}
}

void HtsRoadGraphControls::BuildSignals(const FHtsRoadGraphInputs& In, FHtsRoadGraph& G, FHtsRoadGraphStats& Stats)
{
	const FHtsRoadGraphOptions& O = In.Options;
	const double PerPhase = O.SignalGreenS + O.SignalAmberS + O.SignalClearS;
	for (int32 j = 0; j < G.Junctions.Num(); ++j)
	{
		FHtsGraphJunction& J = G.Junctions[j];
		if (J.Control != EControl::Signal) continue;
		TArray<int32> Active;
		for (int32 a = 0; a < J.Arms.Num(); ++a) { if (ArrivalLanes(G, J.Arms[a]) > 0) Active.Add(a); }
		Active.StableSort([&](int32 A, int32 B) { return J.Arms[A].Hdg < J.Arms[B].Hdg; });
		// opposite arms share a phase (the arms that lie 140 degrees apart or more), every other arm has its own
		TArray<TArray<int32>> Groups;
		TArray<uint8> Used;
		Used.Init(0, Active.Num());
		for (int32 i = 0; i < Active.Num(); ++i)
		{
			if (Used[i]) continue;
			Used[i] = 1;
			int32 Partner = -1;
			double BestAngle = FMath::DegreesToRadians(140.0) - 1e-9;
			for (int32 k = i + 1; k < Active.Num(); ++k)
			{
				if (Used[k]) continue;
				const double Ang = FMath::Abs(WrapPi(J.Arms[Active[i]].Hdg - J.Arms[Active[k]].Hdg));
				if (Ang > BestAngle + 1e-9) { BestAngle = Ang; Partner = k; }
			}
			TArray<int32>& Gr = Groups.AddDefaulted_GetRef();
			Gr.Add(Active[i]);
			if (Partner >= 0) { Used[Partner] = 1; Gr.Add(Active[Partner]); }
		}
		if (Groups.Num() == 0) { J.Control = EControl::Priority; for (FHtsGraphArm& A : J.Arms) A.Control = EControl::Priority; continue; }
		FHtsGraphSignal S;
		S.Junction = j;
		S.Cycle = PerPhase * Groups.Num();
		for (int32 k = 0; k < Groups.Num(); ++k)
		{
			FHtsGraphSignalPhase P;
			P.Start = PerPhase * k; P.Green = O.SignalGreenS; P.Amber = O.SignalAmberS;
			for (int32 c = J.FirstConnector; c < J.FirstConnector + J.NumConnectors; ++c)
			{
				const FHtsGraphConnector& C = G.Connectors[c];
				for (int32 a : Groups[k]) { if (C.FromRoad == J.Arms[a].Road && C.FromEnd == J.Arms[a].End) { P.Connectors.Add(c); break; } }
			}
			S.Phases.Add(MoveTemp(P));
		}
		J.Signal = G.Signals.Num();
		G.Signals.Add(MoveTemp(S));
		++Stats.SignalsMade;
	}
}

// ============================================================================================================================================================ places
namespace
{
	struct FSegGrid
	{
		static constexpr double Cell = 16.0;
		struct FRef { int32 Road, Seg; };
		TMap<FIntPoint, TArray<FRef>> Cells;
		void Build(const FHtsRoadGraph& G)
		{
			for (int32 g = 0; g < G.Roads.Num(); ++g)
			{
				const FHtsGraphRoad& R = G.Roads[g];
				for (int32 k = 0; k + 1 < R.Stations(); ++k)
				{
					const int32 X0 = FMath::FloorToInt(FMath::Min(R.X[k], R.X[k + 1]) / Cell), X1 = FMath::FloorToInt(FMath::Max(R.X[k], R.X[k + 1]) / Cell);
					const int32 Y0 = FMath::FloorToInt(FMath::Min(R.Y[k], R.Y[k + 1]) / Cell), Y1 = FMath::FloorToInt(FMath::Max(R.Y[k], R.Y[k + 1]) / Cell);
					for (int32 X = X0; X <= X1; ++X) for (int32 Y = Y0; Y <= Y1; ++Y) Cells.FindOrAdd(FIntPoint(X, Y)).Add({ g, k });
				}
			}
		}
	};

	EPlaceKind PlaceKindOf(EControlKind K)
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

	double PlaceLengthOf(EPlaceKind K)
	{
		switch (K)
		{
		case EPlaceKind::Crossing: return 4.0;
		case EPlaceKind::SpeedBump: return 3.0;
		case EPlaceKind::Toll: return 12.0;
		case EPlaceKind::Gate: return 3.0;
		default: return 8.0;
		}
	}
}

void HtsRoadGraphControls::AddPlaces(const FHtsRoadGraphInputs& In, FHtsRoadGraph& G, TArray<TArray<FHtsGraphPlace>>& PerRoad, FHtsRoadGraphStats& Stats)
{
	const FHtsRoadGraphOptions& O = In.Options;
	const TArray<FHtsRoadControl>& Controls = O.Controls;
	if (Controls.Num() == 0) return;
	int32 Wanted = 0;
	for (const FHtsRoadControl& C : Controls) { if (C.Kind != EControlKind::Signals && C.Kind != EControlKind::Stop && C.Kind != EControlKind::GiveWay && C.Kind != EControlKind::Camera && (C.Kind != EControlKind::LevelCrossing || O.bLevelCrossingPlaces)) ++Wanted; }
	FSegGrid Grid;
	if (Wanted > 0) Grid.Build(G);
	for (int32 i = 0; i < Controls.Num(); ++i)
	{
		const FHtsRoadControl& C = Controls[i];
		FHtsGraphControlNote& N = G.ControlNotes[i];
		if (C.Kind == EControlKind::Signals || C.Kind == EControlKind::Stop || C.Kind == EControlKind::GiveWay) continue;         // junction controls: AttachToJunctions
		if (C.Kind == EControlKind::Camera) { N.Why = TEXT("speed cameras have no place in the graph"); continue; }
		if (C.Kind == EControlKind::LevelCrossing && !O.bLevelCrossingPlaces) { N.Why = TEXT("level crossings are not written: the place kind is not part of schema version 1 yet"); continue; }
		const EPlaceKind Kind = PlaceKindOf(C.Kind);
		const FVector2d Q(C.X, C.Y);
		// the nearest piece of a road that is not a deck within reach; ties go to the lower road, then the lower piece
		const FIntPoint Cq(FMath::FloorToInt(C.X / FSegGrid::Cell), FMath::FloorToInt(C.Y / FSegGrid::Cell));
		const int32 Span = FMath::CeilToInt(O.ControlRoadM / FSegGrid::Cell);
		int32 BestRoad = -1, BestSeg = -1;
		double BestD = 1e30, BestT = 0.0;
		bool bDeckNear = false;
		for (int32 dx = -Span; dx <= Span; ++dx) for (int32 dy = -Span; dy <= Span; ++dy)
		{
			const TArray<FSegGrid::FRef>* L = Grid.Cells.Find(FIntPoint(Cq.X + dx, Cq.Y + dy));
			if (!L) continue;
			for (const FSegGrid::FRef& S : *L)
			{
				const FHtsGraphRoad& R = G.Roads[S.Road];
				const FVector2d A(R.X[S.Seg], R.Y[S.Seg]), B(R.X[S.Seg + 1], R.Y[S.Seg + 1]);
				const FVector2d E = B - A;
				const double L2 = E.X * E.X + E.Y * E.Y;
				const double T = L2 < 1e-12 ? 0.0 : FMath::Clamp(FVector2d::DotProduct(Q - A, E) / L2, 0.0, 1.0);
				const double D = FVector2d::Distance(Q, A + E * T);
				if (D > O.ControlRoadM) continue;
				if (R.IsDeck()) { bDeckNear = true; continue; }
				if (D < BestD - 1e-9 || (FMath::Abs(D - BestD) <= 1e-9 && (S.Road < BestRoad || (S.Road == BestRoad && S.Seg < BestSeg)))) { BestRoad = S.Road; BestSeg = S.Seg; BestD = D; BestT = T; }
			}
		}
		if (BestRoad < 0)
		{
			N.Why = bDeckNear ? FString::Printf(TEXT("only a bridge or tunnel within %.0f m: no place is put on a deck"), O.ControlRoadM) : FString::Printf(TEXT("no road within %.0f m"), O.ControlRoadM);
			continue;
		}
		const FHtsGraphRoad& R = G.Roads[BestRoad];
		const double SAt = R.S[BestSeg] + BestT * (R.S[BestSeg + 1] - R.S[BestSeg]);
		FHtsGraphPlace P;
		P.Kind = Kind; P.Road = BestRoad; P.Side = 'B';
		P.Len = FMath::Min(PlaceLengthOf(Kind), R.Length());
		P.S = FMath::Clamp(SAt - 0.5 * P.Len, 0.0, FMath::Max(0.0, R.Length() - P.Len));
		P.X = R.X[BestSeg] + (R.X[BestSeg + 1] - R.X[BestSeg]) * BestT;
		P.Y = R.Y[BestSeg] + (R.Y[BestSeg + 1] - R.Y[BestSeg]) * BestT;
		P.Z = R.Z[BestSeg] + (R.Z[BestSeg + 1] - R.Z[BestSeg]) * BestT;
		P.Width = 2.0 * (R.Hw[BestSeg] + (R.Hw[BestSeg + 1] - R.Hw[BestSeg]) * BestT);
		N.bPlaced = true; N.Road = BestRoad; N.DistM = BestD;
		bool bDuplicate = false;                                           // a crossing is often mapped with a node on each carriageway: the second one joins the first
		for (const FHtsGraphPlace& Q2 : PerRoad[BestRoad]) { if (Q2.Kind == Kind && FMath::Abs(Q2.S - P.S) < P.Len) { bDuplicate = true; break; } }
		if (bDuplicate) { N.Why = TEXT("joined the place of the same kind next to it"); continue; }
		PerRoad[BestRoad].Add(P);
	}
	for (const FHtsGraphControlNote& N : G.ControlNotes) { if (N.bPlaced) ++Stats.ControlsPlaced; else ++Stats.ControlsListed; }
}
