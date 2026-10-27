#pragma once

// Tiny test framework for the world map core (copied from the vehicle core tests, which copied it from the traffic core tests): no dependencies, one header. A test is a function registered with HTS_TEST;
// HTS_CHECK* record a failure and go on, HTS_REQUIRE records it and stops that test. The runner (TestMain.cpp) takes
// --filter, --list, --seed, --scale (multiplies the randomised runs), --data (folder of test files), --verbose.

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace HtsTest
{
	struct Case
	{
		const char* Name;
		const char* File;
		void (*Fn)();
	};

	inline std::vector<Case>& Registry()
	{
		static std::vector<Case> Cases;
		return Cases;
	}

	struct Registrar
	{
		Registrar(const char* Name, const char* File, void (*Fn)()) { Registry().push_back(Case{ Name, File, Fn }); }
	};

	/** Thrown by HTS_REQUIRE to end the running test after the failure has been recorded. */
	struct Abort
	{
	};

	struct State
	{
		int Checks = 0;
		int Failures = 0;
		int Scale = 1;
		uint64_t Seed = 20261021;
		bool bVerbose = false;
		bool bUpdateGolden = false; // rewrite the golden files in the data folder instead of comparing against them
		std::string DataDir;
		std::map<std::string, std::string> Settings; // --set key=value, read by the debugging tests
		const char* CurrentTest = "";
		int PrintedForTest = 0;
	};

	inline State G;

	inline void Report(const char* File, int Line, const std::string& Message)
	{
		++G.Failures;
		if (G.PrintedForTest < 12)
		{
			std::printf("    FAIL %s(%d): %s\n", File, Line, Message.c_str());
			if (++G.PrintedForTest == 12) std::printf("    ... further failures of this test are counted but not printed\n");
		}
	}

	template <class T>
	std::string Show(const T& V)
	{
		std::ostringstream S;
		S.precision(12);
		S << V;
		return S.str();
	}
	inline std::string Show(const std::string& V) { return "\"" + V + "\""; }
	inline std::string Show(const char* V) { return std::string("\"") + V + "\""; }
	inline std::string Show(bool V) { return V ? "true" : "false"; }

	template <class A, class B>
	bool Equal(const A& X, const B& Y, const char* File, int Line, const char* ExprX, const char* ExprY)
	{
		++G.Checks;
		if (X == Y) return true;
		Report(File, Line, std::string(ExprX) + " == " + ExprY + "  (" + Show(X) + " vs " + Show(Y) + ")");
		return false;
	}

	inline bool Near(double X, double Y, double Eps, const char* File, int Line, const char* ExprX, const char* ExprY)
	{
		++G.Checks;
		if (std::fabs(X - Y) <= Eps) return true;
		Report(File, Line, std::string(ExprX) + " ~= " + ExprY + " within " + Show(Eps) + "  (" + Show(X) + " vs " + Show(Y) + ")");
		return false;
	}

	/** A value given with --set key=value, or the default. */
	inline std::string Setting(const std::string& Key, const std::string& Default = std::string())
	{
		const auto It = G.Settings.find(Key);
		return It != G.Settings.end() ? It->second : Default;
	}

	inline bool WriteDataFile(const std::string& Name, const std::string& Text)
	{
		const std::string Path = G.DataDir + "/" + Name;
		std::FILE* F = std::fopen(Path.c_str(), "wb");
		if (!F) return false;
		const size_t N = std::fwrite(Text.data(), 1, Text.size(), F);
		std::fclose(F);
		return N == Text.size();
	}

	inline std::string ReadDataFile(const std::string& Name)
	{
		const std::string Path = G.DataDir + "/" + Name;
		std::FILE* F = std::fopen(Path.c_str(), "rb");
		if (!F) return std::string();
		std::string Text;
		char Buf[65536];
		size_t N;
		while ((N = std::fread(Buf, 1, sizeof(Buf), F)) > 0) Text.append(Buf, N);
		std::fclose(F);
		return Text;
	}
}

#define HTS_TEST(Name) \
	static void Name(); \
	static HtsTest::Registrar Registrar_##Name(#Name, __FILE__, &Name); \
	static void Name()

#define HTS_CHECK(Cond) \
	do { ++HtsTest::G.Checks; if (!(Cond)) HtsTest::Report(__FILE__, __LINE__, "check failed: " #Cond); } while (false)

#define HTS_CHECK_MSG(Cond, Msg) \
	do { ++HtsTest::G.Checks; if (!(Cond)) HtsTest::Report(__FILE__, __LINE__, std::string("check failed: " #Cond "  ") + (Msg)); } while (false)

#define HTS_REQUIRE(Cond) \
	do { ++HtsTest::G.Checks; if (!(Cond)) { HtsTest::Report(__FILE__, __LINE__, "required: " #Cond); throw HtsTest::Abort(); } } while (false)

#define HTS_CHECK_EQ(X, Y) HtsTest::Equal((X), (Y), __FILE__, __LINE__, #X, #Y)
#define HTS_CHECK_NEAR(X, Y, Eps) HtsTest::Near((X), (Y), (Eps), __FILE__, __LINE__, #X, #Y)
#define HTS_FAIL(Msg) HtsTest::Report(__FILE__, __LINE__, std::string("fail: ") + (Msg))
