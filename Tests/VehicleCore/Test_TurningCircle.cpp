// The Tahr's low-speed turning (the head for the producer, 2026-10-28: "check the low-speed hairpin ability ... the road session will use them to widen hairpins"): the whole lock at a walking pace on
// the flat, measured on the simulated truck (tyres, the tandem's scrub), against the steering geometry and the maker's turning circle. Body box of the Yak flatbed mesh (the footprint the autopilot uses:
// 4.7 m ahead of the origin, 4.9 m behind, 2.5 m wide); the rear duals stand 1.37 m out from the centre line, past the body.
// BharatBenz 2828C brochure (claude_temp/out/sources_fleet.md, S18): "TCD* 15.5m" for the 4275 mm wheelbase, "19m" for 4875 mm; the Yak mesh has 4.92 m from the front axle to the first rear axle.
#include "HtsTest.h"
#include "Harness.h"

#include <array>

using namespace HtsVeh;

#define HTS_TBAND(Label, Value, Lo, Hi) \
	do { const double V_ = (Value); std::printf("    %-66s %8.2f   band %.2f .. %.2f%s\n", Label, V_, static_cast<double>(Lo), static_cast<double>(Hi), (V_ >= (Lo) && V_ <= (Hi)) ? "" : "   <== OUT"); \
		HTS_CHECK_MSG(V_ >= (Lo) && V_ <= (Hi), std::string(Label) + " = " + HtsTest::Show(V_)); } while (false)

namespace
{
	constexpr double BodyFront = 4.7, BodyRear = 4.9, BodyHalfW = 1.25;

	V3 At(const Rig& R, double X, double Y) { return R.B.Origin + R.B.R.Fwd * X + R.B.R.Right * Y; }

	struct Circle { double OuterTyre = 0.0, FrontCorner = 0.0, RearCorner = 0.0, Inner = 1e9; };

	/** Full right lock at about Kmh on the flat for two laps: the largest and smallest distances of the truck's points from the circle's centre (the middle of the tandem's path). */
	Circle FullLock(double CargoT, double Kmh)
	{
		Terrain G = FlatGround();
		Rig R;
		InitGameTahr(R, G, CargoT);
		R.In.Steer = 1.0;
		const Spec& S = R.S;
		const double TandemX = 0.5 * (S.Axles[1].X + S.Axles[2].X);
		const double DualOut = S.Axles[1].HalfTrack + 0.5 * S.Axles[1].TyreWidth, FrontOut = S.Axles[0].HalfTrack + 0.5 * S.Axles[0].TyreWidth;
		std::vector<V3> Tandem;
		std::vector<std::array<V3, 4>> Pts;
		for (int I = 0; I < 120 * 60; ++I)
		{
			R.In.Throttle = Clamp(0.3 + 0.4 * (Kmh / 3.6 - R.SpeedMs()), 0.0, 1.0);
			R.In.Brake = R.SpeedMs() > Kmh / 3.6 + 0.5 ? 0.3 : 0.0;
			R.Step();
			if (R.Time < 15.0) continue;
			Tandem.push_back(At(R, TandemX, 0.0));
			// a right turn: the outside is the left (-Right), the inside the right
			Pts.push_back({ At(R, S.Axles[0].X, -FrontOut), At(R, BodyFront, -BodyHalfW), At(R, -BodyRear, -BodyHalfW), At(R, TandemX, std::max(DualOut, BodyHalfW)) });
		}
		double MinX = 1e9, MaxX = -1e9, MinY = 1e9, MaxY = -1e9;
		for (const V3& P : Tandem) { MinX = std::min(MinX, P.X); MaxX = std::max(MaxX, P.X); MinY = std::min(MinY, P.Y); MaxY = std::max(MaxY, P.Y); }
		const double Cx = 0.5 * (MinX + MaxX), Cy = 0.5 * (MinY + MaxY);
		Circle C;
		for (const auto& P : Pts)
		{
			auto D = [&](const V3& Q) { return std::hypot(Q.X - Cx, Q.Y - Cy); };
			C.OuterTyre = std::max(C.OuterTyre, D(P[0])); C.FrontCorner = std::max(C.FrontCorner, D(P[1])); C.RearCorner = std::max(C.RearCorner, D(P[2])); C.Inner = std::min(C.Inner, D(P[3]));
		}
		return C;
	}
}

HTS_TEST(Turning_Tahr_Hairpin_Geometry_At_Full_Lock)
{
	const Spec S = MakeTahrSpec(true);
	// the steering geometry (Ackermann on the tandem's middle, no scrub): the lock is the centre angle of the front axle
	const double L = S.SteerWheelbase, Lock = Deg2Rad(S.Axles[0].MaxSteerDeg);
	const double Rr = L / std::tan(Lock);                                                          // the tandem's middle
	const double FrontOut = S.Axles[0].HalfTrack + 0.5 * S.Axles[0].TyreWidth, DualOut = S.Axles[1].HalfTrack + 0.5 * S.Axles[1].TyreWidth;
	const double GeoTyre = std::hypot(Rr + FrontOut, L);
	const double TandemX = 0.5 * (S.Axles[1].X + S.Axles[2].X);
	const double GeoFront = std::hypot(Rr + BodyHalfW, BodyFront - TandemX), GeoRear = std::hypot(Rr + BodyHalfW, -BodyRear - TandemX);
	const double GeoInner = Rr - std::max(DualOut, BodyHalfW);
	std::printf("    Tahr: front axle to the tandem's middle %.2f m, to the first rear axle %.2f m; lock %.0f deg (inner front wheel %.1f deg, outer %.1f deg)\n", L, S.Axles[0].X - S.Axles[1].X,
		S.Axles[0].MaxSteerDeg, Rad2Deg(std::atan(L / (Rr - S.Axles[0].HalfTrack))), Rad2Deg(std::atan(L / (Rr + S.Axles[0].HalfTrack))));
	std::printf("    geometry: tandem middle on R %.2f m; kerb-to-kerb circle %.1f m, wall-to-wall %.1f m, inner edge R %.2f m, swept width %.2f m, rear corner R %.2f m (tail out %.2f m)\n", Rr, 2.0 * GeoTyre,
		2.0 * GeoFront, GeoInner, GeoFront - GeoInner, GeoRear, GeoRear - (Rr + BodyHalfW));
	for (const double Cargo : { 0.0, TahrCargoT })
	{
		const Circle C = FullLock(Cargo, 5.0);
		std::printf("    simulated %.1f t at 5 km/h: kerb-to-kerb %.1f m, wall-to-wall %.1f m, inner edge R %.2f m, swept width %.2f m, rear corner R %.2f m\n", TahrKerbT + Cargo, 2.0 * C.OuterTyre,
			2.0 * C.FrontCorner, C.Inner, C.FrontCorner - C.Inner, C.RearCorner);
		HTS_TBAND("kerb-to-kerb turning circle (m): the 2828C 4875 mm build's 19", 2.0 * C.OuterTyre, 16.5, 20.5);
		HTS_CHECK_NEAR(C.OuterTyre, GeoTyre, (Cargo > 0.0 ? 0.12 : 0.08) * GeoTyre);          // the tandem's scrub and the tyres' slip under load widen it (laden 9 %)
		HTS_CHECK(C.FrontCorner > C.OuterTyre && C.Inner > 2.0 && C.Inner < C.OuterTyre);
	}
}

// the tail swing: from straight ahead at a walking pace, the whole lock at once; the rear corner on the outside swings out of the line the body drove on
HTS_TEST(Turning_Tahr_Tail_Swing)
{
	Terrain G = FlatGround();
	Rig R;
	InitGameTahr(R, G, 0.0);
	R.In.Throttle = 0.3;
	for (int I = 0; I < 120 * 8; ++I) { R.In.Throttle = Clamp(0.3 + 0.4 * (5.0 / 3.6 - R.SpeedMs()), 0.0, 1.0); R.Step(); }
	const V3 Start = R.B.Origin, Fwd0 = R.B.R.Fwd, Right0 = R.B.R.Right;
	const V3 Corner0 = At(R, -BodyRear, -BodyHalfW);
	const double Line = Dot(Corner0 - Start, Right0);                                        // the left side's line
	double Out = 0.0;
	R.In.Steer = 1.0;
	for (int I = 0; I < 120 * 6; ++I)
	{
		R.In.Throttle = Clamp(0.3 + 0.4 * (5.0 / 3.6 - R.SpeedMs()), 0.0, 1.0);
		R.Step();
		const V3 C = At(R, -BodyRear, -BodyHalfW);
		if (Dot(C - Start, Fwd0) < Dot(Corner0 - Start, Fwd0) + 12.0) Out = std::max(Out, Line - Dot(C - Start, Right0));      // to the left of the line it drove on, before it has turned away
	}
	std::printf("    tail swing at the whole lock from 5 km/h: the left rear corner %.2f m outside its line\n", Out);
	HTS_TBAND("tail swing (m): rear overhang 2.64 m behind the tandem", Out, 0.2, 0.8);
}
