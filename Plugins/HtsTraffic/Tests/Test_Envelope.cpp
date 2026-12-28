#include "HtsTest.h"

#include "HtsEnvelope.h"
#include "HtsJson.h"
#include "HtsRandom.h"

#include <fstream>
#include <sstream>

using namespace Hts;
using HtsTest::Show;

namespace
{
	/** Reads the Tahr (the first playable rigid truck) from the project's real catalogue: Tests/data -> ../../../../Data/Vehicles. */
	bool LoadCatalogueSpec(const std::string& Id, CatalogueSpec& Out)
	{
		std::ifstream F(HtsTest::G.DataDir + "/../../../../Data/Vehicles/catalogue.json", std::ios::binary);
		if (!F) return false;
		std::stringstream Ss;
		Ss << F.rdbuf();
		Json::Document D;
		Json::ParseError Err;
		if (!D.Parse(Ss.str(), Err)) return false;
		const Json::Value* List = D.Find(D.Root, "vehicles");
		if (List == nullptr) return false;
		for (size_t I = 0; I < D.Size(*List); ++I)
		{
			const Json::Value& V = D.Item(*List, I);
			const Json::Value* IdV = D.Find(V, "id");
			if (IdV == nullptr || D.Text(*IdV) != Id) continue;
			const Json::Value* Spec = D.Find(V, "spec");
			const Json::Value* Size = D.Find(V, "size_m");
			if (Spec == nullptr || Size == nullptr) return false;
			auto Num = [&](const char* Key, double Def) { const Json::Value* X = D.Find(*Spec, Key); return X != nullptr && D.IsNumber(*X) ? X->Num : Def; };
			auto Arr = [&](const char* Key) { const Json::Value* X = D.Find(*Spec, Key); static const std::vector<double> None; return X != nullptr ? D.Numbers(*X) : None; };
			Out.Name = Id;
			const std::vector<double>& Sz = D.Numbers(*Size);
			if (Sz.size() != 3) return false;
			Out.SizeX = Sz[0];
			Out.SizeY = Sz[1];
			Out.SizeZ = Sz[2];
			const std::vector<double> Bc = Arr("BodyBoxCentre"), Bs = Arr("BodyBoxSize"), Cc = Arr("CabBoxCentre"), Cs = Arr("CabBoxSize");
			if (Bc.size() != 3 || Bs.size() != 3 || Cc.size() != 3 || Cs.size() != 3) return false;
			Out.BodyCentreX = Bc[0];
			Out.BodySizeX = Bs[0];
			Out.BodySizeY = Bs[1];
			Out.CabCentreX = Cc[0];
			Out.CabSizeX = Cs[0];
			Out.CabSizeY = Cs[1];
			Out.KerbTonnes = Num("KerbTonnes", 0.0);
			Out.MaxCargoTonnes = Num("MaxCargoTonnes", 0.0);
			Out.CogEmpty = Num("CogHeightEmpty", 0.0);
			Out.CogLoaded = Num("CogHeightLoaded", 0.0);
			Out.CogXEmpty = Num("CogXEmpty", 0.0);
			Out.CogXLoaded = Num("CogXLoaded", 0.0);
			Out.Horsepower = Num("Horsepower", 0.0);
			Out.DrivetrainEfficiency = Num("DrivetrainEfficiency", 0.88);
			Out.RollingResistance = Num("RollingResistance", 0.006);
			Out.TyreGrip = Num("TyreGrip", 0.8);
			Out.MaxBrakeDecelG = Num("MaxBrakeDecelG", 0.5);
			Out.BrakeApplyTime = Num("BrakeApplyTime", 0.45);
			Out.GovernorKmh = Num("GovernorKmh", 80.0);
			const Json::Value* Axles = D.Find(*Spec, "Axles");
			if (Axles == nullptr) return false;
			for (size_t K = 0; K < D.Size(*Axles); ++K)
			{
				const Json::Value& A = D.Item(*Axles, K);
				auto AN = [&](const char* Key) { const Json::Value* X = D.Find(A, Key); return X != nullptr ? X->Num : 0.0; };
				Out.AxleX.push_back(AN("X"));
				Out.AxleHalfTrack.push_back(AN("HalfTrack"));
				Out.AxleSteerDeg.push_back(AN("MaxSteerDeg"));
				Out.AxleDriven.push_back(AN("bDriven") > 0.5);
			}
			return true;
		}
		return false;
	}

	/** Independent check of the swept band: drive a kinematic bicycle round the circle and record where the body's outline goes. */
	void BruteForceBand(const VehicleEnvelope& E, double R, double& OutMin, double& OutMax)
	{
		// steady state: the rear axle runs on Rr, the body points along the tangent of the rear axle's circle
		const double Rr = std::sqrt(R * R - E.Wheelbase * E.Wheelbase);
		OutMin = Unlimited;
		OutMax = 0.0;
		const double Hw = E.Width * 0.5;
		// the body in the vehicle frame: x forward from the rear axle, y left; the centre of the turn is at (0, Rr) (a left turn)
		for (double X = -E.RearOverhang; X <= E.Wheelbase + E.FrontOverhang + 1e-9; X += 0.01)
			for (double Y : { -Hw, Hw })
			{
				const double Rad = std::sqrt(X * X + (Rr - Y) * (Rr - Y));
				OutMin = Min(OutMin, Rad);
				OutMax = Max(OutMax, Rad);
			}
		for (double Y = -Hw; Y <= Hw + 1e-9; Y += 0.01)
			for (double X : { -E.RearOverhang, E.Wheelbase + E.FrontOverhang })
			{
				const double Rad = std::sqrt(X * X + (Rr - Y) * (Rr - Y));
				OutMin = Min(OutMin, Rad);
				OutMax = Max(OutMax, Rad);
			}
	}
}

HTS_TEST(Envelope_StraightBandIsTheBodyWidth)
{
	for (const VehicleEnvelope& E : AllClassEnvelopes())
	{
		const SweptBand B = SweptOnArc(E, Unlimited);
		HTS_CHECK(B.bFeasible);
		HTS_CHECK_NEAR(B.Width(), E.Width, 1e-9);
		HTS_CHECK_NEAR(SweptOnArc(E, Unlimited, true).Width(), E.MirrorWidth, 1e-9);
		HTS_CHECK_NEAR(OffTracking(E, Unlimited), 0.0, 1e-9);
	}
}

HTS_TEST(Envelope_SweptBandMatchesARigidBodyDrivenRoundTheCircle)
{
	for (const VehicleEnvelope& E : AllClassEnvelopes())
		for (double R : { 9.0, 12.0, 15.0, 20.0, 30.0, 60.0 })
		{
			if (R < E.MinTurnRadius()) continue;
			double Lo = 0.0, Hi = 0.0;
			BruteForceBand(E, R, Lo, Hi);
			const SweptBand B = SweptOnArc(E, R);
			HTS_CHECK(B.bFeasible);
			HTS_CHECK_NEAR(R - B.Inner, Lo, 0.01);
			HTS_CHECK_NEAR(R + B.Outer, Hi, 0.01);
		}
}

HTS_TEST(Envelope_TighterBendSweepsWiderAndTooTightIsInfeasible)
{
	const VehicleEnvelope T = ClassEnvelope(VehicleClass::RigidTruck);
	double Prev = 0.0;
	for (double R : { 200.0, 60.0, 30.0, 20.0, 15.0, 12.0, 10.0 })
	{
		const double W = SweptOnArc(T, R).Width();
		HTS_CHECK_MSG(W > Prev, Show(R));
		Prev = W;
	}
	HTS_CHECK(!SweptOnArc(T, T.MinTurnRadius() * 0.95).bFeasible);
	HTS_CHECK(SweptOnArc(T, T.MinTurnRadius() * 1.01).bFeasible);
	HTS_CHECK(OffTracking(T, T.MinTurnRadius() * 0.9) == Unlimited);
	// a hill bus (4.225 m wheelbase, the Uttarakhand limit) sweeps less than the 5.6 m truck at the same bend
	HTS_CHECK(SweptOnArc(ClassEnvelope(VehicleClass::Bus), 14.0).Width() < SweptOnArc(T, 14.0).Width());
}

HTS_TEST(Envelope_TurningRadiusFromWheelbaseAndLock)
{
	VehicleEnvelope E = ClassEnvelope(VehicleClass::Car);
	E.Wheelbase = 2.5;
	E.MaxSteerDeg = 30.0;
	HTS_CHECK_NEAR(E.MinTurnRadius(), 5.0, 1e-9); // L / sin(30)
	const double Rr = 2.5 / std::tan(DegToRad(30.0));
	HTS_CHECK_NEAR(E.OuterWheelRadius(), std::sqrt(Square(Rr + E.Track * 0.5) + 6.25), 1e-9);
}

HTS_TEST(Envelope_TahrFromTheRealCatalogue)
{
	CatalogueSpec S;
	HTS_REQUIRE(LoadCatalogueSpec("heavy_tahr", S));
	VehicleEnvelope E;
	HTS_REQUIRE(EnvelopeFromCatalogue(S, VehicleClass::RigidTruck, E));
	// wheelbase: front axle 3.3894 to the middle of the tandem (-1.5305, -2.9813)
	HTS_CHECK_NEAR(E.Wheelbase, 3.3894 + (1.5305 + 2.9813) * 0.5, 1e-3);
	HTS_CHECK_NEAR(E.MaxSteerDeg, 44.0, 1e-9);
	HTS_CHECK_NEAR(E.Track, 2.0 * 1.0866, 1e-6);
	HTS_CHECK_NEAR(E.Length(), 9.861, 1e-3); // rear at the deck end, front a mesh length ahead (agreed with road-real-scale); own cab since D-CAB1
	HTS_CHECK_NEAR(E.FrontOverhang, 1.636, 2e-3);
	HTS_CHECK_NEAR(E.MirrorWidth, 3.016, 1e-3);
	HTS_CHECK(E.Width <= E.MirrorWidth);
	HTS_CHECK(E.Width >= 2.5);
	HTS_CHECK_NEAR(E.Height, 3.261, 1e-3);
	HTS_CHECK_NEAR(E.KerbKg, 9500.0, 1e-6);
	HTS_CHECK_NEAR(E.GrossKg(), 28000.0, 1e-6);
	HTS_CHECK_NEAR(E.PowerKW, 316.4811586428859 * 0.7457, 0.01);
	HTS_CHECK_EQ(E.RearAxles, 2);
	// axle shares follow the CoG: empty CoG ahead of the middle, loaded behind it -> the front axle carries a smaller share loaded
	HTS_CHECK(E.FrontShareLoaded < E.FrontShareEmpty);
	HTS_CHECK(E.FrontShareEmpty > 0.0 && E.FrontShareEmpty < 1.0);
	// kerb to kerb turning: 6x4 rigid of 5.6 m wheelbase -> outer front wheel radius 8.5-10 m (typical data-sheet circles 18-21 m)
	HTS_CHECK(E.OuterWheelRadius() > 8.5 && E.OuterWheelRadius() < 10.0);
	HTS_CHECK(E.IsValid());
}

HTS_TEST(Envelope_CatalogueRejectsHostileSpecs)
{
	CatalogueSpec S;
	VehicleEnvelope E;
	HTS_CHECK(!EnvelopeFromCatalogue(S, VehicleClass::RigidTruck, E)); // no axles
	S.AxleX = { 3.0 };
	S.AxleHalfTrack = { 1.0 };
	S.AxleSteerDeg = { 40.0 };
	S.AxleDriven = { true };
	S.SizeX = 9.0;
	S.SizeY = 2.5;
	S.SizeZ = 3.0;
	HTS_CHECK(!EnvelopeFromCatalogue(S, VehicleClass::RigidTruck, E)); // one axle: no wheelbase
	S.AxleX = { 3.0, std::nan("") };
	S.AxleHalfTrack = { 1.0, 1.0 };
	S.AxleSteerDeg = { 40.0, 0.0 };
	S.AxleDriven = { false, true };
	HTS_CHECK(!EnvelopeFromCatalogue(S, VehicleClass::RigidTruck, E)); // NaN
	S.AxleX = { 3.0, -2.0 };
	S.AxleSteerDeg = { 0.0, 0.0 };
	HTS_CHECK(!EnvelopeFromCatalogue(S, VehicleClass::RigidTruck, E)); // nothing steers
	S.AxleSteerDeg = { 40.0, 0.0 };
	S.KerbTonnes = 5.0;
	S.MaxCargoTonnes = 5.0;
	S.Horsepower = 150.0;
	HTS_CHECK(EnvelopeFromCatalogue(S, VehicleClass::RigidTruck, E));
	S.SizeY = 1e9;
	HTS_CHECK(!EnvelopeFromCatalogue(S, VehicleClass::RigidTruck, E)); // absurd size
}

HTS_TEST(Envelope_StoppingDistanceFollowsGradeGripAndLoad)
{
	const VehicleEnvelope Car = ClassEnvelope(VehicleClass::Car);
	const double V = 50.0 / 3.6;
	// tyre-limited on wet asphalt (mu 0.5): v t + v^2 / (2 mu g)
	const double Wet = StoppingDistance(Car, V, 0.0, 0.5);
	HTS_CHECK_NEAR(Wet, V * (DesignReactionTime + Car.BrakeApplyTime * 0.5) + V * V / (2.0 * 0.5 * Gravity), 1e-6);
	HTS_CHECK(StoppingDistance(Car, V, -0.08, 0.5) > Wet); // downhill is not flat
	HTS_CHECK(StoppingDistance(Car, V, +0.08, 0.5) < Wet);
	// ice on a 12 % descent: the tyres cannot hold the car (mu 0.1 < grade)
	HTS_CHECK(StoppingDistance(Car, V, -0.12, 0.1) == Unlimited);
	HTS_CHECK(BrakingDecel(Car, -0.12, 0.1) <= 0.0);
	// a loaded truck: the brake force is sized for the gross mass, so loaded it is brake-limited and empty it is tyre-limited
	VehicleEnvelope T = ClassEnvelope(VehicleClass::RigidTruck);
	T.Load = 1.0;
	const double Loaded = StoppingDistance(T, V, -0.06, 0.8);
	T.Load = 0.0;
	const double Empty = StoppingDistance(T, V, -0.06, 0.8);
	HTS_CHECK(Loaded > Empty);
	// SpeedToStopWithin inverts StoppingDistance
	for (double D : { 5.0, 20.0, 60.0, 150.0 })
		HTS_CHECK_NEAR(StoppingDistance(Car, SpeedToStopWithin(Car, D, -0.05, 0.6), -0.05, 0.6), D, 1e-6);
	HTS_CHECK(SpeedToStopWithin(Car, 50.0, -0.12, 0.1) == 0.0);
	HTS_CHECK(SpeedToStopWithin(Car, 0.0, 0.0, 0.8) == 0.0);
	HTS_CHECK(SpeedToStopWithin(Car, std::nan(""), 0.0, 0.8) == 0.0);
	HTS_CHECK(StoppingDistance(Car, std::nan(""), 0.0, 0.8) == Unlimited);
}

HTS_TEST(Envelope_CurveSpeedFromGripNotPersonality)
{
	const VehicleEnvelope Car = ClassEnvelope(VehicleClass::Car);
	// dry: the IRC design side friction 0.15 rules -> hairpin R 14 m at about 16.5 km/h (IRC:73 hairpin design speed 20 km/h)
	HTS_CHECK_NEAR(CurveSpeed(Car, 14.0, 0.8), std::sqrt(Gravity * 14.0 * 0.15), 1e-9);
	HTS_CHECK(CurveSpeed(Car, 14.0, 0.8) * 3.6 < 20.0);
	// snow (mu 0.2): half the grip, 0.1
	HTS_CHECK_NEAR(CurveSpeed(Car, 14.0, 0.2), std::sqrt(Gravity * 14.0 * 0.1), 1e-9);
	HTS_CHECK(CurveSpeed(Car, Unlimited, 0.8) == Unlimited);
	// a loaded tall truck: the rollover threshold may cap it but never raise it
	VehicleEnvelope T = ClassEnvelope(VehicleClass::RigidTruck);
	T.Load = 1.0;
	HTS_CHECK(CurveSpeed(T, 30.0, 0.8) <= CurveSpeed(Car, 30.0, 0.8) + 1e-9);
	HTS_CHECK(CurveFriction(T, 0.8) <= 0.5 * T.RolloverThreshold() + 1e-12);
}

HTS_TEST(Envelope_ClimbSpeedFromPowerAndTraction)
{
	VehicleEnvelope T = ClassEnvelope(VehicleClass::RigidTruck);
	T.Load = 1.0;
	const double V8 = ClimbSpeed(T, 0.08, 0.8);
	// P eta / (m g (sin + Crr cos))
	const double Th = std::atan(0.08);
	HTS_CHECK_NEAR(V8, T.PowerKW * 1000.0 * T.DriveEfficiency / (T.MassKg() * Gravity * (std::sin(Th) + T.RollingResistance * std::cos(Th))), 1e-6);
	// 28 t at 236 kW (8.4 kW/t, more than the 5.6 kW/t of TRAFFIC_SYSTEM 4.4): about 32 km/h on 8 % before altitude and gearing losses
	HTS_CHECK(V8 * 3.6 > 20.0 && V8 * 3.6 < 35.0);
	T.Load = 0.0;
	HTS_CHECK(ClimbSpeed(T, 0.08, 0.8) > V8);
	// traction: 20 % on ice is beyond what the driven wheels can hold
	HTS_CHECK(ClimbSpeed(T, 0.20, 0.1) == 0.0);
	HTS_CHECK(ClimbSpeed(T, -0.05, 0.8) == Unlimited);
}

HTS_TEST(Envelope_TraversabilityNamesEveryFailedRule)
{
	VehicleEnvelope T = ClassEnvelope(VehicleClass::RigidTruck);
	T.Load = 1.0;
	EdgeLimits L;
	HTS_CHECK(CheckTraversable(T, L).bOk);
	L.MaxHeight = 3.0;      // a low tunnel
	L.MaxWeightT = 10.0;    // a weak bridge
	L.MaxAxleLoadT = 6.0;
	L.Hgv = HgvAccess::No;
	L.MinWidth = 2.6;       // a village lane narrower than the truck sweeps
	L.MinRadius = 7.0;      // tighter than the lock allows
	const Traversal R = CheckTraversable(T, L);
	HTS_CHECK(!R.bOk);
	HTS_CHECK_EQ(static_cast<int>(R.Reasons.size()), 6);
	// a car takes the same lane
	EdgeLimits Lane;
	Lane.MinWidth = 3.0;
	Lane.MinRadius = 8.0;
	HTS_CHECK(CheckTraversable(ClassEnvelope(VehicleClass::Car), Lane).bOk);
	// unknown data is not a restriction
	HTS_CHECK(CheckTraversable(T, EdgeLimits()).Reasons.empty());
	// destination access lets the truck in (the route planner decides whether it has business there)
	EdgeLimits Dest;
	Dest.Hgv = HgvAccess::Destination;
	HTS_CHECK(CheckTraversable(T, Dest).bOk);
	// a steep grade on snow: it cannot climb
	EdgeLimits Steep;
	Steep.MaxGrade = 0.18;
	Steep.Mu = 0.2;
	HTS_CHECK(!CheckTraversable(T, Steep).bOk);
}

HTS_TEST(Envelope_HostileNumbersNeverCrashOrPass)
{
	Rng R(HtsTest::G.Seed);
	const double Bad[] = { std::nan(""), -1.0, 0.0, 1e300, -1e300, Unlimited, std::numeric_limits<double>::infinity() };
	for (int I = 0; I < 2000 * HtsTest::G.Scale; ++I)
	{
		VehicleEnvelope E = ClassEnvelope(static_cast<VehicleClass>(R.RangeInt(0, 8)));
		double* Fields[] = { &E.Width, &E.MirrorWidth, &E.Wheelbase, &E.FrontOverhang, &E.RearOverhang, &E.MaxSteerDeg, &E.KerbKg, &E.PowerKW, &E.Track, &E.Load };
		*Fields[R.RangeInt(0, 9)] = Bad[R.RangeInt(0, 6)];
		const double Rad = R.NextDouble() < 0.2 ? Bad[R.RangeInt(0, 6)] : R.NextDouble() * 50.0;
		const SweptBand B = SweptOnArc(E, Rad);
		if (B.bFeasible) HTS_CHECK(IsFinite(B.Width()) && B.Width() >= 0.0);
		const double Sd = StoppingDistance(E, R.NextDouble() * 30.0, R.NextDouble() * 0.4 - 0.2, R.NextDouble());
		HTS_CHECK(Sd == Unlimited || (IsFinite(Sd) && Sd >= 0.0));
		const double Cs = CurveSpeed(E, Rad, R.NextDouble());
		HTS_CHECK(Cs == Unlimited || (IsFinite(Cs) && Cs >= 0.0));
		const double Cl = ClimbSpeed(E, R.NextDouble() * 0.3, R.NextDouble());
		HTS_CHECK(Cl == Unlimited || (IsFinite(Cl) && Cl >= 0.0));
		if (!E.IsValid()) HTS_CHECK(!CheckTraversable(E, EdgeLimits()).bOk);
	}
}

HTS_TEST(Envelope_RigidTruckPresetIsTheCatalogueTahr)
{
	CatalogueSpec S;
	HTS_REQUIRE(LoadCatalogueSpec("heavy_tahr", S));
	VehicleEnvelope C;
	HTS_REQUIRE(EnvelopeFromCatalogue(S, VehicleClass::RigidTruck, C));
	const VehicleEnvelope P = ClassEnvelope(VehicleClass::RigidTruck);
	HTS_CHECK_NEAR(P.Wheelbase, C.Wheelbase, 1e-3);
	HTS_CHECK_NEAR(P.FrontOverhang, C.FrontOverhang, 1e-3);
	HTS_CHECK_NEAR(P.RearOverhang, C.RearOverhang, 1e-3);
	HTS_CHECK_NEAR(P.Width, C.Width, 1e-3);
	HTS_CHECK_NEAR(P.MirrorWidth, C.MirrorWidth, 1e-3);
	HTS_CHECK_NEAR(P.Height, C.Height, 1e-3);
	HTS_CHECK_NEAR(P.Track, C.Track, 1e-3);
	HTS_CHECK_NEAR(P.MaxSteerDeg, C.MaxSteerDeg, 1e-9);
	HTS_CHECK_NEAR(P.FrontShareEmpty, C.FrontShareEmpty, 1e-3);
	HTS_CHECK_NEAR(P.FrontShareLoaded, C.FrontShareLoaded, 1e-3);
	HTS_CHECK_NEAR(P.PowerKW, C.PowerKW, 0.1);
	HTS_CHECK_NEAR(P.BrakeDecelAtGvw, C.BrakeDecelAtGvw, 1e-6);
	HTS_CHECK_EQ(P.RearAxles, C.RearAxles);
	HTS_CHECK_EQ(P.bFrontDriven, C.bFrontDriven);
}
