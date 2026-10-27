// The player's device setup as one plain value: which control drives which role (steer, throttle, brake, clutch, handbrake, combined pedals), the calibration of each axis, the steering config, the shifter,
// the force feedback settings and the slot table of the devices. It is saved as one JSON object (the settings file carries it as "controls.devices"; a file of its own works the same).
// Buttons of the truck are NOT here: a device button is the engine key HtsDev0_Btn5 and is bound through the normal key rebinding (Controls > Keys). Reading never fails: a damaged
// file gives defaults for the wrong keys and lists a sentence per problem (the same rule as the settings file).
#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "Input/Core/HtsInpAxis.h"
#include "Input/Core/HtsInpFfb.h"
#include "Input/Core/HtsInpShifter.h"
#include "Input/Core/HtsInpSlots.h"
#include "Input/Core/HtsInpSteer.h"

namespace HtsInp
{
	enum class Role : int { Steer = 0, Throttle, Brake, Clutch, Handbrake, Combined, Count };

	const char* RoleName(Role R);                          // "steer", "throttle", "brake", "clutch", "handbrake", "combined": what the file holds
	bool ParseRole(std::string_view Name, Role& Out);
	AxisMode RoleMode(Role R);                             // steer and combined are bipolar, the others are pedals

	/** Where a value comes from. Device "" = an engine key by its full name ("Gamepad_LeftTriggerAxis"); else the device id ("046d:c24f#0") and a key relative to it ("Axis3", "Btn5", "Hat1_Up"). */
	struct Source
	{
		std::string Device;
		std::string Key;
		bool Empty() const { return Key.empty(); }
		bool operator==(const Source& O) const { return Device == O.Device && Key == O.Key; }
	};

	bool SourceIsValid(const Source& S);
	/** The engine key the source is now ("HtsDev1_Axis3"), "" when the device has no slot or the source is not valid. */
	std::string ResolveKey(const Source& S, const SlotTable& Slots);
	/** The source of a key as the capture reports it: HtsDevN_ keys become device-relative through the slot table, any other key stays literal. Empty Source when the slot has no device. */
	Source SourceOfKey(const std::string& EngineKey, const SlotTable& Slots);

	struct AxisBinding
	{
		Source Src;
		AxisCal Cal;
		bool bThrottleIsPositive = true;   // combined pedals only: throttle on the positive side of the rest position
	};

	struct ShifterBinding
	{
		ShifterConfig Cfg;
		std::vector<Source> Gates;         // forward gates, position 1 first; empty = no shifter
		Source Reverse, Range, Split;
		bool Present() const { return !Gates.empty(); }
	};

	struct InputProfile
	{
		static constexpr int CurrentVersion = 1;
		int Version = CurrentVersion;
		std::map<Role, AxisBinding> Axes;
		SteerConfig Steer;
		ShifterBinding Shifter;
		FfbSettings Ffb;
		std::vector<std::string> Slots;    // the slot table as saved
	};

	struct ProfileLoad
	{
		InputProfile Value;
		bool bUsable = false;              // the text was a JSON object
		std::vector<std::string> Problems; // one sentence per key that was wrong, clamped or dropped
	};

	std::string ProfileToJson(const InputProfile& P);
	ProfileLoad ProfileFromJson(std::string_view Text);

	/** Binds a role. The same source on another role or gear is taken away from it (one control, one job): the roles that lost theirs are listed. */
	std::vector<std::string> BindAxis(InputProfile& P, Role R, const Source& Src, const AxisCal& Cal);
	void UnbindAxis(InputProfile& P, Role R);
	/** Two jobs on one source after loading (an old file, a hand edit): one sentence each. */
	std::vector<std::string> Conflicts(const InputProfile& P);

	// ---------------------------------------------------------------------------------------------------- known devices

	enum class DeviceKind : int { Unknown = 0, Wheel, Pedals, Shifter, Pad, Joystick, ButtonBox };
	const char* KindName(DeviceKind K);
	bool ParseKind(std::string_view Name, DeviceKind& Out);

	/** What the platform layer reports about a device it found. */
	struct DeviceInfo
	{
		unsigned Vendor = 0, Product = 0;
		int Instance = 0;
		DeviceKind KindHint = DeviceKind::Unknown;    // from the platform's own device type (a "driving" device)
		int Axes = 0, Buttons = 0, Hats = 0;
		bool bFfb = false;                            // the device accepts force feedback effects
		std::string Id() const { return DeviceId(Vendor, Product, Instance); }
	};

	/** A row of Data/Input/device_profiles.json: what is known about a device from its vendor / product id. The player sees only Name ("Steering wheel (USB)"), never a brand. */
	struct DeviceTemplate
	{
		unsigned Vendor = 0, Product = 0;             // 0 / 0: the generic row of its kind
		DeviceKind Kind = DeviceKind::Unknown;
		std::string Name;
		double RangeDeg = 900.0;                      // wheels: end stop to end stop
		bool bFfb = false;
		bool bCombinedPedals = false;                 // the pedals are one axis
		int SteerAxis = 0;                            // 0-based index of the steering axis; -1 = unknown
		std::string Note;                             // for developers only, never shown
	};

	class DeviceDb
	{
	public:
		/** {"devices":[{"vendor":"046d","product":"c24f","kind":"wheel","name":"Steering wheel (USB)","range_deg":900,"ffb":true,"combined_pedals":false,"steer_axis":0,"note":"..."}],"generic":[...]}.
		 *  Rows that are wrong are skipped and listed in Problems; false only when the text is not JSON at all. */
		bool Load(std::string_view JsonText, std::vector<std::string>* Problems = nullptr);
		/** The row of this device, else the generic row of its kind (a hint from the platform, else Unknown). Never null after a Load; before it a built-in "Game controller (USB)". */
		const DeviceTemplate& Match(const DeviceInfo& D) const;
		size_t Count() const { return Rows.size(); }

	private:
		std::vector<DeviceTemplate> Rows;
		std::vector<DeviceTemplate> Generic;
	};

	/** The default setup of a newly seen device: a wheel gets its steering axis bound and its range set (pedals stay empty: the player presses them), nothing already bound is overwritten. */
	void ApplyDeviceDefaults(InputProfile& P, const DeviceInfo& D, const DeviceTemplate& T);
	/** "Reset to defaults" of one device: every binding that points at it is removed, then its defaults are applied again. */
	void ResetDevice(InputProfile& P, const DeviceInfo& D, const DeviceTemplate& T);
	/** The engine keys the profile uses that another binding table may also use (gear gates, range and split switches, device sources), for the conflict check against the key table. */
	std::vector<std::string> UsedKeys(const InputProfile& P, const SlotTable& Slots);

	// ---------------------------------------------------------------------------------------------------- the lever, bound control by control (Controls > Devices)

	enum class ShifterControl : int { Gate = 0, Reverse, Range, Split };

	/** Binds one control of the lever. Gate: Position 1..8: an existing gate is replaced, the next free one is appended, a position more than one past the last is refused (the gates are numbered, no holes).
	 *  Range and Split switch the lever's range / splitter on. A control that another job already uses (an axis, a gate, a switch) is refused, not moved. Returns the sentences; empty = bound. */
	std::vector<std::string> BindShifter(InputProfile& P, ShifterControl C, int Position, const Source& Src);
	/** Removes the last gate, or the reverse / range / splitter control (range and splitter also switch off). Removing the last gate removes the whole lever. False when there was nothing to remove. */
	bool UnbindShifter(InputProfile& P, ShifterControl C);
	/** The text key ("input.kind.wheel") of the translated name of a kind of device. */
	const char* KindTextKey(DeviceKind K);
}
