#include "HtsTest.h"

#include <cmath>

#include "TestSupport.h"
#include "TollTestKit.h"
#include "Jobs/Core/HtsJobsCareer.h"
#include "World/Core/HtsWorldJson.h"

using namespace HtsToll;
using namespace TollTest;

namespace
{
	/** The wallet of the game: the career's ledger. A toll is a Spend of kind Toll with the plaza's name as the reason. */
	struct LedgerWallet : Wallet
	{
		HtsJobs::Ledger& L;
		int Day = 3;
		explicit LedgerWallet(HtsJobs::Ledger& InL) : L(InL) {}
		bool HasAccount() const override { return true; }
		double Balance() const override { return L.Balance(); }
		bool Pay(double Rs, const std::string& Memo) override { return L.Spend(Rs, HtsJobs::TxKind::Toll, Memo, Day); }
	};
}

HTS_TEST(ledger_toll_is_written_with_its_reason_and_survives_a_save)
{
	const Plaza P = MakePlaza();
	Controller C(P, DefaultFees());
	HtsJobs::Ledger L(6570.0);
	LedgerWallet W(L);
	std::vector<Event> Ev;
	Truck T; T.Lane = 3;
	for (double Time = 0; Time < 40.0; Time += 1.0 / 60.0)
	{
		const double Left = P.Lanes[3].ArmS - 0.6 - T.FrontS;
		T.Cmd = Left > 0.3 ? std::min(8.0, std::sqrt(2.0 * T.Brake * Left)) : 0.0;
		std::vector<Truck> One{ T };
		Run(C, One, &W, 1.0 / 60.0, Ev);
		T = One[0];
		if (Count(Ev, Event::Kind::Paid) == 1) break;
	}
	HTS_REQUIRE(Count(Ev, Event::Kind::Paid) == 1);
	HTS_CHECK(L.Balance() == 6570.0 - 330.0);
	for (const Event& E : Ev) if (E.K == Event::Kind::Paid) HTS_CHECK(E.Balance == 6240.0);   // "Toll paid Rs 330, balance Rs 6,240"
	HTS_REQUIRE(!L.Entries().empty());
	const HtsJobs::Tx& Tx = L.Entries().back();
	HTS_CHECK(Tx.Kind == HtsJobs::TxKind::Toll && Tx.Amount == -330.0 && Tx.Memo == "toll Test plaza" && Tx.Day == 3);
	HTS_CHECK(std::string(HtsJobs::TxKindName(HtsJobs::TxKind::Toll)) == "toll");
	HtsJobs::TxKind K;
	HTS_CHECK(HtsJobs::ParseTxKind("toll", K) && K == HtsJobs::TxKind::Toll);
	HTS_CHECK(L.Total(0, 99, HtsJobs::TxKind::Toll) == -330.0);
	// save and load: the ledger keeps the toll
	HtsJobs::Ledger Back(0.0);
	std::string Err;
	HTS_CHECK(HtsJobs::Ledger::FromJson(L.ToJson(), Back, Err));
	HTS_CHECK(Back.Balance() == L.Balance() && Back.Entries().size() == L.Entries().size());
	HTS_CHECK(Back.Entries().back().Kind == HtsJobs::TxKind::Toll && Back.Entries().back().Memo == "toll Test plaza");
}

HTS_TEST(ledger_never_pays_below_the_balance_even_with_the_debt_limit_open)
{
	const Plaza P = MakePlaza();
	Controller C(P, DefaultFees());
	HtsJobs::Ledger L(200.0, 50000.0);                                       // a 50,000 rupee debt limit would let Spend go negative: the plaza must not use it
	LedgerWallet W(L);
	std::vector<Event> Ev;
	Truck T; T.Lane = 3;
	for (double Time = 0; Time < 40.0; Time += 1.0 / 60.0)
	{
		const double Left = P.Lanes[3].ArmS - 0.6 - T.FrontS;
		T.Cmd = Left > 0.3 ? std::min(8.0, std::sqrt(2.0 * T.Brake * Left)) : 0.0;
		std::vector<Truck> One{ T };
		Run(C, One, &W, 1.0 / 60.0, Ev);
		T = One[0];
	}
	HTS_CHECK(L.Balance() == 200.0 && L.Entries().empty());
	HTS_CHECK(Count(Ev, Event::Kind::Denied) == 1 && Count(Ev, Event::Kind::Paid) == 0 && C.ArmDeg(3) == 0.0);
}

HTS_TEST(ledger_whole_real_plaza_set_pays_by_class_in_every_lane)
{
	HtsWorld::Json M, R, F; std::string E;
	HTS_REQUIRE(HtsWorld::ParseJson(HtsUiTest::MustReadProjectFile("Data/Regions/uttarakhand/infra_manifest.json"), M, E));
	HTS_REQUIRE(HtsWorld::ParseJson(HtsUiTest::MustReadProjectFile("Data/Toll/plazas.json"), R, E));
	HTS_REQUIRE(HtsWorld::ParseJson(HtsUiTest::MustReadProjectFile("Data/Toll/fees.json"), F, E));
	FeeTable Fees;
	HTS_REQUIRE(ParseFeeTable(F, Fees, E));
	std::vector<Plaza> Ps; std::vector<std::string> Skipped;
	HTS_REQUIRE(ParsePlazas(M, R, Ps, Skipped, E));
	HTS_REQUIRE(Ps.size() == 8);
	int Lanes = 0;
	for (const Plaza& P : Ps)
		for (const VehicleClass Cls : { VehicleClass::Truck3, VehicleClass::Multi })
			for (size_t Lane = 0; Lane < P.Lanes.size(); ++Lane)
			{
				Controller C(P, Fees);
				HtsJobs::Ledger L(5000.0);
				LedgerWallet W(L);
				std::vector<Event> Ev;
				Truck T; T.Lane = static_cast<int>(Lane); T.Cls = Cls; T.Length = Cls == VehicleClass::Multi ? 16.0 : 9.6;
				const double Arm = P.Lanes[Lane].ArmS;
				bool bPassed = false;
				for (double Time = 0; Time < 60.0 && !bPassed; Time += 1.0 / 60.0)
				{
					const bool bPaid = L.Balance() < 5000.0;
					const double Left = Arm - 0.6 - T.FrontS;
					T.Cmd = bPaid ? 6.0 : (Left > 0.3 ? std::min(8.0, std::sqrt(2.0 * T.Brake * Left)) : 0.0);
					std::vector<Truck> One{ T };
					Run(C, One, &W, 1.0 / 60.0, Ev);
					T = One[0];
					if (T.FrontS - T.Length > Arm + 3.0) bPassed = true;
				}
				HTS_CHECK_MSG(bPassed, P.Id + " lane " + std::to_string(Lane) + " class " + ClassName(Cls));
				const double Fee = SingleFee(Fees, P.CarRs, Cls);
				HTS_CHECK_MSG(L.Balance() == 5000.0 - Fee, P.Id + " fee " + std::to_string(Fee));
				++Lanes;
			}
	HTS_CHECK(Lanes == 2 * (4 + 2 + 4 + 4 + 4 + 4 + 2 + 4));                  // every lane of every plaza, a 3-axle truck and a multi-axle combination
}
