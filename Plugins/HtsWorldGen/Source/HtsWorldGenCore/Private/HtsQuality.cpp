#include "HtsQuality.h"

#include "Dom/JsonObject.h"
#include "HtsMath.h"
#include "HtsRoadClasses.h"
#include "HtsWorldGenCore.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	uint64 CellKeyQ(int32 X, int32 Y) { return (static_cast<uint64>(static_cast<uint32>(X + 1000000)) << 32) | static_cast<uint32>(Y + 1000000); }

	FString Esc(const FString& S)
	{
		FString R = S;
		R.ReplaceInline(TEXT("\\"), TEXT("\\\\"));
		R.ReplaceInline(TEXT("\""), TEXT("\\\""));
		R.ReplaceInline(TEXT("\n"), TEXT(" "));
		return R;
	}

	const TCHAR* ClassName(int32 Cls) { return Cls >= 0 && Cls < 6 ? *FHtsRoadClasses::Get(Cls).Name : TEXT("?"); }

	double HalfOf(const FHtsRoad& R) { return 0.5 * R.Width + FHtsRoadClasses::Get(R.Cls).Shoulder; }

	const TCHAR* WhyText(int32 Why)
	{
		switch (Why)
		{
		case 1: return TEXT("fewer than two arms of this junction end close enough to the centre to be paved (the roads simply meet)");
		case 2: return TEXT("no stub polygons could be made from the arms");
		case 3: return TEXT("the union of the arm shapes failed");
		case 4: return TEXT("nothing was left of the outline after closing it");
		case 5: return TEXT("the outline had no usable rings");
		case 6: return TEXT("the triangulation failed its check and so did the fallbacks");
		case 7: return TEXT("the triangulation produced no triangles");
		case 8: return TEXT("the roads' own surfaces cover the whole junction area: no extra surface is needed");
		case 9: return TEXT("it lies inside the surface of a junction of higher rank, which paves its ground (the pad clip)");
		default: return TEXT("not tried");
		}
	}
}

void FHtsQualityReport::Add(const FString& Kind, int32 Severity, const FVector3d& At, const FString& Stage, const FString& Reason, double Measure, int32 Road, int32 Junction, bool bRepaired)
{
	FHtsDefect D;
	D.Kind = Kind; D.Severity = Severity; D.At = At; D.Stage = Stage; D.Reason = Reason; D.Measure = Measure; D.Road = Road; D.Junction = Junction; D.bRepaired = bRepaired;
	Defects.Add(MoveTemp(D));
}

void FHtsQualityReport::SortWorstFirst()
{
	Defects.StableSort([](const FHtsDefect& A, const FHtsDefect& B) { if (A.Severity != B.Severity) return A.Severity > B.Severity; return FMath::Abs(A.Measure) > FMath::Abs(B.Measure); });
}

FString FHtsQualityReport::Summary() const
{
	TMap<FString, int32> BySev[4];
	int32 Sev[4] = { 0, 0, 0, 0 };
	TMap<FString, int32> Kinds;
	for (const FHtsDefect& D : Defects)
	{
		Sev[FMath::Clamp(D.Severity, 0, 3)]++;
		Kinds.FindOrAdd(FString::Printf(TEXT("%s/%s"), *D.Stage, *D.Kind))++;
	}
	FString S = FString::Printf(TEXT("quality: %d entries: %d broken, %d visible, %d minor, %d notes"), Defects.Num(), Sev[3], Sev[2], Sev[1], Sev[0]);
	Kinds.KeyStableSort([](const FString& A, const FString& B) { return A < B; });
	for (const TPair<FString, int32>& KV : Kinds) S += FString::Printf(TEXT("\n  %-24s %d"), *KV.Key, KV.Value);
	return S;
}

bool FHtsQualityReport::WriteJson(const FString& File) const
{
	FString Out = FString::Printf(TEXT("{\"header\": \"%s\", \"defects\": [\n"), *Esc(Header));
	for (int32 i = 0; i < Defects.Num(); ++i)
	{
		const FHtsDefect& D = Defects[i];
		FString LatLon;
		if (Geo.IsSet())
		{
			const FVector2d LL = Geo->GameToLatLon(FVector2d(D.At.X, D.At.Y));
			LatLon = FString::Printf(TEXT(", \"lat\": %.6f, \"lon\": %.6f"), LL.X, LL.Y);
		}
		Out += FString::Printf(TEXT("%s{\"kind\": \"%s\", \"sev\": %d, \"x\": %.2f, \"y\": %.2f, \"z\": %.2f%s, \"road\": %d, \"junction\": %d, \"stage\": \"%s\", \"measure\": %.3f, \"repaired\": %s, \"reason\": \"%s\"}"),
			i ? TEXT(",\n") : TEXT(""), *D.Kind, D.Severity, D.At.X, D.At.Y, D.At.Z, *LatLon, D.Road, D.Junction, *D.Stage, D.Measure, D.bRepaired ? TEXT("true") : TEXT("false"), *Esc(D.Reason));
	}
	Out += TEXT("\n]}\n");
	return FFileHelper::SaveStringToFile(Out, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

bool FHtsQualityReport::WriteMarkdown(const FString& File, int32 MaxListed) const
{
	FHtsQualityReport Sorted = *this;
	Sorted.SortWorstFirst();
	FString M = TEXT("# Road quality report\n\n");
	M += Header.IsEmpty() ? TEXT("") : (Header + TEXT("\n\n"));
	M += TEXT("```\n") + Summary() + TEXT("\n```\n\n");
	M += FString::Printf(TEXT("## The %d worst entries (position, stage, reason)\n\n"), MaxListed);
	int32 N = 0;
	for (const FHtsDefect& D : Sorted.Defects)
	{
		if (D.bRepaired || D.Severity < 2) continue;
		FString Where;
		if (Geo.IsSet())
		{
			const FVector2d LL = Geo->GameToLatLon(FVector2d(D.At.X, D.At.Y));
			Where = FString::Printf(TEXT(" [%.5f N, %.5f E]"), LL.X, LL.Y);
		}
		M += FString::Printf(TEXT("%d. **%s** (severity %d, %s) at (%.0f, %.0f, z %.1f)%s%s%s: %s\n"), ++N, *D.Kind, D.Severity, *D.Stage, D.At.X, D.At.Y, D.At.Z, *Where, D.Road >= 0 ? *FString::Printf(TEXT(", road %d"), D.Road) : TEXT(""), D.Junction >= 0 ? *FString::Printf(TEXT(", junction %d"), D.Junction) : TEXT(""), *D.Reason);
		if (N >= MaxListed) break;
	}
	return FFileHelper::SaveStringToFile(M, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

bool FHtsQualityReport::ReadJson(const FString& File, FHtsQualityReport& Out, FString& OutError)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *File)) { OutError = FString::Printf(TEXT("cannot read %s"), *File); return false; }
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()) { OutError = TEXT("not valid json"); return false; }
	Out = FHtsQualityReport();
	Root->TryGetStringField(TEXT("header"), Out.Header);
	const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
	if (!Root->TryGetArrayField(TEXT("defects"), L)) { OutError = TEXT("no defects array"); return false; }
	for (const TSharedPtr<FJsonValue>& V : *L)
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		if (!O.IsValid()) continue;
		FHtsDefect D;
		O->TryGetStringField(TEXT("kind"), D.Kind);
		D.Severity = static_cast<int32>(O->GetNumberField(TEXT("sev")));
		D.At = FVector3d(O->GetNumberField(TEXT("x")), O->GetNumberField(TEXT("y")), O->GetNumberField(TEXT("z")));
		D.Road = static_cast<int32>(O->GetNumberField(TEXT("road")));
		D.Junction = static_cast<int32>(O->GetNumberField(TEXT("junction")));
		O->TryGetStringField(TEXT("stage"), D.Stage);
		D.Measure = O->GetNumberField(TEXT("measure"));
		O->TryGetBoolField(TEXT("repaired"), D.bRepaired);
		O->TryGetStringField(TEXT("reason"), D.Reason);
		Out.Defects.Add(MoveTemp(D));
	}
	return true;
}

void HtsQuality::ExplainGround(const FHtsRoadNetwork& Net, const FHtsHeightField& Natural, const FHtsHeightField& Carved, const TArray<FHtsGroundCheck::FSpot>& Spots, FHtsQualityReport& Out)
{
	struct FS { float X, Y, Z; int32 Road; float S; };
	TArray<FS> Samples;
	TMap<uint64, TArray<int32>> Grid;
	for (int32 r = 0; r < Net.Roads.Num(); ++r)
	{
		const FHtsRoad& R = Net.Roads[r];
		double Acc = 0.0, Next = 0.0;
		for (int32 i = 0; i + 1 < R.Pts.Num(); ++i)
		{
			const FVector3d &A = R.Pts[i], &B = R.Pts[i + 1];
			const double L = FVector2d::Distance(HtsXy(A), HtsXy(B));
			while (Next <= Acc + L && L > 1e-6)
			{
				const FVector3d P = A + (B - A) * ((Next - Acc) / L);
				Grid.FindOrAdd(CellKeyQ(FMath::FloorToInt(P.X / 16.0), FMath::FloorToInt(P.Y / 16.0))).Add(Samples.Num());
				Samples.Add({ static_cast<float>(P.X), static_cast<float>(P.Y), static_cast<float>(P.Z), r, static_cast<float>(Next) });
				Next += 4.0;
			}
			Acc += L;
		}
	}
	TSet<int64> Armed;
	for (const FHtsJunction& J : Net.Junctions) { if (J.Arms.Num() >= 2) for (const FHtsJunctionArm& A : J.Arms) Armed.Add(static_cast<int64>(A.Uid) * 2 + A.Side); }
	auto SlopeDeg = [&](double X, double Y)
	{
		const double Gx = (Natural.At(X + 3.0, Y) - Natural.At(X - 3.0, Y)) / 6.0, Gy = (Natural.At(X, Y + 3.0) - Natural.At(X, Y - 3.0)) / 6.0;
		return FMath::RadiansToDegrees(FMath::Atan(FMath::Sqrt(Gx * Gx + Gy * Gy)));
	};
	for (const FHtsGroundCheck::FSpot& Sp : Spots)
	{
		if (!Net.Roads.IsValidIndex(Sp.Road)) continue;
		const FHtsRoad& R = Net.Roads[Sp.Road];
		const double Depth = FMath::Abs(Sp.Depth);
		if (Depth < 0.5) continue;
		const double Len = R.Length();
		// where along its road, and how far from its ends
		double SpotS = 0.0, Best = 1e30;
		for (const FS& S : Samples) { if (S.Road != Sp.Road) continue; const double D = FVector2d::Distance(FVector2d(S.X, S.Y), HtsXy(Sp.P)); if (D < Best) { Best = D; SpotS = S.S; } }
		const bool bFree0 = !Armed.Contains(static_cast<int64>(R.Uid) * 2), bFree1 = !Armed.Contains(static_cast<int64>(R.Uid) * 2 + 1);
		const double D0 = SpotS, D1 = Len - SpotS;
		// another road that explains it
		int32 OtherRoad = -1; double OtherD = 1e30, OtherDz = 0.0;
		{
			const int32 Gx = FMath::FloorToInt(Sp.P.X / 16.0), Gy = FMath::FloorToInt(Sp.P.Y / 16.0);
			for (int32 dx = -3; dx <= 3; ++dx) for (int32 dy = -3; dy <= 3; ++dy)
			{
				const TArray<int32>* L = Grid.Find(CellKeyQ(Gx + dx, Gy + dy));
				if (!L) continue;
				for (int32 si : *L)
				{
					const FS& S = Samples[si];
					if (S.Road == Sp.Road && FMath::Abs(S.S - SpotS) < 45.0) continue;
					const double D = FVector2d::Distance(FVector2d(S.X, S.Y), HtsXy(Sp.P));
					const double Dz = Sp.P.Z - S.Z;
					const double Need = HalfOf(R) + HalfOf(Net.Roads[S.Road]) + 8.0;
					if (D < Need && FMath::Abs(Dz) > 1.5 && D < OtherD && ((Sp.bBuried && Dz < 0.0) || (!Sp.bBuried && Dz > 0.0))) { OtherD = D; OtherRoad = S.Road; OtherDz = Dz; }
				}
			}
		}
		const double Slope = SlopeDeg(Sp.P.X, Sp.P.Y);
		FString Reason;
		int32 Severity = Depth >= 6.0 ? 3 : (Depth >= 3.0 ? 2 : 1);
		if (!Sp.bBuried)
		{
			if (OtherRoad >= 0) Reason = FString::Printf(TEXT("%s road %d floats %.1f m above the ground, and %s road %d lies %.1f m under it %.1f m away in plan: two road legs on top of each other, the carve cannot hold both"), ClassName(R.Cls), R.Uid, Depth, ClassName(Net.Roads[OtherRoad].Cls), Net.Roads[OtherRoad].Uid, FMath::Abs(OtherDz), OtherD);
			else if ((D0 < 20.0 && bFree0) || (D1 < 20.0 && bFree1)) Reason = FString::Printf(TEXT("%s road %d ends in the open %.0f m from here with the ground %.1f m under it (natural slope %.0f deg): the fill face of 1:1.8 cannot reach ground that falls away steeper than that within the carve limit of 50 m"), ClassName(R.Cls), R.Uid, FMath::Min(D0, D1), Depth, Slope);
			else Reason = FString::Printf(TEXT("%s road %d lies %.1f m above the carved ground (natural slope %.0f deg): the fill face does not reach the natural ground within the carve limit of 50 m"), ClassName(R.Cls), R.Uid, Depth, Slope);
		}
		else
		{
			if (OtherRoad >= 0) Reason = FString::Printf(TEXT("%s road %d is buried %.1f m: %s road %d lies %.1f m above it %.1f m away in plan and its fill buries this road"), ClassName(R.Cls), R.Uid, Depth, ClassName(Net.Roads[OtherRoad].Cls), Net.Roads[OtherRoad].Uid, FMath::Abs(OtherDz), OtherD);
			else Reason = FString::Printf(TEXT("%s road %d is %.1f m under the ground (natural slope %.0f deg): the ground above it was left by another earthwork (cut or fill of a neighbouring road or pad)"), ClassName(R.Cls), R.Uid, Depth, Slope);
		}
		Out.Add(Sp.bBuried ? TEXT("buried") : TEXT("floating"), Severity, Sp.P, TEXT("carve"), Reason, Depth, R.Uid, -1);
	}
}

void HtsQuality::ExplainAudit(const FHtsRoadNetwork& Net, const FHtsAuditReport& Audit, FHtsQualityReport& Out)
{
	for (const FHtsAuditIssue& I : Audit.Issues)
	{
		const FString& K = I.Kind;
		if (K == TEXT("spike") || K == TEXT("tjoin")) continue;
		FString Ctx;
		if (I.Junction >= 0 && Net.Junctions.IsValidIndex(I.Junction))
		{
			const FHtsJunction& J = Net.Junctions[I.Junction];
			Ctx = FString::Printf(TEXT(" at a %d-arm junction of class %s%s"), J.Arms.Num(), ClassName(J.Cls), J.bDeadEnd ? TEXT(" (dead-end turning area)") : TEXT(""));
		}
		else Ctx = TEXT(" away from any junction (inside one road or at a bridge end)");
		FString Reason;
		int32 Sev = 1;
		FString Stage = TEXT("seam");
		if (K == TEXT("crack")) { Reason = FString::Printf(TEXT("hairline crack of %.1f m between %s: two surfaces meet without sharing their edge vertices%s"), I.Length, *I.Detail, *Ctx); Sev = I.Length > 3.0 ? 2 : 1; }
		else if (K == TEXT("gap")) { Reason = FString::Printf(TEXT("gap of %.2f m over %.1f m between %s: two pieces that should meet are apart%s"), I.Width, I.Length, *I.Detail, *Ctx); Sev = I.Width >= 0.5 ? 2 : 1; }
		else if (K == TEXT("lip")) { Reason = FString::Printf(TEXT("height step of %.0f mm over %.1f m between %s: the two surfaces meet at different heights%s"), I.Width * 1000.0, I.Length, *I.Detail, *Ctx); Sev = I.Width >= 0.12 ? 2 : 1; }
		else if (K == TEXT("overlap")) { Reason = FString::Printf(TEXT("%.1f m2 of ground covered twice by %s (z-fighting)%s"), I.Length, *I.Detail, *Ctx); Sev = I.Length >= 4.0 ? 2 : 1; Stage = TEXT("pad"); }
		else if (K == TEXT("pocket"))
		{
			Stage = TEXT("pad");
			if (I.Width >= 3.0) { Reason = FString::Printf(TEXT("island of %.1f m2 (%.1f m wide): bare ground enclosed by the roads (roads that diverge and join again, a roundabout, a median)%s"), I.Length, I.Width, *Ctx); Sev = 0; }
			else { Reason = FString::Printf(TEXT("bare slit of %.1f m2 (%.1f m wide) enclosed by road surface%s"), I.Length, I.Width, *Ctx); Sev = I.Length >= 1.0 ? 2 : 1; }
		}
		else if (K == TEXT("steep")) { Reason = FString::Printf(TEXT("%.0f m2 of road surface steeper than %.0f deg%s"), I.Length, I.Width, *Ctx); Sev = I.Width >= 50.0 ? 2 : 1; Stage = TEXT("strip"); }
		else if (K == TEXT("flip")) { Reason = FString::Printf(TEXT("triangles turned upside down along %.1f m (%s)%s: a strip folded over itself"), I.Length, *I.Detail, *Ctx); Sev = 2; Stage = TEXT("strip"); }
		else if (K == TEXT("nonmanifold")) { Reason = FString::Printf(TEXT("edge shared by three triangles or more along %.1f m (%s)%s"), I.Length, *I.Detail, *Ctx); Sev = 2; Stage = TEXT("pad"); }
		else Reason = FString::Printf(TEXT("%s%s"), *I.Detail, *Ctx);
		Out.Add(K, Sev, I.At, Stage, Reason, K == TEXT("gap") || K == TEXT("lip") ? I.Width : I.Length, -1, I.Junction);
	}
}

void HtsQuality::ExplainNetwork(const FHtsLinkStats& Link, const FHtsMesherStats& Mesh, const FHtsGroundRepairStats& Repair, FHtsQualityReport& Out)
{
	for (const FHtsEndNote& N : Link.Notes)
		Out.Add(TEXT("free_end"), N.Cls <= 2 ? 2 : 1, N.Pos, TEXT("network"), FString::Printf(TEXT("%s road %d ends here (end %d): %s. It gets a turning area instead."), ClassName(N.Cls), N.Uid, N.Side, *N.Reason), 0.0, N.Uid);
	for (const FHtsPadNote& P : Mesh.PadNotes)
		Out.Add(TEXT("pad"), (P.Why == 8 || P.Why == 9) ? 0 : (P.bDeadEnd ? 2 : 1), FVector3d(P.At.X, P.At.Y, 0.0), TEXT("pad"), FString::Printf(TEXT("no junction surface at this %d-arm %s: %s"), P.Arms, P.bDeadEnd ? TEXT("dead end (a tapered tip is used)") : TEXT("junction"), WhyText(P.Why)));
	for (const FHtsRepairNote& N : Repair.Notes)
	{
		const bool bLeft = N.What == TEXT("left");
		Out.Add(bLeft ? TEXT("floating") : TEXT("repair"), bLeft ? 2 : 0, N.Pos, TEXT("carve"), FString::Printf(TEXT("road %d: %s (%s, %.0f m)"), N.Uid, *N.Reason, *N.What, N.Metres), N.Metres, N.Uid, -1, !bLeft);
	}
}

void HtsQuality::ExplainInput(const FHtsSanitizeStats& Input, FHtsQualityReport& Out)
{
	for (const FHtsInputNote& N : Input.Notes)
		Out.Add(TEXT("input"), N.What == TEXT("dropped") ? 3 : 2, N.Pos, TEXT("input"), FString::Printf(TEXT("%s: %s"), N.Uid >= 0 ? *FString::Printf(TEXT("road %d"), N.Uid) : TEXT("junction"), *N.Reason), 0.0, N.Uid, -1, true);
}

bool HtsQuality::ParseSites(const FString& Json, TArray<FHtsSite>& Out, FString& OutError)
{
	Out.Reset();
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid()) { OutError = TEXT("the site list is not valid json"); return false; }
	const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
	if (!Root->TryGetArrayField(TEXT("sites"), L)) { OutError = TEXT("the site list has no \"sites\" array"); return false; }
	for (int32 i = 0; i < L->Num(); ++i)
	{
		const TSharedPtr<FJsonObject>* O = nullptr;
		if (!(*L)[i]->TryGetObject(O) || !O || !O->IsValid()) { OutError = FString::Printf(TEXT("site %d is not an object"), i); Out.Reset(); return false; }
		FHtsSite S;
		double X = 0.0, Y = 0.0, R = 15.0;
		if (!(*O)->TryGetStringField(TEXT("name"), S.Name) || S.Name.TrimStartAndEnd().IsEmpty()) { OutError = FString::Printf(TEXT("site %d has no name"), i); Out.Reset(); return false; }
		if (!(*O)->TryGetNumberField(TEXT("x"), X) || !(*O)->TryGetNumberField(TEXT("y"), Y) || !FMath::IsFinite(X) || !FMath::IsFinite(Y)) { OutError = FString::Printf(TEXT("site %s: x and y must be numbers (game metres)"), *S.Name); Out.Reset(); return false; }
		if ((*O)->HasField(TEXT("r")) && (!(*O)->TryGetNumberField(TEXT("r"), R) || !FMath::IsFinite(R) || R <= 0.0 || R > 500.0)) { OutError = FString::Printf(TEXT("site %s: r must be a number in (0, 500] m"), *S.Name); Out.Reset(); return false; }
		(*O)->TryGetStringField(TEXT("note"), S.Note);
		S.X = X; S.Y = Y; S.R = R;
		Out.Add(MoveTemp(S));
	}
	return true;
}

TArray<FString> HtsQuality::SiteReport(const FHtsQualityReport& Q, const TArray<FHtsSite>& Sites)
{
	TArray<FString> Lines;
	for (const FHtsSite& S : Sites)
	{
		TMap<FString, int32> ByKind;
		for (const FHtsDefect& D : Q.Defects)
		{
			if (FVector2d::DistSquared(FVector2d(D.At.X, D.At.Y), FVector2d(S.X, S.Y)) <= S.R * S.R) ByKind.FindOrAdd(D.Kind)++;
		}
		ByKind.KeySort([](const FString& A, const FString& B) { return A < B; });
		FString Found;
		for (const TPair<FString, int32>& KV : ByKind) Found += FString::Printf(TEXT("%s%s %d"), Found.IsEmpty() ? TEXT("") : TEXT(", "), *KV.Key, KV.Value);
		Lines.Add(FString::Printf(TEXT("SITE %s (%.1f, %.1f, %.0f m): %s%s"), *S.Name, S.X, S.Y, S.R, Found.IsEmpty() ? TEXT("clean") : *Found, S.Note.IsEmpty() ? TEXT("") : *FString::Printf(TEXT("  -- %s"), *S.Note)));
	}
	return Lines;
}
