// When the game asks the OS which wheels, pedal boxes and shifters are attached (Docs/INPUT_DEVICES.md, "Hot-plug").
// A DirectInput enumeration blocks the calling thread: 147-192 ms on the development laptop with no controller attached, 287-583 ms
// inside the game. Re-scanning every 1.5 s froze the game thread that long every 1.5 s (19-27 % of all frame time,
// Docs/PERF_INVESTIGATION_REPORT_2026-10-29.md R1). So the scan never runs on a timer: once at start, then only after the OS
// reports a device change, once the burst of change messages has settled, and never twice within MinGapS. Plain C++, no Unreal types.
#pragma once

namespace HtsInp
{
	class ScanSchedule
	{
	public:
		static constexpr double SettleS = 0.5;   // plugging a device in sends a burst of change messages: scan once, after the last one
		static constexpr double MinGapS = 2.0;   // a flood of messages (a flaky hub) costs at most one scan per this long

		/** The OS reported that devices changed, or a scan could not run yet and has to be tried again. */
		void DeviceChanged(double NowS);
		/** True when a scan should run now (the caller then scans once). The first call is the start-up scan. A time that is not finite never scans. */
		bool TakeScan(double NowS);

		bool Pending() const { return bPending; }
		int Scans() const { return ScanCount; }

	private:
		bool bPending = true;          // the start-up scan
		bool bSettling = false;        // a change was reported: wait until the messages stop
		bool bScanned = false;
		double LastChangeS = 0.0;
		double LastScanS = 0.0;
		int ScanCount = 0;
	};
}
