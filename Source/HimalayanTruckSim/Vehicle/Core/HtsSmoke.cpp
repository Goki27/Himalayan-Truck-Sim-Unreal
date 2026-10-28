#include "Vehicle/Core/HtsSmoke.h"

#include <algorithm>
#include <cmath>

namespace HtsSmoke
{
	namespace
	{
		constexpr double Pi = 3.14159265358979323846;
		constexpr double G = 9.81;

		double Fin(double V, double Default) { return std::isfinite(V) ? V : Default; }
		double Cl(double V, double Lo, double Hi) { return std::min(std::max(V, Lo), Hi); }
		double Cl01(double V) { return Cl(V, 0.0, 1.0); }
		double Lerp(double A, double B, double T) { return A + (B - A) * T; }
		double Smooth(double X) { X = Cl01(X); return X * X * (3.0 - 2.0 * X); }

		// the albedo of what comes out: soot absorbs (dark warm grey), droplets of fuel and water scatter (white), oil mist scatters blue
		constexpr double TintSoot[3] = { 0.066, 0.066, 0.07 };
		constexpr double TintWhite[3] = { 0.92, 0.92, 0.92 };
		constexpr double TintBlue[3] = { 0.55, 0.65, 0.85 };
		constexpr double TintVapour[3] = { 0.95, 0.96, 0.97 };
		constexpr double TintGrey[3] = { 0.52, 0.52, 0.50 };

		constexpr double MaxSoot = 40.0;            // m^-1, the densest smoke (Ringelmann 5 and beyond)
		constexpr double BaseSoot = 0.10;           // m^-1, what any running diesel makes at any lambda (a trace: the research's idle / cruise rows)
		constexpr double VapourGain = 1500.0;       // m^-1 per kg/kg of condensate (the mist's extinction at the pipe equivalent), calibrated: a freezing humid air gives a faint plume
		constexpr double RiseTau = 0.08, FallTau = 0.20;   // s, each of the two stages of the silencer's smoothing

		const ClassParams Classes[NumClasses] = {
			//  name        lambda  limiter sootMul filter coldWhite oil   altSens startBurst
			{ "clean",      1.60,   1.00,   1.0,    0.01,  0.15,     0.00, 0.50,   0.25 },
			{ "modern",     1.45,   0.96,   0.5,    1.00,  0.30,     0.00, 0.50,   0.50 },
			{ "standard",   1.30,   0.92,   1.0,    1.00,  1.00,     0.00, 0.75,   1.30 },
			{ "old",        1.22,   0.75,   1.6,    1.00,  1.10,     0.25, 0.80,   1.80 },
			{ "smoker",     1.15,   0.55,   2.2,    1.00,  1.30,     0.90, 0.90,   2.40 },
		};

		EngineSpec Clean(EngineSpec S)
		{
			S.SmokeClass = std::clamp(S.SmokeClass, 0, NumClasses - 1);
			S.IdleRpm = Cl(Fin(S.IdleRpm, 600.0), 200.0, 1500.0);
			S.PeakTorqueRpm = Cl(Fin(S.PeakTorqueRpm, 1200.0), S.IdleRpm + 100.0, 4000.0);
			S.RatedRpm = Cl(Fin(S.RatedRpm, 1800.0), S.PeakTorqueRpm, 6000.0);
			S.RedlineRpm = Cl(Fin(S.RedlineRpm, 2100.0), S.RatedRpm, 8000.0);
			S.PeakTorqueNm = Cl(Fin(S.PeakTorqueNm, 1570.0), 50.0, 8000.0);
			S.TurboOffTorque = Cl(Fin(S.TurboOffTorque, 0.4), 0.1, 1.0);
			S.TurboLag = Cl(Fin(S.TurboLag, 0.8), 0.05, 5.0);
			S.AltitudeFullPowerM = Cl(Fin(S.AltitudeFullPowerM, 1000.0), 0.0, 6000.0);
			S.AltitudePowerLossPerKm = Cl(Fin(S.AltitudePowerLossPerKm, 0.07), 0.0, 0.3);
			S.PipeDiameterM = Cl(Fin(S.PipeDiameterM, 0.127), 0.02, 0.4);
			return S;
		}
	}

	const ClassParams& ClassOf(int SmokeClass) { return Classes[std::clamp(SmokeClass, 0, NumClasses - 1)]; }

	// ------------------------------------------------------------------------------------------------ pure maths

	double Smoke::SootK(double Lambda)
	{
		if (std::isnan(Lambda)) return 0.0;
		return std::min(MaxSoot, 0.12 * std::exp((1.7 - Lambda) / 0.15));
	}

	double Smoke::AirDensityRatio(double AltitudeM)
	{
		const double H = Cl(Fin(AltitudeM, 0.0), -500.0, 12000.0);
		return std::pow(1.0 - 2.2558e-5 * H, 4.2559);
	}

	double Smoke::PressureHpa(double AltitudeM)
	{
		const double H = Cl(Fin(AltitudeM, 0.0), -500.0, 12000.0);
		return 1013.25 * std::pow(1.0 - 2.2558e-5 * H, 5.2559);
	}

	double Smoke::SaturationMixingRatio(double TempC, double PressHpa)
	{
		const double T = Cl(Fin(TempC, 15.0), -80.0, 200.0);
		const double P = Cl(Fin(PressHpa, 1013.25), 100.0, 1100.0);
		const double Es = 6.112 * std::exp(17.62 * T / (243.12 + T));       // Magnus, over water (a fog forms as supercooled droplets)
		return 0.622 * Es / std::max(1.0, P - Es);
	}

	double Smoke::Condensate(double AmbTempC, double Humidity01, double PressHpa, double ExhTempC, double Lambda)
	{
		const double Ta = Cl(Fin(AmbTempC, 15.0), -60.0, 60.0), Rh = Cl01(Fin(Humidity01, 0.5)), P = Cl(Fin(PressHpa, 1013.25), 300.0, 1100.0);
		const double Te = Cl(Fin(ExhTempC, 150.0), Ta, 800.0), Lam = Cl(Fin(Lambda, 99.0), 0.8, 99.0);
		const double Wa = Rh * SaturationMixingRatio(Ta, P);
		const double We = Wa + 1.2 / (14.5 * Lam);                          // 1.2 kg of water per kg of fuel burnt
		double Best = 0.0;
		for (int I = 0; I < 40; ++I)                                         // the mixing line: from almost all ambient air to a tenth exhaust
		{
			const double F = 0.0005 * std::pow(1.2, I);                      // 0.0005 .. 0.55
			if (F > 0.6) break;
			const double W = Wa + F * (We - Wa), T = Ta + F * (Te - Ta);
			Best = std::max(Best, W - SaturationMixingRatio(T, P));
		}
		return Best;
	}

	double Smoke::JetSpeed(double ExitSpeed, double Diameter, double X)
	{
		const double U0 = std::max(0.0, Fin(ExitSpeed, 0.0)), D = std::max(1e-3, Fin(Diameter, 0.127)), Xx = Fin(X, 0.0);
		if (Xx <= 6.2 * D) return U0;                                        // the potential core: where 6.2 d0 / x reaches 1 the law takes over
		return U0 * 6.2 * D / Xx;
	}

	double Smoke::BuoyancyFlux(double ExitSpeed, double Diameter, double ExhTempK, double AmbTempK)
	{
		const double Te = std::max(1.0, Fin(ExhTempK, 400.0)), Ta = Cl(Fin(AmbTempK, 293.0), 1.0, Te);
		const double D = std::max(0.0, Fin(Diameter, 0.127)), V = std::max(0.0, Fin(ExitSpeed, 0.0));
		return G * V * D * D / 4.0 * (Te - Ta) / Te;
	}

	double Smoke::BriggsRise(double Flux, double X, double WindSpeed)
	{
		const double F = std::max(0.0, Fin(Flux, 0.0)), Xx = std::max(0.0, Fin(X, 0.0)), U = std::max(0.5, Fin(WindSpeed, 0.5));      // under 0.5 m/s the bent-over law is meaningless
		return 1.6 * std::cbrt(F) * std::pow(Xx, 2.0 / 3.0) / U;
	}

	// ------------------------------------------------------------------------------------------------ the engine

	Smoke::Smoke(const EngineSpec& InSpec) : S(Clean(InSpec)) { Reset(Ambient()); }

	void Smoke::Reset(const Ambient& A, double InCoolantC)
	{
		const double Ta = Cl(Fin(A.TempC, 20.0), -60.0, 60.0);
		CoolantC = (std::isfinite(InCoolantC) && InCoolantC >= 0.0) ? Cl(InCoolantC, -60.0, 110.0) : Ta;
		O = Out();
		O.CoolantC = CoolantC;
		O.ExitTempC = Ta;
		BoostEst = 0.0;
		StartT = 99.0; StartCold = 0.0; SinceStart = 99.0; OffT = 99.0;
		bWasRunning = false; bEmitState = false;
		for (auto& Row : Sm) Row[0] = Row[1] = 0.0;
	}

	const Out& Smoke::Step(const In& I, const Ambient& AIn)
	{
		const double DtRaw = Fin(I.Dt, 0.0);
		if (!(DtRaw > 0.0)) return O;
		const double Dt = std::min(DtRaw, 0.25);
		const ClassParams& C = ClassOf(S.SmokeClass);

		// ---- foreign numbers brought into range
		const double Ta = Cl(Fin(AIn.TempC, 20.0), -60.0, 60.0), Rh = Cl01(Fin(AIn.Humidity01, 0.5)), Alt = Cl(Fin(AIn.AltitudeM, 0.0), -500.0, 9000.0);
		const double Rpm = Cl(Fin(I.Rpm, 0.0), 0.0, 1.5 * S.RedlineRpm);
		const double Pedal = Cl01(Fin(I.Pedal, 0.0));
		const double Speed = Cl(std::fabs(Fin(I.SpeedMs, 0.0)), 0.0, 80.0);
		const double Rho = AirDensityRatio(Alt), P = PressureHpa(Alt);
		const double AltPower = (std::isfinite(I.AltPower) && I.AltPower >= 0.0) ? Cl(I.AltPower, 0.3, 1.0)
			: Cl(1.0 - S.AltitudePowerLossPerKm * std::max(0.0, (Alt - S.AltitudeFullPowerM) / 1000.0), 0.4, 1.0);

		const bool bFuelOn = I.bEngineRunning && Rpm >= 0.35 * S.IdleRpm;
		const double RpmNorm = Cl01((Rpm - S.IdleRpm) / std::max(1.0, S.RedlineRpm - S.IdleRpm));

		// ---- the turbo: given by the vehicle core, or the core's own law (fuel x 1.2 x the exhaust flow of some rpm, spools up over the lag, runs down over a second)
		const double FuelForBoost = (bFuelOn && !I.bShifting) ? Pedal : 0.0;
		if (!S.bTurbo) BoostEst = 1.0;
		else if (std::isfinite(I.Boost) && I.Boost >= 0.0) BoostEst = Cl01(I.Boost);
		else
		{
			const double Target = Cl(FuelForBoost * 1.2, 0.0, 1.0) * Cl((Rpm - S.IdleRpm) / 500.0, 0.0, 1.0);
			if (Target > BoostEst) BoostEst = std::min(Target, BoostEst + Dt / S.TurboLag);
			else BoostEst += (Target - BoostEst) * Cl01(Dt / 1.0);
		}
		const double B = Cl01(BoostEst);

		// ---- the fuel injected (as a share of the sea-level full-load torque at this rpm) and the air it meets
		const double P0 = (bFuelOn && !I.bShifting) ? Pedal : 0.0;
		const bool bOverrun = bFuelOn && (I.bEngineBrake || (Pedal < 0.02 && Rpm > S.IdleRpm + 120.0));      // the control cuts the fuel above idle with the pedal up
		double Q = 0.0;
		if (bFuelOn && !I.bShifting && !bOverrun)
		{
			const double Lim = S.bTurbo ? Lerp(S.TurboOffTorque, 1.0, B) : 1.0;         // the torque the boost lets the injection use: the core's smoke limiter
			const double FuelAlt = 1.0 - (1.0 - AltPower) * (1.0 - C.AltSens);       // the share of the engine's power derate in thin air that the fuel system follows: a mechanical pump does not know the altitude (the excess fuel is soot), an electronic one does
			const double QCap = std::min(P0, Lim) * FuelAlt;
			Q = QCap + (1.0 - C.LimiterQuality) * std::max(0.0, P0 * FuelAlt - QCap);   // a pump without a limiter gives what the pedal asks: the excess only makes soot
			Q = std::max(Q, 0.06 + 0.07 * RpmNorm);                                       // the idle governor's fuel: about 7 kW of friction at 650 rpm against the 98 kW of the full-load torque there (lambda about 7 at idle)
		}
		const double A = AltPower * (S.bTurbo ? Lerp(S.TurboOffTorque, 1.0, B) : 1.0);                // the air: the core's derate stands for the thin air (it follows the density above the rated altitude)
		const double RRpm = Lerp(0.88, 1.0, Smooth((Rpm - S.IdleRpm) / std::max(1.0, 1.1 * S.PeakTorqueRpm - S.IdleRpm)));    // low rpm = low boost = rich
		const double Lambda = Q > 1e-4 ? Cl(C.LambdaFull * RRpm * A / Q, 0.5, 99.0) : 99.0;

		// ---- the engine's temperature
		const double Omega = Rpm * 2.0 * Pi / 60.0;
		if (bFuelOn)
		{
			const double Pbrake = Cl01(Q) * S.PeakTorqueNm * Omega;                      // W
			const double PFuel = Pbrake / 0.38;
			const double PIdle = 20000.0 * (Rpm / S.IdleRpm);
			const double Heat = 0.075 * PIdle + 0.007 * PFuel;                            // W into the block and the coolant
			const double Loss = (33.0 + 1.0 * Speed) * (CoolantC - Ta) + 1500.0 * std::max(0.0, CoolantC - 82.0);
			CoolantC += (Heat - Loss) / 30000.0 * Dt;                                    // 30 kJ/K
		}
		else CoolantC += -(33.0 + 1.0 * Speed) * (CoolantC - Ta) / 30000.0 * Dt * 0.5;       // the engine cools slowly with the fuel off
		CoolantC = Cl(CoolantC, -60.0, 110.0);
		const double CCold = Cl01((60.0 - CoolantC) / 45.0);

		// ---- the cloud when the engine catches
		const bool bRisingEdge = bFuelOn && !bWasRunning;
		bool bPuff = false;
		SinceStart += Dt;
		if (bRisingEdge && SinceStart > 3.0) { StartT = 0.0; StartCold = CCold; SinceStart = 0.0; bPuff = true; }
		else StartT += Dt;
		if (!bFuelOn) StartT = 99.0;
		bWasRunning = bFuelOn;

		// ---- the exhaust stream
		const double Vd = 4.0 * Pi * S.PeakTorqueNm / 2.2e6;                              // m3, from the torque at 22 bar bmep
		const double PR = S.bTurbo ? 1.0 + 1.4 * B : 1.0;
		const double MAir = bFuelOn ? 1.2 * Rho * Vd * (Rpm / 120.0) * 0.85 * PR : 0.0;
		const double MFuel = (Lambda < 90.0) ? MAir / (14.5 * Lambda) : 0.0;
		double TeC = Q > 1e-4 ? 160.0 + 360.0 * std::pow(Cl01(Q), 0.7) : Lerp(Ta, 90.0, 0.7);
		TeC = Ta + (TeC - Ta) * (1.0 - 0.55 * CCold);                                       // a cold exhaust system takes heat out of the gas
		const double RhoE = P * 100.0 / (287.0 * (TeC + 273.15));
		const double Area = Pi * 0.25 * S.PipeDiameterM * S.PipeDiameterM;
		const double MEx = MAir + MFuel;
		const double ExitSpeed = bFuelOn ? Cl(MEx / (RhoE * Area), 0.0, 150.0) : 0.0;

		// ---- the smoke by cause (the target of this frame, m^-1 at the pipe)
		double Target[5] = {};
		if (bFuelOn)
		{
			if (Q > 1e-4) Target[0] = Cl(C.SootMul * C.Filter * (BaseSoot + SootK(Lambda)), 0.0, MaxSoot);
			Target[1] = Q > 1e-4 ? C.ColdWhite * CCold * 2.0 * (1.0 - 0.65 * Cl01(2.0 * Q)) : 0.0;
			Target[2] = C.OilBlue * ((bOverrun ? 0.45 : 0.0) + 0.5 * CCold + 0.12);
			const double Cond = Condensate(Ta, Rh, P, TeC, Lambda);
			Target[3] = VapourGain * Cond;
			Target[4] = (StartT < 6.0) ? C.StartBurst * (0.6 + 1.4 * StartCold) * std::exp(-StartT / 1.8) : 0.0;
		}
		for (int K = 0; K < 5; ++K)
		{
			const double A1 = 1.0 - std::exp(-Dt / (Target[K] > Sm[K][0] ? RiseTau : FallTau));
			Sm[K][0] += (Target[K] - Sm[K][0]) * A1;
			const double A2 = 1.0 - std::exp(-Dt / (Sm[K][0] > Sm[K][1] ? RiseTau : FallTau));
			Sm[K][1] += (Sm[K][0] - Sm[K][1]) * A2;
			if (!(Sm[K][1] > 1e-5)) Sm[K][1] = Sm[K][1] > 0.0 ? Sm[K][1] : 0.0;
		}

		// ---- the output
		O.Lambda = Lambda;
		O.KSoot = Sm[0][1]; O.KWhite = Sm[1][1]; O.KBlue = Sm[2][1]; O.KVapour = Sm[3][1]; O.KStart = Sm[4][1];
		O.KTotal = O.KSoot + O.KWhite + O.KBlue + O.KVapour + O.KStart;
		O.Opacity0 = 1.0 - std::exp(-O.KTotal * S.PipeDiameterM);
		O.Ringelmann = Cl(O.Opacity0 / 0.2, 0.0, 5.0);
		if (O.KTotal > 1e-6)
		{
			const double* StartTint = StartCold > 0.4 ? TintWhite : TintGrey;
			const double W[5] = { O.KSoot, O.KWhite, O.KBlue, O.KVapour, O.KStart };
			const double* T[5] = { TintSoot, TintWhite, TintBlue, TintVapour, StartTint };
			for (int Ch = 0; Ch < 3; ++Ch)
			{
				double Sum = 0.0;
				for (int K = 0; K < 5; ++K) Sum += W[K] * T[K][Ch];
				O.Tint[Ch] = Cl01(Sum / O.KTotal);
			}
		}
		if (bEmitState) { if (O.Opacity0 < 0.018) bEmitState = false; }
		else if (O.Opacity0 > 0.03) bEmitState = true;
		O.bEmitting = bEmitState;
		O.SpawnRate = O.bEmitting ? Cl(40.0 + 4.0 * Speed, 40.0, 110.0) : 0.0;     // QA 2026-10-28: 10 + 2.5 v left detached dots; 40 puffs a second at least lay a continuous plume
		O.ExitSpeedMs = ExitSpeed;
		O.ExitTempC = TeC;
		O.BuoyancyAccel = Cl(G * (TeC - Ta) / (TeC + 273.15), 0.0, 10.0);
		O.ExhaustKgS = MEx;
		O.CoolantC = CoolantC;
		O.Boost = B;
		O.bStartPuff = bPuff;
		return O;
	}

	// ------------------------------------------------------------------------------------------------ traffic

	double TrafficPedal(const TrafficIn& I)
	{
		const double M = Cl(Fin(I.MassKg, 12000.0), 500.0, 80000.0), V = Cl(std::fabs(Fin(I.SpeedMs, 0.0)), 0.0, 60.0);
		const double Pw = Cl(Fin(I.PowerKw, 200.0), 10.0, 800.0) * 1000.0;
		const double Grade = Cl(Fin(I.GradeFrac, 0.0), -0.4, 0.4), A = Cl(Fin(I.AccelMs2, 0.0), -10.0, 5.0);
		if (V < 0.3 && A < 0.05) return 0.0;                                             // standing, held by the brakes: the engine idles
		const double F = M * (A + G * Grade + 0.008 * G) + 0.5 * 1.2 * 5.0 * V * V;
		if (F <= 0.0) return 0.0;
		const double Fmax = std::min(Pw * 0.85 / std::max(V, 3.0), 0.28 * M * G);
		return Cl01(F / Fmax);
	}

	In TrafficToIn(const TrafficIn& I, const EngineSpec& InS)
	{
		const EngineSpec S = Clean(InS);
		In Out;
		Out.Dt = I.Dt;
		Out.bEngineRunning = I.bEngineRunning;
		const double V = Cl(std::fabs(Fin(I.SpeedMs, 0.0)), 0.0, 60.0);
		Out.SpeedMs = V;
		// an automatic box keeps the engine in the middle of its range once the clutch is shut: 0.55 rated at a crawl up to 0.85 at 22 m/s
		Out.Rpm = V < 0.3 ? S.IdleRpm : Lerp(std::max(S.IdleRpm * 1.4, 0.55 * S.RatedRpm), 0.85 * S.RatedRpm, Cl01(V / 22.0));
		Out.Pedal = TrafficPedal(I);
		Out.Boost = -1.0;
		return Out;
	}
}

namespace HtsSmoke
{
	namespace
	{
		struct Entry { const char* Id; VehicleSmoke V; };

		constexpr VehicleSmoke Side(int Cls, double X, double Y, double Z, double D) { return VehicleSmoke{ Cls, Layout::SideBack, true, X, Y, Z, D, 0.0, 0.0, 0.0 }; }
		constexpr VehicleSmoke Stk(int Cls, double X, double Y, double Z, double D) { return VehicleSmoke{ Cls, Layout::Stack, true, X, Y, Z, D, 0.0, 0.0, 0.0, false }; }
		constexpr VehicleSmoke StkDrawn(int Cls, double X, double Y, double Z, double D) { return VehicleSmoke{ Cls, Layout::Stack, true, X, Y, Z, D, 0.0, 0.0, 0.0, true }; }
		constexpr VehicleSmoke Rear(int Cls, double D, double Nm, double Kw, double Kg) { return VehicleSmoke{ Cls, Layout::RearLow, false, 0.0, 0.0, 0.0, D, Nm, Kw, Kg }; }
		constexpr VehicleSmoke Clean() { return VehicleSmoke{ 0, Layout::None, false, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 }; }

		// The rig reports of the Unity export (Loc_Exhaust, x right, y up, z forward) as vehicle space (X forward, Y right, Z up): the Yak family (1.6, 1.1, 0.9), the Markhor (0.823, 1.004, 0.9), the Monal (0.75, 1.27, 3.5).
		// Classes (Research/EXHAUST_SMOKE_REFERENCE.md section 6): 0 BS-VI with a filter, 1 BS-IV, 2 BS-III serviced, 3 old, 4 smoker. The 2026 fleet of Kumaon: new trucks and cars are 0-1, most lorries 2, the old hill buses and
		// army / open lorries 3. Petrol cars and the bike: nothing to draw (Layout::None). The traffic engines are described by a torque, power and mass class only for the smoke core's flow and pedal estimate.
		const Entry Table[] = {
			{ "heavy_tahr",       StkDrawn(2, 1.44, 1.12, 3.6, 0.10) },     // a modern 6x4: a drawn vertical stack in the 0.3 m gap between the cab (rear wall x 1.6) and the bed (front x 1.28), above the tarp (3.26 m) (QA 2026-10-28: the low side pipe under the bed hid the first metres of the plume)
			{ "heavy_yak",        Side(2, 1.6, 1.1, 0.9, 0.10) },
			{ "heavy_yak_dump",   Side(2, 1.6, 1.1, 0.9, 0.10) },
			{ "heavy_yak_tanker", Side(2, 1.6, 1.1, 0.9, 0.10) },
			{ "heavy_yak_cement", Side(2, 1.6, 1.1, 0.9, 0.10) },
			{ "heavy_yak_mixer",  Side(2, 1.6, 1.1, 0.9, 0.10) },
			{ "heavy_markhor",     Side(2, 0.823, 1.004, 0.9, 0.10) },
			{ "artic_monal",          Stk(1, 0.75, 1.27, 3.5, 0.127) },
			{ "traffic_autorickshaw_a",    Rear(1, 0.035, 60.0, 8.0, 800.0) },
			{ "traffic_bike_commuter_a",   Clean() },
			{ "traffic_bike_sport_a",      Clean() },
			{ "traffic_bus_city_a",        Rear(1, 0.09, 900.0, 150.0, 14000.0) },
			{ "traffic_bus_hill_a",        Rear(3, 0.09, 650.0, 110.0, 9000.0) },
			{ "traffic_car_hatch_a",       Clean() },
			{ "traffic_car_hatch_b",       Clean() },
			{ "traffic_car_hatch_c",       Clean() },
			{ "traffic_car_mpv_a",         Rear(1, 0.05, 300.0, 75.0, 1900.0) },
			{ "traffic_car_mpv_b",         Rear(1, 0.05, 300.0, 75.0, 1900.0) },
			{ "traffic_car_suv_a",         Rear(1, 0.05, 280.0, 70.0, 1900.0) },
			{ "traffic_car_suv_b",         Rear(1, 0.05, 280.0, 70.0, 1900.0) },
			{ "traffic_car_suv_c",         Rear(1, 0.05, 280.0, 70.0, 1900.0) },
			{ "traffic_roller_road_a",     Rear(3, 0.08, 500.0, 80.0, 9000.0) },
			{ "traffic_scooter_a",         Clean() },
			{ "traffic_truck_army_a",      Rear(3, 0.10, 1100.0, 170.0, 11000.0) },
			{ "traffic_truck_goods_a",     Rear(2, 0.10, 800.0, 130.0, 10000.0) },
			{ "traffic_truck_goods_b",     Rear(2, 0.10, 800.0, 130.0, 10000.0) },
			{ "traffic_truck_lorry_box_a", Rear(2, 0.10, 900.0, 140.0, 11000.0) },
			{ "traffic_truck_lorry_open_a", Rear(3, 0.10, 900.0, 140.0, 11000.0) },
			{ "traffic_truck_medium_a",    Rear(2, 0.08, 500.0, 90.0, 6000.0) },
			{ "traffic_truck_tempo_a",     Rear(2, 0.06, 250.0, 55.0, 3500.0) },
			{ "traffic_van_ambulance_a",   Rear(1, 0.05, 300.0, 75.0, 2400.0) },
			{ "traffic_van_cargo_a",       Rear(2, 0.06, 250.0, 55.0, 3000.0) },
			{ "traffic_van_mini_a",        Rear(1, 0.045, 150.0, 40.0, 1500.0) },
			{ "traffic_van_panel_a",       Rear(1, 0.05, 250.0, 60.0, 2200.0) },
			{ "traffic_van_panel_b",       Rear(1, 0.05, 250.0, 60.0, 2200.0) },
			{ "traffic_van_panel_c",       Rear(1, 0.05, 250.0, 60.0, 2400.0) },
			{ "traffic_van_traveller_a",   Rear(1, 0.05, 300.0, 75.0, 2600.0) },
		};
		constexpr int TableN = static_cast<int>(sizeof(Table) / sizeof(Table[0]));

		bool Same(const char* A, const char* B)
		{
			if (!A || !B) return false;
			while (*A && *B) { if (*A != *B) return false; ++A; ++B; }
			return *A == *B;
		}
	}

	VehicleSmoke SmokeOfVehicle(const char* VehicleId)
	{
		for (const Entry& E : Table)
			if (Same(E.Id, VehicleId)) return E.V;
		return Rear(2, 0.06, 300.0, 70.0, 3000.0);
	}

	int SmokeTableCount() { return TableN; }
	const char* SmokeTableId(int Index) { return Index >= 0 && Index < TableN ? Table[Index].Id : ""; }

	void PipePosition(const VehicleSmoke& V, double Length, double Width, double Height, double Out[3])
	{
		if (V.bHasPos) { Out[0] = V.X; Out[1] = V.Y; Out[2] = V.Z; return; }
		const double L = Cl(Fin(Length, 4.0), 0.5, 30.0), W = Cl(Fin(Width, 1.8), 0.3, 4.0), H = Cl(Fin(Height, 1.6), 0.3, 6.0);
		switch (V.Where)
		{
		case Layout::Stack: Out[0] = 0.28 * L; Out[1] = 0.45 * W; Out[2] = 0.9 * H; return;           // behind the cab, as high as the cab roof
		case Layout::SideBack: Out[0] = 0.1 * L; Out[1] = 0.5 * W; Out[2] = 0.35; return;
		default: Out[0] = -0.5 * L + 0.05; Out[1] = 0.36 * W; Out[2] = std::min(0.40, 0.25 * H); return;   // the tail pipe: at the rear end on the right, low
		}
	}

	void PipeDirection(Layout L, double Out[3])
	{
		double X = 0.0, Y = 0.0, Z = 0.0;
		switch (L)
		{
		case Layout::Stack: Z = 1.0; break;
		case Layout::SideBack: X = -0.85; Y = 0.3; Z = -0.12; break;       // back, a little out, a little down (the Unity rig's pipe)
		case Layout::RearLow: X = -1.0; Z = 0.05; break;
		default: Z = 1.0; break;
		}
		const double N = std::sqrt(X * X + Y * Y + Z * Z);
		Out[0] = X / N; Out[1] = Y / N; Out[2] = Z / N;
	}

	double WakeCarry(double SpeedMs)
	{
		return 0.45 * Cl01(std::fabs(Fin(SpeedMs, 0.0)) / 4.0);        // shortcut: one number for the whole body length, upgrade when the stack of a lorry (behind the cab, in the free stream) needs its own
	}

	bool StackMeshFits(double WidthXCm, double WidthYCm, double LengthCm)
	{
		auto Near = [](double V, double Want, double Tol) { return std::isfinite(V) && std::fabs(V - Want) <= Tol; };
		return Near(LengthCm, 270.0, 27.0) && std::isfinite(WidthXCm) && WidthXCm > 5.0 && WidthXCm <= 50.0 && std::isfinite(WidthYCm) && WidthYCm > 5.0 && WidthYCm <= 50.0;
	}

	double NightTintScale(double Darkness01)
	{
		if (std::isnan(Darkness01)) return 1.0;                          // unknown light: the old look, not a black plume
		const double D = std::min(1.0, std::max(0.0, Darkness01));
		return 1.0 - 0.97 * D;                                           // shortcut: the puffs are pre-lit in the flipbook, so this only dims them (no light from the truck own lamps), upgrade with a lit material
	}

	double VisibleK(const Out& O)
	{
		auto P = [](double V) { return Cl(Fin(V, 0.0), 0.0, 1000.0); };
		return P(O.KSoot) + 0.35 * P(O.KWhite) + P(O.KBlue) + P(O.KVapour) + P(O.KStart);
	}

	double VisibleTau0(double KTotal, double PipeDiameterM)
	{
		const double Phys = Cl(Fin(KTotal, 0.0), 0.0, 1000.0) * Cl(Fin(PipeDiameterM, 0.1), 0.0, 0.3);
		return std::min(3.0, 1.8 * std::pow(Phys, 0.95));
	}

	double PuffScale(double PipeDiameterM, double ExhaustKgS)
	{
		const double D = Cl(Fin(PipeDiameterM, 0.127), 0.02, 0.3);
		const double Flow = Cl01(Fin(ExhaustKgS, 0.0) / 0.35);
		return (D / 0.127) * 0.9 * Lerp(0.8, 1.15, Flow);              // 0.9: the head 2026-10-28, 1.5-2.5 m after 2-3 s (1.4 gave 3.2 m at 22 km/h, 0.55 left dots)
	}
}
