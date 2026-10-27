#include "World/Core/HtsWorldJson.h"

#include <charconv>
#include <cmath>
#include <cstring>
#include <system_error>

namespace HtsWorld
{
	namespace
	{
		const Json GJsonNull;

		struct JsonReader
		{
			static constexpr int MaxDepth = 64;

			const char* Begin = nullptr;
			const char* P = nullptr;
			const char* End = nullptr;
			int Depth = 0;
			std::string Error;

			bool Fail(const char* What)
			{
				if (Error.empty())
				{
					int Line = 1, Col = 1;
					for (const char* C = Begin; C < P && C < End; ++C)
					{
						if (*C == '\n') { ++Line; Col = 1; }
						else ++Col;
					}
					Error = "line " + std::to_string(Line) + ", column " + std::to_string(Col) + ": " + What;
				}
				return false;
			}

			void Skip()
			{
				while (P < End && (*P == ' ' || *P == '\t' || *P == '\n' || *P == '\r')) ++P;
			}

			bool Literal(const char* Word)
			{
				const size_t N = std::strlen(Word);
				if (static_cast<size_t>(End - P) < N || std::memcmp(P, Word, N) != 0) return Fail("an unknown word");
				P += N;
				return true;
			}

			bool Digit(const char* Q) const
			{
				return Q < End && *Q >= '0' && *Q <= '9';
			}

			/** The grammar of JSON is checked here (from_chars alone would take "1." and "1e"); from_chars converts what was checked. */
			bool ParseNumber(double& Out)
			{
				const char* S = P;
				const char* Q = P;
				if (Q < End && *Q == '-') ++Q;
				if (!Digit(Q)) { P = Q; return Fail("a number is expected"); }
				if (*Q == '0')
				{
					++Q;
					if (Digit(Q)) { P = Q; return Fail("a number must not start with a zero"); }
				}
				else while (Digit(Q)) ++Q;
				if (Q < End && *Q == '.')
				{
					++Q;
					if (!Digit(Q)) { P = Q; return Fail("digits are expected after the decimal point"); }
					while (Digit(Q)) ++Q;
				}
				if (Q < End && (*Q == 'e' || *Q == 'E'))
				{
					++Q;
					if (Q < End && (*Q == '+' || *Q == '-')) ++Q;
					if (!Digit(Q)) { P = Q; return Fail("digits are expected in the exponent"); }
					while (Digit(Q)) ++Q;
				}
				const std::from_chars_result R = std::from_chars(S, Q, Out);
				P = Q;
				if (R.ec != std::errc() || R.ptr != Q) return Fail("a number out of range");
				return true;
			}

			static void AppendUtf8(std::string& S, uint32_t Cp)
			{
				if (Cp < 0x80) S += static_cast<char>(Cp);
				else if (Cp < 0x800)
				{
					S += static_cast<char>(0xC0 | (Cp >> 6));
					S += static_cast<char>(0x80 | (Cp & 0x3F));
				}
				else if (Cp < 0x10000)
				{
					S += static_cast<char>(0xE0 | (Cp >> 12));
					S += static_cast<char>(0x80 | ((Cp >> 6) & 0x3F));
					S += static_cast<char>(0x80 | (Cp & 0x3F));
				}
				else
				{
					S += static_cast<char>(0xF0 | (Cp >> 18));
					S += static_cast<char>(0x80 | ((Cp >> 12) & 0x3F));
					S += static_cast<char>(0x80 | ((Cp >> 6) & 0x3F));
					S += static_cast<char>(0x80 | (Cp & 0x3F));
				}
			}

			bool Hex4(uint32_t& Out)
			{
				if (End - P < 4) return Fail("a \\u escape needs four hex digits");
				Out = 0;
				for (int I = 0; I < 4; ++I)
				{
					const char C = *P++;
					Out <<= 4;
					if (C >= '0' && C <= '9') Out |= static_cast<uint32_t>(C - '0');
					else if (C >= 'a' && C <= 'f') Out |= static_cast<uint32_t>(C - 'a' + 10);
					else if (C >= 'A' && C <= 'F') Out |= static_cast<uint32_t>(C - 'A' + 10);
					else return Fail("a \\u escape needs four hex digits");
				}
				return true;
			}

			bool ParseString(std::string& Out)
			{
				++P;   // the opening quote
				Out.clear();
				while (true)
				{
					if (P >= End) return Fail("a string is not closed");
					const unsigned char C = static_cast<unsigned char>(*P);
					if (C == '"') { ++P; return true; }
					if (C < 0x20) return Fail("a control character inside a string");
					if (C != '\\') { Out += static_cast<char>(C); ++P; continue; }
					++P;
					if (P >= End) return Fail("a string is not closed");
					switch (*P++)
					{
					case '"': Out += '"'; break;
					case '\\': Out += '\\'; break;
					case '/': Out += '/'; break;
					case 'b': Out += '\b'; break;
					case 'f': Out += '\f'; break;
					case 'n': Out += '\n'; break;
					case 'r': Out += '\r'; break;
					case 't': Out += '\t'; break;
					case 'u':
					{
						uint32_t Cp = 0;
						if (!Hex4(Cp)) return false;
						if (Cp >= 0xD800 && Cp < 0xDC00)
						{
							if (End - P < 2 || P[0] != '\\' || P[1] != 'u') return Fail("a lone surrogate");
							P += 2;
							uint32_t Lo = 0;
							if (!Hex4(Lo)) return false;
							if (Lo < 0xDC00 || Lo > 0xDFFF) return Fail("a bad surrogate pair");
							Cp = 0x10000 + ((Cp - 0xD800) << 10) + (Lo - 0xDC00);
						}
						else if (Cp >= 0xDC00 && Cp < 0xE000) return Fail("a lone surrogate");
						AppendUtf8(Out, Cp);
						break;
					}
					default: return Fail("a bad escape");
					}
				}
			}

			bool ParseValue(Json& Out)
			{
				Skip();
				if (P >= End) return Fail("a value is expected");
				switch (*P)
				{
				case '{': return ParseObject(Out);
				case '[': return ParseArray(Out);
				case '"': Out.Type = Json::Kind::String; return ParseString(Out.Text);
				case 't': Out.Type = Json::Kind::Bool; Out.bValue = true; return Literal("true");
				case 'f': Out.Type = Json::Kind::Bool; Out.bValue = false; return Literal("false");
				case 'n': Out.Type = Json::Kind::Null; return Literal("null");
				default: Out.Type = Json::Kind::Number; return ParseNumber(Out.Number);
				}
			}

			bool ParseObject(Json& Out)
			{
				if (++Depth > MaxDepth) return Fail("nested too deep");
				Out.Type = Json::Kind::Object;
				++P;
				Skip();
				if (P < End && *P == '}') { ++P; --Depth; return true; }
				while (true)
				{
					Skip();
					if (P >= End || *P != '"') return Fail("a member name is expected");
					std::string Key;
					if (!ParseString(Key)) return false;
					Skip();
					if (P >= End || *P != ':') return Fail("':' is expected");
					++P;
					Json V;
					if (!ParseValue(V)) return false;
					Out.Keys.push_back(std::move(Key));
					Out.Items.push_back(std::move(V));
					Skip();
					if (P >= End) return Fail("an object is not closed");
					if (*P == ',') { ++P; continue; }
					if (*P == '}') { ++P; --Depth; return true; }
					return Fail("',' or '}' is expected");
				}
			}

			bool ParseArray(Json& Out)
			{
				if (++Depth > MaxDepth) return Fail("nested too deep");
				Out.Type = Json::Kind::Array;
				++P;
				Skip();
				if (P < End && *P == ']') { ++P; --Depth; return true; }
				while (true)
				{
					Skip();
					if (P < End && Out.Items.empty() && (*P == '-' || (*P >= '0' && *P <= '9')))
					{
						double D = 0.0;
						if (!ParseNumber(D)) return false;
						Out.Numbers.push_back(D);
					}
					else
					{
						Json V;
						if (!ParseValue(V)) return false;
						if (!Out.Numbers.empty())
						{
							// the first non-number: the numbers read so far become items
							for (const double D : Out.Numbers)
							{
								Json N;
								N.Type = Json::Kind::Number;
								N.Number = D;
								Out.Items.push_back(std::move(N));
							}
							Out.Numbers.clear();
						}
						Out.Items.push_back(std::move(V));
					}
					Skip();
					if (P >= End) return Fail("an array is not closed");
					if (*P == ',') { ++P; continue; }
					if (*P == ']') { ++P; --Depth; return true; }
					return Fail("',' or ']' is expected");
				}
			}
		};
	}

	const Json* Json::Find(std::string_view Key) const
	{
		if (Type != Kind::Object) return nullptr;
		for (size_t I = 0; I < Keys.size(); ++I)
			if (Keys[I] == Key) return &Items[I];
		return nullptr;
	}

	const Json& Json::At(size_t I) const
	{
		return Type == Kind::Array && I < Items.size() ? Items[I] : GJsonNull;
	}

	double Json::NumberAt(size_t I, double Default) const
	{
		if (Type != Kind::Array) return Default;
		if (!Numbers.empty()) return I < Numbers.size() ? Numbers[I] : Default;
		return I < Items.size() && Items[I].IsNumber() ? Items[I].Number : Default;
	}

	double Json::NumberOr(std::string_view Key, double Default) const
	{
		const Json* V = Find(Key);
		return V && V->IsNumber() ? V->Number : Default;
	}

	std::string Json::StringOr(std::string_view Key, std::string_view Default) const
	{
		const Json* V = Find(Key);
		return V && V->IsString() ? V->Text : std::string(Default);
	}

	bool Json::BoolOr(std::string_view Key, bool Default) const
	{
		const Json* V = Find(Key);
		return V && V->IsBool() ? V->bValue : Default;
	}

	bool ParseJson(std::string_view Text, Json& Out, std::string& Error)
	{
		Out = Json();
		Error.clear();
		JsonReader R;
		R.Begin = Text.data();
		R.P = Text.data();
		R.End = Text.data() + Text.size();
		if (Text.size() >= 3 && static_cast<unsigned char>(Text[0]) == 0xEF && static_cast<unsigned char>(Text[1]) == 0xBB && static_cast<unsigned char>(Text[2]) == 0xBF) R.P += 3;
		if (!R.ParseValue(Out))
		{
			Error = R.Error;
			return false;
		}
		R.Skip();
		if (R.P != R.End)
		{
			R.Fail("text after the value");
			Error = R.Error;
			return false;
		}
		return true;
	}

	void JsonWriter::Comma()
	{
		if (bAfterKey)
		{
			bAfterKey = false;
			return;
		}
		if (!Fresh.empty())
		{
			if (!Fresh.back()) Out += ',';
			Fresh.back() = false;
		}
	}

	void JsonWriter::WriteString(std::string_view S)
	{
		static const char* Hex = "0123456789abcdef";
		Out += '"';
		for (const char Ch : S)
		{
			const unsigned char C = static_cast<unsigned char>(Ch);
			if (C == '"') Out += "\\\"";
			else if (C == '\\') Out += "\\\\";
			else if (C == '\n') Out += "\\n";
			else if (C == '\r') Out += "\\r";
			else if (C == '\t') Out += "\\t";
			else if (C < 0x20)
			{
				Out += "\\u00";
				Out += Hex[C >> 4];
				Out += Hex[C & 15];
			}
			else Out += Ch;
		}
		Out += '"';
	}

	JsonWriter& JsonWriter::BeginObject() { Comma(); Out += '{'; Fresh.push_back(true); return *this; }
	JsonWriter& JsonWriter::EndObject() { Out += '}'; if (!Fresh.empty()) Fresh.pop_back(); return *this; }
	JsonWriter& JsonWriter::BeginArray() { Comma(); Out += '['; Fresh.push_back(true); return *this; }
	JsonWriter& JsonWriter::EndArray() { Out += ']'; if (!Fresh.empty()) Fresh.pop_back(); return *this; }

	JsonWriter& JsonWriter::Key(std::string_view Name)
	{
		Comma();
		WriteString(Name);
		Out += ':';
		bAfterKey = true;
		return *this;
	}

	JsonWriter& JsonWriter::Str(std::string_view S) { Comma(); WriteString(S); return *this; }

	JsonWriter& JsonWriter::Num(double V)
	{
		Comma();
		if (!std::isfinite(V))
		{
			Out += "null";
			return *this;
		}
		char Buf[40];
		const std::to_chars_result R = std::to_chars(Buf, Buf + sizeof(Buf), V);
		Out.append(Buf, R.ptr);
		return *this;
	}

	JsonWriter& JsonWriter::Int(int64_t V) { Comma(); Out += std::to_string(V); return *this; }
	JsonWriter& JsonWriter::Bool(bool B) { Comma(); Out += B ? "true" : "false"; return *this; }

	JsonWriter& JsonWriter::Value(const Json& J)
	{
		switch (J.Type)
		{
		case Json::Kind::Bool: return Bool(J.bValue);
		case Json::Kind::Number: return Num(J.Number);
		case Json::Kind::String: return Str(J.Text);
		case Json::Kind::Array:
			BeginArray();
			for (const double N : J.Numbers) Num(N);
			for (const Json& Item : J.Items) Value(Item);
			return EndArray();
		case Json::Kind::Object:
			BeginObject();
			for (size_t I = 0; I < J.Items.size() && I < J.Keys.size(); ++I) Key(J.Keys[I]).Value(J.Items[I]);
			return EndObject();
		default: Comma(); Out += "null"; return *this;
		}
	}
}
