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
	// a traffic car running into the standing truck: only a real crash (CarHitSpeed, 29 km/h); a jam's crawl never (the producer, 28 Oct: a
	// lorry squeezing past the standing truck at a hairpin was handed to physics overlapping it and came to rest upside down on the cab)
	HTS_CHECK(!IsHardHit(N, Vec3(0, 0, 0), Vec3(-5, 0, 0), R));
	HTS_CHECK(!IsHardHit(N, Vec3(0, 0, 0), Vec3(-3, 0, 0), R));
	HTS_CHECK(IsHardHit(N, Vec3(0, 0, 0), Vec3(-9, 0, 0), R));
	HTS_CHECK(!IsHardHit(Vec3(0, 1, 0), Vec3(0, 0, 0), Vec3(7, 0, 0), R));  // nor a scrape by a car past the standing truck
	HTS_CHECK(!IsHardHit(N, Vec3(1.5, 0, 0), Vec3(0, 0, 0), R));       // a nudge at walking pace stays a nudge
	HTS_CHECK(!IsHardHit(N, Vec3(0, 15, 0), Vec3(0, 14, 0), R));       // a sideswipe at speed with almost no speed across the contact
	// Play, 2026-10-26 (test C): the truck at 16 m/s struck a rickshaw at an angle: the normal sideways, 14 m/s along it. A scrape that fast
	// is a crash, and a kinematic car taking it as no crash stopped the 12.7 t truck dead like a wall
	HTS_CHECK(IsHardHit(Vec3(0, 1, 0), Vec3(16, 0, 0), Vec3(2.5, 0, 0), R));
	HTS_CHECK(IsHardHit(Vec3(0, 1, 0), Vec3(8, 0, 0), Vec3(2.5, 0, 0), R));  // 5.5 m/s along
	HTS_CHECK(!IsHardHit(Vec3(0, 1, 0), Vec3(6, 0, 0), Vec3(2.5, 0, 0), R)); // 3.5 m/s along: a brush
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

namespace
{
	ContactBox Box(double X, double Y, double HeadingDeg, double HalfLen, double HalfWidth, double Vx = 0.0, double Vy = 0.0)
	{
		const double H = HeadingDeg * Pi / 180.0;
		return ContactBox{ Vec2(X, Y), Vec2(std::cos(H), std::sin(H)), HalfLen, HalfWidth, Vec2(Vx, Vy) };
	}
}

HTS_TEST(Contact_TwoTurnedBoxesOverlapOnlyWhenTheyReallyDo)
{
	HTS_CHECK(BoxesOverlap(Box(0, 0, 0, 2, 1), Box(3.9, 0, 0, 2, 1)));     // nose to tail, 10 cm in
	HTS_CHECK(!BoxesOverlap(Box(0, 0, 0, 2, 1), Box(4.1, 0, 0, 2, 1)));    // 10 cm apart
	HTS_CHECK(!BoxesOverlap(Box(0, 0, 0, 2, 1), Box(0, 2.1, 0, 2, 1)));    // side by side, a gap
	HTS_CHECK(BoxesOverlap(Box(0, 0, 0, 4.8, 1.5), Box(4.5, 2.2, 45, 1.3, 0.7))); // a rickshaw turned 45 degrees at the truck's front corner
	HTS_CHECK(!BoxesOverlap(Box(0, 0, 0, 4.8, 1.5), Box(6.0, 3.2, 45, 1.3, 0.7))); // the same, clear of the corner (the round bounds would touch)
	HTS_CHECK(!BoxesOverlap(Box(0, 0, 0, 2, 1), Box(NoValue, 0, 0, 2, 1)));
}

HTS_TEST(Contact_AHardContactIsSeenComingAFewFramesAhead)
{
	const ContactRule R;
	// Play, 2026-10-26 (test C): the truck at 16 m/s, a rickshaw 0.6 m ahead of its front left corner at 2.5 m/s: in 0.1 s they touch, a crash
	const ContactBox Truck = Box(0, 0, 0, 4.8, 1.5, 16.0, 0.0);
	HTS_CHECK(PredictHardContact(Truck, Box(6.9, 2.0, 0, 1.3, 0.7, 2.5, 0.0), 0.1, R));
	// the same rickshaw 3 m ahead: not within the horizon yet (the next frames will see it)
	HTS_CHECK(!PredictHardContact(Truck, Box(9.5, 2.0, 0, 1.3, 0.7, 2.5, 0.0), 0.1, R));
	// a car the truck catches up with slowly (1 m/s), touching next frame: a nudge, the kinematic body holds
	HTS_CHECK(!PredictHardContact(Box(0, 0, 0, 4.8, 1.5, 3.0, 0.0), Box(6.15, 0, 0, 1.3, 0.8, 2.0, 0.0), 0.1, R));
	// passing side by side at the same speed: never a crash
	HTS_CHECK(!PredictHardContact(Box(0, 0, 0, 4.8, 1.5, 12.0, 0.0), Box(0, 3.2, 0, 2.0, 0.9, 12.0, 0.0), 0.1, R));
	// an oncoming car into the standing truck's nose at 10 m/s
	HTS_CHECK(PredictHardContact(Box(0, 0, 0, 4.8, 1.5), Box(7.5, 0.3, 180, 2.0, 0.9, -10.0, 0.0), 0.1, R));
	// bad numbers: no verdict
	HTS_CHECK(!PredictHardContact(Truck, Box(6.9, 2.0, 0, 1.3, 0.7, NoValue, 0.0), 0.1, R));
	HTS_CHECK(!PredictHardContact(Truck, Box(6.9, 2.0, 0, 1.3, 0.7, 2.5, 0.0), NoValue, R));
}

HTS_TEST(Contact_AJamAtAHairpinNeverRollsAVehicle)
{
	// the producer, 28 Oct 19:00: the truck standing at 0 km/h on a +15 % hairpin, a red lorry upside down against its cab, a van on its side:
	// traffic squeezing past the standing (or crawling) truck with its boxes a few centimetres into the truck's must never be a crash
	const ContactRule R;
	const ContactBox Standing = Box(0, 0, 0, 4.8, 1.5), Crawling = Box(0, 0, 0, 4.8, 1.5, 0.5, 0.0);
	for (const ContactBox& Truck : { Standing, Crawling })
	{
		HTS_CHECK(!PredictHardContact(Truck, Box(0.0, 2.6, 180, 4.0, 1.25, -3.0, 0.0), 0.1, R));   // an oncoming lorry beside, 0.15 m into the box
		HTS_CHECK(!PredictHardContact(Truck, Box(-7.0, 0.2, 0, 2.0, 0.9, 3.5, 0.0), 0.1, R));      // a car behind creeping into the tail
		HTS_CHECK(!PredictHardContact(Truck, Box(6.5, -0.5, 200, 2.0, 0.9, -4.0, 1.0), 0.1, R));   // a car nosing in at the apex
		HTS_CHECK(!PredictHardContact(Truck, Box(1.0, 2.2, 180, 5.5, 1.25, -6.0, 0.0), 0.1, R));   // a bus brushing past at 22 km/h
	}
	// a real crash by a traffic car still is one (an oncoming car into the standing truck's nose at 10 m/s), and the truck driving into traffic
	HTS_CHECK(PredictHardContact(Standing, Box(7.5, 0.3, 180, 2.0, 0.9, -10.0, 0.0), 0.1, R));
	HTS_CHECK(PredictHardContact(Box(0, 0, 0, 4.8, 1.5, 4.0, 0.0), Box(6.2, 0, 0, 2.0, 0.9, 0.0, 0.0), 0.1, R)); // 14 km/h into a standing car
}

HTS_TEST(Contact_TrafficPassingTheStandingTruckAtRoadSpeedIsNoCrash)
{
	// the producer, 1 Nov 2026 (corridor, NH 109, the truck parked at 0 km/h across the centre line): buses and cars thrown onto the parapet
	// blocks and down the valley slope. Oncoming traffic passing the standing truck at 30-50 km/h with its box a few centimetres into the truck's
	// (the boxes carry the mirrors) was a crash: the line between the centres, the stand-in for the contact normal, points along the road when a
	// 4 m car is beside a 10 m truck's front quarter, so the car's whole speed counted as speed into the truck and it was launched at 12 m/s
	const ContactRule R;
	const ContactBox Truck = Box(0, 0, 0, 4.9, 1.3);
	HTS_CHECK(!PredictHardContact(Truck, Box(3.0, 2.2, 180, 2.0, 0.95, -12.0, 0.0), 0.1, R));   // a car beside the front quarter, 5 cm in, 43 km/h
	HTS_CHECK(!PredictHardContact(Truck, Box(-3.5, 2.2, 180, 2.0, 0.95, -12.0, 0.0), 0.1, R));  // beside the rear quarter, moving away
	HTS_CHECK(!PredictHardContact(Truck, Box(4.0, -2.3, 0, 5.5, 1.25, 13.9, 0.0), 0.1, R));     // a bus overtaking on the other side at 50 km/h
	HTS_CHECK(!PredictHardContact(Truck, Box(6.2, 2.1, 175, 2.0, 0.95, -11.0, 1.0), 0.1, R));   // a car clipping the front corner while it swerves
	// on a hairpin the car comes past turned against the truck: still a brush along it
	HTS_CHECK(!PredictHardContact(Box(0, 0, 30, 4.9, 1.3), Box(1.0, 3.0, 200, 2.0, 0.95, -9.0, -2.0), 0.1, R));
	// a car leaving the truck is never a crash, whatever its speed
	HTS_CHECK(!PredictHardContact(Truck, Box(7.0, 0.0, 0, 2.0, 0.95, 12.0, 0.0), 0.1, R));
	// what stays a crash: a car into the standing truck's nose or tail at speed, the truck driving into a car
	HTS_CHECK(PredictHardContact(Truck, Box(7.0, 0.3, 180, 2.0, 0.95, -12.0, 0.0), 0.1, R));
	HTS_CHECK(PredictHardContact(Truck, Box(-7.0, -0.2, 0, 2.0, 0.95, 10.0, 0.0), 0.1, R));
	HTS_CHECK(PredictHardContact(Box(0, 0, 0, 4.9, 1.3, 4.0, 0.0), Box(6.9, 0, 0, 2.0, 0.95), 0.1, R));
	// a car turning square into the truck's side at speed is a crash too
	HTS_CHECK(PredictHardContact(Truck, Box(0.5, 3.4, -90, 2.0, 0.95, 0.0, -10.0), 0.1, R));
}

HTS_TEST(Contact_ACarOnAnotherLevelIsNeverStruck)
{
	// a bridge over a road, a switchback stacked over the next: a car driving under (or over) the standing truck shares its plan view, not its
	// height. The prediction saw a box in a box and handed it to physics at road speed, in mid-air above or under the deck
	const ContactRule R;
	ContactBox Truck = Box(0, 0, 0, 4.9, 1.3);
	Truck.Z = 1591.5 + 1.5;
	Truck.HalfHeight = 1.5;
	ContactBox Under = Box(0.5, -3.5, 90, 2.0, 0.95, 0.0, 12.0); // crossing square under the deck at 43 km/h
	Under.Z = 1584.0 + 0.8;
	Under.HalfHeight = 0.8;
	HTS_CHECK(!BoxesOverlap(Truck, Under));
	HTS_CHECK(!PredictHardContact(Truck, Under, 0.1, R));
	ContactBox Above = Under;
	Above.Z = 1598.0;
	HTS_CHECK(!PredictHardContact(Truck, Above, 0.1, R));
	// on the truck's own level the same car is a crash, and a box without a height (the 2-D callers) is taken as on the same level
	ContactBox Level = Under;
	Level.Z = 1591.5 + 0.8;
	ContactBox Touching = Level;
	Touching.Centre.Y = -2.0;
	HTS_CHECK(BoxesOverlap(Truck, Touching));
	HTS_CHECK(PredictHardContact(Truck, Level, 0.1, R));
	HTS_CHECK(PredictHardContact(Truck, Box(0.5, -3.5, 90, 2.0, 0.95, 0.0, 12.0), 0.1, R));
	// a broken height is no proof of another level: the plan view decides
	Level.Z = NoValue;
	HTS_CHECK(PredictHardContact(Truck, Level, 0.1, R));
}
