// The wind of the Himalaya (Vehicle/Core/HtsVehWind.h): calm in the valleys, strong and gusty on the high passes, repeatable for a seed, finite for any input, and what it does to a truck.
// References (memory, not confirmed by a search): mean winds of 8-12 m/s on the high passes of the Himalaya with gusts to 20-25 m/s; the gust factor (3 s gust over the 10 minute mean) of mountain terrain 1.4-1.8;
// a turbulence intensity (sigma / mean) of 0.15-0.35 over complex terrain.
#include "HtsTest.h"
#include "Artic.h"
#include "Vehicle/Core/HtsVehWind.h"

using namespace HtsVeh;

#define HTS_BAND(Label, Value, Lo, Hi) \
	do { const double V_ = (Value); std::printf("    %-78s %9.3f   band %.3f .. %.3f%s\n", Label, V_, static_cast<double>(Lo), static_cast<double>(Hi), (V_ >= (Lo) && V_ <= (Hi)) ? "" : "   <== OUT"); \
		HTS_CHECK_MSG(V_ >= (Lo) && V_ <= (Hi), std::string(Label) + " = " + HtsTest::Show(V_) + ", band " + HtsTest::Show(static_cast<double>(Lo)) + " .. " + HtsTest::Show(static_cast<double>(Hi))); } while (false)

namespace
{
	struct Stats { double Mean = 0.0, Sigma = 0.0, Peak = 0.0, Gust3s = 0.0, MeanDirDeg = 0.0, MaxStep = 0.0; };

	/** Statistics of the speed at one place over Seconds (one sample per second; the gust is the highest 3 s average). */
	Stats Measure(const WindField& W, double Alt, double Exposure, double Seconds = 3600.0)
	{
		std::vector<double> S;
		double Sx = 0.0, Sy = 0.0;
		V3 Prev = W.WindAt(0.0, 0.0, Alt, Exposure, 0.0);
		Stats R;
		for (double T = 0.0; T < Seconds; T += 1.0)
		{
			const V3 V = W.WindAt(0.0, 0.0, Alt, Exposure, T);
			S.push_back(std::hypot(V.X, V.Y)); Sx += V.X; Sy += V.Y;
		}
		for (const double V : S) R.Mean += V;
		R.Mean /= S.size();
		for (const double V : S) R.Sigma += (V - R.Mean) * (V - R.Mean);
		R.Sigma = std::sqrt(R.Sigma / S.size());
		for (size_t I = 0; I + 3 <= S.size(); ++I) R.Gust3s = std::max(R.Gust3s, (S[I] + S[I + 1] + S[I + 2]) / 3.0);
		for (const double V : S) R.Peak = std::max(R.Peak, V);
		R.MeanDirDeg = Rad2Deg(std::atan2(Sy, Sx));
		for (double T = 0.0; T < 600.0; T += 1.0 / 120.0) { const V3 V = W.WindAt(0.0, 0.0, Alt, Exposure, T); R.MaxStep = std::max(R.MaxStep, std::hypot(V.X - Prev.X, V.Y - Prev.Y)); Prev = V; }
		return R;
	}
}

HTS_TEST(Wind_Mean_Gusts_And_Turbulence_By_Altitude)
{
	const WindField W;
	const Stats Valley = Measure(W, 500.0, -1.0), Mid = Measure(W, 2500.0, -1.0), Pass = Measure(W, 4500.0, -1.0);
	std::printf("    valley %.1f m/s (sigma %.1f, gust %.1f), mid-slope %.1f (%.1f, %.1f), high pass %.1f (%.1f, %.1f)\n", Valley.Mean, Valley.Sigma, Valley.Gust3s, Mid.Mean, Mid.Sigma, Mid.Gust3s, Pass.Mean, Pass.Sigma, Pass.Gust3s);
	HTS_BAND("valley 500 m: mean wind (m/s)", Valley.Mean, 0.5, 3.0);
	HTS_BAND("mid-slope 2500 m: mean wind (m/s)", Mid.Mean, 2.5, 6.5);
	HTS_BAND("high pass 4500 m: mean wind (m/s)", Pass.Mean, 8.0, 16.0);
	HTS_BAND("high pass: highest 3 s gust (m/s)", Pass.Gust3s, 14.0, 30.0);
	HTS_BAND("high pass: gust factor (3 s gust / mean over the hour)", Pass.Gust3s / Pass.Mean, 1.3, 2.2);
	HTS_BAND("high pass: turbulence intensity (sigma / mean)", Pass.Sigma / Pass.Mean, 0.12, 0.40);
	HTS_BAND("valley: turbulence intensity", Valley.Sigma / Valley.Mean, 0.10, 0.40);
	HTS_BAND("valley: highest 3 s gust (m/s): calm in the valleys", Valley.Gust3s, 0.0, 6.0);
	HTS_CHECK_MSG(Valley.Mean < Mid.Mean && Mid.Mean < Pass.Mean, "the higher, the windier");
	// the same altitude, sheltered against exposed
	const Stats Sheltered = Measure(W, 3500.0, 0.0), Exposed = Measure(W, 3500.0, 1.0);
	HTS_BAND("exposed ridge / sheltered bend at 3500 m: mean wind ratio", Exposed.Mean / Sheltered.Mean, 2.0, 4.0);
	// steady over the hour (the first and the second half agree within 25 %) and the mean direction is the prevailing one
	const Stats A = Measure(W, 4500.0, -1.0, 1800.0);
	HTS_BAND("mean of the first half hour / mean of the whole hour", A.Mean / Pass.Mean, 0.75, 1.25);
	HTS_BAND("mean direction of the wind over an hour vs the prevailing 90 deg (deg)", std::fabs(Pass.MeanDirDeg - 90.0), 0.0, 40.0);
	// the region
	WindParams Lp; Lp.RegionScale = 1.4;
	HTS_BAND("Ladakh scale 1.4: mean wind on the pass / Uttarakhand", Measure(WindField(Lp), 4500.0, -1.0).Mean / Pass.Mean, 1.3, 1.5);
	// smooth in time: a gust does not jump (at most 0.25 m/s between two physics steps, 30 m/s2)
	HTS_BAND("largest change of the wind vector in one physics step (m/s)", Pass.MaxStep, 0.0, 0.25);
}

HTS_TEST(Wind_Is_Repeatable_Frozen_And_Finite)
{
	const WindField A, B;
	WindParams P2; P2.Seed = 2;
	const WindField C(P2);
	double Diff = 0.0, SeedDiff = 0.0;
	for (double T = 0.0; T < 300.0; T += 0.37)
	{
		const V3 X = A.WindAt(120.0, -40.0, 4200.0, -1.0, T), Y = B.WindAt(120.0, -40.0, 4200.0, -1.0, T), Z = C.WindAt(120.0, -40.0, 4200.0, -1.0, T);
		Diff = std::max(Diff, std::hypot(X.X - Y.X, X.Y - Y.Y));
		SeedDiff += std::hypot(X.X - Z.X, X.Y - Z.Y);
	}
	HTS_CHECK_MSG(Diff == 0.0, "the same seed gives the same wind, bit for bit");
	HTS_CHECK_MSG(SeedDiff > 100.0, "another seed gives another wind");
	// frozen turbulence: a place 100 m downwind meets the same gust 100 / U seconds later
	const double U = A.MeanSpeed(4200.0);
	const V3 Up = A.WindAt(0.0, 0.0, 4200.0, -1.0, 50.0);
	const double Dir = Deg2Rad(90.0);
	const V3 Down = A.WindAt(100.0 * std::cos(Dir), 100.0 * std::sin(Dir), 4200.0, -1.0, 50.0 + 100.0 / U);
	std::printf("    a gust of %.1f m/s here at t = 50 s is met %.0f m downwind %.1f s later as %.1f m/s\n", std::hypot(Up.X, Up.Y), 100.0, 100.0 / U, std::hypot(Down.X, Down.Y));
	HTS_BAND("the gust 100 m downwind / the gust here", std::hypot(Down.X, Down.Y) / std::max(0.1, std::hypot(Up.X, Up.Y)), 0.8, 1.25);
	// whatever comes in, a finite wind under 45 m/s comes out
	const double Bad[] = { std::nan(""), std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(), 1e300, -1e300, 0.0, -500.0, 9e6 };
	bool bOk = true;
	for (const double X : Bad)
		for (const double Y : { 0.0, X })
			for (const double Alt : Bad)
				for (const double Ex : { -1.0, 0.0, 2.0, X })
				{
					const V3 V = A.WindAt(X, Y, Alt, Ex, X);
					if (!std::isfinite(V.X) || !std::isfinite(V.Y) || !std::isfinite(V.Z) || std::hypot(V.X, V.Y) > 45.0 + 1e-9) bOk = false;
					if (!std::isfinite(A.MeanSpeed(Alt, Ex))) bOk = false;
				}
	HTS_CHECK_MSG(bOk, "finite and under 45 m/s for NaN, infinite, huge and negative inputs");
	WindParams Odd; Odd.RegionScale = std::nan(""); Odd.PrevailingToDeg = std::numeric_limits<double>::infinity(); Odd.WanderDeg = -1e9;
	const V3 O = WindField(Odd).WindAt(0.0, 0.0, 4000.0, -1.0, 10.0);
	HTS_CHECK(std::isfinite(O.X) && std::isfinite(O.Y));
}

HTS_TEST(Wind_On_A_Truck_On_The_Pass)
{
	// the wind of a high pass on the empty 13.6 m box trailer (46 m2 of side drag area), parked: an ordinary day and a storm
	Terrain G = FlatGround();
	for (const double Scale : { 1.0, 2.3 })
	{
		WindParams P; P.RegionScale = Scale; P.PrevailingToDeg = 90.0;          // blowing onto the right side of a truck that drives east
		const WindField W(P);
		Artic A;
		A.Init(G, 0.0, 0.0, 0.0, 0.0);
		A.Tractor.In.bParkingBrake = true;
		double MaxRoll = 0.0, MaxGust = 0.0;
		bool bTip = false;
		for (int I = 0; I < 120 * 180; ++I)
		{
			const double T = I / 120.0;
			const V3 V = W.WindAt(0.0, 0.0, 4500.0, -1.0, T);
			A.Tractor.In.Wind = V;
			A.Step();
			MaxRoll = std::max(MaxRoll, std::fabs(A.Trailer.RollDeg()));
			MaxGust = std::max(MaxGust, std::hypot(V.X, V.Y));
			if (std::fabs(A.Trailer.RollDeg()) > 20.0) { bTip = true; break; }
		}
		std::printf("    pass wind scale %.1f, empty box trailer parked: strongest gust in 3 minutes %.1f m/s, trailer roll up to %.1f deg%s\n", Scale, MaxGust, MaxRoll, bTip ? "  TIPPED" : "");
		if (Scale <= 1.0) { HTS_CHECK_MSG(!bTip, "an ordinary day on the pass does not tip an empty trailer"); HTS_BAND("ordinary day: trailer roll (deg)", MaxRoll, 0.5, 14.0); }
		else HTS_CHECK_MSG(bTip || MaxRoll > 5.0, "a storm (2.3 x the pass wind) makes the empty trailer lean hard or tip");
	}
}
