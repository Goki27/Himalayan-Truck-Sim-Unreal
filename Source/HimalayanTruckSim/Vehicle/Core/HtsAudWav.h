// A 16-bit PCM WAV writer and reader: the writer for the audio debug tools (the sweep recorder of the editor, the offline renders of the tests), the reader for the tests and for the
// recorded engine firings the game cuts when a truck loads (HtsAudGrain.h, Data/Audio/grains). Plain C++, no audio engine.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace HtsAud
{
	/** fopen without the MSVC deprecation warning (the engine build treats it as a warning, the core tests define _CRT_SECURE_NO_WARNINGS). */
	inline std::FILE* OpenFile(const std::string& Path, const char* Mode)
	{
#if defined(_MSC_VER)
		std::FILE* F = nullptr;
		return fopen_s(&F, Path.c_str(), Mode) == 0 ? F : nullptr;
#else
		return std::fopen(Path.c_str(), Mode);
#endif
	}

	/** Writes interleaved float samples (-1..1, clamped) as 16-bit PCM. Returns false when the file cannot be written. */
	inline bool WriteWav16(const std::string& Path, const std::vector<float>& Interleaved, int SampleRate, int Channels)
	{
		if (Channels < 1 || SampleRate < 1) return false;
		std::FILE* F = OpenFile(Path, "wb");
		if (!F) return false;
		const uint32_t DataBytes = static_cast<uint32_t>(Interleaved.size() * 2);
		auto U32 = [F](uint32_t V) { const uint8_t B[4] = { uint8_t(V), uint8_t(V >> 8), uint8_t(V >> 16), uint8_t(V >> 24) }; std::fwrite(B, 1, 4, F); };
		auto U16 = [F](uint32_t V) { const uint8_t B[2] = { uint8_t(V), uint8_t(V >> 8) }; std::fwrite(B, 1, 2, F); };
		std::fwrite("RIFF", 1, 4, F); U32(36 + DataBytes); std::fwrite("WAVE", 1, 4, F);
		std::fwrite("fmt ", 1, 4, F); U32(16); U16(1); U16(static_cast<uint32_t>(Channels)); U32(static_cast<uint32_t>(SampleRate));
		U32(static_cast<uint32_t>(SampleRate * Channels * 2)); U16(static_cast<uint32_t>(Channels * 2)); U16(16);
		std::fwrite("data", 1, 4, F); U32(DataBytes);
		std::vector<int16_t> Pcm(Interleaved.size());
		for (size_t I = 0; I < Interleaved.size(); ++I)
		{
			const float X = std::isfinite(Interleaved[I]) ? Interleaved[I] : 0.f;
			Pcm[I] = static_cast<int16_t>(std::lround((X < -1.f ? -1.f : (X > 1.f ? 1.f : X)) * 32767.f));
		}
		const bool bOk = std::fwrite(Pcm.data(), 2, Pcm.size(), F) == Pcm.size();
		return std::fclose(F) == 0 && bOk;
	}

	/** Reads a 16-bit PCM WAV (mono or stereo, folded to mono). Returns false for anything else (another format, a truncated or broken file). */
	inline bool ReadWavMono(const std::string& Path, std::vector<float>& Out, int& SampleRate)
	{
		Out.clear(); SampleRate = 0;
		std::FILE* F = OpenFile(Path, "rb");
		if (!F) return false;
		std::vector<uint8_t> B;
		uint8_t Buf[65536];
		size_t N;
		while ((N = std::fread(Buf, 1, sizeof(Buf), F)) > 0) B.insert(B.end(), Buf, Buf + N);
		std::fclose(F);
		auto Rd32 = [&B](size_t I) { return uint32_t(B[I]) | (uint32_t(B[I + 1]) << 8) | (uint32_t(B[I + 2]) << 16) | (uint32_t(B[I + 3]) << 24); };
		auto Rd16 = [&B](size_t I) { return uint32_t(B[I]) | (uint32_t(B[I + 1]) << 8); };
		if (B.size() < 12 || std::string(B.begin(), B.begin() + 4) != "RIFF" || std::string(B.begin() + 8, B.begin() + 12) != "WAVE") return false;
		int Channels = 0, Bits = 0, Format = 0;
		size_t Pos = 12;
		while (Pos + 8 <= B.size())
		{
			const std::string Id(B.begin() + static_cast<long>(Pos), B.begin() + static_cast<long>(Pos) + 4);
			const uint32_t Size = Rd32(Pos + 4);
			const size_t Body = Pos + 8;
			if (Body + Size > B.size()) break;
			if (Id == "fmt " && Size >= 16) { Format = static_cast<int>(Rd16(Body)); Channels = static_cast<int>(Rd16(Body + 2)); SampleRate = static_cast<int>(Rd32(Body + 4)); Bits = static_cast<int>(Rd16(Body + 14)); }
			else if (Id == "data" && Format == 1 && Bits == 16 && Channels >= 1)
			{
				const size_t Frames = Size / (2u * static_cast<size_t>(Channels));
				Out.resize(Frames);
				for (size_t I = 0; I < Frames; ++I)
				{
					float S = 0.f;
					for (int C = 0; C < Channels; ++C) S += static_cast<float>(static_cast<int16_t>(Rd16(Body + (I * static_cast<size_t>(Channels) + static_cast<size_t>(C)) * 2))) / 32768.f;
					Out[I] = S / static_cast<float>(Channels);
				}
				return true;
			}
			Pos = Body + Size + (Size & 1u);
		}
		return false;
	}
}
