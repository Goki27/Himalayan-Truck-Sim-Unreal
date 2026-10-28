#include "Vehicle/Core/HtsAudProfiles.h"

#include <algorithm>
#include <cmath>

#include "World/Core/HtsWorldJson.h"

namespace HtsAud
{
	namespace
	{
		using HtsWorld::Json;

		double PrFin(double V, double Fallback) { return std::isfinite(V) ? V : Fallback; }
		double PrCl(double V, double Lo, double Hi) { return !(V > Lo) ? Lo : (V < Hi ? V : Hi); }

		/** Reads one profile object; false with Error. */
		bool ReadProfile(const Json& J, const std::string& Where, std::string& Id, EngineProfile& P, std::string& Error)
		{
			auto Fail = [&](const std::string& What) { Error = Where + ": " + What; return false; };
			if (!J.IsObject()) return Fail("a profile must be an object");
			const Json* IdJ = J.Find("id");
			if (!IdJ || !IdJ->IsString() || IdJ->Text.empty()) return Fail("\"id\" (a text) is missing");
			Id = IdJ->Text;
			const std::string At = Where + " (" + Id + ")";
			auto FailAt = [&](const std::string& What) { Error = At + ": " + What; return false; };
			// every key first: a typo must not pass silently
			static const char* Known[] = { "id", "cylinders", "firing_order", "banks", "bank_gain", "bank_delay_ms", "cylinder_spread", "idle_rpm", "governor_rpm", "catch_rpm",
				"exhaust_formant_hz", "exhaust_formant_gain", "clatter_hz", "clatter", "cab_boom_hz", "cab_resonance_gain", "turbo", "turbo_whine_hz", "turbo_spool_s", "blow_off",
				"engine_brake", "gear_teeth", "top_gear", "direct_gear", "transfer_teeth", "reverse_alert", "seed",
				"level", "top_speed_kmh", "ratio_spread", "tyre_noise", "air_brakes", "fan_blades", "fan_ratio", "cvt", "grains" };
			for (const std::string& K : J.Keys)
				if (K.empty() || K[0] != '_')
					if (std::none_of(std::begin(Known), std::end(Known), [&](const char* N) { return K == N; })) return FailAt("unknown key \"" + K + "\"");
			auto Num = [&](const char* Key, double& Out) -> bool
			{
				const Json* V = J.Find(Key);
				if (!V) return true;
				if (!V->IsNumber()) { Error = At + ": \"" + Key + "\" must be a number"; return false; }
				Out = V->Number;
				return true;
			};
			auto Int = [&](const char* Key, int Lo, int Hi, int& Out) -> bool
			{
				const Json* V = J.Find(Key);
				if (!V) return true;
				if (!V->IsNumber() || V->Number != std::floor(V->Number) || V->Number < Lo || V->Number > Hi) { Error = At + ": \"" + Key + "\" must be a whole number " + std::to_string(Lo) + ".." + std::to_string(Hi); return false; }
				Out = static_cast<int>(V->Number);
				return true;
			};
			auto Bool = [&](const char* Key, bool& Out) -> bool
			{
				const Json* V = J.Find(Key);
				if (!V) return true;
				if (!V->IsBool()) { Error = At + ": \"" + Key + "\" must be true or false"; return false; }
				Out = V->bValue;
				return true;
			};
			auto Nums = [&](const char* Key, size_t Count, double* Out) -> bool
			{
				const Json* V = J.Find(Key);
				if (!V) return true;
				if (!V->IsArray() || V->Size() != Count || !V->Items.empty()) { Error = At + ": \"" + Key + "\" must be " + std::to_string(Count) + " numbers"; return false; }
				for (size_t I = 0; I < Count; ++I) Out[I] = V->Numbers[I];
				return true;
			};
			if (!Int("cylinders", 1, MaxCylinders, P.Cylinders)) return false;
			const int N = P.Cylinders;
			if (const Json* F = J.Find("firing_order"))
			{
				if (!F->IsArray() || F->Size() != static_cast<size_t>(N) || !F->Items.empty()) return FailAt("\"firing_order\" must be " + std::to_string(N) + " cylinder numbers");
				bool Seen[MaxCylinders] = {};
				for (int K = 0; K < N; ++K)
				{
					const double C = F->Numbers[K];
					if (C != std::floor(C) || C < 1 || C > N || Seen[static_cast<int>(C) - 1]) return FailAt("\"firing_order\" must name each cylinder 1.." + std::to_string(N) + " once");
					Seen[static_cast<int>(C) - 1] = true;
					P.FiringOrder[K] = static_cast<int>(C);
				}
			}
			if (const Json* B = J.Find("banks"))
			{
				if (!B->IsArray() || B->Size() != static_cast<size_t>(N) || !B->Items.empty()) return FailAt("\"banks\" must be " + std::to_string(N) + " numbers, 0 or 1");
				for (int K = 0; K < N; ++K)
				{
					if (B->Numbers[K] != 0.0 && B->Numbers[K] != 1.0) return FailAt("\"banks\" must be 0 or 1");
					P.Bank[K] = static_cast<int>(B->Numbers[K]);
				}
			}
			if (!Nums("bank_gain", 2, P.BankGain) || !Num("bank_delay_ms", P.BankDelayMs) || !Num("cylinder_spread", P.CylinderSpread)) return false;
			if (!Num("idle_rpm", P.IdleRpm) || !Num("governor_rpm", P.GovernorRpm) || !Num("catch_rpm", P.CatchRpm)) return false;
			if (!Nums("exhaust_formant_hz", 3, P.ExhaustFormantHz) || !Nums("exhaust_formant_gain", 3, P.ExhaustFormantGain)) return false;
			if (!Num("clatter_hz", P.ClatterHz) || !Num("clatter", P.Clatter) || !Num("cab_boom_hz", P.CabBoomHz) || !Num("cab_resonance_gain", P.CabResonanceGain)) return false;
			if (!Bool("turbo", P.bTurbo) || !Num("turbo_whine_hz", P.TurboWhineHz) || !Num("turbo_spool_s", P.TurboSpoolS) || !Bool("blow_off", P.bBlowOff)) return false;
			if (const Json* E = J.Find("engine_brake"))
			{
				if (!E->IsString() || (E->Text != "flap" && E->Text != "compression")) return FailAt("\"engine_brake\" must be \"flap\" or \"compression\"");
				P.bCompressionBrake = E->Text == "compression";
			}
			if (!Num("gear_teeth", P.GearTeeth) || !Int("top_gear", 1, 1000000, P.TopGear) || !Int("direct_gear", -1000000, 1000000, P.DirectGear) || !Num("transfer_teeth", P.TransferTeeth)) return false;
			if (!Num("level", P.Level) || !Num("top_speed_kmh", P.TopSpeedKmh) || !Num("ratio_spread", P.RatioSpread) || !Num("tyre_noise", P.TyreNoise) || !Bool("air_brakes", P.bAirBrakes)) return false;
			if (!Num("fan_blades", P.FanBlades) || !Num("fan_ratio", P.FanRatio) || !Bool("cvt", P.bCvt)) return false;
			if (const Json* R = J.Find("reverse_alert"))
			{
				if (!R->IsString() || (R->Text != "jingle" && R->Text != "beeper")) return FailAt("\"reverse_alert\" must be \"jingle\" or \"beeper\"");
				P.Reverse = R->Text == "jingle" ? ReverseAlert::Jingle : ReverseAlert::Beeper;
			}
			if (const Json* S = J.Find("seed"))
			{
				if (!S->IsNumber() || S->Number != std::floor(S->Number) || S->Number < 0.0 || S->Number > 4294967295.0) return FailAt("\"seed\" must be a whole number 0..4294967295");
				P.Seed = static_cast<uint32_t>(S->Number);
			}
			return true;
		}
	}

	const EngineProfile* EngineSounds::Find(std::string_view ProfileId) const
	{
		for (size_t I = 0; I < ProfileIds.size(); ++I) if (ProfileIds[I] == ProfileId) return &Profiles[I];
		return nullptr;
	}

	const EngineProfile* EngineSounds::ForVehicle(std::string_view VehicleId) const
	{
		for (size_t I = 0; I < VehicleIds.size(); ++I) if (VehicleIds[I] == VehicleId) return Find(VehicleProfiles[I]);
		return Find(Default);
	}

	const GrainSetSpec* EngineSounds::GrainsOf(std::string_view ProfileId) const
	{
		for (size_t I = 0; I < ProfileIds.size() && I < ProfileGrains.size(); ++I)
			if (ProfileIds[I] == ProfileId)
			{
				for (const GrainSetSpec& S : GrainSets) if (!ProfileGrains[I].empty() && S.Id == ProfileGrains[I]) return &S;
				return nullptr;
			}
		return nullptr;
	}

	bool ParseEngineSounds(std::string_view Text, EngineSounds& Out, std::string& Error)
	{
		Out = EngineSounds();
		Json Root;
		if (!HtsWorld::ParseJson(Text, Root, Error)) return false;
		if (!Root.IsObject()) { Error = "the file must be an object"; return false; }
		for (const std::string& K : Root.Keys)
			if ((K.empty() || K[0] != '_') && K != "default" && K != "profiles" && K != "vehicles" && K != "grain_sets") { Error = "unknown key \"" + K + "\""; return false; }
		if (const Json* Sets = Root.Find("grain_sets"))
		{
			if (!Sets->IsArray() || !Sets->Numbers.empty()) { Error = "\"grain_sets\" must be a list of grain set objects"; return false; }
			for (size_t I = 0; I < Sets->Items.size(); ++I)
			{
				const Json& S = Sets->Items[I];
				const std::string Where = "grain set " + std::to_string(I + 1);
				if (!S.IsObject()) { Error = Where + ": must be an object"; return false; }
				for (const std::string& K : S.Keys) if ((K.empty() || K[0] != '_') && K != "id" && K != "banks") { Error = Where + ": unknown key \"" + K + "\""; return false; }
				const Json* IdJ = S.Find("id");
				const Json* Banks = S.Find("banks");
				if (!IdJ || !IdJ->IsString() || IdJ->Text.empty()) { Error = Where + ": \"id\" (a text) is missing"; return false; }
				GrainSetSpec Spec;
				Spec.Id = IdJ->Text;
				for (const GrainSetSpec& Seen : Out.GrainSets) if (Seen.Id == Spec.Id) { Error = "grain set \"" + Spec.Id + "\" is listed twice"; return false; }
				if (!Banks || !Banks->IsArray() || !Banks->Numbers.empty() || Banks->Items.empty() || Banks->Items.size() > static_cast<size_t>(GrainEngine::MaxBanks))
					{ Error = Where + " (" + Spec.Id + "): \"banks\" must be a list of 1.." + std::to_string(GrainEngine::MaxBanks) + " bank objects"; return false; }
				for (const Json& B : Banks->Items)
				{
					const std::string At = Where + " (" + Spec.Id + ")";
					if (!B.IsObject()) { Error = At + ": a bank must be an object"; return false; }
					for (const std::string& K : B.Keys) if ((K.empty() || K[0] != '_') && K != "file" && K != "firing_hz" && K != "load") { Error = At + ": unknown bank key \"" + K + "\""; return false; }
					const Json* File = B.Find("file");
					const Json* Hz = B.Find("firing_hz");
					const Json* Load = B.Find("load");
					// the file is data that becomes a path: a plain lower-case relative name under Data/Audio, nothing that climbs out or points elsewhere
					const bool bPlain = File && File->IsString() && File->Text.size() > 4 && File->Text.size() < 200 && File->Text.compare(File->Text.size() - 4, 4, ".wav") == 0
						&& File->Text.find("..") == std::string::npos && File->Text[0] != '/'
						&& std::all_of(File->Text.begin(), File->Text.end(), [](char C) { return (C >= 'a' && C <= 'z') || (C >= '0' && C <= '9') || C == '_' || C == '-' || C == '.' || C == '/'; });
					if (!bPlain) { Error = At + ": \"file\" must be a plain lower-case .wav path under Data/Audio"; return false; }
					if (!Hz || !Hz->IsNumber() || !(Hz->Number >= 5.0 && Hz->Number <= 1000.0)) { Error = At + ": \"firing_hz\" must be a number 5..1000"; return false; }
					if (!Load || !Load->IsNumber() || !(Load->Number >= 0.0 && Load->Number <= 1.0)) { Error = At + ": \"load\" must be a number 0..1"; return false; }
					Spec.Banks.push_back(GrainBankSpec{ File->Text, Hz->Number, Load->Number });
				}
				Out.GrainSets.push_back(std::move(Spec));
			}
		}
		const Json* Profiles = Root.Find("profiles");
		if (!Profiles || !Profiles->IsArray() || !Profiles->Numbers.empty() || Profiles->Items.empty()) { Error = "\"profiles\" must be a list of profile objects"; return false; }
		for (size_t I = 0; I < Profiles->Items.size(); ++I)
		{
			std::string Id;
			EngineProfile P;
			if (!ReadProfile(Profiles->Items[I], "profile " + std::to_string(I + 1), Id, P, Error)) return false;
			if (Out.Find(Id)) { Error = "profile \"" + Id + "\" is listed twice"; return false; }
			std::string Grains;
			if (const Json* G = Profiles->Items[I].Find("grains"))
			{
				const bool bKnown = G->IsString() && std::any_of(Out.GrainSets.begin(), Out.GrainSets.end(), [&](const GrainSetSpec& S) { return S.Id == G->Text; });
				if (!bKnown) { Error = "profile \"" + Id + "\": \"grains\" must name a grain set"; return false; }
				Grains = G->Text;
			}
			Out.ProfileIds.push_back(Id);
			Out.Profiles.push_back(P);
			Out.ProfileGrains.push_back(Grains);
		}
		const Json* Default = Root.Find("default");
		if (!Default || !Default->IsString() || !Out.Find(Default->Text)) { Error = "\"default\" must name a profile"; return false; }
		Out.Default = Default->Text;
		if (const Json* V = Root.Find("vehicles"))
		{
			if (!V->IsObject()) { Error = "\"vehicles\" must be an object of vehicle id: profile id"; return false; }
			for (size_t I = 0; I < V->Keys.size(); ++I)
			{
				const Json& P = V->Items[I];
				if (!P.IsString() || !Out.Find(P.Text)) { Error = "vehicle \"" + V->Keys[I] + "\" must name a profile"; return false; }
				if (std::find(Out.VehicleIds.begin(), Out.VehicleIds.end(), V->Keys[I]) != Out.VehicleIds.end()) { Error = "vehicle \"" + V->Keys[I] + "\" is listed twice"; return false; }
				Out.VehicleIds.push_back(V->Keys[I]);
				Out.VehicleProfiles.push_back(P.Text);
			}
		}
		return true;
	}

	EngineProfile Sanitise(const EngineProfile& In)
	{
		EngineProfile P = In;
		P.Cylinders = std::clamp(P.Cylinders, 1, MaxCylinders);
		// the firing order: each cylinder once, else 1, 2, 3 ...; the banks 0 / 1
		bool Seen[MaxCylinders] = {}, bPerm = true;
		for (int K = 0; K < P.Cylinders && bPerm; ++K)
		{
			const int C = P.FiringOrder[K];
			bPerm = C >= 1 && C <= P.Cylinders && !Seen[C - 1];
			if (bPerm) Seen[C - 1] = true;
		}
		for (int K = 0; K < MaxCylinders; ++K)
		{
			P.FiringOrder[K] = bPerm && K < P.Cylinders ? P.FiringOrder[K] : (K < P.Cylinders ? K + 1 : 0);
			P.Bank[K] = P.Bank[K] == 1 ? 1 : 0;
		}
		for (double& G : P.BankGain) G = PrCl(PrFin(G, 1.0), 0.0, 1.5);
		P.BankDelayMs = PrCl(PrFin(P.BankDelayMs, 0.0), 0.0, 5.0);
		P.CylinderSpread = PrCl(PrFin(P.CylinderSpread, 0.15), 0.0, 0.5);
		P.IdleRpm = PrFin(P.IdleRpm, 650.0) >= 200.0 ? std::min(P.IdleRpm, 3000.0) : 650.0;
		P.GovernorRpm = PrFin(P.GovernorRpm, 0.0) >= P.IdleRpm * 1.5 ? std::min(P.GovernorRpm, 12000.0) : P.IdleRpm * 3.6;
		P.CatchRpm = PrFin(P.CatchRpm, 0.0) > 0.0 ? PrCl(P.CatchRpm, 0.2 * P.IdleRpm, P.IdleRpm) : 0.55 * P.IdleRpm;
		for (int I = 0; I < 3; ++I) { P.ExhaustFormantHz[I] = PrCl(PrFin(P.ExhaustFormantHz[I], 150.0), 30.0, 3000.0); P.ExhaustFormantGain[I] = PrCl(PrFin(P.ExhaustFormantGain[I], 0.5), 0.0, 2.0); }
		P.ClatterHz = PrCl(PrFin(P.ClatterHz, 2300.0), 300.0, 8000.0);
		P.Clatter = PrCl(PrFin(P.Clatter, 0.5), 0.0, 1.0);
		P.CabBoomHz = PrCl(PrFin(P.CabBoomHz, 70.0), 20.0, 300.0);
		P.TurboWhineHz = PrCl(PrFin(P.TurboWhineHz, 3000.0), 500.0, 12000.0);
		P.TurboSpoolS = PrCl(PrFin(P.TurboSpoolS, 0.9), 0.05, 5.0);
		P.GearTeeth = PrCl(PrFin(P.GearTeeth, 31.0), 8.0, 90.0);
		P.TransferTeeth = PrFin(P.TransferTeeth, 0.0) > 0.0 ? PrCl(P.TransferTeeth, 8.0, 90.0) : 0.0;
		P.Level = PrCl(PrFin(P.Level, 1.0), 0.01, 1.5);
		P.TopSpeedKmh = PrCl(PrFin(P.TopSpeedKmh, 80.0), 10.0, 250.0);
		P.RatioSpread = PrCl(PrFin(P.RatioSpread, 8.0), 1.5, 20.0);
		P.TyreNoise = PrCl(PrFin(P.TyreNoise, 1.0), 0.0, 2.0);
		P.FanBlades = PrFin(P.FanBlades, 0.0) >= 2.0 && PrFin(P.FanRatio, 0.0) > 0.0 ? std::min(std::round(P.FanBlades), 40.0) : 0.0;
		P.FanRatio = P.FanBlades > 0.0 ? PrCl(P.FanRatio, 0.2, 5.0) : 0.0;
		P.TopGear = std::clamp(P.TopGear, 1, 20);
		P.DirectGear = std::clamp(P.DirectGear, 0, P.TopGear);
		P.CabResonanceGain = PrCl(PrFin(P.CabResonanceGain, 0.9), 0.0, 2.0);
		return P;
	}

	int FiringCylinder(const EngineProfile& P, int Slot)
	{
		const int N = std::clamp(P.Cylinders, 1, MaxCylinders);
		const int K = ((Slot % N) + N) % N;
		const int C = P.FiringOrder[K];
		return C >= 1 && C <= N ? C : K + 1;
	}
}

namespace HtsAud
{
	bool ReadCatalogueSpec(std::string_view CatalogueText, std::string_view VehicleId, VehicleSpecNumbers& Out, std::string& Error)
	{
		Out = VehicleSpecNumbers();
		HtsWorld::Json Root;
		if (!HtsWorld::ParseJson(CatalogueText, Root, Error)) return false;
		const HtsWorld::Json* List = Root.Find("vehicles");
		if (!List || !List->IsArray()) { Error = "the catalogue has no \"vehicles\" list"; return false; }
		for (const HtsWorld::Json& V : List->Items)
		{
			if (!V.IsObject() || V.StringOr("id") != VehicleId) continue;
			const HtsWorld::Json* Spec = V.Find("spec");
			if (!Spec || !Spec->IsObject()) { Error = std::string(VehicleId) + " has no spec"; return false; }
			Out.IdleRpm = Spec->NumberOr("IdleRpm", 0.0);
			Out.RedlineRpm = Spec->NumberOr("RedlineRpm", 0.0);
			Out.TurboLagS = Spec->NumberOr("TurboLag", 0.0);
			Out.bTurbo = Spec->BoolOr("bTurbo", true);
			if (const HtsWorld::Json* G = Spec->Find("GearRatios"); G && G->IsArray())
				for (size_t I = 0; I < G->Size() && I < 64; ++I) Out.GearRatios.push_back(G->NumberAt(I, 0.0));
			Out.FinalDrive = Spec->NumberOr("FinalDrive", 0.0);
			Out.TransferHigh = Spec->NumberOr("TransferHigh", 0.0);
			Out.TransferLow = Spec->NumberOr("TransferLow", 0.0);
			Out.PeakTorqueNm = Spec->NumberOr("PeakTorqueNm", 0.0);
			Out.PeakTorqueRpm = Spec->NumberOr("PeakTorqueRpm", 0.0);
			Out.DrivetrainEfficiency = Spec->NumberOr("DrivetrainEfficiency", 0.0);
			if (const HtsWorld::Json* Axles = Spec->Find("Axles"); Axles && Axles->IsArray())
				for (const HtsWorld::Json& A : Axles->Items) if (A.IsObject() && A.BoolOr("bDriven", false)) Out.TyreRadiusM = std::max(Out.TyreRadiusM, A.NumberOr("TyreRadius", 0.0));
			return true;
		}
		Error = std::string(VehicleId) + " is not in the catalogue";
		return false;
	}

	double TractiveLoad(const VehicleSpecNumbers& S, double DriveN, int Gear, bool bLowRange, double Rpm)
	{
		if (!std::isfinite(DriveN) || !std::isfinite(Rpm) || Gear < 1 || Gear > static_cast<int>(S.GearRatios.size())) return -1.0;
		const double Transfer = bLowRange ? S.TransferLow : (S.TransferHigh > 0.0 ? S.TransferHigh : 1.0);
		const double Ratio = S.GearRatios[static_cast<size_t>(Gear - 1)] * S.FinalDrive * Transfer;
		if (!(Ratio > 0.0) || !(S.TyreRadiusM > 0.0) || !(S.PeakTorqueNm > 0.0) || !(S.DrivetrainEfficiency > 0.0) || !(S.IdleRpm > 0.0) || !(S.RedlineRpm > S.IdleRpm)) return -1.0;
		if (DriveN <= 0.0) return 0.0;
		const double Torque = DriveN * S.TyreRadiusM / (Ratio * S.DrivetrainEfficiency);
		const double PeakRpm = std::clamp(S.PeakTorqueRpm > 0.0 ? S.PeakTorqueRpm : 0.5 * (S.IdleRpm + S.RedlineRpm), S.IdleRpm + 1.0, S.RedlineRpm - 1.0);
		const double Share = Rpm <= S.IdleRpm ? 0.75 : Rpm <= PeakRpm ? 0.75 + 0.25 * (Rpm - S.IdleRpm) / (PeakRpm - S.IdleRpm)
			: 1.0 - 0.2 * std::min(1.0, (Rpm - PeakRpm) / (S.RedlineRpm - PeakRpm));
		return std::clamp(Torque / (S.PeakTorqueNm * Share), 0.0, 1.0);
	}

	EngineProfile ApplySpec(const EngineProfile& In, const VehicleSpecNumbers& S)
	{
		EngineProfile P = In;
		if (std::isfinite(S.IdleRpm) && S.IdleRpm > 200.0) P.IdleRpm = S.IdleRpm;
		if (std::isfinite(S.RedlineRpm) && S.RedlineRpm > 1.5 * P.IdleRpm) P.GovernorRpm = S.RedlineRpm;
		int Usable = 0, Direct = 0;
		for (double R : S.GearRatios) if (std::isfinite(R) && R > 0.0) { ++Usable; if (std::fabs(R - 1.0) <= 0.02) Direct = Usable; }
		if (Usable > 0 && Usable == static_cast<int>(S.GearRatios.size())) { P.TopGear = Usable; P.DirectGear = Direct; }
		P.bTurbo = P.bTurbo && S.bTurbo;
		if (std::isfinite(S.TurboLagS) && S.TurboLagS > 0.0) P.TurboSpoolS = S.TurboLagS;
		return P;
	}
}
