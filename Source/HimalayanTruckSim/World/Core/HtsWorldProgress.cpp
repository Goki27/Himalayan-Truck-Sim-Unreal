#include "World/Core/HtsWorldProgress.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

#include "World/Core/HtsWorldJson.h"

namespace HtsWorld
{
	namespace
	{
		/** 150 for 150.0, 2.5 for 2.5: no trailing zeros, for the texts the player reads. */
		std::string ProgressNumber(double V)
		{
			char Buf[48];
			if (std::fabs(V - std::round(V)) < 1e-9) std::snprintf(Buf, sizeof(Buf), "%.0f", V);
			else std::snprintf(Buf, sizeof(Buf), "%.1f", V);
			return Buf;
		}

		std::string ProgressRequirementText(const Requirement& Q, const RuleBook& Book)
		{
			const StatDef* D = Book.FindStat(Q.Stat);
			std::string S = D && !D->Label.empty() ? D->Label : Q.Stat;
			S += ' ' + ProgressNumber(Q.Min);
			if (D && !D->Unit.empty()) S += ' ' + D->Unit;
			return S;
		}
	}

	bool ProgressState::IsUnlocked(std::string_view Id) const
	{
		return std::find(Unlocked.begin(), Unlocked.end(), Id) != Unlocked.end();
	}

	bool ProgressState::AddUnlocked(std::string_view Id)
	{
		if (IsUnlocked(Id)) return false;
		Unlocked.emplace_back(Id);
		return true;
	}

	double ProgressState::Stat(std::string_view Id) const
	{
		const auto It = Stats.find(std::string(Id));
		return It != Stats.end() ? It->second : 0.0;
	}

	std::string ProgressState::ToJson() const
	{
		JsonWriter W;
		W.BeginObject();
		W.Key("version").Int(Version);
		W.Key("stats").BeginObject();
		for (const auto& KV : Stats) W.Key(KV.first).Num(KV.second);
		W.EndObject();
		W.Key("unlocked").BeginArray();
		for (const std::string& Id : Unlocked) W.Str(Id);
		W.EndArray();
		W.Key("selected_start").Str(SelectedStart);
		W.Key("current_region").Str(CurrentRegion);
		if (bHasLastPosition)
		{
			W.Key("last").BeginObject();
			W.Key("region").Str(LastRegion);
			if (!LastLevel.empty()) W.Key("level").Str(LastLevel);
			W.Key("x").Num(LastX);
			W.Key("y").Num(LastY);
			W.Key("z").Num(LastZ);
			W.Key("yaw").Num(LastYawDeg);
			W.EndObject();
		}
		W.EndObject();
		return W.Output();
	}

	bool ProgressState::FromJson(std::string_view Text, ProgressState& Out, std::string& Error)
	{
		Json Root;
		std::string ParseError;
		if (!ParseJson(Text, Root, ParseError))
		{
			Error = "progress: " + ParseError;
			return false;
		}
		if (!Root.IsObject() || Root.NumberOr("version", 0) < 1)
		{
			Error = "progress: not a progress file (no version)";
			return false;
		}
		ProgressState S;
		S.Version = static_cast<int>(Root.NumberOr("version", CurrentVersion));
		if (const Json* Stats = Root.Find("stats"))
			for (size_t I = 0; I < Stats->Keys.size(); ++I)
				if (Stats->Items[I].IsNumber()) S.Stats[Stats->Keys[I]] = Stats->Items[I].Number;
		if (const Json* Unlocked = Root.Find("unlocked"))
			for (const Json& Id : Unlocked->Items)
				if (Id.IsString()) S.AddUnlocked(Id.Text);
		S.SelectedStart = Root.StringOr("selected_start");
		S.CurrentRegion = Root.StringOr("current_region");
		if (const Json* Last = Root.Find("last"))
			if (Last->IsObject())
			{
				S.bHasLastPosition = true;
				S.LastRegion = Last->StringOr("region");
				S.LastLevel = Last->StringOr("level");
				S.LastX = Last->NumberOr("x", 0.0);
				S.LastY = Last->NumberOr("y", 0.0);
				S.LastZ = Last->NumberOr("z", 0.0);
				S.LastYawDeg = Last->NumberOr("yaw", 0.0);
			}
		Out = std::move(S);
		return true;
	}

	bool operator==(const ProgressState& A, const ProgressState& B)
	{
		return A.Version == B.Version && A.Stats == B.Stats && A.Unlocked == B.Unlocked && A.SelectedStart == B.SelectedStart && A.CurrentRegion == B.CurrentRegion
			&& A.bHasLastPosition == B.bHasLastPosition && A.LastRegion == B.LastRegion && A.LastLevel == B.LastLevel && A.LastX == B.LastX && A.LastY == B.LastY && A.LastZ == B.LastZ && A.LastYawDeg == B.LastYawDeg;
	}

	bool RuleBook::Load(std::string_view Text, std::string& Error)
	{
		Stats.clear();
		Rules.clear();
		Json Root;
		std::string ParseError;
		if (!ParseJson(Text, Root, ParseError))
		{
			Error = "progress_rules.json: " + ParseError;
			return false;
		}
		std::vector<std::string> Problems;
		if (!Root.IsObject() || Root.NumberOr("version", 0) != 1) Problems.push_back("version must be 1");
		std::set<std::string> Seen;
		if (const Json* Defs = Root.Find("stats"))
			for (const Json& D : Defs->Items)
			{
				StatDef S;
				S.Id = D.StringOr("id");
				S.Label = D.StringOr("label");
				S.Unit = D.StringOr("unit");
				S.Start = D.NumberOr("start", 0.0);
				if (S.Id.empty() || !Seen.insert(S.Id).second) Problems.push_back("a stat has no id or its id repeats: " + S.Id);
				Stats.push_back(std::move(S));
			}
		else Problems.push_back("stats is missing");
		Seen.clear();
		const Json* RulesJ = Root.Find("rules");
		if (!RulesJ || !RulesJ->IsObject()) Problems.push_back("rules is missing");
		else
			for (size_t I = 0; I < RulesJ->Keys.size(); ++I)
			{
				Rule R;
				R.Id = RulesJ->Keys[I];
				if (!Seen.insert(R.Id).second) Problems.push_back("rule " + R.Id + " repeats");
				for (const Json& Q : RulesJ->Items[I].Items)
				{
					Requirement Req{ Q.StringOr("stat"), Q.NumberOr("min", 0.0) };
					if (!FindStat(Req.Stat)) Problems.push_back("rule " + R.Id + " names the unknown stat '" + Req.Stat + "'");
					R.All.push_back(std::move(Req));
				}
				Rules.push_back(std::move(R));
			}
		if (!Problems.empty())
		{
			Error = "progress_rules.json:";
			for (const std::string& P : Problems) Error += "\n" + P;
			return false;
		}
		return true;
	}

	const Rule* RuleBook::Find(std::string_view Id) const
	{
		for (const Rule& R : Rules)
			if (R.Id == Id) return &R;
		return nullptr;
	}

	const StatDef* RuleBook::FindStat(std::string_view Id) const
	{
		for (const StatDef& S : Stats)
			if (S.Id == Id) return &S;
		return nullptr;
	}

	ProgressState RuleBook::NewState() const
	{
		ProgressState S;
		for (const StatDef& D : Stats) S.Stats[D.Id] = D.Start;
		return S;
	}

	bool RuleMet(const Rule& R, const ProgressState& S)
	{
		for (const Requirement& Q : R.All)
			if (S.Stat(Q.Stat) < Q.Min) return false;
		return true;
	}

	std::string DescribeMissing(const Rule& R, const RuleBook& Book, const ProgressState& S)
	{
		std::string Out;
		for (const Requirement& Q : R.All)
		{
			if (S.Stat(Q.Stat) >= Q.Min) continue;
			if (!Out.empty()) Out += ", ";
			Out += ProgressRequirementText(Q, Book) + " (you have " + ProgressNumber(S.Stat(Q.Stat)) + ")";
		}
		return Out;
	}

	std::vector<std::string> ValidateRules(const WorldMap& World, const RuleBook& Book)
	{
		std::vector<std::string> P;
		for (const Region& R : World.Regions)
			if (!Book.Find(R.Unlock)) P.push_back("region " + R.Id + " names the unknown rule '" + R.Unlock + "'");
		for (const StartArea& A : World.Areas)
			if (!Book.Find(A.Unlock)) P.push_back("start area " + A.Id + " names the unknown rule '" + A.Unlock + "'");
		return P;
	}

	UnlockStatus RegionStatus(const WorldMap& World, const RuleBook& Book, const ProgressState& S, int RegionIndex)
	{
		UnlockStatus St;
		const Region& R = World.Regions[static_cast<size_t>(RegionIndex)];
		const Rule* Rl = Book.Find(R.Unlock);
		std::string Missing;
		if (S.IsUnlocked(R.Id)) St.bUnlocked = true;
		else if (Rl && RuleMet(*Rl, S)) St.bUnlocked = true;
		else Missing = Rl ? DescribeMissing(*Rl, Book, S) : "an unknown rule";
		St.bAvailable = St.bUnlocked && R.bPlayable;
		if (!R.bPlayable) St.Why = St.bUnlocked ? "Coming later" : "Coming later. Opens with " + Missing;
		else if (!St.bUnlocked) St.Why = "Locked: needs " + Missing;
		return St;
	}

	UnlockStatus AreaStatus(const WorldMap& World, const RuleBook& Book, const ProgressState& S, int AreaIndex)
	{
		UnlockStatus St;
		const StartArea& A = World.Areas[static_cast<size_t>(AreaIndex)];
		const int RI = World.FindRegion(A.Region);
		const UnlockStatus Reg = RI >= 0 ? RegionStatus(World, Book, S, RI) : UnlockStatus();
		const Rule* Rl = Book.Find(A.Unlock);
		std::string Missing;
		if (S.IsUnlocked(A.Id)) St.bUnlocked = true;
		else if (Reg.bUnlocked && Rl && RuleMet(*Rl, S)) St.bUnlocked = true;
		else Missing = Rl ? DescribeMissing(*Rl, Book, S) : "an unknown rule";
		St.bAvailable = St.bUnlocked && (RI < 0 ? false : World.Regions[static_cast<size_t>(RI)].bPlayable);
		if (St.bAvailable) return St;
		if (RI >= 0 && !Reg.bAvailable && !S.IsUnlocked(A.Id)) St.Why = Reg.Why;
		else if (!St.bUnlocked) St.Why = "Locked: needs " + Missing;
		else St.Why = "Coming later";
		return St;
	}

	std::vector<std::string> RefreshUnlocks(const WorldMap& World, const RuleBook& Book, ProgressState& S)
	{
		std::vector<std::string> Added;
		for (size_t I = 0; I < World.Regions.size(); ++I)
			if (RegionStatus(World, Book, S, static_cast<int>(I)).bUnlocked && S.AddUnlocked(World.Regions[I].Id)) Added.push_back(World.Regions[I].Id);
		for (size_t I = 0; I < World.Areas.size(); ++I)
			if (AreaStatus(World, Book, S, static_cast<int>(I)).bUnlocked && S.AddUnlocked(World.Areas[I].Id)) Added.push_back(World.Areas[I].Id);
		return Added;
	}
}
