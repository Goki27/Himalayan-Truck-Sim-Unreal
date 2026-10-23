#pragma once

// Plain-C++ JSON for the sign stage (HtsSigns*.cpp): no engine types, so the same files build in the plugin and in the standalone test program (Tests/SignsCore).
// A small DOM tuned for the big files of the map: an array of numbers is ONE flat vector (Nums), an array of equal-length number arrays (a polyline) is ONE flat matrix (Mat),
// so the 25 MB prepared network costs about its own size in memory. Numbers are read with std::from_chars (correctly rounded, like Python's json), strings are UTF-8.

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace HtsSigns
{
	struct JValue
	{
		enum class Kind : uint8_t { Null, Bool, Num, Str, Nums, Mat, Arr, Obj };
		Kind K = Kind::Null;
		bool B = false;
		double N = 0.0;
		bool IsInt = false;                                  // Num written without a fraction (kept for the output: 12 stays 12, 12.0 stays 12.0)
		std::string S;
		std::vector<double> V;                               // Nums: the numbers; Mat: Rows * Stride numbers
		int Stride = 0;                                      // Mat: numbers per row
		std::vector<JValue> A;                               // Arr: elements
		std::vector<std::pair<std::string, JValue>> O;       // Obj: members in file order

		static JValue Int(long long Val) { JValue R; R.K = Kind::Num; R.N = static_cast<double>(Val); R.IsInt = true; return R; }
		static JValue Dbl(double Val) { JValue R; R.K = Kind::Num; R.N = Val; return R; }
		static JValue Text(const std::string& Val) { JValue R; R.K = Kind::Str; R.S = Val; return R; }
		static JValue Bool(bool Val) { JValue R; R.K = Kind::Bool; R.B = Val; return R; }
		static JValue Array() { JValue R; R.K = Kind::Arr; return R; }
		static JValue Object() { JValue R; R.K = Kind::Obj; return R; }
		JValue& Add(const char* Key, JValue Val) { O.emplace_back(Key, std::move(Val)); return *this; }       // objects
		JValue& Push(JValue Val) { A.push_back(std::move(Val)); return *this; }                                // arrays

		bool IsNum() const { return K == Kind::Num; }
		bool IsStr() const { return K == Kind::Str; }
		bool IsObj() const { return K == Kind::Obj; }
		/** Number of elements of an array of any of the three array kinds. */
		size_t Size() const;
		const JValue* Get(const char* Key) const;            // object member or nullptr
		double Num(const char* Key, double Default) const;   // member as number (bools count as 0 / 1), else Default
		std::string Str(const char* Key) const;              // member as string, else empty
		bool Flag(const char* Key) const;                    // member as bool (numbers: non-zero), else false
	};

	/** Parses a whole JSON text. Returns false and sets Error (with the byte offset) on a syntax error. */
	bool ParseJson(const char* Text, size_t Length, JValue& Out, std::string& Error);

	/** Writes a value the way Python's json.dump does: Indent0 = one item per line without indentation (indent=0), otherwise one line with ", " and ": " separators. Strings stay UTF-8. */
	void Serialize(const JValue& V, std::string& Out, bool Indent0);

	/** A number of a document as an integer: -1 when it is not a number or too big for the type (a cast of such a double is undefined). */
	inline int64_t ToInt64(double V) { return std::fabs(V) < 9.0e15 ? static_cast<int64_t>(V) : -1; }
	inline int ToInt(double V) { return std::fabs(V) < 2.0e9 ? static_cast<int>(V) : -1; }

	/** A file name given as UTF-8 text (as the Editor passes them) as a path: on Windows a narrow file name is read as the ANSI code page, so every file access goes through this. */
	std::filesystem::path Path8(const std::string& Utf8);
	std::string Utf8Of(const std::filesystem::path& P);               // and back

	/** Reads a file into a string. */
	bool ReadFile(const std::string& Path, std::string& Out);
	bool WriteFile(const std::string& Path, const std::string& Text);

	/** Output helpers in the number format of Python's json module (shortest round-trip digits, integral doubles with ".0"). */
	void AppendDouble(std::string& Out, double V);
	void AppendInt(std::string& Out, int64_t V);
	void AppendString(std::string& Out, const std::string& S);   // raw UTF-8, only the JSON escapes
}
