// Device slots and the names of their keys. Every USB controller that is not an XInput pad gets a slot (0..3) and its controls appear as engine keys: HtsDev0_Axis1, HtsDev0_Btn12, HtsDev0_Hat1_Up.
// A device keeps its slot while it is unplugged (a wheel plugged back in is the same Device 1 again), so a binding saved against "HtsDev0_Axis1" stays valid.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace HtsInp
{
	constexpr int MaxSlots = 4;
	constexpr int MaxAxes = 8;       // X Y Z Rx Ry Rz and two sliders
	constexpr int MaxButtons = 128;
	constexpr int MaxHats = 4;

	/** "046d:c24f#0": vendor, product (lower case hex, 4 digits) and which of several identical devices. */
	std::string DeviceId(unsigned Vendor, unsigned Product, int Instance);
	bool ParseDeviceId(std::string_view Id, unsigned& Vendor, unsigned& Product, int& Instance);

	/** The names count from 1 for the player (HtsDev0_Axis1 is the first axis of the first device); the arguments are 0-based. */
	std::string AxisKey(int Slot, int Axis);
	std::string ButtonKey(int Slot, int Button);
	std::string HatKey(int Slot, int Hat, int Direction);       // Direction 0 up, 1 right, 2 down, 3 left

	struct ParsedKey
	{
		int Slot = -1;
		char Kind = 0;       // 'A' axis, 'B' button, 'H' hat
		int Index = 0;       // 0-based
		int Direction = 0;
	};
	/** False for anything that is not a key of this scheme or is out of range. */
	bool ParseKey(std::string_view Name, ParsedKey& Out);

	class SlotTable
	{
	public:
		/** The slot of a device: its old one, else the first free one; -1 when all MaxSlots are taken by other devices or the id is empty. */
		int Assign(const std::string& Id);
		int Find(const std::string& Id) const;
		const std::string& IdOf(int Slot) const;
		/** Restores the saved table (hostile input: duplicates, empty names and an over-long list are dropped). */
		void Set(const std::vector<std::string>& Ids);
		const std::vector<std::string>& Ids() const { return Slots; }

	private:
		std::vector<std::string> Slots = std::vector<std::string>(MaxSlots);
	};
}

namespace HtsInp
{
	/** A DirectInput hat (point-of-view) value in hundredths of a degree (0 = up, 9000 = right, -1 or anything outside 0 .. 35999 = centred) to the four direction keys; a diagonal sets two. */
	void HatToDirections(int Centidegrees, bool Out[4]);
}
