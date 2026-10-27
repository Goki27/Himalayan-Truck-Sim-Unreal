#include "UI/Core/HtsUiDevices.h"

#include <cmath>

namespace HtsUi::Devices
{
	namespace
	{
		/** Digits only, 1 .. 9999 (a device has at most 128 buttons; the cap keeps a hostile name from overflowing). */
		bool DevParseIndex(std::string_view S, int& Out)
		{
			if (S.empty() || S.size() > 4) return false;
			int V = 0;
			for (const char C : S)
			{
				if (C < '0' || C > '9') return false;
				V = V * 10 + (C - '0');
			}
			if (V < 1) return false;
			Out = V;
			return true;
		}
	}

	KeyParts ParseDeviceKey(std::string_view Key)
	{
		KeyParts Out;
		int N = 0;
		if (Key.rfind("Axis", 0) == 0 && DevParseIndex(Key.substr(4), N)) { Out.Kind = KeyKind::Axis; Out.Index = N; }
		else if (Key.rfind("Btn", 0) == 0 && DevParseIndex(Key.substr(3), N)) { Out.Kind = KeyKind::Button; Out.Index = N; }
		else if (Key.rfind("Hat", 0) == 0)
		{
			const size_t Us = Key.find('_');
			if (Us != std::string_view::npos && DevParseIndex(Key.substr(3, Us - 3), N) && DirectionTextKey(Key.substr(Us + 1)))
			{
				Out.Kind = KeyKind::Hat;
				Out.Index = N;
				Out.Direction = std::string(Key.substr(Us + 1));
			}
		}
		return Out;
	}

	const char* KindTextKey(KeyKind K)
	{
		switch (K)
		{
		case KeyKind::Axis: return "input.key.axis";
		case KeyKind::Button: return "input.key.button";
		case KeyKind::Hat: return "input.key.hat";
		default: return "";
		}
	}

	const char* DirectionTextKey(std::string_view Dir)
	{
		if (Dir == "Up") return "input.dir.up";
		if (Dir == "Down") return "input.dir.down";
		if (Dir == "Left") return "input.dir.left";
		if (Dir == "Right") return "input.dir.right";
		return nullptr;
	}

	std::string RoleTextKey(std::string_view RoleName)
	{
		for (const char* R : { "steer", "throttle", "brake", "clutch", "handbrake", "combined" })
			if (RoleName == R) return std::string("input.role.") + R;
		return std::string();
	}

	double LiveFraction(double Value, bool bBipolar)
	{
		if (std::isnan(Value)) return 0.0;
		const double F = bBipolar ? (Value + 1.0) * 0.5 : Value;
		return F < 0.0 ? 0.0 : (F > 1.0 ? 1.0 : F);
	}
}
