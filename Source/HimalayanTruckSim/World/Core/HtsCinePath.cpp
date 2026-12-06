#include "World/Core/HtsCinePath.h"

#include <algorithm>
#include <cmath>

#include "World/Core/HtsWorldJson.h"

namespace HtsCine
{
	namespace
	{
		double CatmullRom(double P0, double P1, double P2, double P3, double U)
		{
			return 0.5 * ((2.0 * P1) + (-P0 + P2) * U + (2.0 * P0 - 5.0 * P1 + 4.0 * P2 - P3) * U * U + (-P0 + 3.0 * P1 - 3.0 * P2 + P3) * U * U * U);
		}
		double AngleLerp(double A, double B, double U)
		{
			double D = std::fmod(B - A, 360.0);
			if (D > 180.0) D -= 360.0; else if (D < -180.0) D += 360.0;
			return A + D * U;
		}
	}

	Pose Path::Sample(double T) const
	{
		Pose P;
		if (Keys.empty()) return P;
		if (!std::isfinite(T) || T <= Keys.front().T) { const Key& K = Keys.front(); return Pose{ K.X, K.Y, K.Z, K.Yaw, K.Pitch, K.Fov }; }
		if (T >= Keys.back().T) { const Key& K = Keys.back(); return Pose{ K.X, K.Y, K.Z, K.Yaw, K.Pitch, K.Fov }; }
		size_t I = 0;
		while (I + 2 < Keys.size() && T >= Keys[I + 1].T) ++I;
		const Key &K1 = Keys[I], &K2 = Keys[I + 1], &K0 = Keys[I ? I - 1 : 0], &K3 = Keys[std::min(I + 2, Keys.size() - 1)];
		const double U = (T - K1.T) / (K2.T - K1.T);
		P.X = CatmullRom(K0.X, K1.X, K2.X, K3.X, U); P.Y = CatmullRom(K0.Y, K1.Y, K2.Y, K3.Y, U); P.Z = CatmullRom(K0.Z, K1.Z, K2.Z, K3.Z, U);
		P.Yaw = AngleLerp(K1.Yaw, K2.Yaw, U); P.Pitch = K1.Pitch + (K2.Pitch - K1.Pitch) * U; P.Fov = K1.Fov + (K2.Fov - K1.Fov) * U;
		return P;
	}

	bool Load(const std::string& Text, Path& Out, std::string& Problem)
	{
		HtsWorld::Json Root; std::string Error;
		if (!HtsWorld::ParseJson(Text, Root, Error)) { Problem = "cine path: " + Error; return false; }
		const HtsWorld::Json* L = Root.Find("keys");
		if (!L || !L->IsArray() || L->Size() < 2) { Problem = "cine path: needs at least 2 keys"; return false; }
		Path P;
		P.Name = Root.StringOr("name"); P.bTruckFrame = Root.StringOr("frame", "world") == "truck"; P.bHideHud = Root.BoolOr("hide_hud", true);
		for (size_t I = 0; I < L->Size(); ++I)
		{
			const HtsWorld::Json& J = L->At(I);
			Key K;
			K.T = J.NumberOr("t", NAN); K.X = J.NumberOr("x", NAN); K.Y = J.NumberOr("y", NAN); K.Z = J.NumberOr("z", NAN); K.Yaw = J.NumberOr("yaw", NAN); K.Pitch = J.NumberOr("pitch", 0.0); K.Fov = J.NumberOr("fov", 60.0);
			const std::string Where = "cine path key " + std::to_string(I) + ": ";
			if (!std::isfinite(K.T) || !std::isfinite(K.X) || !std::isfinite(K.Y) || !std::isfinite(K.Z) || !std::isfinite(K.Yaw) || !std::isfinite(K.Pitch) || !std::isfinite(K.Fov)) { Problem = Where + "t, x, y, z and yaw must be numbers"; return false; }
			if (K.Fov < 10.0 || K.Fov > 120.0) { Problem = Where + "fov must be 10 to 120"; return false; }
			if (K.Pitch < -89.0 || K.Pitch > 89.0) { Problem = Where + "pitch must be -89 to 89"; return false; }
			if (!P.Keys.empty() && !(K.T > P.Keys.back().T)) { Problem = Where + "times must rise"; return false; }
			P.Keys.push_back(K);
		}
		Out = std::move(P);
		return true;
	}
}
