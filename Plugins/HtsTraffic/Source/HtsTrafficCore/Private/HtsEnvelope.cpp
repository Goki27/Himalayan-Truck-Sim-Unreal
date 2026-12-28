#include "HtsEnvelope.h"

#include <cstdio>

namespace Hts
{
	namespace
	{
		bool EnvFinite(double V) { return std::isfinite(V); }
		bool EnvIn(double V, double Lo, double Hi) { return EnvFinite(V) && V >= Lo && V <= Hi; }
		/** Radii this large are a straight. */
		bool EnvStraight(double R) { return R >= 1.0e9; }
		std::string EnvFmt(const char* F, double A, double B)
		{
			char Buf[160];
			std::snprintf(Buf, sizeof(Buf), F, A, B);
			return Buf;
		}
	}

	const char* ToString(VehicleClass C)
	{
		static const char* const Names[] = { "Car", "Suv", "Motorbike", "Scooter", "ThreeWheeler", "Lcv", "Bus", "RigidTruck", "Tanker" };
		const int I = static_cast<int>(C);
		return I >= 0 && I < 9 ? Names[I] : "?";
	}

	bool VehicleEnvelope::IsValid() const
	{
		return EnvIn(Width, 0.2, 5.0) && EnvIn(MirrorWidth, Width, 6.0) && EnvIn(Height, 0.5, 6.0) && EnvIn(MirrorHeight, 0.2, 6.0) && EnvIn(Wheelbase, 0.3, 15.0) && EnvIn(FrontOverhang, 0.0, 10.0) &&
			EnvIn(RearOverhang, 0.0, 10.0) && EnvIn(Track, 0.0, 4.0) && EnvIn(MaxSteerDeg, 1.0, 60.0) && EnvIn(SteerRateDegS, 0.1, 360.0) && EnvIn(KerbKg, 10.0, 1.0e5) &&
			EnvIn(MaxPayloadKg, 0.0, 1.0e5) && EnvIn(Load, 0.0, 1.0) && EnvIn(FrontShareEmpty, 0.0, 1.0) && EnvIn(FrontShareLoaded, 0.0, 1.0) && RearAxles >= 1 && RearAxles <= 6 &&
			EnvIn(PowerKW, 0.1, 5000.0) && EnvIn(DriveEfficiency, 0.05, 1.0) && EnvIn(RollingResistance, 0.0, 0.5) && EnvIn(BrakeDecelAtGvw, 0.1, 15.0) &&
			EnvIn(BrakeApplyTime, 0.0, 5.0) && EnvIn(TyreMu, 0.05, 2.0) && EnvIn(CogHeightEmpty, 0.05, 5.0) && EnvIn(CogHeightLoaded, 0.05, 5.0) && EnvIn(MaxSpeedKmh, 1.0, 200.0);
	}

	double VehicleEnvelope::MinTurnRadius() const { return Wheelbase / std::sin(DegToRad(MaxSteerDeg)); }

	double VehicleEnvelope::OuterWheelRadius() const
	{
		const double Rr = Wheelbase / std::tan(DegToRad(MaxSteerDeg));
		return std::sqrt(Square(Rr + Track * 0.5) + Wheelbase * Wheelbase);
	}

	SweptBand SweptOnArc(const VehicleEnvelope& E, double PathRadius, bool bMirrors)
	{
		SweptBand B;
		if (!E.IsValid() || !(PathRadius > 0.0))
		{
			B.bFeasible = false;
			return B;
		}
		const double Hw = (bMirrors ? E.MirrorWidth : E.Width) * 0.5;
		if (EnvStraight(PathRadius))
		{
			B.Inner = Hw;
			B.Outer = Hw;
			return B;
		}
		if (PathRadius < E.MinTurnRadius() - 1e-9)
		{
			B.bFeasible = false;
			return B;
		}
		// the front axle's middle on R, the rear axle's middle on Rr, the body along the rear circle's tangent
		const double Rr = std::sqrt(Max(0.0, PathRadius * PathRadius - E.Wheelbase * E.Wheelbase));
		const double Ri = Max(0.0, Rr - Hw);
		const double RoFront = std::sqrt(Square(Rr + Hw) + Square(E.Wheelbase + E.FrontOverhang));
		const double RoRear = std::sqrt(Square(Rr + Hw) + Square(E.RearOverhang)); // the tail swinging out
		B.Inner = PathRadius - Ri;
		B.Outer = Max(RoFront, RoRear) - PathRadius;
		return B;
	}

	double PassingHalfWidth(const VehicleEnvelope& Me, const VehicleEnvelope& Other)
	{
		return (Me.MirrorHeight < Other.Height ? Me.MirrorWidth : Me.Width) * 0.5;
	}

	double OffTracking(const VehicleEnvelope& E, double PathRadius, bool bMirrors)
	{
		const SweptBand B = SweptOnArc(E, PathRadius, bMirrors);
		if (!B.bFeasible) return Unlimited;
		return Max(0.0, B.Width() - (bMirrors ? E.MirrorWidth : E.Width));
	}

	double BrakingDecel(const VehicleEnvelope& E, double Grade, double Mu)
	{
		if (!E.IsValid() || !EnvFinite(Grade) || !EnvFinite(Mu) || Mu <= 0.0) return 0.0;
		const double Th = std::atan(Grade);
		// the brake hardware gives a fixed force, sized so that the gross vehicle decelerates at BrakeDecelAtGvw; an emptier vehicle has more per kg
		const double Hardware = E.BrakeDecelAtGvw * E.GrossKg() / E.MassKg();
		const double Tyres = Mu * Gravity * std::cos(Th);
		return Min(Hardware, Tyres) + Gravity * std::sin(Th);
	}

	double StoppingDistance(const VehicleEnvelope& E, double V, double Grade, double Mu, double Reaction)
	{
		if (!EnvFinite(V) || !EnvFinite(Reaction) || Reaction < 0.0) return Unlimited;
		const double A = BrakingDecel(E, Grade, Mu);
		if (!(A > 0.01)) return V <= 0.0 ? 0.0 : Unlimited;
		const double Vp = Max(0.0, V);
		// the brakes build up over BrakeApplyTime: about half of it is driven at full speed
		return Vp * (Reaction + E.BrakeApplyTime * 0.5) + Vp * Vp / (2.0 * A);
	}

	double SpeedToStopWithin(const VehicleEnvelope& E, double Dist, double Grade, double Mu, double Reaction)
	{
		if (!EnvFinite(Dist) || Dist <= 0.0 || !EnvFinite(Reaction) || Reaction < 0.0) return 0.0;
		const double A = BrakingDecel(E, Grade, Mu);
		if (!(A > 0.01)) return 0.0;
		const double T = Reaction + E.BrakeApplyTime * 0.5;
		// v^2 / (2a) + v T = Dist
		return A * (-T + std::sqrt(T * T + 2.0 * Dist / A));
	}

	double CurveFriction(const VehicleEnvelope& E, double Mu)
	{
		if (!E.IsValid() || !EnvFinite(Mu) || Mu <= 0.0) return 0.0;
		double F = Min(DesignSideFriction, 0.5 * Mu);
		if (!E.bTwoWheeler) F = Min(F, 0.5 * E.RolloverThreshold()); // a two-wheeler leans: no rollover threshold
		return F;
	}

	double CurveSpeed(const VehicleEnvelope& E, double Radius, double Mu)
	{
		if (!(Radius > 0.0)) return 0.0;
		if (EnvStraight(Radius)) return Unlimited;
		return std::sqrt(Gravity * Radius * CurveFriction(E, Mu));
	}

	double ClimbSpeed(const VehicleEnvelope& E, double Grade, double Mu)
	{
		if (!E.IsValid() || !EnvFinite(Grade) || !EnvFinite(Mu) || Mu <= 0.0) return 0.0;
		const double Th = std::atan(Grade);
		const double Resist = E.MassKg() * Gravity * (std::sin(Th) + E.RollingResistance * std::cos(Th));
		if (Resist <= 0.0) return Unlimited;
		const double Traction = Mu * E.MassKg() * E.DrivenShare() * Gravity * std::cos(Th);
		if (Traction < Resist) return 0.0;
		return E.PowerKW * 1000.0 * E.DriveEfficiency / Resist;
	}

	VehicleEnvelope ClassEnvelope(VehicleClass C)
	{
		VehicleEnvelope E;
		E.Class = C;
		switch (C)
		{
		case VehicleClass::Car:
			// small hatchback, the commonest car on Kumaon roads: typical Indian B-segment data-sheet values (3.84 x 1.69 m, wheelbase 2.43 m,
			// turning radius 4.7 m, 61 kW, ~900 kg). Brakes: UNECE R13-H type-0 minimum 6.43 m/s2 at the gross mass.
			E.Name = "Hatchback";
			E.Width = 1.69; E.MirrorWidth = 1.92; E.Height = 1.53; E.Wheelbase = 2.43; E.FrontOverhang = 0.75; E.RearOverhang = 0.66; E.Track = 1.48;
			E.MaxSteerDeg = 37.0; E.SteerRateDegS = 40.0; E.KerbKg = 900.0; E.MaxPayloadKg = 400.0; E.FrontShareEmpty = 0.62; E.FrontShareLoaded = 0.55;
			E.PowerKW = 61.0; E.DriveEfficiency = 0.9; E.bFrontDriven = true; E.RollingResistance = 0.012; E.BrakeDecelAtGvw = 6.43; E.BrakeApplyTime = 0.2;
			E.CogHeightEmpty = 0.55; E.CogHeightLoaded = 0.57; E.MaxSpeedKmh = 70.0;
			E.Source = "typical B-segment data sheet (estimate within +-5 %); brakes UNECE R13-H; speed S.O. 1522(E)";
			break;
		case VehicleClass::Suv:
			E.Name = "SUV / hill taxi";
			E.Width = 1.86; E.MirrorWidth = 2.10; E.Height = 1.82; E.Wheelbase = 2.75; E.FrontOverhang = 0.85; E.RearOverhang = 1.00; E.Track = 1.55;
			E.MaxSteerDeg = 35.0; E.SteerRateDegS = 35.0; E.KerbKg = 1750.0; E.MaxPayloadKg = 650.0; E.FrontShareEmpty = 0.55; E.FrontShareLoaded = 0.48;
			E.PowerKW = 100.0; E.DriveEfficiency = 0.88; E.bFrontDriven = false; E.RollingResistance = 0.012; E.BrakeDecelAtGvw = 6.43; E.BrakeApplyTime = 0.2;
			E.CogHeightEmpty = 0.72; E.CogHeightLoaded = 0.76; E.MaxSpeedKmh = 70.0;
			E.Source = "typical 7-seat body-on-frame SUV data sheet (estimate); brakes UNECE R13-H";
			break;
		case VehicleClass::Motorbike:
			E.Name = "Motorbike";
			E.Width = 0.75; E.MirrorWidth = 0.80; E.Height = 1.10; E.Wheelbase = 1.27; E.FrontOverhang = 0.40; E.RearOverhang = 0.33; E.Track = 0.0;
			E.MaxSteerDeg = 40.0; E.SteerRateDegS = 90.0; E.KerbKg = 140.0; E.MaxPayloadKg = 150.0; E.FrontShareEmpty = 0.45; E.FrontShareLoaded = 0.40;
			E.PowerKW = 8.0; E.DriveEfficiency = 0.9; E.bFrontDriven = false; E.RollingResistance = 0.015; E.BrakeDecelAtGvw = 5.8; E.BrakeApplyTime = 0.2;
			E.CogHeightEmpty = 0.55; E.CogHeightLoaded = 0.75; E.MaxSpeedKmh = 60.0; E.bTwoWheeler = true;
			E.Source = "typical 125-150 cc commuter data sheet (estimate); brakes UNECE R78 combined-brake order of magnitude";
			break;
		case VehicleClass::Scooter:
			E.Name = "Scooter";
			E.Width = 0.70; E.MirrorWidth = 0.75; E.Height = 1.15; E.Wheelbase = 1.25; E.FrontOverhang = 0.30; E.RearOverhang = 0.25; E.Track = 0.0;
			E.MaxSteerDeg = 40.0; E.SteerRateDegS = 90.0; E.KerbKg = 105.0; E.MaxPayloadKg = 150.0; E.FrontShareEmpty = 0.40; E.FrontShareLoaded = 0.35;
			E.PowerKW = 6.0; E.DriveEfficiency = 0.85; E.bFrontDriven = false; E.RollingResistance = 0.015; E.BrakeDecelAtGvw = 5.8; E.BrakeApplyTime = 0.2;
			E.CogHeightEmpty = 0.50; E.CogHeightLoaded = 0.70; E.MaxSpeedKmh = 60.0; E.bTwoWheeler = true;
			E.Source = "typical 110 cc scooter data sheet (estimate)";
			break;
		case VehicleClass::ThreeWheeler:
			E.Name = "Auto-rickshaw";
			E.Width = 1.40; E.MirrorWidth = 1.45; E.Height = 1.75; E.Wheelbase = 2.00; E.FrontOverhang = 0.35; E.RearOverhang = 0.30; E.Track = 1.15;
			E.MaxSteerDeg = 45.0; E.SteerRateDegS = 60.0; E.KerbKg = 380.0; E.MaxPayloadKg = 450.0; E.FrontShareEmpty = 0.30; E.FrontShareLoaded = 0.25;
			E.PowerKW = 7.5; E.DriveEfficiency = 0.85; E.bFrontDriven = false; E.RollingResistance = 0.015; E.BrakeDecelAtGvw = 5.0; E.BrakeApplyTime = 0.25;
			E.CogHeightEmpty = 0.70; E.CogHeightLoaded = 0.80; E.MaxSpeedKmh = 50.0;
			E.Source = "typical passenger auto-rickshaw data sheet (estimate); speed S.O. 1522(E)";
			break;
		case VehicleClass::Lcv:
			E.Name = "Pickup / LCV";
			E.Width = 1.90; E.MirrorWidth = 2.15; E.Height = 1.85; E.Wheelbase = 3.00; E.FrontOverhang = 0.95; E.RearOverhang = 1.25; E.Track = 1.60;
			E.MaxSteerDeg = 36.0; E.SteerRateDegS = 35.0; E.KerbKg = 1900.0; E.MaxPayloadKg = 1500.0; E.FrontShareEmpty = 0.55; E.FrontShareLoaded = 0.38;
			E.PowerKW = 75.0; E.DriveEfficiency = 0.88; E.bFrontDriven = false; E.RollingResistance = 0.010; E.BrakeDecelAtGvw = 5.0; E.BrakeApplyTime = 0.3;
			E.CogHeightEmpty = 0.75; E.CogHeightLoaded = 0.95; E.MaxSpeedKmh = 60.0;
			E.Source = "typical 1.5 t pickup data sheet (estimate); brakes UNECE R13 N1 type-0 minimum 5.0 m/s2";
			break;
		case VehicleClass::Bus:
			// hill bus: the Uttarakhand pilgrim/tourist route limit is a 4,225 mm wheelbase and 2,500 mm width (TRAFFIC_SYSTEM 4.5); overhangs of a typical
			// 33-seat midi bus on that chassis (estimate). Brakes UNECE R13 M3 type-0 minimum 5.0 m/s2.
			E.Name = "Hill bus";
			E.Width = 2.50; E.MirrorWidth = 2.90; E.Height = 3.10; E.Wheelbase = 4.225; E.FrontOverhang = 2.00; E.RearOverhang = 2.60; E.Track = 2.05;
			E.MaxSteerDeg = 45.0; E.SteerRateDegS = 25.0; E.KerbKg = 7500.0; E.MaxPayloadKg = 3500.0; E.FrontShareEmpty = 0.36; E.FrontShareLoaded = 0.33;
			E.PowerKW = 110.0; E.DriveEfficiency = 0.88; E.bFrontDriven = false; E.RollingResistance = 0.007; E.BrakeDecelAtGvw = 5.0; E.BrakeApplyTime = 0.45;
			E.CogHeightEmpty = 1.10; E.CogHeightLoaded = 1.25; E.MaxSpeedKmh = 60.0;
			E.Source = "Uttarakhand hill-route limits (wheelbase, width); overhangs, mass, power estimate; brakes UNECE R13 M3";
			break;
		case VehicleClass::RigidTruck:
			// the first playable truck, Tahr 6x4, copied from Data/Vehicles/catalogue.json heavy_tahr through EnvelopeFromCatalogue (Test_Envelope checks the two agree)
			E.Name = "Rigid truck 6x4 (Tahr)";
			E.Width = 2.539; E.MirrorWidth = 3.016; E.Height = 3.261; E.Wheelbase = 5.6453; E.FrontOverhang = 1.6356; E.RearOverhang = 2.5801; E.Track = 2.1732;
			E.MaxSteerDeg = 44.0; E.SteerRateDegS = 20.0; E.KerbKg = 9500.0; E.MaxPayloadKg = 18500.0; E.FrontShareEmpty = 0.4499; E.FrontShareLoaded = 0.2102; E.RearAxles = 2;
			E.PowerKW = 236.0; E.DriveEfficiency = 0.88; E.bFrontDriven = false; E.RollingResistance = 0.006; E.BrakeDecelAtGvw = 0.55 * Gravity; E.BrakeApplyTime = 0.45;
			E.TyreMu = 0.8; E.CogHeightEmpty = 1.2; E.CogHeightLoaded = 1.729; E.MaxSpeedKmh = 60.0;
			E.Source = "Data/Vehicles/catalogue.json heavy_tahr (axles, boxes, mass, engine, brakes); speed S.O. 1522(E) goods vehicle";
			break;
		case VehicleClass::Tanker:
			E.Name = "Fuel tanker 6x4";
			E.Width = 2.50; E.MirrorWidth = 2.90; E.Height = 3.20; E.Wheelbase = 5.20; E.FrontOverhang = 1.40; E.RearOverhang = 2.20; E.Track = 2.05;
			E.MaxSteerDeg = 42.0; E.SteerRateDegS = 20.0; E.KerbKg = 11000.0; E.MaxPayloadKg = 14000.0; E.FrontShareEmpty = 0.40; E.FrontShareLoaded = 0.25; E.RearAxles = 2;
			E.PowerKW = 180.0; E.DriveEfficiency = 0.88; E.bFrontDriven = false; E.RollingResistance = 0.006; E.BrakeDecelAtGvw = 5.0; E.BrakeApplyTime = 0.45;
			E.CogHeightEmpty = 1.30; E.CogHeightLoaded = 1.90; E.MaxSpeedKmh = 60.0;
			E.Source = "typical 25 t GVW 6x4 tanker (estimate); brakes UNECE R13 N3 type-0 minimum 5.0 m/s2";
			break;
		}
		// mirror glass height (estimate from typical cab drawings): heavy vehicles carry it above a car's roof
		E.MirrorHeight = E.IsHeavy() ? 1.85 : E.bTwoWheeler ? 1.0 : (C == VehicleClass::Lcv || C == VehicleClass::ThreeWheeler) ? 1.1 : C == VehicleClass::Suv ? 1.05 : 0.95;
		return E;
	}

	std::vector<VehicleEnvelope> AllClassEnvelopes()
	{
		std::vector<VehicleEnvelope> Out;
		for (int I = 0; I <= static_cast<int>(VehicleClass::Tanker); ++I) Out.push_back(ClassEnvelope(static_cast<VehicleClass>(I)));
		return Out;
	}

	bool EnvelopeFromCatalogue(const CatalogueSpec& S, VehicleClass C, VehicleEnvelope& Out)
	{
		const size_t N = S.AxleX.size();
		if (N < 2 || S.AxleHalfTrack.size() != N || S.AxleSteerDeg.size() != N || S.AxleDriven.size() != N) return false;
		for (size_t I = 0; I < N; ++I)
			if (!EnvFinite(S.AxleX[I]) || !EnvFinite(S.AxleHalfTrack[I]) || !EnvFinite(S.AxleSteerDeg[I])) return false;
		if (!EnvIn(S.SizeX, 0.5, 30.0) || !EnvIn(S.SizeY, 0.2, 5.0) || !EnvIn(S.SizeZ, 0.5, 6.0)) return false;
		// the front axle: the foremost steered one; the rear: the middle of the unsteered ones (a tandem's equivalent wheelbase)
		int Front = -1;
		double RearSum = 0.0;
		int Rear = 0;
		for (size_t I = 0; I < N; ++I)
		{
			if (S.AxleSteerDeg[I] > 0.0)
			{
				if (Front < 0 || S.AxleX[I] > S.AxleX[static_cast<size_t>(Front)]) Front = static_cast<int>(I);
			}
			else
			{
				RearSum += S.AxleX[I];
				++Rear;
			}
		}
		if (Front < 0 || Rear == 0) return false;
		const size_t F = static_cast<size_t>(Front);
		const double Xf = S.AxleX[F], Xr = RearSum / Rear;
		VehicleEnvelope E = ClassEnvelope(C);
		E.Name = S.Name;
		E.Wheelbase = Xf - Xr;
		// the bumpers: the rear is where the boxes end (the deck), the front is the mesh length (size_m) ahead of it, so the parts sum to the mesh
		// length (agreed with road-real-scale, 30 Oct: Tahr front overhang 1.307 m); a box reaching further forward still counts. No boxes: centred.
		double XRear = Unlimited, XBoxFront = -Unlimited, W = 0.0;
		if (S.BodySizeX > 0.0)
		{
			XBoxFront = Max(XBoxFront, S.BodyCentreX + S.BodySizeX * 0.5);
			XRear = Min(XRear, S.BodyCentreX - S.BodySizeX * 0.5);
			W = Max(W, S.BodySizeY);
		}
		if (S.CabSizeX > 0.0)
		{
			XBoxFront = Max(XBoxFront, S.CabCentreX + S.CabSizeX * 0.5);
			XRear = Min(XRear, S.CabCentreX - S.CabSizeX * 0.5);
			W = Max(W, S.CabSizeY);
		}
		if (XRear >= Unlimited) XRear = -S.SizeX * 0.5;
		const double XFront = Max(XRear + S.SizeX, XBoxFront);
		E.FrontOverhang = XFront - Xf;
		E.RearOverhang = Xr - XRear;
		E.Width = W > 0.0 ? Min(W, S.SizeY) : S.SizeY;
		E.MirrorWidth = S.SizeY;
		E.Height = S.SizeZ;
		E.Track = 2.0 * S.AxleHalfTrack[F];
		E.MaxSteerDeg = S.AxleSteerDeg[F];
		E.RearAxles = Rear;
		E.bFrontDriven = S.AxleDriven[F];
		E.KerbKg = S.KerbTonnes * 1000.0;
		E.MaxPayloadKg = S.MaxCargoTonnes * 1000.0;
		// static share on the front axle from the CoG position between the axles
		E.FrontShareEmpty = Clamp((S.CogXEmpty - Xr) / E.Wheelbase, 0.05, 0.95);
		E.FrontShareLoaded = Clamp((S.CogXLoaded - Xr) / E.Wheelbase, 0.05, 0.95);
		if (S.CogEmpty > 0.0) E.CogHeightEmpty = S.CogEmpty;
		if (S.CogLoaded > 0.0) E.CogHeightLoaded = S.CogLoaded;
		E.PowerKW = S.Horsepower * 0.7457;
		E.DriveEfficiency = S.DrivetrainEfficiency;
		E.RollingResistance = S.RollingResistance;
		E.TyreMu = S.TyreGrip;
		E.BrakeDecelAtGvw = S.MaxBrakeDecelG * Gravity;
		E.BrakeApplyTime = S.BrakeApplyTime;
		E.MaxSpeedKmh = Min(S.GovernorKmh, E.MaxSpeedKmh);
		E.Source = "catalogue " + S.Name;
		if (!E.IsValid()) return false;
		Out = E;
		return true;
	}

	Traversal CheckTraversable(const VehicleEnvelope& E, const EdgeLimits& L, double EdgeMargin)
	{
		Traversal T;
		auto Fail = [&T](const std::string& Why)
		{
			T.bOk = false;
			T.Reasons.push_back(Why);
		};
		if (!E.IsValid())
		{
			Fail("invalid vehicle envelope");
			return T;
		}
		if (L.bMotorVehicleNo) Fail("access: motor_vehicle=no");
		if (L.Hgv == HgvAccess::No && E.IsHeavy()) Fail("access: hgv=no");
		if (EnvFinite(L.MaxHeight) && L.MaxHeight < Unlimited && E.Height > L.MaxHeight) Fail(EnvFmt("height %.2f m over maxheight %.2f m", E.Height, L.MaxHeight));
		if (EnvFinite(L.MaxWeightT) && L.MaxWeightT < Unlimited && E.MassKg() > L.MaxWeightT * 1000.0) Fail(EnvFmt("mass %.1f t over maxweight %.1f t", E.MassKg() / 1000.0, L.MaxWeightT));
		const double Axle = Max(E.FrontAxleKg(), E.RearAxleKg());
		if (EnvFinite(L.MaxAxleLoadT) && L.MaxAxleLoadT < Unlimited && Axle > L.MaxAxleLoadT * 1000.0) Fail(EnvFmt("axle load %.1f t over maxaxleload %.1f t", Axle / 1000.0, L.MaxAxleLoadT));
		const double Radius = EnvFinite(L.MinRadius) && L.MinRadius > 0.0 ? L.MinRadius : Unlimited;
		if (Radius < E.MinTurnRadius()) Fail(EnvFmt("bend radius %.1f m tighter than the turning radius %.1f m", Radius, E.MinTurnRadius()));
		const SweptBand B = SweptOnArc(E, Max(Radius, E.MinTurnRadius()));
		T.SweptWidth = B.Width();
		if (EnvFinite(L.MinWidth) && L.MinWidth < Unlimited)
		{
			T.Margin = L.MinWidth - T.SweptWidth - 2.0 * EdgeMargin;
			if (T.Margin < 0.0) Fail(EnvFmt("swept width %.2f m does not fit the %.2f m carriageway", T.SweptWidth + 2.0 * EdgeMargin, L.MinWidth));
		}
		else T.Margin = Unlimited;
		if (EnvFinite(L.MaxGrade) && L.MaxGrade > 0.0)
		{
			if (ClimbSpeed(E, std::fabs(L.MaxGrade), L.Mu) <= 0.0) Fail(EnvFmt("cannot climb %.0f %% at grip %.2f", std::fabs(L.MaxGrade) * 100.0, L.Mu));
			if (BrakingDecel(E, -std::fabs(L.MaxGrade), L.Mu) <= 0.0) Fail(EnvFmt("cannot hold %.0f %% descent at grip %.2f", std::fabs(L.MaxGrade) * 100.0, L.Mu));
		}
		return T;
	}
}
