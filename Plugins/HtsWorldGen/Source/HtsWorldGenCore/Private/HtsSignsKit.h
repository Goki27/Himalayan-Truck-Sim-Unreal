#pragma once

// The sign kit and the board layouts: the C++ port of Tools/roads/signlayout.py. Reads Data/Furniture/SignKit/kit_manifest.json (frames, shields, letter advances, arrows) and lays text,
// arrows and Hindi words out as instances of the kit meshes. Plain C++ (no engine types).

#include <array>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace HtsSigns
{
	struct KitGlyph { std::string Mesh, MeshBlack; double Advance = 0.0, InkL = 0.0, InkR = 0.0; };
	struct KitFrame { std::string Mesh; double W = 0.0, H = 0.0, Bottom = 0.0; };
	struct KitShield { std::string Mesh, Family; double W = 0.0, H = 0.0, Bottom = 0.0; };
	struct KitWord { std::string Mesh; double InkL = 0.0, InkR = 0.0; };

	/** One instance of a kit mesh in the local frame of a sign: u along the board to the right, v above the pivot, uniform scale s. */
	struct Part { int Mesh = 0; double U = 0.0, V = 0.0, S = 0.0; };

	/** A laid out sign: the frame mesh and the parts on it. */
	struct Rec
	{
		std::string Type;
		int Frame = 0;                        // mesh id
		double W = 0.0, H = 0.0, Bottom = 0.0, Cap = 0.0;
		bool Bilingual = false;
		std::vector<Part> Parts;
		std::vector<std::string> Lines;
	};

	struct DirLine { std::string Name; int Km = 0; std::string Arrow; std::string Hi; };      // Hi = Hindi word key, empty = none

	class Kit
	{
	public:
		bool Load(const std::string& KitDir, std::string& Error);

		double FaceX = 0.0, Raise = 0.0, Off = 0.0, Space = 0.0;
		std::unordered_map<char, KitGlyph> Glyphs;
		std::vector<KitFrame> Frames;         // sorted by (w, h)
		std::vector<KitFrame> Plates;         // the same boards without posts (gantries), sorted by (w, h)
		std::unordered_set<std::string> WordKeys;   // the Hindi words that have a mesh in the kit (words_manifest.json); Words holds their entries and, added by a generator, others
		std::vector<KitShield> Shields;
		std::unordered_map<std::string, std::string> Arrows;      // kind -> mesh
		std::vector<double> Widths;           // distinct frame widths, ascending
		std::unordered_map<std::string, KitWord> Words;           // by key; added by the generator from the shaped outlines

		/** Mesh names get small ids (the instance lists are big). */
		int MeshId(const std::string& Name);
		const std::string& MeshName(int Id) const { return Names[static_cast<size_t>(Id)]; }
		size_t MeshCount() const { return Names.size(); }

		const KitWord* Word(const std::string& Key) const { const auto It = Words.find(Key); return It == Words.end() ? nullptr : &It->second; }
		const KitFrame* FrameFor(double W, double H) const;

		// text
		double Adv(char Ch) const;
		void Extent(const std::string& Text, double& Left, double& Right) const;
		double Width(const std::string& Text, double Cap, double Scale = 1.0) const;
		double PutText(std::vector<Part>& Parts, const std::string& Text, double Cap, double Scale, double UAnchor, double VBase, char Align, bool Black, double MaxW);   // MaxW < 0: none
		double PutWord(std::vector<Part>& Parts, const std::string& Key, double Em, double UAnchor, double VBase, char Align, double MaxW);
		void PutArrow(std::vector<Part>& Parts, const std::string& Kind, double Size, double U, double V);

		// layouts (false: the text does not fit any board)
		bool LayoutDir(const std::vector<DirLine>& Lines, bool Bilingual, double MinW, Rec& Out);
		bool LayoutTown(const std::string& Name, bool HaveAlt, double AltM, const std::string& Hindi, bool Bilingual, Rec& Out);
		bool LayoutRoute(const std::string& Ref, Rec& Out);

	private:
		std::vector<std::string> Names;
		std::unordered_map<std::string, int> Ids;
	};

	/** The instances of a placed sign: (mesh id, [x, y, z, yaw, sx, sy, sz]) for the frame and every part. */
	struct Row { int Mesh; std::array<double, 7> V; };
	void InstancesOf(const Kit& K, const Rec& R, double X, double Y, double Z, double YawDeg, std::vector<Row>& Out);
}
