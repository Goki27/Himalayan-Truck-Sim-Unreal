#include "Toll/Core/HtsTollController.h"

#include <algorithm>
#include <cmath>

namespace HtsToll
{
	namespace
	{
		/** A vehicle seen from one lane: the extent along the lane's driving direction, and whether it points the way the lane is driven. */
		struct View
		{
			const Vehicle* V = nullptr;
			int Lane = -1;
			double SF = 0, SR = 0;     // lane coordinates of the front and the rear (they are swapped in value for a vehicle that points against the lane)
			bool bForward = false;
			double Lo() const { return std::min(SF, SR); }
			double Hi() const { return std::max(SF, SR); }
		};

		bool Finite(const Vehicle& V)
		{
			return std::isfinite(V.Fx) && std::isfinite(V.Fy) && std::isfinite(V.Rx) && std::isfinite(V.Ry) && std::isfinite(V.SpeedMps) && std::isfinite(V.HalfWidth);
		}
	}

	Controller::Controller(const Plaza& Pl, const FeeTable& Ft, const Policy& Po) : P(Pl), T(Ft), Pol(Po)
	{
		Lanes.resize(P.Lanes.size());
	}

	bool Controller::AnyActive() const
	{
		for (const LaneState& L : Lanes) if (L.Ph != Phase::Idle || L.Arm > 0.0) return true;
		return false;
	}

	double Controller::FeeNow(VehicleClass C, int VehicleId, double ClockHours) const
	{
		double Ago = -1.0;
		for (const Paid& Pd : LastPaid) if (Pd.Vehicle == VehicleId) Ago = ClockHours - Pd.Clock;
		return CrossingFee(T, P.CarRs, C, Ago);
	}

	void Controller::Update(double Dt, const std::vector<Vehicle>& Vs, Wallet* W, double ClockHours, std::vector<Event>& Out)
	{
		if (!std::isfinite(Dt) || Dt <= 0.0) return;
		const double Slice = Pol.MaxStep > 0.0 ? Pol.MaxStep : 0.1;
		double Left = std::min(Dt, 5.0);                        // a stall of the game longer than 5 s is not simulated: the plaza does not run through the time it was not seen
		while (Left > 1e-9)
		{
			const double H = std::min(Slice, Left);
			Step(H, Vs, W, ClockHours, Out);
			Left -= H;
		}
	}

	void Controller::Step(double Dt, const std::vector<Vehicle>& Vs, Wallet* W, double ClockHours, std::vector<Event>& Out)
	{
		std::vector<View> Views;
		for (const Vehicle& V : Vs)
		{
			if (!Finite(V)) continue;
			const Frame F = ToPlaza(P, V.Fx, V.Fy), R = ToPlaza(P, V.Rx, V.Ry);
			View Vw;
			Vw.V = &V;
			Vw.Lane = LaneAt(P, 0.5 * (F.V + R.V));
			if (Vw.Lane < 0) continue;
			const int D = P.Lanes[static_cast<size_t>(Vw.Lane)].Dir;
			const double Du = F.U - R.U, Dv = F.V - R.V;
			Vw.SF = D * F.U; Vw.SR = D * R.U;
			Vw.bForward = D * Du > 0.0 && std::fabs(Dv) <= std::fabs(Du);
			Views.push_back(Vw);
		}

		for (size_t Li = 0; Li < Lanes.size(); ++Li)
		{
			LaneState& S = Lanes[Li];
			const Lane& L = P.Lanes[Li];
			const Barrier& B = P.Barriers[static_cast<size_t>(L.BarrierIndex)];
			auto Make = [&](Event::Kind K, double Rs, double Balance, VehicleClass C)
			{
				Event E; E.K = K; E.Lane = L.Index; E.PlazaId = P.Id; E.Rs = Rs; E.Balance = Balance; E.Cls = C; E.X = B.X; E.Y = B.Y; E.Z = B.Z;
				return E;
			};

			const View* Leader = nullptr;                      // the vehicle of the lane's direction that is next at the booth
			const View* Payer = nullptr;
			bool bUnderArm = false;                            // anything, whichever way it points, that stands where the arm swings down
			for (const View& Vw : Views)
			{
				if (Vw.Lane != L.Index) continue;
				if (Vw.bForward && Vw.SF >= Pol.PromptFromS && Vw.SR <= L.ArmS + Pol.ClearAfterArm && (!Leader || Vw.SF > Leader->SF)) Leader = &Vw;
				if (Vw.V->Id == S.Payer) Payer = &Vw;
				if (Vw.Hi() >= L.ArmS - 1.0 && Vw.Lo() <= L.ArmS + Pol.ClearAfterArm) bUnderArm = true;
			}

			if (Leader && Leader->V->bFree && (S.Ph == Phase::Idle || S.Ph == Phase::Waiting))
			{
				if (Leader->SF >= Pol.FreeOpenFromS) { S.Ph = Phase::Open; S.Payer = Leader->V->Id; S.PaidS = Leader->SF; S.Still = 0.0; S.bPrompted = false; }
				Leader = nullptr;
				if (S.Ph != Phase::Open) S.Ph = Phase::Idle;
			}
			switch (S.Ph)
			{
			case Phase::Idle:
				if (Leader)
				{
					S.Ph = Phase::Waiting; S.Still = 0.0; S.bPrompted = true;
					Out.push_back(Make(Event::Kind::Prompt, FeeNow(Leader->V->Cls, Leader->V->Id, ClockHours), W ? W->Balance() : 0.0, Leader->V->Cls));
				}
				break;
			case Phase::Waiting:
			{
				if (!Leader) { S.Ph = Phase::Idle; S.bPrompted = false; Out.push_back(Make(Event::Kind::Left, 0.0, 0.0, VehicleClass::Truck3)); break; }
				const bool bInWindow = Leader->SF >= L.StopS - Pol.StopSlack && Leader->SF <= L.ArmS + Pol.ArmReach;
				S.Still = (bInWindow && std::fabs(Leader->V->SpeedMps) < Pol.StopSpeed) ? S.Still + Dt : 0.0;
				const bool bTag = L.Type == LaneType::Etc && Leader->V->SpeedMps > 0.0 && Leader->V->SpeedMps <= Pol.EtcMaxSpeed && Leader->SF >= Pol.EtcReadFromS && Leader->SF <= Pol.EtcReadToS;
				if (S.Still < Pol.StopSeconds && !bTag) break;
				const double Fee = FeeNow(Leader->V->Cls, Leader->V->Id, ClockHours);
				if (!W || !W->HasAccount() || Fee <= 0.0)
				{
					Out.push_back(Make(Event::Kind::FreePass, 0.0, W ? W->Balance() : 0.0, Leader->V->Cls));
					S.Ph = Phase::Open; S.Payer = Leader->V->Id; S.PaidS = Leader->SF; break;
				}
				const double Balance = W->Balance();
				if (!(Balance >= Fee) || !W->Pay(Fee, "toll " + P.Name))
				{
					Out.push_back(Make(Event::Kind::Denied, Fee, Balance, Leader->V->Cls));
					S.Ph = Phase::Denied;
					break;
				}
				Out.push_back(Make(Event::Kind::Paid, Fee, W->Balance(), Leader->V->Cls));
				bool bKnown = false;
				for (Paid& Pd : LastPaid) if (Pd.Vehicle == Leader->V->Id) { Pd.Clock = ClockHours; bKnown = true; }
				if (!bKnown) LastPaid.push_back(Paid{ Leader->V->Id, ClockHours });
				S.Ph = Phase::Open; S.Payer = Leader->V->Id; S.PaidS = Leader->SF; S.Still = 0.0;
				break;
			}
			case Phase::Denied:
				if (!Leader)                                    // reversed out, or gone: a new arrival is a new attempt (the balance may be different)
				{
					S.Ph = Phase::Idle; S.bPrompted = false; S.Still = 0.0;
					Out.push_back(Make(Event::Kind::Left, 0.0, 0.0, VehicleClass::Truck3));
				}
				break;
			case Phase::Open:
			{
				const bool bPassed = !Payer || Payer->SR > L.ArmS + Pol.ClearAfterArm || Payer->SF < S.PaidS - 6.0;
				if (bPassed && !bUnderArm) { S.Ph = Phase::Idle; S.bPrompted = false; S.Payer = -1; S.Still = 0.0; }
				break;
			}
			}

			// the arm: up while Open, down otherwise, and never down onto a vehicle
			const double Target = S.Ph == Phase::Open ? Pol.OpenDeg : 0.0;
			const bool bHold = Target < S.Arm && bUnderArm;
			int Motion = 0;
			if (!bHold && Target > S.Arm) Motion = 1;
			else if (!bHold && Target < S.Arm) Motion = -1;
			if (Motion != S.Motion)
			{
				if (Motion == 1) Out.push_back(Make(Event::Kind::ArmOpening, 0.0, 0.0, VehicleClass::Truck3));
				else if (Motion == -1) Out.push_back(Make(Event::Kind::ArmClosing, 0.0, 0.0, VehicleClass::Truck3));
				S.Motion = Motion;
			}
			if (Motion == 1) S.Arm = std::min(Target, S.Arm + Dt * Pol.OpenDeg / std::max(0.05, Pol.OpenSeconds));
			else if (Motion == -1) S.Arm = std::max(Target, S.Arm - Dt * Pol.OpenDeg / std::max(0.05, Pol.CloseSeconds));
			if (S.Motion != 0 && S.Arm == Target)
			{
				Out.push_back(Make(Event::Kind::ArmStopped, 0.0, 0.0, VehicleClass::Truck3));
				S.Motion = 0;
			}
		}
	}
}
