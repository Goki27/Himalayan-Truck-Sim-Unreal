#include "Input/Core/HtsInpScan.h"

#include <cmath>

namespace HtsInp
{
	void ScanSchedule::DeviceChanged(double NowS)
	{
		bPending = true;
		if (std::isfinite(NowS)) { bSettling = true; LastChangeS = NowS; }
		else bSettling = false;                                         // no usable time stamp: do not wait for a settle that cannot be measured, the gap rule still holds
	}

	bool ScanSchedule::TakeScan(double NowS)
	{
		if (!std::isfinite(NowS)) return false;
		if (bScanned && NowS < LastScanS) LastScanS = NowS;            // the clock went back: restart the waits instead of waiting for ever
		if (bSettling && NowS < LastChangeS) LastChangeS = NowS;
		if (!bPending) return false;
		if (bSettling && NowS - LastChangeS < SettleS) return false;
		if (bScanned && NowS - LastScanS < MinGapS) return false;
		bPending = false;
		bSettling = false;
		bScanned = true;
		LastScanS = NowS;
		++ScanCount;
		return true;
	}
}
