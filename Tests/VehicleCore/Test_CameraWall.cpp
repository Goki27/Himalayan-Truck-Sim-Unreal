// The wall response of the chase camera (Vehicle/Core/HtsVehView.h, CamGuard::ResolveWall and friends). QA 2026-10-27 at the toll plaza: a wall near the truck pulled the camera "toward the pivot, min 3 m",
// and the pivot is the middle of a 12 m truck: the camera sat INSIDE the cargo box (full-screen planks), and the logged pull-in (22 m) was longer than the 16 m arm.
// Rules (the head's): (1) never closer to the pivot than half the vehicle length + 1.5 m; (2) a wall that still blocks: raise the camera (higher pitch, up to 25 m high), or when that is blocked
// too, fall back to the cab view for as long as it lasts, blended; (3) the pull-in is never longer than the arm; (4) poles and overhead things the line passes under are not walls.
// Plain C++: the world is a fake (a wall plane at a horizontal distance with a height).
#include "HtsTest.h"
#include "Vehicle/Core/HtsVehView.h"

#include <cmath>
#include <functional>

using namespace HtsVeh;

namespace
{
	const double kPi = 3.14159265358979323846;
	const double Nan = std::nan("");

	/** A fake world: a wall plane WallX m behind the pivot (horizontal), HeightM high over the pivot (a huge height = a wall that never ends). The line from the pivot at elevation E and length Len hits it when it
	 *  reaches the plane below the wall's top: the distance along the line, or -1. A sphere radius is not modelled (the margin covers it). */
	std::function<double(double, double)> WallWorld(double WallX, double HeightM)
	{
		return [=](double ElevDeg, double LenM)
		{
			const double E = ElevDeg * kPi / 180.0;
			const double C = std::cos(E);
			if (C < 1e-9) return -1.0;
			const double D = WallX / C;
			if (D > LenM) return -1.0;
			return D * std::sin(E) <= HeightM ? D : -1.0;
		};
	}

	/** Where the camera ends up in the fake world, as (length, elevation): the base camera with the result applied. */
	double FinalLen(double Full, const WallResult& R) { return Full - R.PullM; }
	double FinalElev(double Base, const WallResult& R) { return Base + R.RaiseDeg; }
}

HTS_TEST(CamWall_Min_Distance_Is_Half_The_Vehicle_Plus_One_And_A_Half)
{
	HTS_CHECK_NEAR(MinChaseDistM(-6.0, 6.0, 16.0), 7.5, 1e-12);                 // the head's 12 m truck
	HTS_CHECK_NEAR(MinChaseDistM(-2.0, 10.0, 24.0), 11.5, 1e-12);               // the origin is not the middle: the far end counts
	HTS_CHECK_NEAR(MinChaseDistM(-1.0, 1.0, 16.0), CamGuard::MinArmLenM, 1e-12);          // a tiny vehicle: the old minimum
	HTS_CHECK_NEAR(MinChaseDistM(-12.0, 12.0, 16.0), 0.8 * 16.0, 1e-12);        // a long artic on a short arm: never more than 80 % of the arm, so that a wall can still be answered
	HTS_CHECK_NEAR(MinChaseDistM(Nan, 6.0, 16.0), CamGuard::MinArmLenM, 1e-12);
	HTS_CHECK_NEAR(MinChaseDistM(-6.0, 6.0, Nan), 7.5, 1e-12);
	HTS_CHECK_NEAR(MinChaseDistM(-6.0, 6.0, 2.0), 7.5 < 0.8 * 2.0 ? 7.5 : CamGuard::MinArmLenM, 1e-12);   // an arm shorter than the minimum: nothing to pull
}

HTS_TEST(CamWall_No_Wall_Or_A_Far_Wall_Changes_Nothing)
{
	const WallResult N = ResolveWall(16.0, 7.5, 6.0, [](double, double) { return -1.0; });
	HTS_CHECK(N.PullM == 0.0 && N.RaiseDeg == 0.0 && !N.bBlocked);
	const WallResult Far = ResolveWall(16.0, 7.5, 6.0, WallWorld(30.0, 1e9));       // beyond the arm: the sweep does not reach it
	HTS_CHECK(Far.PullM == 0.0 && Far.RaiseDeg == 0.0 && !Far.bBlocked);
	const WallResult Own = ResolveWall(16.0, 7.5, 6.0, [](double, double) { return 0.6; });      // within a metre of the pivot: the vehicle's own body
	HTS_CHECK(Own.PullM == 0.0 && Own.RaiseDeg == 0.0 && !Own.bBlocked);
	const WallResult Bad = ResolveWall(16.0, 7.5, 6.0, [](double, double) { return Nan; });
	HTS_CHECK(Bad.PullM == 0.0 && Bad.RaiseDeg == 0.0 && !Bad.bBlocked);
}

HTS_TEST(CamWall_A_Wall_Far_Enough_Pulls_The_Camera_In_As_Before)
{
	const WallResult R = ResolveWall(16.0, 7.5, 6.0, [](double, double) { return 14.0; });
	HTS_CHECK_NEAR(R.PullM, 16.0 - (14.0 - CamGuard::SweepMarginM), 1e-9);
	HTS_CHECK(R.RaiseDeg == 0.0 && !R.bBlocked);
	const WallResult Edge = ResolveWall(16.0, 7.5, 6.0, [](double, double) { return 7.8; });       // allowed 7.5 = exactly the minimum
	HTS_CHECK_NEAR(Edge.PullM, 16.0 - 7.5, 1e-9);
	HTS_CHECK(Edge.RaiseDeg == 0.0 && !Edge.bBlocked);
}

HTS_TEST(CamWall_A_Wall_At_Two_Metres_With_A_Twelve_Metre_Truck_Is_Answered_By_Raising_Or_The_Cab)
{
	const double Min = MinChaseDistM(-6.0, 6.0, 16.0);
	// a low wall (a booth island, 3 m): the camera goes over it
	const auto Low = WallWorld(2.0, 3.0);
	const WallResult R = ResolveWall(16.0, Min, 6.0, Low);
	HTS_CHECK(!R.bBlocked);
	HTS_CHECK(R.RaiseDeg > 10.0);
	HTS_CHECK(FinalLen(16.0, R) >= Min - 1e-9);                                    // at least 7.5 m from the pivot
	HTS_CHECK(R.PullM <= 16.0 - Min + 1e-9);
	HTS_CHECK(Low(FinalElev(6.0, R), FinalLen(16.0, R)) < 0.0 || Low(FinalElev(6.0, R), FinalLen(16.0, R)) - CamGuard::SweepMarginM >= FinalLen(16.0, R));     // and it sees the truck, not the wall
	// a wall that never ends: no raise helps; the cab view takes over
	const WallResult Hi = ResolveWall(16.0, Min, 6.0, WallWorld(2.0, 1e9));
	HTS_CHECK(Hi.bBlocked);
	HTS_CHECK(FinalLen(16.0, Hi) >= Min - 1e-9);                                    // and the blend source is still never in the cargo
}

HTS_TEST(CamWall_Raise_Is_Capped_At_Twenty_Five_Metres_Of_Height)
{
	const WallResult R = ResolveWall(40.0, 7.5, 6.0, WallWorld(2.0, 3.0));
	HTS_CHECK(!R.bBlocked);
	HTS_CHECK(FinalLen(40.0, R) * std::sin(FinalElev(6.0, R) * kPi / 180.0) <= CamGuard::MaxCameraHeightM + 1e-9);
}

HTS_TEST(CamWall_Property_The_Camera_Is_Never_Inside_The_Vehicle_Or_Longer_Than_The_Arm)
{
	// every wall distance and height, every arm and base pitch: the answer keeps the minimum, never pulls more than the arm minus the minimum, stays under 25 m, and a non-blocked answer clears the wall
	int Cases = 0;
	for (double Full : { 6.0, 9.0, 16.0, 24.0, 40.0 })
		for (double Base : { 0.0, 6.0, 20.0, 45.0 })
			for (double WallX : { 0.5, 1.2, 2.0, 3.5, 6.0, 9.0, 14.0, 20.0, 35.0 })
				for (double H : { 0.5, 2.0, 3.0, 5.0, 9.0, 15.0, 1e9 })
				{
					const double Min = MinChaseDistM(-6.0, 6.0, Full);
					const auto W = WallWorld(WallX, H);
					const WallResult R = ResolveWall(Full, Min, Base, W);
					++Cases;
					HTS_CHECK(std::isfinite(R.PullM) && std::isfinite(R.RaiseDeg));
					HTS_CHECK(R.PullM >= 0.0 && R.RaiseDeg >= 0.0 && R.RaiseDeg <= 85.0 - Base + 1e-9 + (Base > 85.0 ? Base : 0.0));
					if (Full > Min) HTS_CHECK(FinalLen(Full, R) >= Min - 1e-9);
					HTS_CHECK(R.PullM <= Full + 1e-9);
					HTS_CHECK(FinalLen(Full, R) * std::sin(FinalElev(Base, R) * kPi / 180.0) <= CamGuard::MaxCameraHeightM + 1e-9 || R.RaiseDeg == 0.0);
					if (!R.bBlocked && Full > Min && WallX > CamGuard::OwnBodyM)
					{
						const double L = FinalLen(Full, R), E = FinalElev(Base, R);
						const double Hit = W(E, L);
						HTS_CHECK(Hit < 0.0 || Hit - CamGuard::SweepMarginM >= L - 1e-6);      // the final camera is not behind a wall
					}
				}
	HTS_CHECK(Cases > 1000);
}

HTS_TEST(CamWall_Poles_And_Skimmed_Overheads_Are_Not_Walls)
{
	// a pole: the sweep hits it, the two probes a little to the sides miss
	HTS_CHECK(IsThinHit(9.0, -1.0, -1.0));
	HTS_CHECK(IsThinHit(9.0, 14.0, 20.0));            // the sides see something far behind: still a thin thing
	// a wall: both probes hit at about the same distance; the end of a wall: one does
	HTS_CHECK(!IsThinHit(9.0, 9.2, 8.9));
	HTS_CHECK(!IsThinHit(9.0, 9.4, -1.0));
	HTS_CHECK(!IsThinHit(9.0, -1.0, 8.0));
	HTS_CHECK(!IsThinHit(Nan, 9.0, 9.0));
	HTS_CHECK(!IsThinHit(9.0, Nan, Nan));
	// a canopy or gantry above the line: the sphere skims its underside (normal down, contact above the line)
	HTS_CHECK(IsOverheadSkim(5.2, 5.0, -1.0));
	HTS_CHECK(IsOverheadSkim(5.2, 5.0, -0.6));
	HTS_CHECK(!IsOverheadSkim(5.0, 5.0, 0.0));         // a vertical wall hit on the line
	HTS_CHECK(!IsOverheadSkim(4.0, 5.0, -1.0));        // a ceiling that the line itself has run into (a low tunnel roof under the camera line)
	HTS_CHECK(!IsOverheadSkim(5.2, 5.0, 0.2));         // a side of a box, not an underside
	HTS_CHECK(!IsOverheadSkim(Nan, 5.0, -1.0));
	HTS_CHECK(!IsOverheadSkim(5.2, 5.0, Nan));
}

HTS_TEST(CamWall_Fallback_To_The_Cab_Blends_Holds_And_Does_Not_Flicker)
{
	WallFallback F;
	HTS_CHECK_NEAR(F.Update(false, 0.016), 0.0, 1e-12);
	double W = 0.0;
	for (int I = 0; I < 30; ++I) W = F.Update(true, 0.01);                          // 0.3 s blocked
	HTS_CHECK_NEAR(W, 1.0, 1e-9);
	HTS_CHECK(F.Update(true, 0.01) == 1.0);
	// the wall goes: the cab holds for the hold time, then the chase view blends back
	W = F.Update(false, 0.25);
	HTS_CHECK_NEAR(W, 1.0, 1e-12);
	W = F.Update(false, 0.25);
	HTS_CHECK_NEAR(W, 1.0, 1e-12);                                                  // 0.5 s: the hold is over, now it falls
	for (int I = 0; I < 40; ++I) W = F.Update(false, 0.01);
	HTS_CHECK_NEAR(W, 0.0, 1e-9);
	// a wall that flickers (blocked one frame in ten at 60 Hz) keeps the cab, it does not flip every frame
	WallFallback G;
	for (int I = 0; I < 30; ++I) G.Update(true, 0.01);
	double Min = 1.0;
	for (int I = 0; I < 200; ++I) Min = std::fmin(Min, G.Update(I % 10 == 0, 1.0 / 60.0));
	HTS_CHECK(Min > 0.999);
	// weights stay in 0..1 and bad frame times change nothing
	WallFallback H;
	HTS_CHECK(H.Update(true, Nan) == 0.0);
	HTS_CHECK(H.Update(true, -1.0) == 0.0);
	HTS_CHECK(H.Update(true, 100.0) <= 1.0);
}

HTS_TEST(CamWall_Position_Keeps_The_Length_Raises_The_Pitch_And_Caps_A_Lagging_Camera_To_The_Arm)
{
	const Vec3 Pivot{ 10.0, 20.0, 1.3 };
	const Vec3 Cam{ Pivot.X - 16.0 * std::cos(6.0 * kPi / 180.0), Pivot.Y, Pivot.Z + 16.0 * std::sin(6.0 * kPi / 180.0) };      // the arm: 16 m behind, 6 degrees up
	const Vec3 Same = WallPosition(Pivot, Cam, 0.0, 0.0, 16.0);
	HTS_CHECK(Same.X == Cam.X && Same.Y == Cam.Y && Same.Z == Cam.Z);          // nothing asked: not even the arm cap touches it
	// pulled by 4 m: 12 m (about) from the pivot, same direction
	const Vec3 P = WallPosition(Pivot, Cam, 4.0, 0.0, 16.0);
	HTS_CHECK_NEAR(std::sqrt((P.X - Pivot.X) * (P.X - Pivot.X) + (P.Y - Pivot.Y) * (P.Y - Pivot.Y) + (P.Z - Pivot.Z) * (P.Z - Pivot.Z)), 12.0, 1e-9);
	HTS_CHECK(P.Y == Pivot.Y);
	// raised by 30 degrees: the same length, higher, the same side
	const Vec3 U = WallPosition(Pivot, Cam, 0.0, 30.0, 16.0);
	HTS_CHECK(U.Z - Pivot.Z > 7.0 && U.X < Pivot.X && U.Y == Pivot.Y);
	// a camera that lags 22 m behind: the arm (16 m) is the cap of the length, the pull comes from there
	const Vec3 Lag{ Pivot.X - 22.0, Pivot.Y, Pivot.Z };
	const Vec3 L = WallPosition(Pivot, Lag, 3.0, 0.0, 16.0);
	HTS_CHECK_NEAR(Pivot.X - L.X, 13.0, 1e-9);
	// never closer than 0.4 m, bad numbers return the camera untouched
	const Vec3 Close = WallPosition(Pivot, Cam, 99.0, 0.0, 16.0);
	HTS_CHECK(std::sqrt((Close.X - Pivot.X) * (Close.X - Pivot.X) + (Close.Z - Pivot.Z) * (Close.Z - Pivot.Z)) >= 0.399);
	const Vec3 B = WallPosition(Pivot, Cam, Nan, 0.0, 16.0);
	HTS_CHECK(B.X == Cam.X && B.Y == Cam.Y && B.Z == Cam.Z);
	const Vec3 B2 = WallPosition(Pivot, Cam, 1.0, Nan, 16.0);
	HTS_CHECK(B2.X == Cam.X || std::isfinite(B2.X));
	// a camera straight above the pivot has no heading: only the length changes
	const Vec3 Up = WallPosition(Pivot, Vec3{ Pivot.X, Pivot.Y, Pivot.Z + 10.0 }, 2.0, 30.0, 16.0);
	HTS_CHECK(std::isfinite(Up.X) && std::isfinite(Up.Z));
}

HTS_TEST(CamWall_Approaching_A_Wall_The_Camera_Slides_In_Then_Goes_Up_Once_And_Never_Enters_The_Truck)
{
	// the truck drives toward a 3 m wall behind it, in reverse: the wall distance from the pivot shrinks from 30 m to 1.5 m in 5 cm steps
	const double Min = MinChaseDistM(-6.0, 6.0, 16.0);
	int Jumps = 0;
	double PrevLen = 16.0, PrevRaise = 0.0;
	for (double X = 30.0; X >= 1.5; X -= 0.05)
	{
		const WallResult R = ResolveWall(16.0, Min, 6.0, WallWorld(X, 3.0));
		HTS_CHECK(!R.bBlocked);                                                   // a 3 m wall can always be looked over
		HTS_CHECK(FinalLen(16.0, R) >= Min - 1e-9);
		if (std::fabs(FinalLen(16.0, R) - PrevLen) > 1.0 || std::fabs(R.RaiseDeg - PrevRaise) > 5.0) ++Jumps;
		PrevLen = FinalLen(16.0, R); PrevRaise = R.RaiseDeg;
	}
	HTS_CHECK(Jumps <= 2);                                                        // the pitch changes once (the pull-in slid before that), not every frame
}

HTS_TEST(CamWall_A_Tunnel_Roof_And_Two_Walls_Never_Put_The_Camera_In_The_Truck)
{
	// a corridor: walls close on both sides do not matter to a camera straight behind; a roof 4.5 m up over the road blocks the raise and the answer is the cab view only when the wall behind is also near
	const double Min = MinChaseDistM(-6.0, 6.0, 16.0);
	auto Roofed = [](double WallX) { return [=](double ElevDeg, double LenM) { const double E = ElevDeg * kPi / 180.0; const double Rise = LenM * std::sin(E); if (Rise > 4.5) return 4.5 / std::sin(E); const double C = std::cos(E); if (WallX > 0 && C > 1e-9 && WallX / C <= LenM) return WallX / C; return -1.0; }; };
	const WallResult Free = ResolveWall(16.0, Min, 6.0, Roofed(0.0));             // the roof is 4.5 m up: a 16 m camera at 6 degrees is at 1.7 m, under it
	HTS_CHECK(Free.PullM == 0.0 && !Free.bBlocked);
	const WallResult Blocked = ResolveWall(16.0, Min, 6.0, Roofed(2.0));          // roof and a near wall: nothing clears
	HTS_CHECK(Blocked.bBlocked);
	HTS_CHECK(FinalLen(16.0, Blocked) >= Min - 1e-9);
}

HTS_TEST(CamWall_Toll_Plaza_And_Hairpin_Cases_From_The_Film_Logs)
{
	// KNOWN_ISSUES E2 / DEFECTS 24: at the toll plaza the logged pull-in was 22.26 m on a 16 m arm (the camera inside the cargo box, qa_toll/08.png). The cases below are that plaza (a 12 m truck, the origin 6.5 m
	// from its rear and 5.5 m from its front, the arm 16 m, canopy pillars and booths at 9, 6 and 3 m behind) and a hairpin (a retaining wall at 3 m, the road of the next leg at 20 m above)
	const double Full = 16.0, Min = MinChaseDistM(-6.5, 5.5, Full);
	HTS_CHECK_NEAR(Min, 8.0, 1e-9);                                                           // half of 13 m + 1.5 m
	for (double Pillar : { 14.0, 12.0, 10.0, 9.0, 8.6, 8.0, 6.0, 3.0, 1.5 })                   // a pillar (wide wall, tall) at this horizontal distance behind the pivot
		for (double Base : { 4.0, 6.0, 11.0 })
		{
			const WallResult R = ResolveWall(Full, Min, Base, WallWorld(Pillar, 9.0));
			const double L = FinalLen(Full, R);
			HTS_CHECK_MSG(L >= Min - 1e-9 && L <= Full + 1e-9, "plaza pillar at " + HtsTest::Show(Pillar) + " m, base pitch " + HtsTest::Show(Base) + ": camera at " + HtsTest::Show(L) + " m (min " + HtsTest::Show(Min) + ", arm 16)");
			HTS_CHECK(R.PullM <= Full - Min + 1e-9);                                           // never the 22 m of the film
			if (!R.bBlocked && Pillar >= 3.0)
			{
				const double Hit = WallWorld(Pillar, 9.0)(FinalElev(Base, R), L);
				HTS_CHECK(Hit < 0.0 || Hit - CamGuard::SweepMarginM >= L - 1e-6);              // and the camera is on the near side of the pillar
			}
		}
	// a pillar at 9 m: pulled in to just before it, still outside the truck (8 m)
	const WallResult P9 = ResolveWall(Full, Min, 6.0, WallWorld(9.0, 9.0));
	HTS_CHECK(!P9.bBlocked && P9.RaiseDeg == 0.0 && FinalLen(Full, P9) >= Min && FinalLen(Full, P9) < 9.0);
	// a pillar at 3 m (the camera cannot be both outside the truck and in front of it): up and over, or the cab view; never a camera in the cargo
	const WallResult P3 = ResolveWall(Full, Min, 6.0, WallWorld(3.0, 9.0));
	HTS_CHECK(P3.bBlocked || P3.RaiseDeg > 0.0);
	HTS_CHECK(FinalLen(Full, P3) >= Min - 1e-9);
	// the hairpin: a retaining wall 3 m behind, 6 m high, and the next leg's road 20 m behind at 12 m up
	auto Hairpin = [](double ElevDeg, double LenM)
	{
		const double A = WallWorld(3.0, 6.0)(ElevDeg, LenM), B = WallWorld(20.0, 12.0)(ElevDeg, LenM);
		return A >= 0.0 ? A : B;
	};
	for (double Base : { 0.0, 8.0, 25.0 })
	{
		const WallResult R = ResolveWall(Full, Min, Base, Hairpin);
		HTS_CHECK(FinalLen(Full, R) >= Min - 1e-9 && R.PullM <= Full - Min + 1e-9);
		HTS_CHECK(R.bBlocked || R.RaiseDeg > 0.0);                                             // a wall 3 m behind a 13 m truck cannot be answered by a pull-in alone
	}
	// the arm of the film was shorter than the lagging camera's distance (22 m): the position is capped by the arm, so the pull cannot make it longer
	const Vec3 Pivot{ 0.0, 0.0, 1.5 };
	const Vec3 Lag{ -22.26, 0.0, 1.5 };
	const Vec3 C = WallPosition(Pivot, Lag, 7.0, 0.0, 16.0);
	HTS_CHECK_NEAR(Pivot.X - C.X, 9.0, 1e-9);                                                 // 16 - 7, not 22.26 - 7 = 15.26
	HTS_CHECK(Pivot.X - C.X >= Min);
}
