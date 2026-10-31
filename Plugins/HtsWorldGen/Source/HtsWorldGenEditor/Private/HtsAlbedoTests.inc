// Included by HtsCorridorSelfTest.cpp (namespace HtsCorridorTests) after #include "HtsAlbedo.h"; call AlbedoTint(C) from Main after BridgeGlue(C, Work).
// G4 (31 Oct 2026), the ground hue: the per-channel tint that takes a measured ground colour to a target luminance and chromaticity (HtsAlbedo::TintFor). K38: look15's rendered
// ground (BaseColor buffer, linear 0.074 / 0.083 / 0.024, a lime cast) taken to the 14 October target measured from CC Kumaon road photos (chromaticity r 0.41 g 0.375 b 0.22 between
// the straw verge mix and the pine canopy green of the Bageshwar-Kanda road photo, luminance 0.12), the clamp on a channel that would need more than MaxK, a zero channel, a zero target,
// an unnormalised chromaticity, white when nothing is asked.

void AlbedoTint(FChecks& C)
{
	using namespace HtsAlbedo;
	const FLinearColor Game(0.074f, 0.083f, 0.024f);
	const FVector3d Chroma(0.41, 0.375, 0.22);
	FVector3d K;
	const FLinearColor T = TintFor(Game, 0.12, Chroma, 0.5, 3.0, &K);
	const FLinearColor E(Game.R * T.R, Game.G * T.G, Game.B * T.B);
	C.Near(Y709(E), 0.12, 1e-6, TEXT("K38 the tinted ground lands on the target luminance"));
	const double S = E.R + E.G + E.B, Sc = Chroma.X + Chroma.Y + Chroma.Z;
	C.Near(E.R / S, Chroma.X / Sc, 1e-6, TEXT("K38 the tinted ground has the target red fraction"));
	C.Near(E.B / S, Chroma.Z / Sc, 1e-6, TEXT("K38 the tinted ground has the target blue fraction"));
	C.Check(K.Z > K.X && K.X > K.Y && K.Y >= 0.5 && K.Z <= 3.0, FString::Printf(TEXT("K38 blue is raised most, green least (K %.3f %.3f %.3f)"), K.X, K.Y, K.Z));
	C.Check(FMath::IsNearlyEqual(T.R, float(K.X)) && FMath::IsNearlyEqual(T.B, float(K.Z)) && T.A == 1.f, TEXT("K38 the returned colour is the multiplier with alpha 1"));
	// the clamp: a blue channel of 0.004 would need x 13 -> 3.0, and the result stays short of the target luminance
	FVector3d Kc;
	const FLinearColor Tc = TintFor(FLinearColor(0.074f, 0.083f, 0.004f), 0.12, Chroma, 0.5, 3.0, &Kc);
	const FLinearColor Ec(0.074f * Tc.R, 0.083f * Tc.G, 0.004f * Tc.B);
	C.Check(FMath::IsNearlyEqual(Kc.Z, 3.0) && Y709(Ec) < 0.12, FString::Printf(TEXT("K38 a channel beyond MaxK is clamped (K.B %.3f) and the luminance stays short (%.4f)"), Kc.Z, Y709(Ec)));
	const FLinearColor Tz = TintFor(FLinearColor(0.1f, 0.1f, 0.f), 0.12, Chroma, 0.5, 3.0);
	C.Check(FMath::IsNearlyEqual(Tz.B, 1.f) && Tz.R > 0.5f, TEXT("K38 a zero channel keeps K 1 (no division), the others are set"));
	C.Check(TintFor(Game, 0.0, Chroma, 0.5, 3.0) == FLinearColor::White, TEXT("K38 a zero target luminance asks nothing: white"));
	C.Check(TintFor(Game, 0.12, FVector3d::ZeroVector, 0.5, 3.0) == FLinearColor::White, TEXT("K38 a zero chromaticity asks nothing: white"));
	C.Check(TintFor(Game, 0.12, FVector3d(-1.0, 0.5, 0.5), 0.5, 3.0) == FLinearColor::White, TEXT("K38 a negative chromaticity fraction asks nothing: white"));
	const FLinearColor Tn = TintFor(Game, 0.12, Chroma * 7.0, 0.5, 3.0);
	C.Check(FMath::IsNearlyEqual(Tn.R, T.R) && FMath::IsNearlyEqual(Tn.G, T.G) && FMath::IsNearlyEqual(Tn.B, T.B), TEXT("K38 the chromaticity is normalised: x 7 gives the same tint"));
	C.Check(FMath::IsFinite(Y709(FLinearColor(1.f, 1.f, 1.f))) && FMath::IsNearlyEqual(float(Y709(FLinearColor::White)), 1.f, 1e-4f), TEXT("K38 Y709 of white is 1"));
}
