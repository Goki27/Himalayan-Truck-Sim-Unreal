// HtsVeh::Vehicle: one truck's or trailer's wheels, suspension, tyres and drivetrain, stepped once per physics step. Plain C++ (no Unreal types, doubles, SI):
// the Unreal glue (Vehicle/HtsVehicleSim) hands it the body state and a ground query, applies the returned force and torque to the Chaos particle.
// The test harness (Tests/VehicleCore) hands it a simulated body and an analytic ground and checks numbers (climbs, braking, hairpins) without the editor.
#pragma once

#include "Vehicle/Core/HtsVehTypes.h"
#include "Vehicle/Core/HtsVehTyre.h"

namespace HtsVeh
{
	class Vehicle
	{
	public:
		explicit Vehicle(const Spec& InSpec);

		/** Mass the springs are sized for (kg) and the centre of gravity (m, vehicle space). */
		void SetMassLayout(double MassKg, const V3& CogLocal);
		/** Extra static load on this vehicle (a trailer's kingpin on the fifth wheel), N at a vehicle-space x (m). */
		void SetExternalLoad(double Newtons, double XLocal);

		/** One physics step: reads the body, writes nothing to it. */
		ForceTorque Step(const BodyState& Body, const DriverInput& In, const GroundFn& Ground, double Dt);

		/** The vehicle was put somewhere else (recovery, spawn): the contact anchors and the slip states belong to the old place. */
		void OnTeleport(double SpeedMs = 0.0);   // SpeedMs: the vehicle is thrown onto the road at this forward speed (a test hook): the wheels and the engine turn with it

		const VehicleOut& Output() const { return Out; }
		const Spec& GetSpec() const { return S; }
		int32_t NumWheels() const { return static_cast<int32_t>(Wheels.size()); }
		/** Hub at rest (half travel), vehicle space, m. */
		V3 HubRestLocal(int32_t Wheel) const;
		double WheelRadius(int32_t Wheel) const;
		/** Full-throttle torque (Nm) at an rpm. */
		double MaxTorque(double Rpm) const;
		double Ratio(int32_t Gear) const;
		/** Static load per wheel from the mass layout (N), for tests and the HUD. */
		double StaticLoadOfWheel(int32_t Wheel) const { return Wheels[Wheel].StaticLoad; }
		/** The pull-away gear of the automated box for the load along the road (N) and the mass. */
		int32_t LaunchGear(double ResistN, double MassKg) const;

	private:
		struct Wheel
		{
			int32_t Axle = 0;
			double Side = 1.0;          // -1 left, +1 right
			double Compression = 0.0;
			bool bContact = false;
			bool bAnchor = false;
			V3 Anchor;                  // m, world: where the tyre's contact patch sticks at low speed
			double SpinAngle = 0.0;
			double SteerRad = 0.0;
			double Load = 0.0;
			double SlipAngle = 0.0;
			bool bLocked = false, bSpinning = false;
			// per-step scratch
			V3 Point, Normal = V3(0, 0, 1);
			double StaticLoad = 0.0;
			double Mu = 1.0;
			double RollMul = 1.0;
			// slip driveline
			double Omega = 0.0;         // rad/s, + = rolling forward
			double SlipLat = 0.0;       // relaxed tan(slip angle)
			double Inertia = 22.0;      // kg m^2
			// wheel hop (Spec::UnsprungMassKg > 0): the hub state, the tyre load and the force the spring puts on the body
			double HopC = 0.0, HopV = 0.0, PrevCg = 0.0, ArbN = 0.0, TyreLoad = 0.0, NormalToBody = 0.0;
			bool bHopInit = false;
			bool bHeld = false;         // stopped by its brake: the contact patch is anchored
			int32_t Surface = -1;       // the ground's surface id under it this step
			double GroundZ = 0.0;        // world height of the ground this wheel last stood on (the impact guard tells a ledge, a step up from it, from the same road under a pitched body)
			bool bGroundZ = false;
		};

		/** What a wheel's contact patch looks like this step (computed once, used by both tyre models). */
		struct Patch
		{
			bool bContact = false;
			V3 F, Rt, N;                // heading, right and normal at the patch
			double VLong = 0.0, VLat = 0.0;
			double Load = 0.0, N0 = 1.0, MuN = 0.0, MuNx = 0.0, Radius = 0.5;      // MuN: the friction limit across the wheel (N), MuNx along it
		};

		/** The engine side of the slip driveline for this step. */
		struct EngineIn
		{
			double Te = 0.0;            // N m, combustion minus friction minus exhaust brake at the current speed
			double Ratio = 0.0;         // signed total ratio (gear x final drive); 0 in neutral
			bool bInGear = false;       // a gear is selected and no shift is running
			double Fuel = 0.0;
			double LaunchFuel = 0.0;    // the request without the traction control's cut: the launch speed of the clutch follows the driver (a cut makes the clutch slip, not grab)
			double LaunchShare = 1.0;   // the traction control's share of the launch clutch's torque (it lets the clutch slip at once, the engine's torque follows through its inertia)
			double DriverClutch = -1.0; // >= 0: the driver works the clutch, this is the share of its full torque the pedal and the facing give (no launch control); < 0: the automated clutch
			bool bMayTurnBack = false;  // the engine is not running: the wheels may turn it backwards (a dead engine in gear on a truck rolling back)
		};

		void ComputeStaticLoads();
		/** The slip driveline: implicit engine - clutch - differential - wheel solve and slip-ratio tyres; adds the tyre forces to Acc. */
		void StepSlipWheels(const BodyState& Body, const DriverInput& In, double Dt, const std::vector<Patch>& Patches, const std::vector<double>& BrakeForce,
			const EngineIn& Eng, ForceTorque& Acc, bool& bAnySpin, bool& bAnyLock, double& BrakeOut, double& DriveForceOut);
		void BeginShift(int32_t To, double SpeedMs, double Gap);
		void AutoShift(double Pedal, double Rpm, bool bEngaged, double ResistN, double MassKg, double SpeedMs, double BrakePedal);
		double PullAt(int32_t G, double Rpm, double Boost = -1.0) const;      // N at the wheels at full pedal; Boost < 0: the current boost
		/** The mass the drive feels in gear G (kg): the truck plus the engine, flywheel and wheels turned at the road through the gearing. */
		double MassEffective(int32_t G, double MassKg) const;
		double AutoGap() const { return S.AutoShiftTime > 0.0 ? S.AutoShiftTime : S.ShiftTime; }

		Spec S;
		std::vector<Wheel> Wheels;
		std::vector<std::pair<int32_t, int32_t>> BeamPairs;      // the wheels of a side of a tandem (front, rear) that share a balance beam

		// mass layout
		double LayoutMass = 10000.0;
		V3 LayoutCog = V3(0, 0, 1);
		double ExternalLoadN = 0.0, ExternalLoadX = 0.0;
		bool bLoadsDirty = true;

		// drivetrain state
		int32_t Gear = 2;
		double ShiftTimer = 0.0, SinceShift = 10.0;
		int32_t LastShiftDir = 0;       // +1 the last shift went up, -1 down (the shift map's hysteresis in time)
		double LastDriveN = 0.0;        // the drive force of the last step (the hill-start hold reads it: this step's is computed after the brakes)
		double LaunchResist = 0.0;      // N, the load along the road this step (rolling + gravity), for the pull-away gear
		double LatAccelNow = 0.0;       // m/s2, speed x yaw rate of this step (the box holds its gear in a tight turn)
		bool bCrossLockIn = false, bInterLockIn = false;   // the dog clutches of the cross-axle and the inter-axle locks are in
		bool bLowIn = false, bLowAuto = false;             // the transfer box is in low range; the automatic put it there
		bool bLowSel = false, bAutoHeld = false;           // the driver asked for low range; the driver asked for high at a stop (the automatic keeps out until the truck moves off)
		double RangeRefusedT = 0.0;                        // the refusal of a range request shows on the output this long yet
		double CrossLockFill = 0.0, InterLockFill = 0.0;   // s the cylinders have been filling
		double ResistEst = 0.0, SpeedForEst = 0.0;   // the running resistance the box estimates from the drive and the acceleration (N), the speed of the last step
		double AccelFilt = 0.0;         // m/s2, the measured acceleration along the road, filtered over 0.3 s
		double AltitudePowerNow = 1.0;  // the engine's share of its power in the thin air of the last step
		double AbsTimer = 0.0;          // s left of the ABS's hold-off of the exhaust brake and the retarder (1 s after it last regulated a wheel)
		double EngineRpm = 600.0;
		double EngineOmega = 0.0;       // rad/s (slip driveline)
		double ClutchRamp = 1.0;        // 0..1, torque capacity after a shift
		double DrivenSlipMean = 0.0;    // mean slip speed (rim speed minus ground speed, m/s) of the driven wheels in contact, from the last step (traction control)
		double DrivenSlipFree = 0.0;    // the fastest driven wheel off the ground: its rim speed over the body speed, m/s (the traction control sees a wheel spinning over a hole)
		double TcScale = 1.0;           // traction control: share of the throttle let through
		double TcInteg = 1.0;           // its integral part (TcScale = this less the cut on the excess slip of this step)
		double EscWExpF = 0.0;          // yaw stability control: the yaw rate the steering asks for, lagged (the truck needs a moment to turn)
		double SelfAlignNm = 0.0;       // the last step's self-aligning torque of the steered axles (VehicleOut::SelfAligningNm)
		double RetarderLevelNow = 0.0;  // this step: the retarder lever, 0..1
		double ClutchSlipRad = 0.0;     // rad/s, engine minus gearbox input
		bool bHillHold = false, bHillArmed = true;
		double HillHoldT = 0.0;
		double SlipTimer = 0.0;         // s the engaged clutch has been slipping
		double GradeHoldT = 0.0, KickT = 0.0;   // s left of the HOLD and KICKDOWN flags of the automatic
		// the driver's clutch and the engine's life (HtsVehClutch.h)
		bool bEngineRunning = false, bStalled = false;
		int32_t StallCount = 0, GrindCount = 0;
		double ClutchTemp = 25.0;       // degrees C of the clutch's faces
		double ClutchWear = 0.0;        // 0..1, the glaze
		double ClutchSlipW = 0.0;       // W of slip heat this step
		double EngineDamage = 0.0;      // 0..1
		std::vector<double> AxleTemp;   // degrees C, brake drums per axle
		std::vector<double> AxleEff;    // brake effectiveness per axle (fade)
		double AirBar = 8.0;            // tank pressure
		double LastPedalForAir = 0.0;
		double EngineInertia = 8.0;
		TyreParams Tyre;
		double TurboBoost = 0.0;
		double BrakeApplied = 0.0;
		double FuelSmooth = 0.0, ResistSmooth = 0.0, AccelAvg = 0.0, LastSpeed = 0.0;
		double StopTimer = 0.0;
		int32_t StopPresses = 0;        // presses of the pedal that brakes in this direction (S forward, W in reverse) at this standstill; one held into the stop counts as the first
		bool bDirPedalDown = false;     // that pedal is down (pressed past 0.5, not yet released under 0.05)
		bool bDirPressAtStop = false;   // the press now down began at the standstill
		double SimTime = 0.0;
		int64_t Steps = 0;
		V3 LastVel;
		bool bLastVelValid = false;   // LastVel is the velocity of the step before (not after a reset or a teleport)
		V3 AccelSmoothLocal;          // VehicleOut::AccelLocalSmooth
		VehicleOut Out;
	};
}
