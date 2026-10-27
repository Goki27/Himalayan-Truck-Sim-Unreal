#include "HtsTest.h"

#include <algorithm>
#include <cstring>

namespace
{
	bool Matches(const char* Name, const std::vector<std::string>& Filters)
	{
		if (Filters.empty()) return true;
		for (const std::string& F : Filters)
			if (std::strstr(Name, F.c_str()) != nullptr) return true;
		return false;
	}
}

int main(int Argc, char** Argv)
{
	std::setvbuf(stdout, nullptr, _IONBF, 0); // a crash must not eat the lines before it
	std::vector<std::string> Filters;
	bool bList = false;

	for (int I = 1; I < Argc; ++I)
	{
		const std::string A = Argv[I];
		auto Next = [&]() -> std::string { return I + 1 < Argc ? std::string(Argv[++I]) : std::string(); };
		if (A == "--filter") Filters.push_back(Next());
		else if (A == "--list") bList = true;
		else if (A == "--seed") HtsTest::G.Seed = std::strtoull(Next().c_str(), nullptr, 10);
		else if (A == "--scale") HtsTest::G.Scale = std::max(1, std::atoi(Next().c_str()));
		else if (A == "--data") HtsTest::G.DataDir = Next();
		else if (A == "--verbose") HtsTest::G.bVerbose = true;
		else if (A == "--update-golden") HtsTest::G.bUpdateGolden = true;
		else if (A == "--set")
		{
			const std::string KV = Next();
			const size_t Eq = KV.find('=');
			if (Eq != std::string::npos) HtsTest::G.Settings[KV.substr(0, Eq)] = KV.substr(Eq + 1);
		}
		else
		{
			std::printf("unknown argument %s\n", A.c_str());
			return 2;
		}
	}

	std::vector<HtsTest::Case> Cases = HtsTest::Registry();
	std::sort(Cases.begin(), Cases.end(), [](const HtsTest::Case& L, const HtsTest::Case& R) { return std::strcmp(L.Name, R.Name) < 0; });

	if (bList)
	{
		for (const HtsTest::Case& C : Cases) std::printf("%s\n", C.Name);
		return 0;
	}

	const auto T0 = std::chrono::steady_clock::now();
	int Run = 0, Failed = 0;
	std::vector<std::string> FailedNames;

	for (const HtsTest::Case& C : Cases)
	{
		if (!Matches(C.Name, Filters)) continue;
		HtsTest::G.CurrentTest = C.Name;
		HtsTest::G.PrintedForTest = 0;
		const int Before = HtsTest::G.Failures;
		const auto S0 = std::chrono::steady_clock::now();
		try
		{
			C.Fn();
		}
		catch (const HtsTest::Abort&)
		{
		}
		catch (const std::exception& E)
		{
			HtsTest::Report(C.File, 0, std::string("exception: ") + E.what());
		}
		catch (...)
		{
			HtsTest::Report(C.File, 0, "unknown exception");
		}
		const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - S0).count();
		++Run;
		const bool bOk = HtsTest::G.Failures == Before;
		if (!bOk)
		{
			++Failed;
			FailedNames.push_back(C.Name);
		}
		if (!bOk || HtsTest::G.bVerbose || Ms > 500.0) std::printf("  %s %-52s %8.1f ms\n", bOk ? "ok  " : "FAIL", C.Name, Ms);
	}

	const double Sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();
	std::printf("%d tests, %d passed, %d failed, %d checks, %.2f s (seed %llu, scale %d)\n", Run, Run - Failed, Failed,
		HtsTest::G.Checks, Sec, static_cast<unsigned long long>(HtsTest::G.Seed), HtsTest::G.Scale);
	for (const std::string& N : FailedNames) std::printf("  failed: %s\n", N.c_str());
	return Failed == 0 ? 0 : 1;
}
