#include "UI/Core/HtsUiJobMap.h"

#include <algorithm>
#include <cmath>

#include "World/Core/HtsWorldJson.h"

namespace HtsUi::JobMap
{
	namespace
	{
		constexpr double DegToRad = 3.14159265358979323846 / 180.0;
		bool Finite(const LatLon& P) { return std::isfinite(P.Lat) && std::isfinite(P.Lon); }
	}

	Uv ToUv(const LatLon& P, const Bounds& B)
	{
		const double W = B.LonE - B.LonW, H = B.LatN - B.LatS;
		return Uv{ W > 0.0 ? (P.Lon - B.LonW) / W : 0.5, H > 0.0 ? (B.LatN - P.Lat) / H : 0.5 };
	}

	bool Inside(const LatLon& P, const Bounds& B)
	{
		return P.Lat >= B.LatS && P.Lat <= B.LatN && P.Lon >= B.LonW && P.Lon <= B.LonE;
	}

	double DistanceKm(const LatLon& A, const LatLon& B)
	{
		const double Dlat = (B.Lat - A.Lat) * DegToRad, Dlon = (B.Lon - A.Lon) * DegToRad;
		const double S = std::sin(Dlat * 0.5) * std::sin(Dlat * 0.5) + std::cos(A.Lat * DegToRad) * std::cos(B.Lat * DegToRad) * std::sin(Dlon * 0.5) * std::sin(Dlon * 0.5);
		return 2.0 * 6371.0088 * std::asin(std::min(1.0, std::sqrt(S)));
	}

	double LengthKm(const std::vector<LatLon>& Line)
	{
		double Km = 0.0;
		for (size_t I = 1; I < Line.size(); ++I) Km += DistanceKm(Line[I - 1], Line[I]);
		return Km;
	}

	bool RoutePaths::Load(std::string_view Text, std::string& Error)
	{
		Items.clear();
		return Add(Text, Error);
	}

	bool RoutePaths::Add(std::string_view Text, std::string& Error)
	{
		HtsWorld::Json Root;
		if (!HtsWorld::ParseJson(Text, Root, Error)) return false;
		const HtsWorld::Json* Routes = Root.Find("routes");
		if (!Routes || !Routes->IsArray()) { Error = "no routes array"; return false; }
		for (const HtsWorld::Json& R : Routes->Items)
		{
			const std::string A = R.StringOr("a"), B = R.StringOr("b");
			const HtsWorld::Json* P = R.Find("p");
			if (A.empty() || B.empty() || A == B || !P || !P->IsArray()) continue;
			std::vector<LatLon> Line;
			bool bOk = true;
			for (const HtsWorld::Json& Pt : P->Items)
			{
				const bool bNumbers = Pt.IsArray() && (Pt.Numbers.size() >= 2 || (Pt.Items.size() >= 2 && Pt.At(0).IsNumber() && Pt.At(1).IsNumber()));
				if (!bNumbers) { bOk = false; break; }
				const LatLon V{ Pt.NumberAt(0), Pt.NumberAt(1) };
				if (!Finite(V)) { bOk = false; break; }
				Line.push_back(V);
			}
			if (bOk && Line.size() >= 2) Items[A + "|" + B] = std::move(Line);
		}
		return true;
	}

	bool RoutePaths::Find(const std::string& A, const std::string& B, std::vector<LatLon>& Out) const
	{
		auto It = Items.find(A + "|" + B);
		if (It != Items.end()) { Out = It->second; return true; }
		It = Items.find(B + "|" + A);
		if (It == Items.end()) return false;
		Out.assign(It->second.rbegin(), It->second.rend());
		return true;
	}

	bool RouteForJob(const RoutePaths& Paths, const HtsJobs::JobData& Data, const std::string& From, const std::string& To, RouteResult& Out)
	{
		Out = RouteResult();
		const HtsJobs::Place* A = Data.FindPlace(From);
		const HtsJobs::Place* B = Data.FindPlace(To);
		if (!A || !B) return false;
		if (Paths.Find(From, To, Out.Line)) return true;
		Out.Line = { LatLon{ A->Lat, A->Lon }, LatLon{ B->Lat, B->Lon } };
		Out.bStraight = true;
		return true;
	}

	std::vector<LatLon> Reveal(const std::vector<LatLon>& Line, double Fraction)
	{
		std::vector<LatLon> Out;
		if (Line.size() < 2 || !(Fraction > 0.0)) return Out;
		if (Fraction >= 1.0) return Line;
		double Total = 0.0;
		for (size_t I = 1; I < Line.size(); ++I) Total += std::hypot(Line[I].Lat - Line[I - 1].Lat, Line[I].Lon - Line[I - 1].Lon);
		if (!(Total > 0.0)) return Line;
		double Left = Total * Fraction;
		Out.push_back(Line.front());
		for (size_t I = 1; I < Line.size(); ++I)
		{
			const double Seg = std::hypot(Line[I].Lat - Line[I - 1].Lat, Line[I].Lon - Line[I - 1].Lon);
			if (Seg >= Left)
			{
				const double T = Seg > 0.0 ? Left / Seg : 0.0;
				Out.push_back(LatLon{ Line[I - 1].Lat + (Line[I].Lat - Line[I - 1].Lat) * T, Line[I - 1].Lon + (Line[I].Lon - Line[I - 1].Lon) * T });
				return Out;
			}
			Out.push_back(Line[I]);
			Left -= Seg;
		}
		return Out;
	}

	int HitPin(const std::vector<std::pair<double, double>>& Px, double X, double Y, double Radius)
	{
		int Best = -1;
		double BestD = Radius * Radius;
		for (size_t I = 0; I < Px.size(); ++I)
		{
			const double D = (Px[I].first - X) * (Px[I].first - X) + (Px[I].second - Y) * (Px[I].second - Y);
			if (D <= BestD) { BestD = D; Best = static_cast<int>(I); }
		}
		return Best;
	}

	std::vector<Pin> PinsForJobs(const HtsJobs::JobData& Data, const std::vector<HtsJobs::Job>& Jobs)
	{
		std::vector<Pin> Pins;
		const auto Add = [&](const std::string& Id)
		{
			for (Pin& P : Pins) if (P.PlaceId == Id) { ++P.JobCount; return; }
			const HtsJobs::Place* Pl = Data.FindPlace(Id);
			if (!Pl) return;
			Pins.push_back(Pin{ Id, LatLon{ Pl->Lat, Pl->Lon }, 1 });
		};
		for (const HtsJobs::Job& J : Jobs) { Add(J.From); if (J.To != J.From) Add(J.To); }
		return Pins;
	}

	std::vector<size_t> JobsAtPlace(const std::vector<HtsJobs::Job>& Jobs, const std::string& PlaceId)
	{
		std::vector<size_t> Out;
		for (size_t I = 0; I < Jobs.size(); ++I) if (Jobs[I].From == PlaceId || Jobs[I].To == PlaceId) Out.push_back(I);
		return Out;
	}
}

namespace HtsUi::JobMap
{
	int TerrainBand(double AltM)
	{
		if (!(AltM >= TerrainPlainsMaxM)) return 0;   // also NaN and negative
		return AltM < TerrainLowerMaxM ? 1 : 2;
	}

	bool JobInTerrain(const HtsJobs::JobData& Data, const HtsJobs::Job& J, int Band)
	{
		if (Band < 0) return true;
		for (const std::string* Id : { &J.From, &J.To })
			if (const HtsJobs::Yard* Y = Data.FindYard(*Id)) if (TerrainBand(Y->AltM) == Band) return true;
		return false;
	}
}

namespace HtsUi::JobMap
{
	bool LoadLabels(std::string_view Text, std::vector<Label>& Out, std::string& Error)
	{
		Out.clear();
		HtsWorld::Json Root;
		if (!HtsWorld::ParseJson(Text, Root, Error)) return false;
		const HtsWorld::Json* List = Root.Find("labels");
		if (!List || !List->IsArray()) { Error = "no labels array"; return false; }
		for (const HtsWorld::Json& E : List->Items)
		{
			Label L;
			L.En = E.StringOr("en");
			L.Hi = E.StringOr("hi");
			const HtsWorld::Json* Lat = E.Find("lat");
			const HtsWorld::Json* Lon = E.Find("lon");
			if (L.En.empty() || !Lat || !Lon || !Lat->IsNumber() || !Lon->IsNumber()) continue;
			L.At = LatLon{ E.NumberOr("lat", 0.0), E.NumberOr("lon", 0.0) };
			if (!std::isfinite(L.At.Lat) || !std::isfinite(L.At.Lon) || std::fabs(L.At.Lat) > 90.0 || std::fabs(L.At.Lon) > 180.0) continue;
			if (L.Hi.empty()) L.Hi = L.En;
			L.PeakM = std::max(0.0, E.NumberOr("peak_m", 0.0));
			Out.push_back(std::move(L));
		}
		return true;
	}
}
