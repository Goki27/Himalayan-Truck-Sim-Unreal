// The front end's sound (Vehicle/Core/HtsAudMenu.h): a music bed of 60-90 s that repeats without a click (a tanpura drone on Sa and Pa with its buzz, a flute playing the score), the valley
// ambience (wind in gusts, birds, a far horn now and then), the UI sounds (short, distinct, in the music's key, rapid fire dropped), the volume sliders (BusGain), fades instead of cuts, and
// hostile input. --set audio_out=<folder> writes menu_music.wav, menu_ambience.wav, menu_ui_sounds.wav and menu_full.wav for the listening check.
#include "AudAnalysis.h"
#include "HtsTest.h"
#include "Vehicle/Core/HtsAudMenu.h"
#include "Vehicle/Core/HtsAudWav.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>
#include <vector>

using namespace HtsAud;

namespace
{
	constexpr float MaFs = 48000.f;

	/** Renders Seconds of S at the mix In, in blocks of 480 frames (the audio device's block size), stereo interleaved. */
	std::vector<float> MaRender(MenuSynth& S, double Seconds, const MenuMixIn& In)
	{
		const int Frames = static_cast<int>(Seconds * S.SampleRate());
		std::vector<float> Out(2 * static_cast<size_t>(Frames));
		for (int F = 0; F < Frames; F += 480) S.Render(Out.data() + 2 * static_cast<size_t>(F), std::min(480, Frames - F), In);
		return Out;
	}

	std::vector<float> MaLeft(const std::vector<float>& St)
	{
		std::vector<float> L(St.size() / 2);
		for (size_t I = 0; I < L.size(); ++I) L[I] = 0.5f * (St[2 * I] + St[2 * I + 1]);
		return L;
	}

	MenuMixIn MaMix(float Music, float Amb, float Ui) { MenuMixIn M; M.Music = Music; M.Ambience = Amb; M.Ui = Ui; return M; }

	double MaPeakAbs(const std::vector<float>& X, size_t A = 0, size_t B = SIZE_MAX)
	{
		double P = 0.0;
		for (size_t I = A; I < std::min(B, X.size()); ++I) P = std::max(P, static_cast<double>(std::fabs(X[I])));
		return P;
	}

	/** One UI sound alone: Seconds of mono after Play(Sound). */
	std::vector<float> MaUi(UiSound Sound, double Seconds = 1.5)
	{
		MenuSynth S(MaFs, 3);
		S.Play(Sound);
		return MaLeft(MaRender(S, Seconds, MaMix(0.f, 0.f, 1.f)));
	}

	/** The time from the start until the sound stays 40 dB under its peak (5 ms windows). */
	double MaLength(const std::vector<float>& X)
	{
		const double Peak = MaPeakAbs(X);
		const size_t W = static_cast<size_t>(0.005 * MaFs);
		double Last = 0.0;
		for (size_t I = 0; I + W <= X.size(); I += W)
			if (MaPeakAbs(X, I, I + W) > Peak * 0.01) Last = static_cast<double>(I + W) / MaFs;
		return Last;
	}
}

HTS_TEST(AudMenu_Bus_Gain_Follows_The_Sliders)
{
	HTS_CHECK_NEAR(BusGain(1.0, 1.0, false), 1.0, 1e-6);
	HTS_CHECK_NEAR(BusGain(0.5, 0.6, false), 0.3, 1e-6);
	HTS_CHECK_NEAR(BusGain(0.5, 0.6, true), 0.6, 1e-6);    // the engine applies master already: never twice
	HTS_CHECK(BusGain(1.0, 0.0, false) == 0.f && BusGain(0.0, 1.0, false) == 0.f);
	HTS_CHECK(BusGain(0.0, 1.0, true) == 1.f);
	// hostile slider values: clamped, a value that is not a number is silence
	HTS_CHECK(BusGain(2.0, 1.5, false) == 1.f);
	HTS_CHECK(BusGain(-1.0, 1.0, false) == 0.f);
	HTS_CHECK(BusGain(std::nan(""), 1.0, false) == 0.f && BusGain(1.0, std::nan(""), false) == 0.f && BusGain(1.0, INFINITY, false) == 1.f);
	float Prev = -1.f;
	for (int I = 0; I <= 20; ++I) { const float G = BusGain(0.8, I / 20.0, false); HTS_CHECK(G >= Prev); Prev = G; }
}

HTS_TEST(AudMenu_Score_Is_A_Calm_Loop_Of_60_To_90_Seconds)
{
	HTS_CHECK(MenuLoopSeconds >= 60.0 && MenuLoopSeconds <= 90.0);
	const double Cycles = MenuLoopSeconds / (4.0 * MenuPluckSeconds);
	HTS_CHECK_NEAR(Cycles, std::round(Cycles), 1e-9);       // the tanpura's cycle fits the loop a whole number of times
	const std::vector<MenuNote>& Sc = MenuScore();
	HTS_REQUIRE(Sc.size() >= 20);
	double Sounding = 0.0, Prev = -1.0;
	for (const MenuNote& N : Sc)
	{
		HTS_CHECK(N.Start >= Prev && N.Dur > 0.2 && N.Start + N.Dur <= MenuLoopSeconds - 2.5);   // sorted, and the last note's tail rings out before the repeat
		const bool bPahadi = N.Degree == 0 || N.Degree == 1 || N.Degree == 2 || N.Degree == 4 || N.Degree == 5;
		HTS_CHECK_MSG(bPahadi, "degree " + std::to_string(N.Degree) + " is outside Sa Re Ga Pa Dha");
		HTS_CHECK(N.Octave >= -1 && N.Octave <= 1);
		Sounding += N.Dur;
		Prev = N.Start;
	}
	HTS_CHECK(Sounding < 0.75 * MenuLoopSeconds);           // phrases with rests, not a wall of notes
	HTS_CHECK(Sc.front().Start >= 2.0);                      // the drone alone first
	HTS_CHECK_NEAR(MenuNoteHz(0, 0), 2.0 * MenuSaHz, 1e-9);
	HTS_CHECK_NEAR(MenuNoteHz(4, -1), 1.5 * MenuSaHz, 1e-9);
	HTS_CHECK_NEAR(MenuNoteHz(5, 0) / MenuNoteHz(0, 0), 5.0 / 3.0, 1e-9);
}

HTS_TEST(AudMenu_Tanpura_Drones_On_Sa_And_Pa_With_Its_Buzz)
{
	// the first 2 s have no flute: the drone alone. Its strings (low Sa, Pa, Sa) are all harmonics of Sa / 4, and the jawari bridge puts real energy into the upper harmonics
	MenuSynth S(MaFs, 1);
	const std::vector<float> L = MaLeft(MaRender(S, 1.95, MaMix(1.f, 0.f, 0.f)));
	const size_t N = 65536;
	HTS_REQUIRE(L.size() >= N + 9000);
	const std::vector<double> M = AudTest::Spectrum(L, L.size() - N, N);
	const double Share = AudTest::HarmonicShare(M, MaFs, N, MenuSaHz / 4.0, 3000.0, 0.03);
	std::printf("    drone: %.3f of the energy on harmonics of Sa / 4\n", Share);
	HTS_CHECK(Share > 0.65);   // the window holds a whole pluck, whose onset spreads some energy between the harmonics; a noise or detuned drone scores far below
	const double Low = AudTest::BandEnergy(M, MaFs, N, 60.0, 300.0), Buzz = AudTest::BandEnergy(M, MaFs, N, 800.0, 2500.0);
	HTS_CHECK(Buzz > 0.01 * Low);                            // a sine drone would have nothing up there
	HTS_CHECK(AudTest::BandEnergy(M, MaFs, N, 101.0, 107.0) > 0.002 * Low);   // Pa is sounding
	HTS_CHECK(AudTest::Rms(L, 0, L.size()) > 1e-3);
}

HTS_TEST(AudMenu_Flute_Plays_The_Score)
{
	MenuSynth S(MaFs, 1);
	const std::vector<float> L = MaLeft(MaRender(S, MenuLoopSeconds, MaMix(1.f, 0.f, 0.f)));
	int Checked = 0;
	for (const MenuNote& Nt : MenuScore())
	{
		if (Nt.Dur < 1.4) continue;
		const size_t N = 16384;
		const size_t Mid = static_cast<size_t>((Nt.Start + 0.55 * Nt.Dur) * MaFs);
		const std::vector<double> M = AudTest::Spectrum(L, Mid - N / 2, N);
		const double Hz = MenuNoteHz(Nt.Degree, Nt.Octave);
		const double Peak = AudTest::PeakHz(M, MaFs, N, 180.0, 1300.0);
		HTS_CHECK_MSG(std::fabs(Peak / Hz - 1.0) < 0.02, "note at " + std::to_string(Nt.Start) + " s: peak " + std::to_string(Peak) + " Hz, score " + std::to_string(Hz) + " Hz");
		++Checked;
	}
	HTS_CHECK(Checked >= 6);
}

HTS_TEST(AudMenu_The_Loop_Repeats_Without_A_Click)
{
	// two and a bit loops of the music: around each repeat the largest sample step is no larger than elsewhere and the sound does not drop out; a note sounds the same in the second loop
	MenuSynth S(MaFs, 1);
	const double Total = 2.0 * MenuLoopSeconds + 6.0;
	const std::vector<float> L = MaLeft(MaRender(S, Total, MaMix(1.f, 0.f, 0.f)));
	auto MaxStep = [&](size_t A, size_t B) { double D = 0.0; for (size_t I = std::max<size_t>(A, 1); I < std::min(B, L.size()); ++I) D = std::max(D, static_cast<double>(std::fabs(L[I] - L[I - 1]))); return D; };
	const double Body = MaxStep(static_cast<size_t>(3.0 * MaFs), static_cast<size_t>((MenuLoopSeconds - 1.0) * MaFs));
	for (int K = 1; K <= 2; ++K)
	{
		const size_t W = static_cast<size_t>(K * MenuLoopSeconds * MaFs);
		HTS_CHECK(MaxStep(W - 2400, W + 2400) <= Body * 1.05 + 1e-6);
		const double Before = AudTest::Rms(L, W - 9600, 4800), After = AudTest::Rms(L, W + 4800, 4800);
		HTS_CHECK(Before > 1e-4 && After > 1e-4 && After / Before > 0.3 && After / Before < 3.0);
	}
	const MenuNote& Nt = MenuScore()[2];
	const size_t N = 8192;
	const std::vector<double> A = AudTest::Spectrum(L, static_cast<size_t>((Nt.Start + 0.5 * Nt.Dur) * MaFs) - N / 2, N);
	const std::vector<double> B = AudTest::Spectrum(L, static_cast<size_t>((MenuLoopSeconds + Nt.Start + 0.5 * Nt.Dur) * MaFs) - N / 2, N);
	HTS_CHECK_NEAR(AudTest::PeakHz(A, MaFs, N, 180.0, 1300.0), AudTest::PeakHz(B, MaFs, N, 180.0, 1300.0), 2.0 * AudTest::BinHz(MaFs, N));
	HTS_CHECK_NEAR(S.ScoreTime(), std::fmod(Total, MenuLoopSeconds), 0.02);
}

HTS_TEST(AudMenu_Music_And_Ambience_Sit_Quietly_Under_The_Ui)
{
	MenuSynth M(MaFs, 1), A(MaFs, 1);
	const std::vector<float> Mu = MaLeft(MaRender(M, 40.0, MaMix(1.f, 0.f, 0.f)));
	const std::vector<float> Am = MaLeft(MaRender(A, 40.0, MaMix(0.f, 1.f, 0.f)));
	const double MuDb = AudTest::Db(AudTest::Rms(Mu, 0, Mu.size())), AmDb = AudTest::Db(AudTest::Rms(Am, 0, Am.size()));
	std::printf("    music %.1f dBFS rms, ambience %.1f dBFS rms\n", MuDb, AmDb);
	HTS_CHECK(MuDb > -34.0 && MuDb < -20.0);
	HTS_CHECK(AmDb > -42.0 && AmDb < -24.0);
	for (UiSound U : { UiSound::Confirm, UiSound::Back, UiSound::JobTaken, UiSound::Refused, UiSound::Move })
	{
		const double P = AudTest::Db(MaPeakAbs(MaUi(U)));
		HTS_CHECK_MSG(P > MuDb + 8.0 && P < -3.0, "ui sound " + std::to_string(static_cast<int>(U)) + " peaks at " + std::to_string(P) + " dBFS");
	}
}

HTS_TEST(AudMenu_Ambience_Has_Gusts_Birds_And_A_Far_Horn)
{
	MenuSynth S(MaFs, 5);
	const std::vector<float> L = MaLeft(MaRender(S, 240.0, MaMix(0.f, 1.f, 0.f)));
	std::printf("    240 s: %d bird calls, %d horns\n", S.BirdCalls(), S.Horns());
	HTS_CHECK(S.BirdCalls() >= 15 && S.BirdCalls() <= 80);
	HTS_CHECK(S.Horns() >= 2 && S.Horns() <= 6);
	// gusts: the level of 1 s windows moves
	std::vector<double> W;
	for (size_t I = 0; I + 48000 <= L.size(); I += 48000) W.push_back(AudTest::Rms(L, I, 48000));
	double Mean = 0.0, Var = 0.0;
	for (double V : W) Mean += V;
	Mean /= static_cast<double>(W.size());
	for (double V : W) Var += (V - Mean) * (V - Mean);
	HTS_CHECK(std::sqrt(Var / static_cast<double>(W.size())) > 0.12 * Mean);
	// wind and valley air are low; the birds are a thin layer above
	const size_t N = 1 << 20;
	const std::vector<double> M = AudTest::Spectrum(L, 0, N);
	HTS_CHECK(AudTest::BandEnergy(M, MaFs, N, 30.0, 1000.0) > 4.0 * AudTest::BandEnergy(M, MaFs, N, 4000.0, 16000.0));
	HTS_CHECK(AudTest::BandEnergy(M, MaFs, N, 2000.0, 5000.0) > 0.0);
}

HTS_TEST(AudMenu_Ui_Sounds_Are_Short_Distinct_And_In_Key)
{
	for (int K = 0; K < static_cast<int>(UiSound::Count); ++K)
	{
		const std::vector<float> X = MaUi(static_cast<UiSound>(K));
		const double Len = MaLength(X);
		HTS_CHECK_MSG(MaPeakAbs(X) > 0.01 && Len > 0.004 && Len < 1.6, "sound " + std::to_string(K) + " lasts " + std::to_string(Len) + " s");
	}
	HTS_CHECK(MaLength(MaUi(UiSound::Move)) < 0.08 && MaLength(MaUi(UiSound::ValueTick)) < 0.06);
	HTS_CHECK(MaLength(MaUi(UiSound::JobTaken)) > MaLength(MaUi(UiSound::Confirm)));
	// confirm rises, back falls, both on notes of the tanpura's Sa (harmonics of Sa / 2)
	auto PeakAt = [](const std::vector<float>& X, double T0) { const size_t N = 4096; return AudTest::PeakHz(AudTest::Spectrum(X, static_cast<size_t>(T0 * MaFs), N), MaFs, N, 200.0, 3000.0); };
	const std::vector<float> C = MaUi(UiSound::Confirm), B = MaUi(UiSound::Back);
	HTS_CHECK(PeakAt(C, 0.15) > PeakAt(C, 0.0) * 1.15);
	HTS_CHECK(PeakAt(B, 0.15) < PeakAt(B, 0.0) / 1.15);
	for (double Hz : { PeakAt(C, 0.0), PeakAt(C, 0.15), PeakAt(B, 0.0), PeakAt(B, 0.15) })
	{
		const double H = Hz / (MenuSaHz / 2.0);
		HTS_CHECK_MSG(std::fabs(H - std::round(H)) < 0.06, std::to_string(Hz) + " Hz is not on a harmonic of Sa / 2");
	}
	// refused is low and dull, the transition sweeps through the band
	const std::vector<float> R = MaUi(UiSound::Refused);
	const std::vector<double> Rm = AudTest::Spectrum(R, 0, 8192);
	HTS_CHECK(AudTest::BandEnergy(Rm, MaFs, 8192, 80.0, 450.0) > 3.0 * AudTest::BandEnergy(Rm, MaFs, 8192, 1000.0, 8000.0));
	const std::vector<float> T = MaUi(UiSound::Transition);
	const double EarlyLow = AudTest::BandEnergy(AudTest::Spectrum(T, 0, 4096), MaFs, 4096, 200.0, 800.0) / std::max(1e-12, AudTest::BandEnergy(AudTest::Spectrum(T, 0, 4096), MaFs, 4096, 1500.0, 4000.0));
	const double MidLow = AudTest::BandEnergy(AudTest::Spectrum(T, static_cast<size_t>(0.2 * MaFs), 4096), MaFs, 4096, 200.0, 800.0)
		/ std::max(1e-12, AudTest::BandEnergy(AudTest::Spectrum(T, static_cast<size_t>(0.2 * MaFs), 4096), MaFs, 4096, 1500.0, 4000.0));
	HTS_CHECK(MidLow < 0.5 * EarlyLow);
}

HTS_TEST(AudMenu_Rapid_Fire_Is_Dropped_And_Never_Clips)
{
	// a mouse sweeping over a long list, a key held down, every sound at once with the music and ambience at full
	MenuSynth S(MaFs, 2);
	std::vector<float> Buf(2 * 96);
	double Peak = 0.0;
	bool bFinite = true;
	for (int I = 0; I < 1000; ++I)
	{
		S.Play(UiSound::Move);
		if (I % 7 == 0) S.Play(static_cast<UiSound>(I % static_cast<int>(UiSound::Count)));
		S.Render(Buf.data(), 96, MaMix(1.f, 1.f, 1.f));
		for (float V : Buf) { bFinite = bFinite && std::isfinite(V); Peak = std::max(Peak, static_cast<double>(std::fabs(V))); }
	}
	HTS_CHECK(bFinite);
	HTS_CHECK(Peak <= 1.0);
	HTS_CHECK(S.UiDropped() > 500);
	HTS_CHECK(S.UiStarted() < 300);
}

HTS_TEST(AudMenu_Screens_Fade_The_Music_Instead_Of_Cutting_It)
{
	MenuSynth S(MaFs, 1);
	MaRender(S, 10.0, MaMix(1.f, 1.f, 0.f));
	const std::vector<float> On = MaLeft(MaRender(S, 0.5, MaMix(1.f, 1.f, 0.f)));
	const std::vector<float> Off = MaLeft(MaRender(S, 4.0, MaMix(0.f, 0.f, 0.f)));
	const double Ref = AudTest::Rms(On, 0, On.size());
	HTS_CHECK(AudTest::Rms(Off, 0, 2400) > 0.5 * Ref);                       // 50 ms after the change: still mostly there
	HTS_CHECK(AudTest::Rms(Off, Off.size() - 24000, 24000) < 0.003 * Ref);   // 3.5 s later: gone
	const double T = S.ScoreTime();
	const std::vector<float> Silent = MaLeft(MaRender(S, 2.0, MaMix(0.f, 0.f, 0.f)));
	HTS_CHECK(MaPeakAbs(Silent) == 0.0);                                     // nothing heard: exact silence, and the score waits
	HTS_CHECK_NEAR(S.ScoreTime(), T, 1e-9);
	const std::vector<float> Back = MaLeft(MaRender(S, 1.5, MaMix(1.f, 0.f, 0.f)));
	HTS_CHECK(AudTest::Rms(Back, 0, 2400) < AudTest::Rms(Back, Back.size() - 24000, 24000));   // it fades back in
}

HTS_TEST(AudMenu_Break_Hostile_Rates_Mixes_And_Buffers)
{
	const float Rates[] = { 8000.f, 22050.f, 44100.f, 48000.f, 96000.f, 192000.f, 0.f, -1.f, std::nanf(""), INFINITY };
	std::vector<float> Buf(2 * 1024);
	for (float R : Rates)
	{
		MenuSynth S(R, 9);
		HTS_CHECK(std::isfinite(S.SampleRate()) && S.SampleRate() >= 8000.f && S.SampleRate() <= 192000.f);
		const MenuMixIn Mixes[] = { MaMix(1.f, 1.f, 1.f), MaMix(std::nanf(""), INFINITY, -5.f), MaMix(1e9f, -1e9f, std::nanf("")) };
		bool bOk = true;
		for (int B = 0; B < 200; ++B)
		{
			S.Play(static_cast<UiSound>(B % 9));          // includes values past Count: ignored
			S.Render(Buf.data(), 1024, Mixes[B % 3]);
			for (float V : Buf) bOk = bOk && std::isfinite(V) && std::fabs(V) <= 1.f;
		}
		HTS_CHECK_MSG(bOk, "rate " + std::to_string(R));
		S.Render(Buf.data(), 0, Mixes[0]);
		S.Render(Buf.data(), -5, Mixes[0]);
		S.Render(nullptr, 64, Mixes[0]);
	}
	MenuSynth S(MaFs, 1);
	S.Play(static_cast<UiSound>(255));
	HTS_CHECK(S.UiStarted() == 0);
}

HTS_TEST(AudMenu_Same_Seed_Same_Sound_Other_Seed_Other_Birds)
{
	MenuSynth A(MaFs, 4), B(MaFs, 4), C(MaFs, 8);
	const std::vector<float> Xa = MaRender(A, 20.0, MaMix(1.f, 1.f, 1.f)), Xb = MaRender(B, 20.0, MaMix(1.f, 1.f, 1.f)), Xc = MaRender(C, 20.0, MaMix(1.f, 1.f, 1.f));
	HTS_CHECK(Xa == Xb);
	HTS_CHECK(Xa != Xc);
}

HTS_TEST(AudMenu_Cost_Per_Second_Of_Audio)
{
	auto Cost = [](const MenuMixIn& M)
	{
		MenuSynth S(MaFs, 1);
		MaRender(S, 1.0, M);
		double B = 1e9;
		for (int Rep = 0; Rep < 3; ++Rep)
		{
			const auto T0 = std::chrono::steady_clock::now();
			MaRender(S, 4.0, M);
			B = std::min(B, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count() / 4.0);
		}
		return B;
	};
	const double Best = Cost(MaMix(1.f, 1.f, 1.f));
	std::printf("    menu synth: %.2f ms of CPU per second of audio (gate 25): music %.2f, ambience %.2f, silent %.2f\n", Best, Cost(MaMix(1.f, 0.f, 0.f)), Cost(MaMix(0.f, 1.f, 0.f)),
		Cost(MaMix(0.f, 0.f, 0.f)));
#if !defined(__SANITIZE_ADDRESS__)
	HTS_CHECK(Best < 25.0);   // 5-7 ms alone; the shared runner loads the machine, so the gate only catches a real regression (denormals once cost 3x)
#endif
}

HTS_TEST(AudMenu_Listening_Files)
{
	const auto Out = HtsTest::G.Settings.find("audio_out");
	if (Out == HtsTest::G.Settings.end()) return;
	const std::string Dir = Out->second;
	{
		MenuSynth S(MaFs, 1);
		WriteWav16(Dir + "/menu_music.wav", MaRender(S, 2.0 * MenuLoopSeconds + 8.0, MaMix(1.f, 0.f, 0.f)), static_cast<int>(MaFs), 2);
	}
	{
		MenuSynth S(MaFs, 1);
		WriteWav16(Dir + "/menu_ambience.wav", MaRender(S, 120.0, MaMix(0.f, 1.f, 0.f)), static_cast<int>(MaFs), 2);
	}
	{
		MenuSynth S(MaFs, 1);
		std::vector<float> All;
		for (int K = 0; K < static_cast<int>(UiSound::Count); ++K)
		{
			S.Play(static_cast<UiSound>(K));
			const std::vector<float> X = MaRender(S, 1.6, MaMix(0.f, 0.f, 1.f));
			All.insert(All.end(), X.begin(), X.end());
		}
		WriteWav16(Dir + "/menu_ui_sounds.wav", All, static_cast<int>(MaFs), 2);
	}
	{
		// a player in the menu: music and ambience, moving through the main menu, into settings and back, refused once, a job taken, then on into the drive (fade out)
		MenuSynth S(MaFs, 1);
		std::vector<float> All;
		auto Run = [&](double Sec, const MenuMixIn& M) { const std::vector<float> X = MaRender(S, Sec, M); All.insert(All.end(), X.begin(), X.end()); };
		const MenuMixIn Menu = MaMix(1.f, 1.f, 1.f);
		Run(8.0, Menu);
		for (int I = 0; I < 3; ++I) { S.Play(UiSound::Move); Run(0.6, Menu); }
		S.Play(UiSound::Confirm); S.Play(UiSound::Transition); Run(3.0, Menu);
		for (int I = 0; I < 6; ++I) { S.Play(UiSound::ValueTick); Run(0.15, Menu); }
		S.Play(UiSound::Back); S.Play(UiSound::Transition); Run(3.0, Menu);
		S.Play(UiSound::Refused); Run(2.0, Menu);
		S.Play(UiSound::Move); Run(0.8, Menu);
		S.Play(UiSound::JobTaken); Run(20.0, Menu);
		Run(6.0, MaMix(0.f, 0.f, 1.f));
		WriteWav16(Dir + "/menu_full.wav", All, static_cast<int>(MaFs), 2);
	}
	std::printf("    wrote menu_music.wav, menu_ambience.wav, menu_ui_sounds.wav, menu_full.wav to %s\n", Dir.c_str());
}
