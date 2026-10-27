#include "Input/Core/HtsInpProfile.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>

#include "World/Core/HtsWorldJson.h"

namespace HtsInp
{
	using HtsWorld::Json;
	using HtsWorld::JsonWriter;

	namespace
	{
		constexpr size_t PfMaxProblems = 100;
		constexpr const char* PfRoleNames[] = { "steer", "throttle", "brake", "clutch", "handbrake", "combined" };
		constexpr const char* PfKindNames[] = { "unknown", "wheel", "pedals", "shifter", "pad", "joystick", "buttonbox" };

		bool PfLiteralKeyOk(const std::string& K)
		{
			if (K.empty() || K.size() > 64) return false;
			for (const char C : K) if (!((C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z') || (C >= '0' && C <= '9') || C == '_')) return false;
			return true;
		}

		std::string PfSourceText(const Source& S) { return S.Device.empty() ? S.Key : S.Device + "/" + S.Key; }

		void PfNote(std::vector<std::string>* Out, const std::string& Text)
		{
			if (Out && Out->size() < PfMaxProblems) Out->push_back(Text);
		}

		bool PfReadNumber(const Json& J, const char* Key, double& Out, const std::string& Path, std::vector<std::string>* P)
		{
			const Json* V = J.Find(Key);
			if (!V) return false;
			if (!V->IsNumber() || !std::isfinite(V->Number)) { PfNote(P, Path + "." + Key + " is not a number: the default is used"); return false; }
			Out = V->Number;
			return true;
		}

		void PfReadBool(const Json& J, const char* Key, bool& Out, const std::string& Path, std::vector<std::string>* P)
		{
			const Json* V = J.Find(Key);
			if (!V) return;
			if (!V->IsBool()) { PfNote(P, Path + "." + Key + " is not true or false: the default is used"); return; }
			Out = V->bValue;
		}

		bool PfReadSource(const Json& J, Source& Out)
		{
			Source S;
			if (const Json* D = J.Find("device")) { if (!D->IsString()) return false; S.Device = D->Text; }
			if (const Json* K = J.Find("key")) { if (!K->IsString()) return false; S.Key = K->Text; }
			if (!SourceIsValid(S)) return false;
			Out = S;
			return true;
		}

		void PfWriteSource(JsonWriter& W, const Source& S)
		{
			W.Key("device").Str(S.Device).Key("key").Str(S.Key);
		}

		void PfWriteCal(JsonWriter& W, const AxisCal& C)
		{
			W.Key("mode").Str(C.Mode == AxisMode::Pedal ? "pedal" : "bipolar").Key("min").Num(C.RawMin).Key("max").Num(C.RawMax);
			W.Key("centre");
			if (C.bCentreSet) W.Num(C.RawCentre); else W.Str("");
			W.Key("deadzone").Num(C.Deadzone).Key("saturation").Num(C.Saturation).Key("curve").Num(C.Curve).Key("invert").Bool(C.bInvert);
		}

		/** (label, source) of everything in the profile that uses a control. */
		std::vector<std::pair<std::string, Source>> PfAllSources(const InputProfile& P)
		{
			std::vector<std::pair<std::string, Source>> Out;
			for (const auto& A : P.Axes) Out.push_back({ RoleName(A.first), A.second.Src });
			for (size_t I = 0; I < P.Shifter.Gates.size(); ++I) Out.push_back({ "shifter gate " + std::to_string(I + 1), P.Shifter.Gates[I] });
			if (!P.Shifter.Reverse.Empty()) Out.push_back({ "shifter reverse", P.Shifter.Reverse });
			if (!P.Shifter.Range.Empty()) Out.push_back({ "shifter range", P.Shifter.Range });
			if (!P.Shifter.Split.Empty()) Out.push_back({ "shifter splitter", P.Shifter.Split });
			return Out;
		}
	}

	const char* RoleName(Role R)
	{
		const int I = static_cast<int>(R);
		return I >= 0 && I < static_cast<int>(Role::Count) ? PfRoleNames[I] : "unknown";
	}

	bool ParseRole(std::string_view Name, Role& Out)
	{
		for (int I = 0; I < static_cast<int>(Role::Count); ++I)
			if (Name == PfRoleNames[I]) { Out = static_cast<Role>(I); return true; }
		return false;
	}

	AxisMode RoleMode(Role R) { return R == Role::Steer || R == Role::Combined ? AxisMode::Bipolar : AxisMode::Pedal; }

	const char* KindName(DeviceKind K)
	{
		const int I = static_cast<int>(K);
		return I >= 0 && I < 7 ? PfKindNames[I] : "unknown";
	}

	bool ParseKind(std::string_view Name, DeviceKind& Out)
	{
		for (int I = 0; I < 7; ++I) if (Name == PfKindNames[I]) { Out = static_cast<DeviceKind>(I); return true; }
		return false;
	}

	bool SourceIsValid(const Source& S)
	{
		if (S.Key.empty()) return false;
		if (S.Device.empty()) return PfLiteralKeyOk(S.Key);
		unsigned V, P; int N;
		ParsedKey K;
		return ParseDeviceId(S.Device, V, P, N) && ParseKey("HtsDev0_" + S.Key, K);
	}

	std::string ResolveKey(const Source& S, const SlotTable& Slots)
	{
		if (!SourceIsValid(S)) return std::string();
		if (S.Device.empty()) return S.Key;
		const int Slot = Slots.Find(S.Device);
		return Slot < 0 ? std::string() : "HtsDev" + std::to_string(Slot) + "_" + S.Key;
	}

	Source SourceOfKey(const std::string& EngineKey, const SlotTable& Slots)
	{
		ParsedKey K;
		if (ParseKey(EngineKey, K))
		{
			const std::string& Id = Slots.IdOf(K.Slot);
			if (Id.empty()) return Source();
			Source S;
			S.Device = Id;
			S.Key = EngineKey.substr(EngineKey.find('_') + 1);
			return S;
		}
		Source S;
		S.Key = EngineKey;
		return SourceIsValid(S) ? S : Source();
	}

	// ---------------------------------------------------------------------------------------------------- the file

	std::string ProfileToJson(const InputProfile& P)
	{
		JsonWriter W;
		W.BeginObject().Key("version").Int(InputProfile::CurrentVersion);
		W.Key("slots").BeginArray();
		for (const std::string& S : P.Slots) W.Str(S);
		W.EndArray();
		W.Key("steer").BeginObject().Key("lock_to_lock").Num(P.Steer.LockToLockDeg).Key("device_range").Num(P.Steer.DeviceRangeDeg).Key("speed_sensitive").Bool(P.Steer.bSpeedSensitive).EndObject();
		const FfbSettings& F = P.Ffb;
		W.Key("ffb").BeginObject().Key("enabled").Bool(F.bEnabled).Key("strength").Num(F.Strength).Key("self_align").Num(F.SelfAlign).Key("road").Num(F.Road).Key("engine").Num(F.Engine)
			.Key("curb").Num(F.Curb).Key("collision").Num(F.Collision).Key("damping").Num(F.Damping).Key("spring").Num(F.Spring).Key("pad_vibration").Num(F.PadVibration)
			.Key("invert").Bool(F.bInvert).Key("max_force").Num(F.MaxForce).EndObject();
		W.Key("axes").BeginObject();
		for (const auto& A : P.Axes)
		{
			W.Key(RoleName(A.first)).BeginObject();
			PfWriteSource(W, A.second.Src);
			PfWriteCal(W, A.second.Cal);
			W.Key("throttle_positive").Bool(A.second.bThrottleIsPositive);
			W.EndObject();
		}
		W.EndObject();
		if (P.Shifter.Present())
		{
			const ShifterBinding& S = P.Shifter;
			W.Key("shifter").BeginObject().Key("range").Bool(S.Cfg.bRange).Key("splitter").Bool(S.Cfg.bSplitter).Key("reverse_gate").Bool(S.Cfg.bReverse);
			W.Key("gates").BeginArray();
			for (const Source& G : S.Gates) { W.BeginObject(); PfWriteSource(W, G); W.EndObject(); }
			W.EndArray();
			auto Opt = [&](const char* Name, const Source& Src) { if (!Src.Empty()) { W.Key(Name).BeginObject(); PfWriteSource(W, Src); W.EndObject(); } };
			Opt("reverse", S.Reverse); Opt("range_switch", S.Range); Opt("split_switch", S.Split);
			W.EndObject();
		}
		W.EndObject();
		return W.Output();
	}

	ProfileLoad ProfileFromJson(std::string_view Text)
	{
		ProfileLoad L;
		std::vector<std::string>& Pr = L.Problems;
		Json Root;
		std::string Error;
		if (!HtsWorld::ParseJson(Text, Root, Error)) { PfNote(&Pr, "the device settings could not be read (" + Error + "): defaults are used"); return L; }
		if (!Root.IsObject()) { PfNote(&Pr, "the device settings are not a JSON object: defaults are used"); return L; }
		L.bUsable = true;
		InputProfile& P = L.Value;

		double Version = InputProfile::CurrentVersion;
		PfReadNumber(Root, "version", Version, "", &Pr);
		if (Version > InputProfile::CurrentVersion) PfNote(&Pr, "the device settings are from a newer version of the game: the keys that are known are used");

		if (const Json* Slots = Root.Find("slots"))
		{
			if (Slots->IsArray())
			{
				for (size_t I = 0; I < Slots->Items.size() && P.Slots.size() < static_cast<size_t>(MaxSlots); ++I)
					P.Slots.push_back(Slots->Items[I].IsString() && Slots->Items[I].Text.size() <= 32 ? Slots->Items[I].Text : std::string());
			}
			else PfNote(&Pr, "slots is not a list");
		}

		if (const Json* St = Root.Find("steer"))
		{
			if (St->IsObject())
			{
				PfReadNumber(*St, "lock_to_lock", P.Steer.LockToLockDeg, "steer", &Pr);
				PfReadNumber(*St, "device_range", P.Steer.DeviceRangeDeg, "steer", &Pr);
				PfReadBool(*St, "speed_sensitive", P.Steer.bSpeedSensitive, "steer", &Pr);
				if (Sanitise(P.Steer)) PfNote(&Pr, "steer: a value was out of range and was clamped");
			}
			else PfNote(&Pr, "steer is not an object");
		}

		if (const Json* Ff = Root.Find("ffb"))
		{
			if (Ff->IsObject())
			{
				FfbSettings& F = P.Ffb;
				PfReadBool(*Ff, "enabled", F.bEnabled, "ffb", &Pr);
				PfReadBool(*Ff, "invert", F.bInvert, "ffb", &Pr);
				struct Field { const char* Name; double* Value; };
				for (const Field& Fl : { Field{ "strength", &F.Strength }, Field{ "self_align", &F.SelfAlign }, Field{ "road", &F.Road }, Field{ "engine", &F.Engine }, Field{ "curb", &F.Curb },
					Field{ "collision", &F.Collision }, Field{ "damping", &F.Damping }, Field{ "spring", &F.Spring }, Field{ "pad_vibration", &F.PadVibration }, Field{ "max_force", &F.MaxForce } })
					PfReadNumber(*Ff, Fl.Name, *Fl.Value, "ffb", &Pr);
				if (Sanitise(F)) PfNote(&Pr, "ffb: a value was out of range and was clamped");
			}
			else PfNote(&Pr, "ffb is not an object");
		}

		if (const Json* Axes = Root.Find("axes"))
		{
			if (Axes->IsObject())
			{
				for (size_t I = 0; I < Axes->Keys.size() && I < Axes->Items.size(); ++I)
				{
					Role R;
					if (!ParseRole(Axes->Keys[I], R)) { PfNote(&Pr, "axes: '" + Axes->Keys[I].substr(0, 40) + "' is not a role: ignored"); continue; }
					const Json& A = Axes->Items[I];
					AxisBinding B;
					if (!A.IsObject() || !PfReadSource(A, B.Src)) { PfNote(&Pr, std::string("axes.") + RoleName(R) + ": no valid device control: not bound"); continue; }
					const std::string Path = std::string("axes.") + RoleName(R);
					B.Cal.Mode = RoleMode(R);
					PfReadNumber(A, "min", B.Cal.RawMin, Path, &Pr);
					PfReadNumber(A, "max", B.Cal.RawMax, Path, &Pr);
					if (const Json* C = A.Find("centre")) { if (C->IsNumber() && std::isfinite(C->Number)) { B.Cal.RawCentre = C->Number; B.Cal.bCentreSet = true; } }
					PfReadNumber(A, "deadzone", B.Cal.Deadzone, Path, &Pr);
					PfReadNumber(A, "saturation", B.Cal.Saturation, Path, &Pr);
					PfReadNumber(A, "curve", B.Cal.Curve, Path, &Pr);
					PfReadBool(A, "invert", B.Cal.bInvert, Path, &Pr);
					PfReadBool(A, "throttle_positive", B.bThrottleIsPositive, Path, &Pr);
					if (Sanitise(B.Cal)) PfNote(&Pr, Path + ": a value was out of range and was clamped");
					B.Cal.Mode = RoleMode(R);
					P.Axes[R] = B;
				}
			}
			else PfNote(&Pr, "axes is not an object");
		}

		if (const Json* Sh = Root.Find("shifter"))
		{
			ShifterBinding S;
			bool bOk = Sh->IsObject();
			if (bOk)
			{
				PfReadBool(*Sh, "range", S.Cfg.bRange, "shifter", &Pr);
				PfReadBool(*Sh, "splitter", S.Cfg.bSplitter, "shifter", &Pr);
				PfReadBool(*Sh, "reverse_gate", S.Cfg.bReverse, "shifter", &Pr);
				const Json* G = Sh->Find("gates");
				bOk = G && G->IsArray() && !G->Items.empty() && G->Items.size() <= 8;
				if (bOk)
					for (const Json& Gate : G->Items)
					{
						Source Src;
						if (!Gate.IsObject() || !PfReadSource(Gate, Src)) { bOk = false; break; }
						S.Gates.push_back(Src);
					}
				auto Opt = [&](const char* Name, Source& Out) { if (const Json* J = Sh->Find(Name)) { if (!J->IsObject() || !PfReadSource(*J, Out)) bOk = false; } };
				Opt("reverse", S.Reverse); Opt("range_switch", S.Range); Opt("split_switch", S.Split);
			}
			if (bOk) { S.Cfg.Positions = static_cast<int>(S.Gates.size()); P.Shifter = S; }
			else PfNote(&Pr, "shifter: the gates are missing or wrong: no shifter");
		}

		// one control, one job: the first in table order keeps it
		std::set<std::string> Used;
		for (auto It = P.Axes.begin(); It != P.Axes.end();)
		{
			if (!Used.insert(PfSourceText(It->second.Src)).second) { PfNote(&Pr, std::string("axes.") + RoleName(It->first) + ": its control is already used: not bound"); It = P.Axes.erase(It); }
			else ++It;
		}
		auto Claim = [&](Source& S, const char* What)
		{
			if (!S.Empty() && !Used.insert(PfSourceText(S)).second) { PfNote(&Pr, std::string("shifter ") + What + ": its control is already used: not bound"); S = Source(); return false; }
			return true;
		};
		if (P.Shifter.Present())
		{
			bool bOk = true;
			for (Source& G : P.Shifter.Gates) bOk = Claim(G, "gate") && bOk;
			Claim(P.Shifter.Reverse, "reverse"); Claim(P.Shifter.Range, "range"); Claim(P.Shifter.Split, "splitter");
			if (!bOk) P.Shifter = ShifterBinding();
		}
		return L;
	}

	std::vector<std::string> BindAxis(InputProfile& P, Role R, const Source& Src, const AxisCal& Cal)
	{
		std::vector<std::string> Lost;
		if (!SourceIsValid(Src)) return Lost;
		for (auto It = P.Axes.begin(); It != P.Axes.end();)
		{
			if (It->first != R && It->second.Src == Src) { Lost.push_back(std::string(RoleName(It->first)) + " lost its control"); It = P.Axes.erase(It); }
			else ++It;
		}
		AxisBinding B;
		B.Src = Src;
		B.Cal = Cal;
		Sanitise(B.Cal);
		B.Cal.Mode = RoleMode(R);
		P.Axes[R] = B;
		return Lost;
	}

	void UnbindAxis(InputProfile& P, Role R)
	{
		P.Axes.erase(R);
	}

	std::vector<std::string> Conflicts(const InputProfile& P)
	{
		std::vector<std::string> Out;
		std::map<std::string, std::string> Seen;
		for (const auto& L : PfAllSources(P))
		{
			const std::string Key = PfSourceText(L.second);
			const auto It = Seen.find(Key);
			if (It != Seen.end()) Out.push_back(L.first + " and " + It->second + " use the same control (" + Key + ")");
			else Seen[Key] = L.first;
		}
		return Out;
	}

	std::vector<std::string> UsedKeys(const InputProfile& P, const SlotTable& Slots)
	{
		std::vector<std::string> Out;
		for (const auto& L : PfAllSources(P))
		{
			const std::string K = ResolveKey(L.second, Slots);
			if (!K.empty() && std::find(Out.begin(), Out.end(), K) == Out.end()) Out.push_back(K);
		}
		return Out;
	}

	// ---------------------------------------------------------------------------------------------------- known devices

	namespace
	{
		const DeviceTemplate& PfBuiltIn()
		{
			static const DeviceTemplate T = [] { DeviceTemplate D; D.Kind = DeviceKind::Unknown; D.Name = "USB device"; D.RangeDeg = 0.0; D.SteerAxis = -1; return D; }();
			return T;
		}

		bool PfParseHex4(const Json& J, const char* Key, unsigned& Out)
		{
			const Json* V = J.Find(Key);
			if (!V || !V->IsString() || V->Text.size() != 4) return false;
			unsigned R = 0;
			for (const char C : V->Text)
			{
				int D = C >= '0' && C <= '9' ? C - '0' : (C >= 'a' && C <= 'f' ? C - 'a' + 10 : (C >= 'A' && C <= 'F' ? C - 'A' + 10 : -1));
				if (D < 0) return false;
				R = R * 16 + static_cast<unsigned>(D);
			}
			Out = R;
			return true;
		}
	}

	bool DeviceDb::Load(std::string_view JsonText, std::vector<std::string>* Problems)
	{
		Json Root;
		std::string Error;
		if (!HtsWorld::ParseJson(JsonText, Root, Error) || !Root.IsObject()) return false;
		std::vector<DeviceTemplate> NewRows, NewGeneric;
		auto Read = [&](const Json* List, bool bGeneric, std::vector<DeviceTemplate>& Out)
		{
			if (!List) return;
			if (!List->IsArray()) { PfNote(Problems, "device list is not an array"); return; }
			for (size_t I = 0; I < List->Items.size(); ++I)
			{
				const Json& J = List->Items[I];
				const std::string Where = std::string(bGeneric ? "generic[" : "devices[") + std::to_string(I) + "]";
				DeviceTemplate T;
				const Json* Kind = J.IsObject() ? J.Find("kind") : nullptr;
				const Json* Name = J.IsObject() ? J.Find("name") : nullptr;
				if (!Kind || !Kind->IsString() || !ParseKind(Kind->Text, T.Kind)) { PfNote(Problems, Where + ": no valid kind: skipped"); continue; }
				if (!Name || !Name->IsString() || Name->Text.empty() || Name->Text.size() > 64) { PfNote(Problems, Where + ": no valid name: skipped"); continue; }
				T.Name = Name->Text;
				if (!bGeneric && (!PfParseHex4(J, "vendor", T.Vendor) || !PfParseHex4(J, "product", T.Product))) { PfNote(Problems, Where + ": vendor / product are not 4 hex digits: skipped"); continue; }
				double V = 0.0;
				if (PfReadNumber(J, "range_deg", V, Where, Problems)) T.RangeDeg = V;
				if (T.Kind == DeviceKind::Wheel) { const double Old = T.RangeDeg; T.RangeDeg = std::clamp(T.RangeDeg, 90.0, 2520.0); if (T.RangeDeg != Old) PfNote(Problems, Where + ": range_deg out of range, clamped"); }
				else T.RangeDeg = 0.0;
				PfReadBool(J, "ffb", T.bFfb, Where, Problems);
				PfReadBool(J, "combined_pedals", T.bCombinedPedals, Where, Problems);
				if (PfReadNumber(J, "steer_axis", V, Where, Problems)) { T.SteerAxis = static_cast<int>(V); if (T.SteerAxis < -1 || T.SteerAxis >= MaxAxes) { T.SteerAxis = -1; PfNote(Problems, Where + ": steer_axis out of range, unknown"); } }
				else T.SteerAxis = -1;
				if (const Json* N = J.Find("note")) if (N->IsString()) T.Note = N->Text.substr(0, 200);
				Out.push_back(T);
			}
		};
		Read(Root.Find("devices"), false, NewRows);
		Read(Root.Find("generic"), true, NewGeneric);
		Rows = std::move(NewRows);
		Generic = std::move(NewGeneric);
		return true;
	}

	const DeviceTemplate& DeviceDb::Match(const DeviceInfo& D) const
	{
		for (const DeviceTemplate& T : Rows) if (T.Vendor == D.Vendor && T.Product == D.Product) return T;
		for (const DeviceTemplate& T : Generic) if (T.Kind == D.KindHint) return T;
		for (const DeviceTemplate& T : Generic) if (T.Kind == DeviceKind::Unknown) return T;
		return PfBuiltIn();
	}

	void ApplyDeviceDefaults(InputProfile& P, const DeviceInfo& D, const DeviceTemplate& T)
	{
		const bool bWheel = T.Kind == DeviceKind::Wheel || (T.Kind == DeviceKind::Unknown && D.KindHint == DeviceKind::Wheel);
		if (!bWheel || T.SteerAxis < 0 || P.Axes.count(Role::Steer)) return;
		AxisCal Cal;
		Cal.Mode = AxisMode::Bipolar;
		BindAxis(P, Role::Steer, { D.Id(), "Axis" + std::to_string(T.SteerAxis + 1) }, Cal);
		if (T.RangeDeg > 0.0) P.Steer.DeviceRangeDeg = T.RangeDeg;
		Sanitise(P.Steer);
	}

	void ResetDevice(InputProfile& P, const DeviceInfo& D, const DeviceTemplate& T)
	{
		const std::string Id = D.Id();
		const auto Steer = P.Axes.find(Role::Steer);
		const bool bSteerHere = Steer == P.Axes.end() || Steer->second.Src.Device == Id;
		for (auto It = P.Axes.begin(); It != P.Axes.end();)
		{
			if (It->second.Src.Device == Id) It = P.Axes.erase(It); else ++It;
		}
		bool bShifterHere = false;
		for (const Source& G : P.Shifter.Gates) bShifterHere = bShifterHere || G.Device == Id;
		if (bShifterHere || P.Shifter.Reverse.Device == Id || P.Shifter.Range.Device == Id || P.Shifter.Split.Device == Id) P.Shifter = ShifterBinding();
		if (bSteerHere) P.Steer = SteerConfig();
		ApplyDeviceDefaults(P, D, T);
	}
}

namespace HtsInp
{
	const char* KindTextKey(DeviceKind K)
	{
		switch (K)
		{
		case DeviceKind::Wheel: return "input.kind.wheel";
		case DeviceKind::Pedals: return "input.kind.pedals";
		case DeviceKind::Shifter: return "input.kind.shifter";
		case DeviceKind::Pad: return "input.kind.pad";
		case DeviceKind::Joystick: return "input.kind.joystick";
		case DeviceKind::ButtonBox: return "input.kind.buttonbox";
		default: return "input.kind.unknown";
		}
	}

	std::vector<std::string> BindShifter(InputProfile& P, ShifterControl C, int Position, const Source& Src)
	{
		std::vector<std::string> Out;
		if (!SourceIsValid(Src)) { Out.push_back("that control cannot be used"); return Out; }
		ShifterBinding& S = P.Shifter;
		Source* Slot = nullptr;
		if (C == ShifterControl::Gate)
		{
			const int Count = static_cast<int>(S.Gates.size());
			if (Position < 1 || Position > 8 || Position > Count + 1) { Out.push_back("gear gates are numbered one after another (1 to 8)"); return Out; }
			if (Position == Count + 1) S.Gates.push_back(Source());
			Slot = &S.Gates[static_cast<size_t>(Position - 1)];
		}
		else Slot = C == ShifterControl::Reverse ? &S.Reverse : (C == ShifterControl::Range ? &S.Range : &S.Split);
		const Source Old = *Slot;
		*Slot = Source();                                                // the slot itself does not count as a conflict
		bool bTaken = false;
		for (const auto& L : PfAllSources(P))
			if (L.second == Src) { Out.push_back("that control is already used for " + L.first); bTaken = true; break; }
		if (bTaken)
		{
			*Slot = Old;
			if (C == ShifterControl::Gate && Old.Empty()) S.Gates.pop_back();
			return Out;
		}
		*Slot = Src;
		S.Cfg.Positions = static_cast<int>(S.Gates.size());
		if (C == ShifterControl::Range) S.Cfg.bRange = true;
		if (C == ShifterControl::Split) S.Cfg.bSplitter = true;
		return Out;
	}

	bool UnbindShifter(InputProfile& P, ShifterControl C)
	{
		ShifterBinding& S = P.Shifter;
		switch (C)
		{
		case ShifterControl::Gate:
			if (S.Gates.empty()) return false;
			S.Gates.pop_back();
			if (S.Gates.empty()) S = ShifterBinding();
			else S.Cfg.Positions = static_cast<int>(S.Gates.size());
			return true;
		case ShifterControl::Reverse: if (S.Reverse.Empty()) return false; S.Reverse = Source(); return true;
		case ShifterControl::Range: if (S.Range.Empty()) return false; S.Range = Source(); S.Cfg.bRange = false; return true;
		case ShifterControl::Split: if (S.Split.Empty()) return false; S.Split = Source(); S.Cfg.bSplitter = false; return true;
		}
		return false;
	}
}
