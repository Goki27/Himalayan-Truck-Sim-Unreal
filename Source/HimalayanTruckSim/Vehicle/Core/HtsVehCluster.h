// The instrument cluster of the drive HUD, decided in plain C++ (Tests/VehicleCore, Test_Cluster.cpp): needle angles, tick marks, the speedometer and tachometer scales, the tachometer bands of the
// loaded vehicle, the gear text, a critically damped needle, the layout at every screen size, the lamps, the key-help fade and the night brightness. The HUD (Vehicle/HtsDriveCluster.cpp) only
// draws what is decided here; every number it shows comes from the sim output (no fakes). Producer 2026-10-27: "the current speedometer is very bad".
// Angles: degrees clockwise from 12 o'clock, the scale runs from -120 (lower left) to +120 (lower right); screen y runs down.
#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "Vehicle/Core/HtsVehAlerts.h"

namespace HtsVeh
{
	namespace Cluster
	{
		constexpr double SweepStartDeg = -120.0, SweepDeg = 240.0;

		struct P2 { double X = 0, Y = 0; };
		struct Rect { double X = 0, Y = 0, W = 0, H = 0; };
		struct Circle { double Cx = 0, Cy = 0, R = 0; };

		// ---------------------------------------------------------------- needle
		/** The angle of the needle for a value on a scale; rests on the stops beyond the ends, goes home (the start) for a number that is not usable. */
		inline double NeedleAngle(double Value, double Min, double Max, double StartDeg = SweepStartDeg, double Sweep = SweepDeg)
		{
			if (!std::isfinite(Min) || !std::isfinite(Max) || !(Max > Min) || std::isnan(Value)) return StartDeg;
			const double F = (Value - Min) / (Max - Min);
			const double C = F <= 0.0 ? 0.0 : (F >= 1.0 ? 1.0 : F);                      // also +-infinity
			return StartDeg + C * Sweep;
		}

		/** The point at angle AngDeg on a circle (0 = up, clockwise, y down). */
		inline P2 OnCircle(double Cx, double Cy, double R, double AngDeg)
		{
			const double A = AngDeg * 3.14159265358979323846 / 180.0;
			return P2{ Cx + R * std::sin(A), Cy - R * std::cos(A) };
		}

		/** A needle that follows its target critically damped (no overshoot, exact for any frame time); Omega 18 / s = about a quarter of a second to 94 %. */
		class NeedleFilter
		{
		public:
			explicit NeedleFilter(double InOmega = 18.0) : Omega(InOmega > 0.0 && std::isfinite(InOmega) ? InOmega : 18.0) {}
			void Reset(double Value) { X = std::isfinite(Value) ? Value : 0.0; V = 0.0; }
			double Update(double Target, double Dt)
			{
				if (!std::isfinite(Target)) Target = X;                                    // a target that is not a number holds the needle
				if (!std::isfinite(Dt) || Dt < 0.0) Dt = 0.0;
				if (Dt > 0.25) Dt = 0.25;
				const double A = X - Target, B = V + Omega * A, E = std::exp(-Omega * Dt);
				X = Target + (A + B * Dt) * E;
				V = (B - Omega * (A + B * Dt)) * E;
				return X;
			}
			double Value() const { return X; }
		private:
			double Omega, X = 0.0, V = 0.0;
		};

		// ---------------------------------------------------------------- scales and ticks
		struct Scale { double Max = 120.0, MajorStep = 20.0, MinorStep = 10.0; };

		/** The speedometer scale for a top speed in km/h (the needle must not peg at the governed speed: a quarter of headroom, round numbers); a bad top speed gives 0 .. 120 km/h. */
		inline Scale SpeedScale(double TopKmh, bool bMph)
		{
			if (!std::isfinite(TopKmh) || !(TopKmh > 0.0)) return Scale{ 120.0, 20.0, 10.0 };
			if (bMph)
			{
				const double Need = TopKmh * 0.621371192 * 1.25;
				double Max = std::ceil(Need / 10.0) * 10.0;
				if (Max < 40.0) Max = 40.0;
				if (Max > 200.0) Max = 200.0;
				return Max <= 100.0 ? Scale{ Max, 10.0, 5.0 } : Scale{ std::ceil(Max / 20.0) * 20.0, 20.0, 10.0 };
			}
			double Max = std::ceil(TopKmh * 1.25 / 20.0) * 20.0;
			if (Max < 60.0) Max = 60.0;
			if (Max > 280.0) Max = 280.0;
			return Scale{ Max, 20.0, 10.0 };
		}

		/** The speed to show: the absolute value (reversing shows a positive number, the gear says R) in km/h or mph; 0 for a bad number. */
		inline double SpeedDisplay(double SpeedMs, bool bMph)
		{
			if (!std::isfinite(SpeedMs)) return 0.0;
			return std::fabs(SpeedMs) * (bMph ? 2.2369362920544 : 3.6);
		}

		/** The tachometer scale: the redline inside it with 200 rpm to spare, round steps; a bad redline gives 0 .. 2500 rpm. */
		inline Scale TachoScale(double RedlineRpm)
		{
			if (!std::isfinite(RedlineRpm) || !(RedlineRpm > 0.0)) return Scale{ 2500.0, 500.0, 100.0 };
			const double Major = RedlineRpm + 200.0 <= 3500.0 ? 500.0 : 1000.0;
			return Scale{ std::ceil((RedlineRpm + 200.0) / Major) * Major, Major, Major / 5.0 };
		}

		enum class BandKind { Idle, Torque, Power, Redline };
		struct Band { double From = 0, To = 0; BandKind Kind = BandKind::Idle; };

		/** The coloured bands of the tachometer from the real engine of the loaded vehicle: the idle speed, the torque plateau round the peak torque speed, the power range up to the redline and the red
		 *  from the redline to the end of the scale. No bands when the engine numbers are not usable (idle < peak torque < rated < redline < end of the scale). */
		inline std::vector<Band> TachoBands(double Idle, double PeakTorque, double Rated, double Redline, double ScaleMax)
		{
			std::vector<Band> B;
			for (double V : { Idle, PeakTorque, Rated, Redline, ScaleMax }) if (!std::isfinite(V) || !(V > 0.0)) return B;
			if (!(Idle < PeakTorque && PeakTorque < Rated && Rated < Redline && Redline < ScaleMax)) return B;
			Band I{ Idle * 0.85, Idle * 1.25, BandKind::Idle };
			Band T{ PeakTorque * 0.9, PeakTorque + 0.5 * (Rated - PeakTorque), BandKind::Torque };
			if (T.From < I.To) T.From = I.To;
			Band P{ Rated, Redline, BandKind::Power };
			if (P.From < T.To) P.From = T.To;
			Band R{ Redline, ScaleMax, BandKind::Redline };
			B = { I, T, P, R };
			return B;
		}

		struct Tick { double Value = 0; bool bMajor = false; bool bLabel = false; };

		/** The tick marks of a scale: a minor one every MinorStep, a major one (with a number) every MajorStep; nothing for a bad scale or more than 400 ticks. */
		inline std::vector<Tick> Ticks(double Max, double MajorStep, double MinorStep)
		{
			std::vector<Tick> T;
			if (!std::isfinite(Max) || !std::isfinite(MajorStep) || !std::isfinite(MinorStep) || !(Max > 0.0) || !(MajorStep > 0.0) || !(MinorStep > 0.0) || MinorStep > MajorStep) return T;
			if (Max / MinorStep > 400.0) return T;
			for (int I = 0; I * MinorStep <= Max + 1e-9; ++I)
			{
				const double V = I * MinorStep;
				const double M = std::fmod(V + 1e-9, MajorStep);
				const bool bMajor = M < 2e-9;
				T.push_back(Tick{ V, bMajor, bMajor });
			}
			return T;
		}

		// ---------------------------------------------------------------- texts and states
		/** "D3" (automatic), "M3" (manual), "N", "R". */
		inline std::string GearText(int Gear, bool bAutomatic)
		{
			if (Gear < 0) return "R";
			if (Gear == 0) return "N";
			return std::string(bAutomatic ? "D" : "M") + std::to_string(Gear > 99 ? 99 : Gear);
		}

		/** The letter height (px) that makes a text of WidthAtPx (measured at Px) fit MaxWidth: Px when it fits or when a number is not usable, smaller in proportion otherwise, never under 12 px (a size that is already
		 *  under that is left as it is). */
		inline double FitTextPx(double Px, double WidthAtPx, double MaxWidth)
		{
			const double Floor = 12.0;
			if (!std::isfinite(Px) || !std::isfinite(WidthAtPx) || !(WidthAtPx > 0.0) || !std::isfinite(MaxWidth)) return Px;
			if (WidthAtPx <= MaxWidth) return Px;
			const double Fit = MaxWidth > 0.0 ? Px * MaxWidth / WidthAtPx : 0.0;
			return Px <= Floor ? Px : std::fmax(Fit, Floor);
		}

		/** The small flag next to the gear: why the box holds or drops a gear. One at a time: a kickdown, then the grade hold, then the exhaust / engine brake. The manual gearbox has no hold and no kickdown. */
		enum class GearFlag { None, Hold, Kickdown, EngineBrake };
		struct GearFlagIn { bool bAutomatic = true, bHold = false, bKickdown = false, bEngineBrake = false; };
		inline GearFlag GearFlagOf(const GearFlagIn& In)
		{
			if (In.bAutomatic && In.bKickdown) return GearFlag::Kickdown;
			if (In.bAutomatic && In.bHold) return GearFlag::Hold;
			return In.bEngineBrake ? GearFlag::EngineBrake : GearFlag::None;
		}
		inline const char* GearFlagKey(GearFlag F) { return F == GearFlag::Hold ? "hud.flag_hold" : F == GearFlag::Kickdown ? "hud.flag_kickdown" : F == GearFlag::EngineBrake ? "hud.flag_engbrake" : ""; }
		inline const char* GearFlagEnglish(GearFlag F) { return F == GearFlag::Hold ? "HOLD" : F == GearFlag::Kickdown ? "KICKDOWN" : F == GearFlag::EngineBrake ? "ENG BRAKE" : ""; }

		/** The key help is shown for the first 20 s of the drive, then fades out in 2 s; visible when the clock is not usable. */
		inline double KeyHelpAlpha(double SecondsSinceStart)
		{
			if (!std::isfinite(SecondsSinceStart) || SecondsSinceStart < 20.0) return 1.0;
			if (SecondsSinceStart >= 22.0) return 0.0;
			return 1.0 - (SecondsSinceStart - 20.0) / 2.0;
		}

		/** The brightness of the cluster over the day (1 in daylight, 0.55 at night, smooth dusk and dawn) so that it does not dazzle in the dark but stays readable; hour of the day 0 .. 24. */
		inline double NightBrightness(double Hour)
		{
			if (!std::isfinite(Hour)) return 1.0;
			double H = std::fmod(Hour, 24.0);
			if (H < 0.0) H += 24.0;
			auto Smooth = [](double X) { X = X < 0.0 ? 0.0 : (X > 1.0 ? 1.0 : X); return X * X * (3.0 - 2.0 * X); };
			double Dark;                                                     // 0 = day, 1 = night
			if (H >= 7.0 && H <= 17.5) Dark = 0.0;
			else if (H > 17.5 && H < 20.5) Dark = Smooth((H - 17.5) / 3.0);
			else if (H >= 20.5 || H <= 4.5) Dark = 1.0;
			else Dark = 1.0 - Smooth((H - 4.5) / 2.5);
			return 1.0 - 0.45 * Dark;
		}

		/** The indicator arrows blink at 1.5 Hz, half of the time on; lit at the start and when the clock is not usable. */
		inline bool IndicatorOn(double Seconds)
		{
			if (!std::isfinite(Seconds) || Seconds < 0.0) return true;
			const double P = 1.0 / 1.5;
			return std::fmod(Seconds, P) < P * 0.5;
		}

		// ---------------------------------------------------------------- gauge zones
		inline double AirScaleMax() { return 10.0; }
		inline double AirRedBelow() { return Air::LowOnBar; }                // the red zone of the air gauge is the LOW AIR threshold
		inline double BrakeTempScaleMax() { return 600.0; }
		inline double BrakeTempAmberFrom() { return 350.0; }
		inline double BrakeTempRedFrom() { return 450.0; }
		inline double FuelRedBelow() { return 0.2; }                         // the economy's LowFuel level
		inline double Fraction(double Value, double Capacity)
		{
			if (!std::isfinite(Value) || !std::isfinite(Capacity) || !(Capacity > 0.0)) return 0.0;
			const double F = Value / Capacity;
			return F <= 0.0 ? 0.0 : (F >= 1.0 ? 1.0 : F);
		}

		// ---------------------------------------------------------------- lamps
		enum class LampId { Engine, Park, Spring, LowAir, Traction, Wheelspin, DiffLock, HighBeam, Exhaust, LowBeam };
		enum class LampColour { Red, Amber, Blue, Green };

		struct Lamp
		{
			LampId Id = LampId::Engine;
			std::string Key, English;        // UI string key and the English fallback
			LampColour Colour = LampColour::Red;
		};

		struct LampInputs
		{
			bool bEngineOff = false, bParkingBrake = false, bSpringBrakes = false, bLowAir = false;
			bool bTraction = false, bWheelspin = false, bDiffLock = false, bExhaust = false;
			int LightsLevel = 0;             // 0 off, 1 low beam, 2 high beam (the signal state of the pawn); anything else lights nothing
		};

		/** The lamps that are lit, dangers (red) first, then warnings (amber), then information (blue, green). */
		inline std::vector<Lamp> Lamps(const LampInputs& In)
		{
			std::vector<Lamp> L;
			auto Add = [&](bool bOn, LampId Id, const char* Key, const char* English, LampColour C) { if (bOn) L.push_back(Lamp{ Id, Key, English, C }); };
			Add(In.bEngineOff, LampId::Engine, "hud.lamp.engine", "ENGINE", LampColour::Red);
			Add(In.bParkingBrake, LampId::Park, "hud.lamp.park", "PARK", LampColour::Red);
			Add(In.bSpringBrakes, LampId::Spring, "hud.lamp.spring", "SPRING", LampColour::Red);
			Add(In.bLowAir, LampId::LowAir, "hud.lamp.low_air", "LOW AIR", LampColour::Amber);
			Add(In.bTraction, LampId::Traction, "hud.lamp.traction", "TRACTION", LampColour::Amber);
			Add(In.bWheelspin, LampId::Wheelspin, "hud.lamp.wheelspin", "WHEELSPIN", LampColour::Amber);
			Add(In.bDiffLock, LampId::DiffLock, "hud.lamp.diff_lock", "DIFF LOCK", LampColour::Amber);
			Add(In.LightsLevel == 2, LampId::HighBeam, "hud.lamp.high_beam", "HIGH BEAM", LampColour::Blue);
			Add(In.bExhaust, LampId::Exhaust, "hud.lamp.exhaust", "EXHAUST BRAKE", LampColour::Blue);
			Add(In.LightsLevel == 1, LampId::LowBeam, "hud.lamp.low_beam", "LIGHTS", LampColour::Green);
			return L;
		}
		inline bool Has(const std::vector<Lamp>& L, LampId Id) { for (const Lamp& K : L) if (K.Id == Id) return true; return false; }
		inline LampColour ColourOf(const std::vector<Lamp>& L, LampId Id) { for (const Lamp& K : L) if (K.Id == Id) return K.Colour; return LampColour::Red; }

		// ---------------------------------------------------------------- layout
		struct Layout
		{
			double Scale = 1.0;              // design units (pixels at 1080p) to pixels
			Circle Speedo, Tacho, Air, BrakeTemp, Fuel, MiniMap, MapBig;
			Rect LampStrip, Cargo, KeyHelp, GearBox, RangeBox, SpeedBox;
			double LabelPx = 15.0, SpeedPx = 64.0, GearPx = 34.0;     // text heights in pixels
		};

		/** The layout for a screen: the cluster at the bottom centre (tachometer, speedometer, three small gauges, the lamp strip above), the cargo panel top right, the key help along the bottom.
		 *  It scales with the screen height, with the accessibility UI scale (0.8 .. 1.6) and shrinks to the screen width; a bad size or scale gives the 1080p layout. */
		inline Layout MakeLayout(double ScreenW, double ScreenH, double UiScale)
		{
			const double H = std::isfinite(ScreenH) && ScreenH > 0.0 ? ScreenH : 1080.0;
			const double W = std::isfinite(ScreenW) && ScreenW > 0.0 ? ScreenW : H * 16.0 / 9.0;
			const double Ui = std::isfinite(UiScale) ? (UiScale < 0.8 ? 0.8 : (UiScale > 1.6 ? 1.6 : UiScale)) : 1.0;
			double S = H / 1080.0 * Ui;
			const double GroupW = 630.0, GroupH = 380.0;                      // design units, with the margin below and the lamp strip above
			if (S > W * 0.96 / GroupW) S = W * 0.96 / GroupW;
			if (S > H * 0.62 / GroupH) S = H * 0.62 / GroupH;
			if (S < 0.25) S = 0.25;
			if (S > 4.0) S = 4.0;
			Layout L;
			L.Scale = S;
			const double Left = W * 0.5 - 315.0 * S, Bottom = H - 56.0 * S;
			L.Speedo = Circle{ Left + 374.0 * S, Bottom - 140.0 * S, 140.0 * S };
			L.Tacho = Circle{ Left + 105.0 * S, Bottom - 105.0 * S, 105.0 * S };
			const double AuxX = Left + 582.0 * S, AuxTop = Bottom - 280.0 * S;
			L.Air = Circle{ AuxX, AuxTop + 44.0 * S, 44.0 * S };
			L.BrakeTemp = Circle{ AuxX, AuxTop + 140.0 * S, 44.0 * S };
			L.Fuel = Circle{ AuxX, AuxTop + 236.0 * S, 44.0 * S };
			L.LampStrip = Rect{ Left, AuxTop - 44.0 * S, 630.0 * S, 34.0 * S };
			L.Cargo = Rect{ W - 324.0 * S, 24.0 * S, 300.0 * S, 64.0 * S };       // the ETA line of a job hangs under it
			L.KeyHelp = Rect{ 0.0, H - 34.0 * S, W, 34.0 * S };
			L.SpeedBox = Rect{ L.Speedo.Cx - 58.0 * S, L.Speedo.Cy + 18.0 * S, 116.0 * S, 60.0 * S };       // the digital speed: in the free gap under the needle hub
			{
				// the mini map: bottom left in the room beside the dials; on a narrow screen it shrinks, and when there is no room at all it goes to the top left under the view label
				const double Room = Left - 32.0 * S;
				const double Rm = std::fmin(112.0 * S, Room * 0.5);
				if (Rm >= 70.0 * S) L.MiniMap = Circle{ 24.0 * S + Rm, H - 46.0 * S - Rm, Rm };
				else L.MiniMap = Circle{ 24.0 * S + 96.0 * S, 84.0 * S + 96.0 * S, 96.0 * S };
			}
			L.MapBig = Circle{ W * 0.5, H * 0.5, H * 0.40 };
			L.GearBox = Rect{ L.Tacho.Cx - 36.0 * S, L.Tacho.Cy + 48.0 * S, 72.0 * S, 46.0 * S };         // the gear: in the tachometer, under its numbers
			L.RangeBox = Rect{ L.Speedo.Cx + 62.0 * S, L.Speedo.Cy + 40.0 * S, 36.0 * S, 40.0 * S };
			L.LabelPx = std::fmax(11.0, 15.0 * S);
			L.SpeedPx = 56.0 * S;
			L.GearPx = 26.0 * S;
			return L;
		}
	}
}
