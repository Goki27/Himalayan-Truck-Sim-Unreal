#include "HtsWorldGenCommandlet.h"

#include "HtsHairpins.h"
#include "HtsRoadNetwork.h"
#include "HtsWorldGenCore.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"

namespace
{
	/**
	 * -Task=Hairpins -Network=<net_prepared.json> [-Out=<csv>] [-Inner=11.5] [-TruckWidth=2.5] [-Front=6.2] [-Margin=0.3] [-MaxApex=3] [-MaxApexMain=9] [-MinTurn=120] [-Near=x,y,r] [-Widen]: every hairpin of the truck roads against
	 * the player truck's swept path (HtsHairpins.h), counts by verdict and class, the hairpins near a place. Exit code 1 when a hairpin is blocked or too tight.
	 */
	int32 HairpinsMain(const FString& Params)
	{
		FString NetFile, OutFile, NearText, Error;
		FParse::Value(*Params, TEXT("Network="), NetFile);
		FParse::Value(*Params, TEXT("Out="), OutFile);
		FParse::Value(*Params, TEXT("Near="), NearText, false);
		FHtsHairpinOptions O;
		FParse::Value(*Params, TEXT("Inner="), O.Truck.InnerRadiusM);
		FParse::Value(*Params, TEXT("TruckWidth="), O.Truck.WidthM);
		FParse::Value(*Params, TEXT("Front="), O.Truck.FrontM);
		FParse::Value(*Params, TEXT("Margin="), O.Truck.MarginM);
		FParse::Value(*Params, TEXT("MaxApex="), O.MaxApexM);
		FParse::Value(*Params, TEXT("MaxApexMain="), O.MaxApexMainM);
		FParse::Value(*Params, TEXT("MinTurn="), O.MinTurnDeg);
		if (NetFile.IsEmpty() || !(O.Truck.InnerRadiusM > 0.0) || !(O.Truck.WidthM > 0.0) || !(O.Truck.FrontM >= 0.0) || !(O.Truck.MarginM >= 0.0) || !(O.MaxApexM >= 0.0) || !(O.MinTurnDeg > 0.0 && O.MinTurnDeg < 360.0))
		{
			UE_LOG(LogHtsWorldGen, Error, TEXT("Hairpins needs -Network= (and -Inner, -TruckWidth above 0, -Front, -Margin, -MaxApex at least 0, -MinTurn between 0 and 360)"));
			return 2;
		}
		FHtsRoadNetwork Net;
		if (!Net.LoadJson(NetFile, Error)) { UE_LOG(LogHtsWorldGen, Error, TEXT("%s: %s"), *NetFile, *Error); return 3; }
		if (FParse::Param(*Params, TEXT("Widen")))                         // the network as the generator leaves it: the apex stage applied first
		{
			const int32 W = HtsHairpins::WidenApexes(Net, O);
			UE_LOG(LogHtsWorldGen, Display, TEXT("HAIRPINS widened %d apexes (-Widen)"), W);
		}
		const TArray<FHtsHairpin> H = HtsHairpins::Find(Net, O);
		int32 ByVerdict[4] = {}, ByClass[6][4] = {};
		double HalfOf[6] = {};
		for (const FHtsHairpin& X : H)
		{
			++ByVerdict[static_cast<int32>(X.Verdict)];
			const int32 c = FMath::Clamp(X.Cls, 0, 5);
			++ByClass[c][static_cast<int32>(X.Verdict)];
			HalfOf[c] = FMath::Max(HalfOf[c], X.HalfM);
		}
		auto NeedRadius = [&O](double Half, double Widen) { double R = 1.0; while (R < 200.0 && O.Truck.OuterNeed(R, Half) > Widen) R += 0.1; return R; };
		UE_LOG(LogHtsWorldGen, Display, TEXT("HAIRPINS %d on the truck roads (truck: inner rear wheel %.1f m, %.1f m wide, %.1f m tandem centre to front; apex widening up to %.1f m): fits %d, widen %d, blocked %d, too tight %d"),
			H.Num(), O.Truck.InnerRadiusM, O.Truck.WidthM, O.Truck.FrontM, O.MaxApexM, ByVerdict[0], ByVerdict[1], ByVerdict[2], ByVerdict[3]);
		static const TCHAR* ClassNames[6] = { TEXT("NH"), TEXT("SH"), TEXT("MDR"), TEXT("ODR"), TEXT("VIL"), TEXT("TRK") };
		for (int32 c = 0; c < 6; ++c)
		{
			if (ByClass[c][0] + ByClass[c][1] + ByClass[c][2] + ByClass[c][3] == 0) continue;
			UE_LOG(LogHtsWorldGen, Display, TEXT("HAIRPINS %s: fits %d, widen %d, blocked %d, too tight %d (widest half width %.1f m: the truck needs a centre radius of %.1f m without widening, %.1f m with %.1f m)"), ClassNames[c], ByClass[c][0], ByClass[c][1], ByClass[c][2], ByClass[c][3],
				HalfOf[c], NeedRadius(HalfOf[c], 0.0), NeedRadius(HalfOf[c], O.MaxApexM), O.MaxApexM);
		}
		if (!NearText.IsEmpty())
		{
			TArray<FString> F;
			NearText.ParseIntoArray(F, TEXT(","));
			if (F.Num() != 3) { UE_LOG(LogHtsWorldGen, Error, TEXT("-Near= wants x,y,r")); return 2; }
			const FVector2d C(FCString::Atod(*F[0]), FCString::Atod(*F[1]));
			const double R = FCString::Atod(*F[2]);
			for (const FHtsHairpin& X : H)
			{
				if (FVector2d::Distance(FVector2d(X.Apex.X, X.Apex.Y), C) > R) continue;
				UE_LOG(LogHtsWorldGen, Display, TEXT("HAIRPIN (%.1f, %.1f, %.1f) road %d %s%s%s turns %.0f deg, radius %.1f m, half width %.1f m: lacks %.1f m, room %.1f m, legs %.1f m apart (dz %.1f m): %s"),
					X.Apex.X, X.Apex.Y, X.Apex.Z, X.Road, ClassNames[FMath::Clamp(X.Cls, 0, 5)], X.Ref.IsEmpty() ? TEXT("") : TEXT(" "), *X.Ref, X.TurnDeg, X.RadiusM, X.HalfM, X.NeedM, FMath::Min(X.RoomM, 999.0), FMath::Min(X.LegGapM, 999.0), X.LegDzM, HtsHairpins::VerdictName(X.Verdict));
			}
		}
		if (!OutFile.IsEmpty() && !FFileHelper::SaveStringToFile(HtsHairpins::ToCsv(H), *OutFile)) { UE_LOG(LogHtsWorldGen, Error, TEXT("could not write %s"), *OutFile); return 3; }
		return ByVerdict[2] + ByVerdict[3] > 0 ? 1 : 0;
	}

	FHtsCommandRegistrar GHairpins(TEXT("Hairpins"), &HairpinsMain);
}
