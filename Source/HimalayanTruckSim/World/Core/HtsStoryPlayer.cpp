#include "World/Core/HtsStoryPlayer.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "World/Core/HtsWorldJson.h"

namespace HtsStory
{
	namespace
	{
		/** "speed:10-200" -> 10, 200; false when it is not two numbers. */
		bool StorySpeedRange(const std::string& C, double& Lo, double& Hi)
		{
			if (C.rfind("speed:", 0) != 0) return false;
			const char* P = C.c_str() + 6; char* End = nullptr;
			Lo = std::strtod(P, &End);
			if (End == P || *End != '-') return false;
			P = End + 1;
			Hi = std::strtod(P, &End);
			return End != P && *End == '\0' && std::isfinite(Lo) && std::isfinite(Hi);
		}

		std::string StoryNumberText(double V)
		{
			char B[64]; std::snprintf(B, sizeof B, "%.9g", V); return B;
		}

		bool StoryConditionHolds(const std::string& Raw, const State& S)
		{
			const bool bNot = !Raw.empty() && Raw[0] == '!';
			const std::string C = bNot ? Raw.substr(1) : Raw;
			double Lo = 0, Hi = 0; bool bOk;
			if (C.rfind("speed:", 0) == 0) bOk = StorySpeedRange(C, Lo, Hi) && S.SpeedKmh >= Lo && S.SpeedKmh <= Hi;
			else bOk = S.Truths.count(C) != 0;
			return bNot ? !bOk : bOk;
		}
	}

	bool Player::Load(const std::string& Text, std::vector<std::string>& Problems)
	{
		HtsWorld::Json Root; std::string Error;
		if (!HtsWorld::ParseJson(Text, Root, Error)) { Problems.push_back("dialogue file: " + Error); return false; }
		const HtsWorld::Json* List = Root.Find("entries");
		if (!List || !List->IsArray()) { Problems.push_back("dialogue file: no \"entries\" list"); return false; }
		std::vector<Entry> Fresh; std::set<std::string> Ids;
		for (const Entry& E : Entries) Ids.insert(E.Id);
		for (size_t I = 0; I < List->Size(); ++I)
		{
			const HtsWorld::Json& J = List->At(I);
			Entry E;
			E.Id = J.StringOr("id"); E.Trigger = J.StringOr("trigger"); E.TextEn = J.StringOr("text_en"); E.TextHi = J.StringOr("text_hi");
			E.Mission = J.StringOr("mission"); E.Speaker = J.StringOr("speaker"); E.Channel = J.StringOr("channel"); E.Group = J.StringOr("group");
			E.bOnce = J.BoolOr("once", false); E.CooldownS = J.NumberOr("cooldown_s", 0.0);
			if (E.Id.empty() || E.Trigger.empty() || E.TextEn.empty()) { Problems.push_back("entry " + std::to_string(I) + " (" + E.Id + "): id, trigger and text_en are needed"); return false; }
			if (!Ids.insert(E.Id).second) { Problems.push_back("the id " + E.Id + " is used twice"); return false; }
			if (const HtsWorld::Json* A = J.Find("args"); A && A->IsObject())
				for (size_t K = 0; K < A->Keys.size(); ++K)
				{
					const HtsWorld::Json& V = A->Items[K];
					E.Args[A->Keys[K]] = V.IsNumber() ? StoryNumberText(V.Number) : V.IsBool() ? (V.bValue ? "true" : "false") : V.Text;
				}
			if (const HtsWorld::Json* C = J.Find("conditions"); C && C->IsArray())
				for (size_t K = 0; K < C->Size(); ++K)
				{
					const std::string Cond = C->At(K).Text;
					const std::string Bare = !Cond.empty() && Cond[0] == '!' ? Cond.substr(1) : Cond;
					double Lo, Hi;
					if (Bare.rfind("speed:", 0) == 0 && !StorySpeedRange(Bare, Lo, Hi)) Problems.push_back(E.Id + ": the condition \"" + Cond + "\" is not a speed range of two numbers");
					E.Conditions.push_back(Cond);
				}
			if (const HtsWorld::Json* T = J.Find("tags"); T && T->IsArray())
				for (size_t K = 0; K < T->Size(); ++K) E.Tags.push_back(T->At(K).Text);
			Fresh.push_back(std::move(E));
		}
		for (Entry& E : Fresh) Entries.push_back(std::move(E));
		return true;
	}

	const Entry* Player::Find(const std::string& Id) const
	{
		for (const Entry& E : Entries) if (E.Id == Id) return &E;
		return nullptr;
	}

	std::vector<const Entry*> Player::OnEvent(const Event& Ev, const State& S)
	{
		std::vector<const Entry*> Out;
		std::set<std::string> GroupsDone;
		for (const Entry& E : Entries)
		{
			if (E.Trigger != Ev.Trigger) continue;
			if (E.bOnce && Played.count(E.Id)) continue;
			if (E.CooldownS > 0.0) { const auto It = LastAt.find(E.Id); if (It != LastAt.end() && Now - It->second < E.CooldownS) continue; }
			if (!E.Group.empty() && GroupsDone.count(E.Group)) continue;
			bool bArgs = true;
			for (const auto& A : E.Args)
			{
				const auto N = Ev.Args.find(A.first);
				if (N != Ev.Args.end()) { if (StoryNumberText(N->second) != A.second) { bArgs = false; break; } continue; }
				const auto T = Ev.TextArgs.find(A.first);
				if (T == Ev.TextArgs.end() || T->second != A.second) { bArgs = false; break; }
			}
			if (!bArgs) continue;
			bool bConds = true;
			for (const std::string& C : E.Conditions) if (!StoryConditionHolds(C, S)) { bConds = false; break; }
			if (!bConds) continue;
			Out.push_back(&E);
			if (!E.Group.empty()) GroupsDone.insert(E.Group);
			Played.insert(E.Id); LastAt[E.Id] = Now;
		}
		return Out;
	}
}
