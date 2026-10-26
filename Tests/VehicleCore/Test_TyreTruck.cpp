// The truck tyre against the TMeasy truck set of Project Chrono (GuessTruck80Par, a 315/80R22.5 class tyre; TRUCK_PHYSICS_REFERENCE.md, tyres): the peak friction falls with the load faster along the
// wheel (braking, traction: -13.6 % per doubling of the load) than across it (cornering: -4.3 %), so the limit is an ellipse, not a circle, once the load moves; the pneumatic trail is 0.04-0.08 m (the
// core had 0.10 and one load sensitivity of -10 % for both directions); the relaxation length is about one wheel radius at half load and grows with the load.
#include "HtsTest.h"
#include "Harness.h"

using namespace HtsVeh;

HTS_TEST(TyreTruck_Load_Sensitivity_By_Direction)
{
	const Spec S;
	const double Mu = 0.8, N0 = 30000.0;
	const double LongDouble = GripAtLoad(Mu, S.LoadSensitivityLong, 2.0 * N0, N0) / Mu, LatDouble = GripAtLoad(Mu, S.LoadSensitivity, 2.0 * N0, N0) / Mu;
	std::printf("    peak friction at twice the static load / at it: along %.3f, across %.3f (TMeasy truck: 0.864, 0.957)\n", LongDouble, LatDouble);
	HTS_CHECK(std::fabs(LongDouble - 0.864) < 0.01);
	HTS_CHECK(std::fabs(LatDouble - 0.957) < 0.01);
	HTS_CHECK(GripAtLoad(Mu, S.LoadSensitivity, N0, N0) == Mu);
	HTS_CHECK(GripAtLoad(Mu, S.LoadSensitivityLong, 0.0, N0) <= 1.3 * Mu);       // an unloaded tyre: bounded
	HTS_CHECK(GripAtLoad(Mu, S.LoadSensitivityLong, 100.0 * N0, N0) >= 0.5 * Mu);
}

HTS_TEST(TyreTruck_Friction_Ellipse)
{
	TyreParams P;
	const double Mx = 10000.0, My = 8000.0;
	const TyreForce Lo = EvalTyre(P, Mx, My, P.PeakSlipLong, 0.0), La = EvalTyre(P, Mx, My, 0.0, P.PeakSlipLat);
	HTS_CHECK(std::fabs(Lo.Fx - Mx) < 1.0);
	HTS_CHECK(std::fabs(-La.Fy - My) < 1.0);
	// combined: on the ellipse scaled by the curve
	for (const double Ang : { 0.3, 0.7, 1.1 })
	{
		const TyreForce C = EvalTyre(P, Mx, My, P.PeakSlipLong * std::cos(Ang), P.PeakSlipLat * std::sin(Ang));
		const double E = std::sqrt((C.Fx / Mx) * (C.Fx / Mx) + (C.Fy / My) * (C.Fy / My));
		HTS_CHECK(std::fabs(E - 1.0) < 1e-6);
	}
	// equal limits: the old circle
	const TyreForce Same = EvalTyre(P, 9000.0, 9000.0, 0.5 * P.PeakSlipLong, 0.5 * P.PeakSlipLat), Old = EvalTyre(P, 9000.0, 0.5 * P.PeakSlipLong, 0.5 * P.PeakSlipLat);
	HTS_CHECK(std::fabs(Same.Fx - Old.Fx) < 1e-9 && std::fabs(Same.Fy - Old.Fy) < 1e-9);
	// broken input
	const TyreForce Bad = EvalTyre(P, Mx, -1.0, 0.1, 0.1);
	HTS_CHECK(std::isfinite(Bad.Fx) && std::isfinite(Bad.Fy));
}

HTS_TEST(TyreTruck_Trail_And_Relaxation)
{
	const Spec S;
	std::printf("    pneumatic trail %.3f m (truck tyre 0.04-0.08), relaxation %.2f m at the static load, %.2f m at twice it\n", S.PneumaticTrail, RelaxationAt(S.TyreRelaxation, 1.0), RelaxationAt(S.TyreRelaxation, 2.0));
	HTS_CHECK(S.PneumaticTrail >= 0.04 && S.PneumaticTrail <= 0.08);
	HTS_CHECK(std::fabs(RelaxationAt(S.TyreRelaxation, 1.0) - S.TyreRelaxation) < 1e-9);
	HTS_CHECK(RelaxationAt(S.TyreRelaxation, 2.0) > 1.3 * S.TyreRelaxation && RelaxationAt(S.TyreRelaxation, 2.0) < 1.8 * S.TyreRelaxation);
	HTS_CHECK(RelaxationAt(S.TyreRelaxation, 0.0) > 0.0);
	HTS_CHECK(std::isfinite(RelaxationAt(S.TyreRelaxation, std::nan(""))));
}
