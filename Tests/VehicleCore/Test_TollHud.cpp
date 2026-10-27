// What the drive HUD says about a toll plaza (Vehicle/Core/HtsVehTollHud.h): the prompt while the truck waits at the barrier, the receipt after the payment, the red refusal, the free-drive line and the wallet chip.
// Producer 2026-10-27: "toll fully working, money deducted and everything" - the plaza worked in Play but nothing was drawn. Pure logic, no Unreal.
#include "HtsTest.h"
#include "Vehicle/Core/HtsVehTollHud.h"

#include <cmath>
#include <set>

using namespace HtsVeh::TollHud;

namespace
{
	bool Has(const std::string& Hay, const char* Needle) { return Hay.find(Needle) != std::string::npos; }
	Event Ev_(Ev K, double Rs = 0.0, double Bal = 0.0) { Event E; E.K = K; E.Rs = Rs; E.Balance = Bal; return E; }
}

HTS_TEST(TollHud_Rupees_Use_Indian_Grouping_And_Survive_Bad_Numbers)
{
	HTS_CHECK_EQ(Rupees(385.0), std::string("Rs 385"));
	HTS_CHECK_EQ(Rupees(0.0), std::string("Rs 0"));
	HTS_CHECK_EQ(Rupees(1000.0), std::string("Rs 1,000"));
	HTS_CHECK_EQ(Rupees(12345.0), std::string("Rs 12,345"));
	HTS_CHECK_EQ(Rupees(120000.0), std::string("Rs 1,20,000"));
	HTS_CHECK_EQ(Rupees(384.6), std::string("Rs 385"));                                  // whole rupees, rounded
	HTS_CHECK_EQ(Rupees(-1200.0), std::string("Rs -1,200"));                              // the career may owe money (debt limit)
	HTS_CHECK_EQ(Rupees(std::nan("")), std::string("Rs 0"));
	HTS_CHECK_EQ(Rupees(INFINITY), std::string("Rs 0"));
	HTS_CHECK_EQ(Rupees(1e30), std::string("Rs 0"));                                      // nonsense is not printed as a 30-digit number
}

HTS_TEST(TollHud_Waiting_Says_The_Fee_And_The_Balance)
{
	Banner B;
	HTS_CHECK(!B.Compose(true, 800.0).bMain);                                               // nothing before the prompt
	B.OnEvent(Ev_(Ev::Prompt, 385.0));
	View V = B.Compose(true, 800.0);
	HTS_REQUIRE(V.bMain);
	HTS_CHECK(V.Main.T == Tone::Info);
	HTS_CHECK(Has(V.Main.English, "TOLL") && Has(V.Main.English, "Rs 385") && Has(V.Main.English, "stop at the barrier"));
	HTS_CHECK_EQ(V.Main.Key, std::string("hud.toll_prompt"));
	HTS_CHECK_EQ(V.Main.Arg, std::string("Rs 385"));
	HTS_REQUIRE(V.bSecond);                                                                // a career: the balance line
	HTS_CHECK(V.Main.Num == 385.0 && V.Second.Num == 800.0);                              // the amounts as numbers: the glue formats them in the player's language
	HTS_CHECK(Has(V.Second.English, "Rs 800"));
	HTS_CHECK_EQ(V.Second.Key, std::string("hud.toll_balance"));
	V = B.Compose(false, 0.0);                                                             // no career: the prompt without a balance
	HTS_CHECK(V.bMain && !V.bSecond);
	// it stays while the truck waits (30 s of frames), the balance follows the wallet
	for (int I = 0; I < 1800; ++I) B.Update(1.0 / 60.0);
	V = B.Compose(true, 790.0);
	HTS_CHECK(V.bMain && Has(V.Second.English, "Rs 790"));
}

HTS_TEST(TollHud_Paid_Shows_A_Receipt_For_Four_Seconds)
{
	Banner B;
	B.OnEvent(Ev_(Ev::Prompt, 385.0));
	B.OnEvent(Ev_(Ev::Paid, 385.0, 415.0));
	View V = B.Compose(true, 415.0);
	HTS_REQUIRE(V.bMain);
	HTS_CHECK(V.Main.T == Tone::Success);
	HTS_CHECK_EQ(V.Main.English, std::string("Toll paid Rs 385 - balance Rs 415"));
	HTS_CHECK_EQ(V.Main.Key, std::string("hud.toll_paid"));
	HTS_CHECK(V.Main.Num == 385.0 && V.Main.Num2 == 415.0);
	HTS_CHECK(!V.bSecond);                                                                 // the prompt is gone: paid
	B.Update(3.9);
	HTS_CHECK(B.Compose(true, 415.0).bMain);
	B.Update(0.2);
	HTS_CHECK(!B.Compose(true, 415.0).bMain);                                              // 4.1 s: gone
	B.OnEvent(Ev_(Ev::Left));
	HTS_CHECK(!B.Compose(true, 415.0).bMain);
}

HTS_TEST(TollHud_Denied_Is_Red_And_Stays_Until_The_Truck_Backs_Out)
{
	Banner B;
	B.OnEvent(Ev_(Ev::Prompt, 385.0));
	B.OnEvent(Ev_(Ev::Denied, 385.0, 100.0));
	View V = B.Compose(true, 100.0);
	HTS_REQUIRE(V.bMain);
	HTS_CHECK(V.Main.T == Tone::Alert);
	HTS_CHECK_EQ(V.Main.English, std::string("Not enough money - Rs 385 needed, you have Rs 100 - reverse out"));
	HTS_CHECK_EQ(V.Main.Key, std::string("hud.toll_denied"));
	HTS_CHECK_EQ(V.Main.Arg, std::string("Rs 385"));
	HTS_CHECK_EQ(V.Main.Arg2, std::string("Rs 100"));
	HTS_CHECK(V.Main.Num == 385.0 && V.Main.Num2 == 100.0);
	for (int I = 0; I < 3000; ++I) B.Update(1.0 / 60.0);                                   // 50 s of waiting at a closed arm: still there
	HTS_CHECK(B.Compose(true, 100.0).bMain);
	B.OnEvent(Ev_(Ev::Left));                                                              // reversed out
	HTS_CHECK(!B.Compose(true, 100.0).bMain);
	// the money came in meanwhile (a delivery cannot, but a debt limit can change): the live balance is what the line says
	B.OnEvent(Ev_(Ev::Denied, 385.0, 100.0));
	HTS_CHECK(Has(B.Compose(true, 250.0).Main.English, "you have Rs 250"));
	HTS_CHECK(Has(B.Compose(false, 0.0).Main.English, "you have Rs 100"));                 // without a career the event's own balance
	// a later payment ends the refusal
	B.OnEvent(Ev_(Ev::Paid, 385.0, 15.0));
	HTS_CHECK(B.Compose(true, 15.0).Main.T == Tone::Success);
}

HTS_TEST(TollHud_Free_Drive_Line_Lasts_Four_Seconds)
{
	Banner B;
	B.OnEvent(Ev_(Ev::Prompt, 385.0));
	B.OnEvent(Ev_(Ev::Free));
	View V = B.Compose(false, 0.0);
	HTS_REQUIRE(V.bMain);
	HTS_CHECK(V.Main.T == Tone::Info);
	HTS_CHECK_EQ(V.Main.English, std::string("Free drive - no toll charged"));
	HTS_CHECK_EQ(V.Main.Key, std::string("hud.toll_free"));
	HTS_CHECK(V.Main.Arg.empty() && !V.bSecond);
	B.Update(4.1);
	HTS_CHECK(!B.Compose(false, 0.0).bMain);
}

HTS_TEST(TollHud_Priority_Denied_Over_Receipt_Over_Free_Over_Waiting)
{
	Banner B;
	B.OnEvent(Ev_(Ev::Paid, 100.0, 50.0));                                                  // a receipt of one lane ...
	B.OnEvent(Ev_(Ev::Prompt, 385.0));                                                      // ... and another plaza's prompt: the receipt first
	HTS_CHECK(B.Compose(true, 50.0).Main.T == Tone::Success);
	B.OnEvent(Ev_(Ev::Denied, 385.0, 50.0));
	HTS_CHECK(B.Compose(true, 50.0).Main.T == Tone::Alert);
	B.Update(5.0);
	HTS_CHECK(B.Compose(true, 50.0).Main.T == Tone::Alert);
}

HTS_TEST(TollHud_A_Prompt_That_Is_Never_Answered_Goes_Away)
{
	Banner B;
	B.OnEvent(Ev_(Ev::Prompt, 385.0));
	B.Update(StaleS - 1.0);
	HTS_CHECK(B.Compose(true, 1.0).bMain);
	B.OnEvent(Ev_(Ev::Prompt, 385.0));                                                      // the plaza says it again: the clock restarts
	B.Update(StaleS - 1.0);
	HTS_CHECK(B.Compose(true, 1.0).bMain);
	B.Update(2.0);                                                                          // the plaza was left without a Left event (teleport, restart)
	HTS_CHECK(!B.Compose(true, 1.0).bMain);
	B.OnEvent(Ev_(Ev::Denied, 385.0, 1.0));
	B.Update(StaleS + 1.0);
	HTS_CHECK(!B.Compose(true, 1.0).bMain);
}

HTS_TEST(TollHud_Break_It_Odd_Events_Odd_Numbers_Odd_Order)
{
	// a Left, a Free and a Paid with no prompt before; a Paid still shows its receipt
	Banner A;
	A.OnEvent(Ev_(Ev::Left));
	HTS_CHECK(!A.Compose(true, 1.0).bMain);
	A.OnEvent(Ev_(Ev::Paid, 385.0, 415.0));
	HTS_CHECK(A.Compose(true, 415.0).bMain);
	// bad numbers never print a bad number or crash
	Banner N;
	N.OnEvent(Ev_(Ev::Prompt, std::nan("")));
	HTS_CHECK(Has(N.Compose(true, std::nan("")).Main.English, "Rs 0"));
	HTS_CHECK(Has(N.Compose(true, std::nan("")).Second.English, "Rs 0"));
	N.OnEvent(Ev_(Ev::Denied, -5.0, INFINITY));
	HTS_CHECK(N.Compose(false, 0.0).bMain);
	// a bad Dt changes nothing; a huge Dt ends the timers
	Banner D;
	D.OnEvent(Ev_(Ev::Paid, 385.0, 415.0));
	D.Update(-1.0); D.Update(std::nan("")); D.Update(0.0);
	HTS_CHECK(D.Compose(true, 415.0).bMain);
	D.Update(1e9);
	HTS_CHECK(!D.Compose(true, 415.0).bMain);
	// 20000 random events and frames: at most one main message, a second line only with a main one, the text never empty
	unsigned Seed = 12345u;
	Banner R;
	for (int I = 0; I < 20000; ++I)
	{
		Seed = Seed * 1664525u + 1013904223u;
		if ((Seed >> 16) % 3 == 0) R.OnEvent(Ev_(static_cast<Ev>((Seed >> 8) % 5), static_cast<double>((Seed >> 4) % 2000), static_cast<double>((Seed >> 12) % 5000) - 500.0));
		else R.Update(static_cast<double>((Seed >> 20) % 400) / 100.0);
		const View V = R.Compose((Seed & 1u) != 0u, static_cast<double>((Seed >> 6) % 3000));
		HTS_CHECK(!V.bSecond || V.bMain);
		if (V.bMain) HTS_CHECK(!V.Main.English.empty() && !V.Main.Key.empty());
	}
}

HTS_TEST(TollHud_Wallet_Chip_Only_With_A_Career)
{
	HTS_CHECK(!WalletChip(false, 800.0).bShown);
	HTS_CHECK(!WalletChip(true, std::nan("")).bShown);                                      // no number to show
	const Chip C = WalletChip(true, 12345.0);
	HTS_REQUIRE(C.bShown);
	HTS_CHECK_EQ(C.English, std::string("Rs 12,345"));
	HTS_CHECK_EQ(C.Amount, std::string("Rs 12,345"));
	HTS_CHECK(C.Num == 12345.0);
	HTS_CHECK(!C.bRed);
	HTS_CHECK(WalletChip(true, -300.0).bRed);                                               // in debt: red
	HTS_CHECK(!WalletChip(true, 0.0).bRed);
}

HTS_TEST(TollHud_Keys_Are_Distinct_Hud_Keys)
{
	std::set<std::string> Keys;
	Banner F; F.OnEvent(Ev_(Ev::Free)); Keys.insert(F.Compose(false, 0.0).Main.Key);
	Banner P; P.OnEvent(Ev_(Ev::Prompt, 1.0)); Keys.insert(P.Compose(true, 1.0).Main.Key); Keys.insert(P.Compose(true, 1.0).Second.Key);
	Banner Q; Q.OnEvent(Ev_(Ev::Paid, 1.0, 1.0)); Keys.insert(Q.Compose(true, 1.0).Main.Key);
	Banner Dn; Dn.OnEvent(Ev_(Ev::Denied, 1.0, 1.0)); Keys.insert(Dn.Compose(true, 1.0).Main.Key);
	Keys.insert(WalletChip(true, 1.0).Key);
	HTS_CHECK_EQ(static_cast<int>(Keys.size()), 6);                                         // free, prompt, balance, paid, denied, wallet
	for (const std::string& K : Keys) HTS_CHECK(K.rfind("hud.", 0) == 0);
}
