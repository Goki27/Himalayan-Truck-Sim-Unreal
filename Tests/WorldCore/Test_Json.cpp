#include "HtsTest.h"

#include <cstdint>
#include <cstring>
#include <random>

#include "World/Core/HtsWorldJson.h"

using namespace HtsWorld;

namespace
{
	Json MustParse(const std::string& Text)
	{
		Json J;
		std::string Error;
		HTS_REQUIRE(ParseJson(Text, J, Error));
		HTS_REQUIRE(Error.empty());
		return J;
	}

	bool Fails(const std::string& Text, std::string* OutError = nullptr)
	{
		Json J;
		std::string Error;
		const bool bOk = ParseJson(Text, J, Error);
		if (OutError) *OutError = Error;
		return !bOk && !Error.empty();
	}
}

HTS_TEST(Json_Scalars)
{
	HTS_CHECK(MustParse("true").bValue);
	HTS_CHECK(MustParse("true").IsBool());
	HTS_CHECK(!MustParse(" false ").bValue);
	HTS_CHECK(MustParse("null").Type == Json::Kind::Null);
	HTS_CHECK_NEAR(MustParse("12").Number, 12.0, 0.0);
	HTS_CHECK_NEAR(MustParse("-3.5e2").Number, -350.0, 0.0);
	HTS_CHECK_NEAR(MustParse("0").Number, 0.0, 0.0);
	HTS_CHECK_NEAR(MustParse("-0.25").Number, -0.25, 0.0);
	HTS_CHECK_NEAR(MustParse("1E+3").Number, 1000.0, 0.0);
	HTS_CHECK_EQ(MustParse("\"abc\"").Text, std::string("abc"));
	HTS_CHECK_EQ(MustParse("\"\"").Text, std::string());
}

HTS_TEST(Json_Objects)
{
	const Json J = MustParse(R"({"a": 1, "b": {"c": "x", "d": [true, null]}, "a": 2, "e": false})");
	HTS_CHECK(J.IsObject());
	HTS_CHECK_EQ(J.Size(), size_t(4));
	HTS_CHECK_NEAR(J.NumberOr("a", -1.0), 1.0, 0.0);   // the first of a repeated key wins
	HTS_CHECK_NEAR(J.NumberOr("zzz", -1.0), -1.0, 0.0);
	HTS_CHECK_NEAR(J.NumberOr("b", -1.0), -1.0, 0.0);   // wrong kind: the default
	HTS_CHECK_EQ(J.Find("b")->StringOr("c"), std::string("x"));
	HTS_CHECK_EQ(J.StringOr("a", "dflt"), std::string("dflt"));
	HTS_CHECK(!J.BoolOr("e", true));
	HTS_CHECK(J.BoolOr("zzz", true));
	HTS_CHECK(J.Find("b")->Find("d")->IsArray());
	HTS_CHECK_EQ(J.Find("b")->Find("d")->Size(), size_t(2));
	HTS_CHECK(J.Find("b")->Find("d")->At(0).bValue);
	HTS_CHECK(J.Find("b")->Find("d")->At(1).Type == Json::Kind::Null);
	HTS_CHECK(J.Find("nope") == nullptr);
	HTS_CHECK(MustParse("{}").Size() == 0);
	HTS_CHECK(MustParse("{}").IsObject());
}

HTS_TEST(Json_NumberArraysAreStoredPlain)
{
	const Json A = MustParse("[1, 2.5, -3]");
	HTS_CHECK_EQ(A.Numbers.size(), size_t(3));
	HTS_CHECK(A.Items.empty());
	HTS_CHECK_EQ(A.Size(), size_t(3));
	HTS_CHECK_NEAR(A.NumberAt(1), 2.5, 0.0);
	HTS_CHECK_NEAR(A.NumberAt(7, 9.0), 9.0, 0.0);

	const Json B = MustParse("[[1,2],[3,4],[5,6]]");
	HTS_CHECK_EQ(B.Items.size(), size_t(3));
	HTS_CHECK_EQ(B.Items[1].Numbers.size(), size_t(2));
	HTS_CHECK_NEAR(B.At(2).NumberAt(0), 5.0, 0.0);

	// a mixed array keeps its order, numbers read so far become items
	const Json C = MustParse(R"([1, 2, "a", 3])");
	HTS_CHECK(C.Numbers.empty());
	HTS_CHECK_EQ(C.Items.size(), size_t(4));
	HTS_CHECK_NEAR(C.NumberAt(0), 1.0, 0.0);
	HTS_CHECK_NEAR(C.NumberAt(3), 3.0, 0.0);
	HTS_CHECK_EQ(C.At(2).Text, std::string("a"));
	HTS_CHECK_NEAR(C.NumberAt(2, -5.0), -5.0, 0.0);   // not a number

	const Json D = MustParse("[]");
	HTS_CHECK(D.IsArray());
	HTS_CHECK_EQ(D.Size(), size_t(0));
	const Json E = MustParse("[[], [1], [[2]]]");
	HTS_CHECK_EQ(E.Items.size(), size_t(3));
	HTS_CHECK(E.Items[2].Items[0].Numbers.size() == 1);
}

HTS_TEST(Json_Strings)
{
	HTS_CHECK_EQ(MustParse(R"("a\n\t\"\\\/\b\f\r")").Text, std::string("a\n\t\"\\/\b\f\r"));
	HTS_CHECK_EQ(MustParse(R"("é")").Text, std::string("\xC3\xA9"));
	HTS_CHECK_EQ(MustParse(R"("€")").Text, std::string("\xE2\x82\xAC"));
	HTS_CHECK_EQ(MustParse(R"("😀")").Text, std::string("\xF0\x9F\x98\x80"));
	HTS_CHECK_EQ(MustParse("\"\xC3\xA9\xE0\xA4\xA6\"").Text, std::string("\xC3\xA9\xE0\xA4\xA6"));   // raw UTF-8 passes through
	HTS_CHECK_EQ(MustParse("\xEF\xBB\xBF[1]").Numbers.size(), size_t(1));                                // a byte order mark is skipped
	HTS_CHECK(Fails(R"("\ud83d")"));          // a lone high surrogate
	HTS_CHECK(Fails(R"("\ude00")"));          // a lone low surrogate
	HTS_CHECK(Fails(R"("\ud83dA")"));    // a high surrogate followed by a plain character
	HTS_CHECK(Fails(R"("\u12")"));
	HTS_CHECK(Fails(R"("\u12G4")"));
	HTS_CHECK(Fails(R"("\q")"));
	HTS_CHECK(Fails(std::string("\"a") + char(1) + "b\""));   // a raw control character
	HTS_CHECK(Fails("\"abc"));
	HTS_CHECK(Fails("\"abc\\"));
}

HTS_TEST(Json_BadTextIsRefusedWithAPlace)
{
	const char* const Bad[] = { "", "   ", "{", "}", "[", "]", "[1,]", "[,1]", "[1 2]", "{\"a\":1,}", "{\"a\" 1}", "{1:2}", "{\"a\":}", "01", "-01", "1.", ".5", "+1", "-", "NaN", "-Infinity", "Infinity", "nan", "inf", "tru", "nul",
		"truee", "1e999", "[1]x", "{} {}", "'a'", "[1, 2", "{\"a\":1", "\"a\" \"b\"", "0x10", "1e", "1e+" };
	for (const char* T : Bad)
	{
		std::string Error;
		HTS_CHECK_MSG(Fails(T, &Error), std::string("accepted: ") + T);
		HTS_CHECK_MSG(Error.find("line ") == 0, std::string("no place in the error for: ") + T);
	}
	std::string Error;
	HTS_CHECK(Fails("[1,\n 2,\nx]", &Error));
	HTS_CHECK_EQ(Error.substr(0, 16), std::string("line 3, column 1"));
	HTS_CHECK(Fails("{\"a\": 1,\n  \"b\" 2}", &Error));
	HTS_CHECK_EQ(Error.substr(0, 16), std::string("line 2, column 7"));
}

HTS_TEST(Json_NestingIsLimited)
{
	std::string Ok(64, '[');
	Ok += std::string(64, ']');
	HTS_CHECK(!Fails(Ok));
	std::string Deep(65, '[');
	Deep += std::string(65, ']');
	std::string Error;
	HTS_CHECK(Fails(Deep, &Error));
	HTS_CHECK(Error.find("nested too deep") != std::string::npos);
	std::string Objects;
	for (int I = 0; I < 70; ++I) Objects += "{\"a\":";
	Objects += "1";
	Objects += std::string(70, '}');
	HTS_CHECK(Fails(Objects));
	// a hostile text of a million brackets must not crash
	HTS_CHECK(Fails(std::string(1000000, '[')));
}

HTS_TEST(Json_WriterRoundTrip)
{
	std::mt19937_64 Rng(HtsTest::G.Seed);
	std::vector<double> Values = { 0.0, -0.0, 1.0, -1.0, 0.1, 1.0 / 3.0, 1e-300, 1e300, 123456789.123456789, 5e-324, 1.7976931348623157e308, 4294967296.0, 79.30000000000001 };
	for (int I = 0; I < 2000 * HtsTest::G.Scale; ++I)
	{
		uint64_t Bits = Rng();
		double D;
		std::memcpy(&D, &Bits, sizeof(D));
		if (std::isfinite(D)) Values.push_back(D);
	}
	JsonWriter W;
	W.BeginObject();
	W.Key("numbers").BeginArray();
	for (const double V : Values) W.Num(V);
	W.EndArray();
	W.Key("text").Str(std::string("quote \" slash \\ tab \t newline \n bell \x07 caf\xC3\xA9"));
	W.Key("flag").Bool(true);
	W.Key("count").Int(-9007199254740993LL);
	W.Key("empty").BeginObject().EndObject();
	W.Key("list").BeginArray().Str("a").BeginObject().Key("k").Num(2).EndObject().BeginArray().EndArray().EndArray();
	W.EndObject();

	const Json J = MustParse(W.Output());
	const Json* Numbers = J.Find("numbers");
	HTS_REQUIRE(Numbers != nullptr);
	HTS_REQUIRE(Numbers->Numbers.size() == Values.size());
	for (size_t I = 0; I < Values.size(); ++I)
		if (std::memcmp(&Numbers->Numbers[I], &Values[I], sizeof(double)) != 0 && !(Values[I] == 0.0 && Numbers->Numbers[I] == 0.0)) HTS_FAIL("a double did not read back exactly: " + HtsTest::Show(Values[I]));
	HTS_CHECK_EQ(J.StringOr("text"), std::string("quote \" slash \\ tab \t newline \n bell \x07 caf\xC3\xA9"));
	HTS_CHECK(J.BoolOr("flag", false));
	HTS_CHECK(J.Find("empty")->IsObject());
	HTS_CHECK_EQ(J.Find("list")->Size(), size_t(3));
	HTS_CHECK_NEAR(J.Find("list")->At(1).NumberOr("k", 0), 2.0, 0.0);

	// non finite numbers are written as null, not as invalid JSON
	JsonWriter N;
	N.BeginArray().Num(std::nan("")).Num(HUGE_VAL).Num(1).EndArray();
	HTS_CHECK_EQ(N.Output(), std::string("[null,null,1]"));
	JsonWriter Empty;
	Empty.BeginArray().EndArray();
	HTS_CHECK_EQ(Empty.Output(), std::string("[]"));
}

HTS_TEST(Json_BigNumberFile)
{
	// the shape of the road network file: many small arrays of numbers
	const int Roads = 2000 * HtsTest::G.Scale;
	std::string Text = "{\"roads\":[";
	for (int R = 0; R < Roads; ++R)
	{
		if (R) Text += ',';
		Text += "{\"uid\":" + std::to_string(R) + ",\"pts\":[";
		for (int P = 0; P < 50; ++P)
		{
			if (P) Text += ',';
			Text += "[" + std::to_string(R + P * 0.5) + "," + std::to_string(-P * 1.25) + ",12.5]";
		}
		Text += "]}";
	}
	Text += "]}";
	const Json J = MustParse(Text);
	const Json* R = J.Find("roads");
	HTS_REQUIRE(R && R->Size() == static_cast<size_t>(Roads));
	const Json& Last = R->Items.back();
	HTS_CHECK_NEAR(Last.NumberOr("uid", -1), Roads - 1, 0.0);
	HTS_CHECK_EQ(Last.Find("pts")->Size(), size_t(50));
	HTS_CHECK_NEAR(Last.Find("pts")->At(49).NumberAt(1), -49 * 1.25, 1e-5);
}

HTS_TEST(Json_WriterValueWritesAParsedDocumentBackUnchanged)
{
	// the settings file carries an object of another system (controls.devices) without knowing its keys
	const std::string Doc = R"({"a":1,"b":[1,2.5,-3],"c":{"d":"x\ny","e":[true,null,{"f":[]},[1,"two"]],"g":{}},"h":"caf\u00e9","i":[],"j":1e-7})";
	const Json J = MustParse(Doc);
	JsonWriter W;
	W.Value(J);
	const Json Back = MustParse(W.Output());
	JsonWriter W2;
	W2.Value(Back);
	HTS_CHECK_EQ(W.Output(), W2.Output());                                         // writing is stable: what comes back is what went in
	HTS_CHECK_EQ(Back.Find("c")->Find("d")->Text, std::string("x\ny"));
	HTS_CHECK_EQ(Back.Find("b")->Size(), size_t(3));
	HTS_CHECK(Back.Find("c")->Find("e")->At(3).Size() == 2);
	HTS_CHECK(Back.Find("i")->IsArray() && Back.Find("i")->Size() == 0);
	JsonWriter In;                                                                  // inside an object, after a key, among array items: the commas are right
	In.BeginObject().Key("x").Value(J).Key("y").BeginArray().Value(J).Value(Json()).EndArray().EndObject();
	HTS_CHECK(MustParse(In.Output()).Find("y")->Size() == 2);
	JsonWriter Null;
	Null.Value(Json());
	HTS_CHECK_EQ(Null.Output(), std::string("null"));
}
