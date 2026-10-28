#include "HtsRoadNetwork.h"

#include "HtsWorldGenCore.h"
#include "Misc/FileHelper.h"
#include "RapidJsonIncludes.h"

namespace
{
	double Num(const rapidjson::Value& V, const char* Key, double Default = 0.0)
	{
		const auto It = V.FindMember(Key);
		return (It != V.MemberEnd() && It->value.IsNumber()) ? It->value.GetDouble() : Default;
	}

	bool Flag(const rapidjson::Value& V, const char* Key)
	{
		const auto It = V.FindMember(Key);
		return It != V.MemberEnd() && It->value.IsBool() && It->value.GetBool();
	}

	FString Str(const rapidjson::Value& V, const char* Key)
	{
		const auto It = V.FindMember(Key);
		return (It != V.MemberEnd() && It->value.IsString()) ? FString(UTF8_TO_TCHAR(It->value.GetString())) : FString();
	}
}

void FHtsRoad::ReverseTags()
{
	OneWayDir = static_cast<int8>(-OneWayDir);
	if (WayId == 0) return;
	WayOff += WayDir * RealMetres;
	WayDir = static_cast<int8>(-WayDir);
}

double FHtsRoad::WayLow() const
{
	return FMath::Max(0.0, WayDir >= 0 ? WayOff : WayOff - RealMetres);
}

double FHtsApex::ExtraAt(const FVector3d& P, double Half) const
{
	if (FMath::Abs(P.Z - Z) > 2.0) return 0.0;                     // a leg at another level
	const double Vx = P.X - X, Vy = P.Y - Y;
	const double D = FMath::Sqrt(Vx * Vx + Vy * Vy);
	if (!(D > 1e-6) || !(OuterR > 0.0)) return 0.0;
	const double Cos = (Vx * DirX + Vy * DirY) / D;
	const double Fade = FMath::SmoothStep(-0.643, 0.0, Cos);           // full to 90 degrees from the apex, none beyond 130
	return FMath::Max(0.0, OuterR - D - Half) * Fade;
}

double FHtsRoad::Length() const
{
	double L = 0.0;
	for (int32 i = 0; i + 1 < Pts.Num(); ++i)
	{
		const double Dx = Pts[i + 1].X - Pts[i].X, Dy = Pts[i + 1].Y - Pts[i].Y;
		L += FMath::Sqrt(Dx * Dx + Dy * Dy);
	}
	return L;
}

void FHtsRoadNetwork::Reindex()
{
	UidToIndex.Reset();
	for (int32 i = 0; i < Roads.Num(); ++i) UidToIndex.Add(Roads[i].Uid, i);
}

double FHtsRoadNetwork::TotalKm() const
{
	double L = 0.0;
	for (const FHtsRoad& R : Roads) L += R.Length();
	return L / 1000.0;
}

FString FHtsRoadNetwork::Summary() const
{
	int64 Pts = 0, Arms = 0;
	int32 Bridges = 0, Tunnels = 0, Structures = 0;
	for (const FHtsRoad& R : Roads)
	{
		Pts += R.Pts.Num();
		Bridges += R.bBridge ? 1 : 0;
		Tunnels += R.bTunnel ? 1 : 0;
		Structures += R.Structure.IsEmpty() ? 0 : 1;
	}
	for (const FHtsJunction& J : Junctions) Arms += J.Arms.Num();
	return FString::Printf(TEXT("{\"roads\": %d, \"junctions\": %d, \"km\": %.3f, \"points\": %lld, \"bridges\": %d, \"tunnels\": %d, \"structures\": %d, \"arms\": %lld}"),
		Roads.Num(), Junctions.Num(), TotalKm(), Pts, Bridges, Tunnels, Structures, Arms);
}

bool FHtsRoadNetwork::LoadJson(const FString& File, FString& OutError)
{
	const double T0 = FPlatformTime::Seconds();
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *File))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *File);
		return false;
	}
	Bytes.Add(0);
	rapidjson::Document Doc;
	Doc.ParseInsitu(reinterpret_cast<char*>(Bytes.GetData()));
	if (Doc.HasParseError() || !Doc.IsObject())
	{
		OutError = FString::Printf(TEXT("%s: JSON error at byte %d"), *File, static_cast<int32>(Doc.GetErrorOffset()));
		return false;
	}
	Roads.Reset();
	Junctions.Reset();
	UidToIndex.Reset();
	const auto RoadsIt = Doc.FindMember("roads");
	if (RoadsIt == Doc.MemberEnd() || !RoadsIt->value.IsArray())
	{
		OutError = FString::Printf(TEXT("%s: no roads array"), *File);
		return false;
	}
	for (const rapidjson::Value& E : RoadsIt->value.GetArray())
	{
		if (!E.IsObject()) continue;                                  // an entry that is not an object is not a road
		FHtsRoad R;
		R.Uid = static_cast<int32>(Num(E, "uid", static_cast<double>(Roads.Num())));          // a file without ids (the raw network of the map builder) numbers its roads
		R.Cls = static_cast<int32>(Num(E, "cls"));
		R.Width = Num(E, "width", 3.75);
		R.bDual = Flag(E, "dual");
		R.bBridge = Flag(E, "bridge");
		R.bTunnel = Flag(E, "tunnel");
		R.bRoundabout = Flag(E, "roundabout");
		R.Structure = Str(E, "structure");
		R.Ref = Str(E, "ref");
		R.Name = Str(E, "name");
		R.Surface = Str(E, "surface");
		R.Lanes = Str(E, "lanes");
		R.RealMetres = Num(E, "real_m");
		R.WayId = static_cast<int64>(Num(E, "way"));
		R.WayOff = Num(E, "way_off");
		R.WayDir = Num(E, "way_dir", 1.0) < 0.0 ? -1 : 1;
		R.MaxKmh = static_cast<int32>(Num(E, "maxspeed"));
		R.OneWayDir = static_cast<int8>(FMath::Clamp(static_cast<int32>(Num(E, "oneway_dir")), -1, 1));
		R.Access = static_cast<uint8>(FMath::Clamp(static_cast<int32>(Num(E, "access")), 0, 255));
		R.MaxWeightT = static_cast<float>(Num(E, "maxweight"));
		R.MaxHeightM = static_cast<float>(Num(E, "maxheight"));
		const auto PtsIt = E.FindMember("pts");
		if (PtsIt != E.MemberEnd() && PtsIt->value.IsArray())
		{
			R.Pts.Reserve(PtsIt->value.Size());
			for (const rapidjson::Value& P : PtsIt->value.GetArray())
			{
				if (P.IsArray() && P.Size() >= 3 && P[0].IsNumber() && P[1].IsNumber() && P[2].IsNumber()) R.Pts.Add(FVector3d(P[0].GetDouble(), P[1].GetDouble(), P[2].GetDouble()));
			}
		}
		const auto ApexIt = E.FindMember("apex");                       // widened hairpin apexes: [x, y, z, outer radius, dir x, dir y]; a bad entry is left out
		if (ApexIt != E.MemberEnd() && ApexIt->value.IsArray())
		{
			for (const rapidjson::Value& A : ApexIt->value.GetArray())
			{
				if (!A.IsArray() || A.Size() < 6) continue;
				double V[6];
				bool bOk = true;
				for (int32 k = 0; k < 6 && bOk; ++k) { bOk = A[k].IsNumber() && FMath::IsFinite(A[k].GetDouble()); V[k] = bOk ? A[k].GetDouble() : 0.0; }
				const double Dl = FMath::Sqrt(V[4] * V[4] + V[5] * V[5]);
				if (!bOk || !(V[3] > 0.0 && V[3] < 200.0) || !(Dl > 1e-6)) continue;
				FHtsApex Ap;
				Ap.X = V[0]; Ap.Y = V[1]; Ap.Z = V[2]; Ap.OuterR = V[3]; Ap.DirX = V[4] / Dl; Ap.DirY = V[5] / Dl;
				R.Apexes.Add(Ap);
			}
		}
		UidToIndex.Add(R.Uid, Roads.Num());
		Roads.Add(MoveTemp(R));
	}
	const auto JIt = Doc.FindMember("junctions");
	if (JIt != Doc.MemberEnd() && JIt->value.IsArray())
	{
		for (const rapidjson::Value& E : JIt->value.GetArray())
		{
			if (!E.IsObject()) continue;
			FHtsJunction J;
			J.X = Num(E, "x"); J.Y = Num(E, "y"); J.Z = Num(E, "z"); J.R = Num(E, "r", 3.0);
			J.CoreR = Num(E, "core_r", 3.0); J.W = Num(E, "w"); J.Cls = static_cast<int32>(Num(E, "cls"));
			const auto ArmsIt = E.FindMember("arms");
			if (ArmsIt != E.MemberEnd() && ArmsIt->value.IsArray())
			{
				for (const rapidjson::Value& A : ArmsIt->value.GetArray())
				{
					if (A.IsArray() && A.Size() >= 2 && A[0].IsNumber() && A[1].IsNumber())
					{
						FHtsJunctionArm Arm;
						Arm.Uid = static_cast<int32>(A[0].GetDouble());
						Arm.Side = static_cast<int32>(A[1].GetDouble());
						J.Arms.Add(Arm);
					}
				}
			}
			const auto EndsIt = E.FindMember("ends");
			if (EndsIt != E.MemberEnd() && EndsIt->value.IsArray())
			{
				for (const rapidjson::Value& En : EndsIt->value.GetArray())
				{
					if (En.IsArray() && En.Size() >= 4 && En[0].IsNumber() && En[1].IsNumber() && En[2].IsNumber() && En[3].IsNumber())
					{
						FHtsJunctionEnd End;
						End.X = En[0].GetDouble(); End.Y = En[1].GetDouble(); End.Width = En[2].GetDouble(); End.Cls = static_cast<int32>(En[3].GetDouble());
						J.Ends.Add(End);
					}
				}
			}
			Junctions.Add(MoveTemp(J));
		}
	}
	UE_LOG(LogHtsWorldGen, Log, TEXT("network file %s: %d roads, %d junctions, %.1f km in %.1f s"), *File, Roads.Num(), Junctions.Num(), TotalKm(), FPlatformTime::Seconds() - T0);
	return true;
}

bool FHtsRoadNetwork::SaveJson(const FString& File, FString& OutError) const
{
	FString Out;
	Out.Reserve(Roads.Num() * 400);
	Out += TEXT("{\"roads\": [\n");
	for (int32 i = 0; i < Roads.Num(); ++i)
	{
		const FHtsRoad& R = Roads[i];
		Out += FString::Printf(TEXT("{\"uid\": %d, \"cls\": %d, \"width\": %.2f, \"dual\": %s, \"bridge\": %s, \"tunnel\": %s, \"roundabout\": %s, \"real_m\": %.1f, "),
			R.Uid, R.Cls, R.Width, R.bDual ? TEXT("true") : TEXT("false"), R.bBridge ? TEXT("true") : TEXT("false"), R.bTunnel ? TEXT("true") : TEXT("false"), R.bRoundabout ? TEXT("true") : TEXT("false"), R.RealMetres);
		// the tags of the data (way, posted speed, one-way, access, limits) are written only where they are set: a network without them is written as it always was
		if (R.WayId != 0) Out += FString::Printf(TEXT("\"way\": %lld, \"way_off\": %.1f, "), R.WayId, R.WayOff);
		if (R.WayId != 0 && R.WayDir < 0) Out += TEXT("\"way_dir\": -1, ");
		if (R.MaxKmh > 0) Out += FString::Printf(TEXT("\"maxspeed\": %d, "), R.MaxKmh);
		if (R.OneWayDir != 0) Out += FString::Printf(TEXT("\"oneway_dir\": %d, "), static_cast<int32>(R.OneWayDir));
		if (R.Access != 0) Out += FString::Printf(TEXT("\"access\": %d, "), static_cast<int32>(R.Access));
		if (R.MaxWeightT > 0.0f) Out += FString::Printf(TEXT("\"maxweight\": %.2f, "), R.MaxWeightT);
		if (R.MaxHeightM > 0.0f) Out += FString::Printf(TEXT("\"maxheight\": %.2f, "), R.MaxHeightM);
		// the text fields the reader knows (route number, name, structure kind, surface, lanes): a prepared network that is read again by another tool must not lose them
		auto Field = [&Out](const TCHAR* Key, const FString& V)
		{
			if (V.IsEmpty()) return;
			FString E;
			for (const TCHAR C : V)
			{
				if (C == TEXT('\\')) E += TEXT("\\\\");
				else if (C == TEXT('"')) E += TEXT("\\\"");
				else if (C == TEXT('\n')) E += TEXT("\\n");
				else if (C == TEXT('\r')) E += TEXT("\\r");
				else if (C == TEXT('\t')) E += TEXT("\\t");
				else if (C < 32) E += FString::Printf(TEXT("\\u%04x"), static_cast<int32>(C));
				else E.AppendChar(C);
			}
			Out += FString::Printf(TEXT("\"%s\": \"%s\", "), Key, *E);
		};
		Field(TEXT("structure"), R.Structure); Field(TEXT("ref"), R.Ref); Field(TEXT("name"), R.Name); Field(TEXT("surface"), R.Surface); Field(TEXT("lanes"), R.Lanes);
		if (R.Apexes.Num())
		{
			Out += TEXT("\"apex\": [");
			for (int32 k = 0; k < R.Apexes.Num(); ++k) { const FHtsApex& A = R.Apexes[k]; Out += FString::Printf(TEXT("%s[%.2f, %.2f, %.2f, %.3f, %.4f, %.4f]"), k ? TEXT(", ") : TEXT(""), A.X, A.Y, A.Z, A.OuterR, A.DirX, A.DirY); }
			Out += TEXT("], ");
		}
		Out += TEXT("\"pts\": [");
		for (int32 k = 0; k < R.Pts.Num(); ++k) Out += FString::Printf(TEXT("%s[%.2f, %.2f, %.2f]"), k ? TEXT(", ") : TEXT(""), R.Pts[k].X, R.Pts[k].Y, R.Pts[k].Z);
		Out += (i + 1 < Roads.Num()) ? TEXT("]},\n") : TEXT("]}\n");
	}
	Out += TEXT("], \"junctions\": [\n");
	for (int32 i = 0; i < Junctions.Num(); ++i)
	{
		const FHtsJunction& J = Junctions[i];
		Out += FString::Printf(TEXT("{\"x\": %.2f, \"y\": %.2f, \"z\": %.2f, \"r\": %.2f, \"core_r\": %.2f, \"w\": %.2f, \"cls\": %d, \"arms\": ["), J.X, J.Y, J.Z, J.R, J.CoreR, J.W, J.Cls);
		for (int32 k = 0; k < J.Arms.Num(); ++k) Out += FString::Printf(TEXT("%s[%d, %d]"), k ? TEXT(", ") : TEXT(""), J.Arms[k].Uid, J.Arms[k].Side);
		Out += (i + 1 < Junctions.Num()) ? TEXT("]},\n") : TEXT("]}\n");
	}
	Out += TEXT("]}\n");
	if (!FFileHelper::SaveStringToFile(Out, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		OutError = FString::Printf(TEXT("cannot write %s"), *File);
		return false;
	}
	return true;
}
