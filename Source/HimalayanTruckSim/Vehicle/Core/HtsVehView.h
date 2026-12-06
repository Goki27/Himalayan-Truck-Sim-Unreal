// What the driver sees besides the world: the prompts of the HUD (engine off, handbrake on), the short key list and the default chase camera. Plain C++ (no Unreal) so that Tests/VehicleCore
// pins it; the HUD (HtsDriveGameMode.cpp) and the pawn (HtsTruckPawn.cpp) only draw and place what is decided here. The keys named come from the control table (HtsVehControls.h).
#pragma once

#include <cmath>
#include <string>

#include "Vehicle/Core/HtsVehControls.h"
#include "Vehicle/Core/HtsVehStartTypes.h"

namespace HtsVeh
{
	// EngineView and Ignition::Hint: HtsVehStartTypes.h

	namespace Prompt
	{
		// keys of the UI string table (Data/Ui/strings.json); the English texts below are the fallback
		constexpr const char* EngineOffKey = "hud.engine_off";         // "ENGINE OFF - press {0}" (the old text; the start is a hold now)
		constexpr const char* EngineHoldKey = "hud.engine_hold";       // "ENGINE OFF - HOLD {0} to start"
		constexpr const char* EngineClutchKey = "hud.engine_clutch";   // "ENGINE OFF - press the clutch ({1}) and HOLD {0}"
		constexpr const char* EngineNoCatchKey = "hud.engine_nocatch"; // "The engine did not catch - let go of {0} and hold it again"
		constexpr const char* EngineStalledKey = "hud.engine_stalled"; // "ENGINE STALLED - press the clutch ({1}) and HOLD {0} to restart" (Pure real: the sim killed the engine)
		constexpr const char* EngineStoppingKey = "hud.engine_stopping"; // "STOPPING THE ENGINE ..."
		constexpr const char* StartingKey = "hud.starting";            // "STARTING ..."
		constexpr const char* HandbrakeKey = "hud.handbrake_on";       // "HANDBRAKE ON - press {0}"
	}

	struct DrivePrompt
	{
		std::string Engine;       // "" when nothing is to be said (English text)
		std::string Brake;
		std::string EngineKey, EngineArg, EngineArg2;     // the same message as a UI string key and its {0} (the key label of the table) and {1} (the clutch label)
		std::string BrakeKey, BrakeArg;
		bool Any() const { return !Engine.empty() || !Brake.empty(); }
	};

	/** The state of a truck that starts ready to drive (the setting "Start with the engine running", default on): the engine cranks for a short, audible moment (or runs at once), the parking brake is off,
	 *  the gearbox is automatic in drive. The old cold start (engine off, brake on) stays for the scripted test drives, which press E and Space themselves. */
	struct ReadyStart
	{
		static constexpr double CrankSeconds = 0.8;
		EngineView Engine = EngineView::Running;
		bool bParkingBrake = false;
		bool bAutomatic = false;                  // the player starts with the manual gearbox (T switches)
		bool bReverse = false;
	};
	inline ReadyStart ReadyToDriveState(bool bCrank)
	{
		ReadyStart R;
		R.Engine = bCrank ? EngineView::Cranking : EngineView::Running;
		return R;
	}

	/** Does a change of view blend over 0.3 s? Not when the cab camera (1) or the bumper camera (4) is on either side: the straight path between them and an outside camera crosses the roof of the cab
	 *  (QA: the camera was inside the roof lining at the start of the blend), so those changes are cuts. */
	inline bool BlendBetweenViews(int From, int To) { return From != 1 && From != 4 && To != 1 && To != 4; }

	/** What the drive HUD draws in a view: the round dials (not in the cab view, whose model has its own gauges, nor in the minimal HUD of the settings) and the small speed / gear chip of the cab view. */
	struct HudShape { bool bDials = true; bool bCabChip = false; };
	inline HudShape HudShapeFor(int View, bool bMinimalSetting)
	{
		HudShape S;
		S.bDials = !bMinimalSetting && !(View >= 1 && View <= 7);   // producer 6 Dec: no big round dials in any real view, the small chip instead
		S.bCabChip = !bMinimalSetting && View >= 1 && View <= 7;
		return S;
	}

	/** The first of several keys of a table label: "W / Up" -> "W". */
	inline std::string FirstLabel(const char* Label)
	{
		if (!Label) return std::string();
		std::string S = Label;
		const size_t Cut = S.find(" / ");
		if (Cut != std::string::npos) S = S.substr(0, Cut);
		return S;
	}

	/** The big messages of the first seconds of the game and of the engine start: the truck starts with the engine off and the parking brake on, and the driver must be told how: HOLD the start key (with the
	 *  clutch pressed on a manual gearbox), what happened when the engine did not catch, and the hold that stops it. They go when the engine runs / the brake is off. */
	inline DrivePrompt MakePrompt(EngineView Engine, bool bParkingBrake, bool bPad, Ignition::Hint Hint = Ignition::Hint::HoldToStart, double StopProgress = 0.0)
	{
		DrivePrompt P;
		const Binding* Ign = Find(Action::Ignition);
		const Binding* Park = Find(Action::ParkingBrake);
		const Binding* Clutch = Find(Action::Clutch);
		if (Engine == EngineView::Off && Ign)
		{
			P.EngineArg = FirstLabel(bPad ? Ign->PadLabel : Ign->KeyLabel);
			if (Hint == Ignition::Hint::ClutchRequired && Clutch)
			{
				P.EngineKey = Prompt::EngineClutchKey;
				P.EngineArg2 = FirstLabel(bPad ? Clutch->PadLabel : Clutch->KeyLabel);
				const size_t Paren = P.EngineArg2.find(" (");
				if (Paren != std::string::npos) P.EngineArg2 = P.EngineArg2.substr(0, Paren);                    // "Shift (hold)" -> "Shift"
				P.Engine = "ENGINE OFF - press the clutch (" + P.EngineArg2 + ") and HOLD " + P.EngineArg;
			}
			else if (Hint == Ignition::Hint::Stalled && Clutch)
			{
				P.EngineKey = Prompt::EngineStalledKey;
				P.EngineArg2 = FirstLabel(bPad ? Clutch->PadLabel : Clutch->KeyLabel);
				const size_t Paren = P.EngineArg2.find(" (");
				if (Paren != std::string::npos) P.EngineArg2 = P.EngineArg2.substr(0, Paren);
				P.Engine = "ENGINE STALLED - press the clutch (" + P.EngineArg2 + ") and HOLD " + P.EngineArg + " to restart";
			}
			else if (Hint == Ignition::Hint::DidNotCatch)
			{
				P.EngineKey = Prompt::EngineNoCatchKey;
				P.Engine = "The engine did not catch - let go of " + P.EngineArg + " and hold it again";
			}
			else
			{
				P.EngineKey = Prompt::EngineHoldKey;
				P.Engine = "ENGINE OFF - HOLD " + P.EngineArg + " to start";
			}
		}
		else if (Engine == EngineView::Cranking) { P.EngineKey = Prompt::StartingKey; P.Engine = "STARTING ..."; }
		else if (Engine == EngineView::Running && std::isfinite(StopProgress) && StopProgress > 0.3) { P.EngineKey = Prompt::EngineStoppingKey; P.Engine = "STOPPING THE ENGINE ..."; }
		if (bParkingBrake && Park)
		{
			P.BrakeKey = Prompt::HandbrakeKey;
			P.BrakeArg = FirstLabel(bPad ? Park->PadLabel : Park->KeyLabel);
			P.Brake = "HANDBRAKE ON - press " + P.BrakeArg;
		}
		return P;
	}

	/** The one-line key list of a first drive ("W throttle   S brake ..."): the labels are the table's, the words are short. The full table is Docs/DRIVING.md. */
	inline std::string HelpCompact(bool bPad)
	{
		struct Item { Action A; const char* Word; };
		static const Item Items[] = { { Action::Throttle, "throttle" }, { Action::Brake, "brake" }, { Action::SteerRight, "steer" }, { Action::ParkingBrake, "handbrake" }, { Action::Ignition, "engine" }, { Action::ShiftUp, "gears" },
			{ Action::GearboxMode, "gearbox" }, { Action::Horn, "horn" }, { Action::CameraToggle, "camera" }, { Action::Pause, "pause" } };
		std::string Out;
		for (const Item& I : Items)
		{
			const Binding* B = Find(I.A);
			if (!B) continue;
			std::string Label = FirstLabel(bPad ? B->PadLabel : B->KeyLabel);
			if (I.A == Action::SteerRight) Label = bPad ? "left stick" : FirstLabel(Find(Action::SteerLeft)->KeyLabel) + " / " + FirstLabel(B->KeyLabel);     // the table has one row per side
			if (I.A == Action::ShiftUp) Label = bPad ? "D-pad up / down" : FirstLabel(B->KeyLabel) + " / " + FirstLabel(Find(Action::ShiftDown)->KeyLabel);              // one row per direction in the table
			if (Label.empty()) continue;
			if (!Out.empty()) Out += "   ";
			Out += Label + " " + I.Word;
		}
		return Out;
	}

	// ---------------------------------------------------------------- chase camera
	struct Vec3 { double X = 0, Y = 0, Z = 0; };

	namespace Chase
	{
		constexpr double DistanceM = 16.0;      // the spring arm behind the pivot
		constexpr double PivotHeightM = 1.3;    // the pivot over the vehicle origin
		constexpr double PitchDeg = 6.0;       // the arm points this far down
		constexpr double FovDeg = 72.0;         // horizontal
		constexpr double PullBackMaxM = 2.0;    // the arm slides back this far at speed (design value, 2026-12-06: judge it in frames next to real photos)
		constexpr double PullBackFromKmh = 20.0, PullBackToKmh = 70.0;
		constexpr double PullBackRate = 1.5;    // 1/s of the exponential smoothing: about 2 s to settle
	}

	/** How far the chase arm slides back at a speed (m/s, either direction): 0 below PullBackFromKmh, PullBackMaxM from PullBackToKmh, linear between; NaN gives 0. */
	inline double ChaseSpeedPullBackM(double SpeedMs)
	{
		if (!(SpeedMs == SpeedMs)) return 0.0;
		const double Kmh = std::fabs(SpeedMs) * 3.6;
		const double T = (Kmh - Chase::PullBackFromKmh) / (Chase::PullBackToKmh - Chase::PullBackFromKmh);
		return Chase::PullBackMaxM * (T < 0.0 ? 0.0 : (T > 1.0 ? 1.0 : T));
	}

	/** One frame-rate independent step of exponential smoothing from Cur towards Target at Rate per second; a bad Dt, Rate or Target leaves Cur unchanged. */
	inline double ExpSmooth(double Cur, double Target, double Rate, double Dt)
	{
		if (!(Dt >= 0.0) || !(Rate >= 0.0) || !(Target == Target) || !(Cur == Cur)) return Cur;
		return Cur + (Target - Cur) * (1.0 - std::exp(-Rate * Dt));
	}

	/** Camera position in vehicle space (X forward, Z up, metres) at the end of the arm: DistM behind the pivot along the arm, which is pitched down by PitchDeg. */
	inline Vec3 ChaseCameraPosition(double DistM, double PivotM, double PitchDeg)
	{
		const double P = PitchDeg * 3.14159265358979323846 / 180.0;
		return Vec3{ -DistM * std::cos(P), 0.0, PivotM + DistM * std::sin(P) };
	}

	/** Is P in the picture of a camera at Cam looking forward and PitchDeg down, with a horizontal field of view HFovDeg and the width / height Aspect? Margin = fraction of the half frame kept free at the edges. */
	inline bool InView(const Vec3& Cam, double PitchDeg, const Vec3& P, double HFovDeg, double Aspect, double Margin)
	{
		const double R = PitchDeg * 3.14159265358979323846 / 180.0;
		const Vec3 D{ P.X - Cam.X, P.Y - Cam.Y, P.Z - Cam.Z };
		const double Depth = D.X * std::cos(R) - D.Z * std::sin(R);
		if (Depth <= 0.01) return false;
		const double Up = D.X * std::sin(R) + D.Z * std::cos(R);
		const double HalfH = std::tan(HFovDeg * 0.5 * 3.14159265358979323846 / 180.0);
		const double HalfV = HalfH / Aspect;
		const double Free = 1.0 - Margin;
		return std::fabs(D.Y / Depth) <= HalfH * Free && std::fabs(Up / Depth) <= HalfV * Free;
	}

	/** The width of the truck's rear (half width HalfWidthM, seen at the point X, Z) as a fraction of the picture width. */
	inline double ApparentWidthFraction(const Vec3& Cam, double PitchDeg, double X, double HalfWidthM, double Z, double HFovDeg)
	{
		const double R = PitchDeg * 3.14159265358979323846 / 180.0;
		const double Depth = (X - Cam.X) * std::cos(R) - (Z - Cam.Z) * std::sin(R);
		if (Depth <= 0.01) return 0.0;
		return (HalfWidthM / Depth) / std::tan(HFovDeg * 0.5 * 3.14159265358979323846 / 180.0);       // width / 2 over the half frame
	}

	/** Like InView, for a camera that is aimed at a point instead of pitched: Cam looks at Target, the picture's up is the world's up. */
	inline bool InViewAimed(const Vec3& Cam, const Vec3& Target, const Vec3& P, double HFovDeg, double Aspect, double Margin)
	{
		auto Norm = [](Vec3 V) { const double L = std::sqrt(V.X * V.X + V.Y * V.Y + V.Z * V.Z); return L > 1e-9 ? Vec3{ V.X / L, V.Y / L, V.Z / L } : Vec3{}; };
		auto Cross = [](const Vec3& A, const Vec3& B) { return Vec3{ A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X }; };
		auto Dot = [](const Vec3& A, const Vec3& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; };
		const Vec3 F = Norm(Vec3{ Target.X - Cam.X, Target.Y - Cam.Y, Target.Z - Cam.Z });
		if (Dot(F, F) < 0.5) return false;                                                       // aimed at itself
		Vec3 R = Cross(F, Vec3{ 0, 0, 1 });
		if (Dot(R, R) < 1e-9) R = Cross(F, Vec3{ 1, 0, 0 });                                     // straight up or down: any right axis will do
		R = Norm(R);
		const Vec3 U = Cross(R, F);
		const Vec3 D{ P.X - Cam.X, P.Y - Cam.Y, P.Z - Cam.Z };
		const double Depth = Dot(D, F);
		if (Depth <= 0.01) return false;
		const double HalfH = std::tan(HFovDeg * 0.5 * 3.14159265358979323846 / 180.0), HalfV = HalfH / Aspect, Free = 1.0 - Margin;
		return std::fabs(Dot(D, R) / Depth) <= HalfH * Free && std::fabs(Dot(D, U) / Depth) <= HalfV * Free;
	}

	// ---------------------------------------------------------------- the numbered views (ETS2 style): keys 1 .. 7, C = next view
	constexpr int ViewCount = 7;
	constexpr int DefaultView = 2;            // the game starts in the near chase view

	namespace Views
	{
		// the default parameters (vehicle space, metres, X forward, Y right, Z up; the origin of the Yak is at its cab). Every vehicle def can override them (HtsVehicleDef.h, group Camera).
		struct Arm { double DistanceM, PivotX, PivotHeightM, PitchDeg, FovDeg; };       // a spring arm behind a pivot, pitched down: the chase and the orbit views
		constexpr Arm ChaseFar{ 24.0, 0.0, 2.2, 9.0, 70.0 };                                // 3: the road ahead of the truck, the whole length of it
		constexpr Arm Orbit{ 14.5, -0.6, 2.0, 9.0, 65.0 };                                  // 6: round the middle of the truck; the mouse swings it round
		constexpr Vec3 HoodPos{ 4.5, 0.0, 1.0 };                                            // 4: in front of the bumper, low
		constexpr double HoodFovDeg = 88.0;                                                 //    wide
		constexpr Vec3 SidePos{ 6.0, -5.0, 1.2 };                                           // 5: left of the cab, in front of it, a man's chest height
		constexpr Vec3 SideTarget{ 2.2, -1.0, 1.2 };                                        //    looks at the front left tyre and the cab above it
		constexpr double SideFovDeg = 66.0;
		constexpr double CineRadiusM = 16.0;                                                // 7: a slow circle round the truck, the height breathes up and down
		constexpr double CineHeightM = 2.8, CineHeightAmpM = 1.2, CinePeriodS = 50.0, CineFovDeg = 50.0;
		constexpr Vec3 CineTarget{ -0.6, 0.0, 1.6 };                                        //    the middle of the truck
		constexpr double BlendS = 0.3;                                                      // a change of view blends this long
		constexpr double LabelS = 2.0;                                                      // "view 3 / 7" stays this long
	}

	/** 1 .. 7 for the actions View1 .. View7, 0 for every other action. */
	inline int ViewOfAction(Action A)
	{
		const int I = static_cast<int>(A) - static_cast<int>(Action::View1);
		return I >= 0 && I < ViewCount ? I + 1 : 0;
	}

	/** The view after Cur (1 .. 7, wraps from 7 to 1); a bad index goes to the default view. */
	inline int NextView(int Cur) { return Cur >= 1 && Cur <= ViewCount ? Cur % ViewCount + 1 : DefaultView; }

	inline const char* ViewName(int V)
	{
		static const char* const Names[ViewCount] = { "driver's eye", "chase near", "chase far", "front bumper", "roadside", "orbit", "cinematic" };
		return V >= 1 && V <= ViewCount ? Names[V - 1] : "";
	}

	/** "view 3 / 7   chase far"; empty for a bad index. */
	inline std::string ViewLabel(int V)
	{
		if (V < 1 || V > ViewCount) return std::string();
		return "view " + std::to_string(V) + " / " + std::to_string(ViewCount) + "   " + ViewName(V);
	}

	/** The label is on screen for 2 s after a change; a negative age means "never changed". */
	inline bool ViewLabelVisible(double AgeS) { return AgeS >= 0.0 && AgeS < Views::LabelS; }

	/** Only the cinematic view (for the trailer) hides the HUD. */
	inline bool ViewShowsHud(int V) { return V != 7; }

	/** Blend weight 0 .. 1 of a view change T seconds after the key: smoothstep over Dur (a zero duration is a cut). */
	inline double BlendWeight(double T, double Dur = Views::BlendS)
	{
		if (Dur <= 0.0) return 1.0;
		const double X = !(T > 0.0) ? 0.0 : (T >= Dur ? 1.0 : T / Dur);                  // a NaN time is the start of the blend, not a NaN picture
		return X * X * (3.0 - 2.0 * X);
	}

	/** Cinematic camera offset from its target after T seconds: a circle of CineRadiusM that starts behind the truck, the height swinging round CineHeightM. One period is a full loop. */
	inline Vec3 CinematicOffset(double T)
	{
		const double A = 2.0 * 3.14159265358979323846 * T / Views::CinePeriodS;
		return Vec3{ -Views::CineRadiusM * std::cos(A), Views::CineRadiusM * std::sin(A), Views::CineHeightM - Views::CineTarget.Z + Views::CineHeightAmpM * std::sin(A) };
	}

	// ---------------------------------------------------------------- the camera guard: never in the ground, never through a wall
	// The chase camera hangs behind the truck at a fixed height in the heading frame (the arm does not pitch with the road), so on a descent of 20-27 % the road behind is 3.5-4.3 m higher than the
	// truck and the camera ends up under it; the same in a sag, for the cinematic orbit and the roadside camera beside a cut slope. The pawn traces the ground under the final camera position and sweeps
	// a sphere from the view's pivot to the camera; this is what it does with the numbers. Tests/VehicleCore/Test_CameraGround.cpp.
	namespace CamGuard
	{
		constexpr double ClearChaseM = 0.6, ClearBumperM = 0.4, ClearCockpitM = 0.3;      // the camera stays this far over the ground
		constexpr double MaxLiftM = 8.0;                 // a bridge deck or a tree top hit by the trace never throws the camera further than this
		constexpr double SweepRadiusM = 0.25;            // the sphere of the wall sweep
		constexpr double SweepMarginM = 0.3;             // the camera stops this far before a wall
		constexpr double MinArmLenM = 3.0;               // the arm is never pulled in closer than this (it would sit in the truck)
		constexpr double OwnBodyM = 1.0;                 // a sweep hit closer than this to the pivot is a part of the vehicle or its load, not a wall of the world
		constexpr double WallNormalMaxZ = 0.6;           // a surface whose normal points up more than this is ground (the floor lifts over it); only steeper surfaces and overhangs are walls
		constexpr double ChaseClearM = 1.5;              // the camera hangs at least half the vehicle's length plus this from the pivot (QA 2026-10-27: 3 m from the middle of a 12 m truck is inside its cargo box)
		constexpr double MinFractionOfArm = 0.8;         // ... but never more than this share of the arm
		constexpr double RaiseLenFactor = 1.3;           // a raised camera hangs this much further than the minimum
		constexpr double MaxCameraHeightM = 25.0;        // a raised camera is never higher over the pivot than this
		constexpr double MaxElevDeg = 85.0;              // and never steeper than this
		constexpr double ThinSlackM = 1.0;               // a hit is thin when the sweeps beside it find nothing within this distance of it
		constexpr double ThinProbeM = 0.6;               // how far to the side those two sweeps start
		constexpr double SkimMarginM = 0.1;              // a contact this far above the camera line is an overhead the line passes under
		constexpr double OverheadNormalZ = -0.3;         // a surface whose normal points down more than this is an underside
		constexpr double FallbackBlendS = 0.3, FallbackHoldS = 0.5;       // the blend to the cab view and how long it stays after the wall is gone
		constexpr double FallOmega = 5.0;               // 1 / s: a lift that is no longer needed goes critically damped, 99 % in about 1.5 s, 0.08 of it left after 1 s
	}

	/** How far to raise the camera (m, >= 0): the ground under it plus the clearance, minus where it is. Nothing is changed when the ground is unknown or any number is not finite. */
	inline double FloorLift(double CamZ, double GroundZ, bool bGroundKnown, double ClearanceM)
	{
		if (!bGroundKnown || !std::isfinite(CamZ) || !std::isfinite(GroundZ) || !std::isfinite(ClearanceM)) return 0.0;
		const double L = GroundZ + (ClearanceM > 0.0 ? ClearanceM : 0.0) - CamZ;
		return L <= 0.0 ? 0.0 : (L > CamGuard::MaxLiftM ? CamGuard::MaxLiftM : L);
	}

	/** The clearance over the ground of a view: the eye in the cab a little, the low bumper camera 0.4 m, every outside camera 0.6 m (also a bad index). */
	inline double ClearanceForView(int View) { return View == 1 ? CamGuard::ClearCockpitM : (View == 4 ? CamGuard::ClearBumperM : CamGuard::ClearChaseM); }

	/** The views that sweep for walls: all but the cockpit and the bumper camera, which sit in or at the body. */
	inline bool ViewSweeps(int View) { return View != 1 && View != 4; }

	/** How far to pull the camera in (m, >= 0) when a sweep from the pivot hit something HitDistM along an arm of FullLenM: stop a margin before it, never closer than the minimum length.
	 *  A hit that is not a usable distance (not finite, zero or negative = the sweep started inside geometry) pulls nothing. */
	inline double PullInNeeded(bool bHit, double HitDistM, double FullLenM, double MarginM = CamGuard::SweepMarginM, double MinLenM = CamGuard::MinArmLenM)
	{
		if (!bHit || !std::isfinite(HitDistM) || !std::isfinite(FullLenM) || !(HitDistM >= CamGuard::OwnBodyM) || !(FullLenM > MinLenM)) return 0.0;
		const double Allowed = std::fmax(HitDistM - MarginM, MinLenM);
		const double Need = FullLenM - Allowed;
		return Need > 0.0 ? Need : 0.0;
	}

	/** Is a sweep hit with this surface normal (z component) a wall? Ground (a normal pointing up) is not: on a descent the road behind the truck rises into the line from the pivot to the camera, and the
	 *  floor lifts the camera over it instead of the sweep pulling the camera onto the truck. A normal that is not a number is not a wall. */
	inline bool IsWallNormal(double NormalZ) { return std::isfinite(NormalZ) && NormalZ < CamGuard::WallNormalMaxZ; }

	/** The length of the sweep: the arm length (plus half a metre), never the distance a lagging camera happens to hang from the pivot (after a teleport it can be tens of metres). */
	inline double SweepLength(double ArmLenM, double CameraDistM)
	{
		if (!std::isfinite(CameraDistM) || !(CameraDistM > 0.0)) return 0.0;
		if (!std::isfinite(ArmLenM) || !(ArmLenM > 0.0)) return CameraDistM;
		const double Cap = ArmLenM + 0.5;
		return CameraDistM < Cap ? CameraDistM : Cap;
	}

	/** The camera pulled PullInM along the line to its pivot (never closer than 0.4 m to it). */
	inline Vec3 PullPosition(const Vec3& Pivot, const Vec3& Cam3, double PullInM)
	{
		if (!std::isfinite(PullInM) || PullInM <= 0.0) return Cam3;
		const Vec3 D{ Cam3.X - Pivot.X, Cam3.Y - Pivot.Y, Cam3.Z - Pivot.Z };
		const double Len = std::sqrt(D.X * D.X + D.Y * D.Y + D.Z * D.Z);
		if (!(Len > 1e-6) || !std::isfinite(Len)) return Cam3;
		const double Keep = Len < 0.4 ? Len : 0.4;
		const double NewLen = std::fmax(Len - PullInM, Keep);
		const double F = NewLen / Len;
		return Vec3{ Pivot.X + D.X * F, Pivot.Y + D.Y * F, Pivot.Z + D.Z * F };
	}

	/** The nearest the camera may hang to its pivot in the chase, orbit and cinematic views: half the vehicle's length (the larger end counts: the origin is not always the middle) plus 1.5 m, at least
	 *  the old minimum and at most 80 % of the arm (a long artic on a short arm must still be able to answer a wall). A bound that is not a number gives the old minimum. */
	inline double MinChaseDistM(double MinXM, double MaxXM, double FullLenM)
	{
		if (!std::isfinite(MinXM) || !std::isfinite(MaxXM)) return CamGuard::MinArmLenM;
		const double Ext = std::fmax(std::fabs(MinXM), std::fabs(MaxXM));
		if (!std::isfinite(Ext)) return CamGuard::MinArmLenM;
		double M = Ext + CamGuard::ChaseClearM;
		if (std::isfinite(FullLenM) && FullLenM > 0.0) M = std::fmin(M, CamGuard::MinFractionOfArm * FullLenM);
		return std::fmax(M, CamGuard::MinArmLenM);
	}

	/** What a wall asks of the camera: PullM shorter, RaiseDeg higher (the pitch of the line from the pivot), bBlocked when nothing of that helps and the cab view has to take over. */
	struct WallResult { double PullM = 0.0; double RaiseDeg = 0.0; bool bBlocked = false; };

	/** The wall response of the camera, as a ladder; the world is asked through Sweep(ElevationDeg, LengthM) -> the distance (m) from the pivot of a wall on that line, or < 0 when there is none.
	 *  1. The camera as it is: free to its full length (or a wall far enough: pulled in to a margin before it, but never nearer than MinLenM). 2. A wall nearer than the minimum (it would put the camera in the
	 *  vehicle): the camera rises on the same side, at 25+ and 50+ degrees more pitch, MinLen x 1.3 away and no higher than 25 m, and is pulled in if that line is blocked later; 3. nothing helps: bBlocked.
	 *  A hit within a metre of the pivot is the vehicle itself and a hit that is not a number is no hit. */
	template<class SweepFn>
	inline WallResult ResolveWall(double FullLenM, double MinLenM, double BaseElevDeg, SweepFn Sweep)
	{
		WallResult R;
		if (!std::isfinite(FullLenM) || !std::isfinite(MinLenM) || !std::isfinite(BaseElevDeg) || !(FullLenM > MinLenM)) return R;
		auto Free = [](double Hit, double Len) { return (!std::isfinite(Hit) || Hit < CamGuard::OwnBodyM || Hit - CamGuard::SweepMarginM >= Len) ? Len : Hit - CamGuard::SweepMarginM; };
		const double Eps = 1e-9;
		const double A = Free(Sweep(BaseElevDeg, FullLenM), FullLenM);
		if (A + Eps >= FullLenM) return R;
		if (A + Eps >= MinLenM) { R.PullM = FullLenM - A; return R; }
		for (const double Step : { 25.0, 50.0 })
		{
			const double E = std::fmin(std::fmax(BaseElevDeg + Step, Step == 25.0 ? 40.0 : 65.0), CamGuard::MaxElevDeg - 5.0);
			const double Len = std::fmin(std::fmin(MinLenM * CamGuard::RaiseLenFactor, FullLenM), CamGuard::MaxCameraHeightM / std::sin(E * 3.14159265358979323846 / 180.0));
			if (!(Len + Eps >= MinLenM)) continue;
			const double B = Free(Sweep(E, Len), Len);
			if (B + Eps >= MinLenM) { R.RaiseDeg = E - BaseElevDeg; R.PullM = FullLenM - B; return R; }
		}
		R.bBlocked = true;
		R.PullM = FullLenM - MinLenM;
		return R;
	}

	/** Is a sweep hit a thin thing (a pole, a sign post, a lamp)? Two more sweeps, a little to the left and right of the first, found no surface near the same distance. Unknown (not a number) is not thin. */
	inline bool IsThinHit(double CentreM, double LeftM, double RightM)
	{
		if (!std::isfinite(CentreM) || !std::isfinite(LeftM) || !std::isfinite(RightM)) return false;
		auto Near = [&](double D) { return D >= 0.0 && std::fabs(D - CentreM) <= CamGuard::ThinSlackM; };
		return !Near(LeftM) && !Near(RightM);
	}

	/** Is a hit the underside of something above the camera line (a booth canopy, a gantry): its normal points down and the contact is above the line, the sphere only skims it? */
	inline bool IsOverheadSkim(double ImpactZM, double LineZM, double NormalZ)
	{
		return std::isfinite(ImpactZM) && std::isfinite(LineZM) && std::isfinite(NormalZ) && NormalZ < CamGuard::OverheadNormalZ && ImpactZM > LineZM + CamGuard::SkimMarginM;
	}

	/** The fallback to the cab view while a wall blocks every chase camera: 0 = chase, 1 = cab. It goes up in 0.3 s, stays while the wall is there and 0.5 s after it, then goes down in 0.3 s: a wall edge that
	 *  flickers does not flip the picture. */
	class WallFallback
	{
	public:
		double Update(bool bBlocked, double Dt)
		{
			if (!std::isfinite(Dt) || !(Dt > 0.0)) return W;
			if (Dt > 0.25) Dt = 0.25;
			if (bBlocked) { Clear = 0.0; W = std::fmin(1.0, W + Dt / CamGuard::FallbackBlendS); }
			else { Clear += Dt; if (Clear > CamGuard::FallbackHoldS) W = std::fmax(0.0, W - Dt / CamGuard::FallbackBlendS); }
			return W;
		}
		double Value() const { return W; }
		void Reset() { W = 0.0; Clear = 0.0; }
	private:
		double W = 0.0, Clear = 0.0;
	};

	/** The camera after a wall response: its length from the pivot capped at the arm and shortened by PullM (never under 0.4 m), its pitch raised by RaiseDeg (to 85 at most), the same side. Nothing asked
	 *  (no pull, no raise) leaves the camera exactly where it is; a number that is not finite does too. */
	inline Vec3 WallPosition(const Vec3& Pivot, const Vec3& Cam3, double PullM, double RaiseDeg, double ArmCapM)
	{
		if (!std::isfinite(PullM) || !std::isfinite(RaiseDeg) || !(PullM > 0.0 || RaiseDeg > 0.0)) return Cam3;
		const double Dx = Cam3.X - Pivot.X, Dy = Cam3.Y - Pivot.Y, Dz = Cam3.Z - Pivot.Z;
		double Len = std::sqrt(Dx * Dx + Dy * Dy + Dz * Dz);
		if (!(Len > 1e-6) || !std::isfinite(Len)) return Cam3;
		if (std::isfinite(ArmCapM) && ArmCapM > 0.0 && Len > ArmCapM) Len = ArmCapM;
		const double NewLen = std::fmax(Len - (PullM > 0.0 ? PullM : 0.0), 0.4);
		const double H = std::sqrt(Dx * Dx + Dy * Dy);
		if (!(H > 1e-6)) { const double F = NewLen / std::sqrt(Dx * Dx + Dy * Dy + Dz * Dz); return Vec3{ Pivot.X + Dx * F, Pivot.Y + Dy * F, Pivot.Z + Dz * F }; }
		const double E = std::fmin(std::atan2(Dz, H) + (RaiseDeg > 0.0 ? RaiseDeg : 0.0) * 3.14159265358979323846 / 180.0, CamGuard::MaxElevDeg * 3.14159265358979323846 / 180.0);
		const double C = std::cos(E) * NewLen / H;
		return Vec3{ Pivot.X + Dx * C, Pivot.Y + Dy * C, Pivot.Z + std::sin(E) * NewLen };
	}

	/** A needed lift (or pull-in) that rises at once, so the camera is never under the floor, and falls slowly: a critically damped follower, exact for any frame time. */
	class HoldFollower
	{
	public:
		explicit HoldFollower(double MaxValue = CamGuard::MaxLiftM) : Max(std::isfinite(MaxValue) && MaxValue > 0.0 ? MaxValue : CamGuard::MaxLiftM) {}
		double Update(double Raw, double Dt)
		{
			if (!std::isfinite(Raw) || Raw < 0.0) Raw = 0.0;
			if (Raw > Max) Raw = Max;
			if (!std::isfinite(Dt) || Dt < 0.0) Dt = 0.0;
			if (Dt > 0.25) Dt = 0.25;
			if (Raw >= X) { X = Raw; V = 0.0; return X; }                         // the floor is above the camera: it goes up to the floor in this frame
			const double W = CamGuard::FallOmega;
			const double A = X - Raw, B = V + W * A, E = std::exp(-W * Dt);
			X = Raw + (A + B * Dt) * E;
			V = (B - W * (A + B * Dt)) * E;
			if (X < Raw) { X = Raw; V = 0.0; }
			return X;
		}
		void Reset() { X = 0.0; V = 0.0; }
		double Value() const { return X; }
	private:
		double Max = CamGuard::MaxLiftM, X = 0.0, V = 0.0;
	};

	/** The smoothed lift of one camera over the frames: Lifted() gives the metres to add to the camera's height. */
	class CameraFloorState
	{
	public:
		double Lifted(double CamZ, double GroundZ, bool bGroundKnown, int View, double Dt) { return Follow.Update(FloorLift(CamZ, GroundZ, bGroundKnown, ClearanceForView(View)), Dt); }
		void Reset() { Follow.Reset(); }
	private:
		HoldFollower Follow;
	};
}
