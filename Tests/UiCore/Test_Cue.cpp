#include "HtsTest.h"

#include <string>
#include <vector>

#include "UI/Core/HtsUiCue.h"

using namespace HtsUi;

HTS_TEST(Cue_EveryCueHasAName)
{
	for (int I = 0; I < static_cast<int>(Cue::Count); ++I)
		HTS_CHECK(std::string(CueName(static_cast<Cue>(I))) != "?");
	HTS_CHECK(std::string(CueName(Cue::Count)) == "?");
}

HTS_TEST(Cue_ASinkGetsTheCuesInOrderAndNoSinkIsFine)
{
	SetCueSink(nullptr);
	EmitCue(Cue::Confirmed);                       // nobody listens: nothing happens
	std::vector<Cue> Got;
	SetCueSink([&Got](Cue C) { Got.push_back(C); });
	EmitCue(Cue::FocusMoved);
	EmitCue(Cue::Back);
	HTS_CHECK(Got.size() == 2 && Got[0] == Cue::FocusMoved && Got[1] == Cue::Back);
	SetCueSink(nullptr);
	EmitCue(Cue::Refused);
	HTS_CHECK(Got.size() == 2);                    // a removed sink gets nothing
}

HTS_TEST(Cue_ASecondSinkReplacesTheFirst)
{
	int A = 0, B = 0;
	SetCueSink([&A](Cue) { ++A; });
	SetCueSink([&B](Cue) { ++B; });
	EmitCue(Cue::ScreenShown);
	HTS_CHECK(A == 0 && B == 1);
	SetCueSink(nullptr);
}
