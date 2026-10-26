#include "UI/Core/HtsUiNotify.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace HtsUi
{
	// ------------------------------------------------------------------------------------------------ Notifier

	Notifier::Notifier(int MaxVisibleNotes, int MaxQueued, int MaxHistory)
		: MaxVisible(std::max(1, MaxVisibleNotes)), MaxActive(std::max(MaxVisibleNotes, MaxQueued)), MaxPast(std::max(0, MaxHistory))
	{
	}

	std::string Notifier::DedupeOf(const NoteSpec& S) const
	{
		if (!S.DedupeKey.empty()) return S.DedupeKey;
		std::string K = S.Key;
		for (const std::string& A : S.Args) { K += '\x1f'; K += A; }
		return K;
	}

	void Notifier::Retire(size_t Index)
	{
		Note N = std::move(Active[Index]);
		Active.erase(Active.begin() + static_cast<std::ptrdiff_t>(Index));
		if (N.Spec.Cooldown > 0.0)
		{
			Ended.push_back({ DedupeOf(N.Spec), Clock + N.Spec.Cooldown });
			if (Ended.size() > 200) Ended.erase(Ended.begin(), Ended.begin() + 100);
		}
		if (MaxPast > 0)
		{
			Past.push_back(std::move(N));
			while (static_cast<int>(Past.size()) > MaxPast) Past.pop_front();
		}
	}

	int Notifier::Post(const NoteSpec& In)
	{
		if (In.Key.empty()) return 0;
		NoteSpec Spec = In;
		const double D = std::isfinite(Spec.Duration) ? Spec.Duration : 4.0;
		Spec.Duration = std::clamp(D, 0.5, 30.0);
		const std::string Dedupe = DedupeOf(Spec);

		for (Note& N : Active)
			if (DedupeOf(N.Spec) == Dedupe)
			{
				++N.Count;
				N.Age = 0.0;
				N.Spec.Priority = std::max(N.Spec.Priority, Spec.Priority);
				return N.Id;
			}
		for (const auto& E : Ended)
			if (E.first == Dedupe && E.second > Clock) return 0;

		if (static_cast<int>(Active.size()) >= MaxActive)
		{
			// the queue is full: the least important note that is not sticky makes room (among equals the newest, it has been seen the least); if every one is more important the new one is dropped
			int Victim = -1;
			for (size_t I = 0; I < Active.size(); ++I)
			{
				if (Active[I].Spec.bSticky) continue;
				if (Victim < 0 || Active[I].Spec.Priority <= Active[static_cast<size_t>(Victim)].Spec.Priority) Victim = static_cast<int>(I);
			}
			if (Victim < 0 || Active[static_cast<size_t>(Victim)].Spec.Priority > Spec.Priority) return 0;
			Active.erase(Active.begin() + Victim);
		}
		Note N;
		N.Id = NextId++;
		N.Spec = std::move(Spec);
		Active.push_back(std::move(N));
		return Active.back().Id;
	}

	void Notifier::Dismiss(int Id)
	{
		for (size_t I = 0; I < Active.size(); ++I)
			if (Active[I].Id == Id) { Retire(I); return; }
	}

	void Notifier::Clear()
	{
		Active.clear();
	}

	std::vector<const Note*> Notifier::Visible() const
	{
		std::vector<const Note*> All;
		All.reserve(Active.size());
		for (const Note& N : Active) All.push_back(&N);
		std::stable_sort(All.begin(), All.end(), [](const Note* A, const Note* B) { return A->Spec.Priority > B->Spec.Priority; });   // equal priority keeps the order of arrival
		if (static_cast<int>(All.size()) > MaxVisible) All.resize(static_cast<size_t>(MaxVisible));
		return All;
	}

	void Notifier::Update(double Dt)
	{
		if (!std::isfinite(Dt) || Dt <= 0.0) return;
		Clock += Dt;
		for (const Note* P : Visible())
		{
			Note* N = const_cast<Note*>(P);   // the visible list points into Active
			if (!N->Spec.bSticky) N->Age += Dt;
		}
		for (size_t I = Active.size(); I-- > 0;)
			if (!Active[I].Spec.bSticky && Active[I].Age >= Active[I].Spec.Duration) Retire(I);
		Ended.erase(std::remove_if(Ended.begin(), Ended.end(), [this](const std::pair<std::string, double>& E) { return E.second <= Clock; }), Ended.end());
	}

	// ------------------------------------------------------------------------------------------------ LoadingModel

	void LoadingModel::Begin(const std::vector<LoadStageDef>& Defs, double MinShowSeconds, bool bWait)
	{
		Stages.clear();
		double Sum = 0.0;
		for (const LoadStageDef& D : Defs)
		{
			Stage S;
			S.Def = D;
			if (!std::isfinite(S.Def.Weight) || S.Def.Weight < 0.0) S.Def.Weight = 0.0;
			Sum += S.Def.Weight;
			Stages.push_back(S);
		}
		if (Sum <= 0.0) for (Stage& S : Stages) S.Def.Weight = 1.0;   // no usable weights: every stage counts the same
		Elapsed = 0.0;
		MinShow = std::isfinite(MinShowSeconds) ? std::max(0.0, MinShowSeconds) : 0.0;
		bWaitForKey = bWait;
		bKey = false;
		bFailed = false;
		Reason.clear();
		HighWater = 0.0;
	}

	void LoadingModel::SetStageProgress(int Index, double Progress)
	{
		if (Index < 0 || Index >= static_cast<int>(Stages.size()) || !std::isfinite(Progress)) return;
		Stage& S = Stages[static_cast<size_t>(Index)];
		S.Value = std::max(S.Value, std::clamp(Progress, 0.0, 1.0));
	}

	void LoadingModel::Fail(const std::string& Why)
	{
		bFailed = true;
		Reason = Why;
	}

	void LoadingModel::Tick(double Dt)
	{
		if (std::isfinite(Dt) && Dt > 0.0)
		{
			Elapsed += Dt;
			TipClock += Dt;
		}
		if (Tips.empty()) { TipClock = 0.0; return; }
		int Guard = 0;
		while (TipClock >= TipEvery && Guard++ < 1000)
		{
			TipClock -= TipEvery;
			if (++TipIndex >= Order.size()) ShuffleTips();
		}
		if (TipClock >= TipEvery) TipClock = 0.0;
	}

	void LoadingModel::PressKey()
	{
		if (IsComplete() && !bFailed) bKey = true;
	}

	double LoadingModel::Progress() const
	{
		if (Stages.empty()) return 1.0;
		double Sum = 0.0, Done = 0.0;
		for (const Stage& S : Stages) { Sum += S.Def.Weight; Done += S.Def.Weight * S.Value; }
		const double P = Sum > 0.0 ? Done / Sum : 0.0;
		const_cast<LoadingModel*>(this)->HighWater = std::max(HighWater, P);   // a progress bar that never goes back
		return HighWater;
	}

	int LoadingModel::CurrentStage() const
	{
		for (size_t I = 0; I < Stages.size(); ++I) if (Stages[I].Value < 1.0) return static_cast<int>(I);
		return -1;
	}

	const std::string& LoadingModel::CurrentStageKey() const
	{
		static const std::string Empty;
		const int I = CurrentStage();
		return I < 0 ? Empty : Stages[static_cast<size_t>(I)].Def.Key;
	}

	bool LoadingModel::IsComplete() const
	{
		return CurrentStage() < 0;
	}

	bool LoadingModel::CanClose() const
	{
		return !bFailed && IsComplete() && Elapsed >= MinShow && (!bWaitForKey || bKey);
	}

	void LoadingModel::SetTips(const std::vector<std::string>& TipKeys, unsigned Seed, double EverySeconds)
	{
		Tips = TipKeys;
		TipSeed = Seed;
		TipEvery = std::isfinite(EverySeconds) ? std::max(1.0, EverySeconds) : 8.0;
		TipClock = 0.0;
		TipIndex = 0;
		Order.clear();
		if (!Tips.empty()) ShuffleTips();
	}

	void LoadingModel::ShuffleTips()
	{
		const size_t N = Tips.size();
		const size_t Last = Order.empty() ? N : Order.back();   // the tip that was shown last must not start the next round
		Order.resize(N);
		for (size_t I = 0; I < N; ++I) Order[I] = I;
		std::mt19937 Rng(TipSeed);
		TipSeed = TipSeed * 1664525u + 1013904223u;             // another order each round, the same sequence for the same seed
		for (size_t I = N; I > 1; --I) std::swap(Order[I - 1], Order[Rng() % I]);
		if (N > 1 && Order.front() == Last) std::swap(Order.front(), Order.back());
		TipIndex = 0;
	}

	const std::string& LoadingModel::CurrentTip() const
	{
		static const std::string Empty;
		if (Tips.empty() || Order.empty()) return Empty;
		return Tips[Order[std::min(TipIndex, Order.size() - 1)]];
	}
}
