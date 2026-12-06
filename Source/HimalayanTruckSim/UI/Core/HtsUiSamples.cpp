#include "UI/Core/HtsUiSamples.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace HtsUi::Samples
{
	namespace
	{
		uint32_t Rd32(const uint8_t* P) { return uint32_t(P[0]) | uint32_t(P[1]) << 8 | uint32_t(P[2]) << 16 | uint32_t(P[3]) << 24; }
		uint16_t Rd16(const uint8_t* P) { return uint16_t(P[0] | P[1] << 8); }
		const char* const SlotFiles[4] = { "Data/AudioUi/HTS_SFX_UI_01.wav", "Data/AudioUi/HTS_SFX_UI_02.wav", "Data/AudioUi/HTS_SFX_UI_03.wav", "Data/AudioUi/HTS_SFX_UI_04.wav" };
		const char* const MusicFiles[MusicCount] = { "Data/AudioUi/HTS_Music_MainMenu_01.wav", "Data/AudioUi/HTS_Music_MainMenu_02.wav" };
		constexpr double DebounceSeconds = 0.040;
		constexpr float MusicGlideSeconds = 0.35f;   // time constant: about a second to settle
	}

	bool SlotForCue(Cue C, Slot& Out)
	{
		switch (C)
		{
		case Cue::FocusMoved: case Cue::ValueChanged: Out = Slot::Hover; return true;
		case Cue::Confirmed: Out = Slot::Click; return true;
		case Cue::Back: case Cue::Refused: Out = Slot::Back; return true;
		case Cue::JobTaken: Out = Slot::Accept; return true;
		default: return false;
		}
	}

	const char* SlotFile(Slot S) { return static_cast<int>(S) >= 0 && S < Slot::Count ? SlotFiles[static_cast<int>(S)] : ""; }
	const char* MusicFile(int Index) { return Index >= 0 && Index < MusicCount ? MusicFiles[Index] : ""; }

	int NextTrack(int Prev, int Count, uint32_t Rand)
	{
		if (Count <= 0) return -1;
		if (Count == 1) return 0;
		if (Prev < 0 || Prev >= Count) return static_cast<int>(Rand % static_cast<uint32_t>(Count));
		const int K = static_cast<int>(Rand % static_cast<uint32_t>(Count - 1));   // among the others
		return K >= Prev ? K + 1 : K;
	}

	bool ParseWav16(const std::vector<uint8_t>& B, Pcm& Out)
	{
		if (B.size() < 12 || std::memcmp(B.data(), "RIFF", 4) != 0 || std::memcmp(B.data() + 8, "WAVE", 4) != 0) return false;
		int Channels = 0, Rate = 0;
		bool HaveFmt = false;
		size_t P = 12;
		while (P + 8 <= B.size())
		{
			const uint8_t* H = B.data() + P;
			const size_t Size = Rd32(H + 4);
			const size_t Body = P + 8;
			if (std::memcmp(H, "fmt ", 4) == 0)
			{
				if (Size < 16 || Body + 16 > B.size()) return false;
				const uint16_t Tag = Rd16(B.data() + Body), Ch = Rd16(B.data() + Body + 2), Bits = Rd16(B.data() + Body + 14);
				if (Tag != 1 || Bits != 16 || (Ch != 1 && Ch != 2)) return false;
				Channels = Ch; Rate = static_cast<int>(Rd32(B.data() + Body + 4));
				if (Rate <= 0 || Rate > 384000) return false;
				HaveFmt = true;
			}
			else if (std::memcmp(H, "data", 4) == 0)
			{
				if (!HaveFmt) return false;
				const size_t Avail = B.size() - Body;
				const size_t Bytes = std::min(Size, Avail);
				const size_t Frames = Bytes / (2u * static_cast<size_t>(Channels));
				Out.Rate = Rate;
				Out.Stereo.resize(Frames * 2);
				for (size_t F = 0; F < Frames; ++F)
				{
					const uint8_t* S = B.data() + Body + F * 2u * static_cast<size_t>(Channels);
					const float L = static_cast<int16_t>(Rd16(S)) / 32768.f;
					const float R = Channels == 2 ? static_cast<int16_t>(Rd16(S + 2)) / 32768.f : L;
					Out.Stereo[F * 2] = L; Out.Stereo[F * 2 + 1] = R;
				}
				return Frames > 0;
			}
			P = Body + Size + (Size & 1u);
			if (P < Body) return false;   // overflow
		}
		return false;
	}

	void Player::SetSlot(Slot S, Pcm P)
	{
		const int I = static_cast<int>(S);
		if (I < 0 || S >= Slot::Count || P.Rate <= 0 || P.Frames() <= 0) return;
		Sfx[I] = std::move(P);
	}

	void Player::SetMusic(int Index, Pcm P)
	{
		if (Index < 0 || Index >= MusicCount || P.Rate <= 0 || P.Frames() <= 0) return;
		Music[Index] = std::move(P);
	}

	bool Player::HasSlot(Slot S) const { return static_cast<int>(S) >= 0 && S < Slot::Count && Sfx[static_cast<int>(S)].Frames() > 0; }

	bool Player::HasMusic() const
	{
		for (const Pcm& M : Music) if (M.Frames() > 0) return true;
		return false;
	}

	void Player::Play(Slot S)
	{
		if (!HasSlot(S)) return;
		const int I = static_cast<int>(S);
		if (LastPlay[I] >= 0.0 && Clock - LastPlay[I] < DebounceSeconds) { ++NDropped; return; }
		if (static_cast<int>(Voices.size()) >= MaxVoices) { ++NDropped; return; }
		LastPlay[I] = Clock;
		Voices.push_back({ S, 0.0 });
		++NStarted;
	}

	void Player::PickTrack()
	{
		int Loaded[MusicCount], N = 0;
		for (int I = 0; I < MusicCount; ++I) if (Music[I].Frames() > 0) Loaded[N++] = I;
		if (N == 0) { Track = -1; return; }
		Rng ^= Rng << 13; Rng ^= Rng >> 17; Rng ^= Rng << 5;
		int PrevIdx = -1;
		for (int K = 0; K < N; ++K) if (Loaded[K] == Track) PrevIdx = K;
		const int Next = Loaded[NextTrack(PrevIdx, N, Rng)];
		if (Next == Track && N > 1) ++NRepeats;
		Track = Next;
		TrackPos = 0.0;
	}

	void Player::Render(float* Out, int Frames, float SampleRate, float MusicTarget, float UiGain)
	{
		if (!Out || Frames <= 0 || !(SampleRate > 0.f)) return;
		if (!std::isfinite(MusicTarget)) MusicTarget = 0.f;
		if (!std::isfinite(UiGain)) UiGain = 0.f;
		MusicTarget = std::clamp(MusicTarget, 0.f, 2.f);
		UiGain = std::clamp(UiGain, 0.f, 4.f);
		const float Coef = 1.f - std::exp(-1.f / (SampleRate * MusicGlideSeconds));
		const double Dt = 1.0 / static_cast<double>(SampleRate);
		const bool MusicOn = HasMusic();
		for (int F = 0; F < Frames; ++F)
		{
			float L = 0.f, R = 0.f;
			MusicGain += (MusicTarget - MusicGain) * Coef;
			const bool Audible = MusicGain > 0.0005f || MusicTarget > 0.f;
			if (MusicOn && Audible)
			{
				if (Track < 0 || TrackPos >= Music[Track].Frames() - 1) PickTrack();
				if (Track >= 0)
				{
					const Pcm& M = Music[Track];
					const int I = static_cast<int>(TrackPos);
					const float T = static_cast<float>(TrackPos - I);
					const int J = std::min(I + 1, M.Frames() - 1);
					L += (M.Stereo[I * 2] + (M.Stereo[J * 2] - M.Stereo[I * 2]) * T) * MusicGain;
					R += (M.Stereo[I * 2 + 1] + (M.Stereo[J * 2 + 1] - M.Stereo[I * 2 + 1]) * T) * MusicGain;
					TrackPos += static_cast<double>(M.Rate) * Dt;
					MusicPos += Dt;
				}
			}
			for (size_t V = 0; V < Voices.size();)
			{
				const Pcm& P = Sfx[static_cast<int>(Voices[V].S)];
				const int I = static_cast<int>(Voices[V].Pos);
				if (I >= P.Frames()) { Voices.erase(Voices.begin() + static_cast<std::ptrdiff_t>(V)); continue; }
				const int J = std::min(I + 1, P.Frames() - 1);
				const float T = static_cast<float>(Voices[V].Pos - I);
				L += (P.Stereo[I * 2] + (P.Stereo[J * 2] - P.Stereo[I * 2]) * T) * UiGain;
				R += (P.Stereo[I * 2 + 1] + (P.Stereo[J * 2 + 1] - P.Stereo[I * 2 + 1]) * T) * UiGain;
				Voices[V].Pos += static_cast<double>(P.Rate) * Dt;
				++V;
			}
			Out[F * 2] += L; Out[F * 2 + 1] += R;
		}
		Clock += Dt * Frames;
		for (size_t V = 0; V < Voices.size();)
			if (static_cast<int>(Voices[V].Pos) >= Sfx[static_cast<int>(Voices[V].S)].Frames()) Voices.erase(Voices.begin() + static_cast<std::ptrdiff_t>(V)); else ++V;
	}
}
