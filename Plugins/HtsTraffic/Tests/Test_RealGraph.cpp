#include "HtsTest.h"

#include "HtsSpawn.h"
#include "HtsWorld.h"

#include <chrono>
#include <map>
#include <set>
#include <cstdio>

using namespace Hts;

namespace
{
	double Elapsed(std::chrono::steady_clock::time_point From)
	{
		return std::chrono::duration<double>(std::chrono::steady_clock::now() - From).count();
	}

	bool ReadWhole(const std::string& Path, std::string& Out)
	{
		FILE* F = std::fopen(Path.c_str(), "rb");
		if (F == nullptr) return false;
		std::fseek(F, 0, SEEK_END);
		const long Size = std::ftell(F);
		std::fseek(F, 0, SEEK_SET);
		Out.resize(static_cast<size_t>(Size));
		const size_t Got = Size > 0 ? std::fread(&Out[0], 1, static_cast<size_t>(Size), F) : 0;
		std::fclose(F);
		return Got == static_cast<size_t>(Size);
	}
}

/** Reads a real road_graph.json: --filter Debug_RealGraph --set graph=D:\...\road_graph.json [--set run=1 to build the network too]. Only when asked for. */
HTS_TEST(Debug_RealGraph)
{
	const std::string Path = HtsTest::Setting("graph");
	if (Path.empty()) return;
	std::string Text;
	auto T0 = std::chrono::steady_clock::now();
	if (!ReadWhole(Path, Text))
	{
		std::printf("    cannot read %s\n", Path.c_str());
		return;
	}
	std::printf("    read %.1f MB in %.2f s\n", static_cast<double>(Text.size()) / 1.0e6, Elapsed(T0));
	RoadGraph G;
	FaultList Faults;
	T0 = std::chrono::steady_clock::now();
	const bool bOk = LoadRoadGraph(Text, G, Faults);
	std::printf("    loaded: %s in %.2f s: %d roads, %d junctions, %d connectors, %d places, %d signals, %d components\n", bOk ? "ok" : "REFUSED", Elapsed(T0), static_cast<int>(G.Roads.size()),
		static_cast<int>(G.Junctions.size()), static_cast<int>(G.Connectors.size()), static_cast<int>(G.Places.size()), static_cast<int>(G.Signals.size()), static_cast<int>(G.Components.size()));
	std::printf("%s\n", Faults.ToText(25).c_str());
	if (!bOk || HtsTest::Setting("run").empty()) return;
	Text.clear();
	Text.shrink_to_fit();
	Network Net;
	FaultList NetFaults;
	T0 = std::chrono::steady_clock::now();
	Net.Build(G, NetworkOptions(), NetFaults);
	std::printf("    network built in %.2f s: %d roads, %d connectors; %s\n", Elapsed(T0), Net.RoadCount(), Net.ConnectorCount(), NetFaults.ToText(5).c_str());
	int DeadEnds = 0, Ends = 0;
	for (int R = 0; R < Net.RoadCount(); ++R)
	{
		if (Net.IsConnectorRoad(R)) continue; // a junction's internal path, not a real road: its "ends" are not dead ends
		for (int End = 0; End < 2; ++End)
		{
			++Ends;
			if (Net.IsDeadEnd(R, End)) ++DeadEnds;
		}
	}
	std::printf("    dead ends: %d of %d real-road ends (%.2f %%)\n", DeadEnds, Ends, 100.0 * DeadEnds / Max(1, Ends));
}

/** One road and one spot of the real graph in numbers: --filter Debug_RoadDump --set graph=... [--set road=482 --set x=1124 --set y=3681 --set radius=40].
 *  The road: curvature, radius and flags every 5 m, and its hairpin spans; the spot: every road and junction path within the radius with its lanes, width
 *  and connectors (kind, length, setback). For reading a recorded Play's log against the graph. Only when asked for. */
HTS_TEST(Debug_RoadDump)
{
	const std::string Path = HtsTest::Setting("graph");
	if (Path.empty() || (HtsTest::Setting("road").empty() && HtsTest::Setting("x").empty())) return;
	std::string Text;
	RoadGraph G;
	FaultList Faults;
	if (!ReadWhole(Path, Text) || !LoadRoadGraph(Text, G, Faults)) { std::printf("    cannot read or load %s\n", Path.c_str()); return; }
	Text.clear();
	Text.shrink_to_fit();
	Network Net;
	FaultList NetFaults;
	Net.Build(G, NetworkOptions(), NetFaults);
	const auto Describe = [&](int RoadId)
	{
		const Road& R = Net.RoadOf(RoadId);
		if (Net.IsConnectorRoad(RoadId))
		{
			const NetConnector& C = Net.Connector(Net.ConnectorOfRoad(RoadId));
			std::printf("    road %d = junction path of connector %d (junction %d): kind %d, %.1f m, from road %d end %d to road %d end %d, vmax %.1f m/s, max curvature 1/%.0f m, setback %.1f m\n",
				RoadId, Net.ConnectorOfRoad(RoadId), C.Junction, static_cast<int>(C.Kind), C.Length, C.FromRoad, C.FromEnd, C.ToRoad, C.ToEnd, C.VmaxMs, C.MaxCurvature > 1e-6 ? 1.0 / C.MaxCurvature : 0.0, C.Setback);
			return;
		}
		const GraphRoad& Gr = Net.GraphRoadOf(RoadId);
		std::printf("    road %d: ref '%s', %.1f m, lanes %d/%d, half width %.2f-%.2f m, start (%.1f, %.1f) end (%.1f, %.1f)\n", RoadId, Gr.Ref.c_str(), R.Length(), R.LanesFwd, R.LanesBwd,
			R.HalfWidth(0.0), R.HalfWidth(R.Length()), R.Pos(0.0, 0.0).X, R.Pos(0.0, 0.0).Y, R.Pos(R.Length(), 0.0).X, R.Pos(R.Length(), 0.0).Y);
		for (int End = 0; End < 2; ++End)
			for (int K : Net.ConnectorsFrom(RoadId, End))
			{
				const NetConnector& C = Net.Connector(K);
				std::printf("      end %d -> connector %d (path road %d, junction %d): kind %d, %.1f m, to road %d end %d, setback %.1f m, max curvature 1/%.0f m\n", End, K, C.PathRoadId, C.Junction,
					static_cast<int>(C.Kind), C.Length, C.ToRoad, C.ToEnd, C.Setback, C.MaxCurvature > 1e-6 ? 1.0 / C.MaxCurvature : 0.0);
			}
	};
	if (!HtsTest::Setting("road").empty())
	{
		const int RoadId = std::atoi(HtsTest::Setting("road").c_str());
		if (RoadId < 0 || RoadId >= Net.RoadCount()) { std::printf("    no road %d\n", RoadId); return; }
		Describe(RoadId);
		const Road& R = Net.RoadOf(RoadId);
		const double Step = std::atof(HtsTest::Setting("step", "5").c_str());
		for (double S = 0.0; S <= R.Length(); S += Max(Step, 0.5))
		{
			const double C = R.AbsCurvature(S);
			const int I = R.Index(S);
			std::printf("      s %6.1f: (%.1f, %.1f) radius %6.1f m %s flags 0x%02x%s half width %.2f bay %.1f/%.1f verge %.1f/%.1f%s%s sight %.0f/%.0f grade %+.1f %%\n", S, R.Pos(S, 0.0).X, R.Pos(S, 0.0).Y, C > 1e-6 ? 1.0 / C : 9999.0, R.Curv(S) > 0.0 ? "right" : "left ", R.FlagsAt(S),
				(R.FlagsAt(S) & RoadFlag::Hairpin) != 0 ? " HAIRPIN" : "", R.HalfWidth(S), R.BayLeftAtIndex(I), R.BayRightAtIndex(I), R.VergeLeftAtIndex(I), R.VergeRightAtIndex(I),
				R.DropLeftAtIndex(I) ? " DROP-L" : "", R.DropRightAtIndex(I) ? " DROP-R" : "", R.Sight(S, 1), R.Sight(S, -1), 100.0 * R.Grade(S, 1));
		}
	}
	if (!HtsTest::Setting("count").empty())
	{
		// how many roads carry a hairpin flag, and the radius histogram of every bend tighter than 60 m (what the real map calls a hairpin)
		int Flagged = 0, Bins[6] = {}; // <10, 10-15, 15-20, 20-30, 30-45, 45-60 m
		for (int RoadId = 0; RoadId < Net.GraphRoadCount(); ++RoadId)
		{
			const Road& R = Net.RoadOf(RoadId);
			bool bAny = false;
			double Tightest = Unlimited;
			for (double S = 0.0; S <= R.Length(); S += R.Spacing())
			{
				bAny |= (R.FlagsAt(S) & RoadFlag::Hairpin) != 0;
				if (R.AbsCurvature(S) > 1e-6) Tightest = Min(Tightest, 1.0 / R.AbsCurvature(S));
			}
			Flagged += bAny ? 1 : 0;
			if (Tightest < 60.0) ++Bins[Tightest < 10.0 ? 0 : Tightest < 15.0 ? 1 : Tightest < 20.0 ? 2 : Tightest < 30.0 ? 3 : Tightest < 45.0 ? 4 : 5];
		}
		std::printf("    %d of %d roads carry a hairpin flag; roads by their tightest radius: <10 m %d, 10-15 %d, 15-20 %d, 20-30 %d, 30-45 %d, 45-60 %d\n", Flagged, Net.GraphRoadCount(), Bins[0], Bins[1], Bins[2], Bins[3], Bins[4], Bins[5]);
	}
	if (!HtsTest::Setting("x").empty())
	{
		const Vec2 At(std::atof(HtsTest::Setting("x").c_str()), std::atof(HtsTest::Setting("y").c_str()));
		const double Radius = std::atof(HtsTest::Setting("radius", "40").c_str());
		std::printf("    within %.0f m of (%.1f, %.1f):\n", Radius, At.X, At.Y);
		for (int RoadId = 0; RoadId < Net.RoadCount(); ++RoadId)
		{
			const Road& R = Net.RoadOf(RoadId);
			double Best = Unlimited, BestS = 0.0;
			for (double S = 0.0; S <= R.Length(); S += 2.0)
			{
				const double D = (R.Pos(S, 0.0).XY() - At).Length();
				if (D < Best) { Best = D; BestS = S; }
			}
			if (Best > Radius) continue;
			double Ps = 0.0, Pd = 0.0;
			R.Project(At, Ps, Pd);
			double Hp0 = -1.0, Hp1 = -1.0;
			for (double S = 0.0; S <= R.Length(); S += R.Spacing())
				if ((R.FlagsAt(S) & RoadFlag::Hairpin) != 0) { if (Hp0 < 0.0) Hp0 = S; Hp1 = S; }
			std::printf("  nearest at s %.1f (%.1f m away, tangent (%.2f, %.2f), heading %.1f deg); the spot projects to s %.1f d %+.2f (d positive = the right of +s)%s:\n", BestS, Best, R.Tangent(BestS).X, R.Tangent(BestS).Y,
				std::atan2(R.Tangent(BestS).Y, R.Tangent(BestS).X) * 180.0 / Pi, Ps, Pd, Hp0 >= 0.0 ? (" HAIRPIN s " + std::to_string(static_cast<int>(Hp0)) + "-" + std::to_string(static_cast<int>(Hp1))).c_str() : "");
			Describe(RoadId);
		}
	}
}

/** A rehearsal of a filmed meeting on one road of the real graph, before a Play cycle is spent on it: one AI vehicle is born at s bus_s of the road
 *  (dir +1, speed bus_v) and the player's truck comes the other way from s truck_s at truck_v (its body as wide as the Play log reports it, wider in
 *  the bend). Twice a second: where both are and what the vehicle's brain decided; at the end: did it reach WaitAtBend, where did its nose stop
 *  relative to the hairpin, did the two ever share the bend, any contact. --filter Debug_HairpinScene --set graph=... [--set road=1004 --set bus_s=4.5
 *  --set bus_v=2 --set type="Hill bus" --set truck_s=61 --set truck_v=7.7 --set truck_d=0.3 --set seconds=30 --set debug=1]. Only when asked for. */
HTS_TEST(Debug_HairpinScene)
{
	const std::string Path = HtsTest::Setting("graph");
	if (Path.empty()) return;
	std::string Text;
	RoadGraph G;
	FaultList Faults;
	if (!ReadWhole(Path, Text) || !LoadRoadGraph(Text, G, Faults)) { std::printf("    cannot read or load %s\n", Path.c_str()); return; }
	Text.clear();
	Text.shrink_to_fit();
	Network Net;
	FaultList NetFaults;
	NetworkOptions NO;
	// --set verge=0: the game's reading of the verge map (D75: no verge is a passing place); the default here is the core's own (every usable verge counts)
	NO.Places.VergeUsableMax = std::atof(HtsTest::Setting("verge", "1e9").c_str());
	Net.Build(G, NO, NetFaults);
	const int RoadId = std::atoi(HtsTest::Setting("road", "1004").c_str());
	if (RoadId < 0 || RoadId >= Net.GraphRoadCount()) { std::printf("    no road %d\n", RoadId); return; }
	const Road& R = Net.RoadOf(RoadId);
	// the hairpin along +s, as the vehicle's own HairpinAhead sees it
	double HpStart = -1.0, HpEnd = -1.0;
	for (double X = 0.0; X <= R.Length(); X += 0.5)
		if ((R.FlagsAt(X) & RoadFlag::Hairpin) != 0) { if (HpStart < 0.0) HpStart = X; HpEnd = X; }
	std::printf("    road %d: %.1f m, hairpin flags s %.1f-%.1f, grade at s 5 %+.1f %% along +s\n", RoadId, R.Length(), HpStart, HpEnd, 100.0 * R.Grade(5.0, 1));
	WorldParams P;
	P.bAllVisible = true;
	P.bDebug = !HtsTest::Setting("debug").empty();
	TrafficWorld W;
	W.Init(Net, P);
	// the type by its table name; "Hill bus" is the first Bus row, the one the Play's spawn hook picks for category "Bus"
	const std::string TypeName = HtsTest::Setting("type", "Hill bus");
	int TypeIndex = -1, PersIndex = 0;
	for (size_t I = 0; I < W.Types.size() && TypeIndex < 0; ++I) if (W.Types[I].Name == TypeName) TypeIndex = static_cast<int>(I);
	for (size_t I = 0; I < W.Personalities.size(); ++I) if (W.Personalities[I].Name == "Normal") PersIndex = static_cast<int>(I);
	if (TypeIndex < 0) { std::printf("    no vehicle type '%s'\n", TypeName.c_str()); return; }
	const double BusS = std::atof(HtsTest::Setting("bus_s", "4.5").c_str()), BusV = std::atof(HtsTest::Setting("bus_v", "2").c_str());
	const double TruckS0 = std::atof(HtsTest::Setting("truck_s", "61").c_str()), TruckV = std::atof(HtsTest::Setting("truck_v", "7.7").c_str());
	const double TruckD = std::atof(HtsTest::Setting("truck_d", "0.3").c_str()), Seconds = std::atof(HtsTest::Setting("seconds", "30").c_str());
	// --set dip_v=4.4 --set dip_from=2 --set dip_to=4.5: the truck's speed eases to dip_v between those seconds (the Play's truck slows on the grade)
	const double DipV = std::atof(HtsTest::Setting("dip_v", "-1").c_str()), DipFrom = std::atof(HtsTest::Setting("dip_from", "0").c_str()), DipTo = std::atof(HtsTest::Setting("dip_to", "0").c_str());
	// --set truck_dir=1: the truck drives +s and the AI vehicle comes the other way (the default is the film's: truck -1, AI +1)
	const int TruckDir = std::atoi(HtsTest::Setting("truck_dir", "-1").c_str()) >= 0 ? 1 : -1;
	Body Truck;
	Truck.Road = RoadId;
	Truck.S = TruckS0;
	Truck.D = TruckD;
	Truck.Dir = TruckDir;
	Truck.HalfLen = 4.8;
	Truck.bIsPlayer = true;
	Truck.AgentId = -1;
	Truck.State = DriverState::Cruise;
	W.SetPlayer(Truck);
	const int Id = W.Spawn(RoadId, -TruckDir, BusS, TypeIndex, PersIndex, BusV);
	if (Id <= 0) { std::printf("    no free place for the %s at s %.1f\n", W.Types[static_cast<size_t>(TypeIndex)].Name.c_str(), BusS); return; }
	const WorldVehicle* V = W.Find(Id);
	std::printf("    %s (half length %.1f) born at s %.1f dir %+d at %.1f m/s; the truck at s %.1f d %.2f coming at %.1f m/s (dir %+d)\n", V->Brain.Type->Name.c_str(), V->Brain.HalfLen(), BusS, -TruckDir, BusV, TruckS0, TruckD, TruckV, TruckDir);
	double FirstWait = -1.0, StopNose = -1.0, StopTruckS = -1.0, MinVBefore = Unlimited, Widest = 0.0;
	bool bBothInside = false;
	int Steps = 0;
	for (double T = 0.0; T < Seconds && Truck.S > 3.0 && Truck.S < R.Length() - 3.0; T += 0.05, ++Steps)
	{
		const double HisV = DipV > 0.0 && T >= DipFrom && T < DipTo ? DipV : TruckV;
		Truck.S += TruckDir * HisV * 0.05;
		// the Play log's box: 2.9-3.6 m wide on the straights, 4.4-4.9 m from the bend's approach curve on (D67: the truck's body yawed to the samples)
		const bool bNearBend = Truck.S < HpEnd + 30.0 && Truck.S > HpStart - 10.0;
		Truck.HalfWidth = bNearBend ? 2.4 : 1.6;
		Truck.VAlong = TruckDir * HisV;
		W.SetPlayer(Truck);
		W.Step(0.05);
		V = W.Find(Id);
		if (V == nullptr) { std::printf("    t %.1f: the vehicle is gone from the world\n", T); break; }
		const Driver& D = V->Brain;
		if (FirstWait < 0.0 && D.State == DriverState::WaitAtBend) FirstWait = T;
		if (D.S < HpStart) MinVBefore = Min(MinVBefore, D.V);
		if (StopNose < 0.0 && Steps > 10 && D.V < 0.3) { StopNose = D.S + D.HalfLen(); StopTruckS = Truck.S; }
		const bool bMeIn = D.S + D.HalfLen() > HpStart && D.S - D.HalfLen() < HpEnd;
		const bool bHimIn = Truck.S - Truck.HalfLen < HpEnd && Truck.S + Truck.HalfLen > HpStart;
		bBothInside |= bMeIn && bHimIn;
		Widest = Max(Widest, std::fabs(D.D) + D.HalfWidth() - R.HalfWidth(D.S)); // how far its outer side went beyond the road's half width (D75)
		if (Steps % 10 == 0)
			std::printf("    t %5.1f %s s %5.1f d %5.2f v %4.2f %s/%s | truck s %5.1f (box %.1f wide) | contacts %d%s%s\n", T, D.Type->Name.c_str(), D.S, D.D, D.V, ToString(D.State), ToString(D.PlanRole), Truck.S, 2.0 * Truck.HalfWidth,
				W.Stats().Contacts, D.DebugText.empty() ? "" : " | ", D.DebugText.c_str());
	}
	std::printf("    WaitAtBend first at t %.1f; slowest before the bend %.2f m/s; nose stopped at s %.1f (%.1f m before the flags, the truck then at s %.1f); shared the bend: %s; outer side at most %+.2f m beyond the half width; contacts %d%s%s\n",
		FirstWait, MinVBefore, StopNose, StopNose > 0.0 ? HpStart - StopNose : 0.0, StopTruckS, bBothInside ? "YES" : "no", Widest, W.Stats().Contacts, W.Stats().FirstContact.empty() ? "" : " ", W.Stats().FirstContact.c_str());
}

/** Drives a crowd on the real graph: --filter Debug_RealWorld --set graph=... [--set vehicles=150 --set seconds=300 --set dt=0.1 --set seed=1]. Only when asked for. */
HTS_TEST(Debug_RealWorld)
{
	const std::string Path = HtsTest::Setting("graph");
	if (Path.empty() || HtsTest::Setting("world").empty()) return;
	std::string Text;
	if (!ReadWhole(Path, Text))
	{
		std::printf("    cannot read %s\n", Path.c_str());
		return;
	}
	RoadGraph G;
	FaultList Faults;
	if (!LoadRoadGraph(Text, G, Faults))
	{
		std::printf("    graph refused\n");
		return;
	}
	Text.clear();
	Text.shrink_to_fit();
	Network Net;
	FaultList NetFaults;
	NetworkOptions NO;
	NO.DesignHalfLen = std::atof(HtsTest::Setting("designhl", "2.6").c_str());
	NO.MaxSetback = std::atof(HtsTest::Setting("maxsetback", "8").c_str());
	NO.SwingHalfLen = std::atof(HtsTest::Setting("swinghl", "4.0").c_str());
	// --set sh_offset=-0.55: the game's D76 stopgap (class 1 roads moved onto the stale paint), to soak the step at the junction mouths
	NO.ClassLateralOffset[1] = std::atof(HtsTest::Setting("sh_offset", "0").c_str());
	Net.Build(G, NO, NetFaults);
	// --set cstats=1: how fast the connectors of the graph let a vehicle through, and how long they are
	if (!HtsTest::Setting("cstats").empty())
	{
		int VBins[8] = {}, LBins[7] = {};
		const double VEdge[7] = { 1.5, 2.0, 2.5, 3.0, 4.0, 5.0, 6.0 }, LEdge[6] = { 8.0, 12.0, 20.0, 30.0, 45.0, 70.0 };
		for (int K = 0; K < Net.ConnectorCount(); ++K)
		{
			const NetConnector& C = Net.Connector(K);
			int I = 0;
			while (I < 7 && C.VmaxMs >= VEdge[I]) ++I;
			++VBins[I];
			int J = 0;
			while (J < 6 && C.Length >= LEdge[J]) ++J;
			++LBins[J];
		}
		std::printf("    connectors by through speed (m/s): <1.5: %d, <2: %d, <2.5: %d, <3: %d, <4: %d, <5: %d, <6: %d, more: %d\n", VBins[0], VBins[1], VBins[2], VBins[3], VBins[4], VBins[5], VBins[6], VBins[7]);
		std::printf("    connectors by length (m): <8: %d, <12: %d, <20: %d, <30: %d, <45: %d, <70: %d, more: %d\n", LBins[0], LBins[1], LBins[2], LBins[3], LBins[4], LBins[5], LBins[6]);
		return;
	}
	// --set zones=14871,14869: the two connectors of the graph (network numbering), what the graph says about them and the zone the junction control works with
	if (!HtsTest::Setting("zones").empty())
	{
		const std::string Z = HtsTest::Setting("zones");
		const int A = std::atoi(Z.substr(0, Z.find(',')).c_str()), B = std::atoi(Z.substr(Z.find(',') + 1).c_str());
		for (int K : { A, B })
		{
			const NetConnector& C = Net.Connector(K);
			const GraphConnector& GC = G.Connectors[static_cast<size_t>(C.Graph)];
			std::printf("    connector %d (graph %d, junction %d, kind %d): road %d end %d lane %d -> road %d end %d lane %d, rank %d, length %.1f, vmax %.1f m/s, setback %.1f, from (%.1f, %.1f) to (%.1f, %.1f)\n", K, C.Graph, C.Junction, static_cast<int>(GC.Kind),
				C.FromRoad, C.FromEnd, C.FromLane, C.ToRoad, C.ToEnd, C.ToLane, C.Rank, C.Length, C.VmaxMs, C.Setback, C.StartPoint.X, C.StartPoint.Y, C.EndPoint.X, C.EndPoint.Y);
			for (const GraphConflict& X : GC.Conflicts)
				if (Net.NetConnectorOfGraph(X.Other) == (K == A ? B : A)) std::printf("      the graph's conflict with the other: kind %d at %.1f / %.1f\n", static_cast<int>(X.Kind), X.S, X.So);
		}
		const NetZone Zn = Net.ZoneBetween(A, B, 2.0 * 0.95 + 0.3, 2.3, 2.3, 2.5);
		std::printf("    zone for two cars: any %d, A %.1f..%.1f, B %.1f..%.1f\n", Zn.bAny ? 1 : 0, Zn.AEnter, Zn.AExit, Zn.BEnter, Zn.BExit);
		return;
	}
	const int Target = std::atoi(HtsTest::Setting("vehicles", "150").c_str());
	const double Seconds = std::atof(HtsTest::Setting("seconds", "300").c_str());
	const double Dt = std::atof(HtsTest::Setting("dt", "0.1").c_str());
	WorldParams P;
	P.Seed = static_cast<uint64_t>(std::atoi(HtsTest::Setting("seed", "1").c_str()));
	P.bDebug = !HtsTest::Setting("debug").empty();
	P.DebugVehicleId = std::atoi(HtsTest::Setting("jwatch", "-1").c_str());
	P.bChainStops = HtsTest::Setting("chain", "1") != "0";
	P.bAllVisible = !HtsTest::Setting("allvisible").empty();
	P.ChainPatience = std::atof(HtsTest::Setting("chainpat", "20").c_str());
	P.bChainHoldOnPriority = HtsTest::Setting("chainprio", "0") != "0";
	TrafficWorld W;
	W.Init(Net, P);
	// roads of the spawn components, weighted by length
	std::vector<int> Roads;
	std::vector<double> Cum;
	double Total = 0.0;
	std::vector<char> Seen(static_cast<size_t>(Net.GraphRoadCount()), 0);
	for (const GraphComponent& C : G.Components)
		if (C.bSpawn)
			for (int GraphRoad : C.Roads)
			{
				const int R = Net.ChainOf(GraphRoad);
				if (Seen[static_cast<size_t>(R)] != 0 || Net.RoadOf(R).Length() <= 60.0) continue;
				Seen[static_cast<size_t>(R)] = 1;
				Roads.push_back(R);
				Total += Net.RoadOf(R).Length();
				Cum.push_back(Total);
			}
	std::printf("    %d roads in the spawn components, %.0f km\n", static_cast<int>(Roads.size()), Total / 1000.0);
	Rng Pick;
	Pick.Seed(P.Seed + 99, 7);
	const auto Fill = [&]()
	{
		int Tries = 0;
		while (W.VehicleCount() < Target && Tries++ < 50 * Target)
		{
			const double X = Pick.NextDouble() * Total;
			const size_t I = static_cast<size_t>(std::lower_bound(Cum.begin(), Cum.end(), X) - Cum.begin());
			if (I >= Roads.size()) continue;
			const int R = Roads[I];
			const double Len = Net.RoadOf(R).Length();
			const int Dir = Pick.Chance(0.5) ? 1 : -1;
			W.SpawnRandom(R, Dir, Pick.Range(10.0, Len - 10.0), 4.0);
		}
	};
	const auto T0 = std::chrono::steady_clock::now();
	double StepSeconds = 0.0;
	const int Steps = RoundToInt(Seconds / Dt);
	// --set watch=76,127 --set jwatch=76 --set until=126.5 --set history=24: the lead-up to a contact, twice a second, for those vehicles
	// --set speedstats=1: where the vehicles are slow: by distance to the end of the road they drive towards (0: under 15 m, 1: 15-40, 2: 40-100, 3: 100-250, 4: more, 5: inside a junction) and by driver state
	const bool bSpeedStats = !HtsTest::Setting("speedstats").empty();
	struct SpeedBucket
	{
		double Count = 0.0, VSum = 0.0, LimitSum = 0.0, Standing = 0.0;
	};
	SpeedBucket Buckets[6];
	double StateCount[16] = {}, StateStanding[16] = {};
	std::map<std::string, double> StandReason;
	const std::string Watch = "," + HtsTest::Setting("watch") + ",";
	const int JWatch = std::atoi(HtsTest::Setting("jwatch", "-1").c_str());
	const double Until = std::atof(HtsTest::Setting("until", "-1").c_str());
	const size_t HistoryLen = static_cast<size_t>(std::atoi(HtsTest::Setting("history", "20").c_str()));
	std::vector<std::string> History;
	std::set<int> Reported; // --set stuckreport=1: vehicles that have stood for a minute, said once
	int Honks = 0, Flashes = 0;
	for (int I = 0; I < Steps; ++I)
	{
		if (I % 20 == 0) Fill();
		if (!HtsTest::Setting("watch").empty() && I % RoundToInt(0.5 / Dt) == 0)
		{
			std::string Block = Fmt("    t %.2f\n", W.Now());
			for (int K = 0; K < W.VehicleCount(); ++K)
			{
				const WorldVehicle& V = W.VehicleAt(K);
				if (Watch.find("," + std::to_string(V.Brain.Id) + ",") == std::string::npos) continue;
				const JunctionVerdict& Vd = W.Junctions().VerdictFor(V.Brain.Id);
				const VehiclePose Pz = W.PoseOf(V);
				Block += Fmt("      #%d %s road %d%s s %.1f d %.2f dir %d v %.1f %s conn %d stand %.0f | junction %s%s stopin %.1f | at %.1f/%.1f\n", V.Brain.Id, V.Brain.Type->Name.c_str(), V.Brain.RoadId,
					Net.IsConnectorRoad(V.Brain.RoadId) ? " (in a junction)" : "", V.Brain.S, V.Brain.D, V.Brain.Dir, V.Brain.V, ToString(V.Brain.State), V.Connector, V.StandFor, Vd.bStop ? "STOP " : "go ",
					Vd.bStop || Vd.Why != JunctionVerdict::Reason::None ? ToString(Vd.Why) : "-", Vd.bStop ? Vd.StopIn : -1.0, Pz.Position.X, Pz.Position.Y);
				{
					Block += Fmt("        collision guard: stop in %.1f\n", std::min(W.GuardStopOf(V.Brain.Id), 999.0));
					const JunctionVerdict& Vv = W.Junctions().VerdictFor(V.Brain.Id + (1 << 28)); // the id it has at the junction after the next road
					Block += Fmt("        next junction: %s%s stopin %.1f, next conn %d, road length %.1f\n", Vv.bStop ? "STOP " : "go ", Vv.bStop || Vv.Why != JunctionVerdict::Reason::None ? ToString(Vv.Why) : "-", Vv.bStop ? Vv.StopIn : -1.0, V.NextConnector, Net.RoadOf(V.Brain.RoadId).Length());
				}
				if (P.bDebug) Block += "        driver: " + V.Brain.DebugText + std::string(1, 10);
			}
			if (JWatch > 0) Block += "      junction control about #" + std::to_string(JWatch) + ":" + std::string(1, 10) + W.Junctions().DebugText;
			History.push_back(Block);
			if (History.size() > HistoryLen) History.erase(History.begin());
		}
		W.WatchJunctionVerdict(JWatch);
		if (Until > 0.0 && W.Now() >= Until)
		{
			for (const std::string& H : History) std::printf("%s", H.c_str());
			return;
		}
		const auto S0 = std::chrono::steady_clock::now();
		W.Step(Dt);
		StepSeconds += Elapsed(S0);
		for (const DriverEvent& E : W.Events) (E.What == DriverEvent::Kind::Flash ? Flashes : Honks) += 1; // the horn and light language, counted (the world clears Events each step)
		if (bSpeedStats && I % 10 == 0)
			for (int K = 0; K < W.VehicleCount(); ++K)
			{
				const WorldVehicle& V = W.VehicleAt(K);
				const bool bPath = Net.IsConnectorRoad(V.Brain.RoadId);
				const double Len = Net.RoadOf(V.Brain.RoadId).Length();
				const double ToEnd = V.Brain.Dir > 0 ? Len - V.Brain.S : V.Brain.S;
				const int Bucket = bPath ? 5 : ToEnd < 15.0 ? 0 : ToEnd < 40.0 ? 1 : ToEnd < 100.0 ? 2 : ToEnd < 250.0 ? 3 : 4;
				const double Limit = bPath ? Net.Connector(V.Brain.RoadId - Net.GraphRoadCount()).VmaxMs : Net.SpeedLimitMs(V.Brain.RoadId, V.Brain.S);
				SpeedBucket& B = Buckets[Bucket];
				B.Count += 1.0;
				B.VSum += std::fabs(V.Brain.V);
				B.LimitSum += Limit;
				if (std::fabs(V.Brain.V) < 0.5) B.Standing += 1.0;
				StateCount[static_cast<int>(V.Brain.State)] += 1.0;
				if (std::fabs(V.Brain.V) < 0.5)
				{
					StateStanding[static_cast<int>(V.Brain.State)] += 1.0;
					const JunctionVerdict& Vd = W.Junctions().VerdictFor(V.Brain.Id);
					std::string Key = std::string(Bucket == 5 ? "in junction, " : Bucket == 0 ? "at the end, " : "elsewhere, ") + (Vd.bStop ? "STOP " : "go ") + ToString(Vd.Why);
					StandReason[Key] += 1.0;
				}
			}
		if (I % RoundToInt(60.0 / Dt) == 0)
		{
			const WorldStats& S = W.Stats();
			double VSum = 0.0;
			for (int K = 0; K < W.VehicleCount(); ++K) VSum += std::fabs(W.VehicleAt(K).Brain.V);
			std::printf("    t %5.0f: vehicles %d, mean speed %.1f m/s, spawned %d, exited %d, passes %d, contacts %d (deepest %.2f), worst stand %.0f s, removed %d, %.2f ms per step\n", W.Now(), W.VehicleCount(),
				W.VehicleCount() > 0 ? VSum / W.VehicleCount() : 0.0, S.Spawned, S.Exited, S.JunctionPasses, S.Contacts, S.DeepestContact, S.WorstStand, S.RemovedByDirector + S.JamRemovals, 1000.0 * StepSeconds / (I + 1));
			if (!HtsTest::Setting("stuckreport").empty())
				for (int K = 0; K < W.VehicleCount(); ++K)
				{
					const WorldVehicle& V = W.VehicleAt(K);
					if (V.StandFor < 60.0 || Reported.count(V.Brain.Id) != 0) continue;
					Reported.insert(V.Brain.Id);
					const JunctionVerdict& Vd = W.Junctions().VerdictFor(V.Brain.Id);
					const JunctionVerdict& Vv = W.Junctions().VerdictFor(V.Brain.Id + (1 << 28));
					const VehiclePose Pz = W.PoseOf(V);
					std::printf("      STUCK at t %.0f for %.0f s: #%d %s road %d%s (length %.1f) s %.1f d %.2f dir %d %s v %.1f conn %d next %d | junction %s%s | next junction %s%s | guard %.1f | at %.1f/%.1f\n", W.Now(), V.StandFor, V.Brain.Id, V.Brain.Type->Name.c_str(), V.Brain.RoadId,
						Net.IsConnectorRoad(V.Brain.RoadId) ? " (in a junction)" : "", Net.RoadOf(V.Brain.RoadId).Length(), V.Brain.S, V.Brain.D, V.Brain.Dir, ToString(V.Brain.State), V.Brain.V, V.Connector, V.NextConnector, Vd.bStop ? "STOP " : "go ",
						Vd.bStop || Vd.Why != JunctionVerdict::Reason::None ? ToString(Vd.Why) : "-", Vv.bStop ? "STOP " : "go ", Vv.bStop || Vv.Why != JunctionVerdict::Reason::None ? ToString(Vv.Why) : "-", std::min(W.GuardStopOf(V.Brain.Id), 999.0), Pz.Position.X, Pz.Position.Y);
				}
		}
	}
	const WorldStats& S = W.Stats();
	std::printf("    done in %.1f s of computing: %d contacts\n", Elapsed(T0), S.Contacts);
	// hill behaviour (2026-10-26): the meetings the director settled, the horn and light language, the weird drivers among the vehicles now in the world
	int Quirky = 0;
	for (int K = 0; K < W.VehicleCount(); ++K) Quirky += W.VehicleAt(K).Brain.Habit != Quirk::None ? 1 : 0;
	std::printf("    meetings resolved %d (swaps %d, respawns %d, phase-throughs %d); jam removals %d, jam phantoms %d, long stands %d; honks %d, flashes %d; rule-breakers now %d of %d vehicles\n",
		W.Director().Resolved(), W.Director().Swaps(), W.Director().Respawns(), W.Director().PhaseThroughs(), S.JamRemovals, S.JamPhantoms, S.LongStands, Honks, Flashes, Quirky, W.VehicleCount());
	std::printf("    held by a chain stop: %.0f vehicle-seconds (%.2f %% of all vehicle time), worst %.1f s; worst stand %.0f s\n", S.ChainHeldSeconds, 100.0 * S.ChainHeldSeconds / std::max(1.0, Seconds * Target), S.WorstChainHold, S.WorstStand);
	std::printf("    chain holds: %d under 2 s, %d of 2-5 s, %d of 5-10 s, %d of 10-19 s, %d until the patience ran out\n", S.ChainHoldBins[0], S.ChainHoldBins[1], S.ChainHoldBins[2], S.ChainHoldBins[3], S.ChainHoldBins[4]);
	std::printf("    collision guard: %d braking steps, %.0f vehicle-seconds standing because of it, worst %.1f s\n", S.GuardBrakings, S.GuardHeldSeconds, S.WorstGuardHold);
	std::printf("    held by what the next junction said: signal %.0f s, stop sign %.0f s, occupied %.0f s, priority %.0f s, exit blocked %.0f s\n", S.ChainHeldBy[1], S.ChainHeldBy[2], S.ChainHeldBy[3], S.ChainHeldBy[4], S.ChainHeldBy[5]);
	for (const std::string& Line : S.ContactLog) std::printf("      %s\n", Line.c_str());
	int Stuck = 0;
	const double StandMin = std::atof(HtsTest::Setting("standmin", "100").c_str());
	for (int K = 0; K < W.VehicleCount(); ++K)
	{
		const WorldVehicle& V = W.VehicleAt(K);
		if (V.StandFor < StandMin) continue;
		const JunctionVerdict& Vd = W.Junctions().VerdictFor(V.Brain.Id);
		const VehiclePose Pz = W.PoseOf(V);
		if (++Stuck <= 40)
			std::printf("      standing %.0f s: #%d %s road %d%s s %.1f d %.2f dir %d %s conn %d next %d | junction %s%s | at %.1f/%.1f\n", V.StandFor, V.Brain.Id, V.Brain.Type->Name.c_str(), V.Brain.RoadId,
				Net.IsConnectorRoad(V.Brain.RoadId) ? " (in a junction)" : "", V.Brain.S, V.Brain.D, V.Brain.Dir, ToString(V.Brain.State), V.Connector, V.NextConnector, Vd.bStop ? "STOP " : "go ",
				Vd.bStop || Vd.Why != JunctionVerdict::Reason::None ? ToString(Vd.Why) : "-", Pz.Position.X, Pz.Position.Y);
	}
	std::printf("    vehicles standing for more than 100 s: %d\n", Stuck);
	if (bSpeedStats)
	{
		double All = 0.0;
		for (const SpeedBucket& B : Buckets) All += B.Count;
		static const char* Names[6] = { "under 15 m to the end", "15-40 m", "40-100 m", "100-250 m", "over 250 m", "inside a junction" };
		for (int K = 0; K < 6; ++K)
		{
			const SpeedBucket& B = Buckets[K];
			if (B.Count > 0.0)
				std::printf("    %-22s %5.1f %% of the time: mean speed %.1f m/s, mean limit %.1f m/s, standing %.1f %%\n", Names[K], 100.0 * B.Count / All, B.VSum / B.Count, B.LimitSum / B.Count, 100.0 * B.Standing / B.Count);
		}
		for (int K = 0; K < 10; ++K)
			if (StateCount[K] > 0.0) std::printf("    state %-12s %5.1f %% of the time, standing %.1f %% of it\n", ToString(static_cast<DriverState>(K)), 100.0 * StateCount[K] / All, 100.0 * StateStanding[K] / StateCount[K]);
		for (const auto& KV : StandReason) std::printf("    standing: %-50s %5.2f %% of the time\n", KV.first.c_str(), 100.0 * KV.second / All);
	}
}

/** Several runs of a crowd on the real graph, one world per seed, the numbers added up: --filter Debug_RealBatch --set graph=... --set world=1 [--set seeds=4 --set vehicles=300 --set seconds=1800 --set allvisible=1 ...].
 *  Contacts and jams vary a lot from one seed to the next; a change is judged on the sum over several. */
HTS_TEST(Debug_RealBatch)
{
	const std::string Path = HtsTest::Setting("graph");
	if (Path.empty() || HtsTest::Setting("batch").empty()) return;
	std::string Text;
	RoadGraph G;
	FaultList Faults;
	if (!ReadWhole(Path, Text) || !LoadRoadGraph(Text, G, Faults))
	{
		std::printf("    cannot read or load %s\n", Path.c_str());
		return;
	}
	Text.clear();
	Text.shrink_to_fit();
	Network Net;
	FaultList NetFaults;
	NetworkOptions NO;
	NO.DesignHalfLen = std::atof(HtsTest::Setting("designhl", "2.6").c_str());
	NO.MaxSetback = std::atof(HtsTest::Setting("maxsetback", "8").c_str());
	NO.SwingHalfLen = std::atof(HtsTest::Setting("swinghl", "4.0").c_str());
	Net.Build(G, NO, NetFaults);
	const int Seeds = std::atoi(HtsTest::Setting("seeds", "4").c_str());
	const int Target = std::atoi(HtsTest::Setting("vehicles", "300").c_str());
	const double Seconds = std::atof(HtsTest::Setting("seconds", "1800").c_str());
	const double Dt = std::atof(HtsTest::Setting("dt", "0.1").c_str());
	std::vector<int> Roads;
	std::vector<double> Cum;
	double Total = 0.0;
	std::vector<char> Seen(static_cast<size_t>(Net.GraphRoadCount()), 0);
	for (const GraphComponent& C : G.Components)
		if (C.bSpawn)
			for (int GraphRoad : C.Roads)
			{
				const int R = Net.ChainOf(GraphRoad);
				if (Seen[static_cast<size_t>(R)] != 0 || Net.RoadOf(R).Length() <= 60.0) continue;
				Seen[static_cast<size_t>(R)] = 1;
				Roads.push_back(R);
				Total += Net.RoadOf(R).Length();
				Cum.push_back(Total);
			}
	struct Sum
	{
		int Contacts = 0, Deep = 0, Removed = 0, Standing = 0, Phase = 0, JamPh = 0, AtLine = 0, Place[3] = { 0, 0, 0 }, Peak[4] = { 0, 0, 0, 0 }, Passes = 0, Exited = 0, Stuck60 = 0;
		int Class[3] = { 0, 0, 0 }, Long = 0, InJunction = 0;
		double Deepest = 0.0, Speed = 0.0, Ms = 0.0;
	} All;
	const int FirstSeed = std::atoi(HtsTest::Setting("first", "1").c_str());
	const int JWatch = std::atoi(HtsTest::Setting("jwatch", "-1").c_str());
	for (int Seed = FirstSeed; Seed <= Seeds; ++Seed)
	{
		WorldParams P;
		P.Seed = static_cast<uint64_t>(Seed);
		P.bAllVisible = !HtsTest::Setting("allvisible").empty();
		P.bDebug = JWatch > 0;
		P.DebugVehicleId = JWatch;
		P.StallProgress = std::atof(HtsTest::Setting("stall", "1.5").c_str());
		P.bAvoidRings = HtsTest::Setting("rings", "1") != "0";
		P.JamPhaseAfter = std::atof(HtsTest::Setting("jamphase", "100").c_str());
		P.Junction.BehindSkipDistance = std::atof(HtsTest::Setting("behind", "6").c_str());
		P.GuardCreepSpeed = std::atof(HtsTest::Setting("guardcreep", "0.6").c_str());
		P.GuardPatience = std::atof(HtsTest::Setting("guardpat", "15").c_str());
		P.GuardGrace = std::atof(HtsTest::Setting("guardgrace", "8").c_str());
		P.Junction.PassMargin = std::atof(HtsTest::Setting("passmargin", "0.3").c_str());
		P.Junction.MaxSwing = std::atof(HtsTest::Setting("maxswing", "2.5").c_str());
		P.Junction.ClearMargin = std::atof(HtsTest::Setting("clearmargin", "1.0").c_str());
		P.Junction.MinTimeGap = std::atof(HtsTest::Setting("mintimegap", "1.8").c_str());
		P.Junction.EqualTimeGap = std::atof(HtsTest::Setting("equalgap", "0.9").c_str());
		P.bChainStops = HtsTest::Setting("chain", "1") != "0";
		P.GuardMinSpeed = std::atof(HtsTest::Setting("guardmin", "0.3").c_str());
		P.GuardDepth = std::atof(HtsTest::Setting("guarddepth", "0.02").c_str());
		TrafficWorld W;
		W.Init(Net, P);
		Rng Pick;
		Pick.Seed(P.Seed + 99, 7);
		const int Steps = RoundToInt(Seconds / Dt);
		double StepSeconds = 0.0, VSum = 0.0;
		long VCount = 0;
		for (int I = 0; I < Steps; ++I)
		{
			if (I % std::max(1, RoundToInt(2.0 / Dt)) == 0) // every 2 s of simulated time
			{
				int Tries = 0;
				while (W.VehicleCount() < Target && Tries++ < 50 * Target)
				{
					const double X = Pick.NextDouble() * Total;
					const size_t K = static_cast<size_t>(std::lower_bound(Cum.begin(), Cum.end(), X) - Cum.begin());
					if (K >= Roads.size()) continue;
					const double Len = Net.RoadOf(Roads[K]).Length();
					W.SpawnRandom(Roads[K], Pick.Chance(0.5) ? 1 : -1, Pick.Range(10.0, Len - 10.0), 4.0);
				}
			}
			W.WatchJunctionVerdict(JWatch);
			if (!HtsTest::Setting("trace").empty() && I % 20 == 0 && W.Now() >= std::atof(HtsTest::Setting("tracefrom", "0").c_str()))
			{
				const std::string Tr = "," + HtsTest::Setting("trace") + ",";
				for (int K = 0; K < W.VehicleCount(); ++K)
				{
					const WorldVehicle& V = W.VehicleAt(K);
					if (Tr.find("," + std::to_string(V.Brain.Id) + ",") == std::string::npos) continue;
					const JunctionVerdict& Vd = W.Junctions().VerdictFor(V.Brain.Id);
					std::printf("      trace t %.1f #%d road %d%s s %.2f v %.2f stand %.1f lead #%d junction %s%s guard %.1f state %s%c", W.Now(), V.Brain.Id, V.Brain.RoadId, Net.IsConnectorRoad(V.Brain.RoadId) ? " (path)" : "", V.Brain.S, V.Brain.V, V.StandFor,
						V.LeadAgent, Vd.bStop ? "STOP " : "go ", Vd.bStop || Vd.Why != JunctionVerdict::Reason::None ? ToString(Vd.Why) : "-", std::min(W.GuardStopOf(V.Brain.Id), 999.0), ToString(V.Brain.State), 10);
				}
			}
			const auto S0 = std::chrono::steady_clock::now();
			W.Step(Dt);
			StepSeconds += Elapsed(S0);
			if (I % 50 == 0)
				for (int K = 0; K < W.VehicleCount(); ++K)
				{
					VSum += std::fabs(W.VehicleAt(K).Brain.V);
					++VCount;
				}
		}
		W.FlushContactStats();
		const WorldStats& S = W.Stats();
		int Standing = 0, Stuck60 = 0;
		for (int K = 0; K < W.VehicleCount(); ++K)
		{
			Standing += W.VehicleAt(K).StandFor >= 100.0 ? 1 : 0;
			Stuck60 += W.VehicleAt(K).StandFor >= 60.0 ? 1 : 0;
		}
		const int Deep = static_cast<int>(std::count_if(S.ContactLog.begin(), S.ContactLog.end(), [](const std::string& L) { return L.find("DEEPENED") != std::string::npos; }));
		std::printf("    seed %d: contacts %d (deepest %.2f), removed %d (jam %d, director %d), phase-throughs %d, jam phantoms %d, standing >100 s at the end %d, mean speed %.1f m/s, %.2f ms per step\n", Seed, S.Contacts, S.DeepestContact,
			S.RemovedByDirector + S.JamRemovals, S.JamRemovals, S.RemovedByDirector, S.PhaseThroughs, S.JamPhantoms, Standing, VCount > 0 ? VSum / static_cast<double>(VCount) : 0.0, 1000.0 * StepSeconds / Steps);
		if (!HtsTest::Setting("contactlog").empty())
			for (const std::string& Line : S.ContactLog) std::printf("      seed %d: %s\n", Seed, Line.c_str());
		if (!HtsTest::Setting("standreport").empty())
			for (int K = 0; K < W.VehicleCount(); ++K)
			{
				const WorldVehicle& V = W.VehicleAt(K);
				if (V.StandFor < 100.0) continue;
				const JunctionVerdict& Vd = W.Junctions().VerdictFor(V.Brain.Id);
				const JunctionVerdict& Vv = W.Junctions().VerdictFor(V.Brain.Id + (1 << 28));
				std::printf("      seed %d standing %.0f s: #%d %s road %d%s (length %.1f) s %.1f d %.2f dir %d %s conn %d next %d | junction %s%s | next junction %s%s\n", Seed, V.StandFor, V.Brain.Id, V.Brain.Type->Name.c_str(), V.Brain.RoadId,
					Net.IsConnectorRoad(V.Brain.RoadId) ? " (in a junction)" : "", Net.RoadOf(V.Brain.RoadId).Length(), V.Brain.S, V.Brain.D, V.Brain.Dir, ToString(V.Brain.State), V.Connector, V.NextConnector, Vd.bStop ? "STOP " : "go ",
					Vd.bStop || Vd.Why != JunctionVerdict::Reason::None ? ToString(Vd.Why) : "-", Vv.bStop ? "STOP " : "go ", Vv.bStop || Vv.Why != JunctionVerdict::Reason::None ? ToString(Vv.Why) : "-");
			}
		if (!HtsTest::Setting("watch").empty())
		{
			const std::string Watch = "," + HtsTest::Setting("watch") + ",";
			for (int K = 0; K < W.VehicleCount(); ++K)
			{
				const WorldVehicle& V = W.VehicleAt(K);
				if (Watch.find("," + std::to_string(V.Brain.Id) + ",") == std::string::npos) continue;
				const JunctionVerdict& Vd = W.Junctions().VerdictFor(V.Brain.Id);
				const JunctionVerdict& Vv = W.Junctions().VerdictFor(V.Brain.Id + (1 << 28));
				const VehiclePose Pz = W.PoseOf(V);
				std::printf("      seed %d watch #%d %s road %d%s (length %.1f) s %.1f d %.2f dir %d v %.1f %s conn %d next %d stand %.0f lead #%d | junction %s%s stopin %.1f | next junction %s%s | guard %.1f | at %.1f/%.1f\n", Seed, V.Brain.Id, V.Brain.Type->Name.c_str(), V.Brain.RoadId,
					Net.IsConnectorRoad(V.Brain.RoadId) ? " (in a junction)" : "", Net.RoadOf(V.Brain.RoadId).Length(), V.Brain.S, V.Brain.D, V.Brain.Dir, V.Brain.V, ToString(V.Brain.State), V.Connector, V.NextConnector, V.StandFor, V.LeadAgent, Vd.bStop ? "STOP " : "go ",
					Vd.bStop || Vd.Why != JunctionVerdict::Reason::None ? ToString(Vd.Why) : "-", Vd.bStop ? Vd.StopIn : -1.0, Vv.bStop ? "STOP " : "go ", Vv.bStop || Vv.Why != JunctionVerdict::Reason::None ? ToString(Vv.Why) : "-", std::min(W.GuardStopOf(V.Brain.Id), 999.0), Pz.Position.X, Pz.Position.Y);
				if (V.Brain.Id == JWatch) std::printf("        driver: %s%c", V.Brain.DebugText.c_str(), 10);
				if (V.Brain.Id == JWatch)
					for (int K2 = 0; K2 < W.VehicleCount(); ++K2)
					{
						const WorldVehicle& O = W.VehicleAt(K2);
						const VehiclePose Po = W.PoseOf(O);
						if (O.Brain.Id == V.Brain.Id || (Po.Position.XY() - Pz.Position.XY()).Length() > 25.0) continue;
						const JunctionVerdict& Vo = W.Junctions().VerdictFor(O.Brain.Id);
						std::printf("        near #%d %s %.1f m away: road %d%s s %.1f d %.2f dir %d v %.2f %s stand %.0f lead #%d phantom %d | junction %s%s%c", O.Brain.Id, O.Brain.Type->Name.c_str(), (Po.Position.XY() - Pz.Position.XY()).Length(), O.Brain.RoadId,
							Net.IsConnectorRoad(O.Brain.RoadId) ? " (in a junction)" : "", O.Brain.S, O.Brain.D, O.Brain.Dir, O.Brain.V, ToString(O.Brain.State), O.StandFor, O.LeadAgent, O.bPhantom ? 1 : 0, Vo.bStop ? "STOP " : "go ",
							Vo.bStop || Vo.Why != JunctionVerdict::Reason::None ? ToString(Vo.Why) : "-", 10);
					}
			}
			if (JWatch > 0) std::printf("      junction control about #%d:%c%s", JWatch, 10, W.Junctions().DebugText.c_str());
		}
		All.Contacts += S.Contacts;
		All.Class[0] += S.ContactClass[0];
		All.Class[1] += S.ContactClass[1];
		All.Class[2] += S.ContactClass[2];
		All.Long += S.ContactLong;
		All.InJunction += S.ContactInJunction;
		All.Deep += Deep;
		All.Removed += S.RemovedByDirector + S.JamRemovals;
		All.Standing += Standing;
		All.Stuck60 += Stuck60;
		All.Phase += S.PhaseThroughs;
		All.JamPh += S.JamPhantoms;
		All.AtLine += S.ContactAtLine;
		for (int K = 0; K < 4; ++K) All.Peak[K] += S.ContactPeakBins[K];
		for (int K = 0; K < 3; ++K) All.Place[K] += S.ContactPlace[K];
		All.Passes += S.JunctionPasses;
		All.Exited += S.Exited;
		All.Deepest = std::max(All.Deepest, S.DeepestContact);
		All.Speed += VCount > 0 ? VSum / static_cast<double>(VCount) : 0.0;
		All.Ms += 1000.0 * StepSeconds / Steps;
	}
	std::printf("    TOTAL over %d seeds of %d vehicles for %.0f s: contacts %d (deepest %.2f; %d that deepened), removed %d, phase-throughs %d, jam phantoms %d, standing >100 s at the end %d (>60 s: %d), junction passes %d, exited %d, mean speed %.2f m/s, %.2f ms per step\n",
		Seeds, Target, Seconds, All.Contacts, All.Deepest, All.Deep, All.Removed, All.Phase, All.JamPh, All.Standing, All.Stuck60, All.Passes, All.Exited, All.Speed / Seeds, All.Ms / Seeds);
	std::printf("    contacts by place: %d both on roads, %d one in a junction and one on a road (%d of them the road one within 12 m of a road end), %d both in junctions\n", All.Place[0], All.Place[1], All.AtLine, All.Place[2]);
	std::printf("    how deep each pair went at its worst: %d of 0.3-0.5 m, %d of 0.5-1 m, %d of 1-1.5 m, %d deeper than 1.5 m\n", All.Peak[0], All.Peak[1], All.Peak[2], All.Peak[3]);
	std::printf("    contacts by kind: %d both moving over 1 m/s, %d one of them standing, %d both crawling; %d with a long vehicle, %d with somebody on a junction path\n", All.Class[0], All.Class[1], All.Class[2], All.Long, All.InJunction);
}

/** The spawn planner on the real graph: an observer drives along a road (--set ref=NH109 --set speed=12) and the planner keeps the traffic round it:
 *  --filter Debug_SpawnHero --set graph=... --set hero=1 [--set seconds=600 --set level=low|medium|high|epic --set ref=NH109 --set night=1 --set seed=1]. Only when asked for. */
HTS_TEST(Debug_SpawnHero)
{
	const std::string Path = HtsTest::Setting("graph");
	if (Path.empty() || HtsTest::Setting("hero").empty()) return;
	std::string Text;
	RoadGraph G;
	FaultList Faults;
	if (!ReadWhole(Path, Text) || !LoadRoadGraph(Text, G, Faults))
	{
		std::printf("    cannot read or load %s\n", Path.c_str());
		return;
	}
	Text.clear();
	Text.shrink_to_fit();
	Network Net;
	FaultList NetFaults;
	Net.Build(G, NetworkOptions(), NetFaults);
	// the longest road of the network with this ref
	const std::string Ref = HtsTest::Setting("ref", "NH109");
	int Hero = -1;
	for (int R = 0; R < Net.GraphRoadCount(); ++R)
		if (Net.GraphRoadOf(R).Ref.compare(0, Ref.size(), Ref) == 0 && (Hero < 0 || Net.RoadOf(R).Length() > Net.RoadOf(Hero).Length())) Hero = R;
	if (Hero < 0)
	{
		std::printf("    no road with ref %s\n", Ref.c_str());
		return;
	}
	const Road& HeroRoad = Net.RoadOf(Hero);
	const std::string Level = HtsTest::Setting("level", "high");
	SpawnParams SP;
	SP.Profile = ProfileFor(Level == "low" ? QualityLevel::Low : Level == "medium" ? QualityLevel::Medium : Level == "epic" ? QualityLevel::Epic : QualityLevel::High);
	SP.Seed = static_cast<uint64_t>(std::atoi(HtsTest::Setting("seed", "1").c_str()));
	SP.bNight = !HtsTest::Setting("night").empty();
	WorldParams WP;
	WP.Seed = SP.Seed;
	WP.bNight = SP.bNight;
	TrafficWorld W;
	W.Init(Net, WP);
	SpawnPlanner Planner;
	Planner.Init(Net, SP);
	const double Seconds = std::atof(HtsTest::Setting("seconds", "600").c_str());
	const double Speed = std::atof(HtsTest::Setting("speed", "12").c_str());
	std::printf("    hero road %d (%s, %.0f m), level %s, %s\n", Hero, Net.GraphRoadOf(Hero).Ref.c_str(), HeroRoad.Length(), Level.c_str(), SP.bNight ? "night" : "day");
	double S = 30.0, Dir = 1.0, PlannerSeconds = 0.0, WorldSeconds = 0.0, WorstGap = Unlimited;
	const auto Where = [&]() { return Vec2(HeroRoad.Pos(S, 0.0).X, HeroRoad.Pos(S, 0.0).Y); };
	std::vector<SpawnObserver> Obs(1);
	Obs[0].Position = Where();
	const auto T0 = std::chrono::steady_clock::now();
	Planner.Prefill(W, Obs);
	std::printf("    prefill: %d vehicles in %.0f ms\n", W.VehicleCount(), 1000.0 * Elapsed(T0));
	int Steps = 0;
	for (double T = 0.0; T < Seconds; T += 0.05, ++Steps)
	{
		S += Dir * Speed * 0.05;
		if (S > HeroRoad.Length() - 30.0 || S < 30.0)
		{
			Dir = -Dir;
			S = Clamp(S, 30.0, HeroRoad.Length() - 30.0);
		}
		const Vec2 Before = Obs[0].Position;
		Obs[0].Position = Where();
		Obs[0].Velocity = (Obs[0].Position - Before) * (1.0 / 0.05);
		const auto P0 = std::chrono::steady_clock::now();
		Planner.Update(W, Obs, 0.05);
		PlannerSeconds += Elapsed(P0);
		const auto W0 = std::chrono::steady_clock::now();
		W.Step(0.05);
		WorldSeconds += Elapsed(W0);
		if (Steps % 600 == 0)
		{
			const SpawnStats& St = Planner.Stats();
			std::printf("    t %5.0f: vehicles %d (near %d/%d, mid %d/%d, far %d/%d), spawned %d, removed %d, refused %d, contacts %d, planner %.3f ms and world %.2f ms per step\n", T, W.VehicleCount(), St.TierCount[0], St.TierTarget[0],
				St.TierCount[1], St.TierTarget[1], St.TierCount[2], St.TierTarget[2], St.Spawned, St.Removed, St.Refused, W.Stats().Contacts, 1000.0 * PlannerSeconds / (Steps + 1), 1000.0 * WorldSeconds / (Steps + 1));
		}
	}
	const SpawnStats& St = Planner.Stats();
	int InRing = 0;
	for (const SpawnEvent& E : Planner.Log) InRing += E.NearestObserver >= SP.RingInner - 1e-9 ? 1 : 0;
	std::printf("    done: spawned %d (%d in the ring of %zu logged), removed %d, exited %d, contacts %d (deepest %.2f), standing over 100 s: %zu, jam removals %d, planner %.3f ms and world %.2f ms per step (%d steps)\n", St.Spawned, InRing,
		Planner.Log.size(), St.Removed, W.Stats().Exited, W.Stats().Contacts, W.Stats().DeepestContact, W.StuckVehicles(100.0).size(), W.Stats().JamRemovals, 1000.0 * PlannerSeconds / std::max(1, Steps), 1000.0 * WorldSeconds / std::max(1, Steps), Steps);
	for (const std::string& Line : W.Stats().ContactLog) std::printf("      %s\n", Line.c_str());
	(void)WorstGap;
}

/** The D77 cost bench: where a step of the real world goes, headless, with the planner's population around a point of the map:
 *  --filter Debug_StepProfile --set graph=... [--set density=1.5 --set x=1237 --set y=4006 --set steps=200 --set dt=0.05]. Only when asked for. */
HTS_TEST(Debug_StepProfile)
{
	const std::string Path = HtsTest::Setting("graph");
	if (Path.empty()) return;
	std::string Text;
	RoadGraph G;
	FaultList Faults;
	if (!ReadWhole(Path, Text) || !LoadRoadGraph(Text, G, Faults)) { std::printf("    cannot read or load %s\n", Path.c_str()); return; }
	Text.clear();
	Text.shrink_to_fit();
	Network Net;
	FaultList NetFaults;
	Net.Build(G, NetworkOptions(), NetFaults);
	const Vec2 At(std::atof(HtsTest::Setting("x", "1237").c_str()), std::atof(HtsTest::Setting("y", "4006").c_str()));
	const int Steps = std::atoi(HtsTest::Setting("steps", "200").c_str());
	const double Dt = std::atof(HtsTest::Setting("dt", "0.05").c_str());
	TrafficWorld W;
	W.Init(Net, WorldParams());
	SpawnPlanner P;
	SpawnParams SP;
	SP.Profile.DensityScale = std::atof(HtsTest::Setting("density", "1.5").c_str());
	P.Init(Net, SP);
	const std::vector<SpawnObserver> Obs{ SpawnObserver{ At, Vec2(0.0, 0.0) } };
	P.Prefill(W, Obs);
	double Sum = 0.0, Worst = 0.0, PlannerMs = 0.0;
	int WorstStep = -1;
	std::vector<double> Each;
	for (int I = 0; I < Steps; ++I)
	{
		const auto T0 = std::chrono::steady_clock::now();
		P.Update(W, Obs, Dt);
		const auto T1 = std::chrono::steady_clock::now();
		W.Step(Dt);
		const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T1).count();
		PlannerMs += std::chrono::duration<double, std::milli>(T1 - T0).count();
		Sum += Ms;
		Each.push_back(Ms);
		if (Ms > Worst) { Worst = Ms; WorstStep = I; }
	}
	std::sort(Each.begin(), Each.end());
	const WorldStats& St = W.Stats();
	const double N = static_cast<double>(std::max(Steps, 1));
	std::printf("    %d vehicles at density %.2f around (%.0f, %.0f): step %.3f ms average, median %.3f, 95th %.3f, worst %.3f (step %d); planner %.3f ms a step\n", W.VehicleCount(), SP.Profile.DensityScale, At.X, At.Y,
		Sum / N, Each[Each.size() / 2], Each[static_cast<size_t>(Each.size() * 0.95)], Worst, WorstStep, PlannerMs / N);
	std::printf("    by phase (ms a step): snapshot %.3f, guard %.3f, meetings %.3f, junctions %.3f, drivers %.3f, contacts %.3f; thinks %.1f and ticks %.1f a step (%.0f %% think)\n",
		St.PhaseMs[0] / N, St.PhaseMs[1] / N, St.PhaseMs[2] / N, St.PhaseMs[3] / N, St.PhaseMs[4] / N, St.PhaseMs[5] / N, St.Thinks / N, St.Ticks / N, St.Ticks > 0 ? 100.0 * St.Thinks / St.Ticks : 0.0);
	std::printf("    contacts %d, guard brakings %d\n", St.Contacts, St.GuardBrakings);
}

/** A jam around the player on the real graph (D79): the player's body crawls along a road or junction path with the Play's box while the planner's
 *  population drives around; every 10 s the vehicles within reach are listed with their state. --filter Debug_JunctionJam --set graph=...
 *  --set road=25895 --set s=14 --set dir=-1 --set speed=0.3 --set halfwidth=3.0 [--set density=1.5 --set seconds=120 --set reach=60]. Only when asked for. */
HTS_TEST(Debug_JunctionJam)
{
	const std::string Path = HtsTest::Setting("graph");
	if (Path.empty() || HtsTest::Setting("road").empty()) return;
	std::string Text;
	RoadGraph G;
	FaultList Faults;
	if (!ReadWhole(Path, Text) || !LoadRoadGraph(Text, G, Faults)) { std::printf("    cannot read or load %s\n", Path.c_str()); return; }
	Text.clear();
	Text.shrink_to_fit();
	Network Net;
	FaultList NetFaults;
	Net.Build(G, NetworkOptions(), NetFaults);
	const int RoadId = std::atoi(HtsTest::Setting("road").c_str());
	if (RoadId < 0 || RoadId >= Net.RoadCount()) { std::printf("    no road %d\n", RoadId); return; }
	const Road& R = Net.RoadOf(RoadId);
	const int Dir = std::atoi(HtsTest::Setting("dir", "1").c_str()) >= 0 ? 1 : -1;
	const double Speed = std::atof(HtsTest::Setting("speed", "0.3").c_str()), Seconds = std::atof(HtsTest::Setting("seconds", "120").c_str());
	const double Reach = std::atof(HtsTest::Setting("reach", "60").c_str());
	Body Pl;
	Pl.Road = RoadId;
	Pl.S = std::atof(HtsTest::Setting("s", "10").c_str());
	Pl.D = std::atof(HtsTest::Setting("d", "0").c_str());
	Pl.Dir = Dir;
	Pl.HalfLen = std::atof(HtsTest::Setting("halflen", "4.8").c_str());
	Pl.HalfWidth = std::atof(HtsTest::Setting("halfwidth", "1.7").c_str());
	Pl.bIsPlayer = true;
	Pl.AgentId = -1;
	Pl.VAlong = Speed * Dir;
	WorldParams WP;
	WP.bDebug = !HtsTest::Setting("debug").empty();
	TrafficWorld W;
	W.Init(Net, WP);
	SpawnPlanner P;
	SpawnParams SP;
	SP.Profile.DensityScale = std::atof(HtsTest::Setting("density", "1.5").c_str());
	P.Init(Net, SP);
	const Vec2 Centre = R.Pos(Pl.S, 0.0).XY();
	const std::vector<SpawnObserver> Obs{ SpawnObserver{ Centre, Vec2(0.0, 0.0) } };
	P.Prefill(W, Obs);
	std::printf("    road %d%s, the player at s %.1f d %.2f dir %+d at %.1f m/s, box %.1f x %.1f m; %d vehicles around (%.0f, %.0f)\n", RoadId, Net.IsConnectorRoad(RoadId) ? " (a junction path)" : "", Pl.S, Pl.D, Dir, Speed,
		2.0 * Pl.HalfLen, 2.0 * Pl.HalfWidth, W.VehicleCount(), Centre.X, Centre.Y);
	int Steps = 0;
	for (double T = 0.0; T < Seconds && Pl.S > 1.0 && Pl.S < R.Length() - 1.0; T += 0.05, ++Steps)
	{
		W.SetPlayer(Pl);
		P.Update(W, Obs, 0.05);
		W.Step(0.05);
		Pl.S += Speed * Dir * 0.05;
		if (Steps % 200 == 0)
		{
			int Standing = 0, Near = 0;
			std::printf("    t %5.1f player s %.1f:\n", T, Pl.S);
			for (int I = 0; I < W.VehicleCount(); ++I)
			{
				const WorldVehicle& V = W.VehicleAt(I);
				const VehiclePose Pose = W.PoseOf(V);
				const double Dist = (Pose.Position.XY() - Centre).Length();
				if (Dist > Reach) continue;
				++Near;
				const Driver& D = V.Brain;
				if (std::fabs(D.V) < 0.3) ++Standing;
				std::printf("      %4d %-12s road %6d%s s %6.1f d %5.2f dir %+d v %5.2f %s/%s stood %.0f s%s%s\n", D.Id, D.Type->Name.c_str(), D.RoadId, Net.IsConnectorRoad(D.RoadId) ? "p" : " ", D.S, D.D, D.Dir, D.V,
					ToString(D.State), ToString(D.PlanRole), V.StandFor, D.DebugText.empty() ? "" : " | ", D.DebugText.c_str());
			}
			std::printf("      %d within %.0f m, %d standing; contacts %d%s%s\n", Near, Reach, Standing, W.Stats().Contacts, W.Stats().FirstContact.empty() ? "" : " | first: ", W.Stats().FirstContact.c_str());
		}
	}
}

/** Speed jumps of the brain on the real graph (the editor's smooth-motion test replayed headless): the planner's population around a point, then every
 *  20 Hz step a vehicle whose speed changed by more than `jump` m/s in one step is listed with where it was and what it did.
 *  --filter Debug_SpeedJumps --set graph=... [--set x=1237 --set y=4006 --set ring=25 --set density=1.5 --set seconds=10 --set jump=1.0]. Only when asked for. */
HTS_TEST(Debug_SpeedJumps)
{
	const std::string Path = HtsTest::Setting("graph");
	if (Path.empty()) return;
	std::string Text;
	RoadGraph G;
	FaultList Faults;
	if (!ReadWhole(Path, Text) || !LoadRoadGraph(Text, G, Faults)) { std::printf("    cannot read or load %s\n", Path.c_str()); return; }
	Text.clear();
	Text.shrink_to_fit();
	Network Net;
	FaultList NetFaults;
	Net.Build(G, NetworkOptions(), NetFaults);
	const Vec2 At(std::atof(HtsTest::Setting("x", "1237").c_str()), std::atof(HtsTest::Setting("y", "4006").c_str()));
	const double Seconds = std::atof(HtsTest::Setting("seconds", "10").c_str()), Jump = std::atof(HtsTest::Setting("jump", "1.0").c_str());
	WorldParams WP;
	WP.bDebug = !HtsTest::Setting("debug").empty();
	TrafficWorld W;
	W.Init(Net, WP);
	SpawnPlanner P;
	SpawnParams SP;
	SP.Profile.DensityScale = std::atof(HtsTest::Setting("density", "1.5").c_str());
	SP.RingInner = SP.PrefillInner = std::atof(HtsTest::Setting("ring", "25").c_str());
	P.Init(Net, SP);
	const std::vector<SpawnObserver> Obs{ SpawnObserver{ At, Vec2(0.0, 0.0) } };
	P.Prefill(W, Obs);
	struct Last { double V = 0.0; int Road = -1; double S = 0.0; Vec2 Pos; bool bValid = false; };
	const double PosJump = std::atof(HtsTest::Setting("posjump", "0.25").c_str()); // metres the pose moved beyond what its speed says, in one step
	std::map<int, Last> Seen;
	int Jumps = 0;
	for (double T = 0.0; T < Seconds; T += 0.05)
	{
		P.Update(W, Obs, 0.05);
		W.Step(0.05);
		for (int I = 0; I < W.VehicleCount(); ++I)
		{
			const WorldVehicle& V = W.VehicleAt(I);
			const Driver& D = V.Brain;
			Last& L = Seen[D.Id];
			const Vec2 Pos = W.PoseOf(V).Position.XY();
			if (L.bValid)
			{
				const double Moved = (Pos - L.Pos).Length(), Said = 0.5 * (std::fabs(D.V) + std::fabs(L.V)) * 0.05;
				if (std::fabs(Moved - Said) > PosJump)
				{
					++Jumps;
					if (Jumps <= 40)
						std::printf("    t %5.2f #%d %-12s POSE moved %.2f m, speed says %.2f: road %d%s s %.1f -> road %d%s s %.1f d %.2f v %.2f %s\n", T, D.Id, D.Type->Name.c_str(), Moved, Said, L.Road, Net.IsConnectorRoad(L.Road) ? "p" : "", L.S, D.RoadId, Net.IsConnectorRoad(D.RoadId) ? "p" : "", D.S, D.D, D.V, ToString(D.State));
				}
			}
			if (L.bValid && std::fabs(D.V - L.V) > Jump)
			{
				++Jumps;
				if (Jumps <= 40)
					std::printf("    t %5.2f #%d %-12s v %5.2f -> %5.2f (%+.1f m/s2) road %d%s s %.1f -> road %d%s s %.1f d %.2f %s/%s%s%s\n", T, D.Id, D.Type->Name.c_str(), L.V, D.V, (D.V - L.V) / 0.05,
						L.Road, Net.IsConnectorRoad(L.Road) ? "p" : "", L.S, D.RoadId, Net.IsConnectorRoad(D.RoadId) ? "p" : "", D.S, D.D, ToString(D.State), ToString(D.PlanRole), D.DebugText.empty() ? "" : " | ", D.DebugText.c_str());
			}
			L.V = D.V;
			L.Road = D.RoadId;
			L.S = D.S;
			L.Pos = Pos;
			L.bValid = true;
		}
	}
	std::printf("    %d vehicles, %d speed jumps over %.1f m/s in a step in %.0f s; contacts %d\n", W.VehicleCount(), Jumps, Jump, Seconds, W.Stats().Contacts);
}

/** Kinked joins of the real graph (D82): connectors whose two roads meet at a turn the path's own shape does not carry (a short, nearly straight path
 *  between roads whose travel headings differ a lot). --filter Debug_KinkedJoins --set graph=... [--set turn=45 --set maxlen=8]. Only when asked for. */
HTS_TEST(Debug_KinkedJoins)
{
	const std::string Path = HtsTest::Setting("graph");
	if (Path.empty()) return;
	std::string Text;
	RoadGraph G;
	FaultList Faults;
	if (!ReadWhole(Path, Text) || !LoadRoadGraph(Text, G, Faults)) { std::printf("    cannot read or load %s\n", Path.c_str()); return; }
	Text.clear();
	Text.shrink_to_fit();
	Network Net;
	FaultList NetFaults;
	Net.Build(G, NetworkOptions(), NetFaults);
	const double TurnDeg = std::atof(HtsTest::Setting("turn", "45").c_str()), MaxLen = std::atof(HtsTest::Setting("maxlen", "8").c_str());
	const bool bStraightOnly = !HtsTest::Setting("straight").empty(); // only connectors the graph calls straight (their vmax is the roads' own, no turn slowdown)
	int Kinked = 0, Short = 0;
	for (int K = 0; K < Net.ConnectorCount(); ++K)
	{
		const NetConnector& C = Net.Connector(K);
		if (C.Length > MaxLen) continue;
		++Short;
		const Road& From = Net.RoadOf(C.FromRoad);
		const Road& To = Net.RoadOf(C.ToRoad);
		const int FromDir = C.FromEnd == 0 ? -1 : 1, ToDir = C.ToEnd == 0 ? 1 : -1;
		const Vec2 Hin = From.Tangent(C.FromEnd == 0 ? 0.0 : From.Length()) * static_cast<double>(FromDir);
		const Vec2 Hout = To.Tangent(C.ToEnd == 0 ? 0.0 : To.Length()) * static_cast<double>(ToDir);
		const double Turn = std::acos(Clamp(Hin.Dot(Hout), -1.0, 1.0)) * 180.0 / Pi;
		if (Turn < TurnDeg || (bStraightOnly && C.Kind != ConnectorKind::Straight)) continue;
		++Kinked;
		if (Kinked <= 30)
			std::printf("    connector %d (path road %d, junction %d): %.2f m, kind %d, from road %d end %d to road %d end %d, turn %.0f deg, vmax %.1f m/s, path curvature 1/%.1f m\n", K, C.PathRoadId, C.Junction, C.Length,
				static_cast<int>(C.Kind), C.FromRoad, C.FromEnd, C.ToRoad, C.ToEnd, Turn, C.VmaxMs, C.MaxCurvature > 1e-6 ? 1.0 / C.MaxCurvature : 0.0);
	}
	std::printf("    %d connectors under %.0f m, %d of them turn %.0f degrees or more between their roads\n", Short, MaxLen, Kinked, TurnDeg);
}
