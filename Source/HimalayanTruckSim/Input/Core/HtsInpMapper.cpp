#include "Input/Core/HtsInpMapper.h"

#include <algorithm>
#include <cmath>

namespace HtsInp
{
	namespace
	{
		double MpFin01(double V) { return std::isfinite(V) ? std::clamp(V, 0.0, 1.0) : 0.0; }
		double MpFin11(double V) { return std::isfinite(V) ? std::clamp(V, -1.0, 1.0) : 0.0; }
	}

	Merged Merge(const DriveFrame& F, double KeyThrottle, double KeyBrake, double KeyClutch, double KeySteerAxis)
	{
		Merged R;
		R.Throttle = MpFin01(KeyThrottle);
		R.Brake = MpFin01(KeyBrake);
		R.Clutch = MpFin01(KeyClutch);
		if (F.bHasThrottle) R.Throttle = std::max(R.Throttle, MpFin01(F.Throttle));
		if (F.bHasBrake) R.Brake = std::max(R.Brake, MpFin01(F.Brake));
		if (F.bHasClutch) R.Clutch = std::max(R.Clutch, MpFin01(F.Clutch));
		const double Key = MpFin11(KeySteerAxis);
		if (std::fabs(Key) > 0.01 || !F.bHasSteer) R.Steer = Key;
		else { R.Steer = MpFin11(F.Steer); R.bSteerAbsolute = F.bSteerAbsolute; }
		return R;
	}

	void Mapper::Reset()
	{
		*this = Mapper();
	}

	DriveFrame Mapper::Update(double DtIn, const InputProfile& P, const SlotTable& Slots, const Sampler& Sample, const VehicleFeedback& Feed)
	{
		DriveFrame F;
		const double Dt = std::isfinite(DtIn) ? std::clamp(DtIn, 0.0, 0.25) : 0.0;
		bool bLostNow = false, bMoved = false;

		// every bound axis: calibrated while its device is there, faded to neutral when it is not
		for (int I = 0; I < static_cast<int>(Role::Count); ++I)
		{
			const Role R = static_cast<Role>(I);
			Chan& Ch = C[I];
			const auto It = P.Axes.find(R);
			if (It == P.Axes.end()) { Ch = Chan(); continue; }
			AxisCal Cal = It->second.Cal;
			Sanitise(Cal);
			Cal.Mode = RoleMode(R);
			double Raw = 0.0;
			const std::string Key = ResolveKey(It->second.Src, Slots);
			const bool bPresent = !Key.empty() && Sample && Sample(Key, Raw);
			bool bLost = !bPresent;
			if (bPresent && std::isfinite(Raw))
			{
				if (Ch.bLostReported) { Ch.St = AxisState(); Ch.bLostReported = false; }      // the device is back: start the filter afresh
				Ch.Out = Apply(Cal, Ch.St, Raw);
				Ch.bLive = true;
			}
			else if (bPresent)                                                                // NaN or infinity: hold the last value for a moment, then count the axis as lost
			{
				const double Held = Apply(Cal, Ch.St, Raw);
				if (Ch.St.BadFrames < LostAfterBadFrames) { if (Ch.bLive) Ch.Out = Held; }
				else bLost = true;
			}
			if (bLost && Ch.bLive)
			{
				if (!Ch.bLostReported) { Ch.bLostReported = true; bLostNow = true; }
				Ch.Out = std::copysign(std::max(0.0, std::fabs(Ch.Out) - FadeRatePerS * Dt), Ch.Out);
				if (Ch.Out == 0.0) Ch.bLive = false;
			}
			if (Ch.bLive && std::fabs(Ch.Out - Ch.Prev) > 0.02) bMoved = true;
			Ch.Prev = Ch.Out;
		}
		F.bDeviceLost = bLostNow;
		F.bActivity = bMoved;

		const Chan& Steer = C[static_cast<int>(Role::Steer)];
		const Chan& Throttle = C[static_cast<int>(Role::Throttle)];
		const Chan& Brake = C[static_cast<int>(Role::Brake)];
		const Chan& Clutch = C[static_cast<int>(Role::Clutch)];
		const Chan& Hand = C[static_cast<int>(Role::Handbrake)];
		const Chan& Comb = C[static_cast<int>(Role::Combined)];

		if (Steer.bLive)
		{
			F.bHasSteer = true;
			F.bSteerAbsolute = true;
			F.Steer = WheelToSteer(P.Steer, Steer.Out, Feed.SpeedMs);
		}
		if (Comb.bLive)
		{
			const auto It = P.Axes.find(Role::Combined);
			const PedalPair Pair = SplitCombined(Comb.Out, It == P.Axes.end() || It->second.bThrottleIsPositive);
			F.bHasThrottle = F.bHasBrake = true;
			F.Throttle = Pair.Throttle;
			F.Brake = Pair.Brake;
		}
		if (Throttle.bLive) { F.bHasThrottle = true; F.Throttle = MpFin01(Throttle.Out); }
		if (Brake.bLive) { F.bHasBrake = true; F.Brake = MpFin01(Brake.Out); }
		if (Clutch.bLive) { F.bHasClutch = true; F.Clutch = MpFin01(Clutch.Out); }
		if (Hand.bLive) { F.bHasHandbrake = true; F.Handbrake = MpFin01(Hand.Out); }

		// the shifter: the lever's position, and a gear request while the truck has not taken it
		if (!P.Shifter.Present()) { Shifter.Reset(); GearTimer = 0.0; return F; }
		ShifterRead Read;
		bool bAnyKey = false;
		auto Down = [&](const Source& S)
		{
			double V = 0.0;
			const std::string Key = ResolveKey(S, Slots);
			if (Key.empty() || !Sample || !Sample(Key, V)) return false;
			bAnyKey = true;
			return std::isfinite(V) && V > 0.5;
		};
		for (const Source& G : P.Shifter.Gates) Read.Gates.push_back(Down(G));
		Read.bReverse = !P.Shifter.Reverse.Empty() && Down(P.Shifter.Reverse);
		Read.bRangeHigh = !P.Shifter.Range.Empty() && Down(P.Shifter.Range);
		Read.bSplitHigh = !P.Shifter.Split.Empty() && Down(P.Shifter.Split);
		if (!bAnyKey) { Shifter.Reset(); GearTimer = 0.0; return F; }       // the lever is gone: the truck keeps the gear it has

		ShifterConfig Cfg = P.Shifter.Cfg;
		Cfg.Positions = static_cast<int>(P.Shifter.Gates.size());
		Shifter.Update(Dt, Cfg, Read);
		F.LeverGear = Shifter.Gear();
		F.bShifterInvalid = Shifter.bInvalid();
		const bool bClutchOk = !Feed.bClutchRequired || F.LeverGear == 0 || Feed.bClutchDown || (F.bHasClutch && F.Clutch >= ClutchBite);   // neutral always goes; a gear only past the bite point of the driveline
		if (F.LeverGear != Feed.CurrentGear && bClutchOk && !Feed.bShifting)
		{
			GearTimer -= Dt;
			if (GearTimer <= 0.0) { F.GearRequest = F.LeverGear; GearTimer = GearRepeatS; LastRequested = F.LeverGear; }
		}
		else GearTimer = 0.0;
		return F;
	}
}
