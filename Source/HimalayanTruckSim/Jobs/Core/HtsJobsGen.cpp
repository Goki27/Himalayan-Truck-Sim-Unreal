#include "Jobs/Core/HtsJobsGen.h"

#include <algorithm>
#include <cmath>

namespace HtsJobs
{
	namespace
	{
		/** SplitMix64: a small deterministic generator; the same seed gives the same board on every machine. */
		struct JobsRng
		{
			uint64_t State;
			explicit JobsRng(uint64_t Seed) : State(Seed) {}
			uint64_t Next()
			{
				uint64_t Z = (State += 0x9E3779B97F4A7C15ull);
				Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
				Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
				return Z ^ (Z >> 31);
			}
			double Unit() { return static_cast<double>(Next() >> 11) / 9007199254740992.0; }   // 0 .. 1 (not 1)
		};

		uint64_t JobsHash(uint64_t Seed, const std::string& Origin, int Day)
		{
			uint64_t H = 1469598103934665603ull ^ Seed;
			for (const char C : Origin) { H ^= static_cast<unsigned char>(C); H *= 1099511628211ull; }
			H ^= static_cast<uint64_t>(static_cast<uint32_t>(Day)) * 0x9E3779B97F4A7C15ull;
			return H;
		}

		bool JobsBodyFits(const Cargo& C, const TruckDef& T)
		{
			return std::find(C.Body.begin(), C.Body.end(), T.Body) != C.Body.end();
		}

		/** The truck that prices a cargo: one of the player's that fits (first in the list), else the smallest truck of the game that can carry the smallest load of it. */
		const TruckDef* JobsPickTruck(const JobData& D, const Cargo& C, const std::vector<std::string>& Own, bool& bOwn)
		{
			bOwn = true;
			for (const std::string& Id : Own)
			{
				const TruckDef* T = D.FindTruck(Id);
				if (T && JobsBodyFits(C, *T) && T->MaxT >= C.MinT) return T;
			}
			bOwn = false;
			const TruckDef* Best = nullptr;
			for (const TruckDef& T : D.Trucks())
				if (JobsBodyFits(C, T) && T.MaxT >= C.MinT && (!Best || T.MaxT < Best->MaxT)) Best = &T;
			return Best;
		}

		std::string JobsLower(const std::string& S)
		{
			std::string Out = S;
			for (char& C : Out) if (C >= 'A' && C <= 'Z') C = static_cast<char>(C - 'A' + 'a');
			return Out;
		}

		bool JobsIsSeparator(char C)
		{
			return C == ' ' || C == '\t' || C == '\n' || C == ',' || C == '-' || C == '/' || C == '(' || C == ')';
		}
	}

	std::vector<Job> GenerateJobs(const JobData& Data, const JobRequest& Req)
	{
		std::vector<Job> Out;
		const int Count = std::min(Req.Count, 24);
		const Place* Origin = Data.FindPlace(Req.Origin);
		if (Count <= 0 || !Origin || Data.Eco().Presets.empty() || Data.Trucks().empty()) return Out;
		const Preset* Pre = Data.FindPreset(Req.PresetId);
		if (!Pre) Pre = Data.FindPreset("normal");
		if (!Pre) Pre = &Data.Eco().Presets.front();
		const Economy& E = Data.Eco();

		struct Candidate
		{
			const Cargo* C;
			const Place* To;
			Route R;
			double Weight;
		};
		std::vector<Candidate> Pool;
		for (const auto& [CargoId, ProduceWeight] : Origin->Produces)
		{
			const Cargo* C = Data.FindCargo(CargoId);
			if (!C) continue;
			bool bOwn = false;
			if (!JobsPickTruck(Data, *C, Req.TruckIds, bOwn)) continue;   // no truck of the game can carry it
			for (const Place& To : Data.Places())
			{
				if (To.Id == Origin->Id) continue;
				const auto Want = To.Wants.find(CargoId);
				if (Want == To.Wants.end()) continue;
				Route R;
				if (!Data.FindRoute(Origin->Id, To.Id, R)) continue;
				Pool.push_back({ C, &To, R, static_cast<double>(ProduceWeight) * Want->second * To.Size });
			}
		}
		JobsRng Rng(JobsHash(Req.Seed, Req.Origin, Req.Day));
		int Serial = 0;
		while (!Pool.empty() && static_cast<int>(Out.size()) < Count)
		{
			double Total = 0.0;
			for (const Candidate& P : Pool) Total += P.Weight;
			double Pick = Rng.Unit() * Total;
			size_t Chosen = 0;
			for (size_t I = 0; I < Pool.size(); ++I) { Pick -= Pool[I].Weight; if (Pick <= 0.0) { Chosen = I; break; } Chosen = I; }
			const Candidate Cand = Pool[Chosen];
			Pool.erase(Pool.begin() + static_cast<std::ptrdiff_t>(Chosen));   // no two jobs to the same place with the same cargo

			bool bOwn = false;
			const TruckDef* Truck = JobsPickTruck(Data, *Cand.C, Req.TruckIds, bOwn);
			if (!Truck) continue;
			Job J;
			J.Id = "j" + std::to_string(Req.Day) + "-" + Req.Origin + "-" + std::to_string(Serial++);
			J.CargoId = Cand.C->Id;
			J.From = Origin->Id;
			J.To = Cand.To->Id;
			J.Km = Cand.R.Km; J.ClimbUpM = Cand.R.ClimbUpM; J.ClimbDownM = Cand.R.ClimbDownM; J.MaxGradePct = Cand.R.MaxGradePct;
			const double Cap = std::min(Cand.C->MaxT, Truck->MaxT);
			double W = Cand.C->MinT + Rng.Unit() * std::max(0.0, Cap - Cand.C->MinT);
			W = std::clamp(std::round(W * 2.0) / 2.0, Cand.C->MinT, Cap);
			J.WeightT = W;
			J.Kind = Req.Kind;
			J.bUrgent = Rng.Unit() < 0.15;
			J.bFragile = Cand.C->Fragile >= 0.4;
			J.bHazard = Cand.C->bHazard;
			J.Licence = Cand.C->Licence;
			J.LoadMin = Cand.C->LoadMin;
			J.TruckId = bOwn ? Truck->Id : std::string();
			J.Price = FreightPrice(*Truck, E, *Cand.C, J.WeightT, J.Km, J.ClimbUpM, J.bUrgent);
			J.Pay = DriverPay(E, *Pre, J.Kind, J.Price);
			J.DeadlineMin = DeadlineGameMinutes(E, *Pre, J.LoadMin, J.Km, J.ClimbUpM, J.bUrgent);
			J.HaulCost = HaulCost(*Truck, E, J.WeightT, J.Km, J.ClimbUpM);
			J.FuelEstimateL = FuelLitres(*Truck, E, J.WeightT, J.Km, J.ClimbUpM);
			J.ExpiresDay = Req.Day + 1;
			Out.push_back(std::move(J));
		}
		std::stable_sort(Out.begin(), Out.end(), [](const Job& A, const Job& B) { return A.Pay != B.Pay ? A.Pay > B.Pay : A.Id < B.Id; });
		return Out;
	}

	std::vector<std::string> CheckJob(const JobData& Data, const Job& J, const TruckDef* Truck, int PlayerLicence)
	{
		std::vector<std::string> Why;
		const auto Add = [&Why](const char* Key) { if (std::find(Why.begin(), Why.end(), Key) == Why.end()) Why.push_back(Key); };
		if (PlayerLicence < J.Licence) Add("job.licence_needed");
		if (!Truck) { Add("job.truck_needed"); return Why; }
		if (PlayerLicence < Truck->Licence) Add("job.licence_needed");
		const Cargo* C = Data.FindCargo(J.CargoId);
		if (C && !JobsBodyFits(*C, *Truck)) Add("job.truck_needed");
		if (J.WeightT > Truck->MaxT + 1e-9) Add("job.too_heavy");
		return Why;
	}

	bool TypeAheadMatches(const std::string& Text, const std::string& Typed)
	{
		size_t B = 0, E = Typed.size();
		while (B < E && (Typed[B] == ' ' || Typed[B] == '\t')) ++B;
		while (E > B && (Typed[E - 1] == ' ' || Typed[E - 1] == '\t')) --E;
		const std::string Needle = JobsLower(Typed.substr(B, E - B));
		if (Needle.empty()) return true;
		if (Needle.size() > Text.size()) return false;
		const std::string Hay = JobsLower(Text);
		for (size_t I = 0; I + Needle.size() <= Hay.size(); ++I)
		{
			const bool bWordStart = I == 0 || JobsIsSeparator(Hay[I - 1]);
			if (bWordStart && Hay.compare(I, Needle.size(), Needle) == 0) return true;
		}
		return false;
	}

	std::vector<Job> FilterJobs(const JobData& Data, const std::vector<Job>& Jobs, const JobFilter& F)
	{
		std::vector<Job> Out;
		for (const Job& J : Jobs)
		{
			if (!F.Destination.empty())
			{
				const Place* To = Data.FindPlace(J.To);
				if (!To || (!TypeAheadMatches(To->Name.En, F.Destination) && !TypeAheadMatches(To->Name.Hi, F.Destination))) continue;
			}
			if (!F.CargoClass.empty())
			{
				const Cargo* C = Data.FindCargo(J.CargoId);
				if (!C || C->Class != F.CargoClass) continue;
			}
			if (F.bUrgentOnly && !J.bUrgent) continue;
			if (F.bFragileOnly && !J.bFragile) continue;
			if (F.bHazardOnly && !J.bHazard) continue;
			if (F.MaxKm > 0.0 && J.Km > F.MaxKm) continue;
			Out.push_back(J);
		}
		return Out;
	}

	void SortJobs(std::vector<Job>& Jobs, SortKey Key, bool bAscending)
	{
		const auto Value = [Key](const Job& J)
		{
			switch (Key)
			{
			case SortKey::PayPerKm: return J.Km > 0.0 ? J.Pay / J.Km : 0.0;
			case SortKey::Distance: return J.Km;
			case SortKey::Deadline: return J.DeadlineMin;
			case SortKey::Weight: return J.WeightT;
			default: return J.Pay;
			}
		};
		std::stable_sort(Jobs.begin(), Jobs.end(), [&](const Job& A, const Job& B)
		{
			const double VA = Value(A), VB = Value(B);
			if (VA != VB) return bAscending ? VA < VB : VA > VB;
			return A.Id < B.Id;
		});
	}
}
