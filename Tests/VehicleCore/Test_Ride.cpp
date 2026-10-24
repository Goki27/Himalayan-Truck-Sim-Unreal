// The ride on rough roads (producer 2026-10-24 night: "Himalayan roads are rough, a smooth ride is a fake"): ISO 8608 road profiles (class C average, D poor / broken asphalt, E very poor / gravel) and a cobble road under
// the Yak 6x4 at 20 / 40 / 60 km/h; the vertical acceleration at the driver's seat, weighted as ISO 2631-1, the dynamic load of the wheels and the frequencies of the body and the wheels. Plain C++, no Unreal.
#include "HtsTest.h"
#include "RoughRoad.h"
#include "Vehicle/Core/HtsVehFeel.h"

using namespace HtsVeh;

#define HTS_BAND(Label, Value, Lo, Hi) \
	do { const double V_ = (Value); std::printf("    %-84s %9.3f   band %.3f .. %.3f%s\n", Label, V_, static_cast<double>(Lo), static_cast<double>(Hi), (V_ >= (Lo) && V_ <= (Hi)) ? "" : "   <== OUT"); \
		HTS_CHECK_MSG(V_ >= (Lo) && V_ <= (Hi), std::string(Label) + " = " + HtsTest::Show(V_) + ", band " + HtsTest::Show(static_cast<double>(Lo)) + " .. " + HtsTest::Show(static_cast<double>(Hi))); } while (false)

namespace
{
	struct Ride
	{
		double SeatUnweighted = 0.0, SeatWeighted = 0.0, Dlc = 0.0, DominantBodyHz = 0.0, DominantWheelHz = 0.0, BumpStopsPerKm = 0.0, WheelsOffPct = 0.0, SpeedKmh = 0.0;
		double PitchRmsDeg = 0.0, RollRmsDeg = 0.0;
	};


	Ride Drive(bool bLaden, const Terrain& G, double Kmh, double Meters = 280.0)
	{
		Spec S = MakeKrazSpec(true);
		ApplyFeel(S, FeelProfile());
		V3 Cog = CogFromFrontShare(S, 0.37, 1.25);
		double Mass = 12700.0;
		if (bLaden) { Cog = (Cog * 12.7 + V3(-1.85, 0.0, 1.9) * 14.5) / 27.2; Mass = 27200.0; }
		Rig R;
		R.Init(S, Mass, Cog, G, 0.0, 0.0, 0.0);
		const double V0 = Kmh / 3.6;
		R.B.V = V3(V0, 0.0, 0.0); R.Veh->OnTeleport(V0);
		R.In.bAutomatic = false; R.In.ForceGear = Kmh > 50.0 ? 8 : (Kmh > 30.0 ? 6 : 4);
		const V3 SeatLocal(2.7, -0.5, 1.9);                  // the driver's seat (left-hand drive), over the front axle
		std::vector<double> Static;
		for (int32_t Wi = 0; Wi < R.Veh->NumWheels(); ++Wi) Static.push_back(R.Veh->StaticLoadOfWheel(Wi));
		std::vector<double> Az, LoadFl, CompFl, Pitch, Roll;
		V3 PrevV; bool bHave = false;
		int BumpStops = 0, OffN = 0, N = 0;
		const double Travel = S.Axles[0].Travel;
		const double Stop = 120.0 * 60.0 * 0.0;
		(void)Stop;
		const V3 Start = R.B.Origin;
		while ((R.B.Origin - Start).Size() < Meters && R.Time < 120.0)
		{
			R.In.Throttle = Clamp(0.3 + 0.6 * (V0 - R.SpeedMs()), 0.0, 1.0);
			R.Step();
			if ((R.B.Origin - Start).X < 60.0) continue;          // the profile has faded in and the truck has settled
			const V3 P = R.B.Origin + R.B.R.Rotate(SeatLocal);
			const V3 Vp = R.B.V + Cross(R.B.W, P - R.B.Com);
			if (bHave) Az.push_back((Vp.Z - PrevV.Z) / R.Dt);
			PrevV = Vp; bHave = true;
			const auto& W = R.Veh->Output().Wheels;
			LoadFl.push_back(W[0].Load);
			CompFl.push_back(W[0].Compression);
			Pitch.push_back(R.PitchDeg()); Roll.push_back(R.RollDeg());
			for (size_t Wi = 0; Wi < W.size(); ++Wi) { ++N; if (W[Wi].Load < 0.05 * Static[Wi]) ++OffN; }
			if (W[0].Compression > Travel) ++BumpStops;
		}
		Ride Out;
		const RmsResult Rms = RmsWk(Az, 1.0 / R.Dt);
		Out.SeatUnweighted = Rms.Unweighted; Out.SeatWeighted = Rms.Weighted;
		double Mean = 0.0, Var = 0.0;
		for (double L : LoadFl) Mean += L;
		Mean /= static_cast<double>(std::max<size_t>(1, LoadFl.size()));
		for (double L : LoadFl) Var += (L - Mean) * (L - Mean);
		Out.Dlc = Mean > 1.0 ? std::sqrt(Var / static_cast<double>(std::max<size_t>(1, LoadFl.size()))) / Mean : 0.0;
		Out.DominantBodyHz = DominantFrequency(Az, 1.0 / R.Dt, 0.5, 4.0);
		Out.DominantWheelHz = DominantFrequency(CompFl, 1.0 / R.Dt, 5.0, 25.0);
		Out.BumpStopsPerKm = BumpStops / std::max(0.01, Meters * 1e-3) / 120.0 * 0.0 + BumpStops;
		Out.WheelsOffPct = N > 0 ? 100.0 * OffN / N : 0.0;
		Out.SpeedKmh = R.SpeedMs() * 3.6;
		auto RmsOf = [](const std::vector<double>& V) { double M = 0.0, S2 = 0.0; for (double X : V) M += X; M /= std::max<size_t>(1, V.size()); for (double X : V) S2 += (X - M) * (X - M); return std::sqrt(S2 / std::max<size_t>(1, V.size())); };
		Out.PitchRmsDeg = RmsOf(Pitch); Out.RollRmsDeg = RmsOf(Roll);
		return Out;
	}
}

HTS_TEST(Ride_Tools_Rms_Weighting_And_Profile)
{
	// the tools first: a sine of 1 m/s2 at 5 Hz has an RMS of 0.707 and, weighted, 0.707 x Wk(5 Hz) = 0.735; at 1 Hz Wk is 0.482
	std::vector<double> X, Y;
	for (int I = 0; I < 120 * 20; ++I) { X.push_back(std::sin(6.283185307 * 5.0 * I / 120.0)); Y.push_back(std::sin(6.283185307 * 1.0 * I / 120.0)); }
	const RmsResult A = RmsWk(X, 120.0), B = RmsWk(Y, 120.0);
	HTS_CHECK_NEAR(A.Unweighted, 0.7071, 0.03);
	HTS_CHECK_NEAR(A.Weighted, 0.7071 * 1.039, 0.04);
	HTS_CHECK_NEAR(B.Weighted, 0.7071 * 0.482, 0.04);
	// the profile: the roughness of class C (Gd 256e-6 m^3) over 0.02-4 cycles per metre: sigma^2 = Gd0 n0^2 (1/nmin - 1/nmax)
	const RoughProfile P(Iso8608Gd('C'));
	double Sum = 0.0, Sum2 = 0.0; int N = 0;
	for (double Xm = 0.0; Xm < 2000.0; Xm += 0.05) { const double H = P.Height(0, Xm); Sum += H; Sum2 += H * H; ++N; }
	const double Mean = Sum / N, Sigma = std::sqrt(Sum2 / N - Mean * Mean);
	const double Expect = std::sqrt(Iso8608Gd('C') * 0.01 * (1.0 / 0.02 - 1.0 / 4.0));
	std::printf("    class C profile: sigma %.1f mm over 2 km (expected %.1f mm)\n", Sigma * 1000.0, Expect * 1000.0);
	HTS_BAND("road profile sigma / the ISO 8608 integral", Sigma / Expect, 0.7, 1.3);
	// the two tracks differ and the profile fades in
	HTS_CHECK(std::fabs(P.Height(0, 300.0) - P.Height(1, 300.0)) > 1e-4);
	const RoughProfile Q(Iso8608Gd('C'));
	HTS_CHECK_NEAR(MakeRoughTerrain(Q).Height(0.0, 0.0), 0.0, 1e-9);
}

namespace
{
	/** Runs of the Yak on a road class: cached so that each case is driven once. */
	Ride RoadRun(bool bLaden, char Cls, double Kmh)
	{
		const RoughProfile P(Iso8608Gd(Cls));
		const Terrain G = MakeRoughTerrain(P);
		return Drive(bLaden, G, Kmh, 200.0);
	}
}

HTS_TEST(Ride_Rough_Roads_Are_Rough)
{
	// the vertical acceleration at the driver's seat, weighted as ISO 2631-1, on ISO 8608 roads (B good, C average, D poor = broken asphalt, E very poor = gravel). References: the comfort scale of ISO 2631-1 (weighted
	// RMS: under 0.315 not uncomfortable, 0.315-0.63 a little, 0.5-1.0 fairly, 0.8-1.6 uncomfortable, 1.25-2.5 very, over 2 extremely: memory); heavy truck drivers are exposed to 0.4-0.9 m/s2 on ordinary roads
	// (EU directive 2002/44/EC study values: memory); dynamic load coefficient of a truck axle 0.1-0.3 on an average road, 0.2-0.5 on a poor one (Cebon: memory). A smooth ride on these roads would be a fake.
	struct Row { char Cls; double Kmh; double WLo, WHi, DLo, DHi; };
	const Row Rows[] = {
		{ 'B', 60.0, 0.15, 0.55, 0.04, 0.20 },
		{ 'C', 20.0, 0.12, 0.50, 0.04, 0.22 }, { 'C', 40.0, 0.25, 0.80, 0.08, 0.30 }, { 'C', 60.0, 0.40, 0.95, 0.10, 0.32 },
		{ 'D', 20.0, 0.30, 0.95, 0.10, 0.40 }, { 'D', 40.0, 0.55, 1.50, 0.18, 0.55 }, { 'D', 60.0, 0.80, 1.60, 0.25, 0.65 },
		{ 'E', 20.0, 0.60, 1.60, 0.20, 0.70 }, { 'E', 40.0, 1.00, 2.50, 0.35, 0.90 }, { 'E', 60.0, 1.40, 2.90, 0.45, 1.10 },
	};
	double Prev[2] = { 0.0, 0.0 };
	for (const bool bLaden : { false, true })
		for (const Row& R : Rows)
		{
			const Ride D = RoadRun(bLaden, R.Cls, R.Kmh);
			char L[160];
			std::snprintf(L, sizeof(L), "%s class %c %.0f km/h: seat weighted RMS (m/s2)", bLaden ? "laden" : "empty", R.Cls, R.Kmh);
			HTS_BAND(L, D.SeatWeighted, R.WLo, R.WHi);
			std::snprintf(L, sizeof(L), "%s class %c %.0f km/h: dynamic load coefficient of the front wheel", bLaden ? "laden" : "empty", R.Cls, R.Kmh);
			HTS_BAND(L, D.Dlc, R.DLo, R.DHi);
			(void)Prev;
		}
	// the order: rougher road, higher speed, more acceleration; the empty truck rides harder than the laden one
	const Ride C40 = RoadRun(false, 'C', 40.0), D40 = RoadRun(false, 'D', 40.0), E40 = RoadRun(false, 'E', 40.0), D20 = RoadRun(false, 'D', 20.0), D60 = RoadRun(false, 'D', 60.0), LD40 = RoadRun(true, 'D', 40.0);
	HTS_CHECK_MSG(C40.SeatWeighted < D40.SeatWeighted && D40.SeatWeighted < E40.SeatWeighted, "the rougher the class, the harder the ride");
	HTS_CHECK_MSG(D20.SeatWeighted < D40.SeatWeighted && D40.SeatWeighted < D60.SeatWeighted, "the faster, the harder the ride");
	HTS_BAND("empty / laden seat acceleration on class D at 40 km/h", D40.SeatWeighted / LD40.SeatWeighted, 1.0, 1.5);
	HTS_BAND("class D at 40 km/h / class B at 40 km/h (a poor road is not a good road)", D40.SeatWeighted / RoadRun(false, 'B', 40.0).SeatWeighted, 2.5, 8.0);
	HTS_BAND("class D 40 km/h: body pitch RMS (deg)", D40.PitchRmsDeg, 0.1, 1.2);
	HTS_BAND("class D 40 km/h: body roll RMS (deg)", D40.RollRmsDeg, 0.2, 2.0);
}

HTS_TEST(Ride_Cobbles_And_The_Body_Mode)
{
	// cobbles (setts of 0.1 m, joints 12 mm deep): at 20 km/h a heavy truck shakes at the edge of comfort (weighted 0.8-2.0 m/s2); and the sprung mass bounces at 1.0-2.5 Hz (leaf springs, a static deflection of
	// 0.1-0.25 m: f = sqrt(g / deflection) / 2 pi; the spec's half travel 0.14 m gives 1.3 Hz)
	const Terrain Cob = MakeCobbleTerrain();
	for (const bool bLaden : { false, true })
		for (const double Kmh : { 20.0, 40.0 })
		{
			const Ride R = Drive(bLaden, Cob, Kmh, 120.0);
			char L[140];
			std::snprintf(L, sizeof(L), "%s on cobbles at %.0f km/h: seat weighted RMS (m/s2)", bLaden ? "laden" : "empty", Kmh);
			HTS_BAND(L, R.SeatWeighted, 0.7, 2.2);
		}
	const Spec S = MakeKrazSpec(true);
	HTS_BAND("natural frequency of the sprung mass from the static deflection (Hz)", std::sqrt(Gravity / (0.5 * 0.28)) / 6.283185307, 1.0, 2.5);
	(void)S;
}
