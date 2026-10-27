// The money and the working life of a career, plain C++ (Docs/UI_SYSTEM.md, section economy): the ledger of every rupee in and out, the job being driven, the counters the unlock rules read and the file text that carries it all.
// A balance never changes except through a transaction that is written down; a transaction with a number that is not finite is refused; debt stops at the limit of the economy.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "Jobs/Core/HtsJobsGen.h"

namespace HtsJobs
{
	enum class TxKind : int { JobPay, Fuel, Repair, Fine, Fee, Purchase, Sale, Tow, Wage, Start, Other, Toll, Count };
	const char* TxKindName(TxKind K);
	bool ParseTxKind(const std::string& Name, TxKind& Out);

	struct Tx
	{
		int64_t Id = 0;
		double Amount = 0.0;     // positive: money in, negative: money out
		TxKind Kind = TxKind::Other;
		std::string Memo;
		int Day = 0;
	};

	class Ledger
	{
	public:
		explicit Ledger(double StartBalance = 0.0, double MaxDebt = 50000.0);

		double Balance() const { return Money; }
		double MaxDebt() const { return Debt; }
		const std::vector<Tx>& Entries() const { return Items; }

		/** Money in: false (nothing changes) for an amount that is not finite or not positive. */
		bool Earn(double Amount, TxKind Kind, const std::string& Memo, int Day);
		/** Money out: false when the amount is not finite or not positive, or when the balance would fall below minus the debt limit; nothing changes then. */
		bool Spend(double Amount, TxKind Kind, const std::string& Memo, int Day);
		/** Money out that cannot be refused (a fine, a tow, a fee): the balance may go below the debt limit; the caller says "bankrupt" when IsBankrupt(). */
		void Charge(double Amount, TxKind Kind, const std::string& Memo, int Day);
		bool CanAfford(double Amount) const;
		bool IsBankrupt() const { return Money < -Debt; }
		/** The sum of the entries of a day range (inclusive) for one kind, or all kinds when Kind is Count. */
		double Total(int FromDay, int ToDay, TxKind Kind = TxKind::Count) const;

		std::string ToJson() const;
		static bool FromJson(const std::string& Text, Ledger& Out, std::string& Error);

	private:
		void Add(double Amount, TxKind Kind, const std::string& Memo, int Day);

		double Money = 0.0, Debt = 50000.0;
		int64_t NextId = 1;
		std::vector<Tx> Items;   // the newest 400 are kept, the balance always counts all of them
	};

	enum class BuyResult : int { Ok, Unknown, AlreadyOwned, LicenceTooLow, NotEnoughMoney };

	enum class JobStatus : int { None, Accepted, Driving, Delivered, Failed };

	struct ActiveJob
	{
		Job Spec;
		JobStatus Status = JobStatus::None;
		int AcceptedDay = 0;
		double ElapsedMin = 0.0;    // game minutes since the job started
		double Damage = 0.0;        // 0 .. 1
		double FuelUsedL = 0.0;
		double FuelSpentRs = 0.0;   // what the fuel of this job cost at the pumps
		std::vector<double> Fines;
		std::string TruckId;
	};

	struct CareerState
	{
		static constexpr int CurrentVersion = 1;
		int Version = CurrentVersion;
		int Day = 1;
		uint64_t Seed = 1;
		std::string DriverName;
		std::string Company;
		std::string PresetId = "normal";
		std::string Place;                  // where the truck stands (a place id)
		Ledger Money;
		ActiveJob Active;
		int Deliveries = 0;
		double KmDriven = 0.0;              // real kilometres
		double Reputation = 0.0;
		std::vector<std::string> Trucks;    // trucks owned (the company truck is always available)
		double TankLitres = -1.0;           // diesel in the tank of the truck in use; negative = not set yet (the tank is full at the first start)

		/** The stats the unlock rules look at (Data/World/progress_rules.json): money, reputation, licence, deliveries, km_driven. */
		std::map<std::string, double> Stats(const JobData& Data) const;

		bool OwnsTruck(const std::string& Id) const;
		/** Buys a truck: the licence must be high enough and the balance must cover the price (a purchase never goes into debt); nothing changes when it is refused. */
		BuyResult Buy(const JobData& Data, const std::string& TruckId);

		/** Takes a job: false (nothing changes) when one is running already or the job is not for this career's place. */
		bool Accept(const Job& J, const std::string& TruckId);
		/** The job was given up before delivery: the fee is charged, reputation falls. Returns the settlement (all zero income). */
		Settlement Abandon(const JobData& Data);
		/** The load arrived: pays the income, charges the fines, updates the reputation, the counters and the place. Returns the settlement; an empty one when no job is being driven. */
		Settlement Deliver(const JobData& Data, double FuelPricePaid);

		std::string ToJson() const;
		static bool FromJson(const std::string& Text, CareerState& Out, std::string& Error);
	};

	/** The licence level a reputation earns (Data/Jobs/economy.json "licence": reputation thresholds). */
	int LicenceFor(const Economy& Eco, double Reputation);
}
