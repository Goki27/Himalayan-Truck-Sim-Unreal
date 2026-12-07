#include "World/Core/HtsDestruct.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "World/Core/HtsWorldJson.h"

namespace HtsDestruct
{
	namespace
	{
		constexpr double DestructMaxSpeedMs = 100.0;   // a clamp for a broken speed value (360 km/h)
	}

	double PieceMassKg(const PropDef& P, int N)
	{
		const double Share = P.MassKg / (N > 0 ? N : 1);
		return Share > 0.5 ? Share : 0.5;
	}

	Result Resolve(const PropDef& P, const Hit& H)
	{
		Result R;
		if (!std::isfinite(H.ImpactorMassKg) || !(H.ImpactorMassKg > 0.0) || std::isnan(H.ClosingSpeedMs) || !(H.ClosingSpeedMs > 0.0)) return R;
		const double V = std::min(H.ClosingSpeedMs, DestructMaxSpeedMs);
		const double Mp = std::isfinite(P.MassKg) && P.MassKg > 1e-3 ? P.MassKg : 1e-3;
		const double Mi = std::min(H.ImpactorMassKg, 1e7);
		const double E = std::clamp(std::isfinite(P.Restitution) ? P.Restitution : 0.0, 0.0, 0.99);
		const double Brk = std::isfinite(P.BreakEnergyJ) && P.BreakEnergyJ > 1.0 ? P.BreakEnergyJ : 1.0;
		const double Top = std::isfinite(P.ToppleEnergyJ) ? std::clamp(P.ToppleEnergyJ, 0.0, Brk) : 0.0;
		const double Mu = Mi * Mp / (Mi + Mp);
		R.EnergyJ = 0.5 * Mu * V * V * (1.0 - E * E);
		R.Ratio = R.EnergyJ / Brk;
		R.ImpactorSlowedMs = Mp * V * (1.0 + E) / (Mi + Mp);
		if (P.bFixed) { R.ImpactorSlowedMs = V * (1.0 + E); return R; }   // anchored: no debris, the truck stops (and rebounds a little)
		const int N = std::max(1, P.Pieces);
		if (R.Ratio >= 1.0) { R.Out = Outcome::Break; R.PiecesReleased = N; }
		else if (R.Ratio >= 0.5) { R.Out = Outcome::Partial; R.PiecesReleased = std::clamp(static_cast<int>(std::lround(N * (R.Ratio - 0.5) / 0.5)), N > 1 ? 1 : 0, N > 1 ? N - 1 : 0); }
		else if (Top > 0.0 && R.EnergyJ >= Top) R.Out = Outcome::Topple;
		if (R.PiecesReleased > 0) R.PieceSpeedMs = V * (1.0 + E) * Mi / (Mi + Mp) * (R.Ratio >= 1.0 ? 1.0 : 0.6);
		return R;
	}

	bool LoadProps(const std::string& Text, std::vector<PropDef>& Out, std::vector<std::string>& Problems)
	{
		HtsWorld::Json Root; std::string Error;
		if (!HtsWorld::ParseJson(Text, Root, Error)) { Problems.push_back("props.json: " + Error); return false; }
		const HtsWorld::Json* List = Root.Find("props");
		if (!List || !List->IsArray()) { Problems.push_back("props.json: no \"props\" list"); return false; }
		std::vector<PropDef> Fresh; std::set<std::string> Ids;
		for (size_t I = 0; I < List->Size(); ++I)
		{
			const HtsWorld::Json& J = List->At(I);
			PropDef P;
			P.Id = J.StringOr("id"); P.Material = J.StringOr("material"); P.Basis = J.StringOr("basis");
			P.MassKg = J.NumberOr("mass_kg", 0.0); P.Pieces = static_cast<int>(J.NumberOr("pieces", 0.0));
			P.bFixed = J.NumberOr("fixed", 0.0) > 0.5; P.BreakEnergyJ = J.NumberOr("break_j", 0.0); P.ToppleEnergyJ = J.NumberOr("topple_j", 0.0); P.Restitution = J.NumberOr("restitution", 0.1);
			const std::string Where = "props.json entry " + std::to_string(I) + " (" + P.Id + "): ";
			if (P.Id.empty()) { Problems.push_back(Where + "no id"); return false; }
			if (!Ids.insert(P.Id).second) { Problems.push_back(Where + "the id is used twice"); return false; }
			if (!(P.MassKg > 0.0) || !(P.BreakEnergyJ > 0.0) || P.Pieces < 1) { Problems.push_back(Where + "mass_kg, break_j and pieces must be above 0"); return false; }
			if (P.ToppleEnergyJ < 0.0 || P.ToppleEnergyJ > P.BreakEnergyJ) { Problems.push_back(Where + "topple_j must be between 0 and break_j"); return false; }
			if (!(P.Restitution >= 0.0 && P.Restitution < 1.0)) { Problems.push_back(Where + "restitution must be 0..1"); return false; }
			Fresh.push_back(std::move(P));
		}
		Out = std::move(Fresh);
		return true;
	}
}
