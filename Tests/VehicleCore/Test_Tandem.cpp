// The tandem rear axles of a 6x4 share the load of a side through a balance beam (a walking beam, a trunnion-mounted leaf-spring bogie, or air springs that are piped together): the beam pivots in
// the middle, so a wheel that drops into a dip keeps half of the side's load until the beam reaches its stop (TRUCK_PHYSICS_REFERENCE.md: Hendrickson, "distribute load equally"; diagonal
// articulation 14-17 in, 0.36-0.43 m). The model had one spring per axle: a 0.1 m dip under one wheel took about 70 % of its load away (the playtest: a hanging wheel, open differentials, stuck).
#include "HtsTest.h"
#include "Harness.h"

using namespace HtsVeh;

namespace
{
	/** The game's Yak standing on the flat with a dip of the given depth (m) under the middle left wheel (a 1.8 m wide cosine bowl); the loads after 3 s on the parking brake. */
	std::vector<double> LoadsOverDip(double Depth, double CargoT, double BeamTravel = -1.0)
	{
		Terrain G = FlatGround();
		G.Height = [Depth](double X, double Y)
		{
			const double D = std::sqrt((X + 1.53) * (X + 1.53) + (Y + 1.03) * (Y + 1.03)) / 0.9;
			return D >= 1.0 ? 0.0 : -Depth * 0.5 * (1.0 + std::cos(Pi * D));
		};
		Spec S = MakeGameYakSpec();
		if (BeamTravel >= 0.0) S.TandemBeamTravel = BeamTravel;
		Rig R;
		V3 Cog = YakCog(S);
		double Mass = YakMassKg();
		if (CargoT > 0.0) { Cog = (Cog * YakKerbT + YakCargoAt() * CargoT) / (YakKerbT + CargoT); Mass += CargoT * 1000.0; }
		R.Init(S, Mass, Cog, G, 0.0, 0.0, 0.0);
		R.In.bParkingBrake = true;
		R.Run(3.0);
		std::vector<double> L;
		for (const WheelOut& W : R.Veh->Output().Wheels) L.push_back(W.Load);
		return L;
	}
}

HTS_TEST(Tandem_Balance_Beam_Shares_The_Load_Of_A_Side)
{
	for (const double Cargo : { 0.0, YakCargoT })
	{
		const std::vector<double> Flat = LoadsOverDip(0.0, Cargo), Dip = LoadsOverDip(0.12, Cargo), NoBeam = LoadsOverDip(0.12, Cargo, 0.0);
		// wheels: 0 front left, 1 front right, 2 middle left, 3 middle right, 4 rear left, 5 rear right
		const double SideFlat = Flat[2] + Flat[4], SideDip = Dip[2] + Dip[4];
		std::printf("    cargo %4.1f t, middle left wheel over a 0.12 m dip: middle / rear left %.1f / %.1f kN (flat %.1f / %.1f; one spring per axle: %.1f / %.1f), the side %.1f kN (flat %.1f)\n", Cargo,
			Dip[2] / 1000.0, Dip[4] / 1000.0, Flat[2] / 1000.0, Flat[4] / 1000.0, NoBeam[2] / 1000.0, NoBeam[4] / 1000.0, SideDip / 1000.0, SideFlat / 1000.0);
		HTS_CHECK(std::fabs(Dip[2] - Dip[4]) < 0.06 * SideDip);                 // the beam: the two wheels of the side carry the same load
		HTS_CHECK(Dip[2] > 0.4 * SideDip);
		HTS_CHECK(std::fabs(SideDip - SideFlat) < 0.12 * SideFlat);            // the side still carries about what it did (the anti-roll bar and the body's tilt move a little)
		HTS_CHECK(NoBeam[2] < 0.6 * NoBeam[4]);                                  // without the beam the dipped wheel loses most of its load
	}
}

HTS_TEST(Tandem_Balance_Beam_Has_A_Stop)
{
	// a dip deeper than the beam can follow (0.6 m against 0.36 m of articulation): the wheel hangs and the other wheel of the side carries what the beam brings, as a real bogie on its stop
	const std::vector<double> Deep = LoadsOverDip(0.6, 0.0);
	std::printf("    middle left wheel over a 0.6 m hole: middle / rear left %.1f / %.1f kN\n", Deep[2] / 1000.0, Deep[4] / 1000.0);
	HTS_CHECK(Deep[2] < 1000.0);
	HTS_CHECK(Deep[4] > 20000.0);
}

HTS_TEST(Tandem_Balance_Beam_Keeps_Traction_Over_A_Dip_With_Open_Differentials)
{
	// the playtest's hanging wheel, but over a dip the beam can follow (0.25 m): the dipped wheel keeps half of the side's load, so the open differentials still drive the truck out of it
	Terrain G = FlatGround();
	G.Height = [](double X, double Y)
	{
		const double Dx = X + 1.53 > 0.0 ? std::max(0.0, X + 1.53 - 2.0) : X + 1.53;
		const double D = std::sqrt(Dx * Dx + (Y + 1.03) * (Y + 1.03)) / 0.9;
		return 0.05 * X - (D >= 1.0 ? 0.0 : 0.25 * 0.5 * (1.0 + std::cos(Pi * D)));
	};
	Rig R;
	InitGameYak(R, G, 0.0);
	R.In.bParkingBrake = true; R.Run(3.0); R.In.bParkingBrake = false;
	const double DippedLoad = R.Veh->Output().Wheels[2].Load;
	R.In.Throttle = 1.0;
	R.Run(15.0);
	std::printf("    middle left wheel over a 0.25 m dip on 5 %%: its load %.1f kN, open differentials, full throttle 15 s: %.1f km/h\n", DippedLoad / 1000.0, R.SpeedKmh());
	// about half of the side (the anti-roll bar of the middle axle moves a little of it), against nothing with one spring per axle; the side carries half of the tandem's 56 % of the empty Yak
	const double SideStatic = YakMassKg() * Gravity * (1.0 - YakFrontShare) / 2.0;
	HTS_CHECK_MSG(DippedLoad > 0.3 * SideStatic, "the dipped wheel keeps a share of its side: " + HtsTest::Show(DippedLoad / SideStatic));
	HTS_CHECK(R.SpeedKmh() > 15.0);
}
