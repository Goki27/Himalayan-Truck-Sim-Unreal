// The sound moments of the front end. The screens and the flow only say WHAT happened; whoever plays sounds (the menu audio) listens through UHtsUiSubsystem::OnUiCue.
// Plain C++ so that the widgets, which know no subsystem, can emit a cue through one process-wide sink.
#pragma once

#include <cstdint>
#include <functional>

namespace HtsUi
{
	enum class Cue : uint8_t { ScreenShown, FocusMoved, Confirmed, Back, Refused, ValueChanged, JobTaken, Count };

	const char* CueName(Cue C);

	/** One sink at a time (the UI subsystem of the running game instance); nullptr removes it. Game thread only. */
	void SetCueSink(std::function<void(Cue)> Sink);
	void EmitCue(Cue C);
}
