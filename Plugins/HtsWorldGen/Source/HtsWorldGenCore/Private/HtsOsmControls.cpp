#include "HtsOsmExtract.h"

#include "HAL/FileManager.h"
#include "HtsWorldGenCore.h"
#include "Misc/FileHelper.h"
#include "RapidJsonIncludes.h"

bool HtsOsm::ControlsToGameMetres(const FString& InFile, const FString& OutFile, const FHtsGeoRef& Geo, int32& OutCount, FString& OutError)
{
	OutCount = 0;
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *InFile)) { OutError = FString::Printf(TEXT("cannot read %s"), *InFile); return false; }
	Bytes.Add(0);
	rapidjson::Document Doc;
	Doc.ParseInsitu(reinterpret_cast<char*>(Bytes.GetData()));
	if (Doc.HasParseError() || !Doc.IsObject()) { OutError = FString::Printf(TEXT("%s: JSON error at byte %d"), *InFile, static_cast<int32>(Doc.GetErrorOffset())); return false; }
	const auto L = Doc.FindMember("controls");
	if (L == Doc.MemberEnd() || !L->value.IsArray()) { OutError = FString::Printf(TEXT("%s: no controls array"), *InFile); return false; }
	FString Text = TEXT("{\"controls\":[\n");
	bool bFirst = true;
	for (const rapidjson::Value& E : L->value.GetArray())
	{
		const auto Id = E.FindMember("id"), La = E.FindMember("lat"), Lo = E.FindMember("lon"), K = E.FindMember("kind"), D = E.FindMember("dir"), W = E.FindMember("ways");
		if (!E.IsObject() || La == E.MemberEnd() || Lo == E.MemberEnd() || K == E.MemberEnd() || !La->value.IsNumber() || !Lo->value.IsNumber() || !K->value.IsString()) continue;
		const FVector2d P = Geo.LatLonToGame(La->value.GetDouble(), Lo->value.GetDouble());
		if (!bFirst) Text += TEXT(",\n");
		bFirst = false;
		Text += FString::Printf(TEXT("{\"id\":%lld,\"x\":%.2f,\"y\":%.2f,\"kind\":\"%s\",\"dir\":\"%s\",\"ways\":["), (Id != E.MemberEnd() && Id->value.IsInt64()) ? Id->value.GetInt64() : 0ll, P.X, P.Y,
			UTF8_TO_TCHAR(K->value.GetString()), (D != E.MemberEnd() && D->value.IsString()) ? UTF8_TO_TCHAR(D->value.GetString()) : TEXT("both"));
		if (W != E.MemberEnd() && W->value.IsArray())
		{
			bool bW = true;
			for (const rapidjson::Value& X : W->value.GetArray()) { if (!X.IsInt64()) continue; if (!bW) Text += TEXT(","); bW = false; Text += FString::Printf(TEXT("%lld"), X.GetInt64()); }
		}
		Text += TEXT("]}");
		++OutCount;
	}
	Text += TEXT("\n]}\n");
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutFile), true);
	if (!FFileHelper::SaveStringToFile(Text, *OutFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) { OutError = FString::Printf(TEXT("cannot write %s"), *OutFile); return false; }
	return true;
}
