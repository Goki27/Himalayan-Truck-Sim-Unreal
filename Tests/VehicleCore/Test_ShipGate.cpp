// No debug door in a shipped build (Docs/SECURITY_POLICY.md, item 4): every place of the runtime code that reads a test argument (the drive arguments file, the traffic test file,
// -HtsDirectDrive, -HtsLang, any command line), names the studio's scratch folder or holds a studio path must sit inside a block that a Shipping build does not compile:
// #if !UE_BUILD_SHIPPING (also the #else part of #if UE_BUILD_SHIPPING), #if WITH_DEV_AUTOMATION_TESTS, #if WITH_EDITOR. The test reads the source text (no Unreal, no compiler) and reports file:line.
// The packaged folder itself is checked by Tools/ship/ship_audit.sh. Plain C++.
#include "HtsTest.h"

#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace
{
	struct GateSite { std::string File; int Line = 0; std::string Token; bool bGuarded = false; };

	/** What a shipped game must never carry outside a guard (matched in code and in string literals, not in comments). */
	const std::vector<std::string>& GateTokens()
	{
		static const std::vector<std::string> T = { "ue_drive_args", "traffic_test_args", "HtsDirectDrive", "HtsLang", "claude_temp", "HimalayanTruckSim_UE", "FCommandLine::Get", "FParse::", "GetEnvironmentVariable", "dev_spots", "HtsDevSpot", "HtsDevMenu" };
		return T;
	}

	/** +1: the branch after #if is compiled only outside Shipping; -1: only the #else branch is; 0: no statement about it. */
	int GuardKind(std::string Expr)
	{
		std::string E;
		for (const char C : Expr) if (!std::isspace(static_cast<unsigned char>(C))) E += C;
		if (E.find("||") != std::string::npos) return 0;
		if (E.find("!UE_BUILD_SHIPPING") != std::string::npos) return +1;
		if (E == "UE_BUILD_SHIPPING" || E == "UE_BUILD_SHIPPING==1") return -1;
		for (const char* Name : { "WITH_DEV_AUTOMATION_TESTS", "WITH_EDITOR", "WITH_EDITORONLY_DATA" })
		{
			const size_t At = E.find(Name);
			if (At == std::string::npos) continue;
			return At > 0 && E[At - 1] == '!' ? -1 : +1;
		}
		return 0;
	}

	/** The code of one line: comments out, string literals kept. bInBlock carries a block comment over lines. */
	std::string CodeOf(const std::string& Line, bool& bInBlock)
	{
		std::string Out;
		bool bString = false;
		for (size_t I = 0; I < Line.size(); ++I)
		{
			const char C = Line[I];
			const char N = I + 1 < Line.size() ? Line[I + 1] : '\0';
			if (bInBlock) { if (C == '*' && N == '/') { bInBlock = false; ++I; } continue; }
			if (bString)
			{
				Out += C;
				if (C == '\\' && N) { Out += N; ++I; }
				else if (C == '"') bString = false;
				continue;
			}
			if (C == '/' && N == '/') break;
			if (C == '/' && N == '*') { bInBlock = true; ++I; continue; }
			if (C == '"') bString = true;
			Out += C;
		}
		return Out;
	}

	/** Every site of a gate token in the text, with its line and whether a shipping-free block holds it. */
	std::vector<GateSite> FindSites(const std::string& File, const std::string& Text)
	{
		struct Open { int Kind = 0; bool bElse = false; };
		std::vector<Open> Stack;
		std::vector<GateSite> Out;
		std::istringstream In(Text);
		std::string Line;
		bool bInBlock = false;
		int N = 0;
		while (std::getline(In, Line))
		{
			++N;
			const std::string Code = CodeOf(Line, bInBlock);
			size_t A = 0;
			while (A < Code.size() && std::isspace(static_cast<unsigned char>(Code[A]))) ++A;
			if (A < Code.size() && Code[A] == '#')
			{
				size_t B = A + 1;
				while (B < Code.size() && std::isspace(static_cast<unsigned char>(Code[B]))) ++B;
				size_t E = B;
				while (E < Code.size() && std::isalpha(static_cast<unsigned char>(Code[E]))) ++E;
				const std::string Word = Code.substr(B, E - B);
				const std::string Rest = Code.substr(E);
				if (Word == "if") Stack.push_back({ GuardKind(Rest), false });
				else if (Word == "ifdef" || Word == "ifndef") Stack.push_back({ 0, false });
				else if (Word == "elif") { if (!Stack.empty()) Stack.back() = { 0, false }; }
				else if (Word == "else") { if (!Stack.empty()) Stack.back().bElse = true; }
				else if (Word == "endif") { if (!Stack.empty()) Stack.pop_back(); }
				continue;
			}
			bool bGuarded = false;
			for (const Open& O : Stack) if (O.bElse ? O.Kind == -1 : O.Kind == +1) bGuarded = true;
			for (const std::string& T : GateTokens())
				if (Code.find(T) != std::string::npos) Out.push_back({ File, N, T, bGuarded });
		}
		return Out;
	}

	std::string ShipRepo(const char* Relative)
	{
		std::string P = __FILE__;
		for (char& C : P) if (C == '\\') C = '/';
		const size_t I = P.rfind("/Tests/VehicleCore/");
		return I == std::string::npos ? std::string() : P.substr(0, I) + "/" + Relative;
	}

	bool Unguarded(const std::vector<GateSite>& S) { for (const GateSite& G : S) if (!G.bGuarded) return true; return false; }
}

HTS_TEST(ShipGate_Guard_Rules)
{
	auto Bad = [](const char* Text) { return Unguarded(FindSites("t", Text)); };
	auto Count = [](const char* Text) { return FindSites("t", Text).size(); };
	HTS_CHECK(Bad("Load(TEXT(\"Data/Generated/ue_drive_args.json\"));"));
	HTS_CHECK(!Bad("#if !UE_BUILD_SHIPPING\nLoad(TEXT(\"ue_drive_args.json\"));\n#endif"));
	HTS_CHECK(!Bad("#if !UE_BUILD_SHIPPING\n#if X\nLoad(TEXT(\"ue_drive_args.json\"));\n#endif\n#endif"));            // nested
	HTS_CHECK(Bad("#if !UE_BUILD_SHIPPING\nint A;\n#endif\nLoad(TEXT(\"ue_drive_args.json\"));"));                   // after the block
	HTS_CHECK(Bad("#if !UE_BUILD_SHIPPING\nint A;\n#else\nLoad(TEXT(\"ue_drive_args.json\"));\n#endif"));            // the shipping branch
	HTS_CHECK(!Bad("#if UE_BUILD_SHIPPING\nint A;\n#else\nLoad(TEXT(\"ue_drive_args.json\"));\n#endif"));            // the non-shipping branch
	HTS_CHECK(!Bad("#if WITH_DEV_AUTOMATION_TESTS\nconst TCHAR* P = TEXT(\"claude_temp/out\");\n#endif"));
	HTS_CHECK(!Bad("#if WITH_EDITOR\nFCommandLine::Get();\n#endif"));
	HTS_CHECK(Bad("#if !WITH_EDITOR\nFCommandLine::Get();\n#endif"));
	HTS_CHECK(!Bad("#if !UE_BUILD_SHIPPING && WITH_X\nFCommandLine::Get();\n#endif"));
	HTS_CHECK(Bad("#if !UE_BUILD_SHIPPING || WITH_X\nFCommandLine::Get();\n#endif"));                                // might be on in Shipping
	HTS_CHECK(Bad("#if !UE_BUILD_SHIPPING\nint A;\n#elif WITH_X\nFCommandLine::Get();\n#endif"));                    // an #elif branch says nothing
	HTS_CHECK(Bad("#if SOMETHING\nFCommandLine::Get();\n#endif"));
	HTS_CHECK(Bad("#ifdef FOO\nFCommandLine::Get();\n#endif"));
	// comments are not code; a string with // is
	HTS_CHECK(Count("// reads ue_drive_args.json") == 0);
	HTS_CHECK(Count("/* ue_drive_args\n   claude_temp */ int A;") == 0);
	HTS_CHECK(Count("int A; /* x */ Load(\"claude_temp\");") == 1);
	HTS_CHECK(Count("Load(\"http://x\"); Get(\"ue_drive_args\");") == 1);
	HTS_CHECK(Count("Load(\"a \\\" // b\"); Get(\"ue_drive_args\");") == 1);
	// the line number and the token
	const std::vector<GateSite> S = FindSites("f.cpp", "int A;\nint B;\nLoad(\"traffic_test_args\");");
	HTS_REQUIRE(S.size() == 1);
	HTS_CHECK(S[0].Line == 3 && S[0].Token == "traffic_test_args" && S[0].File == "f.cpp" && !S[0].bGuarded);
	// an unbalanced #endif or #else does not crash
	HTS_CHECK(Count("#endif\n#else\nint A;") == 0);
}

HTS_TEST(ShipGate_Runtime_Code_Has_No_Debug_Door)
{
	namespace fs = std::filesystem;
	const std::string Root = ShipRepo("");
	HTS_REQUIRE(!Root.empty());
	std::vector<fs::path> Dirs = { fs::path(ShipRepo("Source/HimalayanTruckSim")) };
	for (const auto& P : fs::directory_iterator(ShipRepo("Plugins")))
	{
		const std::string Name = P.path().filename().string();
		if (!P.is_directory() || Name == "HtsWorldGen" || Name == "HtsRoads") continue;                // editor-only plugins (uproject: TargetAllowList Editor)
		if (fs::is_directory(P.path() / "Source")) Dirs.push_back(P.path() / "Source");
	}
	std::vector<GateSite> All;
	int Files = 0;
	for (const fs::path& D : Dirs)
	{
		HTS_REQUIRE(fs::is_directory(D));
		for (auto It = fs::recursive_directory_iterator(D); It != fs::recursive_directory_iterator(); ++It)
		{
			const std::string Name = It->path().filename().string();
			if (It->is_directory())
			{
				if (Name.size() >= 6 && Name.compare(Name.size() - 6, 6, "Editor") == 0) It.disable_recursion_pending();        // an editor module
				continue;
			}
			const std::string Ext = It->path().extension().string();
			if (Ext != ".cpp" && Ext != ".h" && Ext != ".inl" && Ext != ".hpp") continue;
			std::ifstream F(It->path(), std::ios::binary);
			std::stringstream SS; SS << F.rdbuf();
			std::string Rel = It->path().generic_string();
			const size_t At = Rel.find("/Source/");
			if (At != std::string::npos) Rel = Rel.substr(Rel.rfind('/', At - 1) + 1);
			for (const GateSite& G : FindSites(Rel, SS.str())) All.push_back(G);
			++Files;
		}
	}
	int Guarded = 0;
	for (const GateSite& G : All)
	{
		if (G.bGuarded) { ++Guarded; continue; }
		std::printf("      NOT GUARDED %s:%d  %s\n", G.File.c_str(), G.Line, G.Token.c_str());
	}
	std::printf("    %d runtime source files read, %d test-argument sites, all but %d inside a non-shipping block\n", Files, static_cast<int>(All.size()), static_cast<int>(All.size()) - Guarded);
	HTS_CHECK(Files > 100);                                                                           // the walk found the game and the traffic plugin
	HTS_CHECK(Guarded >= 8);                                                                          // the known readers are seen (a rename of every token would hide them)
	HTS_CHECK_MSG(Guarded == static_cast<int>(All.size()), HtsTest::Show(static_cast<double>(All.size() - Guarded)) + " test-argument sites outside a !UE_BUILD_SHIPPING block (the list above)");
}
