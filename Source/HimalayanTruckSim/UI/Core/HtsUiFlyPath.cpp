#include "UI/Core/HtsUiFlyPath.h"

#include <algorithm>
#include <cmath>

#include "World/Core/HtsWorldJson.h"

namespace HtsUi
{
	namespace
	{
		constexpr double UiFlyStep = 12.0;       // game metres between the stations of the dense path
		constexpr double UiFlyLook = 48.0;       // how far ahead the camera looks
		constexpr double UiFlyStillSpeed = 0.4;  // reduced motion: the picture is nearly still
		constexpr double UiFlyPi = 3.14159265358979323846;

		double UiFlySmooth(double T)
		{
			const double C = std::clamp(T, 0.0, 1.0);
			return C * C * (3.0 - 2.0 * C);
		}
	}

	bool FlyPath::Set(const std::vector<std::array<double, 3>>& Points, double SpeedMs, double HeightM, double FadeSeconds)
	{
		Dense.clear();
		Total = 0.0;
		Speed = (std::isfinite(SpeedMs) && SpeedMs >= 0.0) ? std::min(SpeedMs, 60.0) : 11.0;
		Height = std::isfinite(HeightM) ? std::clamp(HeightM, 1.0, 200.0) : 8.0;
		Fade = std::isfinite(FadeSeconds) ? std::clamp(FadeSeconds, 0.0, 5.0) : 1.2;
		std::vector<std::array<double, 3>> Clean;
		for (const std::array<double, 3>& P : Points)
		{
			if (!std::isfinite(P[0]) || !std::isfinite(P[1]) || !std::isfinite(P[2])) continue;
			if (!Clean.empty() && std::hypot(P[0] - Clean.back()[0], P[1] - Clean.back()[1]) < 0.5) continue;
			Clean.push_back(P);
		}
		if (Clean.size() < 2) return false;
		std::vector<double> Cum(Clean.size(), 0.0);
		for (size_t I = 1; I < Clean.size(); ++I) Cum[I] = Cum[I - 1] + std::hypot(Clean[I][0] - Clean[I - 1][0], Clean[I][1] - Clean[I - 1][1]);
		const double Length = Cum.back();
		if (Length < 3.0 * UiFlyStep) return false;   // too short to fly along
		const int N = static_cast<int>(std::floor(Length / UiFlyStep)) + 1;
		size_t Seg = 1;
		for (int K = 0; K < N; ++K)
		{
			const double S = std::min(Length, K * UiFlyStep);
			while (Seg < Clean.size() - 1 && Cum[Seg] < S) ++Seg;
			const double Span = std::max(1e-9, Cum[Seg] - Cum[Seg - 1]);
			const double T = std::clamp((S - Cum[Seg - 1]) / Span, 0.0, 1.0);
			Dense.push_back({ Clean[Seg - 1][0] + (Clean[Seg][0] - Clean[Seg - 1][0]) * T, Clean[Seg - 1][1] + (Clean[Seg][1] - Clean[Seg - 1][1]) * T, Clean[Seg - 1][2] + (Clean[Seg][2] - Clean[Seg - 1][2]) * T });
		}
		Total = static_cast<double>(Dense.size() - 1) * UiFlyStep;
		return true;
	}

	void FlyPath::SetSpeed(double SpeedMs)
	{
		Speed = (std::isfinite(SpeedMs) && SpeedMs >= 0.0) ? std::min(SpeedMs, 60.0) : 11.0;
	}

	double FlyPath::Duration() const
	{
		if (Dense.empty()) return 0.0;
		return Total / (Speed > 0.0 ? Speed : UiFlyStillSpeed);
	}

	std::array<double, 3> FlyPath::Along(double S) const
	{
		const double C = std::clamp(S, 0.0, Total);
		const double F = C / UiFlyStep;
		const size_t I = std::min(static_cast<size_t>(F), Dense.size() - 2);
		const double T = F - static_cast<double>(I);
		const auto Pt = [this](long K) { return Dense[static_cast<size_t>(std::clamp<long>(K, 0, static_cast<long>(Dense.size()) - 1))]; };
		const std::array<double, 3> P0 = Pt(static_cast<long>(I) - 1), P1 = Pt(static_cast<long>(I)), P2 = Pt(static_cast<long>(I) + 1), P3 = Pt(static_cast<long>(I) + 2);
		std::array<double, 3> Out{};
		for (int A = 0; A < 3; ++A)   // uniform Catmull-Rom: smooth through every station
			Out[A] = 0.5 * ((2.0 * P1[A]) + (-P0[A] + P2[A]) * T + (2.0 * P0[A] - 5.0 * P1[A] + 4.0 * P2[A] - P3[A]) * T * T + (-P0[A] + 3.0 * P1[A] - 3.0 * P2[A] + P3[A]) * T * T * T);
		return Out;
	}

	FlyPose FlyPath::At(double Seconds) const
	{
		FlyPose Pose;
		if (Dense.empty()) return Pose;
		const double Dur = Duration();
		const double T = std::isfinite(Seconds) && Seconds > 0.0 ? std::fmod(Seconds, Dur) : 0.0;
		const double Pos = T * (Speed > 0.0 ? Speed : UiFlyStillSpeed);
		const std::array<double, 3> Here = Along(Pos);
		// the way the road runs over the next 48 m; near the end of the pass the window is the last 48 m (the camera keeps looking down the road, never at its own feet)
		const double Window = std::min(Pos + UiFlyLook, Total);
		const std::array<double, 3> From = Along(std::max(0.0, Window - UiFlyLook)), To = Along(Window);
		const std::array<double, 3> Ahead = { Here[0] + (To[0] - From[0]), Here[1] + (To[1] - From[1]), Here[2] + (To[2] - From[2]) };
		const double Dx = Ahead[0] - Here[0], Dy = Ahead[1] - Here[1];
		Pose.X = Here[0]; Pose.Y = Here[1]; Pose.Z = Here[2] + Height;
		double Yaw = std::hypot(Dx, Dy) > 1e-6 ? std::atan2(Dy, Dx) * 180.0 / UiFlyPi : 0.0;
		if (Speed > 0.0) Yaw += 1.6 * std::sin(T * 0.23);   // a little sway, like a hand on a crane
		Pose.YawDeg = Yaw;
		const double Run = std::max(1.0, std::hypot(Dx, Dy));
		Pose.PitchDeg = std::atan2((Ahead[2] + 1.5) - Pose.Z, Run) * 180.0 / UiFlyPi;
		return Pose;
	}

	double FlyPath::Curtain(double Seconds) const
	{
		if (Dense.empty() || Fade <= 0.0) return 0.0;
		const double Dur = Duration();
		const double T = std::isfinite(Seconds) && Seconds > 0.0 ? std::fmod(Seconds, Dur) : 0.0;
		const double In = 1.0 - UiFlySmooth(T / Fade);
		const double Out = 1.0 - UiFlySmooth((Dur - T) / Fade);
		return std::max(In, Out);
	}

	FlyPaths FlyPathsFromJson(std::string_view Text, std::vector<std::string>& Problems)
	{
		FlyPaths Out;
		HtsWorld::Json Root;
		std::string Err;
		if (!HtsWorld::ParseJson(Text, Root, Err)) { Problems.push_back("menu paths: " + Err); return Out; }
		const HtsWorld::Json* List = Root.IsObject() ? Root.Find("paths") : nullptr;
		if (!List || !List->IsArray()) { Problems.push_back("menu paths: no \"paths\" list"); return Out; }
		for (size_t I = 0; I < List->Items.size(); ++I)
		{
			const HtsWorld::Json& P = List->Items[I];
			const std::string Id = P.IsObject() ? P.StringOr("id") : std::string();
			const HtsWorld::Json* Pts = P.IsObject() ? P.Find("points") : nullptr;
			if (Id.empty() || !Pts || !Pts->IsArray()) { Problems.push_back("menu paths[" + std::to_string(I) + "]: no id or points"); continue; }
			std::vector<std::array<double, 3>> Points;
			for (const HtsWorld::Json& Q : Pts->Items)
				if (Q.IsArray() && Q.Size() >= 3) Points.push_back({ Q.NumberAt(0, std::nan("")), Q.NumberAt(1, std::nan("")), Q.NumberAt(2, std::nan("")) });
			FlyPaths::Item Item;
			Item.Id = Id;
			if (!Item.Path.Set(Points)) { Problems.push_back("menu paths: " + Id + " is too short or broken"); continue; }
			Out.Items.push_back(std::move(Item));
		}
		return Out;
	}
}
