// The sound of the front end (main menu, settings, job screens, pause): a calm music bed, the live ambience of the fly-over valley and the UI sounds, all synthesised here (no recording).
// Plain C++, no Unreal types, no allocation after construction, no locks, deterministic for a seed (Docs/Research/VEHICLE_AUDIO_REFERENCE.md section 11, Docs/DRIVING.md "Menu audio").
// Music: a slow alap in raga Pahadi (the raga of the hill songs) on a bamboo flute over a tanpura drone (Pa Sa Sa Sa, the strings buzzing on their jawari bridge) and a soft pad, in a
// valley-sized reverb. The score repeats every MenuLoopSeconds; every voice runs on through the repeat, so the loop has no seam to click. Ambience: wind in gusts, the low air of the
// valley, distant birds, now and then a far truck horn echoing off the slopes. UI: short sounds tuned to the music's Sa, so they sit in its key.
#pragma once

#include <cstdint>
#include <vector>

#include "Vehicle/Core/HtsAudSynth.h"

namespace HtsAud
{
	/** What the front end asks to hear (the glue maps the UI's cues onto these). */
	enum class UiSound : uint8_t { Move, ValueTick, Confirm, Back, Refused, Transition, JobTaken, Count };

	/** The targets of one render call; the synthesiser glides to them (music and ambience over about a second, so a screen change never cuts them). Linear gains, 0 .. 1. */
	struct MenuMixIn
	{
		float Music = 0.f, Ambience = 0.f, Ui = 1.f;
	};

	/** One flute note of the score: start and length in seconds within the loop, the scale degree (0 Sa, 1 Re, 2 Ga, 3 Ma, 4 Pa, 5 Dha, 6 Ni), the octave (-1 low, 0 middle, 1 high). */
	struct MenuNote
	{
		double Start = 0.0, Dur = 0.0;
		int Degree = 0, Octave = 0;
	};

	constexpr double MenuLoopSeconds = 72.0;      // 15 tanpura cycles of 4.8 s
	constexpr double MenuSaHz = 138.59;           // the tanpura's Sa (C#3); the flute plays an octave above
	constexpr double MenuPluckSeconds = 1.2;      // one tanpura string every 1.2 s: Pa, Sa, Sa, low Sa

	/** The flute's score (sorted by start, each note inside the loop). */
	const std::vector<MenuNote>& MenuScore();
	/** The pitch of a scale degree in Hz (just intonation over MenuSaHz x 2). */
	double MenuNoteHz(int Degree, int Octave);

	/** The bus volume the front end's slider asks for: Bus (0 .. 1) times Master (0 .. 1) unless the engine already applies master to everything. Not finite or out of range: clamped; 0 is silence. */
	float BusGain(double Master, double Bus, bool bMasterAppliedByEngine);

	class MenuSynth
	{
	public:
		explicit MenuSynth(float SampleRate, uint32_t Seed = 1);
		~MenuSynth();
		MenuSynth(const MenuSynth&) = delete;
		MenuSynth& operator=(const MenuSynth&) = delete;

		/** Starts a UI sound (the audio thread; the glue queues them). The same sound again within 40 ms is dropped (a mouse sweeping over a list must not buzz). */
		void Play(UiSound S);

		/** Renders Frames stereo frames, interleaved L R, into Out. */
		void Render(float* Out, int Frames, const MenuMixIn& In);

		float SampleRate() const { return Fs; }
		/** Seconds into the score (it runs only while the music or the ambience is heard). */
		double ScoreTime() const { return ScoreT; }
		float LastPeak() const { return Peak; }
		int BirdCalls() const { return BirdCount; }
		int Horns() const { return HornCount; }
		int UiStarted() const { return UiCount; }
		int UiDropped() const { return UiDrops; }

	private:
		struct Impl;
		Impl* I = nullptr;
		float Fs = 48000.f;
		double ScoreT = 0.0;
		float Peak = 0.f;
		int BirdCount = 0, HornCount = 0, UiCount = 0, UiDrops = 0;
	};
}
