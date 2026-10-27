// Nothing real in what ships (producer 2026-10-27: "make sure all truck names are changed"): no maker or model name in the shipped data. The word list is data
// (Tests/VehicleCore/data/brand_words.txt, which does not ship); the real names live in Docs/ and Docs/Research/ (source tables, provenance), which do not ship either.
// A word matches a whole run of letters, and each camel-case part of it ("heavy_kraz250" and "Kraz250Dump" hold "kraz", "MagirusTipper" holds "magirus", "catalogue" does not
// hold "cat"). "pending: <text>" lines of the word file allow an exact text until a dated step (the Content folders keep their old names until the editor renames them);
// a pending text that no longer occurs fails the test, so the list cannot go stale. Plain C++, no Unreal.
#include "HtsTest.h"

#include <cctype>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace
{
	std::string BrandRepoPath(const char* Relative)
	{
		std::string P = __FILE__;
		for (char& C : P) if (C == '\\') C = '/';
		const size_t I = P.rfind("/Tests/VehicleCore/");
		return I == std::string::npos ? std::string() : P.substr(0, I) + "/" + Relative;
	}

	struct BrandList
	{
		std::set<std::string> Words;
		std::vector<std::string> Pending;
		bool bRead = false;
	};

	std::string Trim(const std::string& S)
	{
		size_t A = 0, B = S.size();
		while (A < B && std::isspace(static_cast<unsigned char>(S[A]))) ++A;
		while (B > A && std::isspace(static_cast<unsigned char>(S[B - 1]))) --B;
		return S.substr(A, B - A);
	}

	BrandList ReadBrandList(const std::string& Path)
	{
		BrandList L;
		std::ifstream F(Path, std::ios::binary);
		if (!F) return L;
		L.bRead = true;
		std::string Line;
		while (std::getline(F, Line))
		{
			if (!Line.empty() && Line.back() == '\r') Line.pop_back();
			const std::string T = Trim(Line);
			if (T.empty() || T[0] == '#') continue;
			if (T.rfind("pending:", 0) == 0)
			{
				std::string Text = T.substr(8);
				const size_t Hash = Text.find("  #");
				if (Hash != std::string::npos) Text = Text.substr(0, Hash);
				Text = Trim(Text);
				if (!Text.empty()) L.Pending.push_back(Text);
				continue;
			}
			std::string W;
			for (const char C : T) W += static_cast<char>(std::tolower(static_cast<unsigned char>(C)));
			L.Words.insert(W);
		}
		return L;
	}

	/** The words of a text: every run of letters, lower case, and the camel-case parts of a run ("MagirusTipper" -> magirustipper, magirus, tipper; "KrAZ" stays one part). */
	std::vector<std::string> WordsOf(const std::string& Text)
	{
		std::vector<std::string> Out;
		size_t I = 0;
		while (I < Text.size())
		{
			if (!std::isalpha(static_cast<unsigned char>(Text[I]))) { ++I; continue; }
			size_t J = I;
			while (J < Text.size() && std::isalpha(static_cast<unsigned char>(Text[J]))) ++J;
			const std::string Run = Text.substr(I, J - I);
			auto Lower = [](const std::string& S) { std::string L; for (const char C : S) L += static_cast<char>(std::tolower(static_cast<unsigned char>(C))); return L; };
			Out.push_back(Lower(Run));
			// camel-case parts: a lower-case letter followed by an upper-case letter that starts a lower-case part
			size_t Start = 0;
			bool bSplit = false;
			for (size_t K = 1; K + 1 < Run.size(); ++K)
				if (std::islower(static_cast<unsigned char>(Run[K - 1])) && std::isupper(static_cast<unsigned char>(Run[K])) && std::islower(static_cast<unsigned char>(Run[K + 1])))
				{
					Out.push_back(Lower(Run.substr(Start, K - Start)));
					Start = K;
					bSplit = true;
				}
			if (bSplit) Out.push_back(Lower(Run.substr(Start)));
			I = J;
		}
		return Out;
	}

	struct BrandHit { std::string File; int Line = 0; std::string Word; };

	/** The brand words of one text (pending texts taken out first; each pending text found is marked in Seen). */
	void ScanText(const std::string& Name, const std::string& Text, const BrandList& L, std::vector<BrandHit>& Hits, std::vector<bool>& Seen)
	{
		std::istringstream In(Text);
		std::string Line;
		int N = 0;
		while (std::getline(In, Line))
		{
			++N;
			for (size_t P = 0; P < L.Pending.size(); ++P)
			{
				size_t At;
				while ((At = Line.find(L.Pending[P])) != std::string::npos) { Line.erase(At, L.Pending[P].size()); Seen[P] = true; }
			}
			for (const std::string& W : WordsOf(Line)) if (L.Words.count(W)) Hits.push_back(BrandHit{ Name, N, W });
		}
	}
}

HTS_TEST(Brands_The_Word_Rule)
{
	BrandList L;
	L.Words = { "kraz", "magirus", "cat", "ct", "tata" };
	auto Has = [&](const std::string& S) { std::vector<BrandHit> H; std::vector<bool> Seen; ScanText("t", S, L, H, Seen); return !H.empty(); };
	HTS_CHECK(Has("\"id\": \"heavy_kraz250\""));
	HTS_CHECK(Has("/Game/Vehicles/Kraz250Dump/Body"));
	HTS_CHECK(Has("MagirusTipper"));
	HTS_CHECK(Has("KrAZ-250"));
	HTS_CHECK(Has("Caterpillar CT680"));
	HTS_CHECK(Has("TATA"));
	HTS_CHECK(!Has("the catalogue of trucks"));
	HTS_CHECK(!Has("a scattered load"));
	HTS_CHECK(!Has("heavy_yak_dump"));
	HTS_CHECK(!Has("data_table"));
	// a pending text is taken out of the line before the words are read, and is marked as seen
	L.Pending = { "/Vehicles/Kraz250" };
	std::vector<BrandHit> H;
	std::vector<bool> Seen(1, false);
	ScanText("t", "\"body\": \"/Game/HimalayanTruckSim/Vehicles/Kraz250Dump/Body\"", L, H, Seen);
	HTS_CHECK(H.empty() && Seen[0]);
	ScanText("t", "\"id\": \"heavy_kraz250\"", L, H, Seen);
	HTS_CHECK(H.size() == 1);
}

HTS_TEST(Brands_Nothing_Real_In_The_Shipped_Data)
{
	const BrandList L = ReadBrandList(BrandRepoPath("Tests/VehicleCore/data/brand_words.txt"));
	HTS_REQUIRE(L.bRead && L.Words.size() > 50);
	std::vector<BrandHit> Hits;
	std::vector<bool> Seen(L.Pending.size(), false);
	int Files = 0;
	for (const char* Dir : { "Data/Vehicles", "Data/Jobs", "Data/Story", "Data/Ui", "Data/Audio" })
	{
		const std::filesystem::path Root = BrandRepoPath(Dir);
		HTS_REQUIRE(std::filesystem::is_directory(Root));
		for (const auto& E : std::filesystem::recursive_directory_iterator(Root))
		{
			if (!E.is_regular_file()) continue;
			std::string Ext = E.path().extension().string();
			for (char& C : Ext) C = static_cast<char>(std::tolower(static_cast<unsigned char>(C)));
			if (Ext != ".json" && Ext != ".txt" && Ext != ".csv" && Ext != ".tsv" && Ext != ".ini" && Ext != ".md" && Ext != ".xml") continue;      // text the game reads; binaries are not names
			std::ifstream F(E.path(), std::ios::binary);
			std::stringstream SS; SS << F.rdbuf();
			std::string Rel = E.path().generic_string();
			const size_t At = Rel.find("/Data/");
			if (At != std::string::npos) Rel = Rel.substr(At + 1);
			ScanText(Rel, SS.str(), L, Hits, Seen);
			++Files;
		}
	}
	std::printf("    %d shipped data files read, %zu brand words found, %zu pending texts\n", Files, Hits.size(), L.Pending.size());
	for (size_t I = 0; I < Hits.size() && I < 40; ++I) std::printf("      %s:%d \"%s\"\n", Hits[I].File.c_str(), Hits[I].Line, Hits[I].Word.c_str());
	HTS_CHECK_MSG(Hits.empty(), HtsTest::Show(static_cast<double>(Hits.size())) + " brand words in the shipped data (the list above)");
	for (size_t P = 0; P < L.Pending.size(); ++P)
		HTS_CHECK_MSG(Seen[P], "the pending text \"" + L.Pending[P] + "\" no longer occurs: delete its line from brand_words.txt");
}
