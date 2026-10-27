#include "Input/Core/HtsInpFfb.h"

#include <algorithm>
#include <cmath>

namespace HtsInp
{
	namespace
	{
		double FfFin(double V, double Default = 0.0) { return std::isfinite(V) ? V : Default; }
		double FfClamp01(double V) { return std::clamp(V, 0.0, 1.0); }
	}

	bool Sanitise(FfbSettings& S)
	{
		const FfbSettings Def;
		bool bChanged = false;
		auto Fix = [&](double& V, double Default, double Lo, double Hi)
		{
			const double Old = V;
			V = std::isfinite(V) ? std::clamp(V, Lo, Hi) : Default;
			if (V != Old) bChanged = true;
		};
		Fix(S.Strength, Def.Strength, 0.0, 1.0);
		Fix(S.SelfAlign, Def.SelfAlign, 0.0, 2.0);
		Fix(S.Road, Def.Road, 0.0, 1.0);
		Fix(S.Engine, Def.Engine, 0.0, 1.0);
		Fix(S.Curb, Def.Curb, 0.0, 1.0);
		Fix(S.Collision, Def.Collision, 0.0, 1.0);
		Fix(S.Damping, Def.Damping, 0.0, 1.0);
		Fix(S.Spring, Def.Spring, 0.0, 1.0);
		Fix(S.PadVibration, Def.PadVibration, 0.0, 1.0);
		Fix(S.MaxForce, Def.MaxForce, 0.2, FfbHardCap);
		return bChanged;
	}

	double EngineVibrationHz(double Rpm)
	{
		if (!std::isfinite(Rpm) || Rpm < 0.0) return 20.0;
		return std::clamp(3.0 * Rpm / 60.0, 20.0, 60.0);
	}

	double RoughnessEstimator::Update(double Dt, const double* Loads, int Count)
	{
		if (!Loads || Count <= 0) { N = 0; Smooth = 0.0; return 0.0; }
		if (!std::isfinite(Dt) || Dt <= 0.0) return Smooth;
		Dt = std::min(Dt, 0.25);
		const int Wheels = std::min(Count, MaxWheels);
		double L[MaxWheels];
		for (int I = 0; I < Wheels; ++I) L[I] = std::isfinite(Loads[I]) ? std::clamp(Loads[I], 0.0, 1.0e7) : 0.0;
		if (Wheels != N) { for (int I = 0; I < Wheels; ++I) Low[I] = L[I]; N = Wheels; }
		const double Alpha = 1.0 - std::exp(-Dt / 0.1);
		double MeanLow = 0.0;
		for (int I = 0; I < Wheels; ++I) MeanLow += Low[I];
		MeanLow /= Wheels;
		double Rel = 0.0;
		for (int I = 0; I < Wheels; ++I)
		{
			const double Dev = std::fabs(L[I] - Low[I]);
			Rel += Dev / std::max({ Low[I], 0.25 * MeanLow, 1000.0 });
			Low[I] += Alpha * (L[I] - Low[I]);
		}
		Rel /= Wheels;
		const double Inst = FfClamp01((Rel - 0.02) / 0.18);
		Smooth += (Inst - Smooth) * (1.0 - std::exp(-Dt / (Inst > Smooth ? 0.03 : 0.25)));
		Smooth = FfClamp01(Smooth);
		return Smooth;
	}

	void FfbModel::Reset()
	{
		*this = FfbModel();
	}

	FfbOut FfbModel::Step(const FfbSettings& Given, const FfbInput& In)
	{
		FfbOut O;
		if (!std::isfinite(In.Dt) || In.Dt <= 0.0) return O;
		if (In.Dt > FfbStallS) { Reset(); return O; }
		const double Dt = In.Dt;
		FfbSettings S = Given;
		Sanitise(S);

		const double Speed = std::max(0.0, FfFin(In.SpeedMs));
		const double Rpm = std::max(0.0, FfFin(In.EngineRpm));
		const double Rough = FfClamp01(FfFin(In.RoadRoughness));
		const double Ref = FfFin(In.SatRefNm) > 1.0 ? In.SatRefNm : 1500.0;
		const double SpeedF = FfClamp01(Speed / 5.0);

		// pulses: a new impact takes the larger of the old and the new strength and flips the side the jolt pushes to
		const double Impact = std::clamp(FfFin(In.ImpactMs), 0.0, 100.0);
		ImpactEnv *= std::exp(-Dt * 6.0);
		JoltEnv *= std::exp(-Dt * 12.0);
		if (Impact > 0.5) { ImpactEnv = std::max(ImpactEnv, FfClamp01(Impact / 10.0)); JoltSign = -JoltSign; }
		JoltEnv = std::max(JoltEnv, FfClamp01(FfFin(In.Curb)));

		double Target = 0.0;
		if (In.bPaused)
		{
			ImpactEnv = JoltEnv = 0.0;
		}
		else
		{
			if (S.bEnabled)
			{
				const double X = In.bOnGround ? FfFin(In.SelfAligningNm) / Ref * S.SelfAlign : 0.0;
				const double Soft = std::clamp(std::tanh(2.0 * std::clamp(X, -50.0, 50.0)) / std::tanh(2.0), -1.0, 1.0);
				const double Jolt = JoltSign * (ImpactEnv * S.Collision + JoltEnv * S.Curb);
				Target = (Soft + Jolt) * S.Strength * (S.bInvert ? -1.0 : 1.0);
				if (std::fabs(Target) > S.MaxForce) { O.bClipped = true; Target = std::clamp(Target, -S.MaxForce, S.MaxForce); }

				O.Spring = S.Spring * FfClamp01(1.0 - Speed / 8.0);
				O.Damper = S.Damping * (1.0 - 0.6 * FfClamp01(Speed / 15.0));
				O.Road.Amp = FfClamp01(S.Road * Rough * SpeedF * S.Strength);
				O.Road.Hz = std::clamp(15.0 + 1.5 * Speed, 15.0, 60.0);
				if (In.bEngineRunning) O.Engine.Amp = FfClamp01(S.Engine * 0.25 * S.Strength * (0.5 + 0.5 * FfClamp01(Rpm / 2000.0)));
				O.Engine.Hz = EngineVibrationHz(Rpm);
			}
			const double Low = 0.5 * Rough * SpeedF + (In.bBrakeLock ? 0.5 : 0.0) + 0.8 * ImpactEnv + 0.5 * JoltEnv;
			const double High = (In.bEngineRunning ? 0.25 * (0.5 + 0.5 * FfClamp01(Rpm / 2000.0)) : 0.0) + 0.4 * Rough * SpeedF;
			O.PadLow = FfClamp01(Low * S.PadVibration);
			O.PadHigh = FfClamp01(High * S.PadVibration);
		}

		const double Step = FfbSlewPerS * Dt;
		LastConstant += std::clamp(Target - LastConstant, -Step, Step);
		O.Constant = LastConstant;
		return O;
	}
}
