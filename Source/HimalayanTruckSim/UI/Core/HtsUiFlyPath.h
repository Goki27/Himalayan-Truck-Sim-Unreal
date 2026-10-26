// The camera of the main menu, plain C++ (Docs/UI_SYSTEM.md, "Main menu"): a slow flight along a real road of the game map, a few metres above it and looking down the road, with a black curtain at both ends so the loop never jumps.
// The paths are cut from the road graph once (Tests/UiCore, Debug_BuildMenuPaths -> Data/Ui/menu_paths.json); the game only reads them. Game metres, x east, y south, z up; yaw and pitch in degrees (yaw 0 = +x, the engine convention).
#pragma once

#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace HtsUi
{
	struct FlyPose
	{
		double X = 0.0, Y = 0.0, Z = 0.0;
		double YawDeg = 0.0, PitchDeg = 0.0;
	};

	class FlyPath
	{
	public:
		/** Points of the road in order (at least two different ones; non-finite points and repeats are dropped). False when no path can be made: the object is then empty. SpeedMs in game metres per second (0 = nearly still, for reduced motion), HeightM above the road, FadeSeconds of the curtain at each end. */
		bool Set(const std::vector<std::array<double, 3>>& Points, double SpeedMs = 11.0, double HeightM = 8.0, double FadeSeconds = 1.2);
		bool IsEmpty() const { return Dense.empty(); }
		double LengthM() const { return Total; }
		/** A new speed (0 = nearly still); the road stays as it is. A speed that is not a number is the default. */
		void SetSpeed(double SpeedMs);
		/** Seconds of one pass; 0 when empty. */
		double Duration() const;
		/** The pose at a time (any value: it wraps around the pass; a negative or non-finite time is the start). */
		FlyPose At(double Seconds) const;
		/** 1 = black, 0 = clear: black at the start and the end of a pass, clear in between. */
		double Curtain(double Seconds) const;

	private:
		std::array<double, 3> Along(double S) const;
		std::vector<std::array<double, 3>> Dense;   // the road every 12 m
		double Total = 0.0, Speed = 11.0, Height = 8.0, Fade = 1.2;
	};

	struct FlyPaths
	{
		struct Item { std::string Id; FlyPath Path; };
		std::vector<Item> Items;
	};

	/** The file Data/Ui/menu_paths.json: {"paths": [{"id": "almora", "points": [[x, y, z], ...]}]}. A path that cannot be used is skipped and named in Problems. */
	FlyPaths FlyPathsFromJson(std::string_view Text, std::vector<std::string>& Problems);
}
