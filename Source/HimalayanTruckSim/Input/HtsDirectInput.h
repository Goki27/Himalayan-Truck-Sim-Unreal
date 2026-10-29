// Windows DirectInput 8 for the devices the engine's own input does not give us: steering wheels, pedal boxes, H-pattern and sequential shifters, handbrakes, button boxes, flight sticks and the pads of
// other makers. XInput pads (Xbox, many Steam Input virtual pads) are left to the engine, which reads them already. This file only reads axes, buttons and hats into plain arrays and writes force feedback
// effects (constant force, spring, damper, two sine vibrations); what they mean is decided by the plain-C++ core (Input/Core). With no device attached nothing happens, so it is safe on any machine.
// Verified here only by enumeration and by the automation test with simulated values: no wheel was attached to the development machine (Docs/INPUT_DEVICES.md).
#pragma once

#include "CoreMinimal.h"

#if PLATFORM_WINDOWS

#include "Input/Core/HtsInpFfb.h"
#include "Input/Core/HtsInpProfile.h"

class FHtsDirectInput
{
public:
	FHtsDirectInput();
	~FHtsDirectInput();

	/** Creates the DirectInput object; Hwnd is the game window (needed for force feedback). False when the OS refuses (the game goes on without wheels). */
	bool Init(void* Hwnd);
	/** Looks for attached devices, opens new ones, drops those that went away. True when the list changed. NOT cheap: Windows walks every HID device and blocks the calling
	 *  thread (147-192 ms on the development laptop with no controller, 287-583 ms inside the game): call it at start and after a device change only (HtsInp::ScanSchedule). */
	bool Refresh();
	/** How long the last enumeration took (ms), for the scan log line. */
	double LastEnumerationMs() const;

	int32 Num() const;
	const HtsInp::DeviceInfo& Info(int32 Index) const;
	FString Name(int32 Index) const;
	/** Reads the state: Axes[0..7] (-1..1, NaN where the device has no such axis), Buttons[0..127], Hats[0..3] (-1 centred, else degrees * 100 as DirectInput gives them). False when the device could not be read now (lost focus, being unplugged). */
	bool Poll(int32 Index, double* Axes, bool* Buttons, int32* Hats);

	bool HasForceFeedback(int32 Index) const;
	/** Sends the effects of one frame to the device (it must be the one the player steers with). */
	void SendForce(int32 Index, const HtsInp::FfbOut& Out);
	/** Stops every effect of every device: pause, focus loss, shutdown. */
	void StopAllForce();

private:
	struct FImpl;
	TUniquePtr<FImpl> Impl;
};

#endif
