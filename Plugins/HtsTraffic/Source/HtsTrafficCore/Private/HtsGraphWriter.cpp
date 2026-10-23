#include "HtsGraph.h"
#include "HtsJson.h"

namespace Hts
{
	namespace
	{
		using Json::Writer;

		std::vector<int> ToInts(const std::vector<uint8_t>& V)
		{
			std::vector<int> Out(V.size());
			for (size_t I = 0; I < V.size(); ++I) Out[I] = V[I];
			return Out;
		}

		void WriteRoad(Writer& W, const GraphRoad& R)
		{
			W.BeginObject();
			W.KeyInt("uid", R.Uid);
			W.KeyStr("key", R.Key);
			W.KeyInt("cls", R.Cls);
			W.KeyStr("ref", R.Ref);
			W.KeyStr("name", R.Name);
			W.KeyNum("width", R.Width, 3);
			W.KeyStr("structure", ToString(R.Structure));
			W.KeyBool("dual", R.bDual);
			W.KeyBool("roundabout", R.bRoundabout);
			W.KeyInt("oneway", R.OneWay);
			W.KeyInt("lanes_fwd", R.LanesFwd);
			W.KeyInt("lanes_bwd", R.LanesBwd);
			W.KeyNum("speed_kmh", R.SpeedKmh, 1);
			W.KeyInt("from_j", R.FromJ);
			W.KeyInt("to_j", R.ToJ);
			W.KeyInt("comp", R.Comp);
			W.KeyInt("n", R.N());
			W.KeyNums("s", R.S, 3);
			W.KeyNums("x", R.X, 3);
			W.KeyNums("y", R.Y, 3);
			W.KeyNums("z", R.Z, 3);
			W.KeyNums("hdg", R.Hdg, 6);
			W.KeyNums("curv", R.Curv, 5);
			W.KeyNums("grade", R.Grade, 5);
			W.KeyNums("hw", R.Hw, 3);
			W.KeyNums("el", R.El, 3);
			W.KeyNums("er", R.Er, 3);
			W.KeyNums("vl", R.Vl, 3);
			W.KeyNums("vr", R.Vr, 3);
			W.KeyInts("bl", ToInts(R.Bl));
			W.KeyInts("br", ToInts(R.Br));
			W.KeyNums("dl", R.Dl, 3);
			W.KeyNums("dr", R.Dr, 3);
			W.KeyNums("sf", R.Sf, 3);
			W.KeyNums("sb", R.Sb, 3);
			W.EndObject();
		}

		void WriteJunction(Writer& W, const GraphJunction& J)
		{
			W.BeginObject();
			W.KeyNum("x", J.X, 3).KeyNum("y", J.Y, 3).KeyNum("z", J.Z, 3).KeyNum("r", J.R, 3);
			W.KeyStr("kind", ToString(J.Kind));
			W.KeyStr("control", ToString(J.Control));
			W.KeyInt("signal", J.Signal);
			W.Key("outline").BeginArray(true);
			for (const Vec2& P : J.Outline) W.Nums({ P.X, P.Y }, 3);
			W.EndArray();
			W.Key("arms").BeginArray();
			for (const GraphArm& A : J.Arms)
			{
				W.BeginObject(true);
				W.KeyInt("road", A.Road).KeyInt("end", A.End).KeyNum("width", A.Width, 3).KeyInt("rank", A.Rank);
				W.KeyStr("control", ToString(A.Control)).KeyNum("hdg", A.Hdg, 6);
				W.EndObject();
			}
			W.EndArray();
			W.EndObject();
		}

		void WriteConnector(Writer& W, const GraphConnector& C)
		{
			W.BeginObject();
			W.KeyInt("j", C.J);
			W.KeyInt("from_road", C.FromRoad).KeyInt("from_end", C.FromEnd).KeyInt("from_lane", C.FromLane);
			W.KeyInt("to_road", C.ToRoad).KeyInt("to_end", C.ToEnd).KeyInt("to_lane", C.ToLane);
			W.KeyStr("kind", ToString(C.Kind));
			W.KeyNums("bez", std::vector<double>(C.Bez, C.Bez + 12), 3);
			W.KeyNum("len", C.Len, 3).KeyNum("vmax_kmh", C.VmaxKmh, 1).KeyInt("rank", C.Rank);
			W.Key("conflicts").BeginArray();
			for (const GraphConflict& X : C.Conflicts)
			{
				W.BeginObject(true);
				W.KeyInt("other", X.Other).KeyNum("s", X.S, 3).KeyNum("so", X.So, 3).KeyStr("kind", ToString(X.Kind));
				W.EndObject();
			}
			W.EndArray();
			W.EndObject();
		}

		void WritePlace(Writer& W, const GraphPlace& P)
		{
			W.BeginObject(true);
			W.KeyStr("kind", ToString(P.Kind)).KeyInt("road", P.Road).KeyNum("s", P.S, 3).KeyNum("len", P.Len, 3);
			W.KeyStr("side", ToString(P.Side)).KeyNum("width", P.Width, 3);
			W.KeyNum("x", P.X, 3).KeyNum("y", P.Y, 3).KeyNum("z", P.Z, 3);
			W.EndObject();
		}

		void WriteSignal(Writer& W, const GraphSignal& S)
		{
			W.BeginObject();
			W.KeyInt("junction", S.Junction).KeyNum("cycle", S.Cycle, 1);
			W.Key("phases").BeginArray();
			for (const GraphPhase& P : S.Phases)
			{
				W.BeginObject(true);
				W.KeyNum("start", P.Start, 1).KeyNum("green", P.Green, 1).KeyNum("amber", P.Amber, 1).KeyInts("connectors", P.Connectors);
				W.EndObject();
			}
			W.EndArray();
			W.EndObject();
		}

		void WriteComponent(Writer& W, const GraphComponent& C)
		{
			W.BeginObject(true);
			W.KeyInts("roads", C.Roads).KeyNum("length", C.Length, 3).KeyBool("spawn", C.bSpawn);
			W.EndObject();
		}
	}

	std::string WriteRoadGraph(const RoadGraph& G, bool bPretty)
	{
		Writer W(bPretty);
		W.BeginObject();
		W.KeyStr("format", "hts_road_graph").KeyInt("version", G.Version != 0 ? G.Version : 1);
		W.KeyStr("region", G.Region).KeyStr("run", G.Run).KeyStr("drive_side", G.DriveSide.empty() ? "left" : G.DriveSide);
		W.Key("counts").BeginObject(true);
		W.KeyInt("roads", static_cast<int64_t>(G.Roads.size())).KeyInt("junctions", static_cast<int64_t>(G.Junctions.size()));
		W.KeyInt("connectors", static_cast<int64_t>(G.Connectors.size())).KeyInt("places", static_cast<int64_t>(G.Places.size()));
		W.KeyInt("signals", static_cast<int64_t>(G.Signals.size())).KeyInt("components", static_cast<int64_t>(G.Components.size()));
		W.EndObject();
		W.KeyStr("hash", "0000000000000000");
		W.Key("roads").BeginArray();
		for (const GraphRoad& R : G.Roads) WriteRoad(W, R);
		W.EndArray();
		W.Key("junctions").BeginArray();
		for (const GraphJunction& J : G.Junctions) WriteJunction(W, J);
		W.EndArray();
		W.Key("connectors").BeginArray();
		for (const GraphConnector& C : G.Connectors) WriteConnector(W, C);
		W.EndArray();
		W.Key("places").BeginArray();
		for (const GraphPlace& P : G.Places) WritePlace(W, P);
		W.EndArray();
		W.Key("signals").BeginArray();
		for (const GraphSignal& S : G.Signals) WriteSignal(W, S);
		W.EndArray();
		W.Key("components").BeginArray();
		for (const GraphComponent& C : G.Components) WriteComponent(W, C);
		W.EndArray();
		W.EndObject();

		std::string Text = W.Output();
		Text.push_back('\n');
		uint64_t Hash = 0;
		size_t Offset = 0;
		if (ComputeGraphTextHash(Text, Hash, &Offset))
		{
			static const char Digits[] = "0123456789abcdef";
			for (int I = 0; I < 16; ++I) Text[Offset + static_cast<size_t>(I)] = Digits[(Hash >> ((15 - I) * 4)) & 15u];
		}
		return Text;
	}
}
