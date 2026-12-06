// Tests of the generated sound layers (Vehicle/Core/HtsAudSfx.h): the gain rule, the bank, the looping voice, break cases and, with the real files, a render.
#include "HtsTest.h"

#include <cmath>
#include <fstream>
#include <limits>

#include "Vehicle/Core/HtsAudSfx.h"

using namespace HtsAud;

namespace
{
	std::vector<uint8_t> SfxWav(int Frames, int Channels, double Amp, int Rate = 48000)
	{
		std::vector<uint8_t> B;
		auto P32 = [&](uint32_t V) { for (int I = 0; I < 4; ++I) B.push_back(uint8_t(V >> (8 * I))); };
		auto P16 = [&](uint32_t V) { B.push_back(uint8_t(V)); B.push_back(uint8_t(V >> 8)); };
		const uint32_t Data = uint32_t(Frames) * Channels * 2;
		B.insert(B.end(), { 'R', 'I', 'F', 'F' }); P32(36 + Data); B.insert(B.end(), { 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' });
		P32(16); P16(1); P16(Channels); P32(Rate); P32(Rate * Channels * 2); P16(Channels * 2); P16(16);
		B.insert(B.end(), { 'd', 'a', 't', 'a' }); P32(Data);
		for (int F = 0; F < Frames; ++F) for (int C = 0; C < Channels; ++C) P16(uint16_t(int16_t(Amp * 32767.0 * std::sin(0.05 * F))));
		return B;
	}
	std::shared_ptr<SfxBank> ToneBank(int Frames = 4800)
	{
		std::shared_ptr<SfxBank> Out;
		std::string Why;
		SfxFileReader R = [&](const std::string&, std::vector<uint8_t>& B) { B = SfxWav(Frames, 2, 0.5); return true; };
		LoadSfxBank(R, Out, Why);
		return Out;
	}
	float G(const SfxGains& A, SfxLayer L) { return A[static_cast<int>(L)]; }
}

HTS_TEST(Sfx_StandingTruckHasNoWindOrTyres)
{
	SfxIn In;
	const SfxGains A = ComputeSfxGains(In);
	HTS_CHECK(G(A, SfxLayer::Wind) == 0.f);
	HTS_CHECK(G(A, SfxLayer::TyreAsphalt) == 0.f);
	HTS_CHECK(G(A, SfxLayer::TyreSkid) == 0.f);
}

HTS_TEST(Sfx_WindAndTyresGrowWithSpeedAndStaySane)
{
	SfxIn In;
	float PrevW = -1.f, PrevT = -1.f;
	for (double V = 0.0; V <= 40.0; V += 4.0)
	{
		In.SpeedMs = V;
		const SfxGains A = ComputeSfxGains(In);
		HTS_CHECK(G(A, SfxLayer::Wind) >= PrevW); HTS_CHECK(G(A, SfxLayer::TyreAsphalt) >= PrevT);
		PrevW = G(A, SfxLayer::Wind); PrevT = G(A, SfxLayer::TyreAsphalt);
		for (float X : A) { HTS_CHECK(X >= 0.f && X <= 1.f); }
	}
}

HTS_TEST(Sfx_SurfaceDecidesWhichTyreBedPlays)
{
	SfxIn In; In.SpeedMs = 15.0;
	const SfxGains Dry = ComputeSfxGains(In);
	In.Wet01 = 1.0; const SfxGains Wet = ComputeSfxGains(In);
	In.Wet01 = 0.0; In.Gravel01 = 1.0; const SfxGains Grav = ComputeSfxGains(In);
	HTS_CHECK(G(Dry, SfxLayer::TyreAsphalt) > G(Dry, SfxLayer::TyreWet));
	HTS_CHECK(G(Wet, SfxLayer::TyreWet) > G(Wet, SfxLayer::TyreAsphalt));
	HTS_CHECK(G(Grav, SfxLayer::TyreGravel) > G(Grav, SfxLayer::TyreAsphalt));
}

HTS_TEST(Sfx_SkidSquealAndExhaustBrakeFollowTheirInputs)
{
	SfxIn In; In.SpeedMs = 20.0;
	In.Slip01 = 1.0; HTS_CHECK(G(ComputeSfxGains(In), SfxLayer::TyreSkid) > 0.3f);
	In.Slip01 = 0.0; In.Brake01 = 1.0; HTS_CHECK(G(ComputeSfxGains(In), SfxLayer::BrakeSqueal) > 0.1f);
	In.SpeedMs = 0.5; HTS_CHECK(G(ComputeSfxGains(In), SfxLayer::BrakeSqueal) == 0.f);   // nothing squeals at a standstill
	In = SfxIn(); In.SpeedMs = 15.0; In.ExhaustBrake01 = 1.0; HTS_CHECK(G(ComputeSfxGains(In), SfxLayer::ExhaustBrake) > 0.3f);
}

HTS_TEST(Sfx_CabViewMuffleExteriorAndBringsTheCabBed)
{
	SfxIn In; In.SpeedMs = 25.0;
	const SfxGains Out = ComputeSfxGains(In);
	In.Interior01 = 1.0; const SfxGains Cab = ComputeSfxGains(In);
	HTS_CHECK(G(Cab, SfxLayer::Wind) < G(Out, SfxLayer::Wind));
	HTS_CHECK(G(Cab, SfxLayer::CabInterior) > G(Out, SfxLayer::CabInterior));
}

HTS_TEST(Sfx_WildlifeIsAHighQuietNightThing_VillageNeedsHouses)
{
	SfxIn In;
	HTS_CHECK(G(ComputeSfxGains(In), SfxLayer::Village) == 0.f);
	In.Village01 = 1.0; HTS_CHECK(G(ComputeSfxGains(In), SfxLayer::Village) > 0.1f);
	HTS_CHECK(G(ComputeSfxGains(In), SfxLayer::Wildlife) == 0.f);   // a village drowns the wildlife
	In = SfxIn(); In.AltitudeM = 1500.0; In.Night01 = 1.0;
	const float Night = G(ComputeSfxGains(In), SfxLayer::Wildlife);
	In.SpeedMs = 30.0; HTS_CHECK(G(ComputeSfxGains(In), SfxLayer::Wildlife) < Night);   // engine and road noise cover it
	HTS_CHECK(Night > 0.f);
}

HTS_TEST(Sfx_BreakGainsWithGarbageInputNeverGiveNaNOrLoud)
{
	const double Bad[] = { std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(), -5.0, 1e9 };
	for (double B : Bad)
	{
		SfxIn In; In.SpeedMs = B; In.Gravel01 = B; In.Wet01 = B; In.Slip01 = B; In.Brake01 = B; In.ExhaustBrake01 = B; In.Interior01 = B; In.AltitudeM = B; In.Night01 = B; In.Village01 = B;
		for (float X : ComputeSfxGains(In)) { HTS_CHECK(std::isfinite(X)); HTS_CHECK(X >= 0.f && X <= 1.f); }
	}
	SfxIn P; P.SpeedMs = 30.0; P.bPaused = true;
	for (float X : ComputeSfxGains(P)) HTS_CHECK(X == 0.f);
}

HTS_TEST(Sfx_BankReadsWavsAndSurvivesMissingAndBrokenFiles)
{
	std::shared_ptr<SfxBank> Out; std::string Why;
	SfxFileReader None = [](const std::string&, std::vector<uint8_t>&) { return false; };
	HTS_CHECK(!LoadSfxBank(None, Out, Why)); HTS_CHECK(!Why.empty());
	SfxFileReader Junk = [](const std::string&, std::vector<uint8_t>& B) { B.assign(100, 7); return true; };
	HTS_CHECK(!LoadSfxBank(Junk, Out, Why));
	SfxFileReader Half = [](const std::string& F, std::vector<uint8_t>& B) { if (F.rfind("wind", 0) != 0) return false; B = SfxWav(2000, 1, 0.3); return true; };
	HTS_CHECK(LoadSfxBank(Half, Out, Why)); HTS_REQUIRE(Out); HTS_CHECK(Out->Clip[0].Usable()); HTS_CHECK(!Out->Clip[1].Usable());
}

HTS_TEST(Sfx_VoiceIsSilentAtZeroGainLoopsForeverAndStaysBounded)
{
	auto Bank = ToneBank(3000);
	SfxVoice V(Bank, 48000.f);
	std::vector<float> Buf(2 * 512);
	SfxGains Zero{};
	V.Render(Buf.data(), 512, Zero, 1.f);
	for (float X : Buf) HTS_CHECK(X == 0.f);
	SfxGains On{}; On[0] = 1.f;
	float Peak = 0.f;
	for (int I = 0; I < 200; ++I)   // 100k frames over a 3000-frame clip: many seams
	{
		V.Render(Buf.data(), 512, On, 1.f);
		for (float X : Buf) { HTS_CHECK(std::isfinite(X)); Peak = std::max(Peak, std::fabs(X)); }
	}
	HTS_CHECK(Peak > 0.05f); HTS_CHECK(Peak <= 1.0f);
}

HTS_TEST(Sfx_BreakVoiceWithNoBankOrTinyClipOrZeroFrames)
{
	std::vector<float> Buf(64, 9.f);
	SfxVoice Null(nullptr, 48000.f);
	SfxGains On{}; On.fill(1.f);
	Null.Render(Buf.data(), 32, On, 1.f);
	for (float X : Buf) HTS_CHECK(X == 0.f);
	SfxVoice V(ToneBank(70), 48000.f);   // shorter than the cross-fade
	V.Render(Buf.data(), 32, On, 1.f);
	for (float X : Buf) HTS_CHECK(std::isfinite(X));
	V.Render(Buf.data(), 0, On, 1.f);
}

HTS_TEST(Sfx_RealFilesLoadAndRenderADrive)
{
	std::shared_ptr<SfxBank> Bank; std::string Why;
	SfxFileReader R = [](const std::string& F, std::vector<uint8_t>& B)
	{
		std::ifstream S("D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/AudioSfx/" + F, std::ios::binary);
		if (!S) return false;
		B.assign(std::istreambuf_iterator<char>(S), std::istreambuf_iterator<char>());
		return true;
	};
	if (!LoadSfxBank(R, Bank, Why)) { HTS_CHECK_MSG(false, Why.c_str()); return; }
	for (int L = 0; L < SfxLayerCount; ++L) HTS_CHECK_MSG(Bank->Clip[L].Usable(), SfxFileStem(SfxLayer(L)));
	SfxVoice V(Bank, 48000.f);
	SfxIn In; In.SpeedMs = 22.0; In.Wet01 = 0.5; In.Brake01 = 0.3; In.Village01 = 0.5;
	std::vector<float> Buf(2 * 1024);
	float Peak = 0.f;
	for (int I = 0; I < 300; ++I) { V.Render(Buf.data(), 1024, ComputeSfxGains(In), 1.f); for (float X : Buf) { HTS_CHECK(std::isfinite(X)); Peak = std::max(Peak, std::fabs(X)); } }
	HTS_CHECK(Peak > 0.01f);
	HTS_CHECK_MSG(Peak <= 1.5f, "mix too hot (clip guard is in the voice)");
}
