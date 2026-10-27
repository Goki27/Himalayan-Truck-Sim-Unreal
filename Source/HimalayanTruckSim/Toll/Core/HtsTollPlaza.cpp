#include "Toll/Core/HtsTollPlaza.h"

#include <cmath>

#include "World/Core/HtsWorldJson.h"

namespace HtsToll
{
	namespace
	{
		constexpr double Pi = 3.14159265358979323846;
		constexpr double StopLineS = -1.5;            // the stop line is 1.5 m before the booth window (the kit's stop_line_x)
		bool Finite(double V) { return std::isfinite(V); }
	}

	void Heading(const Plaza& P, double& Hx, double& Hy)
	{
		const double R = P.PsiDeg * Pi / 180.0;
		Hx = std::cos(R); Hy = std::sin(R);
	}

	Frame ToPlaza(const Plaza& P, double Wx, double Wy)
	{
		double Hx, Hy;
		Heading(P, Hx, Hy);
		const double Dx = Wx - P.X, Dy = Wy - P.Y;
		const double U = Dx * Hx + Dy * Hy;
		const double Yu = -Dx * Hy + Dy * Hx;       // left of the heading in the game frame; the kit's v is the opposite sign (KitToWorld: Yu = -v)
		return Frame{ U, -Yu };
	}

	int LaneAt(const Plaza& P, double V)
	{
		int Best = -1;
		double BestD = P.Pitch * 0.5;
		for (const Lane& L : P.Lanes)
		{
			const double D = std::fabs(V - L.CentreV);
			if (D <= BestD) { BestD = D; Best = L.Index; }
		}
		return Best;
	}

	bool ParsePlazas(const HtsWorld::Json& Manifest, const HtsWorld::Json& Rates, std::vector<Plaza>& Out, std::vector<std::string>& Skipped, std::string& Error)
	{
		const HtsWorld::Json* Toll = Manifest.Find("toll");
		if (!Manifest.IsObject() || !Toll || !Toll->IsArray()) { Error = "toll manifest: no \"toll\" array"; return false; }
		const HtsWorld::Json* Plazas = Rates.IsObject() ? Rates.Find("plazas") : nullptr;
		const HtsWorld::Json* Defaults = Rates.IsObject() ? Rates.Find("default_car_rs") : nullptr;
		std::vector<Plaza> Result;
		for (size_t I = 0; I < Toll->Items.size(); ++I)
		{
			const HtsWorld::Json& J = Toll->Items[I];
			Plaza P;
			P.Id = J.StringOr("id");
			auto Skip = [&](const std::string& Why) { Skipped.push_back((P.Id.empty() ? "#" + std::to_string(I) : P.Id) + ": " + Why); };
			if (P.Id.empty()) { Skip("no id"); continue; }
			P.X = J.NumberOr("x", NAN); P.Y = J.NumberOr("y", NAN); P.Z = J.NumberOr("z", NAN); P.PsiDeg = J.NumberOr("psi", NAN);
			P.Pitch = J.NumberOr("pitch", 0.0); P.LaneClear = J.NumberOr("lane_clear", 0.0); P.Island = J.NumberOr("island", 0.0);
			if (!Finite(P.X) || !Finite(P.Y) || !Finite(P.Z) || !Finite(P.PsiDeg)) { Skip("position or heading missing"); continue; }
			if (!Finite(P.Pitch) || P.Pitch < 3.0 || P.Pitch > 12.0 || !Finite(P.LaneClear) || P.LaneClear < 2.0 || P.LaneClear >= P.Pitch) { Skip("no usable lane geometry (pitch / lane_clear): placed by an older stage?"); continue; }
			P.Ref = J.StringOr("ref");
			const int N = static_cast<int>(J.NumberOr("lanes", 0.0));
			const HtsWorld::Json* Paths = J.Find("lane_paths");
			const HtsWorld::Json* Bars = J.Find("barriers");
			if (N < 1 || N > 12 || !Paths || !Paths->IsArray() || static_cast<int>(Paths->Items.size()) != N) { Skip("lane count and lane_paths do not agree"); continue; }
			if (!Bars || !Bars->IsArray() || static_cast<int>(Bars->Items.size()) != N) { Skip("not one barrier per lane"); continue; }
			bool Ok = true;
			for (const HtsWorld::Json& B : Bars->Items)
			{
				Barrier Br;
				Br.Lane = static_cast<int>(B.NumberOr("lane", -1.0));
				Br.X = B.NumberOr("x", NAN); Br.Y = B.NumberOr("y", NAN); Br.Z = B.NumberOr("z", NAN); Br.YawDeg = B.NumberOr("yaw", NAN);
				Br.XKit = B.NumberOr("x_kit", NAN); Br.YKit = B.NumberOr("y_kit", NAN);
				Br.LengthM = J.NumberOr("boom_length", 4.4);
				if (Br.Lane < 0 || Br.Lane >= N || !Finite(Br.X) || !Finite(Br.Y) || !Finite(Br.Z) || !Finite(Br.YawDeg) || !Finite(Br.XKit) || !Finite(Br.YKit)) { Ok = false; break; }
				P.Barriers.push_back(Br);
			}
			if (!Ok) { Skip("a barrier row is not finite or names a lane that does not exist"); continue; }
			for (const HtsWorld::Json& Lp : Paths->Items)
			{
				Lane L;
				L.Index = static_cast<int>(Lp.NumberOr("id", -1.0));
				L.Dir = Lp.NumberOr("dir", 0.0) < 0.0 ? -1 : 1;
				const std::string T = Lp.StringOr("type", "Cash");
				L.Type = T == "ETC" ? LaneType::Etc : (T == "All" ? LaneType::All : LaneType::Cash);
				L.SpeedKmh = Lp.NumberOr("speed_kmh", 5.0);
				if (L.Index < 0 || L.Index >= N) { Ok = false; break; }
				L.CentreV = (L.Index - (N - 1) / 2.0) * P.Pitch;
				L.StopS = L.Type == LaneType::Etc ? 0.0 : StopLineS;
				for (size_t Bi = 0; Bi < P.Barriers.size(); ++Bi)
					if (P.Barriers[Bi].Lane == L.Index) { L.BarrierIndex = static_cast<int>(Bi); L.ArmS = L.Dir * P.Barriers[Bi].XKit; }
				if (L.BarrierIndex < 0) { Ok = false; break; }
				P.Lanes.push_back(L);
			}
			if (!Ok || static_cast<int>(P.Lanes.size()) != N) { Skip("a lane has no barrier or an index outside the plaza"); continue; }
			// the rates: the plaza's own entry, else the default of its road class (0 national highway ...), else the plaza is not tolled (no fee is invented)
			const HtsWorld::Json* Own = Plazas ? Plazas->Find(P.Id) : nullptr;
			if (Own && Own->IsObject())
			{
				P.CarRs = Own->NumberOr("car_rs", 0.0);
				if (const HtsWorld::Json* Nm = Own->Find("name")) { P.Name = Nm->StringOr("en"); P.NameHi = Nm->StringOr("hi"); }
			}
			if (!(P.CarRs > 0.0) && Defaults) P.CarRs = Defaults->NumberOr(std::to_string(static_cast<int>(J.NumberOr("cls", 0.0))), 0.0);
			if (!Finite(P.CarRs) || P.CarRs <= 0.0) { Skip("no car fee in the rates file and no default for its road class"); continue; }
			if (P.Name.empty()) P.Name = "Toll plaza " + (P.Ref.empty() ? P.Id : P.Ref);
			if (P.NameHi.empty()) P.NameHi = P.Name;
			Result.push_back(std::move(P));
		}
		Out = std::move(Result);
		return true;
	}
}
