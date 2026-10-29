// The weather on the road under a place, in the form the wheels' grip takes (Vehicle/Core/HtsVehGrip.h), from the world state subsystem. Game thread; the result is a plain struct passed by value.
// Used by the truck pawn (pushed to the physics thread) and meant for the traffic AI: HtsVeh::GripOf(HtsVeh::Surface::AsphaltDry, HtsGripAt(World, Location)).Mu is the friction multiplier of a paved road there
// (1 dry, 0.65 soaked, about 0.55 with standing water, 0.25 snow, 0.10 ice); times Spec::TyreGrip (0.8) it is the friction of a truck tyre. Docs/SURFACE_GRIP.md.
#pragma once

#include "CoreMinimal.h"
#include "Vehicle/Core/HtsVehGrip.h"
#include "World/HtsWorldStateSubsystem.h"

inline HtsVeh::GripEnv HtsGripEnvOfSample(const HtsEnv::Sample& S)
{
	HtsVeh::GripEnv G;
	G.Wetness = S.Wetness; G.Puddle = S.Puddle; G.SnowCover01 = S.SnowCover01; G.Ice01 = S.Ice01;
	return G;
}

/** The weather on the road at a location (Unreal cm); a covered place (tunnel, roof) gets no rain, snow or wind. */
inline HtsVeh::GripEnv HtsGripAt(const UHtsWorldStateSubsystem& Wx, const FVector& WorldLocation, bool bCovered = false)
{
	return HtsGripEnvOfSample(Wx.SampleAt(WorldLocation, bCovered));
}
