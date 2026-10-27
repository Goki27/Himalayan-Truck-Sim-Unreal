// What the driver sees besides the world: the prompts of the HUD (engine off, handbrake on), the short key list and the default chase camera. Plain C++ (no Unreal) so that Tests/VehicleCore
// pins it; the HUD (HtsDriveGameMode.cpp) and the pawn (HtsTruckPawn.cpp) only draw and place what is decided here. The keys named come from the control table (HtsVehControls.h).
#pragma once

#include <cmath>
#include <string>

#include "Vehicle/Core/HtsVehControls.h"

namespace HtsVeh
{
	enum class EngineView { Off, Cranking, Running };

	namespace Prompt
	{
		// keys of the UI string table (Data/Ui/strings.json); the English texts below are the fallback
		constexpr const char* EngineOffKey = "hud.engine_off";         // "ENGINE OFF - press {0}"
		constexpr const char* StartingKey = "hud.starting";            // "STARTING ..."
		constexpr const char* HandbrakeKey = "hud.handbrake_on";       // "HANDBRAKE ON - press {0}"
	}

	struct DrivePrompt
	{
		std::string Engine;       // "" when nothing is to be said (English text)
		std::string Brake;
		std::string EngineKey, EngineArg;     // the same message as a UI string key and its {0} (the key label of the table)
		std::string BrakeKey, BrakeArg;
		bool Any() const { return !Engine.empty() || !Brake.empty(); }
	};

	/** The first of several keys of a table label: "W / Up" -> "W". */
	inline std::string FirstLabel(const char* Label)
	{
		if (!Label) return std::string();
		std::string S = Label;
		const size_t Cut = S.find(" / ");
		if (Cut != std::string::npos) S = S.substr(0, Cut);
		return S;
	}

	/** The big messages of the first seconds of the game: the truck starts with the engine off and the parking brake on, and the driver must be told. They go when the engine runs / the brake is off. */
	inline DrivePrompt MakePrompt(EngineView Engine, bool bParkingBrake, bool bPad)
	{
		DrivePrompt P;
		const Binding* Ign = Find(Action::Ignition);
		const Binding* Park = Find(Action::ParkingBrake);
		if (Engine == EngineView::Off && Ign)
		{
			P.EngineKey = Prompt::EngineOffKey;
			P.EngineArg = FirstLabel(bPad ? Ign->PadLabel : Ign->KeyLabel);
			P.Engine = "ENGINE OFF - press " + P.EngineArg;
		}
		else if (Engine == EngineView::Cranking) { P.EngineKey = Prompt::StartingKey; P.Engine = "STARTING ..."; }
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
		static const Item Items[] = { { Action::Throttle, "throttle" }, { Action::Brake, "brake" }, { Action::SteerRight, "steer" }, { Action::ParkingBrake, "handbrake" }, { Action::Ignition, "engine" },
			{ Action::GearboxMode, "gearbox" }, { Action::Horn, "horn" }, { Action::CameraToggle, "camera" }, { Action::Pause, "pause" } };
		std::string Out;
		for (const Item& I : Items)
		{
			const Binding* B = Find(I.A);
			if (!B) continue;
			std::string Label = FirstLabel(bPad ? B->PadLabel : B->KeyLabel);
			if (I.A == Action::SteerRight) Label = bPad ? "left stick" : FirstLabel(Find(Action::SteerLeft)->KeyLabel) + " / " + FirstLabel(B->KeyLabel);     // the table has one row per side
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
		constexpr double FallOmega = 5.0;                // 1 / s: a lift that is no longer needed goes critically damped, 99 % in about 1.5 s, 0.08 of it left after 1 s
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
