#include "HtsTest.h"

#include "Input/Core/HtsInpScan.h"

#include <algorithm>
#include <limits>

using namespace HtsInp;

namespace
{
	/** Runs the schedule at a frame rate for a while; Events are the times the OS reports a device change. Returns the scan times. */
	std::vector<double> ScanRun(ScanSchedule& S, double FromS, double ToS, double Fps, const std::vector<double>& Events = {})
	{
		std::vector<double> Scans;
		size_t E = 0;
		for (double T = FromS; T <= ToS; T += 1.0 / Fps)
		{
			while (E < Events.size() && Events[E] <= T) S.DeviceChanged(Events[E++]);
			if (S.TakeScan(T)) Scans.push_back(T);
		}
		return Scans;
	}
}

// The freeze of 29 Oct (perf report R1): a scan every 1.5 s. Ten minutes at 60 fps with no device change must scan exactly once, at start.
HTS_TEST(Scan_NoPeriodicScanWithoutADeviceChange)
{
	ScanSchedule S;
	const std::vector<double> Scans = ScanRun(S, 0.0, 600.0, 60.0);
	HTS_REQUIRE(Scans.size() == 1);
	HTS_CHECK_NEAR(Scans[0], 0.0, 1e-9);
	HTS_CHECK_EQ(S.Scans(), 1);
	HTS_CHECK(!S.Pending());
}

HTS_TEST(Scan_FirstCallIsTheStartupScan)
{
	ScanSchedule S;
	HTS_CHECK(S.Pending());
	HTS_CHECK(S.TakeScan(5.0));
	HTS_CHECK(!S.TakeScan(5.0));
	HTS_CHECK(!S.TakeScan(100.0));
}

HTS_TEST(Scan_DeviceChangeScansOnceAfterItSettles)
{
	ScanSchedule S;
	HTS_REQUIRE(S.TakeScan(0.0));
	S.DeviceChanged(10.0);
	HTS_CHECK(S.Pending());
	HTS_CHECK(!S.TakeScan(10.0));
	HTS_CHECK(!S.TakeScan(10.0 + ScanSchedule::SettleS * 0.9));
	HTS_CHECK(S.TakeScan(10.0 + ScanSchedule::SettleS));
	HTS_CHECK(!S.TakeScan(10.0 + ScanSchedule::SettleS + 0.01));
	HTS_CHECK(!S.TakeScan(60.0));
	HTS_CHECK_EQ(S.Scans(), 2);
}

// Plugging a wheel in sends several WM_DEVICECHANGE messages within a few hundred ms: one scan, after the last one.
HTS_TEST(Scan_BurstOfMessagesIsOneScan)
{
	ScanSchedule S;
	std::vector<double> Burst;
	for (int I = 0; I < 50; ++I) Burst.push_back(20.0 + 0.006 * I);   // 50 messages in 0.3 s
	const std::vector<double> Scans = ScanRun(S, 0.0, 40.0, 60.0, Burst);
	HTS_REQUIRE(Scans.size() == 2);
	HTS_CHECK(Scans[1] >= Burst.back() + ScanSchedule::SettleS - 1e-9);
	HTS_CHECK(Scans[1] < Burst.back() + ScanSchedule::SettleS + 0.05);
}

// A device that keeps reconnecting (a flaky hub): never more than one scan per MinGapS, and the last change is still scanned.
HTS_TEST(Scan_FloodIsLimitedToOneScanPerGap)
{
	ScanSchedule S;
	std::vector<double> Flood;
	for (double T = 10.0; T < 70.0; T += 0.7) Flood.push_back(T);    // a message every 0.7 s (more than SettleS apart) for a minute
	const std::vector<double> Scans = ScanRun(S, 0.0, 80.0, 60.0, Flood);
	for (size_t I = 1; I < Scans.size(); ++I) HTS_CHECK_MSG(Scans[I] - Scans[I - 1] >= ScanSchedule::MinGapS - 1e-9, "two scans closer than MinGapS");
	HTS_CHECK(Scans.size() <= 1 + static_cast<size_t>(60.0 / ScanSchedule::MinGapS) + 1);
	HTS_CHECK(Scans.size() >= 10);                                      // the flood is still followed, only limited
	HTS_CHECK(Scans.back() >= Flood.back());                            // the last change is not lost
	HTS_CHECK(!S.Pending());
}

// Unplug and replug while driving: each one is seen, once.
HTS_TEST(Scan_UnplugThenReplugAreBothSeen)
{
	ScanSchedule S;
	const std::vector<double> Scans = ScanRun(S, 0.0, 60.0, 60.0, { 20.0, 20.1, 40.0, 40.2 });
	HTS_REQUIRE(Scans.size() == 3);
	HTS_CHECK(Scans[1] > 20.1 && Scans[1] < 21.0);
	HTS_CHECK(Scans[2] > 40.2 && Scans[2] < 41.0);
}

// The game window does not exist yet at the first tick: the caller reports the scan as not done and it is tried again, without a busy loop.
HTS_TEST(Scan_RetryWhenTheScanCouldNotRun)
{
	ScanSchedule S;
	int Tries = 0;
	bool bWindow = false;
	for (double T = 0.0; T <= 30.0; T += 1.0 / 60.0)
	{
		if (T >= 7.0) bWindow = true;
		if (S.TakeScan(T)) { ++Tries; if (!bWindow) S.DeviceChanged(T); }
	}
	HTS_CHECK(!S.Pending());
	HTS_CHECK(Tries >= 2);
	HTS_CHECK(Tries <= 1 + static_cast<int>(7.0 / ScanSchedule::MinGapS) + 1);   // a cheap retry every MinGapS at most
}

// Break it: times that are not finite, that run backwards, that jump far ahead.
HTS_TEST(Scan_HostileClock)
{
	const double Nan = std::numeric_limits<double>::quiet_NaN();
	const double Inf = std::numeric_limits<double>::infinity();
	{
		ScanSchedule S;
		HTS_CHECK(!S.TakeScan(Nan));
		HTS_CHECK(!S.TakeScan(Inf));
		HTS_CHECK(!S.TakeScan(-Inf));
		HTS_CHECK(S.Pending());
		HTS_CHECK(S.TakeScan(1.0));                                     // a sane time afterwards still scans
	}
	{
		ScanSchedule S;
		HTS_REQUIRE(S.TakeScan(1000.0));
		S.DeviceChanged(Nan);                                           // a change with a broken time stamp is still a change
		HTS_CHECK(S.Pending());
		HTS_CHECK(!S.TakeScan(1000.1));
		HTS_CHECK(S.TakeScan(1000.0 + ScanSchedule::MinGapS + 0.1));
	}
	{
		ScanSchedule S;                                                 // the clock goes back (a reset of the time base): no wait that never ends
		HTS_REQUIRE(S.TakeScan(5000.0));
		S.DeviceChanged(5001.0);
		int Got = 0;
		for (double T = 10.0; T <= 20.0; T += 0.05) Got += S.TakeScan(T) ? 1 : 0;
		HTS_CHECK_EQ(Got, 1);
	}
	{
		ScanSchedule S;                                                 // a far jump ahead (a debugger stop, a sleep): one scan, not many
		HTS_REQUIRE(S.TakeScan(0.0));
		S.DeviceChanged(1.0);
		int Got = 0;
		for (int I = 0; I < 100; ++I) Got += S.TakeScan(1e9) ? 1 : 0;
		HTS_CHECK_EQ(Got, 1);
	}
}

// Random messages at random frame rates: the rules hold every time (seeded).
HTS_TEST(Scan_RandomRunsKeepTheRules)
{
	uint64_t X = 0x9E3779B97F4A7C15ull;
	auto Rnd = [&X]() { X ^= X << 13; X ^= X >> 7; X ^= X << 17; return static_cast<double>(X % 1000000) / 1000000.0; };
	for (int Run = 0; Run < 300; ++Run)
	{
		ScanSchedule S;
		std::vector<double> Events;
		const int N = static_cast<int>(Rnd() * 40);
		for (int I = 0; I < N; ++I) Events.push_back(Rnd() * 100.0);
		std::sort(Events.begin(), Events.end());
		const double Fps = 15.0 + Rnd() * 150.0;
		const std::vector<double> Scans = ScanRun(S, 0.0, 120.0, Fps, Events);
		HTS_REQUIRE(!Scans.empty());
		for (size_t I = 1; I < Scans.size(); ++I) HTS_CHECK(Scans[I] - Scans[I - 1] >= ScanSchedule::MinGapS - 1e-9);
		HTS_CHECK(static_cast<int>(Scans.size()) <= 1 + N);              // never more scans than changes + the start-up one
		if (!Events.empty()) HTS_CHECK(Scans.back() >= Events.back());   // the last change is always scanned (the run goes on 20 s after it)
		HTS_CHECK(!S.Pending());
	}
}
