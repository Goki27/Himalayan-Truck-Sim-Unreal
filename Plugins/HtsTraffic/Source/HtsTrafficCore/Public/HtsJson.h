#pragma once

// Small strict JSON reader and writer for the road graph file and for tests. The reader never trusts its input: bad text
// returns an error with line and column, never a crash; nesting is limited; the numbers of an array that holds only numbers are
// stored compactly (the road graph has about ten million of them).

#include "HtsCoreTypes.h"

#include <string>
#include <string_view>

namespace Hts::Json
{
	enum class Kind : uint8_t
	{
		Null,
		Bool,
		Number,
		String,
		Array,    // general array (items are values); an empty array [] is always this kind
		Object,
		NumArray, // array of one or more numbers only
	};

	struct Value
	{
		Kind Type = Kind::Null;
		uint32_t Index = 0; // String: Strings, Array: Arrays, Object: Objects, NumArray: NumArrays
		double Num = 0.0;   // Number; Bool is 0 or 1
	};

	struct Member
	{
		uint32_t KeyIndex = 0; // into Document::Strings
		Value Val;
	};

	struct ParseOptions
	{
		int MaxDepth = 64;
		/** Arrays of numbers and other values together ([0.0, 151.9, "open", -0.19], graph v2's edge runs) are read as general arrays (the numbers as Number
		 *  items). Off: such an array is a parse error, the road_graph.json rule (every array there is all numbers or no numbers). */
		bool bAllowMixedArrays = false;
	};

	struct ParseError
	{
		bool bFailed = false;
		std::string Message;
		int Line = 0;
		int Column = 0;
		size_t Offset = 0;

		std::string ToString() const;
	};

	class Document
	{
	public:
		Value Root;
		std::vector<std::string> Strings;
		std::vector<std::vector<Value>> Arrays;
		std::vector<std::vector<Member>> Objects;
		std::vector<std::vector<double>> NumArrays;

		/** Parses Text (UTF-8, an optional byte order mark is skipped). On failure the document is empty and OutError says where. */
		bool Parse(std::string_view Text, ParseError& OutError, const ParseOptions& Options = ParseOptions());
		void Clear();

		// All accessors are total: a value of the wrong kind gives an empty or default result.
		bool IsObject(const Value& V) const { return V.Type == Kind::Object; }
		bool IsString(const Value& V) const { return V.Type == Kind::String; }
		bool IsNumber(const Value& V) const { return V.Type == Kind::Number; }
		bool IsBool(const Value& V) const { return V.Type == Kind::Bool; }
		/** True for an array of numbers, including the empty array. */
		bool IsNumberArray(const Value& V) const { return V.Type == Kind::NumArray || (V.Type == Kind::Array && Arrays[V.Index].empty()); }
		/** True for an array that is not a number array, or the empty array. */
		bool IsItemArray(const Value& V) const { return V.Type == Kind::Array; }

		/** The member with this key of an object, or nullptr. */
		const Value* Find(const Value& Obj, std::string_view Key) const;
		/** Number of members, items or numbers; 0 for anything else. */
		size_t Size(const Value& V) const;
		/** Item of a general array; a shared Null value when out of range or not an array. */
		const Value& Item(const Value& Arr, size_t I) const;
		/** The numbers of a number array (empty for an empty array or another kind). */
		const std::vector<double>& Numbers(const Value& V) const;
		/** The text of a string value ("" for another kind). */
		const std::string& Text(const Value& V) const;
		/** The key of the I-th member of an object ("" when out of range). */
		const std::string& KeyAt(const Value& Obj, size_t I) const;
		const Value& MemberAt(const Value& Obj, size_t I) const;
	};

	/** Writes JSON text with a fixed, reproducible layout. Numbers are fixed point with the given decimals, trailing zeros trimmed. */
	class Writer
	{
	public:
		explicit Writer(bool bInPretty = false) : bPretty(bInPretty) {}

		Writer& BeginObject(bool bInline = false);
		Writer& EndObject();
		Writer& BeginArray(bool bInline = false);
		Writer& EndArray();
		Writer& Key(std::string_view Name);

		Writer& Str(std::string_view S);
		Writer& Num(double V, int Decimals = 3);
		Writer& Int(int64_t V);
		Writer& Bool(bool B);
		Writer& Null();
		/** A whole array of numbers on one line. */
		Writer& Nums(const std::vector<double>& V, int Decimals = 3);
		Writer& Ints(const std::vector<int>& V);

		/** key + value helpers */
		Writer& KeyStr(std::string_view Name, std::string_view S) { return Key(Name).Str(S); }
		Writer& KeyNum(std::string_view Name, double V, int Decimals = 3) { return Key(Name).Num(V, Decimals); }
		Writer& KeyInt(std::string_view Name, int64_t V) { return Key(Name).Int(V); }
		Writer& KeyBool(std::string_view Name, bool B) { return Key(Name).Bool(B); }
		Writer& KeyNums(std::string_view Name, const std::vector<double>& V, int Decimals = 3) { return Key(Name).Nums(V, Decimals); }
		Writer& KeyInts(std::string_view Name, const std::vector<int>& V) { return Key(Name).Ints(V); }

		const std::string& Output() const { return Text; }
		std::string& MutableOutput() { return Text; }
		/** True when a number that was not finite had to be written as null. */
		bool bHadNonFinite = false;

	private:
		struct Level
		{
			bool bArray = false;
			bool bInline = false;
			int Count = 0;
		};
		void BeforeValue();
		void Newline(int Depth);
		void Push(bool bArray, bool bInline);
		void Pop();

		std::string Text;
		std::vector<Level> Stack;
		bool bPretty = false;
		bool bAfterKey = false;
	};

	/** Formats a number the way Writer::Num does (fixed point, trailing zeros trimmed, "-0" becomes "0"). */
	std::string FormatNumber(double V, int Decimals);
}
