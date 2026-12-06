// A scripted camera path for trailer shots (Data/Trailer/*.json): keyframes of position, yaw, pitch and field of view, sampled with a smooth spline. Pure C++.
// Frame "world": game metres (x east, y south, z up), yaw degrees as in Unreal. Frame "truck": x ahead, y right, z up of the player's truck, yaw relative to its heading.
#pragma once

#include <string>
#include <vector>

namespace HtsCine
{
	struct Key { double T = 0, X = 0, Y = 0, Z = 0, Yaw = 0, Pitch = 0, Fov = 60; };
	struct Pose { double X = 0, Y = 0, Z = 0, Yaw = 0, Pitch = 0, Fov = 60; };

	struct Path
	{
		std::string Name;
		bool bTruckFrame = false;
		bool bHideHud = true;
		std::vector<Key> Keys;
		double Duration() const { return Keys.empty() ? 0.0 : Keys.back().T; }
		/** The pose at time T: Catmull-Rom through the positions, the angles by the short way round, the end poses held outside [first, last]. */
		Pose Sample(double T) const;
	};

	/** False with Problem for a broken file: fewer than 2 keys, times not rising, non-finite numbers, fov outside 10..120, pitch outside -89..89. */
	bool Load(const std::string& Text, Path& Out, std::string& Problem);
}
