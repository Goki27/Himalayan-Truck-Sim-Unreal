// Surface + weather -> grip: the mapping of a material name and an environment sample to a wheel's friction and rolling-resistance multipliers (Vehicle/Core/HtsVehGrip.h),
// hostile inputs, and what it does to the rigid truck's braking distance (dry / wet / puddles / snow / ice, empty and laden), each against a band from the sources of Docs/SURFACE_GRIP.md.
#include "HtsTest.h"
#include "Harness.h"
#include "Vehicle/Core/HtsVehGrip.h"

#include <cstring>
#include <limits>
#include <random>
#include <type_traits>

using namespace HtsVeh;

/** A measured number must lie in its sourced band; the line shows the number either way so the report reads as a table. */
#define HTS_BAND(Label, Value, Lo, Hi) \
	do { const double V_ = (Value); std::printf("    %-62s %9.2f   band %.2f .. %.2f%s\n", Label, V_, static_cast<double>(Lo), static_cast<double>(Hi), (V_ >= (Lo) && V_ <= (Hi)) ? "" : "   <== OUT"); \
		HTS_CHECK_MSG(V_ >= (Lo) && V_ <= (Hi), std::string(Label) + " = " + HtsTest::Show(V_) + ", band " + HtsTest::Show(static_cast<double>(Lo)) + " .. " + HtsTest::Show(static_cast<double>(Hi))); } while (false)

namespace
{
	static_assert(std::is_trivially_copyable<GripEnv>::value, "GripEnv is pushed by value into the physics thread");

	GripEnv GripEnvOf(double Wet, double Puddle = 0.0, double Snow = 0.0, double Ice = 0.0)
	{
		GripEnv E;
		E.Wetness = Wet; E.Puddle = Puddle; E.SnowCover01 = Snow; E.Ice01 = Ice;
		return E;
	}

	struct GripStop { double DistM = 0.0, PeakG = 0.0; bool bFinished = false; };

	/** The game's Tahr (rigid 6x4, ABS) braking at full pedal from SpeedMs on a flat road of this surface under this weather: the metres to a stop (0.3 m/s) and the peak deceleration. */
	GripStop GripBrake(Surface Base, const GripEnv& Env, double CargoT, double SpeedMs = 60.0 / 3.6)
	{
		Terrain G = FlatGround();
		G.Surf = [Base](double, double) { return Base; };
		G.Weather = [Env](double, double) { return Env; };      // the game's grip: GripOf through ApplyGrip
		Rig R;
		InitGameTahr(R, G, CargoT);
		R.In.bParkingBrake = true; R.Run(1.5); R.In.bParkingBrake = false;
		R.B.V = V3(SpeedMs, 0.0, 0.0);
		R.Veh->OnTeleport(SpeedMs);
		R.In.Throttle = 0.0; R.In.bAutoEngineBrake = false;
		R.Run(0.5);                                                    // let the wheels settle at the speed
		R.In.Brake = 1.0;
		const V3 P0 = R.B.Origin;
		const double V0 = R.SpeedMs();
		GripStop S;
		double Prev = V0;
		while (R.SpeedMs() > 0.3 && R.Time < 120.0)
		{
			R.Step();
			S.PeakG = std::max(S.PeakG, (Prev - R.SpeedMs()) / R.Dt / Gravity);
			Prev = R.SpeedMs();
		}
		S.bFinished = R.SpeedMs() <= 0.3;
		S.DistM = (R.B.Origin - P0).Size();
		return S;
	}

	/** Distance v^2 / (2 mu g) of a constant deceleration at the absolute friction Mu, plus the brake build-up (the brake force rises over BrakeApplyTime: v t / 2 more than a step). */
	double GripBand(double SpeedMs, double Mu, double ApplyS = 0.45) { return SpeedMs * SpeedMs / (2.0 * Mu * Gravity) + 0.5 * SpeedMs * ApplyS; }
}

// ------------------------------------------------------------------------------------------------ the mapping

HTS_TEST(Grip_Material_Names)
{
	HTS_CHECK(SurfaceOfMaterialName("PM_HTS_Ice") == Surface::Ice);
	HTS_CHECK(SurfaceOfMaterialName("PM_HTS_Snow") == Surface::Snow);
	HTS_CHECK(SurfaceOfMaterialName("PM_HTS_Mud") == Surface::Mud);
	HTS_CHECK(SurfaceOfMaterialName("PM_HTS_Gravel") == Surface::Gravel);
	HTS_CHECK(SurfaceOfMaterialName("PM_HTS_Kankar") == Surface::Gravel);
	HTS_CHECK(SurfaceOfMaterialName("PM_HTS_Dirt") == Surface::Dirt);
	HTS_CHECK(SurfaceOfMaterialName("PM_HTS_Grass") == Surface::Grass);
	HTS_CHECK(SurfaceOfMaterialName("PM_HTS_Concrete") == Surface::Concrete);
	HTS_CHECK(SurfaceOfMaterialName("PM_HTS_WornAsphalt") == Surface::WornAsphalt);
	HTS_CHECK(SurfaceOfMaterialName("PM_HTS_AsphaltWet") == Surface::AsphaltWet);
	HTS_CHECK(SurfaceOfMaterialName("PM_HTS_Ford") == Surface::Ford);
	HTS_CHECK(SurfaceOfMaterialName("PM_HTS_Asphalt") == Surface::AsphaltDry);
	// unknown, empty, missing: dry asphalt (the old behaviour), never a crash; "Service" holds "ice" in lower case only
	HTS_CHECK(SurfaceOfMaterialName("PM_HTS_Service") == Surface::AsphaltDry);
	HTS_CHECK(SurfaceOfMaterialName("Banana") == Surface::AsphaltDry);
	HTS_CHECK(SurfaceOfMaterialName("") == Surface::AsphaltDry);
	HTS_CHECK(SurfaceOfMaterialName(nullptr) == Surface::AsphaltDry);
	// every table surface is reachable by the name of its kind
	HTS_CHECK(SurfaceOfMaterialName(SurfaceOf(Surface::AsphaltDry).Name) == Surface::AsphaltDry);
}

HTS_TEST(Grip_Dry_Is_The_Table)
{
	for (int I = 0; I < static_cast<int>(Surface::Count); ++I)
	{
		const Surface S = static_cast<Surface>(I);
		const Grip G = GripOf(S, GripEnv());
		HTS_CHECK_NEAR(G.Mu, SurfaceOf(S).Mu, 1e-12);
		HTS_CHECK_NEAR(G.RollMul, SurfaceOf(S).RollMul, 1e-12);
	}
}

HTS_TEST(Grip_Wet_Paved_Loses_35_Percent_Puddles_15_More)
{
	HTS_CHECK_NEAR(GripOf(Surface::AsphaltDry, GripEnvOf(1.0)).Mu, 0.65, 1e-12);                 // the soaked value of WetMu
	HTS_CHECK_NEAR(GripOf(Surface::AsphaltDry, GripEnvOf(0.5)).Mu, 1.0 - 0.35 * 0.5, 1e-12);
	HTS_CHECK_NEAR(GripOf(Surface::AsphaltDry, GripEnvOf(1.0, 1.0)).Mu, 0.65 * 0.85, 1e-12);       // standing water on a soaked road
	HTS_CHECK_NEAR(GripOf(Surface::AsphaltDry, GripEnvOf(0.0, 1.0)).Mu, 1.0, 1e-12);               // a puddle on a dry road is no puddle
	HTS_CHECK_NEAR(GripOf(Surface::Concrete, GripEnvOf(1.0)).Mu, 0.95 * 0.65, 1e-12);
	HTS_CHECK_NEAR(GripOf(Surface::WornAsphalt, GripEnvOf(1.0)).Mu, 0.85 * 0.65, 1e-12);
	// the soaked material is not soaked twice
	HTS_CHECK_NEAR(GripOf(Surface::AsphaltWet, GripEnvOf(1.0)).Mu, 0.65, 1e-12);
	HTS_CHECK_NEAR(GripOf(Surface::AsphaltWet, GripEnvOf(0.0)).Mu, 0.65, 1e-12);
	// unpaved: a quarter of it
	HTS_CHECK_NEAR(GripOf(Surface::Gravel, GripEnvOf(1.0)).Mu, 0.65 * 0.75, 1e-12);
	HTS_CHECK_NEAR(GripOf(Surface::Dirt, GripEnvOf(1.0)).Mu, 0.60 * 0.75, 1e-12);
	// rain makes no difference to ice, snow and mud (they are what they are)
	HTS_CHECK_NEAR(GripOf(Surface::Ice, GripEnvOf(1.0)).Mu, 0.10, 1e-12);
	HTS_CHECK_NEAR(GripOf(Surface::Mud, GripEnvOf(1.0)).Mu, 0.35, 1e-12);
}

HTS_TEST(Grip_Snow_And_Ice_Cover_Any_Surface)
{
	for (const Surface S : { Surface::AsphaltDry, Surface::Concrete, Surface::Gravel, Surface::Dirt, Surface::Grass })
	{
		HTS_CHECK_NEAR(GripOf(S, GripEnvOf(0.0, 0.0, 1.0)).Mu, 0.25, 1e-12);                       // a white road is snow, whatever is under it
		HTS_CHECK_NEAR(GripOf(S, GripEnvOf(0.0, 0.0, 0.0, 1.0)).Mu, 0.10, 1e-12);                  // black ice
		HTS_CHECK_NEAR(GripOf(S, GripEnvOf(1.0, 1.0, 1.0, 1.0)).Mu, 0.25, 1e-12);                  // snow on top of the ice: the tyre meets the snow
		HTS_CHECK(GripOf(S, GripEnvOf(0.0, 0.0, 0.5)).Mu < SurfaceOf(S).Mu);
	}
	// snow slows a rolling tyre, ice not much
	HTS_CHECK(GripOf(Surface::AsphaltDry, GripEnvOf(0, 0, 1.0)).RollMul > 2.5);
	HTS_CHECK(GripOf(Surface::AsphaltDry, GripEnvOf(0, 0, 0, 1.0)).RollMul < 1.5);
	// the same as the environment's own grip scale for asphalt (World/Core/HtsEnvState.cpp GripOf: same formula, kept in step by this test)
	for (const double W : { 0.0, 0.3, 1.0 })
		for (const double P : { 0.0, 0.5, 1.0 })
			for (const double Sn : { 0.0, 0.4, 1.0 })
				for (const double Ic : { 0.0, 0.7, 1.0 })
				{
					double Mu = (1.0 - 0.35 * W) * (1.0 - 0.15 * P * W);
					Mu = Mu + (0.25 - Mu) * Sn;
					Mu = Mu + (0.10 - Mu) * Ic * (1.0 - Sn);
					HTS_CHECK_NEAR(GripOf(Surface::AsphaltDry, GripEnvOf(W, P, Sn, Ic)).Mu, std::max(0.05, std::min(1.0, Mu)), 1e-12);
				}
}

HTS_TEST(Grip_Monotone_In_The_Weather)
{
	for (int I = 0; I < static_cast<int>(Surface::Count); ++I)
	{
		const Surface S = static_cast<Surface>(I);
		double PrevW = 2.0, PrevSn = 2.0, PrevIc = 2.0;
		for (int K = 0; K <= 20; ++K)
		{
			const double X = K / 20.0;
			const double W = GripOf(S, GripEnvOf(X, X)).Mu, Sn = GripOf(S, GripEnvOf(0, 0, X)).Mu, Ic = GripOf(S, GripEnvOf(0, 0, 0, X)).Mu;
			HTS_CHECK(W <= PrevW + 1e-12); HTS_CHECK(Sn <= PrevSn + 1e-12); HTS_CHECK(Ic <= PrevIc + 1e-12);
			PrevW = W; PrevSn = Sn; PrevIc = Ic;
		}
	}
}

// ------------------------------------------------------------------------------------------------ break it

HTS_TEST(Grip_Hostile_Inputs_Stay_Finite_And_In_Range)
{
	const double Bad[] = { std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(), -1.0, 0.0, 0.5, 1.0, 7.0, 1e300, -1e300, 1e-300 };
	for (const double A : Bad)
		for (const double B : Bad)
			for (int I = 0; I <= static_cast<int>(Surface::Count) + 1; ++I)
			{
				const Surface S = static_cast<Surface>(I == static_cast<int>(Surface::Count) + 1 ? -5 : I);        // Count and -5 are not surfaces
				GripEnv E = GripEnvOf(A, B, A, B);
				const Grip G = GripOf(S, E);
				HTS_CHECK(std::isfinite(G.Mu) && G.Mu >= 0.05 && G.Mu <= 1.0);
				HTS_CHECK(std::isfinite(G.RollMul) && G.RollMul >= 0.5 && G.RollMul <= 10.0);
			}
	// not a number = no information = no effect (the dry table)
	const double NaN = std::numeric_limits<double>::quiet_NaN();
	HTS_CHECK_NEAR(GripOf(Surface::AsphaltDry, GripEnvOf(NaN, NaN, NaN, NaN)).Mu, 1.0, 1e-12);
	HTS_CHECK_NEAR(GripOf(static_cast<Surface>(999), GripEnvOf(0.0)).Mu, 1.0, 1e-12);                // an unknown surface id: dry asphalt
	// a stored env whose bytes are garbage (a torn copy): random bit patterns
	std::mt19937_64 Rng(HtsTest::G.Seed);
	for (int N = 0; N < 20000 * HtsTest::G.Scale; ++N)
	{
		GripEnv E;
		unsigned char Raw[sizeof(GripEnv)];
		for (unsigned char& C : Raw) C = static_cast<unsigned char>(Rng());
		std::memcpy(&E, Raw, sizeof(E));
		const Grip G = GripOf(static_cast<Surface>(Rng() % 14), E);
		HTS_CHECK(std::isfinite(G.Mu) && G.Mu >= 0.05 && G.Mu <= 1.0 && std::isfinite(G.RollMul) && G.RollMul >= 0.5 && G.RollMul <= 10.0);
	}
}

HTS_TEST(Grip_ApplyGrip_Fills_The_Hit)
{
	GroundHit H;
	H.Mu = 123.0; H.RollMul = 123.0; H.Surface = 99;
	ApplyGrip(H, Surface::Ice, GripEnvOf(0.0));
	HTS_CHECK_NEAR(H.Mu, 0.10, 1e-12);
	HTS_CHECK_NEAR(H.RollMul, SurfaceOf(Surface::Ice).RollMul, 1e-12);
	HTS_CHECK_EQ(H.Surface, static_cast<int32_t>(Surface::Ice));
}

// ------------------------------------------------------------------------------------------------ braking distance, rigid truck

HTS_TEST(Grip_Braking_Distance_Dry_Wet_Snow_Ice)
{
	// the Tahr (28 t rigid, ABS, 0.55 g brakes sized for the gross mass) at 60 km/h, full pedal. Bands = v^2 / (2 mu g) + build-up at the friction ranges of the sources (Docs/SURFACE_GRIP.md):
	// dry 0.8-0.9 peak and wet 0.5-0.7 (Wong, Theory of Ground Vehicles, via the table in TRUCK_PHYSICS_REFERENCE.md), packed snow 0.15-0.30, ice 0.05-0.15; the ABS uses 85-100 % of the peak, the
	// truck tyre's load sensitivity moves an empty truck's friction up by a few percent. The legal limit of UN R13 type 0 for N3 (0.15 v + v^2/130 = 36.7 m) bounds the laden dry stop.
	const double V = 60.0 / 3.6;
	struct Row { const char* Name; Surface Base; GripEnv Env; double MuLo, MuHi, PeakLoLaden, PeakHiLaden, PeakLoEmpty, PeakHiEmpty; };      // MuLo..MuHi: the friction of the source; Peak*: the deceleration the truck may show (g)
	const Row Rows[] = {
		{ "dry asphalt", Surface::AsphaltDry, GripEnv(), 0.50, 0.90, 0.50, 0.65, 0.60, 0.85 },       // laden: R13 asks 0.5 g and 0.5-0.65 g is typical (brake-limited); empty 0.6-0.8 g (tyre-limited)
		{ "wet asphalt (soaked)", Surface::AsphaltDry, GripEnvOf(1.0), 0.40, 0.65, 0.40, 0.65, 0.40, 0.65 },
		{ "wet with standing water", Surface::AsphaltDry, GripEnvOf(1.0, 1.0), 0.35, 0.60, 0.35, 0.60, 0.35, 0.60 },
		{ "packed snow", Surface::AsphaltDry, GripEnvOf(0.3, 0.0, 1.0), 0.15, 0.30, 0.15, 0.30, 0.15, 0.30 },
		{ "black ice", Surface::AsphaltDry, GripEnvOf(1.0, 0.0, 0.0, 1.0), 0.05, 0.15, 0.05, 0.15, 0.05, 0.15 },
	};
	double LadenDist[5] = {}, EmptyDist[5] = {};
	for (int I = 0; I < 5; ++I)
		for (const double Cargo : { 0.0, TahrCargoT })
		{
			const GripStop S = GripBrake(Rows[I].Base, Rows[I].Env, Cargo, V);
			(Cargo > 0.0 ? LadenDist : EmptyDist)[I] = S.DistM;
			char Label[160];
			HTS_CHECK_MSG(S.bFinished, "the truck stops");
			std::snprintf(Label, sizeof(Label), "%s, %s: peak deceleration (g)", Rows[I].Name, Cargo > 0.0 ? "laden" : "empty");
			HTS_BAND(Label, S.PeakG, Cargo > 0.0 ? Rows[I].PeakLoLaden : Rows[I].PeakLoEmpty, Cargo > 0.0 ? Rows[I].PeakHiLaden : Rows[I].PeakHiEmpty);
			std::snprintf(Label, sizeof(Label), "%s, %s: stop from 60 km/h (m)", Rows[I].Name, Cargo > 0.0 ? "laden" : "empty");
			HTS_BAND(Label, S.DistM, GripBand(V, Rows[I].MuHi * 1.12), GripBand(V, Rows[I].MuLo * 0.85, 0.6));
		}
	// the order of the surfaces, laden and empty
	for (int I = 1; I < 5; ++I) { HTS_CHECK(LadenDist[I] >= LadenDist[I - 1] - 0.5); HTS_CHECK(EmptyDist[I] >= EmptyDist[I - 1] - 0.5); }
	HTS_CHECK(LadenDist[1] > LadenDist[0] * 1.02);          // wet is longer than dry for the laden truck (0.55 g brakes against 0.52 g of wet grip)
	HTS_CHECK(EmptyDist[1] > EmptyDist[0] * 1.25);          // and much longer for the empty one (the tyres decide)
	HTS_CHECK(LadenDist[3] > LadenDist[0] * 2.2);           // snow: 2.5 times and more
	HTS_CHECK(LadenDist[4] > LadenDist[3] * 1.6);           // ice: a lot more than snow
	// legal limit of the laden dry stop (UN R13 type 0, N3: 0.15 v + v^2/130 with v in km/h = 36.7 m from 60 km/h)
	HTS_CHECK(LadenDist[0] <= 0.15 * 60.0 + 60.0 * 60.0 / 130.0 + 0.5);
	// on a low-friction surface the tyres limit both loads: laden and empty stop within 30 % of each other (the empty truck keeps a little more grip per newton)
	HTS_BAND("ice: laden / empty stopping distance", LadenDist[4] / EmptyDist[4], 0.9, 1.3);
	HTS_BAND("snow: laden / empty stopping distance", LadenDist[3] / EmptyDist[3], 0.9, 1.3);
}

HTS_TEST(Grip_Rolling_Resistance_Slows_A_Coasting_Truck_On_Snow_And_Mud)
{
	// engine brake off, brakes off: the speed lost in 10 s of coasting from 15 m/s on a flat road is the rolling resistance (and the air)
	auto Coast = [](Surface Base, const GripEnv& Env)
	{
		Terrain G = FlatGround();
		G.Surf = [Base](double, double) { return Base; };
		G.Weather = [Env](double, double) { return Env; };      // the game's grip: GripOf through ApplyGrip
		Rig R;
		InitGameTahr(R, G, TahrCargoT);
		R.In.bParkingBrake = true; R.Run(1.0); R.In.bParkingBrake = false;
		R.B.V = V3(15.0, 0.0, 0.0); R.Veh->OnTeleport(15.0);
		R.In.Throttle = 0.0; R.In.bAutoEngineBrake = false; R.In.EngineBrakeLevel = 0;
		R.Run(0.3);
		const double V0 = R.SpeedMs();
		R.Run(10.0);
		return V0 - R.SpeedMs();
	};
	const double Dry = Coast(Surface::AsphaltDry, GripEnv()), Snow = Coast(Surface::AsphaltDry, GripEnvOf(0, 0, 1.0)), Mud = Coast(Surface::Mud, GripEnv());
	std::printf("    speed lost coasting 10 s from 15 m/s, laden: dry %.2f m/s, snow %.2f m/s, mud %.2f m/s\n", Dry, Snow, Mud);
	HTS_CHECK(Snow > Dry + 0.2);
	HTS_CHECK(Mud > Snow);
}
