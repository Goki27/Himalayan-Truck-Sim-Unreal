// What the player says to the other road users: horn, headlight flash, high beam, indicators, hazards. Plain C++ (no Unreal types) so that a test can pin the rules; the pawn feeds it the keys every tick
// and the game mode hands the snapshot to the traffic (Docs/DRIVING.md "Player signals"). Counters, not events: the traffic compares them with what it saw last tick, so no event is lost between ticks.
#pragma once

#include <algorithm>
#include <cmath>

namespace HtsVeh
{
	struct PlayerSignals
	{
		int HornBlasts = 0;               // key-downs since the level started (a held key is one blast)
		double HornHeldSeconds = 0.0;     // the length of the blast in progress, 0 when the horn is not sounding
		double LastHornTime = -1e9;       // game seconds of the last key-down
		int Flashes = 0;                  // high-beam taps: the high beam went on and off again within FlashMaxSeconds
		double LastFlashTime = -1e9;      // game seconds when the last flash ended
		int Headlights = 0;               // 0 off, 1 low beam, 2 high beam (held)
		int Indicator = 0;                // -1 left, 0 off, +1 right
		bool bHazards = false;
		bool bEngineRunning = false;
	};

	struct SignalKeys
	{
		bool bHornDown = false;           // the horn key is down this tick
		bool bHighBeamDown = false;       // the high-beam / flash key is down this tick
		bool bHeadlightsPressed = false;  // the headlight key went down this tick (toggles the low beam)
		bool bIndicatorLeftPressed = false, bIndicatorRightPressed = false, bHazardsPressed = false;
	};

	class SignalState
	{
	public:
		static constexpr double FlashMaxSeconds = 0.6;

		/** One game tick. Time that does not advance (Dt <= 0, NaN) changes nothing: a paused game keeps its keys. */
		void Update(const SignalKeys& K, double Dt, double GameTime, bool bEngineRunning)
		{
			if (!(Dt > 0.0) || !std::isfinite(Dt) || !std::isfinite(GameTime)) return;
			Sig.bEngineRunning = bEngineRunning;

			// the horn: each key-down is a blast; the length of the blast in progress grows while the key is down
			if (K.bHornDown)
			{
				if (!bHornWasDown) { ++Sig.HornBlasts; Sig.LastHornTime = GameTime; Sig.HornHeldSeconds = 0.0; }
				Sig.HornHeldSeconds += Dt;
			}
			else Sig.HornHeldSeconds = 0.0;
			bHornWasDown = K.bHornDown;

			// the high beam: held = high beam; a tap (down and up within FlashMaxSeconds) is a flash
			if (K.bHighBeamDown) { if (!bBeamWasDown) BeamHeld = 0.0; BeamHeld += Dt; }
			else if (bBeamWasDown)
			{
				if (BeamHeld <= FlashMaxSeconds) { ++Sig.Flashes; Sig.LastFlashTime = GameTime; }
				BeamHeld = 0.0;
			}
			bBeamWasDown = K.bHighBeamDown;
			if (K.bHeadlightsPressed) LowBeam = !LowBeam;
			Sig.Headlights = K.bHighBeamDown ? 2 : (LowBeam ? 1 : 0);

			// indicators and hazards: a press toggles, left and right cancel each other
			if (K.bIndicatorLeftPressed) Sig.Indicator = Sig.Indicator == -1 ? 0 : -1;
			if (K.bIndicatorRightPressed) Sig.Indicator = Sig.Indicator == 1 ? 0 : 1;
			if (K.bHazardsPressed) Sig.bHazards = !Sig.bHazards;
		}

		const PlayerSignals& Get() const { return Sig; }

	private:
		PlayerSignals Sig;
		bool bHornWasDown = false, bBeamWasDown = false, LowBeam = false;
		double BeamHeld = 0.0;
	};
}
