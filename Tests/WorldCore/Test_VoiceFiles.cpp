// The recorded voice lines (Data/AudioVoice/OP.xxx.wav, made from the producer's ElevenLabs takes, 6 Dec 2026): every file is a sound the game can play (16-bit mono PCM WAV, a
// believable length, not silent, not clipped to a square) and has its line in Data/Story/dialogue_opening.json; every line the voice cast speaks has its file.
#include "HtsTest.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <functional>
#include <set>
#include <string>
#include <vector>

#include "TestSupport.h"

namespace
{
	struct WavCheck { bool bOk = false; std::string Why; double Seconds = 0.0; int Peak = 0; double ClippedShare = 0.0; };

	WavCheck CheckWav(const std::string& B)
	{
		WavCheck R;
		if (B.size() < 44 || std::memcmp(B.data(), "RIFF", 4) != 0 || std::memcmp(B.data() + 8, "WAVE", 4) != 0) { R.Why = "not a RIFF/WAVE file"; return R; }
		size_t P = 12; int Rate = 0, Ch = 0, Bits = 0, Fmt = 0; size_t DataAt = 0, DataLen = 0;
		while (P + 8 <= B.size())
		{
			uint32_t Len = 0; std::memcpy(&Len, B.data() + P + 4, 4);
			if (std::memcmp(B.data() + P, "fmt ", 4) == 0 && P + 8 + 16 <= B.size())
			{
				uint16_t F = 0, C = 0, Bt = 0; uint32_t Sr = 0;
				std::memcpy(&F, B.data() + P + 8, 2); std::memcpy(&C, B.data() + P + 10, 2); std::memcpy(&Sr, B.data() + P + 12, 4); std::memcpy(&Bt, B.data() + P + 22, 2);
				Fmt = F; Ch = C; Rate = static_cast<int>(Sr); Bits = Bt;
			}
			else if (std::memcmp(B.data() + P, "data", 4) == 0) { DataAt = P + 8; DataLen = std::min<size_t>(Len, B.size() - DataAt); break; }
			P += 8 + Len + (Len & 1u);
		}
		if (Fmt != 1 || Ch != 1 || Bits != 16 || Rate < 8000) { R.Why = "not 16-bit mono PCM"; return R; }
		if (DataLen < 2) { R.Why = "no samples"; return R; }
		const size_t N = DataLen / 2; size_t Clip = 0;
		for (size_t I = 0; I < N; ++I) { int16_t S; std::memcpy(&S, B.data() + DataAt + 2 * I, 2); const int A = std::abs(static_cast<int>(S)); R.Peak = std::max(R.Peak, A); if (A >= 32700) ++Clip; }
		R.Seconds = static_cast<double>(N) / Rate; R.ClippedShare = static_cast<double>(Clip) / N;
		if (R.Seconds < 0.2 || R.Seconds > 20.0) R.Why = "length " + std::to_string(R.Seconds) + " s is not a spoken line";
		else if (R.Peak < 2000) R.Why = "silent (peak " + std::to_string(R.Peak) + ")";
		else if (R.ClippedShare > 0.01) R.Why = "clipped";
		else R.bOk = true;
		return R;
	}

	std::string Wav(size_t Samples, const std::function<int16_t(size_t)>& F, int Rate = 44100, int Channels = 1)
	{
		std::string B(44 + Samples * 2, '\0');
		const uint32_t DataLen = static_cast<uint32_t>(Samples * 2), RiffLen = 36 + DataLen, FmtLen = 16, ByteRate = Rate * Channels * 2; const uint16_t Pcm = 1, Ch = static_cast<uint16_t>(Channels), Align = static_cast<uint16_t>(Channels * 2), Bits = 16; const uint32_t R32 = static_cast<uint32_t>(Rate);
		std::memcpy(&B[0], "RIFF", 4); std::memcpy(&B[4], &RiffLen, 4); std::memcpy(&B[8], "WAVEfmt ", 8); std::memcpy(&B[16], &FmtLen, 4);
		std::memcpy(&B[20], &Pcm, 2); std::memcpy(&B[22], &Ch, 2); std::memcpy(&B[24], &R32, 4); std::memcpy(&B[28], &ByteRate, 4); std::memcpy(&B[32], &Align, 2); std::memcpy(&B[34], &Bits, 2);
		std::memcpy(&B[36], "data", 4); std::memcpy(&B[40], &DataLen, 4);
		for (size_t I = 0; I < Samples; ++I) { const int16_t S = F(I); std::memcpy(&B[44 + 2 * I], &S, 2); }
		return B;
	}
	int16_t Tone(size_t I) { return static_cast<int16_t>(8000.0 * std::sin(I * 0.05)); }
}

HTS_TEST(VoiceFiles_TheCheckAcceptsASoundAndRefusesSilenceSquaresTruncationsAndStereo)
{
	HTS_CHECK(CheckWav(Wav(44100, Tone)).bOk);
	HTS_CHECK(!CheckWav(Wav(44100, [](size_t) { return int16_t(0); })).bOk);                              // silent
	HTS_CHECK(!CheckWav(Wav(44100, [](size_t I) { return int16_t(I % 2 ? 32767 : -32767); })).bOk);        // clipped to a square
	HTS_CHECK(!CheckWav(Wav(1000, Tone)).bOk);                                                            // 0.02 s
	HTS_CHECK(!CheckWav(Wav(44100 * 30, Tone)).bOk);                                                      // 30 s
	HTS_CHECK(!CheckWav(Wav(44100, Tone, 44100, 2)).bOk);                                                 // stereo
	HTS_CHECK(!CheckWav(std::string()).bOk);
	HTS_CHECK(!CheckWav(Wav(44100, Tone).substr(0, 30)).bOk);                                             // cut inside the header
	HTS_CHECK(!CheckWav("RIFFxxxxWAVEnothing at all here, but long enough to pass the size test").bOk);
}

HTS_TEST(VoiceFiles_EveryClipOfTheProjectPlaysAndHasItsLineInTheOpeningScript)
{
	namespace fs = std::filesystem;
	const std::string Script = HtsWorldTest::MustReadProjectFile("Data/Story/dialogue_opening.json");
	size_t Count = 0;
	for (const fs::directory_entry& E : fs::directory_iterator(HtsWorldTest::ProjectFile("Data/AudioVoice")))
	{
		if (E.path().extension() != ".wav") continue;
		const std::string Id = E.path().stem().string();
		++Count;
		HTS_CHECK(Script.find("\"id\": \"" + Id + "\"") != std::string::npos);
		const std::string Bytes = HtsWorldTest::MustReadProjectFile("Data/AudioVoice/" + Id + ".wav");
		const WavCheck C = CheckWav(Bytes);
		if (!C.bOk) HtsTest::Report(__FILE__, __LINE__, Id + ": " + C.Why);
		HTS_CHECK(C.bOk);
	}
	HTS_CHECK_EQ(Count, size_t(42));   // Ustad 19, Aama 6, Joshi 6, Dinesh 4, Bhuwan 3, Hima 3, Pooja 1
}
