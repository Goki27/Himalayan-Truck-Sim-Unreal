#include "UI/Core/HtsUiSettings.h"

#include <algorithm>

namespace HtsUi
{
	namespace
	{
		bool UiBindStartsWith(std::string_view S, std::string_view Prefix) { return S.size() >= Prefix.size() && S.substr(0, Prefix.size()) == Prefix; }
		bool UiBindEndsWith(std::string_view S, std::string_view Suffix) { return S.size() >= Suffix.size() && S.substr(S.size() - Suffix.size()) == Suffix; }

		bool UiBindIsReservedForAll(std::string_view K)
		{
			return K == "Tilde" || K == "LeftWindows" || K == "RightWindows" || K == "LeftCommand" || K == "RightCommand";
		}
	}

	bool BindingMap::KeyNameIsValid(std::string_view Key)
	{
		if (Key.empty() || Key.size() > 40) return false;
		for (const char C : Key) if (!((C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z') || (C >= '0' && C <= '9') || C == '_')) return false;
		return true;
	}

	bool BindingMap::KeyIsAxis(std::string_view Key)
	{
		return UiBindEndsWith(Key, "Axis") || Key == "Gamepad_LeftX" || Key == "Gamepad_LeftY" || Key == "Gamepad_RightX" || Key == "Gamepad_RightY";
	}

	void BindingMap::Init(const std::vector<BindingDefault>& Defaults)
	{
		Defs = Defaults;
		Items.clear();
		for (const BindingDefault& D : Defaults)
		{
			Item It;
			It.Def = D;
			It.Cur[0] = D.Key1; It.Cur[1] = D.Key2; It.Cur[2] = D.Pad;
			Items.push_back(It);
		}
	}

	int BindingMap::Find(const std::string& Action) const
	{
		for (size_t I = 0; I < Items.size(); ++I) if (Items[I].Def.Action == Action) return static_cast<int>(I);
		return -1;
	}

	bool BindingMap::Has(const std::string& Action) const { return Find(Action) >= 0; }

	bool BindingMap::ContextsMatch(const Item& A, const Item& B) const
	{
		return (A.Def.Group == "pause") == (B.Def.Group == "pause");
	}

	RebindResult BindingMap::Check(const Item& It, BindSlot Slot, const std::string& Key) const
	{
		if (Key.empty()) return RebindResult::Ok;
		if (!KeyNameIsValid(Key)) return RebindResult::InvalidKey;
		if (UiBindIsReservedForAll(Key)) return RebindResult::Reserved;
		if (Key == "Escape" && It.Def.Group != "pause" && It.Def.Action != "Pause") return RebindResult::Reserved;
		const bool bPadKey = UiBindStartsWith(Key, "Gamepad_");
		if (Slot == BindSlot::Pad)
		{
			if (!bPadKey) return RebindResult::WrongDevice;
			const bool bWantAxis = KeyIsAxis(It.Def.Pad);
			if (KeyIsAxis(Key) != bWantAxis) return RebindResult::WrongDevice;
		}
		else if (bPadKey) return RebindResult::WrongDevice;
		return RebindResult::Ok;
	}

	RebindResult BindingMap::Rebind(const std::string& Action, BindSlot Slot, const std::string& Key, bool bSwapOnConflict, std::string* OtherAction)
	{
		const int Idx = Find(Action);
		if (Idx < 0) return RebindResult::UnknownAction;
		Item& It = Items[static_cast<size_t>(Idx)];
		const int S = static_cast<int>(Slot);
		const RebindResult Check1 = Check(It, Slot, Key);
		if (Check1 != RebindResult::Ok) return Check1;
		if (It.Cur[S] == Key) return RebindResult::Unchanged;
		if (Key.empty())
		{
			It.Cur[S].clear();
			return RebindResult::Ok;
		}
		// another action of the same context that holds the key
		for (size_t J = 0; J < Items.size(); ++J)
		{
			if (static_cast<int>(J) == Idx) continue;
			Item& Other = Items[J];
			if (!ContextsMatch(It, Other)) continue;
			for (int OS = 0; OS < 3; ++OS)
			{
				if (Other.Cur[OS] != Key) continue;
				if (!SlotsClash(It, S, Other, OS)) continue;   // a pad key of the other gearbox context is not taken
				if (OtherAction) *OtherAction = Other.Def.Action;
				if (!bSwapOnConflict) return RebindResult::Conflict;
				const std::string Mine = It.Cur[S];
				if (!Mine.empty() && Check(Other, static_cast<BindSlot>(OS), Mine) != RebindResult::Ok) return RebindResult::Conflict;   // the old key does not fit the other's slot (a button where an axis is needed)
				Other.Cur[OS] = Mine;
				It.Cur[S] = Key;
				return RebindResult::Swapped;
			}
		}
		// the same key in another slot of this action: it moves
		for (int OS = 0; OS < 3; ++OS) if (OS != S && It.Cur[OS] == Key) It.Cur[OS].clear();
		It.Cur[S] = Key;
		return RebindResult::Ok;
	}

	void BindingMap::Reset(const std::string& Action)
	{
		const int Idx = Find(Action);
		if (Idx < 0) return;
		Item& It = Items[static_cast<size_t>(Idx)];
		It.Cur[0] = It.Def.Key1; It.Cur[1] = It.Def.Key2; It.Cur[2] = It.Def.Pad;
	}

	void BindingMap::ResetAll()
	{
		for (Item& It : Items) { It.Cur[0] = It.Def.Key1; It.Cur[1] = It.Def.Key2; It.Cur[2] = It.Def.Pad; }
	}

	std::string BindingMap::Effective(const std::string& Action, BindSlot Slot) const
	{
		const int Idx = Find(Action);
		return Idx < 0 ? std::string() : Items[static_cast<size_t>(Idx)].Cur[static_cast<int>(Slot)];
	}

	bool BindingMap::IsChanged(const std::string& Action) const
	{
		const int Idx = Find(Action);
		if (Idx < 0) return false;
		const Item& It = Items[static_cast<size_t>(Idx)];
		return It.Cur[0] != It.Def.Key1 || It.Cur[1] != It.Def.Key2 || It.Cur[2] != It.Def.Pad;
	}

	bool BindingMap::SlotsClash(const Item& A, int SA, const Item& B, int SB) const
	{
		if (SA == 2 && SB == 2 && !A.Def.PadContext.empty() && !B.Def.PadContext.empty() && A.Def.PadContext != B.Def.PadContext) return false;
		return true;
	}

	std::vector<std::string> BindingMap::Collisions() const
	{
		std::vector<std::string> Out;
		for (size_t A = 0; A < Items.size(); ++A)
			for (size_t B = A + 1; B < Items.size(); ++B)
			{
				if (!ContextsMatch(Items[A], Items[B])) continue;
				for (int SA = 0; SA < 3; ++SA)
					for (int SB = 0; SB < 3; ++SB)
						if (!Items[A].Cur[SA].empty() && Items[A].Cur[SA] == Items[B].Cur[SB] && SlotsClash(Items[A], SA, Items[B], SB))
							Out.push_back(Items[A].Cur[SA] + " is used by " + Items[A].Def.Action + " and " + Items[B].Def.Action);
			}
		return Out;
	}

	std::map<std::string, BindingOverride> BindingMap::Overrides() const
	{
		std::map<std::string, BindingOverride> Out;
		for (const Item& It : Items)
		{
			BindingOverride O;
			if (It.Cur[0] != It.Def.Key1) { O.bKey1 = true; O.Key1 = It.Cur[0]; }
			if (It.Cur[1] != It.Def.Key2) { O.bKey2 = true; O.Key2 = It.Cur[1]; }
			if (It.Cur[2] != It.Def.Pad) { O.bPad = true; O.Pad = It.Cur[2]; }
			if (O.bKey1 || O.bKey2 || O.bPad) Out[It.Def.Action] = O;
		}
		return Out;
	}

	std::vector<std::string> BindingMap::SetOverrides(const std::map<std::string, BindingOverride>& Stored)
	{
		std::vector<std::string> Problems;
		ResetAll();
		struct Change
		{
			int Idx;
			BindSlot Slot;
			std::string Key;
		};
		std::vector<Change> Valid;
		// 1. what can be valid at all (a known action, a key of the right kind)
		for (const auto& [Action, O] : Stored)
		{
			const int Idx = Find(Action);
			if (Idx < 0) { Problems.push_back(Action + ": no such action any more, the saved key is ignored"); continue; }
			const Item& It = Items[static_cast<size_t>(Idx)];
			const struct { bool bSet; const std::string* Key; BindSlot Slot; } Slots[3] = { { O.bKey1, &O.Key1, BindSlot::Key1 }, { O.bKey2, &O.Key2, BindSlot::Key2 }, { O.bPad, &O.Pad, BindSlot::Pad } };
			for (const auto& Sl : Slots)
			{
				if (!Sl.bSet) continue;
				if (Check(It, Sl.Slot, *Sl.Key) != RebindResult::Ok) { Problems.push_back(Action + ": the saved key " + *Sl.Key + " cannot be used, the default stays"); continue; }
				Valid.push_back({ Idx, Sl.Slot, *Sl.Key });
			}
		}
		// 2. empty every slot that gets a new key, so that two actions that swapped keys can be read back in any order
		std::vector<std::string> Original(Valid.size());
		for (size_t I = 0; I < Valid.size(); ++I)
		{
			std::string& Cur = Items[static_cast<size_t>(Valid[I].Idx)].Cur[static_cast<int>(Valid[I].Slot)];
			Original[I] = Cur;
			Cur.clear();
		}
		// 3. put the new keys in; a key that now clashes with an action that was not changed is dropped and the default comes back
		for (size_t I = 0; I < Valid.size(); ++I)
		{
			Item& It = Items[static_cast<size_t>(Valid[I].Idx)];
			std::string Other;
			if (Rebind(It.Def.Action, Valid[I].Slot, Valid[I].Key, false, &Other) == RebindResult::Conflict)
			{
				Problems.push_back(It.Def.Action + ": the saved key " + Valid[I].Key + " is now used by " + Other + ", the default stays");
				It.Cur[static_cast<int>(Valid[I].Slot)] = Original[I];
			}
		}
		// 4. a restored default may clash with another saved key: back to the defaults for the clashing pair
		for (int Guard = 0; Guard < 8 && !Collisions().empty(); ++Guard)
		{
			for (size_t A = 0; A < Items.size(); ++A)
				for (size_t B = A + 1; B < Items.size(); ++B)
				{
					if (!ContextsMatch(Items[A], Items[B])) continue;
					for (int SA = 0; SA < 3; ++SA)
						for (int SB = 0; SB < 3; ++SB)
							if (!Items[A].Cur[SA].empty() && Items[A].Cur[SA] == Items[B].Cur[SB] && SlotsClash(Items[A], SA, Items[B], SB))
							{
								Problems.push_back(Items[A].Def.Action + " and " + Items[B].Def.Action + " shared a key after the update: both are back to the defaults");
								Reset(Items[A].Def.Action);
								Reset(Items[B].Def.Action);
							}
				}
		}
		return Problems;
	}
}
