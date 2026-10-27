// The truck's control table (Vehicle/Core/HtsVehControls.h) as the rebinding screen sees it: stable action names (they are saved in the settings file, so they never change) and the defaults as strings.
// Read only: the table belongs to the driving code. An action that has no name here gets "action_<number>" and the test Bindings_TheRealControlTableIsCovered says so.
#pragma once

#include <string>
#include <vector>

#include "UI/Core/HtsUiSettings.h"
#include "Vehicle/Core/HtsVehControls.h"

namespace HtsUi
{
	inline const char* VehActionName(HtsVeh::Action A)
	{
		using HtsVeh::Action;
		switch (A)
		{
		case Action::Throttle: return "Throttle";
		case Action::Brake: return "Brake";
		case Action::SteerLeft: return "SteerLeft";
		case Action::SteerRight: return "SteerRight";
		case Action::ParkingBrake: return "ParkingBrake";
		case Action::ReverseToggle: return "ReverseToggle";
		case Action::GearboxMode: return "GearboxMode";
		case Action::ShiftUp: return "ShiftUp";
		case Action::ShiftDown: return "ShiftDown";
		case Action::Clutch: return "Clutch";
		case Action::ExhaustBrake: return "ExhaustBrake";
		case Action::DiffLock: return "DiffLock";
		case Action::Horn: return "Horn";
		case Action::Ignition: return "Ignition";
		case Action::RangeToggle: return "RangeToggle";
		case Action::RangeHigh: return "RangeHigh";
		case Action::RangeLow: return "RangeLow";
		case Action::CameraToggle: return "CameraToggle";
		case Action::LookBack: return "LookBack";
		case Action::Look: return "Look";
		case Action::View1: return "View1";
		case Action::View2: return "View2";
		case Action::View3: return "View3";
		case Action::View4: return "View4";
		case Action::View5: return "View5";
		case Action::View6: return "View6";
		case Action::View7: return "View7";
		case Action::MiniMap: return "MiniMap";
		case Action::ResetUpright: return "ResetUpright";
		case Action::WorldMap: return "WorldMap";
		case Action::Pause: return "Pause";
		case Action::Headlights: return "Headlights";
		case Action::HighBeam: return "HighBeam";
		case Action::IndicatorLeft: return "IndicatorLeft";
		case Action::IndicatorRight: return "IndicatorRight";
		case Action::Hazards: return "Hazards";
		case Action::Wipers: return "Wipers";
		case Action::PauseResume: return "PauseResume";
		case Action::PauseRestart: return "PauseRestart";
		case Action::PauseQuit: return "PauseQuit";
		default: return nullptr;
		}
	}

	/** "ReverseToggle" -> "action.reverse_toggle": the key of the text that names a control in Data/Ui/strings.json. */
	inline std::string ActionStringKey(const std::string& Action)
	{
		std::string Out = "action.";
		for (size_t I = 0; I < Action.size(); ++I)
		{
			const char C = Action[I];
			if (C >= 'A' && C <= 'Z')
			{
				if (I > 0) Out += '_';
				Out += static_cast<char>(C - 'A' + 'a');
			}
			else Out += C;
		}
		return Out;
	}

	inline std::vector<BindingDefault> ToBindingDefaults(const std::vector<HtsVeh::Binding>& Table)
	{
		std::vector<BindingDefault> Out;
		Out.reserve(Table.size());
		for (const HtsVeh::Binding& B : Table)
		{
			BindingDefault D;
			const char* Name = VehActionName(B.Id);
			D.Action = Name ? std::string(Name) : "action_" + std::to_string(static_cast<int>(B.Id));
			D.Group = B.Group ? B.Group : "";
			D.Key1 = B.Key1 ? B.Key1 : "";
			D.Key2 = B.Key2 ? B.Key2 : "";
			D.Pad = B.Pad ? B.Pad : "";
			D.PadContext = B.PadContext ? B.PadContext : "";
			Out.push_back(D);
		}
		return Out;
	}
}
