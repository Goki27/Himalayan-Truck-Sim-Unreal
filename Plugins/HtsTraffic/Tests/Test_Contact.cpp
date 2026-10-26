#include "HtsTest.h"

#include "HtsContact.h"

using namespace Hts;
using HtsTest::Show;

// When a traffic car near the player gets a solid body, and when a touch is a crash that hands it over to physics
// (Docs/TRAFFIC_SYSTEM.md 7.5, the fallback: kinematic until a hard hit). And what paint a traffic car may wear.

HTS_TEST(Contact_ClosingSpeedIsHowFastTheGapShrinks)
{
	// the player at the origin standing, a car 20 m east coming west at 10 m/s: closing at 10
	HTS_CHECK_NEAR(ClosingSpeed(Vec3(0, 0, 0), Vec3(0, 0, 0), Vec3(20, 0, 0), Vec3(-10, 0, 0)), 10.0, 1e-9);
	// the same car driving away: negative
	HTS_CHECK_NEAR(ClosingSpeed(Vec3(0, 0, 0), Vec3(0, 0, 0), Vec3(20, 0, 0), Vec3(10, 0, 0)), -10.0, 1e-9);
	// passing sideways (oncoming in the other lane, already level): neither closing nor opening
	HTS_CHECK_NEAR(ClosingSpeed(Vec3(0, 0, 0), Vec3(0, 0, 0), Vec3(0, 3.5, 0), Vec3(-12, 0, 0)), 0.0, 1e-9);
	// both moving the same way, the truck faster from behind
	HTS_CHECK_NEAR(ClosingSpeed(Vec3(0, 0, 0), Vec3(12, 0, 0), Vec3(30, 0, 0), Vec3(8, 0, 0)), 4.0, 1e-9);
	// on top of each other: no direction, no closing speed, never a NaN
	HTS_CHECK_EQ(ClosingSpeed(Vec3(5, 5, 0), Vec3(1, 0, 0), Vec3(5, 5, 0), Vec3(-1, 0, 0)), 0.0);
	HTS_CHECK_EQ(ClosingSpeed(Vec3(NoValue, 0, 0), Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(0, 0, 0)), 0.0);
}

HTS_TEST(Contact_ACarIsSolidNearThePlayerOrSecondsBeforeContact)
{
	const ContactRule R;
	HTS_CHECK(UpdateSolid(false, 29.0, 0.0, R));   // within 30 m
	HTS_CHECK(!UpdateSolid(false, 31.0, 0.0, R));  // beyond, and nobody closing
	HTS_CHECK(UpdateSolid(false, 80.0, 30.0, R));  // 80 m but 2.7 s away at a combined 108 km/h
	HTS_CHECK(!UpdateSolid(false, 80.0, 20.0, R)); // 4 s away
	HTS_CHECK(!UpdateSolid(false, 80.0, -20.0, R));
	HTS_CHECK(UpdateSolid(false, -0.5, 0.0, R));   // already overlapping the bounding spheres
	// hysteresis: once solid it stays solid until clearly out of reach, so a car riding the edge never flickers
	HTS_CHECK(UpdateSolid(true, 35.0, 0.0, R));
	HTS_CHECK(!UpdateSolid(true, 41.0, 0.0, R));
	HTS_CHECK(UpdateSolid(true, 41.0, 20.0, R));   // still closing within the time window plus margin
	// bad numbers never turn a body solid by accident and never drop one that is solid
	HTS_CHECK(!UpdateSolid(false, NoValue, 0.0, R));
	HTS_CHECK(UpdateSolid(true, NoValue, NoValue, R));
}

HTS_TEST(Contact_AHardHitIsASpeedAlongTheContactNormal)
{
	const ContactRule R; // 2.5 m/s, 9 km/h
	const Vec3 N(1, 0, 0);
	HTS_CHECK(IsHardHit(N, Vec3(5, 0, 0), Vec3(0, 0, 0), R));          // the truck runs into a standing car at 18 km/h
	HTS_CHECK(IsHardHit(N, Vec3(0, 0, 0), Vec3(-5, 0, 0), R));         // a car runs into the standing truck
	HTS_CHECK(!IsHardHit(N, Vec3(1.5, 0, 0), Vec3(0, 0, 0), R));       // a nudge at walking pace stays a nudge
	HTS_CHECK(!IsHardHit(N, Vec3(0, 15, 0), Vec3(0, 14, 0), R));       // a sideswipe at speed with almost no speed across the contact
	HTS_CHECK(IsHardHit(Vec3(-2, 0, 0), Vec3(-5, 0, 0), Vec3(0, 0, 0), R)); // the normal's length and sign do not matter
	HTS_CHECK(!IsHardHit(Vec3(0, 0, 0), Vec3(50, 0, 0), Vec3(0, 0, 0), R)); // no normal: no verdict
	HTS_CHECK(!IsHardHit(N, Vec3(NoValue, 0, 0), Vec3(0, 0, 0), R));
}

namespace
{
	double MaxOf(const PaintColour& C) { return std::max(C.R, std::max(C.G, C.B)); }
	double MinOf(const PaintColour& C) { return std::min(C.R, std::min(C.G, C.B)); }
	double Saturation(const PaintColour& C) { const double M = MaxOf(C); return M > 0.0 ? (M - MinOf(C)) / M : 0.0; }
	bool Same(const PaintColour& A, const PaintColour& B) { return std::fabs(A.R - B.R) < 1e-9 && std::fabs(A.G - B.G) < 1e-9 && std::fabs(A.B - B.B) < 1e-9; }
}

HTS_TEST(Paint_NeonIsTonedDownToABelievableCarColour)
{
	const PaintRule R;
	// the playtest's lime hatchback (shot_84): full green, a little red, linear colour
	const PaintColour Lime{ 0.25, 1.0, 0.0 };
	const PaintColour P = BelievablePaint(Lime, R);
	HTS_CHECK_MSG(Saturation(P) <= R.MaxSaturation + 1e-9, "saturation " + Show(Saturation(P)));
	HTS_CHECK_MSG(MaxOf(P) <= R.MaxColourfulValue + 1e-9, "brightness " + Show(MaxOf(P)));
	HTS_CHECK(P.G > P.R && P.G > P.B); // still a green car, only a believable one
	// any fully saturated primary is toned down the same way
	for (const PaintColour& C : { PaintColour{ 1, 0, 0 }, PaintColour{ 0, 0, 1 }, PaintColour{ 1, 1, 0 }, PaintColour{ 1, 0, 1 }, PaintColour{ 0, 1, 1 } })
	{
		const PaintColour Q = BelievablePaint(C, R);
		HTS_CHECK(Saturation(Q) <= R.MaxSaturation + 1e-9 && MaxOf(Q) <= R.MaxColourfulValue + 1e-9);
	}
	HTS_CHECK(IsUnbelievablePaint(Lime, R));
}

HTS_TEST(Paint_TheCommonColoursAreLeftAlone)
{
	const PaintRule R;
	// white, silver, grey, black, a deep maroon, a dark blue, a beige: what the hills are full of
	for (const PaintColour& C : { PaintColour{ 0.85, 0.85, 0.85 }, PaintColour{ 0.5, 0.52, 0.55 }, PaintColour{ 0.2, 0.2, 0.2 }, PaintColour{ 0.02, 0.02, 0.02 },
			 PaintColour{ 0.3, 0.02, 0.03 }, PaintColour{ 0.03, 0.06, 0.25 }, PaintColour{ 0.55, 0.48, 0.36 } })
	{
		HTS_CHECK_MSG(!IsUnbelievablePaint(C, R), "colour " + Show(C.R) + " " + Show(C.G) + " " + Show(C.B));
		HTS_CHECK(Same(BelievablePaint(C, R), C));
	}
}

HTS_TEST(Paint_BadInputGivesAPlainGrey)
{
	const PaintRule R;
	const PaintColour P = BelievablePaint(PaintColour{ NoValue, 0.5, 0.5 }, R);
	HTS_CHECK(IsFinite(P.R) && IsFinite(P.G) && IsFinite(P.B));
	HTS_CHECK(!IsUnbelievablePaint(P, R));
	const PaintColour Hdr = BelievablePaint(PaintColour{ 40.0, 2.0, -3.0 }, R); // an emissive-style value or a negative one
	HTS_CHECK(MinOf(Hdr) >= 0.0 && MaxOf(Hdr) <= 1.0);
	HTS_CHECK(!IsUnbelievablePaint(Hdr, R));
}

HTS_TEST(Paint_OnlyCarsAreToned)
{
	// a lorry's yellow, a bus's orange and an auto-rickshaw's green and yellow are what they really wear: the rule is for car paint only
	for (const VehicleCategory C : { VehicleCategory::Hatchback, VehicleCategory::Suv, VehicleCategory::Mpv, VehicleCategory::Van, VehicleCategory::Pickup })
		HTS_CHECK(WearsCarPaint(C));
	for (const VehicleCategory C : { VehicleCategory::Truck, VehicleCategory::MiniTruck, VehicleCategory::Bus, VehicleCategory::Tanker, VehicleCategory::Tractor,
			 VehicleCategory::ThreeWheeler, VehicleCategory::Motorbike, VehicleCategory::Scooter })
		HTS_CHECK(!WearsCarPaint(C));
}
