#include "World/Core/HtsFixtures.h"

#include <cmath>
#include <set>

#include "World/Core/HtsWorldJson.h"

namespace HtsFixtures
{
	bool LoadKit(const std::string& Text, Kit& Out, std::string& Problem)
	{
		HtsWorld::Json Root; std::string Error;
		if (!HtsWorld::ParseJson(Text, Root, Error)) { Problem = "fuel_kit.json: " + Error; return false; }
		const HtsWorld::Json* V = Root.Find("variants");
		if (!V || !V->IsObject()) { Problem = "fuel_kit.json: no \"variants\""; return false; }
		Kit Fresh;
		for (size_t I = 0; I < V->Items.size(); ++I)
		{
			const HtsWorld::Json* P = V->Items[I].Find("pieces");
			if (!P || !P->IsArray() || P->Size() == 0) { Problem = "variant " + V->Keys[I] + ": no pieces"; return false; }
			std::vector<KitPiece> L;
			for (size_t K = 0; K < P->Size(); ++K)
			{
				const HtsWorld::Json& J = P->At(K);
				KitPiece C; C.Mesh = J.StringOr("piece");
				C.X = J.NumberOr("x", NAN); C.Y = J.NumberOr("y", NAN); C.Z = J.NumberOr("z", 0.0); C.Yaw = J.NumberOr("yaw", 0.0);
				if (C.Mesh.empty() || !std::isfinite(C.X) || !std::isfinite(C.Y) || !std::isfinite(C.Z) || !std::isfinite(C.Yaw)) { Problem = "variant " + V->Keys[I] + ": piece " + std::to_string(K) + " has no name or position"; return false; }
				L.push_back(std::move(C));
			}
			Fresh[V->Keys[I]] = std::move(L);
		}
		Out = std::move(Fresh);
		return true;
	}

	bool LoadInstances(const std::string& Text, std::vector<Placed>& Out, std::string& Problem)
	{
		HtsWorld::Json Root; std::string Error;
		if (!HtsWorld::ParseJson(Text, Root, Error) || !Root.IsObject()) { Problem = "instances: " + (Error.empty() ? std::string("not an object") : Error); return false; }
		std::vector<Placed> Fresh;
		for (size_t I = 0; I < Root.Items.size(); ++I)
		{
			const HtsWorld::Json& Rows = Root.Items[I];
			if (!Rows.IsArray()) { Problem = "instances: " + Root.Keys[I] + " is not a list"; return false; }
			for (size_t R = 0; R < Rows.Size(); ++R)
			{
				const HtsWorld::Json& Row = Rows.At(R);
				double V[8] = {};
				bool bOk = Row.IsArray() && (Row.Size() == 7 || Row.Size() == 8);
				for (size_t K = 0; bOk && K < Row.Size(); ++K) { V[K] = Row.NumberAt(K, NAN); bOk = std::isfinite(V[K]); }
				if (!bOk) { Problem = "instances: " + Root.Keys[I] + " row " + std::to_string(R) + " is not seven numbers"; return false; }
				Fresh.push_back(Placed{ Root.Keys[I], V[0], V[1], V[2], V[3], V[4], V[5], V[6], V[7] });
			}
		}
		Out = std::move(Fresh);
		return true;
	}

	bool LoadSites(const std::string& Text, std::vector<Site>& Out, std::string& Problem)
	{
		HtsWorld::Json Root; std::string Error;
		if (!HtsWorld::ParseJson(Text, Root, Error)) { Problem = "fixtures.json: " + Error; return false; }
		const HtsWorld::Json* L = Root.Find("sites");
		if (!L || !L->IsArray()) { Problem = "fixtures.json: no \"sites\" list"; return false; }
		std::vector<Site> Fresh; std::set<std::string> Ids;
		for (size_t I = 0; I < L->Size(); ++I)
		{
			const HtsWorld::Json& J = L->At(I);
			Site S;
			S.Kind = J.StringOr("kind"); S.Id = J.StringOr("id"); S.Name = J.StringOr("name"); S.Variant = J.StringOr("variant"); S.Group = J.StringOr("group");
			S.X = J.NumberOr("x", NAN); S.Y = J.NumberOr("y", NAN); S.Z = J.NumberOr("z", NAN); S.Yaw = J.NumberOr("yaw", NAN);
			S.RoadDistM = J.NumberOr("road_dist_m", 0.0); S.GapM = J.NumberOr("gap_m", 0.0);
			const std::string Where = "fixtures.json site " + std::to_string(I) + " (" + S.Id + "): ";
			if (S.Id.empty() || S.Variant.empty()) { Problem = Where + "no id or variant"; return false; }
			if (S.Kind != "fuel" && S.Kind != "prop") { Problem = Where + "kind must be fuel or prop"; return false; }
			if (!std::isfinite(S.X) || !std::isfinite(S.Y) || !std::isfinite(S.Z) || !std::isfinite(S.Yaw)) { Problem = Where + "x, y, z and yaw must be numbers"; return false; }
			if (!Ids.insert(S.Id).second) { Problem = Where + "the id is used twice"; return false; }
			Fresh.push_back(std::move(S));
		}
		Out = std::move(Fresh);
		return true;
	}

	std::vector<Placed> Layout(const Site& S, const std::vector<KitPiece>& Pieces)
	{
		std::vector<Placed> Out;
		const double Rad = S.Yaw * 3.14159265358979323846 / 180.0, C = std::cos(Rad), Sn = std::sin(Rad);
		for (const KitPiece& P : Pieces)
		{
			const double Lx = P.X, Ly = -P.Y;
			Placed W;
			W.Mesh = P.Mesh;
			W.X = S.X + Lx * C - Ly * Sn; W.Y = S.Y + Lx * Sn + Ly * C; W.Z = S.Z + P.Z; W.Yaw = S.Yaw - P.Yaw;
			Out.push_back(std::move(W));
		}
		return Out;
	}
}
