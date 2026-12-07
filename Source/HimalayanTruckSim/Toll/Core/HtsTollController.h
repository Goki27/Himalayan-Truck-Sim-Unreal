// The behaviour of one toll plaza, plain C++ (Docs/TOLL_SYSTEM.md): which vehicle is in which lane, when it pays, when the barrier arm lifts and when it drops again. Time and positions come in, events and arm angles go out;
// the money goes through a Wallet (the game: the economy subsystem's ledger), so every rule runs in the standalone tests.
//
// A lane has a phase: Idle (arm down) -> Waiting (a vehicle of the lane's direction is within the prompt distance) -> Open (paid, arm up until the vehicle has passed) or Denied (not enough money: arm stays down,
// the vehicle may reverse out). Payment: stopped for StopSeconds with the front between the stop line and the arm, or, in an ETC lane, rolling in at EtcMaxSpeed or less through the read window.
// The arm never comes down on a vehicle. A vehicle that arrives against the lane's direction is never paid for and never lets the arm up: the closed arm is solid.
#pragma once

#include <string>
#include <vector>

#include "Toll/Core/HtsTollFees.h"
#include "Toll/Core/HtsTollPlaza.h"

namespace HtsToll
{
	struct Vehicle
	{
		int Id = 0;
		double Fx = 0, Fy = 0;          // centre of the front bumper, game metres
		double Rx = 0, Ry = 0;          // centre of the rear end (a trailer included)
		double HalfWidth = 1.3;
		double SpeedMps = 0;            // along its heading, negative while reversing
		VehicleClass Cls = VehicleClass::Truck3;
		bool bFree = false;             // traffic: pays nothing, the arm lifts as it comes up and the driver is told nothing
	};

	/** The money. The game's wallet is the career ledger; with no career HasAccount() is false and the plaza lets the vehicle through without a charge (free drive). */
	class Wallet
	{
	public:
		virtual ~Wallet() = default;
		virtual bool HasAccount() const = 0;
		virtual double Balance() const = 0;
		/** Takes Rs (positive, finite); false changes nothing. The memo is the ledger's reason. */
		virtual bool Pay(double Rs, const std::string& Memo) = 0;
	};

	struct Policy
	{
		double PromptFromS = -35.0;     // a vehicle of the lane's direction closer than this to the arm (front, lane coordinate) is waiting for the booth
		double StopSlack = 2.5;         // the front may stand this far before the stop line and still pay
		double ArmReach = 0.5;          // ... and up to this far past the arm line (a vehicle pressed against a closed arm, which gives way a little)
		double StopSpeed = 0.35;        // m/s: standing still is slower than this ...
		double StopSeconds = 1.0;       // ... for this long
		double EtcMaxSpeed = 8.3;       // m/s (30 km/h): the fastest a tag is read
		double EtcReadFromS = -25.0, EtcReadToS = -8.0;
		double FreeOpenFromS = -20.0;  // the arm starts up when a free vehicle is this close
		double OpenDeg = 85.0;
		double OpenSeconds = 1.5, CloseSeconds = 2.0;
		double ClearAfterArm = 1.2;     // the rear of the vehicle is this far past the arm before the arm may come down
		double MaxStep = 0.1;           // a longer frame is simulated in steps of this length
	};

	struct Event
	{
		enum class Kind : int { Prompt, Paid, Denied, FreePass, ArmOpening, ArmClosing, ArmStopped, Left };
		Kind K = Kind::Prompt;
		int Lane = 0;
		std::string PlazaId;
		double Rs = 0;                  // the fee (Prompt, Denied) or the amount taken (Paid)
		double Balance = 0;             // after the payment (Paid) or as it was (Denied)
		VehicleClass Cls = VehicleClass::Truck3;
		double X = 0, Y = 0, Z = 0;     // where it happened: the barrier hinge
	};

	class Controller
	{
	public:
		enum class Phase : int { Idle, Waiting, Open, Denied };

		Controller(const Plaza& P, const FeeTable& T, const Policy& Pol = Policy());

		/** One frame. Vehicles that are not finite are ignored; a negative or non-finite Dt does nothing. ClockHours is the game clock (for the return rule); the wallet may be null (nothing is charged). */
		void Update(double Dt, const std::vector<Vehicle>& Vs, Wallet* W, double ClockHours, std::vector<Event>& Out);

		const Plaza& GetPlaza() const { return P; }
		int LaneCount() const { return static_cast<int>(Lanes.size()); }
		Phase PhaseOf(int Lane) const { return Valid(Lane) ? Lanes[static_cast<size_t>(Lane)].Ph : Phase::Idle; }
		double ArmDeg(int Lane) const { return Valid(Lane) ? Lanes[static_cast<size_t>(Lane)].Arm : 0.0; }
		/** True while the arm of the lane is low enough to stop a vehicle (the engine's collision follows the arm mesh by itself; this is for tests and the HUD). */
		bool ArmSolid(int Lane) const { return ArmDeg(Lane) < 35.0; }
		/** The fee a vehicle of this class would pay now (the return share is included when it was paid here within the return hours). */
		double FeeNow(VehicleClass C, int VehicleId, double ClockHours) const;
		bool AnyActive() const;

	private:
		struct LaneState
		{
			Phase Ph = Phase::Idle;
			double Arm = 0;
			double Still = 0;
			int Payer = -1;
			double PaidS = 0;                    // where the payer stood when it paid: backing out of the lane from there ends the passage
			bool bPrompted = false;
			int Motion = 0;                      // -1 closing, 0 still, +1 opening
		};

		bool Valid(int Lane) const { return Lane >= 0 && Lane < static_cast<int>(Lanes.size()); }
		void Step(double Dt, const std::vector<Vehicle>& Vs, Wallet* W, double ClockHours, std::vector<Event>& Out);

		Plaza P;
		FeeTable T;
		Policy Pol;
		std::vector<LaneState> Lanes;
		struct Paid { int Vehicle; double Clock; };
		std::vector<Paid> LastPaid;
	};
}
