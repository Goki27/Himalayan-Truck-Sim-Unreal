// The few types that the HUD prompts (HtsVehView.h) and the engine start sequence (HtsVehIgnition.h) share, so that neither has to include the other. Plain C++.
#pragma once

namespace HtsVeh
{
	enum class EngineView { Off, Cranking, Running };

	namespace Ignition
	{
		enum class Hint { None, HoldToStart, ClutchRequired, Cranking, DidNotCatch, Stalled };
	}
}
