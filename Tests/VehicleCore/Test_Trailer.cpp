// The articulated lorry against real ones (producer 2026-10-24 night: trailer off-tracking, jackknife, trailer sway): the Monal tractor and the 13.6 m box trailer of the game, joined by the harness's
// ball joint at the fifth wheel (Artic.h). The vehicles are the core's own; the bands are real-world numbers (Docs/DRIVING.md "Realism targets", trailer rows). Plain C++, no Unreal.
#include "HtsTest.h"
#include "Artic.h"

using namespace HtsVeh;

#define HTS_BAND(Label, Value, Lo, Hi) \
	do { const double V_ = (Value); std::printf("    %-70s %9.2f   band %.2f .. %.2f%s\n", Label, V_, static_cast<double>(Lo), static_cast<double>(Hi), (V_ >= (Lo) && V_ <= (Hi)) ? "" : "   <== OUT"); \
		HTS_CHECK_MSG(V_ >= (Lo) && V_ <= (Hi), std::string(Label) + " = " + HtsTest::Show(V_) + ", band " + HtsTest::Show(static_cast<double>(Lo)) + " .. " + HtsTest::Show(static_cast<double>(Hi))); } while (false)

namespace
{
	bool Fin(double X) { return std::isfinite(X); }

	/** The speed of the tractor along its heading. */
	double Speed(const Artic& A) { return A.Tractor.SpeedMs(); }

	/** Throttle that holds a speed (a driver who keeps the speed). */
	void Hold(Artic& A, double Ms) { A.Tractor.In.Throttle = Clamp(0.3 + 0.6 * (Ms - Speed(A)), 0.0, 1.0); }

	/** Velocity of a point of a body in the world. */
	V3 VelAt(const Rig& R, const V3& P) { return R.B.V + Cross(R.B.W, P - R.B.Com); }
}

HTS_TEST(Trailer_Joint_Holds_And_Carries_Its_Share)
{
	Terrain G = FlatGround();
	for (const double CargoT : { 0.0, 24.0 })
	{
		Artic A;
		A.Init(G, 0.0, 0.0, 0.0, CargoT);
		double MaxGap = 0.0;
		for (int I = 0; I < 120 * 6; ++I) { A.Step(); MaxGap = std::max(MaxGap, A.JointGap()); }
		const double FifthKg = A.LastImpulse.Z / A.Tractor.Dt / Gravity;
		const double Share = FifthKg / A.TrailerMassKg;
		std::printf("    trailer with %.0f t cargo at rest: joint gap up to %.1f mm, fifth wheel carries %.1f t = %.0f %% of the trailer\n", CargoT, MaxGap * 1000.0, FifthKg * 1e-3, Share * 100.0);
		HTS_CHECK_MSG(MaxGap < 0.03, "the joint holds within 3 cm at rest");
		HTS_BAND(CargoT > 0.0 ? "laden: fifth wheel load / trailer weight" : "empty: fifth wheel load / trailer weight", Share, 0.30, 0.55);
		HTS_BAND(CargoT > 0.0 ? "laden: fifth wheel load (t); the legal limit is 12-15 t" : "empty: fifth wheel load (t)", FifthKg * 1e-3, 2.0, 15.5);
	}
	// driven away and steered both ways: the joint keeps its gap
	Artic A;
	A.Init(G, 0.0, 0.0, 0.0, 24.0);
	double MaxGap = 0.0, MaxArt = 0.0;
	for (int I = 0; I < 120 * 40; ++I)
	{
		Hold(A, 6.0);
		A.Tractor.In.Steer = 0.5 * std::sin(I / 120.0 * 0.5);
		A.Step();
		MaxGap = std::max(MaxGap, A.JointGap());
		MaxArt = std::max(MaxArt, std::fabs(A.ArticulationDeg()));
	}
	std::printf("    driven with the steering swinging: joint gap up to %.1f mm, articulation up to %.0f deg\n", MaxGap * 1000.0, MaxArt);
	HTS_CHECK_MSG(MaxGap < 0.05, "the joint holds within 5 cm in a drive");
	HTS_CHECK(Fin(A.Tractor.B.V.Size()) && Fin(A.Trailer.B.V.Size()));
}

HTS_TEST(Trailer_Offtracking_In_A_Steady_Turn)
{
	// the trailer's axles cut inside the tractor's: in a steady turn the radius of the trailer's axle group is sqrt(R_tractor_tandem^2 - L^2), L = fifth wheel to the axle group (10.4 m): a 13.6 m semi
	// on a 14 m tandem radius runs 9.4 m, 4.6 m inside (EU directive 96/53 asks a semi to turn between a 12.5 m outer and a 5.3 m inner radius, 7.2 m of sweep). (derived from the kinematics + web memory)
	Terrain G = FlatGround();
	for (const double Rtand : { 14.0, 20.0, 30.0 })
	{
		Artic A;
		A.Init(G, 0.0, 0.0, 0.0, 24.0);
		const double Delta = std::atan(A.Tractor.S.SteerWheelbase / Rtand);
		const double Steer = Delta / Deg2Rad(A.Tractor.S.Axles[0].MaxSteerDeg);
		A.Tractor.B.V = V3(2.0, 0.0, 0.0); A.Tractor.Veh->OnTeleport(2.0);
		A.Trailer.B.V = V3(2.0, 0.0, 0.0); A.Trailer.Veh->OnTeleport(2.0);
		for (int I = 0; I < 120 * 70; ++I)
		{
			Hold(A, 2.0);
			A.Tractor.In.Steer = I > 120 * 3 ? Steer : 0.0;
			A.Step();
		}
		const double W = std::fabs(A.Tractor.B.W.Z);
		const double RT = VelAt(A.Tractor, A.TractorTandemWorld()).Size() / W;
		const double RA = VelAt(A.Trailer, A.TrailerAxlesWorld()).Size() / W;
		const double Pred = std::sqrt(std::max(0.0, RT * RT - 10.41 * 10.41));
		std::printf("    tandem radius %.1f m (asked %.1f): trailer axles at %.2f m, kinematics say %.2f m, off-tracking %.1f m, articulation %.1f deg\n", RT, Rtand, RA, Pred, RT - RA, A.ArticulationDeg());
		HTS_BAND("trailer axle radius / kinematic prediction", RA / Pred, 0.92, 1.08);
		HTS_CHECK(RA < RT);
	}
}

namespace
{
	struct BrakeRun { double MaxArtDeg = 0.0, FinalArtDeg = 0.0, Stop = 0.0, TractorYawDeg = 0.0, StopTime = 0.0; bool bLockedTrailer = false; };

	/** Full brake from Kmh with the steering straight, on a road of friction Mu. */
	BrakeRun BrakeHard(double CargoT, double Kmh, double Mu, bool bAbs)
	{
		Terrain G = SlopedGround(0.0, 0.02);      // a road with a 2 % camber: the small push that makes a jackknife start
		G.Mu = [Mu](double, double) { return Mu; };
		Artic A;
		A.Init(G, 0.0, 0.0, 0.0, CargoT, bAbs, bAbs);
		A.Tractor.B.V = V3(Kmh / 3.6, 0, 0); A.Tractor.Veh->OnTeleport(Kmh / 3.6);
		A.Trailer.B.V = V3(Kmh / 3.6, 0, 0); A.Trailer.Veh->OnTeleport(Kmh / 3.6);
		A.Tractor.In.ForceGear = 11;       // a gear whose redline is above the speed (gear 8 of the Monal tops out at 58 km/h)
		for (int I = 0; I < 120 * 6; ++I) { Hold(A, Kmh / 3.6); A.Step(); }
		A.Tractor.In.Throttle = 0.0; A.Tractor.In.Brake = 1.0; A.Tractor.In.ForceGear = INT32_MIN;
		const V3 P0 = A.Tractor.B.Origin;
		BrakeRun R;
		const double Yaw0 = A.Tractor.YawDeg();
		for (int I = 0; I < 120 * 14; ++I)
		{
			A.Tractor.In.Steer = I < 36 ? 0.03 : 0.0;       // a twitch of the wheel as the pedal goes down
			A.Step();
			R.MaxArtDeg = std::max(R.MaxArtDeg, std::fabs(A.ArticulationDeg()));
			R.TractorYawDeg = std::max(R.TractorYawDeg, std::fabs(A.Tractor.YawDeg() - Yaw0));
			for (const WheelOut& W : A.Trailer.Veh->Output().Wheels) R.bLockedTrailer |= W.bLocked && A.Trailer.SpeedMs() > 3.0;
			if (A.Tractor.SpeedMs() < 0.3 && R.StopTime == 0.0) { R.StopTime = I * A.Tractor.Dt; R.Stop = (A.Tractor.B.Origin - P0).Size(); }
		}
		R.FinalArtDeg = std::fabs(A.ArticulationDeg());
		return R;
	}
}

HTS_TEST(Trailer_Braking_And_Jackknife)
{
	// the laden 40 t lorry from 60 km/h: (derived) v^2 / (2 mu_eff g) plus the build-up of the air brakes. ABS shortens the stop on a low-friction road and keeps the trailer behind the tractor; without it
	// an empty trailer, whose brakes are sized for 31 t, locks first on ice and swings out (trailer swing, the start of a jackknife): the camber of the road and a twitch of the wheel start it
	const BrakeRun LDry = BrakeHard(24.0, 60.0, 1.0, true), EDry = BrakeHard(0.0, 60.0, 1.0, true), LDryNo = BrakeHard(24.0, 60.0, 1.0, false);
	HTS_BAND("laden, dry, ABS: stop from 60 km/h (m)", LDry.Stop, 28.0, 44.0);
	HTS_BAND("empty, dry, ABS: stop from 60 km/h (m)", EDry.Stop, 26.0, 42.0);
	HTS_CHECK_MSG(LDryNo.Stop >= LDry.Stop, "ABS does not lengthen the stop on dry asphalt");
	HTS_CHECK_MSG(LDryNo.bLockedTrailer, "without ABS the trailer wheels lock in a full stop");
	HTS_BAND("laden, wet (mu 0.5), ABS: stop (m)", BrakeHard(24.0, 60.0, 0.5, true).Stop, 45.0, 65.0);
	HTS_BAND("laden, snow (mu 0.25), ABS: stop (m)", BrakeHard(24.0, 60.0, 0.25, true).Stop, 60.0, 90.0);
	const BrakeRun IceNo = BrakeHard(0.0, 60.0, 0.25, false), IceAbs = BrakeHard(0.0, 60.0, 0.25, true);
	HTS_BAND("empty trailer, mu 0.25, no ABS: trailer swing (deg)", IceNo.MaxArtDeg, 10.0, 90.0);
	HTS_BAND("empty trailer, mu 0.25, ABS: articulation (deg)", IceAbs.MaxArtDeg, 0.0, 10.0);
	HTS_CHECK_MSG(IceAbs.MaxArtDeg < 0.4 * IceNo.MaxArtDeg, "ABS keeps the trailer behind the tractor");
	for (const double Mu : { 1.0, 0.5 })
		for (const double CargoT : { 0.0, 24.0 })
			HTS_CHECK_MSG(BrakeHard(CargoT, 60.0, Mu, false).MaxArtDeg < 5.0, "no swing on a road with grip: mu " + HtsTest::Show(Mu) + ", cargo " + HtsTest::Show(CargoT) + " t");
}


namespace
{
	/** Lateral acceleration of a body's centre of mass along its right vector from the change of its velocity (the gravity is vertical, it does not enter). */
	struct LatMeter
	{
		V3 Prev; bool bHave = false; double Peak = 0.0;
		void Update(const Rig& R)
		{
			if (bHave) { const V3 A = (R.B.V - Prev) * (1.0 / R.Dt); Peak = std::max(Peak, std::fabs(Dot(A, R.B.R.Right))); }
			Prev = R.B.V; bHave = true;
		}
	};

	struct Lane { double TractorG = 0.0, TrailerG = 0.0, ArtPeak = 0.0, ArtAfter = 0.0, SpeedEnd = 0.0; };

	/** One sine pulse of the steering (period T, amplitude A of the full lock) at Kmh with the speed held. */
	Lane SineSteer(double CargoT, double Kmh, double Amp, double Period)
	{
		Terrain G = FlatGround();
		Artic A;
		A.Init(G, 0.0, 0.0, 0.0, CargoT);
		A.Tractor.B.V = V3(Kmh / 3.6, 0, 0); A.Tractor.Veh->OnTeleport(Kmh / 3.6);
		A.Trailer.B.V = V3(Kmh / 3.6, 0, 0); A.Trailer.Veh->OnTeleport(Kmh / 3.6);
		A.Tractor.In.ForceGear = 11;       // a gear whose redline is above the speed (gear 8 of the Monal tops out at 58 km/h)
		for (int I = 0; I < 120 * 8; ++I) { Hold(A, Kmh / 3.6); A.Step(); }
		A.Tractor.In.ForceGear = INT32_MIN;
		LatMeter Mt, Ml;
		Lane R;
		for (int I = 0; I < 120 * 22; ++I)
		{
			const double T = I / 120.0;
			Hold(A, Kmh / 3.6);
			A.Tractor.In.Steer = T < Period ? Amp * std::sin(6.283185307 * T / Period) : 0.0;
			A.Step();
			Mt.Update(A.Tractor); Ml.Update(A.Trailer);
			if (T < 14.0) R.ArtPeak = std::max(R.ArtPeak, std::fabs(A.ArticulationDeg()));
			if (T > 18.0) R.ArtAfter = std::max(R.ArtAfter, std::fabs(A.ArticulationDeg()));
		}
		R.TractorG = Mt.Peak / Gravity; R.TrailerG = Ml.Peak / Gravity; R.SpeedEnd = A.Tractor.SpeedMs();
		return R;
	}
}

HTS_TEST(Trailer_Sway_In_A_Lane_Change)
{
	// a single sine steer pulse at 80 km/h (ISO 14791 style): the lateral acceleration of the trailer's centre of mass against the tractor's is the rearward amplification; a tractor-semitrailer shows 1.0-1.4
	// (UMTRI / ISO 14791: from memory, not confirmed by a search; B-doubles 1.6-2.1), the articulation damps out within the 18 s
	for (const double CargoT : { 0.0, 24.0 })
		for (const double Period : { 3.0, 4.5 })
		{
			const Lane L = SineSteer(CargoT, 80.0, 0.05, Period);
			char Label[140];
			std::snprintf(Label, sizeof(Label), "%s, 80 km/h, sine period %.1f s: rearward amplification", CargoT > 0.0 ? "laden" : "empty", Period);
			HTS_BAND(Label, L.TrailerG / std::max(1e-3, L.TractorG), 0.80, 1.50);
			HTS_BAND("  tractor lateral acceleration (g)", L.TractorG, 0.10, 0.35);
			HTS_CHECK_MSG(L.ArtAfter < 0.5, "the articulation has died out after 18 s: " + HtsTest::Show(L.ArtAfter) + " deg");
		}
}


namespace
{
	struct Roll { double LiftG = -1.0, SlideG = -1.0, MaxG = 0.0, Kmh = 0.0, RollDeg = 0.0; bool bTrailerLifts = false; };

	/** A circle of Radius m (tractor tandem), steering from the kinematic angle, the speed ramped by 0.05 m/s2 on high grip until a wheel side of the trailer or the tractor unloads; both bodies follow the ramp. */
	Roll RollOverCircle(double CargoT, double Radius, double Mu, bool bRsc = false)
	{
		Terrain G = FlatGround();
		G.Mu = [Mu](double, double) { return Mu; };
		Artic A;
		A.bRsc = bRsc;
		A.Init(G, 0.0, 0.0, 0.0, CargoT);
		const double Delta = std::atan(A.Tractor.S.SteerWheelbase / Radius);
		const double Steer = Delta / Deg2Rad(A.Tractor.S.Axles[0].MaxSteerDeg);
		A.Tractor.B.V = V3(4.0, 0, 0); A.Tractor.Veh->OnTeleport(4.0);
		A.Trailer.B.V = V3(4.0, 0, 0); A.Trailer.Veh->OnTeleport(4.0);
		Roll R;
		for (int I = 0; I < 120 * 280; ++I)
		{
			const double Target = std::min(30.0, 4.0 + 0.05 * I / 120.0);
			A.Tractor.In.ForceGear = 5;
			A.Tractor.In.Throttle = Clamp(0.4 + 0.5 * (Target - A.Tractor.SpeedMs()), 0.0, 1.0);
			A.Tractor.In.Steer = I > 120 * 8 ? Steer : 0.0;
			A.Step();
			if (!bRsc && A.Tractor.SpeedMs() > 3.0 && A.Tractor.SpeedMs() < Target)
			{
				const double K = Target / A.Tractor.SpeedMs();
				A.Tractor.B.V.X *= K; A.Tractor.B.V.Y *= K; A.Trailer.B.V.X *= K; A.Trailer.B.V.Y *= K;
			}
			if (I < 120 * 14) continue;
			const double V = A.Tractor.SpeedMs();
			const double Lat = V * std::fabs(A.Tractor.B.W.Z) / Gravity;
			R.MaxG = std::max(R.MaxG, Lat);
			auto Unloaded = [](const Rig& Q) { double Sa = 0.0, Sb = 0.0; const auto& W = Q.Veh->Output().Wheels; for (size_t K = 0; K < W.size(); ++K) (K % 2 == 0 ? Sa : Sb) += W[K].Load; return std::min(Sa, Sb) < 0.03 * Q.MassKg * Gravity * 0.25; };
			if (R.LiftG < 0.0 && (Unloaded(A.Trailer) || Unloaded(A.Tractor)))
			{
				R.LiftG = Lat; R.Kmh = V * 3.6; R.bTrailerLifts = Unloaded(A.Trailer); R.RollDeg = std::fabs(A.Trailer.RollDeg()); break;
			}
			if (R.SlideG < 0.0 && V > 5.0 && V / std::max(1e-3, std::fabs(A.Tractor.B.W.Z)) > Radius * 1.35) { R.SlideG = Lat; break; }
		}
		return R;
	}
}

HTS_TEST(Trailer_Rollover_By_Cargo)
{
	// the rollover threshold of the whole lorry on a 50 m circle falls with the cargo (the cog goes up from 1.76 to 2.36 m): (web) UMTRI: loaded heavy trucks 0.25-0.5 g, worst-case load 0.25 g, empty higher.
	// Known: the spec's trailer track is the rig report of the asset (1.61 m between the wheel groups, a real semi-trailer has 1.8-2.0 m), so the fully loaded trailer lies a little under the UMTRI worst case.
	const Roll E = RollOverCircle(0.0, 50.0, 2.0), M = RollOverCircle(12.0, 50.0, 2.0), F = RollOverCircle(24.0, 50.0, 2.0);
	HTS_BAND("empty trailer: a wheel side unloads at (g)", E.LiftG, 0.30, 0.55);
	HTS_BAND("12 t cargo: a wheel side unloads at (g)", M.LiftG, 0.22, 0.45);
	HTS_BAND("24 t cargo (cog 2.36 m): a wheel side unloads at (g)", F.LiftG, 0.18, 0.40);
	HTS_CHECK_MSG(E.LiftG > M.LiftG && M.LiftG > F.LiftG, "the more cargo the lower the rollover threshold");
	HTS_CHECK_MSG(F.bTrailerLifts, "it is the trailer that tips first, not the tractor");
	// on dry asphalt a loaded semi rolls before it slides (a tall load: the tyres hold more than the body can)
	const Roll DryM = RollOverCircle(12.0, 50.0, 1.0), DryF = RollOverCircle(24.0, 50.0, 1.0);
	HTS_CHECK_MSG(DryM.LiftG > 0.0 && DryF.LiftG > 0.0, "on dry asphalt the loaded trailer lifts a wheel side before the path opens up");
}

HTS_TEST(Trailer_Break_Reverse_Reset_And_Garbage)
{
	Terrain G = FlatGround();
	// reversing with the wheel held over: a trailer is unstable backwards and folds (a jackknife). The articulation grows past 60 degrees; nothing may turn into NaN and the joint must hold
	{
		Artic A;
		A.Init(G, 0.0, 0.0, 0.0, 24.0);
		A.Tractor.In.bAutomatic = true;
		A.Tractor.In.Brake = 0.5;                  // at a stop the pedal selects reverse
		A.Run(3.0);
		A.Tractor.In.Brake = 0.0;
		double MaxArt = 0.0, MaxGap = 0.0;
		for (int I = 0; I < 120 * 30; ++I)
		{
			A.Tractor.In.Throttle = Clamp(0.5 * (2.0 - std::fabs(A.Tractor.SpeedMs())), 0.0, 0.6);
			A.Tractor.In.Steer = 0.5;
			A.Step();
			MaxArt = std::max(MaxArt, std::fabs(A.ArticulationDeg()));
			MaxGap = std::max(MaxGap, A.JointGap());
			if (!Fin(A.Trailer.B.V.Size()) || !Fin(A.Tractor.B.V.Size())) { HTS_FAIL("NaN while reversing"); return; }
		}
		std::printf("    reversing with the wheel over: articulation up to %.0f deg, joint gap up to %.1f cm\n", MaxArt, MaxGap * 100.0);
		HTS_CHECK_MSG(MaxGap < 0.25, "the joint holds even when the lorry folds");
	}
	// the game resets the tractor but not the trailer (ResetUpright): the joint is 3 m apart for a moment; the lorry must come back together without a launch
	{
		Artic A;
		A.Init(G, 0.0, 0.0, 0.0, 24.0);
		A.Tractor.In.Throttle = 0.4;
		A.Run(5.0);
		A.Tractor.B.Origin += V3(0.0, 3.0, 0.0); A.Tractor.UpdateCom();
		A.Tractor.Veh->OnTeleport(A.Tractor.SpeedMs());
		double MaxSpeed = 0.0, MaxUp = 0.0;
		for (int I = 0; I < 120 * 8; ++I)
		{
			A.Tractor.In.Throttle = 0.0; A.Tractor.In.Brake = 0.3;
			A.Step();
			MaxSpeed = std::max(MaxSpeed, std::max(A.Tractor.B.V.Size(), A.Trailer.B.V.Size()));
			MaxUp = std::max(MaxUp, std::max(A.Tractor.B.V.Z, A.Trailer.B.V.Z));
			if (!Fin(A.Trailer.B.V.Size()) || !Fin(A.Tractor.B.V.Size())) { HTS_FAIL("NaN after the tractor reset"); return; }
		}
		std::printf("    tractor moved 3 m sideways: fastest %.1f m/s, highest upward speed %.2f m/s, joint gap after 8 s %.1f cm\n", MaxSpeed, MaxUp, A.JointGap() * 100.0);
		HTS_CHECK_MSG(MaxSpeed < 25.0 && MaxUp < 3.0, "the lorry is pulled together without being thrown");
		HTS_CHECK_MSG(A.JointGap() < 0.1, "joined again");
	}
	// garbage on the brake line and at the trailer's core: the trailer's vehicle sanitises like any other
	{
		Artic A;
		A.Init(G, 0.0, 0.0, 0.0, 24.0);
		A.Tractor.B.V = V3(15.0, 0, 0); A.Trailer.B.V = V3(15.0, 0, 0);
		A.Tractor.Veh->OnTeleport(15.0); A.Trailer.Veh->OnTeleport(15.0);
		A.Tractor.In.Brake = std::nan("");
		A.Run(1.0);
		A.Tractor.In.Brake = 1e300;
		A.Run(1.0);
		HTS_CHECK(Fin(A.Trailer.B.V.Size()) && Fin(A.Tractor.B.V.Size()));
		HTS_CHECK(Fin(A.Trailer.Veh->Output().BrakeTempMax));
	}
}

HTS_TEST(Trailer_Crosswind_Overturns_An_Empty_Box_Before_A_Loaded_One)
{
	// a gale on a pass: an empty 13.6 m box trailer (7.4 t, 46 m2 of side drag area at 2.7 m) is overturned by a crosswind of 25-30 m/s (accident analyses of empty trailers on bridges and passes, from memory, not
	// confirmed by a search; (derived) tipping about the wheels: F h = m g half track -> 28 m/s); loaded with 24 t it stands far longer. The lorry stands with the parking brake on, the wind rises by 1 m/s per second.
	Terrain G = FlatGround();
	for (const double CargoT : { 0.0, 24.0 })
	{
		Artic A;
		A.Init(G, 0.0, 0.0, 0.0, CargoT);
		A.Tractor.In.bParkingBrake = true;
		A.Run(3.0);                                              // settle on the springs first
		double TipAt = -1.0;
		for (int I = 0; I < 120 * 70 && TipAt < 0.0; ++I)
		{
			const double Wind = I / 120.0;
			A.Tractor.In.Wind = V3(0.0, Wind, 0.0);                    // blowing towards +y, onto the right side of the lorry
			A.Step();
			double Sa = 0.0, Sb = 0.0;
			const auto& W = A.Trailer.Veh->Output().Wheels;
			for (size_t K = 0; K < W.size(); ++K) (K % 2 == 0 ? Sa : Sb) += W[K].Load;
			if (std::min(Sa, Sb) < 0.03 * A.Trailer.MassKg * Gravity * 0.25) TipAt = Wind;
			if (std::fabs(A.Trailer.RollDeg()) > 25.0) TipAt = Wind;
		}
		std::printf("    %.0f t cargo: the windward side of the trailer lifts at a crosswind of %.1f m/s\n", CargoT, TipAt);
		if (CargoT == 0.0) HTS_BAND("empty box trailer: crosswind that lifts a wheel side (m/s)", TipAt, 20.0, 35.0);
		else HTS_BAND("loaded trailer (24 t): crosswind that lifts a wheel side (m/s)", TipAt < 0.0 ? 99.0 : TipAt, 35.0, 120.0);
	}
}

HTS_TEST(Trailer_Roll_Stability_Control_Holds_The_Loaded_Lorry)
{
	// the tractor's roll stability control with the trailer-aware threshold (0.17 g: under the 0.22 g of the fully loaded trailer): the loaded lorry stops short of the rollover on the 50 m circle
	for (const double CargoT : { 12.0, 24.0 })
	{
		const Roll Off = RollOverCircle(CargoT, 50.0, 2.0, false), On = RollOverCircle(CargoT, 50.0, 2.0, true);
		std::printf("    %.0f t cargo: without RSC a side unloads at %.2f g; with RSC the highest lateral acceleration is %.2f g%s\n", CargoT, Off.LiftG, On.MaxG, On.LiftG > 0.0 ? "  AND A SIDE LIFTS" : "");
		HTS_CHECK_MSG(Off.LiftG > 0.0 && On.LiftG < 0.0, std::to_string(CargoT) + " t: RSC keeps the wheels down where the lorry lifts without it");
		HTS_BAND("  with RSC: highest lateral acceleration (g)", On.MaxG, 0.12, Off.LiftG);
	}
}
