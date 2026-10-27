// What the drive HUD says about a toll plaza, plain C++ (no Unreal; tests in Tests/VehicleCore/Test_TollHud.cpp). The toll subsystem's events come in (Prompt, Paid, Denied, FreePass, Left), the messages go out:
// the prompt while the truck waits at the barrier (fee + the wallet's balance), the receipt after a payment (4 s), the red refusal (until the truck backs out), the free-drive line (4 s, no career) and the wallet chip.
// The words are UI string keys with an English fallback; amounts are formatted here in Indian grouping for the fallback and passed as arguments for the table (the glue formats them in the player's language).
#pragma once

#include <cmath>
#include <cstdint>
#include <string>

namespace HtsVeh
{
	namespace TollHud
	{
		constexpr double ReceiptS = 4.0;       // the receipt after a payment
		constexpr double FreeS = 4.0;          // the free-drive line
		constexpr double StaleS = 90.0;        // a prompt or refusal nobody answered (a teleport, a restart: no Left event) goes away after this

		enum class Ev { Prompt, Paid, Denied, Free, Left };
		enum class Tone { Info, Success, Alert };

		struct Event { Ev K = Ev::Left; double Rs = 0.0, Balance = 0.0; };

		/** Whole rupees in Indian grouping: "Rs 385", "Rs 1,20,000", "Rs -1,200" (the career may owe money). A number that is not finite or absurd (1e12 and more) prints as "Rs 0". */
		inline std::string Rupees(double Rs)
		{
			if (!std::isfinite(Rs) || std::fabs(Rs) >= 1e12) Rs = 0.0;
			const long long V = std::llround(Rs);
			std::string Digits = std::to_string(V < 0 ? -V : V), Out;
			const size_t N = Digits.size();
			for (size_t I = 0; I < N; ++I)
			{
				const size_t FromEnd = N - I;                          // 1 = the last digit
				Out += Digits[I];
				if (FromEnd > 3 && FromEnd % 2 == 0) Out += ',';        // after the thousands, then every two digits
			}
			return std::string("Rs ") + (V < 0 ? "-" : "") + Out;
		}

		struct Message
		{
			Tone T = Tone::Info;
			std::string Key, English;          // the UI string key and the English text (the fallback)
			std::string Arg, Arg2;             // {0}, {1} of the key's text (amounts, as Rupees())
			double Num = 0.0, Num2 = 0.0;      // the same amounts as numbers (the glue formats them in the player's language and digits)
		};

		struct View
		{
			bool bMain = false, bSecond = false;
			Message Main, Second;              // the second line (the balance) only with a main prompt
		};

		struct Chip
		{
			bool bShown = false, bRed = false;
			std::string Key = "hud.wallet", English, Amount;
			double Num = 0.0;
		};

		/** The wallet balance as a small chip of the HUD: only with a career and a number; red when the career owes money. */
		inline Chip WalletChip(bool bCareer, double Balance)
		{
			Chip C;
			if (!bCareer || !std::isfinite(Balance)) return C;
			C.bShown = true;
			C.bRed = Balance < 0.0;
			C.Num = Balance;
			C.Amount = Rupees(Balance);
			C.English = C.Amount;
			return C;
		}

		class Banner
		{
		public:
			void OnEvent(const Event& E)
			{
				const double Rs = Sane(E.Rs), Bal = std::isfinite(E.Balance) ? E.Balance : 0.0;
				switch (E.K)
				{
				case Ev::Prompt: Ph = Phase::Waiting; Fee = Rs; Age = 0.0; break;
				case Ev::Denied: Ph = Phase::Denied; Fee = Rs; EventBal = Bal; Age = 0.0; break;
				case Ev::Paid: Ph = Phase::None; ReceiptT = ReceiptS; ReceiptRs = Rs; ReceiptBal = Bal; break;
				case Ev::Free: Ph = Phase::None; FreeT = FreeS; break;
				case Ev::Left: Ph = Phase::None; break;
				}
			}

			void Update(double Dt)
			{
				if (!std::isfinite(Dt) || !(Dt > 0.0)) return;
				if (ReceiptT > 0.0) ReceiptT -= Dt;
				if (FreeT > 0.0) FreeT -= Dt;
				if (Ph != Phase::None) { Age += Dt; if (Age > StaleS) Ph = Phase::None; }
			}

			/** The messages now: Denied, then the receipt, then the free-drive line, then the prompt. LiveBalance is the career wallet's balance (ignored without a career). */
			View Compose(bool bCareer, double LiveBalance) const
			{
				View V;
				if (!std::isfinite(LiveBalance)) LiveBalance = 0.0;
				if (Ph == Phase::Denied)
				{
					V.bMain = true;
					V.Main.T = Tone::Alert;
					V.Main.Key = "hud.toll_denied";
					V.Main.Arg = Rupees(Fee);
					V.Main.Arg2 = Rupees(bCareer ? LiveBalance : EventBal);
					V.Main.Num = Fee; V.Main.Num2 = bCareer ? LiveBalance : EventBal;
					V.Main.English = "Not enough money - " + V.Main.Arg + " needed, you have " + V.Main.Arg2 + " - reverse out";
				}
				else if (ReceiptT > 0.0)
				{
					V.bMain = true;
					V.Main.T = Tone::Success;
					V.Main.Key = "hud.toll_paid";
					V.Main.Arg = Rupees(ReceiptRs);
					V.Main.Arg2 = Rupees(ReceiptBal);
					V.Main.Num = ReceiptRs; V.Main.Num2 = ReceiptBal;
					V.Main.English = "Toll paid " + V.Main.Arg + " - balance " + V.Main.Arg2;
				}
				else if (FreeT > 0.0)
				{
					V.bMain = true;
					V.Main.Key = "hud.toll_free";
					V.Main.English = "Free drive - no toll charged";
				}
				else if (Ph == Phase::Waiting)
				{
					V.bMain = true;
					V.Main.Key = "hud.toll_prompt";
					V.Main.Arg = Rupees(Fee);
					V.Main.Num = Fee;
					V.Main.English = "TOLL  " + V.Main.Arg + " - stop at the barrier";
					if (bCareer)
					{
						V.bSecond = true;
						V.Second.Key = "hud.toll_balance";
						V.Second.Arg = Rupees(LiveBalance);
						V.Second.Num = LiveBalance;
						V.Second.English = "Balance " + V.Second.Arg;
					}
				}
				return V;
			}

		private:
			enum class Phase { None, Waiting, Denied };
			static double Sane(double Rs) { return std::isfinite(Rs) && Rs >= 0.0 ? Rs : 0.0; }
			Phase Ph = Phase::None;
			double Fee = 0.0, EventBal = 0.0, Age = 0.0;
			double ReceiptT = 0.0, ReceiptRs = 0.0, ReceiptBal = 0.0, FreeT = 0.0;
		};
	}
}
