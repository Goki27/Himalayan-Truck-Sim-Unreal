#include "HtsTest.h"

#include <cmath>
#include <limits>

#include "TollTestKit.h"

using namespace HtsToll;
using namespace TollTest;

namespace
{
	const double NaN = std::numeric_limits<double>::quiet_NaN();
	const double Dt = 1.0 / 60.0;

	/** One truck brakes to stand with its front at StopFront (the controller runs on every frame). */
	void DriveToStop(Controller& C, Truck& T, Purse* W, double StopFront, std::vector<Event>& Ev, double Clock = 8.0)
	{
		for (double Time = 0; Time < 40.0; Time += Dt)
		{
			const double Left = StopFront - T.FrontS;
			T.Cmd = Left > 0.3 ? std::min(8.0, std::sqrt(2.0 * T.Brake * Left)) : 0.0;
			std::vector<Truck> One{ T };
			Run(C, One, W, Dt, Ev, Clock);
			T = One[0];
			if (std::fabs(T.Speed) < 0.01 && Left < 0.4) return;
		}
	}

	/** Runs one truck for Seconds. */
	void Go(Controller& C, Truck& T, Purse* W, double Seconds, std::vector<Event>& Ev, double Clock = 8.0)
	{
		std::vector<Truck> One{ T };
		Run(C, One, W, Seconds, Ev, Clock);
		T = One[0];
	}
}

HTS_TEST(toll_stop_pay_lift_pass_drop_in_every_lane)
{
	const Plaza P = MakePlaza();
	for (int Lane = 0; Lane < 4; ++Lane)                                   // both directions, inner and outer lanes
	{
		Controller C(P, DefaultFees());
		Purse W; W.Money = 1000;
		std::vector<Event> Ev;
		Truck T; T.Lane = Lane; T.FrontS = -60.0;
		const double Arm = P.Lanes[static_cast<size_t>(Lane)].ArmS;
		DriveToStop(C, T, &W, Arm - 0.6, Ev);
		HTS_CHECK_MSG(Count(Ev, Event::Kind::Prompt) == 1, "lane " + std::to_string(Lane));
		Go(C, T, &W, 3.0, Ev);                                               // stands still: pays after one second, then the arm goes up
		HTS_CHECK(Count(Ev, Event::Kind::Paid) == 1);
		HTS_CHECK(W.Payments == 1 && W.Paid == 330.0 && W.Money == 670.0);   // a 3-axle truck, car fee 90: 332 -> 330
		HTS_CHECK(C.PhaseOf(Lane) == Controller::Phase::Open && C.ArmDeg(Lane) == 85.0 && !C.ArmSolid(Lane));
		for (const Event& E : Ev) if (E.K == Event::Kind::Paid) { HTS_CHECK(E.Rs == 330.0 && E.Balance == 670.0 && E.PlazaId == "TTEST" && E.Lane == Lane); }
		T.Cmd = 6.0;
		Go(C, T, &W, 6.0, Ev);                                               // drives on through
		HTS_CHECK(T.FrontS > Arm + 12.0);
		Go(C, T, &W, 4.0, Ev);                                               // and the arm drops behind it
		HTS_CHECK(C.PhaseOf(Lane) == Controller::Phase::Idle && C.ArmDeg(Lane) == 0.0 && C.ArmSolid(Lane));
		HTS_CHECK(W.Payments == 1);
		HTS_CHECK(Count(Ev, Event::Kind::ArmOpening) == 1 && Count(Ev, Event::Kind::ArmClosing) == 1 && Count(Ev, Event::Kind::ArmStopped) == 2);
	}
}

HTS_TEST(toll_arm_timing_opens_in_1_5_s_and_closes_in_2_s)
{
	const Plaza P = MakePlaza();
	Controller C(P, DefaultFees());
	Purse W; W.Money = 1000;
	std::vector<Event> Ev;
	Truck T; T.Lane = 3;
	DriveToStop(C, T, &W, P.Lanes[3].ArmS - 0.6, Ev);
	double Up = -1, Down = -1;
	for (double Time = 0; Time < 8.0; Time += Dt)
	{
		Go(C, T, &W, Dt, Ev);
		if (Up < 0 && C.PhaseOf(3) == Controller::Phase::Open && C.ArmDeg(3) > 0.0) Up = Time;       // the moment it starts
		if (Up >= 0 && C.ArmDeg(3) >= 85.0) { Up = Time - Up; break; }
	}
	HTS_CHECK_MSG(std::fabs(Up - 1.5) < 0.05, std::to_string(Up));
	T.Cmd = 8.0;
	for (double Time = 0; Time < 14.0; Time += Dt)
	{
		Go(C, T, &W, Dt, Ev);
		if (Down < 0 && C.PhaseOf(3) == Controller::Phase::Idle) Down = Time;               // the arm starts to come down
		if (Down >= 0 && C.ArmDeg(3) <= 0.0) { Down = Time - Down; break; }
	}
	HTS_CHECK_MSG(std::fabs(Down - 2.0) < 0.05, std::to_string(Down));
}

HTS_TEST(toll_arm_is_solid_until_paid_nothing_gets_through_unpaid)
{
	const Plaza P = MakePlaza();
	Controller C(P, DefaultFees());
	Purse W; W.Money = 1000;
	std::vector<Event> Ev;
	Truck T; T.Lane = 3; T.FrontS = -30.0; T.Cmd = 8.0;                      // does not stop
	double MaxFront = -1e9;
	for (int I = 0; I < 60 * 4; ++I)
	{
		Go(C, T, &W, Dt, Ev);
		if (W.Payments == 0) MaxFront = std::max(MaxFront, T.FrontS);
	}
	HTS_CHECK_MSG(MaxFront <= P.Lanes[3].ArmS, "no vehicle is past a closed arm: " + std::to_string(MaxFront));
	HTS_CHECK(Count(Ev, Event::Kind::Prompt) == 1);
}

HTS_TEST(toll_fast_approach_60_kmh_hits_the_arm_and_pays_after_standing_a_second)
{
	const Plaza P = MakePlaza();
	Controller C(P, DefaultFees());
	Purse W; W.Money = 1000;
	std::vector<Event> Ev;
	Truck T; T.Lane = 2; T.FrontS = -90.0; T.Speed = 16.7; T.Cmd = 16.7;     // 60 km/h at the arm
	double AtPayment = 1e9;
	for (double Time = 0; Time < 9.0 && W.Payments == 0; Time += Dt) { Go(C, T, &W, Dt, Ev); if (W.Payments == 1) AtPayment = T.FrontS; }
	HTS_CHECK(Count(Ev, Event::Kind::Paid) == 1 && W.Money == 670.0);        // it stood against the arm for longer than a second: that is the stop
	HTS_CHECK_MSG(AtPayment <= P.Lanes[2].ArmS && AtPayment > P.Lanes[2].ArmS - 0.3, "front against the closed arm: " + std::to_string(AtPayment));
	T.Cmd = 5.0;
	Go(C, T, &W, 12.0, Ev);
	HTS_CHECK(T.FrontS > P.Lanes[2].ArmS + 12.0);
}

HTS_TEST(toll_not_enough_money_arm_stays_down_reverse_out_then_pay)
{
	const Plaza P = MakePlaza();
	Controller C(P, DefaultFees());
	Purse W; W.Money = 329.0;                                                // one rupee short
	std::vector<Event> Ev;
	Truck T; T.Lane = 3;
	DriveToStop(C, T, &W, P.Lanes[3].ArmS - 0.6, Ev);
	Go(C, T, &W, 8.0, Ev);
	HTS_CHECK(Count(Ev, Event::Kind::Denied) == 1);                          // said once, not every frame
	HTS_CHECK(Count(Ev, Event::Kind::Paid) == 0 && W.Payments == 0 && W.Money == 329.0);
	HTS_CHECK(C.PhaseOf(3) == Controller::Phase::Denied && C.ArmDeg(3) == 0.0);
	for (const Event& E : Ev) if (E.K == Event::Kind::Denied) { HTS_CHECK(E.Rs == 330.0 && E.Balance == 329.0); }
	T.Cmd = 6.0;                                                             // pushes on: the arm is solid
	Go(C, T, &W, 3.0, Ev);
	HTS_CHECK(T.FrontS <= P.Lanes[3].ArmS + 0.01 && W.Payments == 0);
	T.Cmd = -3.0;                                                            // reverses out
	Go(C, T, &W, 14.0, Ev);
	HTS_CHECK(C.PhaseOf(3) == Controller::Phase::Idle);
	HTS_CHECK(Count(Ev, Event::Kind::Left) == 1 && Count(Ev, Event::Kind::Denied) == 1);
	W.Money = 400.0;                                                         // money arrives; a new approach is a new attempt
	T.Cmd = 0.0; T.Speed = 0.0;
	DriveToStop(C, T, &W, P.Lanes[3].ArmS - 0.6, Ev);
	Go(C, T, &W, 3.0, Ev);
	HTS_CHECK(W.Payments == 1 && W.Money == 70.0);
}

HTS_TEST(toll_pays_with_exactly_the_fee_and_never_goes_negative)
{
	const Plaza P = MakePlaza();
	Controller C(P, DefaultFees());
	Purse W; W.Money = 330.0;
	std::vector<Event> Ev;
	Truck T; T.Lane = 3;
	DriveToStop(C, T, &W, P.Lanes[3].ArmS - 0.6, Ev);
	Go(C, T, &W, 3.0, Ev);
	HTS_CHECK(W.Payments == 1 && W.Money == 0.0 && C.PhaseOf(3) == Controller::Phase::Open);
	Controller C2(P, DefaultFees());
	Purse Poor; Poor.Money = -50.0;                                          // already in debt: nothing is taken, no free pass
	Truck T2; T2.Lane = 3;
	std::vector<Event> Ev2;
	DriveToStop(C2, T2, &Poor, P.Lanes[3].ArmS - 0.6, Ev2);
	Go(C2, T2, &Poor, 5.0, Ev2);
	HTS_CHECK(Poor.Payments == 0 && Poor.Money == -50.0 && C2.ArmDeg(3) == 0.0 && Count(Ev2, Event::Kind::Denied) == 1);
}

HTS_TEST(toll_a_refusing_wallet_is_a_denial_not_a_pass)
{
	const Plaza P = MakePlaza();
	Controller C(P, DefaultFees());
	Purse W; W.Money = 5000; W.bRefuse = true;                               // the ledger refuses (debt limit, frozen)
	std::vector<Event> Ev;
	Truck T; T.Lane = 3;
	DriveToStop(C, T, &W, P.Lanes[3].ArmS - 0.6, Ev);
	Go(C, T, &W, 6.0, Ev);
	HTS_CHECK(Count(Ev, Event::Kind::Denied) == 1 && W.Payments == 0 && C.ArmDeg(3) == 0.0);
}

HTS_TEST(toll_one_payment_per_passage_and_a_second_vehicle_pays_for_itself)
{
	const Plaza P = MakePlaza();
	Controller C(P, DefaultFees());
	Purse W; W.Money = 2000;
	std::vector<Event> Ev;
	std::vector<Truck> V(2);
	V[0].Id = 1; V[0].Lane = 3; V[0].FrontS = -20.0;
	V[1].Id = 2; V[1].Lane = 3; V[1].FrontS = -40.0;                          // another truck waits behind the first (standing, 8 m between rear and front)
	auto Cmd = [&](Truck& T, double StopFront)
	{
		const double Left = StopFront - T.FrontS;
		T.Cmd = Left > 0.3 ? std::min(8.0, std::sqrt(2.0 * T.Brake * Left)) : 0.0;
	};
	bool bFirstPaid = false, bSecondPaid = false;
	for (double Time = 0; Time < 120.0; Time += Dt)
	{
		Cmd(V[0], bFirstPaid ? 120.0 : P.Lanes[3].ArmS - 0.6);
		if (bSecondPaid) Cmd(V[1], 120.0); else if (V[0].FrontS > 45.0) Cmd(V[1], P.Lanes[3].ArmS - 0.6); else V[1].Cmd = 0.0;      // it moves up when the first has gone
		Run(C, V, &W, Dt, Ev);
		if (W.Payments >= 1) bFirstPaid = true;
		if (W.Payments == 2) bSecondPaid = true;
		if (bSecondPaid && V[1].FrontS > P.Lanes[3].ArmS + 14.0) break;
	}
	HTS_CHECK_MSG(W.Payments == 2 && W.Money == 2000.0 - 660.0, "two trucks, two payments: " + std::to_string(W.Payments));
	HTS_CHECK(Count(Ev, Event::Kind::Paid) == 2);
	HTS_CHECK(V[1].FrontS > P.Lanes[3].ArmS);                                  // the second really did pass
}

HTS_TEST(toll_return_crossing_within_24_hours_pays_half_by_vehicle)
{
	const Plaza P = MakePlaza();
	Controller C(P, DefaultFees());
	Purse W; W.Money = 2000;
	std::vector<Event> Ev;
	Truck T; T.Lane = 3;
	DriveToStop(C, T, &W, P.Lanes[3].ArmS - 0.6, Ev, 10.0);
	Go(C, T, &W, 3.0, Ev, 10.0);
	HTS_CHECK(W.Money == 1670.0);
	T.Cmd = 8.0; Go(C, T, &W, 12.0, Ev, 10.0);
	HTS_CHECK(C.FeeNow(VehicleClass::Truck3, 1, 12.0) == 165.0);              // the same truck two hours later
	HTS_CHECK(C.FeeNow(VehicleClass::Truck3, 1, 34.5) == 330.0);              // more than 24 hours later
	HTS_CHECK(C.FeeNow(VehicleClass::Truck3, 2, 12.0) == 330.0);              // another vehicle
	// back through the opposite direction two hours later: lane 0 serves the other way
	Truck B; B.Id = 1; B.Lane = 0;
	DriveToStop(C, B, &W, P.Lanes[0].ArmS - 0.6, Ev, 12.0);
	Go(C, B, &W, 3.0, Ev, 12.0);
	HTS_CHECK(W.Money == 1670.0 - 165.0);
}

HTS_TEST(toll_etc_lane_reads_a_slow_tag_without_stopping_and_never_a_fast_one)
{
	Plaza P = MakePlaza();
	P.Lanes[3].Type = LaneType::Etc; P.Lanes[3].StopS = 0.0;
	{
		Controller C(P, DefaultFees());
		Purse W; W.Money = 1000;
		std::vector<Event> Ev;
		Truck T; T.Lane = 3; T.FrontS = -60.0; T.Speed = 7.0; T.Cmd = 7.0;       // 25 km/h
		double ArmAtArrival = -1;
		for (double Time = 0; Time < 12.0; Time += Dt)
		{
			Go(C, T, &W, Dt, Ev);
			if (ArmAtArrival < 0 && T.FrontS >= P.Lanes[3].ArmS - 0.3) ArmAtArrival = C.ArmDeg(3);
		}
		HTS_CHECK(Count(Ev, Event::Kind::Paid) == 1 && W.Money == 670.0);
		HTS_CHECK_MSG(ArmAtArrival >= 80.0, "the arm was already up when the truck arrived: " + std::to_string(ArmAtArrival));
		HTS_CHECK(T.FrontS > 10.0);                                              // never stopped: 7 m/s for 12 s from 60 m before the arm
	}
	{
		Controller C(P, DefaultFees());
		Purse W; W.Money = 1000;
		std::vector<Event> Ev;
		Truck T; T.Lane = 3; T.FrontS = -60.0; T.Speed = 12.0; T.Cmd = 12.0;     // 43 km/h: no read
		double AtPayment = 1e9;
		for (double Time = 0; Time < 12.0 && W.Payments == 0; Time += Dt) { Go(C, T, &W, Dt, Ev); if (W.Payments == 1) AtPayment = T.FrontS; }
		HTS_CHECK_MSG(AtPayment <= P.Lanes[3].ArmS && AtPayment > P.Lanes[3].ArmS - 0.3 && W.Payments == 1, "a fast tag is not read: it stopped at the arm and paid like a cash lane");
	}
}

HTS_TEST(toll_half_in_the_zone_does_not_pay_until_the_front_is_at_the_booth)
{
	const Plaza P = MakePlaza();
	Controller C(P, DefaultFees());
	Purse W; W.Money = 1000;
	std::vector<Event> Ev;
	Truck T; T.Lane = 3;
	DriveToStop(C, T, &W, P.Lanes[3].StopS - 6.0, Ev);                         // stops 6 m before the stop line: in the zone, not at the booth
	Go(C, T, &W, 15.0, Ev);
	HTS_CHECK(W.Payments == 0 && C.PhaseOf(3) == Controller::Phase::Waiting && C.ArmDeg(3) == 0.0);
	T.Cmd = 1.0; Go(C, T, &W, 5.0, Ev);                                        // creeps up to the booth
	T.Cmd = 0.0; Go(C, T, &W, 3.0, Ev);
	HTS_CHECK(W.Payments == 1);
}

HTS_TEST(toll_rolling_through_the_window_without_standing_does_not_pay)
{
	const Plaza P = MakePlaza();
	Controller C(P, DefaultFees());
	Purse W; W.Money = 1000;
	std::vector<Event> Ev;
	Truck T; T.Lane = 3; T.FrontS = -3.0; T.Cmd = 0.8; T.Speed = 0.8;          // 3 km/h crawl towards the arm
	Go(C, T, &W, 3.0, Ev);
	HTS_CHECK(W.Payments == 0);                                               // above the standing speed the whole way
}

HTS_TEST(toll_reversing_in_from_the_exit_is_blocked_and_never_pays)
{
	const Plaza P = MakePlaza();
	Controller C(P, DefaultFees());
	Purse W; W.Money = 1000;
	std::vector<Event> Ev;
	Truck T; T.Lane = 3; T.FrontS = 40.0; T.Cmd = -4.0;                        // front 40 m past the arm, reversing towards it
	Go(C, T, &W, 25.0, Ev);
	HTS_CHECK(T.FrontS - T.Length >= P.Lanes[3].ArmS + 0.09);                  // the rear stopped at the closed arm
	HTS_CHECK(W.Payments == 0 && Count(Ev, Event::Kind::Paid) == 0 && C.ArmDeg(3) == 0.0);
}

HTS_TEST(toll_a_truck_against_the_lane_direction_never_lifts_the_arm)
{
	const Plaza P = MakePlaza();
	Controller C(P, DefaultFees());
	Purse W; W.Money = 1000;
	std::vector<Event> Ev;
	// lane 3 serves the heading; a vehicle that points against it (a u-turn, a wrong-way entry) lies with its rear towards the booth
	std::vector<Vehicle> Vs(1);
	LaneToWorld(P, 3, -10.0, 0.0, Vs[0].Fx, Vs[0].Fy);                         // its front 10 m before the arm, its rear at the booth: 12 m long, pointing against the lane
	LaneToWorld(P, 3, 2.0, 0.0, Vs[0].Rx, Vs[0].Ry);
	Vs[0].Id = 9;
	for (int I = 0; I < 600; ++I) C.Update(Dt, Vs, &W, 8.0, Ev);
	HTS_CHECK(W.Payments == 0 && C.ArmDeg(3) == 0.0 && Count(Ev, Event::Kind::Prompt) == 0);
}

HTS_TEST(toll_the_arm_never_comes_down_on_a_vehicle)
{
	const Plaza P = MakePlaza();
	Controller C(P, DefaultFees());
	Purse W; W.Money = 1000;
	std::vector<Event> Ev;
	Truck T; T.Lane = 3;
	DriveToStop(C, T, &W, P.Lanes[3].ArmS - 0.6, Ev);
	Go(C, T, &W, 3.0, Ev);                                                    // paid, arm up
	T.Cmd = 3.0;                                                              // creeps so that it is under the arm ...
	for (int I = 0; I < 60 * 2; ++I) Go(C, T, &W, Dt, Ev);
	T.Cmd = 0.0; T.Speed = 0.0;
	T.FrontS = P.Lanes[3].ArmS + 4.0;                                         // ... and stalls with the arm line inside its length
	Go(C, T, &W, 40.0, Ev);
	HTS_CHECK_MSG(C.ArmDeg(3) == 85.0, "the arm stays up over a stalled vehicle: " + std::to_string(C.ArmDeg(3)));
	T.Cmd = 6.0;
	Go(C, T, &W, 15.0, Ev);
	HTS_CHECK(C.ArmDeg(3) == 0.0);                                            // closes once it has gone
}

HTS_TEST(toll_free_drive_without_an_account_passes_without_a_charge)
{
	const Plaza P = MakePlaza();
	Controller C(P, DefaultFees());
	std::vector<Event> Ev;
	Truck T; T.Lane = 3;
	DriveToStop(C, T, nullptr, P.Lanes[3].ArmS - 0.6, Ev);
	Go(C, T, nullptr, 3.0, Ev);
	HTS_CHECK(Count(Ev, Event::Kind::FreePass) == 1 && Count(Ev, Event::Kind::Paid) == 0 && C.ArmDeg(3) == 85.0);
	Controller C2(P, DefaultFees());
	Purse None; None.bAccount = false; None.Money = 1000;
	Truck T2; T2.Lane = 3;
	std::vector<Event> Ev2;
	DriveToStop(C2, T2, &None, P.Lanes[3].ArmS - 0.6, Ev2);
	Go(C2, T2, &None, 3.0, Ev2);
	HTS_CHECK(Count(Ev2, Event::Kind::FreePass) == 1 && None.Money == 1000.0);
}

HTS_TEST(toll_hostile_inputs_do_nothing_and_do_not_crash)
{
	const Plaza P = MakePlaza();
	Controller C(P, DefaultFees());
	Purse W; W.Money = 1000;
	std::vector<Event> Ev;
	std::vector<Vehicle> Vs(4);
	Vs[0].Fx = NaN; Vs[1].Ry = std::numeric_limits<double>::infinity(); Vs[2].SpeedMps = NaN; Vs[3].HalfWidth = NaN;
	C.Update(Dt, Vs, &W, 8.0, Ev);
	C.Update(NaN, Vs, &W, 8.0, Ev);
	C.Update(-1.0, Vs, &W, 8.0, Ev);
	C.Update(0.0, Vs, &W, 8.0, Ev);
	C.Update(1e30, Vs, &W, 8.0, Ev);                                          // a game stall: capped, no hang
	C.Update(Dt, std::vector<Vehicle>(), nullptr, NaN, Ev);
	HTS_CHECK(Ev.empty() && W.Payments == 0);
	HTS_CHECK(C.ArmDeg(-1) == 0.0 && C.ArmDeg(99) == 0.0 && C.PhaseOf(99) == Controller::Phase::Idle);
	Plaza Empty = P; Empty.Lanes.clear(); Empty.Barriers.clear();
	Controller C0(Empty, DefaultFees());
	C0.Update(Dt, Vs, &W, 8.0, Ev);
	HTS_CHECK(!C0.AnyActive());
	Truck T; T.Lane = 3;
	DriveToStop(C, T, &W, P.Lanes[3].ArmS - 0.6, Ev, NaN);                    // an unusable clock must not give a free or a doubled fee
	Go(C, T, &W, 3.0, Ev, NaN);
	HTS_CHECK(W.Payments == 1 && W.Paid == 330.0);
}

HTS_TEST(toll_result_does_not_depend_on_the_frame_rate)
{
	const Plaza P = MakePlaza();
	double Money[3] = { 0, 0, 0 };
	int I = 0;
	for (const double Frame : { 1.0 / 144.0, 1.0 / 30.0, 0.35 })
	{
		Controller C(P, DefaultFees());
		Purse W; W.Money = 1000;
		std::vector<Event> Ev;
		Truck T; T.Lane = 1; T.FrontS = -50.0;
		for (double Time = 0; Time < 45.0; Time += Frame)
		{
			const double Left = P.Lanes[1].ArmS - 0.6 - T.FrontS;
			T.Cmd = W.Payments ? 6.0 : (Left > 0.3 ? std::min(8.0, std::sqrt(2.0 * T.Brake * Left)) : 0.0);
			std::vector<Truck> One{ T };
			Run(C, One, &W, Frame, Ev, 8.0, Frame);
			T = One[0];
		}
		Money[I++] = W.Money;
		HTS_CHECK(W.Payments == 1 && C.PhaseOf(1) == Controller::Phase::Idle);
	}
	HTS_CHECK(Money[0] == Money[1] && Money[1] == Money[2]);
}

HTS_TEST(toll_lanes_are_independent)
{
	const Plaza P = MakePlaza();
	Controller C(P, DefaultFees());
	Purse W; W.Money = 5000;
	std::vector<Event> Ev;
	std::vector<Truck> V(2);
	V[0].Id = 1; V[0].Lane = 3; V[0].FrontS = -20.0;
	V[1].Id = 2; V[1].Lane = 2; V[1].FrontS = -20.0;
	for (double Time = 0; Time < 16.0; Time += Dt)
	{
		for (Truck& T : V) { const double Left = P.Lanes[static_cast<size_t>(T.Lane)].ArmS - 0.6 - T.FrontS; T.Cmd = Left > 0.3 ? std::min(8.0, std::sqrt(2.0 * T.Brake * Left)) : 0.0; }
		Run(C, V, &W, Dt, Ev);
	}
	HTS_CHECK(W.Payments == 2 && C.ArmDeg(3) == 85.0 && C.ArmDeg(2) == 85.0 && C.ArmDeg(0) == 0.0 && C.ArmDeg(1) == 0.0);
}

HTS_TEST(toll_the_arm_stops_closing_when_a_vehicle_is_under_it)
{
	const Plaza P = MakePlaza();
	Controller C(P, DefaultFees());
	Purse W; W.Money = 5000;
	std::vector<Event> Ev;
	Truck A; A.Id = 1; A.Lane = 3;
	DriveToStop(C, A, &W, P.Lanes[3].ArmS - 0.6, Ev);
	Go(C, A, &W, 3.0, Ev);                                                     // paid, arm up
	A.Cmd = 8.0;
	for (double Time = 0; Time < 20.0 && !(C.PhaseOf(3) == Controller::Phase::Idle && C.ArmDeg(3) < 80.0); Time += Dt) Go(C, A, &W, Dt, Ev);
	HTS_REQUIRE(C.PhaseOf(3) == Controller::Phase::Idle && C.ArmDeg(3) < 80.0 && C.ArmDeg(3) > 20.0);   // the arm is coming down behind the first truck
	const double Before = C.ArmDeg(3);
	std::vector<Truck> V{ A };
	Truck B; B.Id = 2; B.Lane = 3; B.FrontS = P.Lanes[3].ArmS + 0.5; B.Length = 6.0;      // another vehicle stands where the arm swings
	V.push_back(B);
	for (double Time = 0; Time < 0.8; Time += Dt)
	{
		V[1].Cmd = 0.0; V[1].Speed = 0.0; V[1].FrontS = B.FrontS;                           // it holds its place
		Run(C, V, &W, Dt, Ev);
		HTS_CHECK_MSG(C.ArmDeg(3) >= Before - 1e-9, "the arm came down onto a vehicle: " + std::to_string(C.ArmDeg(3)));
	}
}

// 7 Dec 2026: traffic pays nothing. A free vehicle lifts the arm as it comes up, rolls through without standing, and the driver's HUD hears nothing about it.
HTS_TEST(toll_a_free_vehicle_rolls_through_without_paying_or_prompting)
{
	const Plaza P = MakePlaza();
	Controller C(P, DefaultFees());
	Purse W; W.Money = 1000;
	std::vector<Event> Ev;
	Truck T; T.Lane = 3; T.FrontS = -60.0; T.bFree = true; T.Cmd = 3.0;
	Go(C, T, &W, 40.0, Ev);                                                    // 3 m/s all the way: it is never held by the arm
	HTS_CHECK_MSG(T.FrontS > P.Lanes[3].ArmS + 30.0, std::to_string(T.FrontS));
	HTS_CHECK(W.Payments == 0 && W.Money == 1000.0);
	HTS_CHECK(Count(Ev, Event::Kind::Prompt) == 0 && Count(Ev, Event::Kind::Paid) == 0 && Count(Ev, Event::Kind::FreePass) == 0 && Count(Ev, Event::Kind::Left) == 0);
	HTS_CHECK(Count(Ev, Event::Kind::ArmOpening) == 1 && Count(Ev, Event::Kind::ArmClosing) == 1);
	HTS_CHECK(C.PhaseOf(3) == Controller::Phase::Idle && C.ArmDeg(3) == 0.0);
}

HTS_TEST(toll_the_player_behind_a_free_vehicle_still_has_to_pay)
{
	const Plaza P = MakePlaza();
	Controller C(P, DefaultFees());
	Purse W; W.Money = 1000;
	std::vector<Event> Ev;
	Truck A; A.Id = 7; A.Lane = 3; A.FrontS = -12.0; A.Length = 4.0; A.bFree = true; A.Cmd = 3.0;
	Truck B; B.Id = 8; B.Lane = 3; B.FrontS = -30.0; B.Length = 8.0; B.Cmd = 3.0;
	std::vector<Truck> V{ A, B };
	for (double Time = 0; Time < 30.0; Time += Dt) Run(C, V, &W, Dt, Ev);
	HTS_CHECK_MSG(V[0].FrontS > 20.0, "free vehicle through");
	// the arm dropped behind the free vehicle: the player ran against it, stood a second and paid for himself, once
	HTS_CHECK(W.Payments == 1 && Count(Ev, Event::Kind::Paid) == 1 && Count(Ev, Event::Kind::Prompt) == 1);
	HTS_CHECK(Count(Ev, Event::Kind::ArmOpening) == 2);
	HTS_CHECK_MSG(V[1].FrontS > 20.0, std::to_string(V[1].FrontS));
}
