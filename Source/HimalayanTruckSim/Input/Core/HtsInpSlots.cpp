#include "Input/Core/HtsInpSlots.h"

#include <cstdio>

namespace HtsInp
{
	namespace
	{
		bool SlDigits(std::string_view S, size_t& At, int MaxLen, int& Out)
		{
			Out = 0;
			int N = 0;
			while (At < S.size() && S[At] >= '0' && S[At] <= '9' && N < MaxLen) { Out = Out * 10 + (S[At] - '0'); ++At; ++N; }
			return N > 0;
		}
		int SlHexVal(char C)
		{
			if (C >= '0' && C <= '9') return C - '0';
			if (C >= 'a' && C <= 'f') return C - 'a' + 10;
			if (C >= 'A' && C <= 'F') return C - 'A' + 10;
			return -1;
		}
		bool SlHex4(std::string_view S, size_t At, unsigned& Out)
		{
			if (At + 4 > S.size()) return false;
			Out = 0;
			for (size_t I = 0; I < 4; ++I)
			{
				const int V = SlHexVal(S[At + I]);
				if (V < 0) return false;
				Out = Out * 16 + static_cast<unsigned>(V);
			}
			return true;
		}
		const char* const SlDirNames[4] = { "Up", "Right", "Down", "Left" };
	}

	std::string DeviceId(unsigned Vendor, unsigned Product, int Instance)
	{
		char Buf[32];
		std::snprintf(Buf, sizeof(Buf), "%04x:%04x#%d", Vendor & 0xffffu, Product & 0xffffu, Instance < 0 ? 0 : Instance);
		return Buf;
	}

	bool ParseDeviceId(std::string_view Id, unsigned& Vendor, unsigned& Product, int& Instance)
	{
		unsigned V = 0, P = 0;
		if (Id.size() < 11 || !SlHex4(Id, 0, V) || Id[4] != ':' || !SlHex4(Id, 5, P) || Id[9] != '#') return false;
		size_t At = 10;
		int N = 0;
		if (!SlDigits(Id, At, 2, N) || At != Id.size() || N > 15) return false;
		Vendor = V; Product = P; Instance = N;
		return true;
	}

	std::string AxisKey(int Slot, int Axis) { return "HtsDev" + std::to_string(Slot) + "_Axis" + std::to_string(Axis + 1); }
	std::string ButtonKey(int Slot, int Button) { return "HtsDev" + std::to_string(Slot) + "_Btn" + std::to_string(Button + 1); }
	std::string HatKey(int Slot, int Hat, int Direction) { return "HtsDev" + std::to_string(Slot) + "_Hat" + std::to_string(Hat + 1) + "_" + SlDirNames[Direction & 3]; }

	bool ParseKey(std::string_view Name, ParsedKey& Out)
	{
		static constexpr std::string_view Prefix = "HtsDev";
		if (Name.substr(0, Prefix.size()) != Prefix) return false;
		size_t At = Prefix.size();
		if (At >= Name.size() || Name[At] < '0' || Name[At] > '9') return false;
		const int Slot = Name[At++] - '0';
		if (Slot >= MaxSlots || At >= Name.size() || Name[At] != '_') return false;
		++At;
		ParsedKey P;
		P.Slot = Slot;
		int N = 0;
		if (Name.substr(At, 4) == "Axis") { At += 4; if (!SlDigits(Name, At, 3, N) || At != Name.size() || N < 1 || N > MaxAxes) return false; P.Kind = 'A'; P.Index = N - 1; }
		else if (Name.substr(At, 3) == "Btn") { At += 3; if (!SlDigits(Name, At, 3, N) || At != Name.size() || N < 1 || N > MaxButtons) return false; P.Kind = 'B'; P.Index = N - 1; }
		else if (Name.substr(At, 3) == "Hat")
		{
			At += 3;
			if (!SlDigits(Name, At, 3, N) || N < 1 || N > MaxHats || At >= Name.size() || Name[At] != '_') return false;
			++At;
			int D = -1;
			for (int I = 0; I < 4; ++I) if (Name.substr(At) == SlDirNames[I]) D = I;
			if (D < 0) return false;
			P.Kind = 'H'; P.Index = N - 1; P.Direction = D;
		}
		else return false;
		Out = P;
		return true;
	}

	int SlotTable::Find(const std::string& Id) const
	{
		if (Id.empty()) return -1;
		for (int I = 0; I < MaxSlots; ++I) if (Slots[static_cast<size_t>(I)] == Id) return I;
		return -1;
	}

	int SlotTable::Assign(const std::string& Id)
	{
		if (Id.empty()) return -1;
		const int Old = Find(Id);
		if (Old >= 0) return Old;
		for (int I = 0; I < MaxSlots; ++I)
			if (Slots[static_cast<size_t>(I)].empty()) { Slots[static_cast<size_t>(I)] = Id; return I; }
		return -1;
	}

	const std::string& SlotTable::IdOf(int Slot) const
	{
		static const std::string None;
		return Slot >= 0 && Slot < MaxSlots ? Slots[static_cast<size_t>(Slot)] : None;
	}

	void SlotTable::Set(const std::vector<std::string>& Ids)
	{
		Slots.assign(MaxSlots, std::string());
		for (size_t I = 0; I < Ids.size() && I < static_cast<size_t>(MaxSlots); ++I)
		{
			unsigned V, P; int N;
			if (!ParseDeviceId(Ids[I], V, P, N) || Find(Ids[I]) >= 0) continue;
			Slots[I] = Ids[I];
		}
	}
}

namespace HtsInp
{
	void HatToDirections(int Centidegrees, bool Out[4])
	{
		Out[0] = Out[1] = Out[2] = Out[3] = false;
		if (Centidegrees < 0 || Centidegrees > 35999) return;
		const double A = Centidegrees / 100.0;
		Out[0] = A <= 67.5 || A >= 292.5;
		Out[1] = A >= 22.5 && A <= 157.5;
		Out[2] = A >= 112.5 && A <= 247.5;
		Out[3] = A >= 202.5 && A <= 337.5;
	}
}
