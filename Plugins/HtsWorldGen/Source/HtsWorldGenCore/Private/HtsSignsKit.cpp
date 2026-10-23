#ifdef _MSC_VER
#pragma float_control(precise, on)
#pragma fp_contract(off)
#endif

#include "HtsSignsKit.h"

#include "HtsSignsJson.h"
#include "HtsSignsText.h"

#include <algorithm>
#include <cmath>

namespace HtsSigns
{
	namespace
	{
		constexpr double kPi = 3.14159265358979323846;

		// layout numbers of signlayout.py (v2, 2026-10-21: direction boards about 15 % smaller than v1)
		constexpr double DIR_CAP = 0.25;
		constexpr double HINDI_EM = 0.26;
		constexpr double ARROW_H = 0.38;
		constexpr double PAD = 0.18;
		constexpr double ARROW_COL = 0.52;
		constexpr double ENTRY_H = 0.67;
		constexpr double ENTRY_GAP = 0.14;
		constexpr double HI_TOP = 0.27;
		constexpr double LAT_BELOW_HI = 0.34;
		constexpr double TOP = 0.20;

		double DirHeight(int N, bool Bilingual)
		{
			if (Bilingual) return N == 1 ? 1.45 : (N == 2 ? 1.90 : 2.70);
			return N == 1 ? 1.05 : (N == 2 ? 1.30 : 1.90);
		}

		double R4(double V) { return RoundN(V, 4); }
	}

	bool Kit::Load(const std::string& KitDir, std::string& Error)
	{
		std::string Text;
		const std::string File = KitDir + "/kit_manifest.json";
		if (!ReadFile(File, Text)) { Error = "cannot read " + File; return false; }
		JValue Doc;
		if (!ParseJson(Text.data(), Text.size(), Doc, Error)) { Error = File + ": " + Error; return false; }
		FaceX = Doc.Num("face_x", 0.125);
		Raise = Doc.Num("raise_", 0.004);
		Off = FaceX + Raise;
		Space = Doc.Num("space_advance", 0.0);
		Glyphs.clear(); Frames.clear(); Shields.clear(); Arrows.clear(); Widths.clear();
		if (const JValue* G = Doc.Get("glyphs"))
			for (const auto& M : G->O)
			{
				if (M.first.empty()) continue;
				KitGlyph Kg;
				Kg.Mesh = M.second.Str("mesh");
				Kg.MeshBlack = M.second.Str("mesh_black");
				Kg.Advance = M.second.Num("advance", 0.0);
				if (const JValue* Ink = M.second.Get("ink"))
					if (Ink->K == JValue::Kind::Nums && Ink->V.size() >= 2) { Kg.InkL = Ink->V[0]; Kg.InkR = Ink->V[1]; }
				Glyphs[M.first[0]] = Kg;
			}
		if (const JValue* F = Doc.Get("frames"))
			for (const JValue& E : F->A)
			{
				KitFrame Kf;
				Kf.Mesh = E.Str("mesh"); Kf.W = E.Num("w", 0.0); Kf.H = E.Num("h", 0.0); Kf.Bottom = E.Num("bottom", 2.2);
				Frames.push_back(Kf);
			}
		Plates.clear();
		if (const JValue* Pl = Doc.Get("plates"))
			for (const JValue& E : Pl->A)
			{
				KitFrame Kf;
				Kf.Mesh = E.Str("mesh"); Kf.W = E.Num("w", 0.0); Kf.H = E.Num("h", 0.0); Kf.Bottom = E.Num("bottom", 0.0);
				Plates.push_back(Kf);
			}
		std::stable_sort(Plates.begin(), Plates.end(), [](const KitFrame& A, const KitFrame& B) { return A.W < B.W || (A.W == B.W && A.H < B.H); });
		std::stable_sort(Frames.begin(), Frames.end(), [](const KitFrame& A, const KitFrame& B) { return A.W < B.W || (A.W == B.W && A.H < B.H); });
		for (const KitFrame& F : Frames) if (Widths.empty() || Widths.back() != F.W) Widths.push_back(F.W);
		std::sort(Widths.begin(), Widths.end());
		Widths.erase(std::unique(Widths.begin(), Widths.end()), Widths.end());
		if (const JValue* S = Doc.Get("shields"))
			for (const JValue& E : S->A)
			{
				KitShield Ks;
				Ks.Mesh = E.Str("mesh"); Ks.Family = E.Str("family"); Ks.W = E.Num("w", 0.0); Ks.H = E.Num("h", 0.0); Ks.Bottom = E.Num("bottom", 2.0);
				Shields.push_back(Ks);
			}
		if (const JValue* A = Doc.Get("arrows"))
			for (const auto& M : A->O) Arrows[M.first] = M.second.Str("mesh");
		if (Frames.empty() || Glyphs.empty()) { Error = File + ": no frames or glyphs"; return false; }
		// the Hindi words of the kit (an earlier region's words included): mesh and ink extent; a missing file means none
		Words.clear(); WordKeys.clear();
		std::string WText;
		if (ReadFile(KitDir + "/words_manifest.json", WText))
		{
			JValue Wd;
			std::string WErr;
			if (ParseJson(WText.data(), WText.size(), Wd, WErr) && Wd.K == JValue::Kind::Obj)
				for (const auto& M : Wd.O)
				{
					KitWord Kw;
					Kw.Mesh = M.second.Str("mesh");
					if (const JValue* Ink = M.second.Get("ink")) if (Ink->K == JValue::Kind::Nums && Ink->V.size() >= 2) { Kw.InkL = Ink->V[0]; Kw.InkR = Ink->V[1]; }
					Words[M.first] = Kw; WordKeys.insert(M.first);
				}
		}
		return true;
	}

	int Kit::MeshId(const std::string& Name)
	{
		const auto It = Ids.find(Name);
		if (It != Ids.end()) return It->second;
		const int Id = static_cast<int>(Names.size());
		Names.push_back(Name);
		Ids[Name] = Id;
		return Id;
	}

	const KitFrame* Kit::FrameFor(double W, double H) const
	{
		for (const KitFrame& F : Frames) if (F.W >= W - 1e-6 && std::fabs(F.H - H) < 1e-6) return &F;
		return nullptr;
	}

	double Kit::Adv(char Ch) const
	{
		if (Ch == ' ') return Space;
		const auto It = Glyphs.find(Ch);
		return It == Glyphs.end() ? 0.0 : It->second.Advance;
	}

	void Kit::Extent(const std::string& Text, double& Left, double& Right) const
	{
		double Pen = 0.0, L = 0.0, R = 0.0;
		bool Have = false;
		for (const char Ch : Text)
		{
			if (Ch != ' ')
			{
				const auto It = Glyphs.find(Ch);
				if (It != Glyphs.end())
				{
					if (!Have) { L = Pen + It->second.InkL; Have = true; }
					R = Pen + It->second.InkR;
				}
			}
			Pen += Adv(Ch);
		}
		Left = Have ? L : 0.0;
		Right = R;
	}

	double Kit::Width(const std::string& Text, double Cap, double Scale) const
	{
		double L, R;
		Extent(Text, L, R);
		return (R - L) * Cap * Scale;
	}

	double Kit::PutText(std::vector<Part>& Parts, const std::string& Text, double Cap, double Scale, double UAnchor, double VBase, char Align, bool Black, double MaxW)
	{
		double L, R;
		Extent(Text, L, R);
		double S = Cap * Scale;
		if (MaxW >= 0.0 && (R - L) * S > MaxW) S = MaxW / (R - L);
		const double Wid = (R - L) * S;
		const double U0 = Align == 'l' ? UAnchor - L * S : (Align == 'r' ? UAnchor - R * S : UAnchor - (L + R) / 2 * S);
		double Pen = 0.0;
		for (const char Ch : Text)
		{
			if (Ch != ' ')
			{
				const auto It = Glyphs.find(Ch);
				if (It != Glyphs.end())
				{
					const std::string& Mesh = (Black && !It->second.MeshBlack.empty()) ? It->second.MeshBlack : It->second.Mesh;
					Part P;
					P.Mesh = MeshId(Mesh); P.U = R4(U0 + Pen * S); P.V = R4(VBase); P.S = R4(S);
					Parts.push_back(P);
				}
			}
			Pen += Adv(Ch);
		}
		return Wid;
	}

	double Kit::PutWord(std::vector<Part>& Parts, const std::string& Key, double Em, double UAnchor, double VBase, char Align, double MaxW)
	{
		const KitWord* W = Word(Key);
		const double L = W->InkL, R = W->InkR;
		double S = Em;
		if (MaxW >= 0.0 && (R - L) * S > MaxW) S = MaxW / (R - L);
		const double Wid = (R - L) * S;
		const double U0 = Align == 'l' ? UAnchor - L * S : (Align == 'r' ? UAnchor - R * S : UAnchor - (L + R) / 2 * S);
		Part P;
		P.Mesh = MeshId(W->Mesh); P.U = R4(U0); P.V = R4(VBase); P.S = R4(S);
		Parts.push_back(P);
		return Wid;
	}

	void Kit::PutArrow(std::vector<Part>& Parts, const std::string& Kind, double Size, double U, double V)
	{
		Part P;
		P.Mesh = MeshId(Arrows[Kind]); P.U = R4(U); P.V = R4(V); P.S = R4(Size);
		Parts.push_back(P);
	}

	bool Kit::LayoutDir(const std::vector<DirLine>& Lines, bool Bilingual, double MinW, Rec& Out)
	{
		const int N = static_cast<int>(Lines.size());
		if (N < 1 || N > 3) return false;
		std::vector<std::string> Texts;
		for (const DirLine& L : Lines) { Texts.push_back(CleanBoardText(L.Name)); if (Texts.back().empty()) return false; }
		bool AnyHindi = false;
		for (const DirLine& L : Lines) if (!L.Hi.empty() && Word(L.Hi)) AnyHindi = true;
		const bool Bil = Bilingual && AnyHindi;
		const double H = DirHeight(N, Bil);
		double Cap = DIR_CAP;
		const KitFrame* Fr = nullptr;
		while (true)
		{
			double Nm = 0.0;
			for (size_t I = 0; I < Texts.size(); ++I) Nm = I == 0 ? Width(Texts[I], Cap) : std::max(Nm, Width(Texts[I], Cap));
			if (Bil)
			{
				double Hw = 0.0;
				bool First = true;
				for (const DirLine& L : Lines)
				{
					const KitWord* W = L.Hi.empty() ? nullptr : Word(L.Hi);
					if (!W) continue;
					const double V = (W->InkR - W->InkL) * HINDI_EM;
					Hw = First ? V : std::max(Hw, V);
					First = false;
				}
				Nm = std::max(Nm, Hw);
			}
			double Nu = 0.0;
			for (size_t I = 0; I < Lines.size(); ++I) { const double V = Width(std::to_string(Lines[I].Km), Cap); Nu = I == 0 ? V : std::max(Nu, V); }
			const double Km = Width("km", Cap, 0.62);
			const double Need = PAD + ARROW_COL + Nm + 0.32 + Nu + 0.06 + Km + PAD;
			double WantW = 99.0;
			for (const double W : Widths) if (W >= std::max(Need, MinW) - 1e-6 && W >= 2.8) { WantW = W; break; }
			Fr = FrameFor(WantW, H);
			if (Fr != nullptr || Cap <= 0.2) break;
			Cap -= 0.01;
		}
		if (!Fr) return false;
		const double W = Fr->W, Bottom = Fr->Bottom;
		const double Pitch = Bil ? (H - 0.4 + ENTRY_GAP) / N : (H - 0.4) / N;
		Out = Rec();
		for (int K = 0; K < N; ++K)
		{
			const DirLine& L = Lines[static_cast<size_t>(K)];
			double Base, ArrowV, HiBase = 0.0;
			if (Bil)
			{
				const double Top = N == 1 ? (H + ENTRY_H) / 2 : H - TOP - Pitch * K;
				HiBase = Bottom + Top - HI_TOP; Base = HiBase - LAT_BELOW_HI; ArrowV = Bottom + Top - ENTRY_H / 2;
			}
			else
			{
				const double Vc = N > 1 ? Bottom + H - 0.20 - Pitch * (K + 0.5) : Bottom + H / 2;
				Base = Vc - Cap / 2; ArrowV = Vc;
			}
			PutArrow(Out.Parts, L.Arrow, ARROW_H, -W / 2 + PAD + ARROW_COL / 2, ArrowV);
			const double Kmw = PutText(Out.Parts, "km", Cap, 0.62, W / 2 - PAD, Base, 'r', false, -1.0);
			const double Numw = PutText(Out.Parts, std::to_string(L.Km), Cap, 1.0, W / 2 - PAD - Kmw - 0.06, Base, 'r', false, -1.0);
			const double Left = -W / 2 + PAD + ARROW_COL;
			const double Avail = (W / 2 - PAD - Kmw - 0.06 - Numw - 0.26) - Left;
			PutText(Out.Parts, Texts[static_cast<size_t>(K)], Cap, 1.0, Left, Base, 'l', false, Avail);
			if (Bil && !L.Hi.empty() && Word(L.Hi)) PutWord(Out.Parts, L.Hi, HINDI_EM, Left, HiBase, 'l', Avail + Numw + 0.26);
			Out.Lines.push_back(Texts[static_cast<size_t>(K)] + " " + std::to_string(L.Km) + " km");
		}
		Out.Type = "dir"; Out.Frame = MeshId(Fr->Mesh); Out.W = W; Out.H = H; Out.Bottom = Bottom; Out.Cap = RoundN(Cap, 3); Out.Bilingual = Bil;
		return true;
	}

	bool Kit::LayoutTown(const std::string& NameIn, bool HaveAlt, double AltM, const std::string& Hindi, bool Bilingual, Rec& Out)
	{
		std::string Name = CleanBoardText(NameIn);
		for (char& C : Name) if (C >= 'a' && C <= 'z') C = static_cast<char>(C - 'a' + 'A');
		if (Name.empty()) return false;
		const KitWord* Hw = Hindi.empty() ? nullptr : Word(Hindi);
		const bool Bil = Bilingual && Hw != nullptr;
		const double H = Bil ? 1.45 : 1.05;
		double Cap = 0.30;
		const KitFrame* Fr = nullptr;
		while (true)
		{
			double Need = std::max(Width(Name, Cap) + 0.9, 2.4);
			if (Bil) Need = std::max(Need, (Hw->InkR - Hw->InkL) * HINDI_EM + 0.9);
			double WantW = 99.0;
			for (const double W : Widths) if (W >= Need - 1e-6) { WantW = W; break; }
			Fr = FrameFor(WantW, H);
			if (Fr != nullptr || Cap <= 0.2) break;
			Cap -= 0.01;
		}
		if (!Fr) return false;
		const double W = Fr->W, Bottom = Fr->Bottom;
		Out = Rec();
		std::string Alt;
		if (HaveAlt) Alt = "ALT. " + std::to_string(static_cast<long long>(std::nearbyint(AltM))) + " m";
		if (Bil)
		{
			PutText(Out.Parts, Name, Cap, 1.0, 0.0, Bottom + H - 0.20 - Cap, 'c', false, W - 0.6);
			PutWord(Out.Parts, Hindi, HINDI_EM, 0.0, Bottom + 0.38, 'c', W - 0.6);
			if (HaveAlt) PutText(Out.Parts, Alt, 0.11, 1.0, 0.0, Bottom + 0.12, 'c', false, -1.0);
		}
		else if (HaveAlt)
		{
			PutText(Out.Parts, Name, Cap, 1.0, 0.0, Bottom + H - 0.20 - Cap - 0.06, 'c', false, W - 0.6);
			PutText(Out.Parts, Alt, 0.12, 1.0, 0.0, Bottom + 0.19, 'c', false, -1.0);
		}
		else PutText(Out.Parts, Name, Cap, 1.0, 0.0, Bottom + H / 2 - Cap / 2, 'c', false, W - 0.6);
		Out.Type = "town"; Out.Frame = MeshId(Fr->Mesh); Out.W = W; Out.H = H; Out.Bottom = Bottom; Out.Cap = RoundN(Cap, 3); Out.Bilingual = Bil;
		Out.Lines.push_back(Name);
		if (HaveAlt) Out.Lines.push_back(Alt);
		return true;
	}

	bool Kit::LayoutRoute(const std::string& Ref, Rec& Out)
	{
		const size_t Sp = Ref.find(' ');
		if (Sp == std::string::npos) return false;
		const std::string Fam = Ref.substr(0, Sp), Num = Ref.substr(Sp + 1);
		const double Cap = 0.19;
		const double Need = Width(Num, Cap) / 0.72;
		std::vector<const KitShield*> Of;
		for (const KitShield& S : Shields) if (S.Family == Fam) Of.push_back(&S);
		if (Of.empty()) return false;
		std::stable_sort(Of.begin(), Of.end(), [](const KitShield* A, const KitShield* B) { return A->W < B->W; });
		const KitShield* Sh = nullptr;
		for (const KitShield* S : Of) if (S->W >= Need - 1e-6) { Sh = S; break; }
		if (!Sh)
		{
			Sh = Of[0];
			for (const KitShield* S : Of) if (S->W > Sh->W) Sh = S;                         // the widest (the first of equal ones)
		}
		const bool Black = Fam == "NH";
		Out = Rec();
		PutText(Out.Parts, Fam, 0.115, 1.0, 0.0, Sh->Bottom + Sh->H * 0.66, 'c', Black, -1.0);
		PutText(Out.Parts, Num, Cap, 1.0, 0.0, Sh->Bottom + Sh->H * 0.34, 'c', Black, Sh->W * 0.72);
		Out.Type = "route"; Out.Frame = MeshId(Sh->Mesh); Out.W = Sh->W; Out.H = Sh->H; Out.Bottom = Sh->Bottom; Out.Cap = Cap; Out.Bilingual = false;
		Out.Lines.push_back(Ref);
		return true;
	}

	void InstancesOf(const Kit& K, const Rec& R, double X, double Y, double Z, double YawDeg, std::vector<Row>& Out)
	{
		const double Th = YawDeg * (kPi / 180.0);
		const double C = std::cos(Th), S = std::sin(Th);
		const double Yaw2 = RoundN(YawDeg, 2);
		Row F;
		F.Mesh = R.Frame;
		F.V = { RoundN(X, 3), RoundN(Y, 3), RoundN(Z, 3), Yaw2, 1.0, 1.0, 1.0 };
		Out.push_back(F);
		for (const Part& P : R.Parts)
		{
			const double Wx = X + K.Off * C + P.U * S;
			const double Wy = Y + K.Off * S - P.U * C;
			const double Wz = Z + P.V;
			Row Rw;
			Rw.Mesh = P.Mesh;
			Rw.V = { RoundN(Wx, 3), RoundN(Wy, 3), RoundN(Wz, 3), Yaw2, P.S, P.S, P.S };
			Out.push_back(Rw);
		}
	}
}
