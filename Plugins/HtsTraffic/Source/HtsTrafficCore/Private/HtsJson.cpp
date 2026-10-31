#include "HtsJson.h"

#include <algorithm>
#include <charconv>

namespace Hts::Json
{
	namespace
	{
		const Value NullValue;
		const std::vector<double> NoNumbers;
		const std::string NoText;

		/** Length of the well-formed UTF-8 sequence starting at P (1 to 4), or 0 when it is not well formed (overlong, surrogate, too large, cut off). */
		int Utf8Length(const char* P, const char* End)
		{
			const unsigned char C = static_cast<unsigned char>(*P);
			if (C < 0x80) return 1;
			int Len;
			unsigned char Lo = 0x80, Hi = 0xBF;
			if (C >= 0xC2 && C <= 0xDF) Len = 2;
			else if (C == 0xE0) { Len = 3; Lo = 0xA0; }
			else if (C == 0xED) { Len = 3; Hi = 0x9F; }
			else if (C >= 0xE1 && C <= 0xEF) Len = 3;
			else if (C == 0xF0) { Len = 4; Lo = 0x90; }
			else if (C == 0xF4) { Len = 4; Hi = 0x8F; }
			else if (C >= 0xF1 && C <= 0xF3) Len = 4;
			else return 0;
			if (End - P < Len) return 0;
			const unsigned char C1 = static_cast<unsigned char>(P[1]);
			if (C1 < Lo || C1 > Hi) return 0;
			for (int I = 2; I < Len; ++I)
			{
				const unsigned char Cn = static_cast<unsigned char>(P[I]);
				if (Cn < 0x80 || Cn > 0xBF) return 0;
			}
			return Len;
		}

		void AppendUtf8(std::string& Out, uint32_t Cp)
		{
			if (Cp < 0x80u)
			{
				Out.push_back(static_cast<char>(Cp));
			}
			else if (Cp < 0x800u)
			{
				Out.push_back(static_cast<char>(0xC0u | (Cp >> 6u)));
				Out.push_back(static_cast<char>(0x80u | (Cp & 0x3Fu)));
			}
			else if (Cp < 0x10000u)
			{
				Out.push_back(static_cast<char>(0xE0u | (Cp >> 12u)));
				Out.push_back(static_cast<char>(0x80u | ((Cp >> 6u) & 0x3Fu)));
				Out.push_back(static_cast<char>(0x80u | (Cp & 0x3Fu)));
			}
			else
			{
				Out.push_back(static_cast<char>(0xF0u | (Cp >> 18u)));
				Out.push_back(static_cast<char>(0x80u | ((Cp >> 12u) & 0x3Fu)));
				Out.push_back(static_cast<char>(0x80u | ((Cp >> 6u) & 0x3Fu)));
				Out.push_back(static_cast<char>(0x80u | (Cp & 0x3Fu)));
			}
		}

		bool IsDigit(char C) { return C >= '0' && C <= '9'; }

		struct Parser
		{
			Document& Doc;
			const char* Begin;
			const char* P;
			const char* End;
			int MaxDepth;
			std::string Message;
			const char* ErrorAt = nullptr;
			bool bMixed = false; // ParseOptions::bAllowMixedArrays

			bool Fail(const char* Text, const char* At = nullptr)
			{
				if (ErrorAt == nullptr)
				{
					Message = Text;
					ErrorAt = At != nullptr ? At : P;
				}
				return false;
			}

			void SkipWs()
			{
				while (P < End && (*P == ' ' || *P == '\t' || *P == '\n' || *P == '\r')) ++P;
			}

			bool AddString(std::string&& S, uint32_t& OutIndex)
			{
				if (Doc.Strings.size() >= 0xFFFFFFF0u) return Fail("too many strings");
				OutIndex = static_cast<uint32_t>(Doc.Strings.size());
				Doc.Strings.push_back(std::move(S));
				return true;
			}

			bool ParseDocument(Value& Out)
			{
				if (End - P >= 3 && static_cast<unsigned char>(P[0]) == 0xEF && static_cast<unsigned char>(P[1]) == 0xBB && static_cast<unsigned char>(P[2]) == 0xBF) P += 3;
				SkipWs();
				if (P >= End) return Fail("empty input, a value was expected");
				if (!ParseValue(Out, 0)) return false;
				SkipWs();
				if (P < End) return Fail("unexpected text after the end of the value");
				return true;
			}

			bool ParseLiteral(const char* Word, Kind K, double Num, Value& Out)
			{
				const char* Q = P;
				for (const char* W = Word; *W; ++W, ++Q)
					if (Q >= End || *Q != *W) return Fail("invalid literal (true, false and null are lower case)");
				P = Q;
				Out.Type = K;
				Out.Num = Num;
				return true;
			}

			bool ParseValue(Value& Out, int Depth)
			{
				if (P >= End) return Fail("unexpected end of input, a value was expected");
				const char C = *P;
				switch (C)
				{
				case '{': return ParseObject(Out, Depth + 1);
				case '[': return ParseArray(Out, Depth + 1);
				case '"':
				{
					std::string S;
					if (!ParseString(S)) return false;
					Out.Type = Kind::String;
					return AddString(std::move(S), Out.Index);
				}
				case 't': return ParseLiteral("true", Kind::Bool, 1.0, Out);
				case 'f': return ParseLiteral("false", Kind::Bool, 0.0, Out);
				case 'n': return ParseLiteral("null", Kind::Null, 0.0, Out);
				default: break;
				}
				if (C == '-' || IsDigit(C))
				{
					double V = 0.0;
					if (!ParseNumber(V)) return false;
					Out.Type = Kind::Number;
					Out.Num = V;
					return true;
				}
				return Fail("unexpected character, a value was expected");
			}

			bool ParseNumber(double& Out)
			{
				const char* Start = P;
				const char* Q = P;
				if (Q < End && *Q == '-') ++Q;
				if (Q >= End) return Fail("a digit was expected after '-'", Start);
				if (*Q == '0')
				{
					++Q;
					if (Q < End && IsDigit(*Q)) return Fail("a number must not have leading zeros", Start);
				}
				else if (*Q >= '1' && *Q <= '9')
				{
					while (Q < End && IsDigit(*Q)) ++Q;
				}
				else
				{
					return Fail("a digit was expected", Q);
				}
				if (Q < End && *Q == '.')
				{
					++Q;
					const char* D = Q;
					while (Q < End && IsDigit(*Q)) ++Q;
					if (Q == D) return Fail("a digit is needed after the decimal point", Q);
				}
				if (Q < End && (*Q == 'e' || *Q == 'E'))
				{
					++Q;
					if (Q < End && (*Q == '+' || *Q == '-')) ++Q;
					const char* D = Q;
					while (Q < End && IsDigit(*Q)) ++Q;
					if (Q == D) return Fail("a digit is needed in the exponent", Q);
				}
				double V = 0.0;
				const std::from_chars_result R = std::from_chars(Start, Q, V);
				if (R.ec == std::errc::result_out_of_range) return Fail("number out of range", Start);
				if (R.ec != std::errc() || R.ptr != Q) return Fail("invalid number", Start);
				if (!IsFinite(V)) return Fail("number is not finite", Start);
				if (V == 0.0) V = 0.0; // drops the sign of -0
				P = Q;
				Out = V;
				return true;
			}

			int ParseHex4()
			{
				if (End - P < 4) return -1;
				int V = 0;
				for (int I = 0; I < 4; ++I)
				{
					const char C = P[I];
					int D;
					if (C >= '0' && C <= '9') D = C - '0';
					else if (C >= 'a' && C <= 'f') D = 10 + (C - 'a');
					else if (C >= 'A' && C <= 'F') D = 10 + (C - 'A');
					else return -1;
					V = V * 16 + D;
				}
				P += 4;
				return V;
			}

			bool ParseString(std::string& Out)
			{
				const char* Start = P;
				++P; // opening quote
				Out.clear();
				for (;;)
				{
					if (P >= End) return Fail("unterminated string", Start);
					const unsigned char C = static_cast<unsigned char>(*P);
					if (C == '"')
					{
						++P;
						return true;
					}
					if (C < 0x20) return Fail("control character inside a string");
					if (C == '\\')
					{
						++P;
						if (P >= End) return Fail("unterminated string", Start);
						const char E = *P++;
						switch (E)
						{
						case '"': Out.push_back('"'); break;
						case '\\': Out.push_back('\\'); break;
						case '/': Out.push_back('/'); break;
						case 'b': Out.push_back('\b'); break;
						case 'f': Out.push_back('\f'); break;
						case 'n': Out.push_back('\n'); break;
						case 'r': Out.push_back('\r'); break;
						case 't': Out.push_back('\t'); break;
						case 'u':
						{
							const int U = ParseHex4();
							if (U < 0) return Fail("invalid \\u escape");
							if (U == 0) return Fail("\\u0000 is not allowed");
							uint32_t Cp = static_cast<uint32_t>(U);
							if (U >= 0xD800 && U <= 0xDBFF)
							{
								if (End - P >= 6 && P[0] == '\\' && P[1] == 'u')
								{
									P += 2;
									const int L = ParseHex4();
									if (L < 0xDC00 || L > 0xDFFF) return Fail("a high surrogate must be followed by a low surrogate");
									Cp = 0x10000u + ((static_cast<uint32_t>(U) - 0xD800u) << 10u) + (static_cast<uint32_t>(L) - 0xDC00u);
								}
								else
								{
									return Fail("a high surrogate must be followed by a low surrogate");
								}
							}
							else if (U >= 0xDC00 && U <= 0xDFFF)
							{
								return Fail("a low surrogate without a high surrogate");
							}
							AppendUtf8(Out, Cp);
							break;
						}
						default:
							return Fail("invalid escape sequence", P - 1);
						}
						continue;
					}
					if (C < 0x80)
					{
						Out.push_back(static_cast<char>(C));
						++P;
						continue;
					}
					const int Len = Utf8Length(P, End);
					if (Len == 0) return Fail("invalid UTF-8 in a string");
					Out.append(P, static_cast<size_t>(Len));
					P += Len;
				}
			}

			bool ParseArray(Value& Out, int Depth)
			{
				if (Depth > MaxDepth) return Fail("nesting is too deep");
				++P; // '['
				SkipWs();
				if (P >= End) return Fail("unexpected end of input inside an array");
				if (*P == ']')
				{
					++P;
					Out.Type = Kind::Array;
					Out.Index = static_cast<uint32_t>(Doc.Arrays.size());
					Doc.Arrays.emplace_back();
					return true;
				}
				std::vector<Value> Items;
				if (*P == '-' || IsDigit(*P))
				{
					std::vector<double> Nums;
					bool bGoMixed = false;
					for (;;)
					{
						double V = 0.0;
						if (!ParseNumber(V)) return false;
						Nums.push_back(V);
						SkipWs();
						if (P >= End) return Fail("unexpected end of input inside an array");
						if (*P == ',')
						{
							++P;
							SkipWs();
							if (P >= End) return Fail("unexpected end of input inside an array");
							if (*P == ']') return Fail("trailing comma in an array");
							if (*P != '-' && !IsDigit(*P))
							{
								if (!bMixed) return Fail("an array holds only numbers or no numbers at all (mixed array)");
								bGoMixed = true; // the numbers so far become items, the rest is read as a general array
								break;
							}
							continue;
						}
						if (*P == ']')
						{
							++P;
							break;
						}
						return Fail("expected ',' or ']' in an array");
					}
					if (!bGoMixed)
					{
						Out.Type = Kind::NumArray;
						Out.Index = static_cast<uint32_t>(Doc.NumArrays.size());
						Doc.NumArrays.push_back(std::move(Nums));
						return true;
					}
					for (const double N : Nums)
					{
						Value Nv;
						Nv.Type = Kind::Number;
						Nv.Num = N;
						Items.push_back(Nv);
					}
				}
				for (;;)
				{
					Value V;
					if (!ParseValue(V, Depth)) return false;
					if (V.Type == Kind::Number && !bMixed) return Fail("an array holds only numbers or no numbers at all (mixed array)");
					Items.push_back(V);
					SkipWs();
					if (P >= End) return Fail("unexpected end of input inside an array");
					if (*P == ',')
					{
						++P;
						SkipWs();
						if (P < End && *P == ']') return Fail("trailing comma in an array");
						continue;
					}
					if (*P == ']')
					{
						++P;
						break;
					}
					return Fail("expected ',' or ']' in an array");
				}
				Out.Type = Kind::Array;
				Out.Index = static_cast<uint32_t>(Doc.Arrays.size());
				Doc.Arrays.push_back(std::move(Items));
				return true;
			}

			bool HasDuplicateKey(const std::vector<Member>& Members, std::string& OutKey) const
			{
				const size_t N = Members.size();
				if (N <= 16)
				{
					for (size_t I = 1; I < N; ++I)
						for (size_t J = 0; J < I; ++J)
							if (Doc.Strings[Members[I].KeyIndex] == Doc.Strings[Members[J].KeyIndex])
							{
								OutKey = Doc.Strings[Members[I].KeyIndex];
								return true;
							}
					return false;
				}
				std::vector<uint32_t> Order(N);
				for (size_t I = 0; I < N; ++I) Order[I] = Members[I].KeyIndex;
				std::sort(Order.begin(), Order.end(), [this](uint32_t A, uint32_t B) { return Doc.Strings[A] < Doc.Strings[B]; });
				for (size_t I = 1; I < N; ++I)
					if (Doc.Strings[Order[I]] == Doc.Strings[Order[I - 1]])
					{
						OutKey = Doc.Strings[Order[I]];
						return true;
					}
				return false;
			}

			bool ParseObject(Value& Out, int Depth)
			{
				if (Depth > MaxDepth) return Fail("nesting is too deep");
				++P; // '{'
				SkipWs();
				std::vector<Member> Members;
				if (P < End && *P == '}')
				{
					++P;
				}
				else
				{
					for (;;)
					{
						SkipWs();
						if (P >= End) return Fail("unexpected end of input inside an object");
						if (*P == '}') return Fail("trailing comma in an object");
						if (*P != '"') return Fail("an object key must be a string in double quotes");
						std::string Key;
						if (!ParseString(Key)) return false;
						SkipWs();
						if (P >= End || *P != ':') return Fail("expected ':' after an object key");
						++P;
						SkipWs();
						Member M;
						if (!ParseValue(M.Val, Depth)) return false;
						if (!AddString(std::move(Key), M.KeyIndex)) return false;
						Members.push_back(M);
						SkipWs();
						if (P >= End) return Fail("unexpected end of input inside an object");
						if (*P == ',')
						{
							++P;
							continue;
						}
						if (*P == '}')
						{
							++P;
							break;
						}
						return Fail("expected ',' or '}' in an object");
					}
					std::string Dup;
					if (HasDuplicateKey(Members, Dup)) return Fail(("duplicate key \"" + Dup + "\" in an object").c_str(), P - 1);
				}
				Out.Type = Kind::Object;
				Out.Index = static_cast<uint32_t>(Doc.Objects.size());
				Doc.Objects.push_back(std::move(Members));
				return true;
			}
		};
	}

	std::string ParseError::ToString() const
	{
		if (!bFailed) return "no error";
		return "line " + std::to_string(Line) + ", column " + std::to_string(Column) + ": " + Message;
	}

	void Document::Clear()
	{
		Root = Value();
		Strings.clear();
		Arrays.clear();
		Objects.clear();
		NumArrays.clear();
	}

	bool Document::Parse(std::string_view Text, ParseError& OutError, const ParseOptions& Options)
	{
		Clear();
		OutError = ParseError();
		Parser Ps{ *this, Text.data(), Text.data(), Text.data() + Text.size(), Options.MaxDepth < 1 ? 1 : Options.MaxDepth, std::string(), nullptr };
		Ps.bMixed = Options.bAllowMixedArrays;
		Value NewRoot;
		if (!Ps.ParseDocument(NewRoot))
		{
			const size_t Offset = Ps.ErrorAt != nullptr ? static_cast<size_t>(Ps.ErrorAt - Ps.Begin) : 0u;
			int Line = 1, Col = 1;
			for (size_t I = 0; I < Offset && I < Text.size(); ++I)
			{
				if (Text[I] == '\n')
				{
					++Line;
					Col = 1;
				}
				else
				{
					++Col;
				}
			}
			OutError.bFailed = true;
			OutError.Message = Ps.Message;
			OutError.Line = Line;
			OutError.Column = Col;
			OutError.Offset = Offset;
			Clear();
			return false;
		}
		Root = NewRoot;
		return true;
	}

	const Value* Document::Find(const Value& Obj, std::string_view Key) const
	{
		if (Obj.Type != Kind::Object || Obj.Index >= Objects.size()) return nullptr;
		for (const Member& M : Objects[Obj.Index])
			if (Strings[M.KeyIndex] == Key) return &M.Val;
		return nullptr;
	}

	size_t Document::Size(const Value& V) const
	{
		switch (V.Type)
		{
		case Kind::Array: return V.Index < Arrays.size() ? Arrays[V.Index].size() : 0u;
		case Kind::Object: return V.Index < Objects.size() ? Objects[V.Index].size() : 0u;
		case Kind::NumArray: return V.Index < NumArrays.size() ? NumArrays[V.Index].size() : 0u;
		default: return 0u;
		}
	}

	const Value& Document::Item(const Value& Arr, size_t I) const
	{
		if (Arr.Type != Kind::Array || Arr.Index >= Arrays.size() || I >= Arrays[Arr.Index].size()) return NullValue;
		return Arrays[Arr.Index][I];
	}

	const std::vector<double>& Document::Numbers(const Value& V) const
	{
		if (V.Type != Kind::NumArray || V.Index >= NumArrays.size()) return NoNumbers;
		return NumArrays[V.Index];
	}

	const std::string& Document::Text(const Value& V) const
	{
		if (V.Type != Kind::String || V.Index >= Strings.size()) return NoText;
		return Strings[V.Index];
	}

	const std::string& Document::KeyAt(const Value& Obj, size_t I) const
	{
		if (Obj.Type != Kind::Object || Obj.Index >= Objects.size() || I >= Objects[Obj.Index].size()) return NoText;
		return Strings[Objects[Obj.Index][I].KeyIndex];
	}

	const Value& Document::MemberAt(const Value& Obj, size_t I) const
	{
		if (Obj.Type != Kind::Object || Obj.Index >= Objects.size() || I >= Objects[Obj.Index].size()) return NullValue;
		return Objects[Obj.Index][I].Val;
	}

	// ---- writer ---------------------------------------------------------------------------------------------------------------

	std::string FormatNumber(double V, int Decimals)
	{
		if (!IsFinite(V)) return "null";
		const int D = ClampInt(Decimals, 0, 17);
		char Buf[512];
		const std::to_chars_result R = std::to_chars(Buf, Buf + sizeof(Buf), V, std::chars_format::fixed, D);
		if (R.ec != std::errc()) return "null";
		std::string S(Buf, R.ptr);
		if (S.find('.') != std::string::npos)
		{
			while (!S.empty() && S.back() == '0') S.pop_back();
			if (!S.empty() && S.back() == '.') S.pop_back();
		}
		if (S == "-0") S = "0";
		return S;
	}

	namespace
	{
		void AppendQuoted(std::string& Out, std::string_view S)
		{
			Out.push_back('"');
			const char* P = S.data();
			const char* End = S.data() + S.size();
			while (P < End)
			{
				const unsigned char C = static_cast<unsigned char>(*P);
				if (C == '"') { Out += "\\\""; ++P; }
				else if (C == '\\') { Out += "\\\\"; ++P; }
				else if (C == '\n') { Out += "\\n"; ++P; }
				else if (C == '\r') { Out += "\\r"; ++P; }
				else if (C == '\t') { Out += "\\t"; ++P; }
				else if (C < 0x20)
				{
					static const char Hex[] = "0123456789abcdef";
					Out += "\\u00";
					Out.push_back(Hex[C >> 4u]);
					Out.push_back(Hex[C & 15u]);
					++P;
				}
				else if (C < 0x80) { Out.push_back(static_cast<char>(C)); ++P; }
				else
				{
					const int Len = Utf8Length(P, End);
					if (Len == 0)
					{
						Out += "\xEF\xBF\xBD"; // U+FFFD, the text was not well formed
						++P;
					}
					else
					{
						Out.append(P, static_cast<size_t>(Len));
						P += Len;
					}
				}
			}
			Out.push_back('"');
		}
	}

	void Writer::Newline(int Depth)
	{
		Text.push_back('\n');
		Text.append(static_cast<size_t>(Depth), '\t');
	}

	void Writer::BeforeValue()
	{
		if (bAfterKey)
		{
			bAfterKey = false;
			return;
		}
		if (Stack.empty()) return;
		Level& L = Stack.back();
		if (L.Count++ > 0) Text.push_back(',');
		if (bPretty && !L.bInline) Newline(static_cast<int>(Stack.size()));
	}

	void Writer::Push(bool bArray, bool bInline)
	{
		Level L;
		L.bArray = bArray;
		L.bInline = bInline || (!Stack.empty() && Stack.back().bInline);
		Stack.push_back(L);
	}

	void Writer::Pop()
	{
		if (Stack.empty()) return;
		const Level L = Stack.back();
		Stack.pop_back();
		if (bPretty && !L.bInline && L.Count > 0) Newline(static_cast<int>(Stack.size()));
	}

	Writer& Writer::BeginObject(bool bInline)
	{
		BeforeValue();
		Text.push_back('{');
		Push(false, bInline);
		return *this;
	}

	Writer& Writer::EndObject()
	{
		Pop();
		Text.push_back('}');
		return *this;
	}

	Writer& Writer::BeginArray(bool bInline)
	{
		BeforeValue();
		Text.push_back('[');
		Push(true, bInline);
		return *this;
	}

	Writer& Writer::EndArray()
	{
		Pop();
		Text.push_back(']');
		return *this;
	}

	Writer& Writer::Key(std::string_view Name)
	{
		if (Stack.empty() || Stack.back().bArray) return *this; // misuse: ignored
		Level& L = Stack.back();
		if (L.Count++ > 0) Text.push_back(',');
		if (bPretty && !L.bInline) Newline(static_cast<int>(Stack.size()));
		AppendQuoted(Text, Name);
		Text.push_back(':');
		if (bPretty && !L.bInline) Text.push_back(' ');
		bAfterKey = true;
		return *this;
	}

	Writer& Writer::Str(std::string_view S)
	{
		BeforeValue();
		AppendQuoted(Text, S);
		return *this;
	}

	Writer& Writer::Num(double V, int Decimals)
	{
		BeforeValue();
		if (!IsFinite(V))
		{
			bHadNonFinite = true;
			Text += "null";
		}
		else
		{
			Text += FormatNumber(V, Decimals);
		}
		return *this;
	}

	Writer& Writer::Int(int64_t V)
	{
		BeforeValue();
		Text += std::to_string(V);
		return *this;
	}

	Writer& Writer::Bool(bool B)
	{
		BeforeValue();
		Text += B ? "true" : "false";
		return *this;
	}

	Writer& Writer::Null()
	{
		BeforeValue();
		Text += "null";
		return *this;
	}

	Writer& Writer::Nums(const std::vector<double>& V, int Decimals)
	{
		BeforeValue();
		Text.push_back('[');
		for (size_t I = 0; I < V.size(); ++I)
		{
			if (I > 0) Text.push_back(',');
			if (!IsFinite(V[I]))
			{
				bHadNonFinite = true;
				Text += "null";
			}
			else
			{
				Text += FormatNumber(V[I], Decimals);
			}
		}
		Text.push_back(']');
		return *this;
	}

	Writer& Writer::Ints(const std::vector<int>& V)
	{
		BeforeValue();
		Text.push_back('[');
		for (size_t I = 0; I < V.size(); ++I)
		{
			if (I > 0) Text.push_back(',');
			Text += std::to_string(V[I]);
		}
		Text.push_back(']');
		return *this;
	}
}
