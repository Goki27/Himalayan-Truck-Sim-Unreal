#include "HtsContact.h"

namespace Hts
{
	namespace
	{
		double Dot(const Vec3& A, const Vec3& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
		bool Finite(const Vec3& V) { return IsFinite(V.X) && IsFinite(V.Y) && IsFinite(V.Z); }

		/** Channels into 0..1, anything not finite makes the whole colour a plain grey. */
		PaintColour Sanitised(const PaintColour& C)
		{
			if (!IsFinite(C.R) || !IsFinite(C.G) || !IsFinite(C.B)) return PaintColour{ 0.5, 0.5, 0.5 };
			return PaintColour{ Clamp01(C.R), Clamp01(C.G), Clamp01(C.B) };
		}
		double MaxChannel(const PaintColour& C) { return std::max(C.R, std::max(C.G, C.B)); }
		double MinChannel(const PaintColour& C) { return std::min(C.R, std::min(C.G, C.B)); }
		double SaturationOf(const PaintColour& C) { const double M = MaxChannel(C); return M > 0.0 ? (M - MinChannel(C)) / M : 0.0; }
	}

	double ClosingSpeed(const Vec3& PosA, const Vec3& VelA, const Vec3& PosB, const Vec3& VelB)
	{
		const Vec3 D = PosB - PosA;
		const double L = D.Length();
		if (!IsFinite(L) || L < 1e-9 || !Finite(VelA) || !Finite(VelB)) return 0.0;
		return -Dot(VelB - VelA, D) / L;
	}

	bool UpdateSolid(bool bWasSolid, double Gap, double Closing, const ContactRule& Rule)
	{
		if (!IsFinite(Gap)) return bWasSolid; // a broken measurement changes nothing: a solid car is not dropped, a ghost not made solid
		if (!IsFinite(Closing)) Closing = 0.0;
		const double Within = Rule.SolidWithin + (bWasSolid ? Rule.ReleaseMargin : 0.0);
		const double Time = Rule.SolidTime + (bWasSolid ? Rule.ReleaseTimeMargin : 0.0);
		return Gap < Within || (Closing > 0.0 && Gap / Closing < Time);
	}

	bool IsHardHit(const Vec3& Normal, const Vec3& VelA, const Vec3& VelB, const ContactRule& Rule)
	{
		const double N = Normal.Length();
		if (!IsFinite(N) || N < 1e-9 || !Finite(VelA) || !Finite(VelB)) return false;
		// the truck (A) driving into the car, or scraping it fast while it drives itself; a traffic car (B) striking the truck only in a real
		// crash: a jam's crawl past the standing truck is no crash (28 Oct: handed to physics overlapping the truck, a lorry rolled onto the cab)
		const Vec3 Rel = VelA - VelB;
		const double Closing = std::fabs(Dot(Rel, Normal)) / N, TruckIn = std::fabs(Dot(VelA, Normal)) / N, CarIn = std::fabs(Dot(VelB, Normal)) / N;
		return (Closing >= Rule.HardHitSpeed && TruckIn >= Rule.HardHitSpeed) || (Rel.Length() >= Rule.ScrapeSpeed && VelA.Length() >= Rule.ScrapeSpeed) ||
			(Closing >= Rule.CarHitSpeed && CarIn >= Rule.CarHitSpeed);
	}

	namespace
	{
		bool Finite(const ContactBox& B)
		{
			return IsFinite(B.Centre.X) && IsFinite(B.Centre.Y) && IsFinite(B.Forward.X) && IsFinite(B.Forward.Y) && IsFinite(B.HalfLen) && IsFinite(B.HalfWidth) &&
				IsFinite(B.Velocity.X) && IsFinite(B.Velocity.Y);
		}
		/** Half the length of the box's shadow on a unit axis. */
		double Reach(const ContactBox& B, const Vec2& F, const Vec2& Axis) { return B.HalfLen * std::fabs(F.Dot(Axis)) + B.HalfWidth * std::fabs(F.Right().Dot(Axis)); }
	}

	bool BoxesOverlap(const ContactBox& A, const ContactBox& B)
	{
		if (!Finite(A) || !Finite(B)) return false;
		// one under the other (a bridge, a stacked switchback): apart, whatever the plan view says
		if (A.HalfHeight > 0.0 && B.HalfHeight > 0.0 && IsFinite(A.Z) && IsFinite(B.Z) && std::fabs(A.Z - B.Z) > A.HalfHeight + B.HalfHeight) return false;
		const Vec2 Fa = A.Forward.Normalized(), Fb = B.Forward.Normalized();
		const Vec2 D = B.Centre - A.Centre;
		for (const Vec2& Axis : { Fa, Fa.Right(), Fb, Fb.Right() }) // separating axes: the faces of both boxes
			if (std::fabs(D.Dot(Axis)) > Reach(A, Fa, Axis) + Reach(B, Fb, Axis)) return false;
		return true;
	}

	bool PredictHardContact(const ContactBox& Player, const ContactBox& Car, double Horizon, const ContactRule& Rule)
	{
		if (!Finite(Player) || !Finite(Car) || !IsFinite(Horizon) || Horizon < 0.0) return false;
		constexpr int Steps = 3;
		for (int K = 0; K <= Steps; ++K)
		{
			const double T = Horizon * K / Steps;
			ContactBox P = Player, C = Car;
			P.Centre = P.Centre + P.Velocity * T;
			C.Centre = C.Centre + C.Velocity * T;
			if (!BoxesOverlap(P, C)) continue;
			// the contact normal is the face axis the boxes overlap least along, pointing from the truck to the car (1 Nov: the line between the
			// centres lies along the road for a car beside a 10 m truck's front quarter, so a brush at 43 km/h past the standing truck counted as
			// 43 km/h into it and the car was launched onto the parapet); a car not coming closer along it is leaving or brushing past
			const Vec2 Fa = P.Forward.Normalized(), Fc = C.Forward.Normalized(), D = C.Centre - P.Centre;
			Vec2 N;
			double Least = Unlimited;
			for (const Vec2& Axis : { Fa, Fa.Right(), Fc, Fc.Right() })
			{
				const double Depth = Reach(P, Fa, Axis) + Reach(C, Fc, Axis) - std::fabs(D.Dot(Axis));
				if (Depth < Least) { Least = Depth; N = D.Dot(Axis) >= 0.0 ? Axis : Axis * -1.0; }
			}
			if ((C.Velocity - P.Velocity).Dot(N) >= 0.0) return false;
			return IsHardHit(Vec3(N.X, N.Y, 0.0), Vec3(Player.Velocity.X, Player.Velocity.Y, 0.0), Vec3(Car.Velocity.X, Car.Velocity.Y, 0.0), Rule);
		}
		return false;
	}

	bool WearsCarPaint(VehicleCategory Category)
	{
		switch (Category)
		{
		case VehicleCategory::Hatchback: case VehicleCategory::Suv: case VehicleCategory::Mpv: case VehicleCategory::Van: case VehicleCategory::Pickup: return true;
		default: return false;
		}
	}

	bool IsUnbelievablePaint(const PaintColour& C, const PaintRule& Rule)
	{
		const PaintColour S = Sanitised(C);
		constexpr double Eps = 1e-6;
		return SaturationOf(S) > Rule.ColourfulFrom + Eps && MaxChannel(S) > Rule.MaxColourfulValue + Eps; // colourful AND bright: neon
	}

	PaintColour BelievablePaint(const PaintColour& C, const PaintRule& Rule)
	{
		const PaintColour S = Sanitised(C);
		if (!IsUnbelievablePaint(S, Rule)) return S;
		// the same hue: each channel's place between the darkest and the brightest one is kept, saturation and brightness are capped
		const double Hi = MaxChannel(S), Lo = MinChannel(S);
		const double Sat = std::min(SaturationOf(S), Rule.MaxSaturation);
		const double Val = std::min(Hi, Rule.MaxColourfulValue);
		const auto Channel = [&](double V) { const double H = Hi > Lo ? (V - Lo) / (Hi - Lo) : 1.0; return Val * (1.0 - Sat * (1.0 - H)); };
		return PaintColour{ Channel(S.R), Channel(S.G), Channel(S.B) };
	}
}
