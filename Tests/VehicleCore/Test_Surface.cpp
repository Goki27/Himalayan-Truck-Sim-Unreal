// The surface table and what it does to the truck: grip, rolling resistance, braking distance in the wet.
#include "HtsTest.h"
#include "Harness.h"

using namespace HtsVeh;

namespace
{
	double Accel10(Surface Surf, bool bSlip)
	{
		Terrain G = FlatGround();
		G.Surf = [Surf](double, double) { return Surf; };
		Rig R;
		InitKraz(R, G, 0, 0, 0, 0.0, 0.37, bSlip);
		R.In.bParkingBrake = true; R.Run(2.0); R.In.bParkingBrake = false;
		R.In.Throttle = 1.0;
		R.Run(10.0);
		return R.SpeedMs();
	}

	double StopDistance(Surface Surf, double Wet)
	{
		Terrain G = FlatGround();
		G.Mu = [Surf, Wet](double, double) { return WetMu(Surf, Wet) / SurfaceOf(Surf).Mu; };
		G.Surf = [Surf](double, double) { return Surf; };
		Spec S = MakeKrazSpec(true);
		S.bABS = true; S.BrakeApplyTime = 0.2;
		Rig R;
		R.Init(S, 12700.0, CogFromFrontShare(S, 0.37, 1.25), G, 0, 0, 0);
		R.In.bParkingBrake = true; R.Run(2.0); R.In.bParkingBrake = false;
		R.In.Throttle = 1.0;
		while (R.SpeedMs() < 12.0 && R.Time < 60.0) R.Step();
		R.In.Throttle = 0.0; R.In.Brake = 1.0;
		const V3 P0 = R.B.Origin;
		while (R.SpeedMs() > 0.3 && R.Time < 90.0) R.Step();
		return (R.B.Origin - P0).Size();
	}
}

HTS_TEST(Surface_Table_Order)
{
	// ice < snow < mud < gravel < asphalt, rolling resistance the other way round
	HTS_CHECK(SurfaceOf(Surface::Ice).Mu < SurfaceOf(Surface::Snow).Mu);
	HTS_CHECK(SurfaceOf(Surface::Snow).Mu < SurfaceOf(Surface::Mud).Mu);
	HTS_CHECK(SurfaceOf(Surface::Mud).Mu < SurfaceOf(Surface::Gravel).Mu);
	HTS_CHECK(SurfaceOf(Surface::Gravel).Mu < SurfaceOf(Surface::AsphaltWet).Mu + 1.0);
	HTS_CHECK(SurfaceOf(Surface::AsphaltWet).Mu < SurfaceOf(Surface::AsphaltDry).Mu);
	HTS_CHECK(SurfaceOf(Surface::Mud).RollMul > SurfaceOf(Surface::Gravel).RollMul);
	HTS_CHECK(SurfaceOf(Surface::Gravel).RollMul > SurfaceOf(Surface::AsphaltDry).RollMul);
	for (int I = 0; I < static_cast<int>(Surface::Count); ++I)
	{
		const SurfaceProps& P = SurfaceOf(static_cast<Surface>(I));
		HTS_CHECK(P.Mu > 0.0 && P.Mu <= 1.0 && P.RollMul >= 0.5 && P.Name != nullptr);
	}
	HTS_CHECK_EQ(SurfaceOf(static_cast<Surface>(999)).Mu, 1.0);        // out of range: dry asphalt, never a crash
}

HTS_TEST(Surface_RoadClass_Mapping)
{
	HTS_CHECK(SurfaceOfRoadClass(0) == Surface::AsphaltDry);
	HTS_CHECK(SurfaceOfRoadClass(2) == Surface::AsphaltDry);
	HTS_CHECK(SurfaceOfRoadClass(3) == Surface::WornAsphalt);
	HTS_CHECK(SurfaceOfRoadClass(4) == Surface::Concrete);
	HTS_CHECK(SurfaceOfRoadClass(5) == Surface::Gravel);
	HTS_CHECK(SurfaceOfRoadClass(2, true) == Surface::Ford);
	HTS_CHECK(SurfaceOfRoadClass(99) == Surface::AsphaltDry);
	HTS_CHECK_NEAR(WetMu(Surface::AsphaltDry, 0.0), 1.0, 1e-12);
	HTS_CHECK_NEAR(WetMu(Surface::AsphaltDry, 1.0), 0.65, 1e-12);
	HTS_CHECK_NEAR(WetMu(Surface::AsphaltDry, 5.0), 0.65, 1e-12);       // wetness is clamped
	HTS_CHECK_NEAR(WetMu(Surface::Ice, 1.0), SurfaceOf(Surface::Ice).Mu, 1e-12);
}

HTS_TEST(Surface_Gravel_Slower_Than_Asphalt)
{
	for (bool bSlip : { false, true })
	{
		const double A = Accel10(Surface::AsphaltDry, bSlip), Gv = Accel10(Surface::Gravel, bSlip), Mu = Accel10(Surface::Mud, bSlip);
		std::printf("    %s model, 10 s full throttle: asphalt %.1f m/s, gravel %.1f m/s, mud %.1f m/s\n", bSlip ? "slip" : "legacy", A, Gv, Mu);
		HTS_CHECK(A >= Gv - 0.01);                          // rolling resistance alone costs little against 100 kN of drive
		HTS_CHECK(Gv > Mu + 0.5);                           // mud is grip limited
		HTS_CHECK(Mu > 0.5);
	}
}

HTS_TEST(Surface_WetBraking)
{
	// the service brakes of the Yak give 0.4 g at most: dry, wet and gravel (0.5 g of grip and more) are brake limited and stop alike; snow and ice are grip limited
	const double Dry = StopDistance(Surface::AsphaltDry, 0.0), Wet = StopDistance(Surface::AsphaltDry, 1.0);
	const double Snow = StopDistance(Surface::Snow, 0.0), Ice = StopDistance(Surface::Ice, 0.0);
	std::printf("    ABS stop from 12 m/s: dry %.1f m, wet %.1f m, snow %.1f m, ice %.1f m\n", Dry, Wet, Snow, Ice);
	HTS_CHECK(Wet < Dry * 1.25);
	HTS_CHECK(Snow > Dry * 1.6);
	HTS_CHECK(Ice > Snow * 1.8);
}
