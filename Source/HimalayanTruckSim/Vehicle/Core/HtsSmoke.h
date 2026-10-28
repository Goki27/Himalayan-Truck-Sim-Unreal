// Exhaust smoke of a diesel as plain data and maths (no Unreal types, doubles, SI): what comes out of the pipe and how, from the engine's own signals. The Unreal glue
// (Vehicle/HtsExhaustSmoke) fills In from the pawn and hands Out to a Niagara system; this file decides HOW MUCH, WHAT COLOUR and HOW FAST, the system only draws it.
// Physics, numbers and sources: Docs/Research/EXHAUST_SMOKE_REFERENCE.md (section 6 is this file). Decision: Docs/DECISIONS.md D-SMK1. Tests: Tests/VehicleCore/Test_Smoke*.cpp.
//
// The idea in one paragraph: a diesel smokes black when it burns more fuel than its air can burn (lambda, the air-fuel ratio, falls): after a throttle step before the turbo has spooled,
// at full pedal and low rpm, in thin air, with a worn pump. It smokes white when the engine is cold (unburned fuel) or the exhaust steam condenses in cold air, blue when it burns oil
// (overrun, cold, worn). Smoke is expressed as the light absorption coefficient k (m^-1) of the gas at the pipe: the legal free-acceleration limit is 2.4-3 m^-1, a Ringelmann
// shade 1 plume from a 127 mm pipe is 1.8 m^-1. A per-vehicle smoke class carries the era and the condition of the engine (BS-VI with a filter ... a neglected old lorry).
#pragma once

namespace HtsSmoke
{
	constexpr int NumClasses = 5;

	/** The numbers of one smoke class (research section 6). */
	struct ClassParams
	{
		const char* Name;
		double LambdaFull;      // air-fuel equivalence ratio at steady full load, sea level, at the rpm of full boost (the smoke limit of the engine)
		double LimiterQuality;  // 1 = the injection never exceeds what the boost allows (electronic), 0 = the pump gives what the pedal asks (the excess only makes soot)
		double SootMul;         // injector / pump condition: soot at a given lambda
		double Filter;          // share of the soot a particulate filter lets through (1 = none)
		double ColdWhite;       // white smoke of the cold engine (unburned fuel)
		double OilBlue;         // blue smoke of burnt oil
		double AltSens;         // 0..1 how much of the thin air shows up as a richer mixture (a mechanical pump does not compensate)
		double StartBurst;      // the cloud when the engine catches
	};

	/** 0 clean (BS-VI + particulate filter), 1 modern (BS-IV, common rail), 2 standard (BS-III, serviced), 3 old (BS-II and older), 4 smoker (worn, neglected). Outside 0..4: clamped. */
	const ClassParams& ClassOf(int SmokeClass);

	/** What the smoke needs to know of the engine (the vehicle spec's numbers). */
	struct EngineSpec
	{
		int SmokeClass = 2;
		bool bTurbo = true;
		double IdleRpm = 600.0, PeakTorqueRpm = 1200.0, RatedRpm = 1800.0, RedlineRpm = 2100.0;
		double PeakTorqueNm = 1570.0;
		double TurboOffTorque = 0.4, TurboLag = 0.8;                                   // as the core's Spec: the unboosted share of the torque, the spool-up time
		double AltitudeFullPowerM = 1000.0, AltitudePowerLossPerKm = 0.07;             // as the core's Spec
		double PipeDiameterM = 0.127;                                                  // 5 inch
	};

	/** The air around the truck (HtsEnv::Sample; defaults without a world state). */
	struct Ambient
	{
		double TempC = 20.0, Humidity01 = 0.5, AltitudeM = 0.0;
	};

	/** One frame from the vehicle. Foreign numbers: every field may be NaN, infinite or out of range; Step cleans them. */
	struct In
	{
		double Dt = 1.0 / 60.0;
		bool bEngineRunning = false;     // the engine runs under its own power (ignition on, caught)
		bool bCranking = false;          // the starter turns it
		double Rpm = 0.0;
		double Pedal = 0.0;              // the fuel the driver asks for, 0..1 (after the traction control; the pedal, not the torque)
		double Boost = -1.0;             // 0..1 turbo boost of the core; below 0 = not known, estimated with the core's own law
		double AltPower = -1.0;          // the engine's share of its power in the thin air (the core's AltitudePowerNow); below 0 = from the spec and the altitude
		bool bShifting = false;          // the clutch is open in a gear change: no fuel
		bool bEngineBrake = false;       // exhaust / compression brake acts
		double SpeedMs = 0.0;            // along the body, for the spawn rate and the wake
	};

	/** What leaves the pipe this frame (already smoothed: the silencer's volume, no flicker). */
	struct Out
	{
		double Lambda = 99.0;            // air-fuel equivalence ratio of the combustion (99 = no fuel burnt)
		double KSoot = 0.0, KWhite = 0.0, KBlue = 0.0, KVapour = 0.0, KStart = 0.0;   // m^-1 at the pipe, by cause
		double KTotal = 0.0;
		double Opacity0 = 0.0;           // 0..1 opacity of the first puff (1 - exp(-KTotal x pipe diameter))
		double Ringelmann = 0.0;         // 0..5 the shade a viewer would give the plume at the pipe (20 % steps of opacity over the pipe)
		double Tint[3] = { 0.5, 0.5, 0.5 };   // colour of the smoke (albedo): dark for soot, bright for white, bluish for oil
		double SpawnRate = 0.0;          // puffs per second for the emitter (0 = nothing visible: the emitter is off)
		double ExitSpeedMs = 0.0;        // speed of the gas out of the pipe
		double ExitTempC = 20.0;
		double BuoyancyAccel = 0.0;      // m/s2 the hot gas accelerates upward at the pipe (g x density deficit); the plume loses it as it mixes
		double ExhaustKgS = 0.0;         // mass flow of the exhaust
		double CoolantC = 20.0;          // the engine's temperature (the smoke core's own warm-up model)
		double Boost = 0.0;              // the boost the model used (given or estimated)
		bool bEmitting = false;
		bool bStartPuff = false;         // true in the frame the engine catches and the cloud starts
	};

	class Smoke
	{
	public:
		explicit Smoke(const EngineSpec& InSpec = EngineSpec());

		/** A stopped truck in this air: the engine as cold as the air, or CoolantC (>= 0) for a warm one. */
		void Reset(const Ambient& A, double CoolantC = -1.0);

		const Out& Step(const In& I, const Ambient& A);
		const Out& Get() const { return O; }
		const EngineSpec& Spec() const { return S; }

		// ---- the pure parts (pinned by the tests)
		/** Soot opacity k (m^-1) of the engine-out gas at an air-fuel equivalence ratio, before the class: 0.12 exp((1.7 - lambda) / 0.15), capped at 40. */
		static double SootK(double Lambda);
		/** ISA air density relative to sea level (the formula of the vehicle core). */
		static double AirDensityRatio(double AltitudeM);
		static double PressureHpa(double AltitudeM);
		/** Water vapour mixing ratio (kg/kg) of saturated air (Magnus formula over water, below 0 C over ice). */
		static double SaturationMixingRatio(double TempC, double PressureHpa);
		/** The most liquid water (kg per kg of mixture) that the mixing line of the exhaust and the ambient air condenses; 0 = no steam. */
		static double Condensate(double AmbTempC, double Humidity01, double PressureHpa, double ExhTempC, double Lambda);
		/** Speed on the axis of a turbulent round jet: 6.2 u0 d0 / x (x beyond 6 diameters; before it the exit speed). */
		static double JetSpeed(double ExitSpeed, double Diameter, double X);
		/** Briggs buoyancy flux F = g v d^2 / 4 x (Te - Ta) / Te (m^4/s^3). */
		static double BuoyancyFlux(double ExitSpeed, double Diameter, double ExhTempK, double AmbTempK);
		/** Rise of a bent-over buoyant plume, m: 1.6 F^(1/3) x^(2/3) / u. */
		static double BriggsRise(double Flux, double X, double WindSpeed);

	private:
		EngineSpec S;
		Out O;
		double BoostEst = 0.0;
		double CoolantC = 20.0;
		double StartT = 99.0;            // s since the engine caught (the cloud)
		double StartCold = 0.0;          // how cold it was then, 0..1
		double SinceStart = 99.0;        // s since the last cloud began (key spam)
		double OffT = 99.0;
		bool bWasRunning = false;
		bool bEmitState = false;
		double Sm[5][2] = {};            // the smoothed k components (soot, white, blue, vapour, start), two stages each: the silencer is a volume, not a wire
	};

	/** Smoke of a traffic vehicle that has no engine model: speed, acceleration and grade give the pedal, rpm and boost. Heavy vehicles only; Dt in s. Mass in kg, power in kW. */
	struct TrafficIn
	{
		double Dt = 0.1;
		double SpeedMs = 0.0, AccelMs2 = 0.0, GradeFrac = 0.0;
		double MassKg = 12000.0, PowerKw = 200.0;
		bool bEngineRunning = true;
	};
	/** The pedal fraction (0..1) a vehicle needs for this motion (rolling, grade, drag, acceleration against its power). */
	double TrafficPedal(const TrafficIn& I);
	/** The engine signals of a traffic vehicle from its motion (an automatic box's rpm, the pedal above, the boost estimated by Smoke): feed Smoke::Step with it every 0.1 s or so. */
	In TrafficToIn(const TrafficIn& I, const EngineSpec& S);
}

namespace HtsSmoke
{
	/** Where the exhaust leaves the vehicle. */
	enum class Layout : int
	{
		None = 0,       // no visible exhaust effect (a petrol car or bike: clean, nothing to draw)
		Stack,          // a vertical stack behind the cab of a lorry or tractor: the gas leaves upward
		SideBack,       // a side pipe under the body behind the cab (the Yak, the Markhor): back and out, a little down
		RearLow,        // an under-body tail pipe at the rear (cars, vans, buses, tempos): back, close to the road
	};

	/** The smoke data of one vehicle of the catalogue: the class (era and condition of the engine) and the pipe. Position in vehicle space (X forward, Y right, Z up, m, origin on the ground under the vehicle). */
	struct VehicleSmoke
	{
		int SmokeClass = 2;
		Layout Where = Layout::RearLow;
		bool bHasPos = false;                // false: the position comes from the size of the vehicle (PipePosition)
		double X = 0.0, Y = 0.0, Z = 0.0;
		double DiameterM = 0.05;
		double EngineTorqueNm = 0.0;         // traffic vehicles have no spec: a torque class for the exhaust flow (0 = take the player truck's)
		double PowerKw = 0.0;                // for TrafficPedal
		double MassKg = 0.0;
		bool bDrawPipe = false;              // the model has no visible exhaust there: the smoke component draws a plain stack (a smoke from nowhere looks like a smoke from the air)
	};

	/** The smoke data of the catalogue vehicle with this id (Data/Vehicles/catalogue.json "id": heavy_yak, traffic_bus_hill_a, ...); an unknown id gets the default of a rear-low class-2 diesel. */
	VehicleSmoke SmokeOfVehicle(const char* VehicleId);
	/** The catalogue ids that have an entry (for the test that every vehicle of the catalogue is covered). */
	int SmokeTableCount();
	const char* SmokeTableId(int Index);
	/** The pipe position of a vehicle: the table's own, or from the size of the model (length, width, height, m) and the layout. */
	void PipePosition(const VehicleSmoke& V, double Length, double Width, double Height, double Out[3]);
	/** The unit direction the gas leaves in, vehicle space (X forward, Y right, Z up). */
	void PipeDirection(Layout L, double Out[3]);
	/** The share of a vehicle's speed that the air beside and behind the body carries along (its wake), 0..0.5: 0 standing, 0.45 from 4 m/s on (bluff-body wake: 0.3-0.5 of the speed). The Niagara system pulls the puffs towards Wind + WakeCarry x velocity, so a moving truck streams its smoke back instead of leaving it hanging beside the rear wheels. The sign of the speed does not matter; NaN gives 0. */
	double WakeCarry(double SpeedMs);

	/** Scale of the smoke tint (0.03..1) by the darkness of the place (HtsEnv Sample::Darkness01, 0 day .. 1 night): the puffs are pre-lit white and would glow in the dark (night film 2026-10-28). NaN gives 1. */
	double NightTintScale(double Darkness01);

	/** True when the imported SM_HTS_ExhaustStack has the size it was made with (about 37 x 18 x 270 cm bounds, length within 10 %, never wider than 0.5 m); a mesh that came in with the wrong FBX unit is not drawn (the cylinder is). */
	bool StackMeshFits(double WidthXCm, double WidthYCm, double LengthCm);
	/** The size multiplier of a puff of the Niagara system (its sprite is 2.4 m x R(s) x this, R ending at 1.05 m) from the pipe's diameter (m) and the exhaust mass flow (kg/s): about 0.8 for a 100 mm pipe at full flow, a plume 2 m wide at its end. Always finite and positive. */
	double PuffScale(double PipeDiameterM, double ExhaustKgS);
	/** The optical depth (dimensionless) a puff is given at birth for the soot opacity k (m^-1) of the gas and the pipe diameter (m): the physical k x d is far too faint for an eye (QA 2026-10-28: dots in the air), so it is art-directed as 1.8 x (k d)^0.95, capped at 3 (idle 0.02, cruise 0.06, a full-load climb 0.36, a launch 1.8). */
	double VisibleTau0(double KTotal, double PipeDiameterM);
	/** The soot opacity k (m^-1) the picture is made from: the soot, blue oil, steam and start cloud as they are, the white of a cold engine at a third (a cold start must not draw a white pillar that reads as steam; art direction 2026-10-28). */
	double VisibleK(const Out& O);
}
