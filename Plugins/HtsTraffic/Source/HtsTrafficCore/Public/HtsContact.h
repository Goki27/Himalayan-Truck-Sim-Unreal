#pragma once

// Rules for the bodies of the traffic near the player (Docs/TRAFFIC_SYSTEM.md 7.5, the fallback the doc names: kinematic until a hard
// hit, then a physics body) and for the paint a traffic car may wear. Plain numbers only: the engine layer measures, these decide.

#include "HtsCoreTypes.h"
#include "HtsVehicle.h"

namespace Hts
{
	struct ContactRule
	{
		/** A car gets a solid body this near the player (gap between the bounding spheres, metres) ... */
		double SolidWithin = 30.0;
		/** ... or this many seconds before contact at the speed the gap is closing. */
		double SolidTime = 3.0;
		/** A solid body goes back to a ghost only this much farther out (metres and seconds), so a car on the edge never flickers. */
		double ReleaseMargin = 10.0, ReleaseTimeMargin = 1.0;
		/** A touch with this speed across the contact (m/s, about 9 km/h) is a crash: the car is handed over to physics. */
		double HardHitSpeed = 2.5;
		/** ... and so is any touch with this relative speed at all (m/s, 18 km/h), whichever way it points: a scrape that fast is a crash (Play,
		 *  2026-10-26: the truck struck a rickshaw at an angle at 14 m/s, the normal sideways; taken for no crash, the kinematic car stopped it dead). */
		double ScrapeSpeed = 5.0;
		/** A traffic car striking the truck by itself is a crash only this fast along the contact (m/s, 29 km/h): the producer's 28 Oct hairpin
		 *  heap was a jam (the truck at 0 km/h, traffic squeezing past at about 3 m/s, its box a few cm into the truck's) turned into physics
		 *  bodies that were pushed out of the truck and rolled. Below it the kinematic car simply stops. */
		double CarHitSpeed = 8.0;
	};

	/** How fast the distance between A and B shrinks (m/s, negative while it grows); 0 when they share a point or a value is not finite. */
	HTSTRAFFICCORE_API double ClosingSpeed(const Vec3& PosA, const Vec3& VelA, const Vec3& PosB, const Vec3& VelB);
	/** Whether a car should have a solid body this frame. Gap: centre distance minus both bounding radii (negative = the spheres overlap). */
	HTSTRAFFICCORE_API bool UpdateSolid(bool bWasSolid, double Gap, double Closing, const ContactRule& Rule);
	/** Whether a touch with this contact normal (any length, either sign) between bodies moving with VelA and VelB is a crash. */
	HTSTRAFFICCORE_API bool IsHardHit(const Vec3& Normal, const Vec3& VelA, const Vec3& VelB, const ContactRule& Rule);

	/** A body on the plane for the contact prediction: centre and facing (unit), half length and half width (m), velocity (m/s). */
	struct ContactBox
	{
		Vec2 Centre, Forward;
		double HalfLen = 0.0, HalfWidth = 0.0;
		Vec2 Velocity;
		/** The box's middle height and half height (metres); a half height of 0 or a height that is not finite: on the same level as anything. */
		double Z = 0.0, HalfHeight = 0.0;
		int Id = 0;               // which vehicle (stable while it lives); 0 = not given
	};
	/** Whether two turned boxes overlap (separating axes); false for a box with a value that is not finite. */
	HTSTRAFFICCORE_API bool BoxesOverlap(const ContactBox& A, const ContactBox& B);
	/** The fallback of Docs/TRAFFIC_SYSTEM.md 7.5: a swept contact prediction Horizon seconds ahead. True when the two boxes, each moved on
	 *  its velocity, overlap within Horizon and their relative speed makes it a crash (IsHardHit along the line between them, or a scrape):
	 *  the car is handed to physics before the truck touches it, so the truck meets a body with a mass, not a kinematic wall. */
	HTSTRAFFICCORE_API bool PredictHardContact(const ContactBox& Player, const ContactBox& Car, double Horizon, const ContactRule& Rule);

	/** A linear colour, 0..1 per channel. */
	struct PaintColour
	{
		double R = 0.0, G = 0.0, B = 0.0;
	};

	struct PaintRule
	{
		/** Car paint on Indian hill roads: white, silver, grey and black first, then deep reds, blues, browns. A colourful paint is
		 *  never as saturated as a pure primary nor as bright as white paint (HSV on the linear colour). */
		double MaxSaturation = 0.75;
		double MaxColourfulValue = 0.40; // 0.55 still read as a bright apple green in the sun (Play, 2026-10-26)
		/** Below this saturation a colour counts as a white, grey or black and its brightness is free. */
		double ColourfulFrom = 0.35;
	};

	/** Whether a vehicle of this kind wears car paint, the only paint the rule tones down: a lorry's yellow, a bus's orange and an auto-rickshaw's
	 *  green and yellow are what they really wear on Indian roads. */
	HTSTRAFFICCORE_API bool WearsCarPaint(VehicleCategory Category);
	HTSTRAFFICCORE_API bool IsUnbelievablePaint(const PaintColour& C, const PaintRule& Rule);
	/** The colour itself when it is believable; else the same hue with the saturation and brightness brought into the rule. */
	HTSTRAFFICCORE_API PaintColour BelievablePaint(const PaintColour& C, const PaintRule& Rule);
}
