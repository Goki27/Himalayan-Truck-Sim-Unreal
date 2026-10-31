#include "HtsTest.h"

#include "HtsJson.h"
#include "HtsRandom.h"

#include <cmath>

using namespace Hts;
using namespace Hts::Json;
using HtsTest::Show;

namespace
{
	bool Parses(const std::string& Text, Document& Doc)
	{
		ParseError Err;
		return Doc.Parse(Text, Err);
	}

	bool Parses(const std::string& Text)
	{
		Document Doc;
		return Parses(Text, Doc);
	}

	std::string ErrorOf(const std::string& Text)
	{
		Document Doc;
		ParseError Err;
		if (Doc.Parse(Text, Err)) return std::string();
		return Err.ToString();
	}

	double NumberOf(const std::string& Text)
	{
		Document Doc;
		if (!Parses(Text, Doc) || Doc.Root.Type != Kind::Number) return NoValue;
		return Doc.Root.Num;
	}

	std::string StringOf(const std::string& Text)
	{
		Document Doc;
		if (!Parses(Text, Doc) || Doc.Root.Type != Kind::String) return std::string("<not a string>");
		return Doc.Text(Doc.Root);
	}
}

// ---- literals and numbers -----------------------------------------------------------------------------------------------------

HTS_TEST(Json_Literals)
{
	Document D;
	HTS_REQUIRE(Parses("true", D));
	HTS_CHECK(D.IsBool(D.Root) && D.Root.Num == 1.0);
	HTS_REQUIRE(Parses("false", D));
	HTS_CHECK(D.IsBool(D.Root) && D.Root.Num == 0.0);
	HTS_REQUIRE(Parses("null", D));
	HTS_CHECK(D.Root.Type == Kind::Null);
	HTS_CHECK(!Parses("True"));
	HTS_CHECK(!Parses("NULL"));
	HTS_CHECK(!Parses("tru"));
	HTS_CHECK(!Parses("nul"));
	HTS_CHECK(!Parses("truee"));
	HTS_CHECK(!Parses("falsey"));
}

HTS_TEST(Json_NumbersValid)
{
	HTS_CHECK_EQ(NumberOf("0"), 0.0);
	HTS_CHECK_EQ(NumberOf("1"), 1.0);
	HTS_CHECK_EQ(NumberOf("-1"), -1.0);
	HTS_CHECK_EQ(NumberOf("0.5"), 0.5);
	HTS_CHECK_EQ(NumberOf("-0.25"), -0.25);
	HTS_CHECK_EQ(NumberOf("1e5"), 100000.0);
	HTS_CHECK_EQ(NumberOf("1E+5"), 100000.0);
	HTS_CHECK_EQ(NumberOf("1e-5"), 0.00001);
	HTS_CHECK_EQ(NumberOf("1.5e3"), 1500.0);
	HTS_CHECK_EQ(NumberOf("123456789012345"), 123456789012345.0);
	HTS_CHECK_EQ(NumberOf("9007199254740992"), 9007199254740992.0);
	HTS_CHECK_EQ(NumberOf("1e300"), 1e300);
	HTS_CHECK_EQ(NumberOf("  42  "), 42.0);
	HTS_CHECK_EQ(NumberOf("0.1"), 0.1);
}

HTS_TEST(Json_NumbersInvalid)
{
	const char* Bad[] = { "01", "-01", "+1", ".5", "-.5", "5.", "1e", "1e+", "1E-", "--1", "0x10", "NaN", "Infinity", "-Infinity", "-", "1.2.3",
		"1e999", "-1e999", "1 2", "1,", "00", "0e", "1.e5", "- 1" };
	for (const char* T : Bad) HTS_CHECK_MSG(!Parses(T), T);
}

HTS_TEST(Json_NegativeZeroLosesItsSign)
{
	const double V = NumberOf("-0");
	HTS_CHECK_EQ(V, 0.0);
	HTS_CHECK(!std::signbit(V));
	HTS_CHECK(!std::signbit(NumberOf("-0.0")));
	HTS_CHECK(!std::signbit(NumberOf("-0e5")));
}

HTS_TEST(Json_VeryLongNumberText)
{
	const std::string Digits(2000, '7');
	HTS_CHECK(!Parses(Digits)); // overflows a double
	const std::string Frac = "0." + std::string(2000, '3');
	HTS_CHECK_NEAR(NumberOf(Frac), 0.333333333333333, 1e-12);
	const std::string Small = "0." + std::string(400, '0') + "1";
	HTS_CHECK(!Parses(Small) || NumberOf(Small) == 0.0); // underflow: either refused or zero, never garbage
}

// ---- strings --------------------------------------------------------------------------------------------------------------------

HTS_TEST(Json_StringEscapes)
{
	HTS_CHECK_EQ(StringOf("\"a\\\"b\""), std::string("a\"b"));
	HTS_CHECK_EQ(StringOf("\"a\\\\b\""), std::string("a\\b"));
	HTS_CHECK_EQ(StringOf("\"a\\/b\""), std::string("a/b"));
	HTS_CHECK_EQ(StringOf("\"\\b\\f\\n\\r\\t\""), std::string("\b\f\n\r\t"));
	HTS_CHECK_EQ(StringOf("\"\\u0041\""), std::string("A"));
	HTS_CHECK_EQ(StringOf("\"\\u00e9\""), std::string("\xC3\xA9"));
	HTS_CHECK_EQ(StringOf("\"\\u20AC\""), std::string("\xE2\x82\xAC"));
	HTS_CHECK_EQ(StringOf("\"\\ud83d\\ude00\""), std::string("\xF0\x9F\x98\x80"));
	HTS_CHECK_EQ(StringOf("\"\""), std::string());
}

HTS_TEST(Json_StringInvalid)
{
	HTS_CHECK(!Parses("\"abc"));
	HTS_CHECK(!Parses("\"abc\\"));
	HTS_CHECK(!Parses("\"\\x\""));
	HTS_CHECK(!Parses("\"\\u12\""));
	HTS_CHECK(!Parses("\"\\u12G4\""));
	HTS_CHECK(!Parses("\"\\u0000\""));
	HTS_CHECK(!Parses("\"\\ud83d\""));          // high surrogate alone
	HTS_CHECK(!Parses("\"\\ud83dx\""));
	HTS_CHECK(!Parses("\"\\ud83d\\u0041\""));   // high surrogate and a normal escape
	HTS_CHECK(!Parses("\"\\ude00\""));          // low surrogate alone
	HTS_CHECK(!Parses("\"a\nb\""));             // raw newline
	HTS_CHECK(!Parses("\"a\tb\""));             // raw tab
	HTS_CHECK(!Parses(std::string("\"a") + '\0' + "b\""));
	HTS_CHECK(!Parses(std::string("\"a\x01") + "b\""));
}

HTS_TEST(Json_Utf8Validation)
{
	// valid: two, three and four byte sequences, Devanagari text
	HTS_CHECK_EQ(StringOf("\"\xC3\xA9\""), std::string("\xC3\xA9"));
	HTS_CHECK_EQ(StringOf("\"\xE2\x82\xAC\""), std::string("\xE2\x82\xAC"));
	HTS_CHECK_EQ(StringOf("\"\xF0\x9F\x98\x80\""), std::string("\xF0\x9F\x98\x80"));
	const std::string Hindi = "\xE0\xA4\xB9\xE0\xA4\xB2\xE0\xA5\x8D\xE0\xA4\xA6\xE0\xA5\x8D\xE0\xA4\xB5\xE0\xA4\xBE\xE0\xA4\xA8\xE0\xA5\x80";
	HTS_CHECK_EQ(StringOf("\"" + Hindi + "\""), Hindi);

	// invalid
	const char* Bad[] = {
		"\x80",             // lone continuation byte
		"\xBF",
		"\xC0\x80",         // overlong NUL
		"\xC1\xBF",         // overlong
		"\xE0\x80\x80",     // overlong three byte
		"\xE0\x9F\xBF",
		"\xED\xA0\x80",     // UTF-16 surrogate encoded
		"\xED\xBF\xBF",
		"\xF0\x80\x80\x80", // overlong four byte
		"\xF4\x90\x80\x80", // above U+10FFFF
		"\xF5\x80\x80\x80",
		"\xF8\x88\x80\x80\x80",
		"\xFF",
		"\xC3",             // cut off
		"\xE2\x82",
		"\xF0\x9F\x98",
		"\xC3\x28",         // bad continuation
		"\xE2\x28\xA1",
	};
	for (const char* B : Bad)
	{
		const std::string Text = std::string("\"") + B + "\"";
		HTS_CHECK_MSG(!Parses(Text), "bytes " + Show(static_cast<int>(static_cast<unsigned char>(B[0]))));
	}
	// the same bytes outside a string are not valid JSON anyway
	HTS_CHECK(!Parses("\xC3\xA9"));
}

// ---- arrays ---------------------------------------------------------------------------------------------------------------------

HTS_TEST(Json_ArraysValid)
{
	Document D;
	HTS_REQUIRE(Parses("[]", D));
	HTS_CHECK(D.Root.Type == Kind::Array && D.Size(D.Root) == 0);
	HTS_CHECK(D.IsNumberArray(D.Root)); // an empty array is acceptable as a list of numbers
	HTS_CHECK(D.IsItemArray(D.Root));

	HTS_REQUIRE(Parses("[1,2,3]", D));
	HTS_CHECK(D.Root.Type == Kind::NumArray);
	HTS_REQUIRE(D.Size(D.Root) == 3);
	HTS_CHECK_EQ(D.Numbers(D.Root)[2], 3.0);

	HTS_REQUIRE(Parses(" [ 1 ,\n 2 ,\t-3.5 ] ", D));
	HTS_CHECK_EQ(D.Size(D.Root), size_t(3));
	HTS_CHECK_EQ(D.Numbers(D.Root)[2], -3.5);

	HTS_REQUIRE(Parses("[[1,2],[3,4]]", D));
	HTS_CHECK(D.Root.Type == Kind::Array);
	HTS_REQUIRE(D.Size(D.Root) == 2);
	HTS_CHECK_EQ(D.Numbers(D.Item(D.Root, 1))[0], 3.0);

	HTS_REQUIRE(Parses("[[],[]]", D));
	HTS_CHECK_EQ(D.Size(D.Root), size_t(2));

	HTS_REQUIRE(Parses("[{\"a\":1},{\"a\":2}]", D));
	HTS_CHECK_EQ(D.Size(D.Root), size_t(2));

	HTS_REQUIRE(Parses("[\"a\",\"b\"]", D));
	HTS_CHECK_EQ(D.Text(D.Item(D.Root, 1)), std::string("b"));

	HTS_REQUIRE(Parses("[true,false,null]", D));
	HTS_CHECK_EQ(D.Size(D.Root), size_t(3));
}

HTS_TEST(Json_ArraysInvalid)
{
	const char* Bad[] = { "[1,]", "[,1]", "[1 2]", "[1,\"a\"]", "[\"a\",1]", "[1,[2]]", "[[1],2]", "[1,true]", "[true,1]", "[1,2", "[1,", "[", "[1,2}",
		"[\"a\"", "[\"a\",]", "[[],]", "[1,,2]", "[1;2]", "]", "[1,2]]" };
	for (const char* T : Bad) HTS_CHECK_MSG(!Parses(T), T);
}

HTS_TEST(Json_MixedArraysOnlyWhenAsked)
{
	// graph v2's edge runs [s0, s1, "kind", slope] (ParseOptions::bAllowMixedArrays); road_graph.json keeps the strict rule (Json_ArraysInvalid)
	ParseOptions Mixed;
	Mixed.bAllowMixedArrays = true;
	Document D;
	ParseError Err;
	HTS_REQUIRE(D.Parse("[[0.0,151.898,\"open\",-0.197723],[\"a\",1,true,null,[2]]]", Err, Mixed));
	const Value& Run = D.Item(D.Root, 0);
	HTS_REQUIRE(D.IsItemArray(Run) && D.Size(Run) == 4);
	HTS_CHECK(D.IsNumber(D.Item(Run, 0)) && D.IsNumber(D.Item(Run, 1)) && D.IsString(D.Item(Run, 2)) && D.IsNumber(D.Item(Run, 3)));
	HTS_CHECK_EQ(D.Item(Run, 1).Num, 151.898);
	HTS_CHECK(D.Text(D.Item(Run, 2)) == "open");
	const Value& Other = D.Item(D.Root, 1);
	HTS_CHECK(D.Size(Other) == 5 && D.IsNumber(D.Item(Other, 1)) && D.IsNumberArray(D.Item(Other, 4)));
	HTS_REQUIRE(D.Parse("[1,2,3]", Err, Mixed));
	HTS_CHECK(D.Root.Type == Kind::NumArray); // all numbers: still a number array
	for (const char* Bad : { "[1,]", "[1,\"a\",]", "[1 \"a\"]", "[1,\"a\"", "[\"a\",1" }) HTS_CHECK_MSG(!D.Parse(Bad, Err, Mixed), Bad);
	HTS_CHECK(!D.Parse("[1,\"a\"]", Err)); // the default stays strict
}

// ---- objects --------------------------------------------------------------------------------------------------------------------

HTS_TEST(Json_ObjectsValid)
{
	Document D;
	HTS_REQUIRE(Parses("{}", D));
	HTS_CHECK(D.IsObject(D.Root) && D.Size(D.Root) == 0);

	HTS_REQUIRE(Parses("{\"b\":1,\"a\":[1,2],\"c\":{\"x\":\"y\"},\"d\":null,\"e\":true}", D));
	HTS_CHECK_EQ(D.Size(D.Root), size_t(5));
	HTS_CHECK_EQ(D.KeyAt(D.Root, 0), std::string("b")); // order of the file is kept
	HTS_CHECK_EQ(D.KeyAt(D.Root, 1), std::string("a"));
	HTS_CHECK_EQ(D.KeyAt(D.Root, 4), std::string("e"));
	HTS_CHECK_EQ(D.KeyAt(D.Root, 5), std::string());
	const Value* A = D.Find(D.Root, "a");
	HTS_REQUIRE(A != nullptr);
	HTS_CHECK_EQ(D.Numbers(*A)[1], 2.0);
	const Value* C = D.Find(D.Root, "c");
	HTS_REQUIRE(C != nullptr);
	const Value* X = D.Find(*C, "x");
	HTS_REQUIRE(X != nullptr);
	HTS_CHECK_EQ(D.Text(*X), std::string("y"));
	HTS_CHECK(D.Find(D.Root, "missing") == nullptr);
	HTS_CHECK(D.Find(D.Root, "") == nullptr);
	HTS_CHECK_EQ(D.MemberAt(D.Root, 0).Num, 1.0);
	HTS_CHECK(D.MemberAt(D.Root, 99).Type == Kind::Null);
}

HTS_TEST(Json_ObjectsInvalid)
{
	const char* Bad[] = { "{\"a\":1,}", "{,}", "{\"a\"}", "{\"a\" 1}", "{\"a\":}", "{a:1}", "{'a':1}", "{1:2}", "{\"a\":1 \"b\":2}", "{\"a\":1", "{\"a\"",
		"{", "}", "{\"a\":1}}", "{\"a\":1,\"a\":2}", "{\"a\":{\"b\":1,\"b\":2}}", "{\"a\":1;\"b\":2}" };
	for (const char* T : Bad) HTS_CHECK_MSG(!Parses(T), T);
}

HTS_TEST(Json_DuplicateKeysAreCaughtInSmallAndLargeObjects)
{
	// up to 16 members are compared pairwise, larger objects are sorted: both paths must see a duplicate anywhere.
	for (int N : { 3, 16, 17, 40, 300 })
	{
		for (int Where : { 0, 1, N / 2, N - 1 })
		{
			std::string Text = "{";
			for (int I = 0; I < N; ++I)
			{
				if (I > 0) Text += ",";
				Text += "\"k" + std::to_string(I) + "\":" + std::to_string(I);
			}
			Document Ok;
			HTS_CHECK_MSG(Parses(Text + "}", Ok), "unique keys, N " + std::to_string(N));
			Text += ",\"k" + std::to_string(Where) + "\":0}";
			HTS_CHECK_MSG(!Parses(Text), "duplicate of k" + std::to_string(Where) + ", N " + std::to_string(N));
		}
	}
}

// ---- document level -------------------------------------------------------------------------------------------------------------

HTS_TEST(Json_EmptyAndGarbageInput)
{
	HTS_CHECK(!Parses(""));
	HTS_CHECK(!Parses("   "));
	HTS_CHECK(!Parses("\n\r\t"));
	HTS_CHECK(!Parses("{} x"));
	HTS_CHECK(!Parses("{}{}"));
	HTS_CHECK(!Parses("1 2"));
	HTS_CHECK(!Parses("\"a\" \"b\""));
	HTS_CHECK(!Parses("x"));
	HTS_CHECK(!Parses("//comment\n{}"));
	HTS_CHECK(!Parses("{/*c*/}"));
	HTS_CHECK(!Parses("\x0B{}")); // vertical tab is not JSON whitespace
	HTS_CHECK(!Parses("\x0C{}")); // neither is form feed
	HTS_CHECK(Parses("\r\n\t {} \r\n"));
}

HTS_TEST(Json_ByteOrderMark)
{
	HTS_CHECK(Parses("\xEF\xBB\xBF{}"));
	HTS_CHECK(!Parses("{}\xEF\xBB\xBF"));
	HTS_CHECK(!Parses("{\xEF\xBB\xBF}"));
	HTS_CHECK(!Parses("\xEF\xBB\xBF"));
	HTS_CHECK(!Parses("\xEF\xBB"));
}

HTS_TEST(Json_NestingLimit)
{
	ParseOptions Opt;
	Opt.MaxDepth = 64;
	auto Nest = [](int Depth, char Open, char Close)
	{
		std::string T;
		for (int I = 0; I < Depth; ++I) T += Open == '{' ? "{\"a\":" : "[";
		T += "1";
		for (int I = 0; I < Depth; ++I) T += Close;
		return T;
	};
	Document D;
	ParseError E;
	HTS_CHECK(D.Parse(Nest(64, '[', ']'), E, Opt));
	HTS_CHECK(!D.Parse(Nest(65, '[', ']'), E, Opt));
	HTS_CHECK(D.Parse(Nest(64, '{', '}'), E, Opt));
	HTS_CHECK(!D.Parse(Nest(65, '{', '}'), E, Opt));
	// A hostile file must not exhaust the stack.
	HTS_CHECK(!D.Parse(std::string(2000000, '['), E, Opt));
	HTS_CHECK(!D.Parse(Nest(1000000, '{', '}'), E, Opt));
	HTS_CHECK(!D.Parse(std::string(500000, '[') + std::string(500000, ']'), E, Opt));
	// A zero or negative limit is raised to one level.
	ParseOptions Tiny;
	Tiny.MaxDepth = 0;
	HTS_CHECK(D.Parse("[1]", E, Tiny));
	HTS_CHECK(!D.Parse("[[1]]", E, Tiny));
}

HTS_TEST(Json_ErrorPositionIsLineAndColumn)
{
	Document D;
	ParseError E;
	HTS_CHECK(!D.Parse("{\n  \"a\": 1,\n  \"b\": ?\n}", E));
	HTS_CHECK(E.bFailed);
	HTS_CHECK_EQ(E.Line, 3);
	HTS_CHECK_EQ(E.Column, 8);
	HTS_CHECK(E.ToString().find("line 3, column 8") == 0);

	HTS_CHECK(!D.Parse("[1,2", E));
	HTS_CHECK_EQ(E.Line, 1);
	HTS_CHECK_EQ(E.Column, 5);

	HTS_CHECK(!D.Parse("\"abc", E));
	HTS_CHECK_EQ(E.Line, 1);
	HTS_CHECK_EQ(E.Column, 1); // an unterminated string points at its start

	HTS_CHECK(D.Parse("{}", E));
	HTS_CHECK(!E.bFailed);
	HTS_CHECK_EQ(E.ToString(), std::string("no error"));
}

HTS_TEST(Json_AccessorsAreTotal)
{
	Document D;
	HTS_REQUIRE(Parses("{\"n\":5,\"s\":\"t\",\"a\":[1,2],\"o\":{},\"l\":[\"x\"]}", D));
	const Value Number = *D.Find(D.Root, "n");
	const Value Str = *D.Find(D.Root, "s");
	const Value Nums = *D.Find(D.Root, "a");
	const Value Items = *D.Find(D.Root, "l");

	HTS_CHECK(D.Find(Number, "x") == nullptr);
	HTS_CHECK(D.Find(Str, "x") == nullptr);
	HTS_CHECK_EQ(D.Size(Number), size_t(0));
	HTS_CHECK_EQ(D.Size(Str), size_t(0));
	HTS_CHECK(D.Numbers(Number).empty());
	HTS_CHECK(D.Numbers(Items).empty());
	HTS_CHECK_EQ(D.Text(Number), std::string());
	HTS_CHECK(D.Item(Nums, 0).Type == Kind::Null);      // a number array has no items
	HTS_CHECK(D.Item(Items, 5).Type == Kind::Null);     // out of range
	HTS_CHECK(D.Item(Number, 0).Type == Kind::Null);
	HTS_CHECK_EQ(D.KeyAt(Number, 0), std::string());

	// A value that belongs to another document must not crash this one.
	Value Foreign;
	Foreign.Type = Kind::Object;
	Foreign.Index = 99999;
	HTS_CHECK(D.Find(Foreign, "a") == nullptr);
	Foreign.Type = Kind::Array;
	HTS_CHECK_EQ(D.Size(Foreign), size_t(0));
	HTS_CHECK(D.Item(Foreign, 0).Type == Kind::Null);
	Foreign.Type = Kind::NumArray;
	HTS_CHECK(D.Numbers(Foreign).empty());
	Foreign.Type = Kind::String;
	HTS_CHECK_EQ(D.Text(Foreign), std::string());
}

HTS_TEST(Json_ParseReplacesAndFailureClears)
{
	Document D;
	HTS_REQUIRE(Parses("{\"a\":[1,2,3]}", D));
	HTS_REQUIRE(Parses("{\"b\":7}", D));
	HTS_CHECK(D.Find(D.Root, "a") == nullptr);
	HTS_CHECK(D.Find(D.Root, "b") != nullptr);
	HTS_CHECK(!Parses("{\"b\":", D));
	HTS_CHECK(D.Root.Type == Kind::Null);
	HTS_CHECK(D.Strings.empty() && D.Arrays.empty() && D.Objects.empty() && D.NumArrays.empty());
}

HTS_TEST(Json_LargeNumberArray)
{
	const int N = 1000000;
	std::string Text = "[";
	for (int I = 0; I < N; ++I)
	{
		if (I > 0) Text += ',';
		Text += std::to_string(I % 1000) + "." + std::to_string(I % 7);
	}
	Text += "]";
	Document D;
	ParseError E;
	HTS_REQUIRE(D.Parse(Text, E));
	HTS_REQUIRE(D.Size(D.Root) == static_cast<size_t>(N));
	const std::vector<double>& V = D.Numbers(D.Root);
	HTS_CHECK_NEAR(V[0], 0.0, 1e-12);
	HTS_CHECK_NEAR(V[1234], 234.2, 1e-9);
	HTS_CHECK_NEAR(V[N - 1], 999.0, 1e-9); // 999999 % 1000 = 999 and 999999 % 7 = 0
}

// ---- writer ---------------------------------------------------------------------------------------------------------------------

HTS_TEST(JsonWriter_FormatNumber)
{
	HTS_CHECK_EQ(FormatNumber(1.0, 3), std::string("1"));
	HTS_CHECK_EQ(FormatNumber(1.5, 3), std::string("1.5"));
	HTS_CHECK_EQ(FormatNumber(0.0004, 3), std::string("0"));
	HTS_CHECK_EQ(FormatNumber(-0.0004, 3), std::string("0"));
	HTS_CHECK_EQ(FormatNumber(-0.0, 3), std::string("0"));
	HTS_CHECK_EQ(FormatNumber(123.456789, 3), std::string("123.457"));
	HTS_CHECK_EQ(FormatNumber(-123.4561, 3), std::string("-123.456"));
	HTS_CHECK_EQ(FormatNumber(10000000000.0, 3), std::string("10000000000"));
	HTS_CHECK_EQ(FormatNumber(0.1 + 0.2, 5), std::string("0.3"));
	HTS_CHECK_EQ(FormatNumber(2.6, 0), std::string("3"));
	HTS_CHECK_EQ(FormatNumber(100.0, 0), std::string("100"));
	HTS_CHECK_EQ(FormatNumber(100.0, 3), std::string("100"));
	HTS_CHECK_EQ(FormatNumber(NoValue, 3), std::string("null"));
	HTS_CHECK_EQ(FormatNumber(std::numeric_limits<double>::infinity(), 3), std::string("null"));
	HTS_CHECK_EQ(FormatNumber(-std::numeric_limits<double>::infinity(), 3), std::string("null"));
	// decimals are clamped, huge values fit
	HTS_CHECK_EQ(FormatNumber(0.5, -4), std::string("0")); // 0.5 with no decimals: exact tie, rounds to even
	HTS_CHECK(!FormatNumber(1.0 / 3.0, 99).empty());
	const std::string Big = FormatNumber(1e300, 3);
	HTS_CHECK(Big.size() > 300);
	HTS_CHECK_EQ(NumberOf(Big), 1e300);
	HTS_CHECK(FormatNumber(1.7976931348623157e308, 3).size() > 300);
}

HTS_TEST(JsonWriter_CompactLayoutAndRoundTrip)
{
	Writer W;
	W.BeginObject();
	W.KeyStr("format", "hts_road_graph").KeyInt("version", 1).KeyBool("flag", true);
	W.Key("none").Null();
	W.KeyNums("xs", { 1.0, 2.5, -3.25 }, 3).KeyInts("is", { 4, 5, 6 });
	W.Key("list").BeginArray();
	W.BeginObject().KeyInt("a", 1).EndObject();
	W.BeginObject().KeyInt("a", 2).EndObject();
	W.EndArray();
	W.Key("empty").BeginArray().EndArray();
	W.Key("emptyobj").BeginObject().EndObject();
	W.EndObject();
	HTS_CHECK(!W.bHadNonFinite);
	const std::string Expected = "{\"format\":\"hts_road_graph\",\"version\":1,\"flag\":true,\"none\":null,\"xs\":[1,2.5,-3.25],\"is\":[4,5,6],"
		"\"list\":[{\"a\":1},{\"a\":2}],\"empty\":[],\"emptyobj\":{}}";
	HTS_CHECK_EQ(W.Output(), Expected);

	Document D;
	HTS_REQUIRE(Parses(W.Output(), D));
	HTS_CHECK_EQ(D.Text(*D.Find(D.Root, "format")), std::string("hts_road_graph"));
	HTS_CHECK_EQ(D.Numbers(*D.Find(D.Root, "xs"))[2], -3.25);
	HTS_CHECK_EQ(D.Size(*D.Find(D.Root, "list")), size_t(2));
}

HTS_TEST(JsonWriter_PrettyLayoutParsesBack)
{
	Writer W(true);
	W.BeginObject();
	W.KeyInt("a", 1);
	W.Key("o").BeginObject(true).KeyInt("x", 1).KeyInt("y", 2).EndObject();
	W.Key("list").BeginArray();
	W.BeginObject(true).KeyInt("k", 1).EndObject();
	W.BeginObject(true).KeyInt("k", 2).EndObject();
	W.EndArray();
	W.KeyNums("n", { 1, 2, 3 }, 0);
	W.EndObject();
	const std::string& T = W.Output();
	HTS_CHECK(T.find('\n') != std::string::npos);
	HTS_CHECK(T.find("\"o\": {\"x\":1,\"y\":2}") != std::string::npos); // an inline object stays on its line
	HTS_CHECK(T.find("\n\t\"a\": 1") != std::string::npos);
	Document D;
	HTS_REQUIRE(Parses(T, D));
	HTS_CHECK_EQ(D.Size(*D.Find(D.Root, "list")), size_t(2));
	HTS_CHECK_EQ(D.Numbers(*D.Find(D.Root, "n"))[1], 2.0);
}

HTS_TEST(JsonWriter_StringEscaping)
{
	Writer W;
	W.BeginArray();
	W.Str("plain");
	W.Str("quote\" back\\ slash/ tab\t nl\n cr\r");
	W.Str(std::string("ctl\x01\x1f"));
	W.Str("\xE0\xA4\xB9\xE0\xA4\xB2"); // Devanagari stays as UTF-8
	W.Str("bad\xC0\x80 bytes");        // not well formed: replaced, so the file stays valid
	W.Str("");
	W.EndArray();
	Document D;
	HTS_REQUIRE(Parses(W.Output(), D));
	HTS_REQUIRE(D.Size(D.Root) == 6);
	HTS_CHECK_EQ(D.Text(D.Item(D.Root, 1)), std::string("quote\" back\\ slash/ tab\t nl\n cr\r"));
	HTS_CHECK_EQ(D.Text(D.Item(D.Root, 2)), std::string("ctl\x01\x1f"));
	HTS_CHECK_EQ(D.Text(D.Item(D.Root, 3)), std::string("\xE0\xA4\xB9\xE0\xA4\xB2"));
	HTS_CHECK(D.Text(D.Item(D.Root, 4)).find("\xEF\xBF\xBD") != std::string::npos);
	HTS_CHECK_EQ(D.Text(D.Item(D.Root, 5)), std::string());
}

HTS_TEST(JsonWriter_NonFiniteBecomesNullAndIsFlagged)
{
	Writer A;
	A.BeginArray().Num(1.0).Num(NoValue).Num(2.0).EndArray();
	HTS_CHECK(A.bHadNonFinite);
	HTS_CHECK_EQ(A.Output(), std::string("[1,null,2]"));

	Writer B;
	B.BeginObject().KeyNums("v", { 1.0, std::numeric_limits<double>::infinity() }).EndObject();
	HTS_CHECK(B.bHadNonFinite);
	HTS_CHECK_EQ(B.Output(), std::string("{\"v\":[1,null]}"));

	Writer C;
	C.BeginArray().Num(1.0).EndArray();
	HTS_CHECK(!C.bHadNonFinite);
}

HTS_TEST(JsonWriter_DeterministicBytes)
{
	auto Make = []()
	{
		Writer W(true);
		W.BeginObject().KeyNum("a", 1.0 / 3.0, 5).KeyNums("b", { 0.1, 0.2, 0.30000000000000004 }, 6).EndObject();
		return W.Output();
	};
	HTS_CHECK_EQ(Make(), Make());
}

HTS_TEST(JsonWriter_MisuseDoesNotCrash)
{
	Writer W;
	W.EndObject();
	W.EndArray();
	W.Key("x");               // no object open
	W.BeginArray().Key("y");  // key inside an array is ignored
	W.EndArray();
	W.Num(1.0).Str("s").Bool(false).Null();
	HTS_CHECK(!W.Output().empty());
}

// ---- randomised -----------------------------------------------------------------------------------------------------------------

HTS_TEST(JsonFuzz_NumberRoundTrip)
{
	Rng R(HtsTest::G.Seed);
	const int N = 20000 * HtsTest::G.Scale;
	for (int I = 0; I < N; ++I)
	{
		const int Kind = R.RangeInt(0, 3);
		double V = 0.0;
		if (Kind == 0) V = R.Range(-100.0, 100.0);
		else if (Kind == 1) V = R.Range(-1.0, 1.0) * std::pow(10.0, R.Range(-6.0, 6.0));
		else if (Kind == 2) V = std::round(R.Range(-5000.0, 5000.0));
		else V = R.Gaussian() * 0.001;
		const int Decimals = R.RangeInt(0, 8);
		Writer W;
		W.BeginArray().Num(V, Decimals).Num(0.0).EndArray();
		Document D;
		ParseError E;
		HTS_REQUIRE(D.Parse(W.Output(), E));
		const double Back = D.Numbers(D.Root)[0];
		const double Tol = 0.5 * std::pow(10.0, -Decimals) * 1.0001 + std::fabs(V) * 1e-15;
		if (!(std::fabs(Back - V) <= Tol))
		{
			HTS_FAIL("round trip of " + Show(V) + " with " + std::to_string(Decimals) + " decimals gave " + Show(Back));
			break;
		}
	}
}

namespace
{
	std::string SampleDocument()
	{
		Writer W(true);
		W.BeginObject();
		W.KeyStr("format", "hts_road_graph").KeyInt("version", 1).KeyBool("flag", false);
		W.Key("roads").BeginArray();
		for (int I = 0; I < 3; ++I)
		{
			W.BeginObject();
			W.KeyInt("uid", 100 + I).KeyStr("name", "R\xC3\xA9sidence \xE0\xA4\xB9").KeyNum("width", 5.5 + I, 3);
			W.KeyNums("s", { 0, 2, 4, 6.5, 8 }, 3).KeyNums("curv", { 0, 0.00123, -0.0005, 0, 0 }, 5);
			W.Key("o").BeginObject(true).KeyInt("x", 1).KeyStr("t", "a\\b\"c\n").EndObject();
			W.Key("outline").BeginArray(true).Nums({ 1, 2 }).Nums({ 3, 4 }).EndArray();
			W.EndObject();
		}
		W.EndArray();
		W.EndObject();
		return W.Output();
	}
}

HTS_TEST(JsonFuzz_MutatedDocumentsNeverCrash)
{
	const std::string Base = SampleDocument();
	{
		Document D;
		HTS_REQUIRE(Parses(Base, D)); // the unmutated sample must be valid
	}
	Rng R(HtsTest::G.Seed + 1);
	const int N = 30000 * HtsTest::G.Scale;
	static const char Punct[] = "{}[],:\"\\-+.eE0123456789tfnu \n\t";
	int Accepted = 0;
	for (int I = 0; I < N; ++I)
	{
		std::string T = Base;
		const int Edits = R.RangeInt(1, 4);
		for (int E = 0; E < Edits && !T.empty(); ++E)
		{
			const size_t Pos = static_cast<size_t>(R.RangeInt(0, static_cast<int>(T.size()) - 1));
			switch (R.RangeInt(0, 5))
			{
			case 0: T[Pos] = static_cast<char>(R.RangeInt(0, 255)); break;
			case 1: T[Pos] = Punct[R.RangeInt(0, static_cast<int>(sizeof(Punct)) - 2)]; break;
			case 2: T.erase(Pos, static_cast<size_t>(R.RangeInt(1, 12))); break;
			case 3: T.insert(Pos, 1, Punct[R.RangeInt(0, static_cast<int>(sizeof(Punct)) - 2)]); break;
			case 4: T.insert(Pos, T.substr(Pos, static_cast<size_t>(R.RangeInt(1, 30)))); break;
			default: T.resize(Pos); break;
			}
		}
		Document D;
		ParseError Err;
		if (D.Parse(T, Err))
		{
			++Accepted;
			// whatever was accepted must be walkable without trouble
			(void)D.Size(D.Root);
			if (const Value* Roads = D.Find(D.Root, "roads")) (void)D.Size(*Roads);
		}
		else
		{
			HTS_REQUIRE(Err.bFailed && Err.Line >= 1 && Err.Column >= 1 && !Err.Message.empty());
		}
	}
	HTS_CHECK_MSG(Accepted < N, "some mutations must be rejected"); // sanity: the mutations really change the text
}

HTS_TEST(JsonFuzz_RandomBytesNeverCrash)
{
	Rng R(HtsTest::G.Seed + 2);
	const int N = 40000 * HtsTest::G.Scale;
	static const char Alphabet[] = "{}[],:\"\\0123456789-+.eEtruefalsn \n\xC3\xA9\x80\xFF";
	for (int I = 0; I < N; ++I)
	{
		const int Len = R.RangeInt(0, 60);
		std::string T;
		for (int K = 0; K < Len; ++K) T.push_back(Alphabet[R.RangeInt(0, static_cast<int>(sizeof(Alphabet)) - 2)]);
		Document D;
		ParseError Err;
		(void)D.Parse(T, Err);
	}
}
