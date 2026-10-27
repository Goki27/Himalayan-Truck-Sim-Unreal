#include "UI/Core/HtsUiCue.h"

#include <utility>

namespace HtsUi
{
	namespace
	{
		std::function<void(Cue)> GCueSink;
	}

	const char* CueName(Cue C)
	{
		switch (C)
		{
		case Cue::ScreenShown: return "ScreenShown";
		case Cue::FocusMoved: return "FocusMoved";
		case Cue::Confirmed: return "Confirmed";
		case Cue::Back: return "Back";
		case Cue::Refused: return "Refused";
		case Cue::ValueChanged: return "ValueChanged";
		case Cue::JobTaken: return "JobTaken";
		default: return "?";
		}
	}

	void SetCueSink(std::function<void(Cue)> Sink) { GCueSink = std::move(Sink); }

	void EmitCue(Cue C)
	{
		if (GCueSink) GCueSink(C);
	}
}
