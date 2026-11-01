#include "UI/Core/HtsUiDevSpots.h"

#if !defined(UE_BUILD_SHIPPING) || !UE_BUILD_SHIPPING   // a developer tool: not in Shipping
#include <cmath>

#include "World/Core/HtsWorldJson.h"

namespace HtsUi
{
	namespace
	{
		constexpr double DevSpotMaxCoordM = 1.0e6;   // 1000 km: past any map of the game, so a typo (an extra zero, cm for m) is refused, not a fall through the void
		constexpr size_t DevSpotMaxIdLen = 48;
		constexpr size_t DevSpotMaxNameLen = 80;     // bytes of UTF-8: one menu line
		constexpr size_t DevSpotMaxLevelLen = 200;

		char DevSpotLower(char C) { return (C >= 'A' && C <= 'Z') ? static_cast<char>(C - 'A' + 'a') : C; }
		bool DevSpotAlnum(char C) { return (C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z') || (C >= '0' && C <= '9'); }

		bool DevSpotSameText(std::string_view A, std::string_view B)
		{
			if (A.size() != B.size()) return false;
			for (size_t I = 0; I < A.size(); ++I)
				if (DevSpotLower(A[I]) != DevSpotLower(B[I])) return false;
			return true;
		}

		/** Letters, digits, _ (and - when bDash), 1 .. MaxLen of them: safe in a level option, a console line and a package name. */
		bool DevSpotPlainName(std::string_view S, size_t MaxLen, bool bDash)
		{
			if (S.empty() || S.size() > MaxLen) return false;
			for (char C : S)
				if (!DevSpotAlnum(C) && C != '_' && !(bDash && C == '-')) return false;
			return true;
		}

		/** /Game/<folders>/<Map>: letters, digits and _ between single slashes, ending in the map's own name (no ?, #, .., spaces or a drive). */
		bool DevSpotLevelPath(std::string_view Path, std::string_view Map)
		{
			constexpr std::string_view Root = "/Game/";
			if (Path.size() > DevSpotMaxLevelLen || Path.size() <= Root.size() || Path.substr(0, Root.size()) != Root) return false;
			size_t Start = Root.size();
			while (Start <= Path.size())
			{
				const size_t Slash = Path.find('/', Start);
				const std::string_view Part = Path.substr(Start, Slash == std::string_view::npos ? std::string_view::npos : Slash - Start);
				if (!DevSpotPlainName(Part, DevSpotMaxLevelLen, false)) return false;   // also an empty part: "//" or a slash at the end
				if (Slash == std::string_view::npos) return Part == Map;
				Start = Slash + 1;
			}
			return false;
		}

		/** A number member that is finite and within the limit; false (and the reason) otherwise. */
		bool DevSpotNumber(const HtsWorld::Json& Spot, const char* Key, double Limit, double& Out, std::string& Why)
		{
			const HtsWorld::Json* V = Spot.Find(Key);
			if (!V || !V->IsNumber()) { Why = std::string("no number \"") + Key + "\""; return false; }
			if (!std::isfinite(V->Number) || std::fabs(V->Number) > Limit) { Why = std::string("\"") + Key + "\" out of range"; return false; }
			Out = V->Number;
			return true;
		}

		/** (-180, 180]. */
		double DevSpotYaw(double Deg)
		{
			double Y = std::fmod(Deg, 360.0);
			if (Y <= -180.0) Y += 360.0;
			else if (Y > 180.0) Y -= 360.0;
			return Y;
		}
	}

	DevSpotFile DevSpotsFromJson(std::string_view Text, std::vector<std::string>& Problems)
	{
		DevSpotFile Out;
		HtsWorld::Json Root;
		std::string Err;
		if (!HtsWorld::ParseJson(Text, Root, Err)) { Problems.push_back("dev spots: " + Err); return Out; }
		if (!Root.IsObject()) { Problems.push_back("dev spots: the file is not an object"); return Out; }

		if (const HtsWorld::Json* Levels = Root.Find("levels"))
		{
			if (!Levels->IsObject()) Problems.push_back("dev spots: \"levels\" is not an object");
			else
				for (size_t I = 0; I < Levels->Items.size() && I < Levels->Keys.size(); ++I)
				{
					const std::string& Map = Levels->Keys[I];
					const HtsWorld::Json& Path = Levels->Items[I];
					if (!DevSpotPlainName(Map, DevSpotMaxIdLen, false) || !Path.IsString() || !DevSpotLevelPath(Path.Text, Map)) { Problems.push_back("dev spots: level of \"" + Map + "\" is not a /Game/.../" + Map + " package"); continue; }
					if (!DevLevelOf(Out, Map).empty()) { Problems.push_back("dev spots: level of \"" + Map + "\" given twice"); continue; }
					Out.Levels.emplace_back(Map, Path.Text);
				}
		}

		const HtsWorld::Json* List = Root.Find("spots");
		if (!List || !List->IsArray()) { Problems.push_back("dev spots: no \"spots\" list"); return Out; }
		if (List->Size() == 0) { Problems.push_back("dev spots: the list is empty"); return Out; }
		if (!List->Numbers.empty()) Problems.push_back("dev spots: " + std::to_string(List->Numbers.size()) + " numbers in the list are not spots");
		for (size_t I = 0; I < List->Items.size(); ++I)
		{
			const HtsWorld::Json& S = List->Items[I];
			const std::string Where = "dev spots[" + std::to_string(I) + "]";
			if (!S.IsObject()) { Problems.push_back(Where + ": not an object"); continue; }
			DevSpot D;
			const HtsWorld::Json* Id = S.Find("id");
			const HtsWorld::Json* Name = S.Find("name");
			const HtsWorld::Json* Map = S.Find("map");
			if (!Id || !Id->IsString() || !DevSpotPlainName(Id->Text, DevSpotMaxIdLen, true)) { Problems.push_back(Where + ": the id must be 1-48 letters, digits, _ or -"); continue; }
			D.Id = Id->Text;
			if (!Name || !Name->IsString() || Name->Text.empty() || Name->Text.size() > DevSpotMaxNameLen) { Problems.push_back(Where + " " + D.Id + ": the name must be a text of 1-80 bytes"); continue; }
			D.Name = Name->Text;
			if (!Map || !Map->IsString() || !DevSpotPlainName(Map->Text, DevSpotMaxIdLen, false)) { Problems.push_back(Where + " " + D.Id + ": the map must be a short map name"); continue; }
			D.Map = Map->Text;
			std::string Why;
			double Yaw = 0.0;
			if (!DevSpotNumber(S, "x", DevSpotMaxCoordM, D.X, Why) || !DevSpotNumber(S, "y", DevSpotMaxCoordM, D.Y, Why) || !DevSpotNumber(S, "yaw", DevSpotMaxCoordM, Yaw, Why)) { Problems.push_back(Where + " " + D.Id + ": " + Why); continue; }
			D.YawDeg = DevSpotYaw(Yaw);
			if (FindDevSpot(Out, D.Id)) { Problems.push_back(Where + ": the id " + D.Id + " is used twice (the first one stays)"); continue; }
			Out.Spots.push_back(std::move(D));
		}
		return Out;
	}

	std::string DevMapShortName(std::string_view PackageOrName)
	{
		std::string_view S = PackageOrName;
		const size_t Slash = S.rfind('/');
		if (Slash != std::string_view::npos) S = S.substr(Slash + 1);
		const size_t Dot = S.find('.');
		if (Dot != std::string_view::npos) S = S.substr(0, Dot);
		// the editor's play copy of a level: UEDPIE_<instance>_<Map>
		constexpr std::string_view Pie = "UEDPIE_";
		if (S.substr(0, Pie.size()) == Pie)
		{
			size_t I = Pie.size();
			while (I < S.size() && S[I] >= '0' && S[I] <= '9') ++I;
			if (I > Pie.size() && I < S.size() && S[I] == '_') S = S.substr(I + 1);
		}
		return std::string(S);
	}

	bool DevSameMap(std::string_view A, std::string_view B)
	{
		const std::string Sa = DevMapShortName(A), Sb = DevMapShortName(B);
		return !Sa.empty() && DevSpotSameText(Sa, Sb);
	}

	const DevSpot* FindDevSpot(const DevSpotFile& File, std::string_view Id)
	{
		if (Id.empty()) return nullptr;
		for (const DevSpot& S : File.Spots)
			if (DevSpotSameText(S.Id, Id)) return &S;
		return nullptr;
	}

	std::string DevLevelOf(const DevSpotFile& File, std::string_view Map)
	{
		if (Map.empty()) return std::string();
		for (const auto& L : File.Levels)
			if (DevSpotSameText(L.first, Map)) return L.second;
		return std::string();
	}

	DevJump DevJumpFor(const DevSpotFile& File, const DevSpot& Spot, std::string_view CurrentMap, bool bHaveTruck)
	{
		if (DevSameMap(CurrentMap, Spot.Map) && bHaveTruck) return DevJump::Teleport;
		return DevLevelOf(File, Spot.Map).empty() ? DevJump::Unavailable : DevJump::OpenMap;   // another map, or this map without a truck yet (the menu): open the level with the spot
	}
}
#endif
