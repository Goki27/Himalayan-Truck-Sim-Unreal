#include "UI/Core/HtsUiFlow.h"

#include <algorithm>

namespace HtsUi
{
	bool ScreenUsesMenuInput(Screen S)
	{
		return S != Screen::Drive;
	}

	const char* ScreenName(Screen S)
	{
		switch (S)
		{
		case Screen::Boot: return "Boot";
		case Screen::MainMenu: return "MainMenu";
		case Screen::Settings: return "Settings";
		case Screen::Credits: return "Credits";
		case Screen::ProfileSelect: return "ProfileSelect";
		case Screen::ProfileCreate: return "ProfileCreate";
		case Screen::WorldMap: return "WorldMap";
		case Screen::Hub: return "Hub";
		case Screen::JobBoard: return "JobBoard";
		case Screen::Prep: return "Prep";
		case Screen::Garage: return "Garage";
		case Screen::Loading: return "Loading";
		case Screen::Drive: return "Drive";
		case Screen::Pause: return "Pause";
		case Screen::Delivery: return "Delivery";
		case Screen::Fuel: return "Fuel";
		default: return "?";
		}
	}

	const char* EventName(FlowEvent E)
	{
		switch (E)
		{
		case FlowEvent::BootDone: return "BootDone";
		case FlowEvent::Continue: return "Continue";
		case FlowEvent::NewCareer: return "NewCareer";
		case FlowEvent::LoadCareer: return "LoadCareer";
		case FlowEvent::OpenSettings: return "OpenSettings";
		case FlowEvent::OpenCredits: return "OpenCredits";
		case FlowEvent::Quit: return "Quit";
		case FlowEvent::Back: return "Back";
		case FlowEvent::ConfirmYes: return "ConfirmYes";
		case FlowEvent::ConfirmNo: return "ConfirmNo";
		case FlowEvent::ProfilePicked: return "ProfilePicked";
		case FlowEvent::ProfileDelete: return "ProfileDelete";
		case FlowEvent::ProfileConfirmed: return "ProfileConfirmed";
		case FlowEvent::StartChosen: return "StartChosen";
		case FlowEvent::OpenJobBoard: return "OpenJobBoard";
		case FlowEvent::OpenGarage: return "OpenGarage";
		case FlowEvent::OpenMap: return "OpenMap";
		case FlowEvent::JobAccepted: return "JobAccepted";
		case FlowEvent::TruckChosen: return "TruckChosen";
		case FlowEvent::StartDrive: return "StartDrive";
		case FlowEvent::FreeDrive: return "FreeDrive";
		case FlowEvent::LoadingDone: return "LoadingDone";
		case FlowEvent::PauseKey: return "PauseKey";
		case FlowEvent::Resume: return "Resume";
		case FlowEvent::RestartJob: return "RestartJob";
		case FlowEvent::AbandonJob: return "AbandonJob";
		case FlowEvent::ToMenu: return "ToMenu";
		case FlowEvent::Arrived: return "Arrived";
		case FlowEvent::JobFailed: return "JobFailed";
		case FlowEvent::DeliveryContinue: return "DeliveryContinue";
		case FlowEvent::OpenFuel: return "OpenFuel";
		case FlowEvent::DisplayChanged: return "DisplayChanged";
		default: return "?";
		}
	}

	const char* EffectName(Effect E)
	{
		switch (E)
		{
		case Effect::SaveCareer: return "SaveCareer";
		case Effect::SaveSettings: return "SaveSettings";
		case Effect::LoadCareer: return "LoadCareer";
		case Effect::CreateCareer: return "CreateCareer";
		case Effect::DeleteSlot: return "DeleteSlot";
		case Effect::DiscardDraft: return "DiscardDraft";
		case Effect::AcceptJob: return "AcceptJob";
		case Effect::UnacceptJob: return "UnacceptJob";
		case Effect::StartJob: return "StartJob";
		case Effect::DeliverJob: return "DeliverJob";
		case Effect::AbandonJob: return "AbandonJob";
		case Effect::RestartJob: return "RestartJob";
		case Effect::ReturnToDepot: return "ReturnToDepot";
		case Effect::PauseGame: return "PauseGame";
		case Effect::ResumeGame: return "ResumeGame";
		case Effect::InputMenu: return "InputMenu";
		case Effect::InputGame: return "InputGame";
		case Effect::ShowLoading: return "ShowLoading";
		case Effect::LoadMenuLevel: return "LoadMenuLevel";
		case Effect::QuitApp: return "QuitApp";
		case Effect::RevertDisplay: return "RevertDisplay";
		case Effect::KeepDisplay: return "KeepDisplay";
		case Effect::ReadyTruck: return "ReadyTruck";
		default: return "?";
		}
	}

	// ------------------------------------------------------------------------------------------------ helpers

	FlowResult Flow::Done(std::vector<Effect> Effects) const
	{
		FlowResult R;
		R.bHandled = true;
		R.Effects = std::move(Effects);
		return R;
	}

	FlowResult Flow::Refuse(const char* Key) const
	{
		FlowResult R;
		R.Refusal = Key;
		return R;
	}

	std::vector<Effect> Flow::InputEffect(Screen S) const
	{
		return { ScreenUsesMenuInput(S) ? Effect::InputMenu : Effect::InputGame };
	}

	FlowResult Flow::Push(Screen To, std::vector<Effect> Effects)
	{
		Stack.push_back(Cur);
		Cur = To;
		for (const Effect E : InputEffect(To)) Effects.push_back(E);
		return Done(std::move(Effects));
	}

	FlowResult Flow::Pop(std::vector<Effect> Effects)
	{
		if (Stack.empty()) return FlowResult();
		Cur = Stack.back();
		Stack.pop_back();
		for (const Effect E : InputEffect(Cur)) Effects.push_back(E);
		return Done(std::move(Effects));
	}

	FlowResult Flow::Replace(Screen To, std::vector<Effect> Effects)
	{
		Stack.clear();
		Cur = To;
		for (const Effect E : InputEffect(To)) Effects.push_back(E);
		return Done(std::move(Effects));
	}

	FlowResult Flow::GoLoading(Screen Then, std::vector<Effect> Effects)
	{
		Stack.clear();
		Target = Then;
		Cur = Screen::Loading;
		Effects.push_back(Effect::ShowLoading);
		Effects.push_back(Effect::InputMenu);
		return Done(std::move(Effects));
	}

	FlowResult Flow::AskModal(Modal M)
	{
		Mod = M;
		return Done({});
	}

	// ------------------------------------------------------------------------------------------------ the questions

	FlowResult Flow::AnswerModal(bool bYes, const FlowContext& C)
	{
		const Modal M = Mod;
		Mod = Modal::None;
		if (!bYes)
		{
			if (M == Modal::ConfirmDisplay) return Done({ Effect::RevertDisplay });
			return Done({});
		}
		switch (M)
		{
		case Modal::ConfirmQuit:
		{
			std::vector<Effect> E = { Effect::SaveSettings };
			if (C.bCareerCreated) E.push_back(Effect::SaveCareer);
			E.push_back(Effect::QuitApp);
			return Done(std::move(E));
		}
		case Modal::ConfirmDiscard:
			return Pop({ Effect::DiscardDraft });
		case Modal::ConfirmDelete:
			return Done({ Effect::DeleteSlot });
		case Modal::ConfirmAbandon:
		{
			bPaused = false;
			bFailed = true;
			Replace(Screen::Delivery, {});
			return Done({ Effect::AbandonJob, Effect::ResumeGame, Effect::InputMenu });
		}
		case Modal::ConfirmRestart:
		{
			bPaused = false;
			Replace(Screen::Drive, {});
			return Done({ Effect::RestartJob, Effect::ResumeGame, Effect::InputGame });
		}
		case Modal::ConfirmMenu:
		{
			std::vector<Effect> E = { Effect::SaveCareer };
			if (bPaused) E.push_back(Effect::ResumeGame);
			E.push_back(Effect::LoadMenuLevel);
			bPaused = false;
			Replace(Screen::MainMenu, {});
			E.push_back(Effect::InputMenu);
			return Done(std::move(E));
		}
		case Modal::ConfirmDisplay:
			return Done({ Effect::KeepDisplay });
		default:
			return FlowResult();
		}
	}

	// ------------------------------------------------------------------------------------------------ the screens

	FlowResult Flow::OnMainMenu(FlowEvent E, const FlowContext& C)
	{
		switch (E)
		{
		case FlowEvent::Continue:
			if (!C.bHasSave) return Refuse("menu.no_save");
			return GoLoading(Screen::Hub, { Effect::LoadCareer });
		case FlowEvent::NewCareer: return Push(Screen::ProfileCreate);
		case FlowEvent::LoadCareer:
			if (!C.bHasSave) return Refuse("menu.no_save");
			return Push(Screen::ProfileSelect);
		case FlowEvent::OpenSettings: return Push(Screen::Settings);
		case FlowEvent::OpenCredits: return Push(Screen::Credits);
		case FlowEvent::Quit: return AskModal(Modal::ConfirmQuit);
		default: return FlowResult();
		}
	}

	FlowResult Flow::OnProfile(FlowEvent E, const FlowContext& C)
	{
		if (Cur == Screen::ProfileSelect)
		{
			switch (E)
			{
			case FlowEvent::ProfilePicked:
				if (!C.bHasSave) return FlowResult();
				return GoLoading(Screen::Hub, { Effect::LoadCareer });
			case FlowEvent::ProfileDelete:
				if (!C.bHasSave) return FlowResult();
				return AskModal(Modal::ConfirmDelete);
			case FlowEvent::NewCareer: return Push(Screen::ProfileCreate);
			case FlowEvent::Back: return Pop();
			default: return FlowResult();
			}
		}
		switch (E)   // ProfileCreate
		{
		case FlowEvent::ProfileConfirmed:
			if (!C.bNameValid) return Refuse("profile.name_error");
			return Push(Screen::WorldMap);
		case FlowEvent::Back:
			if (C.bDraftDirty) return AskModal(Modal::ConfirmDiscard);
			return Pop();
		default: return FlowResult();
		}
	}

	FlowResult Flow::OnHub(FlowEvent E, const FlowContext& C)
	{
		switch (E)
		{
		case FlowEvent::OpenJobBoard: return Push(Screen::JobBoard);
		case FlowEvent::OpenGarage: return Push(Screen::Garage);
		case FlowEvent::OpenFuel: return Push(Screen::Fuel);   // the pump of the depot
		case FlowEvent::OpenMap: return Push(Screen::WorldMap);
		case FlowEvent::OpenSettings: return Push(Screen::Settings);
		case FlowEvent::StartDrive:
			if (!C.bJobAccepted) return Refuse("hub.no_job");
			if (!C.bTruckReady) return Refuse("prep.not_ready");
			return Replace(Screen::Drive, { Effect::StartJob, Effect::ReadyTruck });
		case FlowEvent::FreeDrive: return Replace(Screen::Drive, { Effect::ReadyTruck });
		case FlowEvent::Back: return AskModal(Modal::ConfirmMenu);
		default: return FlowResult();
		}
	}

	FlowResult Flow::OnDrive(FlowEvent E, const FlowContext&)
	{
		switch (E)
		{
		case FlowEvent::PauseKey:
			bPaused = true;
			Stack.push_back(Screen::Drive);
			Cur = Screen::Pause;
			return Done({ Effect::PauseGame, Effect::InputMenu });
		case FlowEvent::Arrived:
			bFailed = false;
			Replace(Screen::Delivery, {});
			return Done({ Effect::DeliverJob, Effect::SaveCareer, Effect::InputMenu });
		case FlowEvent::JobFailed:
			bFailed = true;
			Replace(Screen::Delivery, {});
			return Done({ Effect::AbandonJob, Effect::SaveCareer, Effect::InputMenu });
		case FlowEvent::OpenMap: return Push(Screen::WorldMap);
		case FlowEvent::OpenFuel: return Push(Screen::Fuel);   // stopped at a pump: the world keeps running, the truck stands
		default: return FlowResult();
		}
	}

	FlowResult Flow::OnPause(FlowEvent E, const FlowContext& C)
	{
		switch (E)
		{
		case FlowEvent::PauseKey:
		case FlowEvent::Resume:
		case FlowEvent::Back:
		{
			bPaused = false;
			Cur = Stack.empty() ? Screen::Drive : Stack.back();
			if (!Stack.empty()) Stack.pop_back();
			return Done({ Effect::ResumeGame, Effect::InputGame });
		}
		case FlowEvent::RestartJob: return AskModal(Modal::ConfirmRestart);
		case FlowEvent::AbandonJob:
			if (!C.bJobAccepted) return FlowResult();
			return AskModal(Modal::ConfirmAbandon);
		case FlowEvent::ToMenu: return AskModal(Modal::ConfirmMenu);
		case FlowEvent::Quit: return AskModal(Modal::ConfirmQuit);
		case FlowEvent::OpenSettings: return Push(Screen::Settings);
		case FlowEvent::OpenMap: return Push(Screen::WorldMap);
		default: return FlowResult();
		}
	}

	FlowResult Flow::Dispatch(FlowEvent E, const FlowContext& C)
	{
		if (Mod != Modal::None)
		{
			if (E == FlowEvent::ConfirmYes) return AnswerModal(true, C);
			if (E == FlowEvent::ConfirmNo || E == FlowEvent::Back) return AnswerModal(false, C);
			return FlowResult();   // behind a question nothing else works
		}
		if (E == FlowEvent::ConfirmYes || E == FlowEvent::ConfirmNo) return FlowResult();

		switch (Cur)
		{
		case Screen::Boot:
			if (E == FlowEvent::BootDone) return Replace(Screen::MainMenu);
			return FlowResult();
		case Screen::MainMenu: return OnMainMenu(E, C);
		case Screen::Settings:
			if (E == FlowEvent::Back) return Pop({ Effect::SaveSettings });
			if (E == FlowEvent::DisplayChanged) return AskModal(Modal::ConfirmDisplay);
			return FlowResult();
		case Screen::Credits:
			return E == FlowEvent::Back ? Pop() : FlowResult();
		case Screen::ProfileSelect:
		case Screen::ProfileCreate: return OnProfile(E, C);
		case Screen::WorldMap:
			if (E == FlowEvent::Back) return Pop();
			if (E == FlowEvent::StartChosen)
			{
				if (!C.bStartChosen) return Refuse("map.choose_first");
				if (C.bCareerCreated) return FlowResult();   // the map of a running career only looks
				return GoLoading(Screen::Hub, { Effect::CreateCareer });
			}
			return FlowResult();
		case Screen::Hub: return OnHub(E, C);
		case Screen::JobBoard:
			if (E == FlowEvent::Back) return Pop();
			if (E == FlowEvent::OpenGarage) { Cur = Screen::Garage; return Done(InputEffect(Cur)); }   // the top bar of the board: the screen is swapped, Back still lands at the depot
			if (E == FlowEvent::OpenMap) { Cur = Screen::WorldMap; return Done(InputEffect(Cur)); }
			if (E == FlowEvent::JobAccepted)
			{
				if (!C.bJobOffered) return FlowResult();
				return Push(Screen::Prep, { Effect::AcceptJob });
			}
			return FlowResult();
		case Screen::Prep:
			if (E == FlowEvent::Back) return Pop({ Effect::UnacceptJob });
			if (E == FlowEvent::TruckChosen) return Done({});
			if (E == FlowEvent::OpenFuel) return Push(Screen::Fuel);
			if (E == FlowEvent::StartDrive)
			{
				if (!C.bTruckReady) return Refuse("prep.not_ready");
				return Replace(Screen::Drive, { Effect::StartJob, Effect::ReadyTruck });
			}
			return FlowResult();
		case Screen::Garage:
			if (E == FlowEvent::Back) return Pop();
			if (E == FlowEvent::TruckChosen) return Done({ Effect::SaveCareer });
			return FlowResult();
		case Screen::Loading:
			if (E == FlowEvent::LoadingDone)
			{
				const Screen To = Target;
				bPaused = false;
				Replace(To, {});
				return Done(InputEffect(To));
			}
			return FlowResult();
		case Screen::Fuel:
			return E == FlowEvent::Back ? Pop() : FlowResult();
		case Screen::Drive: return OnDrive(E, C);
		case Screen::Pause: return OnPause(E, C);
		case Screen::Delivery:
			if (E == FlowEvent::DeliveryContinue)
			{
				bPaused = false;
				Replace(Screen::Hub, {});
				return Done({ Effect::SaveCareer, Effect::ReturnToDepot, Effect::InputMenu });
			}
			return FlowResult();
		default: return FlowResult();
		}
	}
}
