// HtsExhaustSmoke: the exhaust smoke of the player's truck (Docs/DRIVING.md "Exhaust smoke", research Docs/Research/EXHAUST_SMOKE_REFERENCE.md, decision D-SMK1). Every frame the pawn hands it the sim output
// and the pedal; the tested plain-C++ core (Vehicle/Core/HtsSmoke.h: air-fuel ratio from the boost deficit, soot opacity, cold-engine white, steam, blue oil, the smoke class of the vehicle) decides how much
// smoke, what colour and how fast the gas leaves the pipe; this component only carries those numbers to a Niagara system (NS_HTS_ExhaustSmoke, flipbooks rendered from our own Blender puff) attached to the
// vehicle's own exhaust pipe (stack or side pipe, Data in HtsSmokeTable). The world state supplies the air (temperature, humidity, wind), the sun is read by the material.
// Traffic uses the same core at idle quality near the player (UHtsTrafficSmoke, Vehicle/HtsTrafficSmoke.h).
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Vehicle/Core/HtsSmoke.h"
#include "HtsExhaustSmoke.generated.h"

class UNiagaraComponent;
class UNiagaraSystem;
class UStaticMeshComponent;

/** Numbers between the smoke core and the Niagara system NS_HTS_ExhaustSmoke (Docs/EXHAUST_SMOKE.md "calibration"). The speeds go to Niagara as they are (the system's drag is the jet's own: 1.1 + 18 exp(-age / 0.15) per second);
 *  the visibility gain of the opacity (the line of sight crosses many puffs, so the optical depth of one puff is multiplied) lives in the material M_HTS_ExhaustSmoke (the Constant 96 that multiplies the dynamic parameter: change it in the editor), TauGain stays 1. */
namespace HtsSmokeFx
{
	constexpr float VelocityScale = 1.0f;
	constexpr float TauGain = 1.0f;
}
class UHtsVehicleSpec;
struct FHtsVehicleOutput;

UCLASS(ClassGroup = (Hts))
class HIMALAYANTRUCKSIM_API UHtsExhaustSmoke : public UActorComponent
{
	GENERATED_BODY()

public:
	UHtsExhaustSmoke();
	virtual ~UHtsExhaustSmoke() override;

	/** Builds the core from the spec and the catalogue's smoke entry of this vehicle and attaches the Niagara system at the exhaust pipe. AttachTo is the component the vehicle space hangs on,
	 *  OriginInAttachCm the vehicle origin (ground under the vehicle at rest) in that component's frame (cm). A missing system asset logs once and leaves the effect off (the core still runs). */
	void Setup(FName VehicleId, const UHtsVehicleSpec& Spec, USceneComponent* AttachTo, const FVector& OriginInAttachCm);

	/** Every frame: the sim output, the pedal after the driver (0..1), the ignition, the starter, the real altitude (m) and the frame time. */
	void Update(const FHtsVehicleOutput& Output, float Pedal, bool bIgnition, bool bStarter, float AltitudeM, float Dt);

	/** The engine starts cold (the coolant at the ambient temperature, as a truck that stood all night) or warm. Default cold; the debug and the drive arguments can warm it. */
	void SetEngineTemperature(float CoolantC);

	/** What the core said last frame. */
	const HtsSmoke::Out& LastOut() const { return Out; }
	bool HasEffect() const { return Fx != nullptr; }

#if !UE_BUILD_SHIPPING
	/** Debug (never shipped): hold the rpm, the pedal and the boost (<0 = estimated) that go into the core; Rpm 0 lets go. */
	void DebugHold(float Rpm, float Pedal, float Boost, bool bBrake = false);
	/** Debug: override the air (temperature C, relative humidity 0..1, altitude m); NaN temperature lets go. */
	void DebugAmbient(float TempC, float Humidity, float AltitudeM);
	void DebugClass(int32 SmokeClass);
	void DebugWarm(bool bWarm);
	void LogStats() const;
	/** The cost of the last Update (ms). */
	float LastUpdateMs = 0.f;
#endif

private:
	void PushToNiagara(float Dt);
	void PullAir(float Dt);

	TUniquePtr<HtsSmoke::Smoke> Core;
	HtsSmoke::Out Out;
	HtsSmoke::Ambient Air;
	HtsSmoke::EngineSpec EngineSpec;
	HtsSmoke::VehicleSmoke Pipe;
	FVector PipeLocalDir = FVector(0, 0, 1);       // vehicle space (X forward, Y right, Z up), unit
	FName VehicleId;
	float WindX = 0.f, WindY = 0.f, WindZ = 0.f;   // m/s, from the world state
	float NightScale = 1.f;                        // HtsSmoke::NightTintScale of the place: the pre-lit puffs must not glow at night
	float AirPullT = 0.f;
	bool bAirFromWorld = true;
	bool bMissingLogged = false;
	bool bWasRunning = false;
	float IdleOffT = 0.f;                          // s the effect has been invisible: the component is switched off after a few seconds

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> Fx;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> StackMesh;     // the plain stack the model lacks (VehicleSmoke::bDrawPipe)

	// the look's numbers; the drive arguments' "smoke_tune": {"puff", "tau", "exit", "rate", "stack": [x, y, z]} changes them in a debug build for the film iterations
	float TunePuff = 1.f, TuneTau = 1.f, TuneRate = 1.f, TuneWind = 1.f;   // TuneWind scales the vertical world wind (debug: "wind": 0 finds out whether an updraft lifts the plume)
	float TuneExitMs = 12.f;                       // the gas leaves the pipe at up to 100 m/s; the plume's first metre is what the eye sees, so the visual jet is capped (the drag stops it within 2-4 m)
	FVector TuneStackM = FVector::ZeroVector;      // != 0: the pipe position (vehicle space, m) instead of the table's

#if !UE_BUILD_SHIPPING
	bool bHold = false;
	float HoldRpm = 0.f, HoldPedal = 0.f, HoldBoost = -1.f;
	bool bAmbientForced = false;
	bool bHoldBrake = false;
	bool bStatsLog = false;                        // drive arguments "smoke_stats": true: the stats line every 3 s
	float StatsT = 0.f;
	struct FSmokeRow { float T, Rpm, Pedal, Boost; bool bBrake; };
	TArray<FSmokeRow> HeldScript;                  // drive arguments "smoke_script": [[seconds, rpm, pedal, boost (-1 estimated), exhaust brake 0/1], ...]
	int32 HeldIdx = 0;
	float HeldT = 0.f;
#endif
};
