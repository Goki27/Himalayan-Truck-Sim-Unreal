#include "Jobs/Core/HtsJobsCareer.h"

#include <algorithm>
#include <cmath>

#include "UI/Core/HtsUiStrings.h"
#include "World/Core/HtsWorldJson.h"

namespace HtsJobs
{
	namespace
	{
		using JobsCJson = HtsWorld::Json;

		const char* const JobsTxNames[static_cast<int>(TxKind::Count)] = { "job_pay", "fuel", "repair", "fine", "fee", "purchase", "sale", "tow", "wage", "start", "other", "toll" };
		const char* const JobsStatusNames[5] = { "none", "accepted", "driving", "delivered", "failed" };

		double JobsRound2(double V) { return std::round(V * 100.0) / 100.0; }

		/** A member that must be a number when it is there: false (and Error) for any other type. */
		bool JobsReadNum(const JobsCJson& J, const char* Key, double& Out, std::string& Error)
		{
			const JobsCJson* V = J.Find(Key);
			if (!V) return true;
			if (!V->IsNumber() || !std::isfinite(V->Number)) { Error = std::string("\"") + Key + "\" is not a number"; return false; }
			Out = V->Number;
			return true;
		}

		bool JobsReadInt(const JobsCJson& J, const char* Key, int& Out, std::string& Error)
		{
			double V = Out;
			if (!JobsReadNum(J, Key, V, Error)) return false;
			if (std::fabs(V) > 2e9) { Error = std::string("\"") + Key + "\" is out of range"; return false; }
			Out = static_cast<int>(V);
			return true;
		}

		bool JobsReadStr(const JobsCJson& J, const char* Key, std::string& Out, std::string& Error)
		{
			const JobsCJson* V = J.Find(Key);
			if (!V) return true;
			if (!V->IsString()) { Error = std::string("\"") + Key + "\" is not text"; return false; }
			Out = V->Text;
			return true;
		}

		void JobsWriteJob(HtsWorld::JsonWriter& W, const Job& J)
		{
			W.BeginObject().Key("id").Str(J.Id).Key("cargo").Str(J.CargoId).Key("from").Str(J.From).Key("to").Str(J.To).Key("km").Num(J.Km).Key("up").Num(J.ClimbUpM).Key("down").Num(J.ClimbDownM).Key("grade").Num(J.MaxGradePct)
				.Key("t").Num(J.WeightT).Key("kind").Int(static_cast<int>(J.Kind)).Key("price").Num(J.Price).Key("pay").Num(J.Pay).Key("deadline").Num(J.DeadlineMin).Key("load").Num(J.LoadMin)
				.Key("haul").Num(J.HaulCost).Key("fuel_l").Num(J.FuelEstimateL).Key("licence").Int(J.Licence).Key("urgent").Bool(J.bUrgent).Key("fragile").Bool(J.bFragile).Key("hazard").Bool(J.bHazard)
				.Key("truck").Str(J.TruckId).Key("expires").Int(J.ExpiresDay).EndObject();
		}

		bool JobsReadJob(const JobsCJson& J, Job& Out, std::string& Error)
		{
			if (!J.IsObject()) { Error = "the job is not an object"; return false; }
			int Kind = 0;
			if (!JobsReadStr(J, "id", Out.Id, Error) || !JobsReadStr(J, "cargo", Out.CargoId, Error) || !JobsReadStr(J, "from", Out.From, Error) || !JobsReadStr(J, "to", Out.To, Error) || !JobsReadStr(J, "truck", Out.TruckId, Error)
				|| !JobsReadNum(J, "km", Out.Km, Error) || !JobsReadNum(J, "up", Out.ClimbUpM, Error) || !JobsReadNum(J, "down", Out.ClimbDownM, Error) || !JobsReadNum(J, "grade", Out.MaxGradePct, Error)
				|| !JobsReadNum(J, "t", Out.WeightT, Error) || !JobsReadNum(J, "price", Out.Price, Error) || !JobsReadNum(J, "pay", Out.Pay, Error) || !JobsReadNum(J, "deadline", Out.DeadlineMin, Error)
				|| !JobsReadNum(J, "load", Out.LoadMin, Error) || !JobsReadNum(J, "haul", Out.HaulCost, Error) || !JobsReadNum(J, "fuel_l", Out.FuelEstimateL, Error)
				|| !JobsReadInt(J, "kind", Kind, Error) || !JobsReadInt(J, "licence", Out.Licence, Error) || !JobsReadInt(J, "expires", Out.ExpiresDay, Error)) return false;
			Out.Kind = Kind == 0 ? JobKind::Company : JobKind::Own;
			Out.bUrgent = J.BoolOr("urgent", false);
			Out.bFragile = J.BoolOr("fragile", false);
			Out.bHazard = J.BoolOr("hazard", false);
			return true;
		}
	}

	const char* TxKindName(TxKind K)
	{
		const int I = static_cast<int>(K);
		return (I >= 0 && I < static_cast<int>(TxKind::Count)) ? JobsTxNames[I] : "other";
	}

	bool ParseTxKind(const std::string& Name, TxKind& Out)
	{
		for (int I = 0; I < static_cast<int>(TxKind::Count); ++I) if (Name == JobsTxNames[I]) { Out = static_cast<TxKind>(I); return true; }
		return false;
	}

	// ------------------------------------------------------------------------------------------------ ledger

	Ledger::Ledger(double StartBalance, double MaxDebtLimit)
		: Money(std::isfinite(StartBalance) ? JobsRound2(StartBalance) : 0.0), Debt(std::isfinite(MaxDebtLimit) && MaxDebtLimit >= 0.0 ? MaxDebtLimit : 0.0)
	{
	}

	void Ledger::Add(double Amount, TxKind Kind, const std::string& Memo, int Day)
	{
		Tx T;
		T.Id = NextId++;
		T.Amount = JobsRound2(Amount);
		T.Kind = Kind;
		T.Memo = HtsUi::TruncateUtf8(Memo, 100);
		T.Day = Day;
		Money = JobsRound2(Money + T.Amount);
		Items.push_back(std::move(T));
		if (Items.size() > 400) Items.erase(Items.begin(), Items.begin() + static_cast<std::ptrdiff_t>(Items.size() - 400));
	}

	bool Ledger::Earn(double Amount, TxKind Kind, const std::string& Memo, int Day)
	{
		if (!std::isfinite(Amount) || Amount <= 0.0) return false;
		Add(Amount, Kind, Memo, Day);
		return true;
	}

	bool Ledger::CanAfford(double Amount) const
	{
		return std::isfinite(Amount) && Amount >= 0.0 && Money - Amount >= -Debt - 1e-9;
	}

	bool Ledger::Spend(double Amount, TxKind Kind, const std::string& Memo, int Day)
	{
		if (!std::isfinite(Amount) || Amount <= 0.0 || !CanAfford(Amount)) return false;
		Add(-Amount, Kind, Memo, Day);
		return true;
	}

	void Ledger::Charge(double Amount, TxKind Kind, const std::string& Memo, int Day)
	{
		if (!std::isfinite(Amount) || Amount <= 0.0) return;
		Add(-Amount, Kind, Memo, Day);
	}

	double Ledger::Total(int FromDay, int ToDay, TxKind Kind) const
	{
		double Sum = 0.0;
		for (const Tx& T : Items) if (T.Day >= FromDay && T.Day <= ToDay && (Kind == TxKind::Count || T.Kind == Kind)) Sum += T.Amount;
		return JobsRound2(Sum);
	}

	std::string Ledger::ToJson() const
	{
		HtsWorld::JsonWriter W;
		W.BeginObject().Key("balance").Num(Money).Key("max_debt").Num(Debt).Key("next_id").Int(NextId).Key("tx").BeginArray();
		for (const Tx& T : Items) W.BeginArray().Int(T.Id).Num(T.Amount).Str(TxKindName(T.Kind)).Str(T.Memo).Int(T.Day).EndArray();
		W.EndArray().EndObject();
		return W.Output();
	}

	bool Ledger::FromJson(const std::string& Text, Ledger& Out, std::string& Error)
	{
		JobsCJson Root;
		if (!HtsWorld::ParseJson(Text, Root, Error)) return false;
		if (!Root.IsObject()) { Error = "the ledger is not an object"; return false; }
		Ledger L;
		if (!JobsReadNum(Root, "balance", L.Money, Error) || !JobsReadNum(Root, "max_debt", L.Debt, Error)) return false;
		double Next = 1.0;
		if (!JobsReadNum(Root, "next_id", Next, Error)) return false;
		L.NextId = static_cast<int64_t>(std::max(1.0, Next));
		if (const JobsCJson* Rows = Root.Find("tx"))
		{
			if (!Rows->IsArray()) { Error = "\"tx\" is not a list"; return false; }
			for (const JobsCJson& Row : Rows->Items)
			{
				if (!Row.IsArray() || Row.Items.size() + Row.Numbers.size() < 5) { Error = "a transaction is not a row of five values"; return false; }
				Tx T;
				T.Id = static_cast<int64_t>(Row.NumberAt(0));
				T.Amount = Row.NumberAt(1);
				const JobsCJson& KindItem = Row.At(2);
				const JobsCJson& MemoItem = Row.At(3);
				if (!KindItem.IsString() || !MemoItem.IsString() || !std::isfinite(T.Amount)) { Error = "a transaction has a wrong kind of value"; return false; }
				if (!ParseTxKind(KindItem.Text, T.Kind)) T.Kind = TxKind::Other;
				T.Memo = MemoItem.Text;
				T.Day = static_cast<int>(Row.NumberAt(4));
				L.Items.push_back(std::move(T));
			}
		}
		Out = std::move(L);
		return true;
	}

	// ------------------------------------------------------------------------------------------------ career

	int LicenceFor(const Economy& Eco, double Reputation)
	{
		if (!std::isfinite(Reputation)) return 1;
		if (Reputation >= Eco.Licence3Rep) return 3;
		if (Reputation >= Eco.Licence2Rep) return 2;
		return 1;
	}

	std::map<std::string, double> CareerState::Stats(const JobData& Data) const
	{
		return { { "money", Money.Balance() }, { "reputation", Reputation }, { "licence", static_cast<double>(LicenceFor(Data.Eco(), Reputation)) }, { "deliveries", static_cast<double>(Deliveries) }, { "km_driven", KmDriven } };
	}

	bool CareerState::OwnsTruck(const std::string& Id) const
	{
		return std::find(Trucks.begin(), Trucks.end(), Id) != Trucks.end();
	}

	BuyResult CareerState::Buy(const JobData& Data, const std::string& TruckId)
	{
		const TruckDef* T = Data.FindTruck(TruckId);
		if (!T) return BuyResult::Unknown;
		if (OwnsTruck(TruckId)) return BuyResult::AlreadyOwned;
		if (LicenceFor(Data.Eco(), Reputation) < T->Licence) return BuyResult::LicenceTooLow;
		if (Money.Balance() < T->Price || !Money.Spend(T->Price, TxKind::Purchase, T->Name.En, Day)) return BuyResult::NotEnoughMoney;
		Trucks.push_back(TruckId);
		return BuyResult::Ok;
	}

	bool CareerState::Accept(const Job& J, const std::string& TruckId)
	{
		if (Active.Status != JobStatus::None) return false;
		if (!Place.empty() && !J.From.empty() && Place != J.From) return false;
		Active = ActiveJob();
		Active.Spec = J;
		Active.Status = JobStatus::Accepted;
		Active.AcceptedDay = Day;
		Active.TruckId = TruckId;
		return true;
	}

	Settlement CareerState::Abandon(const JobData& Data)
	{
		Settlement S;
		if (Active.Status == JobStatus::None) return S;
		const Preset* P = Data.FindPreset(PresetId);
		const Preset Fallback;
		DeliveryResult R;
		R.bFailed = true;
		const Cargo* C = Data.FindCargo(Active.Spec.CargoId);
		const Cargo NoCargo;
		S = Settle(Data.Eco(), P ? *P : Fallback, C ? *C : NoCargo, Active.Spec.Kind, Active.Spec.Pay, Active.Spec.DeadlineMin, R);
		Money.Charge(S.Fee, TxKind::Fee, "abandoned " + Active.Spec.Id, Day);
		Reputation = std::max(0.0, Reputation + Data.Eco().RepFailed);
		Active = ActiveJob();
		++Day;
		return S;
	}

	Settlement CareerState::Deliver(const JobData& Data, double FuelPricePaid)
	{
		Settlement S;
		if (Active.Status != JobStatus::Accepted && Active.Status != JobStatus::Driving) return S;
		const Economy& E = Data.Eco();
		const Preset* P = Data.FindPreset(PresetId);
		const Preset Fallback;
		const Cargo* C = Data.FindCargo(Active.Spec.CargoId);
		const Cargo NoCargo;
		DeliveryResult R;
		R.ArrivalMin = Active.ElapsedMin;
		R.Damage = Active.Damage;
		R.FuelUsedL = Active.FuelUsedL;
		R.FuelPricePaid = FuelPricePaid;
		R.Fines = Active.Fines;
		S = Settle(E, P ? *P : Fallback, C ? *C : NoCargo, Active.Spec.Kind, Active.Spec.Pay, Active.Spec.DeadlineMin, R);
		if (S.Income > 0.0) Money.Earn(S.Income, TxKind::JobPay, Active.Spec.Id, Day);
		for (const double F : Active.Fines) Money.Charge(F, TxKind::Fine, "fine " + Active.Spec.Id, Day);
		const double Gain = E.RepPer10Km * Active.Spec.Km / 10.0 + (S.bEarly ? E.RepEarly : (S.LateMinutes > 0.0 ? E.RepLate : E.RepOnTime));
		Reputation = std::max(0.0, Reputation + Gain);
		++Deliveries;
		KmDriven += Active.Spec.Km;
		if (!Active.Spec.To.empty()) Place = Active.Spec.To;
		Active = ActiveJob();
		++Day;
		return S;
	}

	std::string CareerState::ToJson() const
	{
		HtsWorld::JsonWriter W;
		W.BeginObject().Key("version").Int(Version).Key("day").Int(Day).Key("seed").Str(std::to_string(Seed)).Key("driver").Str(DriverName).Key("company").Str(Company).Key("preset").Str(PresetId).Key("place").Str(Place)
			.Key("deliveries").Int(Deliveries).Key("km").Num(KmDriven).Key("reputation").Num(Reputation).Key("tank").Num(TankLitres).Key("trucks").BeginArray();
		for (const std::string& T : Trucks) W.Str(T);
		W.EndArray().Key("money").Str(Money.ToJson());   // the ledger travels as its own text: one reader, one format
		W.Key("job").BeginObject().Key("status").Str(JobsStatusNames[static_cast<int>(Active.Status)]).Key("accepted_day").Int(Active.AcceptedDay).Key("elapsed").Num(Active.ElapsedMin).Key("damage").Num(Active.Damage)
			.Key("fuel_used").Num(Active.FuelUsedL).Key("fuel_spent").Num(Active.FuelSpentRs).Key("truck").Str(Active.TruckId).Key("fines").BeginArray();
		for (const double F : Active.Fines) W.Num(F);
		W.EndArray().Key("spec");
		JobsWriteJob(W, Active.Spec);
		W.EndObject().EndObject();
		return W.Output();
	}

	bool CareerState::FromJson(const std::string& Text, CareerState& Out, std::string& Error)
	{
		JobsCJson Root;
		if (!HtsWorld::ParseJson(Text, Root, Error)) return false;
		if (!Root.IsObject()) { Error = "the career is not an object"; return false; }
		CareerState C;
		if (!JobsReadInt(Root, "day", C.Day, Error) || !JobsReadInt(Root, "deliveries", C.Deliveries, Error) || !JobsReadNum(Root, "km", C.KmDriven, Error) || !JobsReadNum(Root, "reputation", C.Reputation, Error) || !JobsReadNum(Root, "tank", C.TankLitres, Error)
			|| !JobsReadStr(Root, "driver", C.DriverName, Error) || !JobsReadStr(Root, "company", C.Company, Error) || !JobsReadStr(Root, "preset", C.PresetId, Error) || !JobsReadStr(Root, "place", C.Place, Error)) return false;
		int Version = CurrentVersion;
		if (!JobsReadInt(Root, "version", Version, Error)) return false;
		C.Version = CurrentVersion;
		std::string SeedText = "1";
		if (!JobsReadStr(Root, "seed", SeedText, Error)) return false;
		C.Seed = std::strtoull(SeedText.c_str(), nullptr, 10);
		if (const JobsCJson* T = Root.Find("trucks"))
		{
			if (!T->IsArray()) { Error = "\"trucks\" is not a list"; return false; }
			for (const JobsCJson& Item : T->Items) { if (!Item.IsString()) { Error = "a truck is not a name"; return false; } C.Trucks.push_back(Item.Text); }
		}
		if (const JobsCJson* M = Root.Find("money"))
		{
			if (!M->IsString()) { Error = "\"money\" is not the ledger text"; return false; }
			if (!Ledger::FromJson(M->Text, C.Money, Error)) { Error = "the ledger: " + Error; return false; }
		}
		if (const JobsCJson* J = Root.Find("job"))
		{
			if (!J->IsObject()) { Error = "\"job\" is not an object"; return false; }
			std::string Status = "none";
			if (!JobsReadStr(*J, "status", Status, Error) || !JobsReadInt(*J, "accepted_day", C.Active.AcceptedDay, Error) || !JobsReadNum(*J, "elapsed", C.Active.ElapsedMin, Error) || !JobsReadNum(*J, "damage", C.Active.Damage, Error)
				|| !JobsReadNum(*J, "fuel_used", C.Active.FuelUsedL, Error) || !JobsReadNum(*J, "fuel_spent", C.Active.FuelSpentRs, Error) || !JobsReadStr(*J, "truck", C.Active.TruckId, Error)) return false;
			for (int I = 0; I < 5; ++I) if (Status == JobsStatusNames[I]) C.Active.Status = static_cast<JobStatus>(I);
			if (const JobsCJson* F = J->Find("fines"))
			{
				if (!F->IsArray()) { Error = "\"fines\" is not a list"; return false; }
				for (size_t I = 0; I < F->Size(); ++I) C.Active.Fines.push_back(F->NumberAt(I));
			}
			if (const JobsCJson* Spec = J->Find("spec")) if (!JobsReadJob(*Spec, C.Active.Spec, Error)) return false;
		}
		Out = std::move(C);
		return true;
	}
}
