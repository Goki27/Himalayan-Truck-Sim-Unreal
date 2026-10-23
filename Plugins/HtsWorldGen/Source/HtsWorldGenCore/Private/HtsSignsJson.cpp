#include "HtsSignsJson.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <cstring>

namespace HtsSigns
{
	size_t JValue::Size() const
	{
		switch (K)
		{
		case Kind::Nums: return V.size();
		case Kind::Mat: return Stride > 0 ? V.size() / static_cast<size_t>(Stride) : 0;
		case Kind::Arr: return A.size();
		default: return 0;
		}
	}

	const JValue* JValue::Get(const char* Key) const
	{
		if (K != Kind::Obj) return nullptr;
		for (const auto& M : O) if (M.first == Key) return &M.second;
		return nullptr;
	}

	double JValue::Num(const char* Key, double Default) const
	{
		const JValue* M = Get(Key);
		if (!M) return Default;
		if (M->K == Kind::Num) return M->N;
		if (M->K == Kind::Bool) return M->B ? 1.0 : 0.0;
		return Default;
	}

	std::string JValue::Str(const char* Key) const
	{
		const JValue* M = Get(Key);
		return (M && M->K == Kind::Str) ? M->S : std::string();
	}

	bool JValue::Flag(const char* Key) const
	{
		const JValue* M = Get(Key);
		if (!M) return false;
		if (M->K == Kind::Bool) return M->B;
		if (M->K == Kind::Num) return M->N != 0.0;
		return false;
	}

	namespace
	{
		struct Parser
		{
			const char* P;
			const char* End;
			const char* Begin;
			std::string Err;
			int Depth = 0;                                                  // lists / objects open at the moment: a limit, so that hostile input cannot overflow the stack
			static constexpr int MaxDepth = 256;

			bool Fail(const char* Msg)
			{
				if (Err.empty()) Err = std::string(Msg) + " at byte " + std::to_string(static_cast<long long>(P - Begin));
				return false;
			}

			void Ws() { while (P < End && (*P == ' ' || *P == '\n' || *P == '\r' || *P == '\t')) ++P; }

			bool Lit(const char* Word, size_t Len)
			{
				if (static_cast<size_t>(End - P) < Len || std::strncmp(P, Word, Len) != 0) return Fail("bad literal");
				P += Len;
				return true;
			}

			bool Number(double& Out)
			{
				const char* Start = P;
				if (P < End && *P == '-') ++P;
				while (P < End && ((*P >= '0' && *P <= '9') || *P == '.' || *P == 'e' || *P == 'E' || *P == '+' || *P == '-')) ++P;
				if (P == Start) return Fail("number expected");
				// from_chars does not take a leading '+', JSON has none; NaN / Infinity are not JSON (Python writes them, the files do not hold any)
				const auto R = std::from_chars(Start, P, Out);
				if (R.ec != std::errc() || R.ptr != P) { P = Start; return Fail("bad number"); }
				return true;
			}

			static void AppendUtf8(std::string& S, uint32_t Cp)
			{
				if (Cp < 0x80) S.push_back(static_cast<char>(Cp));
				else if (Cp < 0x800) { S.push_back(static_cast<char>(0xC0 | (Cp >> 6))); S.push_back(static_cast<char>(0x80 | (Cp & 0x3F))); }
				else if (Cp < 0x10000) { S.push_back(static_cast<char>(0xE0 | (Cp >> 12))); S.push_back(static_cast<char>(0x80 | ((Cp >> 6) & 0x3F))); S.push_back(static_cast<char>(0x80 | (Cp & 0x3F))); }
				else { S.push_back(static_cast<char>(0xF0 | (Cp >> 18))); S.push_back(static_cast<char>(0x80 | ((Cp >> 12) & 0x3F))); S.push_back(static_cast<char>(0x80 | ((Cp >> 6) & 0x3F))); S.push_back(static_cast<char>(0x80 | (Cp & 0x3F))); }
			}

			bool Hex4(uint32_t& Out)
			{
				if (End - P < 4) return Fail("bad \\u escape");
				Out = 0;
				for (int I = 0; I < 4; ++I)
				{
					const char C = *P++;
					Out <<= 4;
					if (C >= '0' && C <= '9') Out |= static_cast<uint32_t>(C - '0');
					else if (C >= 'a' && C <= 'f') Out |= static_cast<uint32_t>(C - 'a' + 10);
					else if (C >= 'A' && C <= 'F') Out |= static_cast<uint32_t>(C - 'A' + 10);
					else return Fail("bad \\u escape");
				}
				return true;
			}

			bool String(std::string& Out)
			{
				if (P >= End || *P != '"') return Fail("string expected");
				++P;
				Out.clear();
				while (true)
				{
					const char* Run = P;
					while (P < End && *P != '"' && *P != '\\') ++P;
					Out.append(Run, static_cast<size_t>(P - Run));
					if (P >= End) return Fail("unterminated string");
					if (*P == '"') { ++P; return true; }
					++P;                                                    // backslash
					if (P >= End) return Fail("unterminated escape");
					const char C = *P++;
					switch (C)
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
						uint32_t Cp = 0;
						if (!Hex4(Cp)) return false;
						if (Cp >= 0xD800 && Cp < 0xDC00 && End - P >= 6 && P[0] == '\\' && P[1] == 'u')
						{
							P += 2;
							uint32_t Lo = 0;
							if (!Hex4(Lo)) return false;
							Cp = 0x10000 + ((Cp - 0xD800) << 10) + (Lo - 0xDC00);
						}
						AppendUtf8(Out, Cp);
						break;
					}
					default: return Fail("bad escape");
					}
				}
			}

			bool Array(JValue& Out)
			{
				++P;                                                        // [
				Ws();
				Out = JValue();
				if (P < End && *P == ']') { ++P; Out.K = JValue::Kind::Arr; return true; }
				const bool Numeric = P < End && (*P == '-' || (*P >= '0' && *P <= '9'));
				bool Mixed = false;
				if (Numeric)
				{
					Out.K = JValue::Kind::Nums;
					while (true)
					{
						Ws();
						if (!Out.V.empty() && !(P < End && (*P == '-' || (*P >= '0' && *P <= '9')))) { Mixed = true; break; }       // a list that goes on with something else than numbers: a plain list of values
						double D = 0.0;
						if (!Number(D)) return false;
						Out.V.push_back(D);
						Ws();
						if (P < End && *P == ',') { ++P; continue; }
						if (P < End && *P == ']') { ++P; return true; }
						return Fail("bad number array");
					}
				}
				// generic: parse the elements, then fold a list of equal-length number arrays into one matrix
				std::vector<double> Done;
				if (Mixed) Done.swap(Out.V);
				Out.K = JValue::Kind::Arr;
				for (const double D : Done) { Out.A.push_back(JValue::Dbl(D)); }
				while (true)
				{
					Ws();
					Out.A.emplace_back();
					if (!Value(Out.A.back())) return false;
					Ws();
					if (P < End && *P == ',') { ++P; continue; }
					if (P < End && *P == ']') { ++P; break; }
					return Fail("bad array");
				}
				bool AllNums = !Out.A.empty();
				for (const JValue& E : Out.A) if (E.K != JValue::Kind::Nums || E.V.size() != Out.A[0].V.size() || E.V.empty()) { AllNums = false; break; }
				if (AllNums)
				{
					JValue M;
					M.K = JValue::Kind::Mat;
					M.Stride = static_cast<int>(Out.A[0].V.size());
					M.V.reserve(Out.A.size() * Out.A[0].V.size());
					for (const JValue& E : Out.A) M.V.insert(M.V.end(), E.V.begin(), E.V.end());
					Out = std::move(M);
				}
				return true;
			}

			bool Object(JValue& Out)
			{
				++P;                                                        // {
				Out = JValue();
				Out.K = JValue::Kind::Obj;
				Ws();
				if (P < End && *P == '}') { ++P; return true; }
				while (true)
				{
					Ws();
					std::string Key;
					if (!String(Key)) return false;
					Ws();
					if (P >= End || *P != ':') return Fail("':' expected");
					++P;
					Ws();
					Out.O.emplace_back(std::move(Key), JValue());
					if (!Value(Out.O.back().second)) return false;
					Ws();
					if (P < End && *P == ',') { ++P; continue; }
					if (P < End && *P == '}') { ++P; return true; }
					return Fail("bad object");
				}
			}

			bool Value(JValue& Out)
			{
				Ws();
				if (P >= End) return Fail("value expected");
				const char C = *P;
				if (C == '{' || C == '[')
				{
					if (Depth >= MaxDepth) return Fail("nested too deep");
					++Depth;
					const bool Ok = C == '{' ? Object(Out) : Array(Out);
					--Depth;
					return Ok;
				}
				if (C == '"') { Out = JValue(); Out.K = JValue::Kind::Str; return String(Out.S); }
				if (C == 't') { Out = JValue(); Out.K = JValue::Kind::Bool; Out.B = true; return Lit("true", 4); }
				if (C == 'f') { Out = JValue(); Out.K = JValue::Kind::Bool; Out.B = false; return Lit("false", 5); }
				if (C == 'n') { Out = JValue(); return Lit("null", 4); }
				Out = JValue();
				Out.K = JValue::Kind::Num;
				const char* Start = P;
				if (!Number(Out.N)) return false;
				Out.IsInt = std::find_if(Start, P, [](char Ch) { return Ch == '.' || Ch == 'e' || Ch == 'E'; }) == P;
				return true;
			}
		};
	}

	bool ParseJson(const char* Text, size_t Length, JValue& Out, std::string& Error)
	{
		Parser Ps;
		Ps.P = Text; Ps.End = Text + Length; Ps.Begin = Text;
		if (Length >= 3 && static_cast<unsigned char>(Text[0]) == 0xEF && static_cast<unsigned char>(Text[1]) == 0xBB && static_cast<unsigned char>(Text[2]) == 0xBF) Ps.P += 3;   // BOM
		if (!Ps.Value(Out)) { Error = Ps.Err; return false; }
		Ps.Ws();
		if (Ps.P != Ps.End) { Ps.Fail("trailing text"); Error = Ps.Err; return false; }
		return true;
	}

	std::filesystem::path Path8(const std::string& Utf8)
	{
		return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(Utf8.data()), Utf8.size()));
	}

	std::string Utf8Of(const std::filesystem::path& P)
	{
		const std::u8string S = P.u8string();
		return std::string(reinterpret_cast<const char*>(S.data()), S.size());
	}

	bool ReadFile(const std::string& Path, std::string& Out)
	{
		std::ifstream F(Path8(Path), std::ios::binary | std::ios::ate);
		if (!F) return false;
		const std::streamoff Size = F.tellg();
		F.seekg(0, std::ios::beg);
		Out.assign(Size > 0 ? static_cast<size_t>(Size) : 0, '\0');
		if (Size > 0) F.read(&Out[0], static_cast<std::streamsize>(Out.size()));
		return static_cast<bool>(F) || Size <= 0;
	}

	bool WriteFile(const std::string& Path, const std::string& Text)
	{
		std::ofstream F(Path8(Path), std::ios::binary | std::ios::trunc);
		if (!F) return false;
		F.write(Text.data(), static_cast<std::streamsize>(Text.size()));
		return static_cast<bool>(F);
	}

	void AppendDouble(std::string& Out, double V)
	{
		if (!std::isfinite(V)) { Out += "null"; return; }
		char Buf[40];
		const auto R = std::to_chars(Buf, Buf + sizeof(Buf), V);
		const std::string S(Buf, R.ptr);
		Out += S;
		if (S.find_first_of(".eEn") == std::string::npos) Out += ".0";    // 12 -> 12.0 like Python's repr
	}

	void AppendInt(std::string& Out, int64_t V)
	{
		Out += std::to_string(static_cast<long long>(V));
	}

	void AppendString(std::string& Out, const std::string& S)
	{
		Out.push_back('"');
		for (const char C : S)
		{
			switch (C)
			{
			case '"': Out += "\\\""; break;
			case '\\': Out += "\\\\"; break;
			case '\n': Out += "\\n"; break;
			case '\r': Out += "\\r"; break;
			case '\t': Out += "\\t"; break;
			default:
				if (static_cast<unsigned char>(C) < 0x20) { char B[8]; std::snprintf(B, sizeof(B), "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(C))); Out += B; }
				else Out.push_back(C);
			}
		}
		Out.push_back('"');
	}
}

namespace HtsSigns
{
	namespace
	{
		void Newline(std::string& Out, bool Indent0) { if (Indent0) Out.push_back('\n'); else Out.push_back(' '); }

		void Number(std::string& Out, double V, bool Int)
		{
			if (Int && std::fabs(V) < 9.0e15) AppendInt(Out, static_cast<int64_t>(V));
			else AppendDouble(Out, V);
		}

		void Emit(const JValue& V, std::string& Out, bool Indent0)
		{
			switch (V.K)
			{
			case JValue::Kind::Null: Out += "null"; break;
			case JValue::Kind::Bool: Out += V.B ? "true" : "false"; break;
			case JValue::Kind::Num: Number(Out, V.N, V.IsInt); break;
			case JValue::Kind::Str: AppendString(Out, V.S); break;
			case JValue::Kind::Nums:
			case JValue::Kind::Mat:
			case JValue::Kind::Arr:
			{
				const size_t N = V.Size();
				if (N == 0) { Out += "[]"; break; }
				Out.push_back('[');
				if (Indent0) Out.push_back('\n');
				for (size_t I = 0; I < N; ++I)
				{
					// shortcut: numbers inside Nums / Mat lose "was written 38 or 38.0"; integral values print as 38, which is what the shaped-word cache holds. Upgrade if a file needs both.
					if (I) { Out.push_back(','); Newline(Out, Indent0); }
					if (V.K == JValue::Kind::Nums) Number(Out, V.V[I], V.V[I] == std::floor(V.V[I]));
					else if (V.K == JValue::Kind::Mat)
					{
						Out.push_back('[');
						if (Indent0) Out.push_back('\n');
						for (int C = 0; C < V.Stride; ++C)
						{
							if (C) { Out.push_back(','); Newline(Out, Indent0); }
							{ const double X = V.V[I * static_cast<size_t>(V.Stride) + static_cast<size_t>(C)]; Number(Out, X, X == std::floor(X)); }
						}
						if (Indent0) Out.push_back('\n');
						Out.push_back(']');
					}
					else Emit(V.A[I], Out, Indent0);
				}
				if (Indent0) Out.push_back('\n');
				Out.push_back(']');
				break;
			}
			case JValue::Kind::Obj:
			{
				if (V.O.empty()) { Out += "{}"; break; }
				Out.push_back('{');
				if (Indent0) Out.push_back('\n');
				for (size_t I = 0; I < V.O.size(); ++I)
				{
					if (I) { Out.push_back(','); Newline(Out, Indent0); }
					AppendString(Out, V.O[I].first);
					Out += ": ";
					Emit(V.O[I].second, Out, Indent0);
				}
				if (Indent0) Out.push_back('\n');
				Out.push_back('}');
				break;
			}
			}
		}
	}

	void Serialize(const JValue& V, std::string& Out, bool Indent0) { Emit(V, Out, Indent0); }
}
