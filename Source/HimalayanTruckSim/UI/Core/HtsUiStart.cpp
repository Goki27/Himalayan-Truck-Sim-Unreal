#include "UI/Core/HtsUiStart.h"

#include <string>

#include "World/Core/HtsWorldJson.h"

namespace HtsUi
{
	bool ShouldStartFrontEnd(bool bCvarOn, bool bDirectDriveSwitch, std::string_view DriveArgsJson)
	{
		bool bScripted = false;
		if (!DriveArgsJson.empty())
		{
			HtsWorld::Json Root;
			std::string Error;
			if (HtsWorld::ParseJson(DriveArgsJson, Root, Error) && Root.IsObject())
			{
				if (const HtsWorld::Json* Explicit = Root.Find("front_end"))
				{
					if (Explicit->IsBool()) return Explicit->bValue;
				}
				for (const char* Key : { "script", "route", "keys" })
				{
					const HtsWorld::Json* V = Root.Find(Key);
					if (V && ((V->IsArray() && V->Size() > 0) || (V->IsObject() && V->Size() > 0) || (V->IsString() && !V->Text.empty()))) bScripted = true;
				}
			}
		}
		if (bDirectDriveSwitch || !bCvarOn) return false;
		return !bScripted;
	}
}
