#pragma once
#include "CoreMinimal.h"

/** HtsAlbedo (G4, 31 Oct 2026): the per-channel tint that takes a measured ground colour (a rendered BaseColor read or a texture mean, linear) to a target luminance and
 *  chromaticity, so the corridor's ground lands on a value measured from real Kumaon road photographs instead of a scalar brightness guess. Header-only, pure. */
namespace HtsAlbedo
{
	/** Rec.709 luminance of a linear colour: the albedo the lighting sees. */
	inline double Y709(const FLinearColor& C) { return 0.2126 * C.R + 0.7152 * C.G + 0.0722 * C.B; }

	/** The per-channel multiplier K (returned as a colour, alpha 1) so that Effective * K has the luminance TargetY and the chromaticity Chroma (fractions r:g:b, normalised
	 *  here), each channel clamped to [MinK, MaxK]; a clamped channel leaves the result short of the target, which the caller reports. A channel of Effective <= 1e-6 keeps
	 *  K 1 (no division); TargetY <= 0, a zero or a negative chromaticity asks nothing and gives white. */
	inline FLinearColor TintFor(const FLinearColor& Effective, double TargetY, const FVector3d& Chroma, double MinK, double MaxK, FVector3d* OutK = nullptr)
	{
		FVector3d K(1.0, 1.0, 1.0);
		const double S = Chroma.X + Chroma.Y + Chroma.Z;
		if (TargetY > 0.0 && S > 1e-9 && Chroma.X >= 0.0 && Chroma.Y >= 0.0 && Chroma.Z >= 0.0)
		{
			const FVector3d F = Chroma / S;
			const double Yf = 0.2126 * F.X + 0.7152 * F.Y + 0.0722 * F.Z;
			const FVector3d T = F * (TargetY / Yf);                       // the target colour, linear
			const double E[3] = { Effective.R, Effective.G, Effective.B };
			for (int32 i = 0; i < 3; ++i) K[i] = E[i] > 1e-6 ? FMath::Clamp(T[i] / E[i], MinK, MaxK) : 1.0;
		}
		if (OutK) *OutK = K;
		return FLinearColor(float(K.X), float(K.Y), float(K.Z), 1.f);
	}
}
