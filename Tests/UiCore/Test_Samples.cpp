#include "HtsTest.h"

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "TestSupport.h"
#include "UI/Core/HtsUiSamples.h"

using namespace HtsUi::Samples;
using namespace HtsUiTest;

namespace
{
	std::vector<uint8_t> MakeWav(int Rate, int Channels, const std::vector<int16_t>& Interleaved, bool WithListChunk = false)
	{
		std::vector<uint8_t> B;
		auto U32 = [&](uint32_t V) { for (int i = 0; i < 4; ++i) B.push_back(uint8_t(V >> (8 * i))); };
		auto U16 = [&](uint16_t V) { B.push_back(uint8_t(V)); B.push_back(uint8_t(V >> 8)); };
		auto Tag = [&](const char* T) { for (int i = 0; i < 4; ++i) B.push_back(uint8_t(T[i])); };
		Tag("RIFF"); U32(0); Tag("WAVE");
		Tag("fmt "); U32(16); U16(1); U16(uint16_t(Channels)); U32(uint32_t(Rate)); U32(uint32_t(Rate * Channels * 2)); U16(uint16_t(Channels * 2)); U16(16);
		if (WithListChunk) { Tag("LIST"); U32(5); for (int i = 0; i < 5; ++i) B.push_back('x'); B.push_back(0); }   // odd size is padded to even
		Tag("data"); U32(uint32_t(Interleaved.size() * 2));
		for (int16_t S : Interleaved) U16(uint16_t(S));
		return B;
	}

	Pcm Constant(int Rate, int Frames, float V)
	{
		Pcm P; P.Rate = Rate; P.Stereo.assign(size_t(Frames) * 2, V); return P;
	}

	float PeakOf(const std::vector<float>& V) { float M = 0.f; for (float F : V) M = std::fmax(M, std::fabs(F)); return M; }
}

HTS_TEST(Samples_CueToSlot)
{
	Slot S{};
	HTS_CHECK(SlotForCue(HtsUi::Cue::FocusMoved, S) && S == Slot::Hover);
	HTS_CHECK(SlotForCue(HtsUi::Cue::ValueChanged, S) && S == Slot::Hover);
	HTS_CHECK(SlotForCue(HtsUi::Cue::Confirmed, S) && S == Slot::Click);
	HTS_CHECK(SlotForCue(HtsUi::Cue::Back, S) && S == Slot::Back);
	HTS_CHECK(SlotForCue(HtsUi::Cue::Refused, S) && S == Slot::Back);
	HTS_CHECK(SlotForCue(HtsUi::Cue::JobTaken, S) && S == Slot::Accept);
	HTS_CHECK(!SlotForCue(HtsUi::Cue::ScreenShown, S));   // the screen whoosh stays with the synth
	HTS_CHECK(!SlotForCue(HtsUi::Cue::Count, S));
}

HTS_TEST(Samples_FilesAreFourSoundsAndTwoTracks)
{
	for (int I = 0; I < int(Slot::Count); ++I)
		HTS_CHECK_MSG(std::string(SlotFile(Slot(I))).find("HTS_SFX_UI_0") != std::string::npos, "slot file");
	HTS_CHECK_EQ(std::string(SlotFile(Slot::Hover)), std::string("Data/AudioUi/HTS_SFX_UI_01.wav"));
	HTS_CHECK_EQ(std::string(SlotFile(Slot::Accept)), std::string("Data/AudioUi/HTS_SFX_UI_04.wav"));
	HTS_CHECK_EQ(MusicCount, 2);
	HTS_CHECK_EQ(std::string(MusicFile(1)), std::string("Data/AudioUi/HTS_Music_MainMenu_02.wav"));
	HTS_CHECK(std::string(MusicFile(-1)).empty() && std::string(MusicFile(2)).empty());
}

HTS_TEST(Samples_NextTrackNeverRepeats)
{
	for (uint32_t R = 0; R < 200; ++R)
	{
		HTS_CHECK(NextTrack(0, 2, R) == 1);
		HTS_CHECK(NextTrack(1, 2, R) == 0);
		const int N = NextTrack(2, 3, R);
		HTS_CHECK(N >= 0 && N < 3 && N != 2);
		const int First = NextTrack(-1, 2, R);
		HTS_CHECK(First >= 0 && First < 2);
	}
	HTS_CHECK_EQ(NextTrack(0, 1, 7), 0);       // one track: it has to repeat
	HTS_CHECK_EQ(NextTrack(0, 0, 7), -1);      // none
}

HTS_TEST(Samples_WavParse_StereoAndMono)
{
	Pcm P;
	HTS_REQUIRE(ParseWav16(MakeWav(44100, 2, { 16384, -16384, 32767, 0 }), P));
	HTS_CHECK_EQ(P.Rate, 44100);
	HTS_CHECK_EQ(P.Frames(), 2);
	HTS_CHECK_NEAR(P.Stereo[0], 0.5f, 1e-4); HTS_CHECK_NEAR(P.Stereo[1], -0.5f, 1e-4);
	Pcm M;
	HTS_REQUIRE(ParseWav16(MakeWav(32000, 1, { 16384, -16384 }), M));
	HTS_CHECK_EQ(M.Frames(), 2);
	HTS_CHECK_NEAR(M.Stereo[0], M.Stereo[1], 1e-6);   // mono is copied to both ears
	HTS_CHECK_NEAR(M.Stereo[2], -0.5f, 1e-4);
}

HTS_TEST(Samples_WavParse_SkipsOtherChunks)
{
	Pcm P;
	HTS_REQUIRE(ParseWav16(MakeWav(44100, 1, { 100, 200, 300 }, true), P));
	HTS_CHECK_EQ(P.Frames(), 3);
}

HTS_TEST(Samples_WavParse_RefusesBadInput)
{
	Pcm P;
	HTS_CHECK(!ParseWav16({}, P));
	HTS_CHECK(!ParseWav16(std::vector<uint8_t>(10, 0), P));
	std::vector<uint8_t> NotRiff = MakeWav(44100, 2, { 1, 2 }); NotRiff[0] = 'X';
	HTS_CHECK(!ParseWav16(NotRiff, P));
	std::vector<uint8_t> Cut = MakeWav(44100, 2, { 1, 2, 3, 4 }); Cut.resize(Cut.size() - 3);   // a file cut off in the middle of the data
	HTS_REQUIRE(ParseWav16(Cut, P));
	HTS_CHECK_EQ(P.Frames(), 1);                                                                // only whole frames are kept
	std::vector<uint8_t> Float = MakeWav(44100, 2, { 1, 2 }); Float[20] = 3;                    // format tag 3 = float, not PCM
	HTS_CHECK(!ParseWav16(Float, P));
	std::vector<uint8_t> Six = MakeWav(44100, 2, { 1, 2 }); Six[22] = 6;                        // six channels
	HTS_CHECK(!ParseWav16(Six, P));
	std::vector<uint8_t> ZeroRate = MakeWav(0, 2, { 1, 2 });
	HTS_CHECK(!ParseWav16(ZeroRate, P));
	std::vector<uint8_t> Huge = MakeWav(44100, 2, { 1, 2 }); Huge[40] = Huge[41] = Huge[42] = Huge[43] = 0xFF;   // data chunk claims 4 GB
	HTS_REQUIRE(ParseWav16(Huge, P));
	HTS_CHECK_EQ(P.Frames(), 1);                                                                // clamped to what is really there
}

HTS_TEST(Samples_PlayerSilentUntilFed)
{
	Player Pl;
	std::vector<float> Out(512, 0.f);
	Pl.Play(Slot::Click);                                       // nothing loaded: ignored
	Pl.Render(Out.data(), 256, 48000.f, 1.f, 1.f);
	HTS_CHECK_EQ(PeakOf(Out), 0.f);
	HTS_CHECK(!Pl.HasSlot(Slot::Click));
	HTS_CHECK(!Pl.HasMusic());
}

HTS_TEST(Samples_PlayerPlaysASoundOnceAtUiGain)
{
	Player Pl;
	Pl.SetSlot(Slot::Click, Constant(48000, 100, 0.5f));
	HTS_CHECK(Pl.HasSlot(Slot::Click));
	Pl.Play(Slot::Click);
	std::vector<float> Out(2 * 400, 0.f);
	Pl.Render(Out.data(), 400, 48000.f, 0.f, 0.5f);
	HTS_CHECK_NEAR(Out[0], 0.25f, 1e-4);                        // 0.5 sample x 0.5 ui gain
	HTS_CHECK_NEAR(Out[2 * 50 + 1], 0.25f, 1e-4);
	HTS_CHECK_EQ(Out[2 * 300], 0.f);                            // over after 100 frames
	HTS_CHECK_EQ(Pl.Started(), 1);
	HTS_CHECK_EQ(Pl.Active(), 0);
}

HTS_TEST(Samples_PlayerRendersAcrossBuffers)
{
	Player Pl;
	Pl.SetSlot(Slot::Hover, Constant(48000, 300, 1.f));
	Pl.Play(Slot::Hover);
	std::vector<float> A(2 * 128, 0.f), B(2 * 128, 0.f), C(2 * 128, 0.f);
	Pl.Render(A.data(), 128, 48000.f, 0.f, 1.f);
	Pl.Render(B.data(), 128, 48000.f, 0.f, 1.f);
	Pl.Render(C.data(), 128, 48000.f, 0.f, 1.f);
	HTS_CHECK_NEAR(A[255], 1.f, 1e-4); HTS_CHECK_NEAR(B[255], 1.f, 1e-4);
	HTS_CHECK_NEAR(C[2 * 43], 1.f, 1e-4);                       // frame 299 is the last one
	HTS_CHECK_EQ(C[2 * 45], 0.f);
}

HTS_TEST(Samples_PlayerDropsTheSameSoundWithin40ms)
{
	Player Pl;
	Pl.SetSlot(Slot::Hover, Constant(48000, 4800, 0.1f));
	Pl.Play(Slot::Hover); Pl.Play(Slot::Hover);                 // a mouse sweeping a list
	HTS_CHECK_EQ(Pl.Started(), 1); HTS_CHECK_EQ(Pl.Dropped(), 1);
	std::vector<float> Out(2 * 4800, 0.f);
	Pl.Render(Out.data(), 4800, 48000.f, 0.f, 1.f);             // 100 ms later
	Pl.Play(Slot::Hover);
	HTS_CHECK_EQ(Pl.Started(), 2);
}

HTS_TEST(Samples_PlayerDifferentSoundsOverlap)
{
	Player Pl;
	Pl.SetSlot(Slot::Hover, Constant(48000, 1000, 0.25f));
	Pl.SetSlot(Slot::Back, Constant(48000, 1000, 0.25f));
	Pl.Play(Slot::Hover); Pl.Play(Slot::Back);
	std::vector<float> Out(2 * 64, 0.f);
	Pl.Render(Out.data(), 64, 48000.f, 0.f, 1.f);
	HTS_CHECK_NEAR(Out[0], 0.5f, 1e-4);
	HTS_CHECK_EQ(Pl.Active(), 2);
}

HTS_TEST(Samples_PlayerResamplesByRate)
{
	Player Pl;
	Pl.SetSlot(Slot::Click, Constant(24000, 100, 1.f));         // 100 frames at half the rate last 200 output frames
	Pl.Play(Slot::Click);
	std::vector<float> Out(2 * 400, 0.f);
	Pl.Render(Out.data(), 400, 48000.f, 0.f, 1.f);
	HTS_CHECK_NEAR(Out[2 * 150], 1.f, 1e-3);
	HTS_CHECK_EQ(Out[2 * 250], 0.f);
}

HTS_TEST(Samples_MusicFadesInAndOutWithItsGain)
{
	Player Pl;
	Pl.SetMusic(0, Constant(48000, 48000 * 4, 1.f));
	std::vector<float> Out(2 * 480, 0.f);
	Pl.Render(Out.data(), 480, 48000.f, 0.f, 1.f);              // target 0: silent, and the track does not advance
	HTS_CHECK_EQ(PeakOf(Out), 0.f);
	const double T0 = Pl.MusicSeconds();
	HTS_CHECK(T0 < 0.01);
	float Last = 0.f;
	for (int Blk = 0; Blk < 300; ++Blk)                          // 3 s at target 0.8
	{
		std::fill(Out.begin(), Out.end(), 0.f);
		Pl.Render(Out.data(), 480, 48000.f, 0.8f, 1.f);
		HTS_CHECK(Out[0] >= Last - 1e-6f);                       // glides up, never jumps down
		Last = Out[0];
	}
	HTS_CHECK_NEAR(Last, 0.8f, 0.02);
	HTS_CHECK(Out[0] < 0.81f);
	for (int Blk = 0; Blk < 300; ++Blk) { std::fill(Out.begin(), Out.end(), 0.f); Pl.Render(Out.data(), 480, 48000.f, 0.f, 1.f); }
	HTS_CHECK(Out[0] < 0.01f);                                   // the drive started: music is gone
	const double T1 = Pl.MusicSeconds();
	for (int Blk = 0; Blk < 100; ++Blk) Pl.Render(Out.data(), 480, 48000.f, 0.f, 1.f);
	HTS_CHECK_NEAR(Pl.MusicSeconds(), T1, 1e-9);                 // paused while silent: it resumes where it was
}

HTS_TEST(Samples_MusicAlternatesTracksAndNeverRepeatsInARow)
{
	Player Pl;
	Pl.SetMusic(0, Constant(8000, 800, 0.5f));                   // 0.1 s tracks
	Pl.SetMusic(1, Constant(8000, 800, 0.5f));
	std::vector<float> Out(2 * 4800, 0.f);
	int Last = -1, Switches = 0;
	for (int Blk = 0; Blk < 60; ++Blk)
	{
		Pl.Render(Out.data(), 4800, 48000.f, 1.f, 1.f);
		if (Pl.MusicTrack() != Last) { if (Last >= 0) ++Switches; Last = Pl.MusicTrack(); }
	}
	HTS_CHECK(Switches >= 20);
	HTS_CHECK_MSG(Pl.TrackRepeats() == 0, "the same track twice in a row");
}

HTS_TEST(Samples_MusicWithOneTrackLoops)
{
	Player Pl;
	Pl.SetMusic(1, Constant(8000, 800, 0.5f));                   // only the second file loaded
	HTS_CHECK(Pl.HasMusic());
	std::vector<float> Out(2 * 4800, 0.f);
	for (int Blk = 0; Blk < 30; ++Blk) Pl.Render(Out.data(), 4800, 48000.f, 1.f, 1.f);
	HTS_CHECK_EQ(Pl.MusicTrack(), 1);
	HTS_CHECK(PeakOf(Out) > 0.3f);
}

HTS_TEST(Samples_BreakIt_ZeroFramesHugeBuffersBadRates)
{
	Player Pl;
	Pl.SetSlot(Slot::Click, Constant(0, 100, 1.f));                    // rate 0: refused
	HTS_CHECK(!Pl.HasSlot(Slot::Click));
	Pl.SetSlot(Slot::Click, Constant(48000, 0, 1.f));                  // no frames: refused
	HTS_CHECK(!Pl.HasSlot(Slot::Click));
	Pl.SetSlot(Slot::Count, Constant(48000, 10, 1.f));                 // out of range: ignored
	Pl.SetMusic(5, Constant(48000, 10, 1.f)); Pl.SetMusic(-1, Constant(48000, 10, 1.f));
	HTS_CHECK(!Pl.HasMusic());
	Pl.SetSlot(Slot::Click, Constant(48000, 10, 1.f));
	Pl.Play(Slot::Click);
	std::vector<float> Out(2, 0.f);
	Pl.Render(Out.data(), 0, 48000.f, 1.f, 1.f);                       // zero frames
	Pl.Render(nullptr, 100, 48000.f, 1.f, 1.f);                        // no buffer
	Pl.Render(Out.data(), 1, 0.f, 1.f, 1.f);                           // sample rate 0
	Pl.Render(Out.data(), 1, 48000.f, std::nanf(""), std::nanf(""));   // NaN gains
	HTS_CHECK(std::isfinite(Out[0]) && std::isfinite(Out[1]));
	for (int I = 0; I < 40; ++I) Pl.Play(Slot::Click);                 // more than the voices: it must not grow without bound
	HTS_CHECK(Pl.Active() <= 8);
}

HTS_TEST(Samples_RealFilesLoadAndAreNotSilentOrClipped)
{
	for (int I = 0; I < int(Slot::Count); ++I)
	{
		const std::string Raw = MustReadProjectFile(SlotFile(Slot(I)));
		Pcm P;
		HTS_REQUIRE(ParseWav16(std::vector<uint8_t>(Raw.begin(), Raw.end()), P));
		HTS_CHECK_MSG(P.Rate == 44100, "sfx rate");
		HTS_CHECK_MSG(P.Frames() > 20000 && P.Frames() < 120000, "sfx length");
		const float Pk = PeakOf(P.Stereo);
		HTS_CHECK_MSG(Pk > 0.2f && Pk <= 1.0f, "sfx peak " + std::to_string(Pk) + " slot " + std::to_string(I));
	}
	for (int I = 0; I < MusicCount; ++I)
	{
		const std::string Raw = MustReadProjectFile(MusicFile(I));
		Pcm P;
		HTS_REQUIRE(ParseWav16(std::vector<uint8_t>(Raw.begin(), Raw.end()), P));
		HTS_CHECK_MSG(P.Rate == 32000, "music rate");
		HTS_CHECK_MSG(P.Frames() > 32000 * 30, "music is at least half a minute");
		const float Pk = PeakOf(P.Stereo);
		HTS_CHECK_MSG(Pk > 0.1f && Pk <= 1.0f, "music peak");
	}
}
