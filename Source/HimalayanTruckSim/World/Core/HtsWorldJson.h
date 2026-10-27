// Small strict JSON reader and writer of the world map core: world_map.json, progress_rules.json, the progress save, GeoJSON outlines and the road files of the tests.
// No Unreal types, so the game and the standalone tests (Tests/WorldCore) read every file with the same code. Bad text returns an error with line and column, never a crash;
// nesting is limited; an array that holds only numbers is stored as plain doubles (the road network of the tests has about a million of them).
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace HtsWorld
{
	class Json
	{
	public:
		enum class Kind : uint8_t { Null, Bool, Number, String, Array, Object };

		Kind Type = Kind::Null;
		bool bValue = false;
		double Number = 0.0;
		std::string Text;
		std::vector<Json> Items;        // array items, or the values of an object
		std::vector<std::string> Keys;  // object keys, parallel to Items
		std::vector<double> Numbers;    // an array of numbers only lives here and Items stays empty

		bool IsObject() const { return Type == Kind::Object; }
		bool IsArray() const { return Type == Kind::Array; }
		bool IsNumber() const { return Type == Kind::Number; }
		bool IsString() const { return Type == Kind::String; }
		bool IsBool() const { return Type == Kind::Bool; }
		/** Number of items, numbers or members (0 for anything else). */
		size_t Size() const { return Type == Kind::Array || Type == Kind::Object ? Items.size() + Numbers.size() : 0; }
		/** The member of an object (the first one when a key repeats), or nullptr. */
		const Json* Find(std::string_view Key) const;
		/** Item I of an array that holds anything but numbers (a shared Null when out of range; use NumberAt for numbers). */
		const Json& At(size_t I) const;
		/** The I-th number of an array, whether it holds only numbers or mixed items; Default when it is not a number. */
		double NumberAt(size_t I, double Default = 0.0) const;
		double NumberOr(std::string_view Key, double Default) const;
		std::string StringOr(std::string_view Key, std::string_view Default = std::string_view()) const;
		bool BoolOr(std::string_view Key, bool Default) const;
	};

	/** Parses UTF-8 text (a byte order mark is skipped). False with Error = "line L, column C: what" when the text is not valid JSON; Out is then unspecified. */
	bool ParseJson(std::string_view Text, Json& Out, std::string& Error);

	/** Writes compact JSON. Numbers use the shortest text that reads back as the same double, a number that is not finite is written as null. */
	class JsonWriter
	{
	public:
		JsonWriter& BeginObject();
		JsonWriter& EndObject();
		JsonWriter& BeginArray();
		JsonWriter& EndArray();
		JsonWriter& Key(std::string_view Name);
		JsonWriter& Str(std::string_view S);
		JsonWriter& Num(double V);
		JsonWriter& Int(int64_t V);
		JsonWriter& Bool(bool B);
		/** A whole parsed value (object, array, ...) as it was read: for carrying a part of a file whose keys this code does not know. */
		JsonWriter& Value(const Json& J);
		const std::string& Output() const { return Out; }

	private:
		void Comma();
		void WriteString(std::string_view S);

		std::string Out;
		std::vector<bool> Fresh;   // per open object or array: nothing written into it yet
		bool bAfterKey = false;
	};
}
