// Tests of the inputs of the buildings stage (included into the anonymous namespace of HtsEnvSelfTest.cpp; uses FRun and the helpers there).

void TbAdd16(TArray<uint8>& B, uint32 V) { B.Add(static_cast<uint8>(V & 255)); B.Add(static_cast<uint8>((V >> 8) & 255)); }
void TbAdd32(TArray<uint8>& B, uint32 V) { TbAdd16(B, V & 0xffff); TbAdd16(B, V >> 16); }

/** A .npy array (version 1.0, one dimension) of doubles, or of another type text. */
TArray<uint8> TbNpy(const TArray<double>& V, const TCHAR* Descr = TEXT("<f8"), const TCHAR* Shape = nullptr)
{
	FString Dict = FString::Printf(TEXT("{'descr': '%s', 'fortran_order': False, 'shape': %s, }"), Descr, Shape ? Shape : *FString::Printf(TEXT("(%d,)"), V.Num()));
	while ((10 + Dict.Len() + 1) % 64 != 0) Dict.AppendChar(' ');
	Dict.AppendChar('\n');
	TArray<uint8> B;
	const uint8 Magic[8] = { 0x93, 'N', 'U', 'M', 'P', 'Y', 1, 0 };
	B.Append(Magic, 8);
	TbAdd16(B, Dict.Len());
	for (int32 I = 0; I < Dict.Len(); ++I) B.Add(static_cast<uint8>(Dict[I]));
	B.Append(reinterpret_cast<const uint8*>(V.GetData()), V.Num() * 8);
	return B;
}

/** A zip file of the members, stored (Method 0) or deflated (8): numpy's .npz. Method is given per file so that a test can make an odd one. */
TArray<uint8> TbZip(const TArray<TPair<FString, TArray<uint8>>>& Members, int32 Method)
{
	TArray<uint8> Out, Central;
	for (const TPair<FString, TArray<uint8>>& M : Members)
	{
		const TArray<uint8>& Raw = M.Value;
		TArray<uint8> Packed = Raw;
		uint32 Crc = 0;
		if (Method == 8)
		{
			int32 GzSize = FCompression::CompressMemoryBound(NAME_Gzip, Raw.Num());
			TArray<uint8> Gz;
			Gz.SetNumUninitialized(GzSize);
			FCompression::CompressMemory(NAME_Gzip, Gz.GetData(), GzSize, Raw.GetData(), Raw.Num());
			Gz.SetNum(GzSize);
			Packed.Reset();
			Packed.Append(Gz.GetData() + 10, GzSize - 18);                                    // the deflate stream between the gzip header and the trailer
			Crc = static_cast<uint32>(Gz[GzSize - 8]) | (static_cast<uint32>(Gz[GzSize - 7]) << 8) | (static_cast<uint32>(Gz[GzSize - 6]) << 16) | (static_cast<uint32>(Gz[GzSize - 5]) << 24);
		}
		const uint32 Offset = Out.Num();
		const FTCHARToUTF8 Name(*M.Key);
		TbAdd32(Out, 0x04034b50u);
		TbAdd16(Out, 20); TbAdd16(Out, 0); TbAdd16(Out, Method); TbAdd16(Out, 0); TbAdd16(Out, 0);
		TbAdd32(Out, Crc); TbAdd32(Out, Packed.Num()); TbAdd32(Out, Raw.Num()); TbAdd16(Out, Name.Length()); TbAdd16(Out, 0);
		Out.Append(reinterpret_cast<const uint8*>(Name.Get()), Name.Length());
		Out.Append(Packed);
		TbAdd32(Central, 0x02014b50u); TbAdd16(Central, 20); TbAdd16(Central, 20); TbAdd16(Central, 0); TbAdd16(Central, Method); TbAdd16(Central, 0); TbAdd16(Central, 0);
		TbAdd32(Central, Crc); TbAdd32(Central, Packed.Num()); TbAdd32(Central, Raw.Num()); TbAdd16(Central, Name.Length()); TbAdd16(Central, 0); TbAdd16(Central, 0);
		TbAdd16(Central, 0); TbAdd16(Central, 0); TbAdd32(Central, 0); TbAdd32(Central, Offset);
		Central.Append(reinterpret_cast<const uint8*>(Name.Get()), Name.Length());
	}
	const uint32 CdOffset = Out.Num();
	Out.Append(Central);
	TbAdd32(Out, 0x06054b50u); TbAdd16(Out, 0); TbAdd16(Out, 0); TbAdd16(Out, Members.Num()); TbAdd16(Out, Members.Num()); TbAdd32(Out, Central.Num()); TbAdd32(Out, CdOffset); TbAdd16(Out, 0);
	return Out;
}

FString TbNode(double Lat, double Lon, const TCHAR* Tags, const TCHAR* Type = TEXT("node"))
{
	return FString::Printf(TEXT("{\"type\":\"%s\",\"id\":1,\"lat\":%.9f,\"lon\":%.9f,\"tags\":{%s}}"), Type, Lat, Lon, Tags);
}

void TestBuildingInputs(FRun& T, const FString& Work)
{
	const FString Dir = Work / TEXT("building_inputs");
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	IFileManager::Get().MakeDirectory(*Dir, true);
	// ---- the .npz reader
	{
		TArray<double> A;
		for (int32 I = 0; I < 1000; ++I) A.Add(28.5 + I * 0.001953125);
		const FString Stored = Dir / TEXT("stored.npz"), Deflated = Dir / TEXT("deflated.npz");
		const TArray<TPair<FString, TArray<uint8>>> Members = { TPair<FString, TArray<uint8>>(TEXT("lat.npy"), TbNpy(A)), TPair<FString, TArray<uint8>>(TEXT("lon.npy"), TbNpy({ 1.5, -2.25, 3.0 })), TPair<FString, TArray<uint8>>(TEXT("kind.npy"), TbNpy({ 1.0 }, TEXT("|u1"))) };
		FFileHelper::SaveArrayToFile(TbZip(Members, 0), *Stored);
		FFileHelper::SaveArrayToFile(TbZip(Members, 8), *Deflated);
		for (const FString& File : { Stored, Deflated })
		{
			const FString Kind = File == Stored ? TEXT("stored") : TEXT("deflated");
			TArray<double> Lat, Lon;
			FString Err;
			T.Expect(FHtsBuildingInputFiles::ReadNpzDoubles(File, TEXT("lat"), Lat, Err) && Lat == A, FString::Printf(TEXT("TB01 a %s .npz gives its 1000 numbers back, bit for bit"), *Kind), Err);
			T.Expect(FHtsBuildingInputFiles::ReadNpzDoubles(File, TEXT("lon"), Lon, Err) && Lon.Num() == 3 && Lon[1] == -2.25, FString::Printf(TEXT("TB01 and the second array of the %s file"), *Kind), Err);
			T.Expect(!FHtsBuildingInputFiles::ReadNpzDoubles(File, TEXT("nope"), Lat, Err) && Err.Contains(TEXT("nope")) && Lat.Num() == 0, FString::Printf(TEXT("TB02 a name that is not in the %s file is named"), *Kind), Err);
			T.Expect(!FHtsBuildingInputFiles::ReadNpzDoubles(File, TEXT("kind"), Lat, Err) && Err.Contains(TEXT("float64")), FString::Printf(TEXT("TB02 an array of another type (uint8) in the %s file is refused"), *Kind), Err);
		}
		FString Err;
		TArray<double> X;
		TArray<uint8> Zip;
		FFileHelper::LoadFileToArray(Zip, *Deflated);
		for (const int32 Cut : { 0, 5, 21, Zip.Num() / 2, Zip.Num() - 30, Zip.Num() - 1 })
		{
			TArray<uint8> Part;
			Part.Append(Zip.GetData(), Cut);
			const FString Cutf = Dir / FString::Printf(TEXT("cut_%d.npz"), Cut);
			FFileHelper::SaveArrayToFile(Part, *Cutf);
			T.Expect(!FHtsBuildingInputFiles::ReadNpzDoubles(Cutf, TEXT("lat"), X, Err) && !Err.IsEmpty() && X.Num() == 0, FString::Printf(TEXT("TB03 a zip cut off after %d of %d bytes is refused, no crash"), Cut, Zip.Num()), Err);
		}
		TArray<uint8> Bad = Zip;
		for (int32 I = 40; I < 140; ++I) Bad[I] ^= 0x5a;                                       // damage inside the deflate stream
		FFileHelper::SaveArrayToFile(Bad, *(Dir / TEXT("bad.npz")));
		T.Expect(!FHtsBuildingInputFiles::ReadNpzDoubles(Dir / TEXT("bad.npz"), TEXT("lat"), X, Err) && X.Num() == 0, TEXT("TB03 a damaged deflate stream is refused (the CRC of the zip directory is checked by the inflate)"), Err);
		FFileHelper::SaveStringToFile(TEXT("this is not a zip file at all, it is a text of some length"), *(Dir / TEXT("text.npz")));
		T.Expect(!FHtsBuildingInputFiles::ReadNpzDoubles(Dir / TEXT("text.npz"), TEXT("lat"), X, Err) && Err.Contains(TEXT("not a zip")), TEXT("TB03 a text file is not a zip"), Err);
		T.Expect(!FHtsBuildingInputFiles::ReadNpzDoubles(Dir / TEXT("missing.npz"), TEXT("lat"), X, Err) && Err.Contains(TEXT("cannot read")), TEXT("TB03 a missing file is an error"), Err);
		FFileHelper::SaveArrayToFile(TArray<uint8>(), *(Dir / TEXT("empty.npz")));
		T.Expect(!FHtsBuildingInputFiles::ReadNpzDoubles(Dir / TEXT("empty.npz"), TEXT("lat"), X, Err), TEXT("TB03 an empty file is an error"), Err);
		FFileHelper::SaveArrayToFile(TbZip({ TPair<FString, TArray<uint8>>(TEXT("lat.npy"), TbNpy({ 1.0, 2.0 }, TEXT("<f8"), TEXT("(2, 1)"))) }, 0), *(Dir / TEXT("two_d.npz")));
		T.Expect(!FHtsBuildingInputFiles::ReadNpzDoubles(Dir / TEXT("two_d.npz"), TEXT("lat"), X, Err) && Err.Contains(TEXT("one dimensional")), TEXT("TB03 a two dimensional array is refused"), Err);
		TArray<uint8> Wrong = TbNpy({ 1.0, 2.0, 3.0 });
		Wrong.SetNum(Wrong.Num() - 8);                                                           // the header says three numbers, two are there
		FFileHelper::SaveArrayToFile(TbZip({ TPair<FString, TArray<uint8>>(TEXT("lat.npy"), Wrong) }, 0), *(Dir / TEXT("short.npz")));
		T.Expect(!FHtsBuildingInputFiles::ReadNpzDoubles(Dir / TEXT("short.npz"), TEXT("lat"), X, Err) && Err.Contains(TEXT("bytes of data")), TEXT("TB03 an array with fewer numbers than its header says is refused"), Err);
		TArray<uint8> Odd = TbZip({ TPair<FString, TArray<uint8>>(TEXT("lat.npy"), TbNpy({ 1.0 })) }, 0);
		for (int32 I = 0; I + 3 < Odd.Num(); ++I) if (Odd[I] == 0x50 && Odd[I + 1] == 0x4b && Odd[I + 2] == 1 && Odd[I + 3] == 2) { Odd[I + 10] = 12; break; }          // a zip method that is neither stored nor deflated
		FFileHelper::SaveArrayToFile(Odd, *(Dir / TEXT("method.npz")));
		T.Expect(!FHtsBuildingInputFiles::ReadNpzDoubles(Dir / TEXT("method.npz"), TEXT("lat"), X, Err) && Err.Contains(TEXT("method 12")), TEXT("TB03 a zip method other than stored and deflated is named"), Err);
		TArray<uint8> Ranged = Zip;
		for (int32 I = 0; I + 3 < Ranged.Num(); ++I) if (Ranged[I] == 0x50 && Ranged[I + 1] == 0x4b && Ranged[I + 2] == 1 && Ranged[I + 3] == 2) { Ranged[I + 42] = 0xff; Ranged[I + 43] = 0xff; Ranged[I + 44] = 0xff; Ranged[I + 45] = 0x7f; break; }          // the local header lies far outside the file
		FFileHelper::SaveArrayToFile(Ranged, *(Dir / TEXT("range.npz")));
		T.Expect(!FHtsBuildingInputFiles::ReadNpzDoubles(Dir / TEXT("range.npz"), TEXT("lat"), X, Err), TEXT("TB03 a header offset outside the file is refused, no crash"), Err);
	}
	// ---- the whole step
	{
		FHtsGeoRef Geo;
		Geo.Lat0 = 29.0; Geo.Lon0 = 79.0; Geo.Update();
		auto Lat = [&Geo](double Dy) { return Geo.Lat0 + Dy / Geo.MetresPerDegLat; };
		auto Lon = [&Geo](double Dx) { return Geo.Lon0 + Dx / Geo.MetresPerDegLon; };
		TArray<double> BLat, BLon;
		auto Building = [&](double Dx, double Dy) { BLat.Add(Lat(Dy)); BLon.Add(Lon(Dx)); };
		for (int32 I = 0; I < 7; ++I) Building(100.0 + I, 0.0);                                  // 7 close to the village
		Building(0.0, 249.0); Building(0.0, 251.0);                                              // either side of a hamlet's 250 m
		Building(2000.0, 0.0); Building(-2900.0, 0.0); Building(3100.0, 0.0);                    // a city has 3 km
		Building(0.0, -499.0); Building(0.0, -501.0);                                            // a village has 500 m
		const FString Npz = Dir / TEXT("buildings.npz");
		FFileHelper::SaveArrayToFile(TbZip({ TPair<FString, TArray<uint8>>(TEXT("lat.npy"), TbNpy(BLat)), TPair<FString, TArray<uint8>>(TEXT("lon.npy"), TbNpy(BLon)) }, 8), *Npz);
		auto Place = [&](const TCHAR* Type, double Dx, double Dy, const FString& Extra) { return FString::Printf(TEXT("{\"id\":\"%s\",\"name\":\"n\",\"type\":\"%s\",\"lat\":%.9f,\"lon\":%.9f,\"x\":1.5,\"y\":-2.0,\"z\":3.25,\"importance\":2,\"population\":10%s}"), Type, Type, Lat(Dy), Lon(Dx), *Extra); };
		const FString Places = TEXT("{\"places\":[") + Place(TEXT("village"), 0.0, 0.0, TEXT("")) + TEXT(",") + Place(TEXT("hamlet"), 0.0, 0.0, TEXT("")) + TEXT(",") + Place(TEXT("city"), 0.0, 0.0, TEXT("")) + TEXT(",") + Place(TEXT("isolated_dwelling"), 100.0, 0.0, TEXT(""))
			+ TEXT(",") + Place(TEXT("peak"), 0.0, 0.0, TEXT("")) + TEXT(",") + Place(TEXT("locality"), 5000.0, 0.0, TEXT("")) + TEXT(",") + Place(TEXT("Village"), 0.0, 0.0, TEXT("")) + TEXT("]}");          // the last one: a type in capitals is no type of the buildings stage (Python compares exactly)
		const FString PlacesFile = Dir / TEXT("places.json");
		FFileHelper::SaveStringToFile(Places, *PlacesFile);
		const FString Pois = TEXT("{\"elements\":[") + TbNode(Lat(0), Lon(50), TEXT("\"amenity\":\"restaurant\"")) + TEXT(",") + TbNode(Lat(0), Lon(60), TEXT("\"tourism\":\"hotel\"")) + TEXT(",") + TbNode(Lat(0), Lon(70), TEXT("\"shop\":\"bank\""))
			+ TEXT(",") + TbNode(Lat(0), Lon(55), TEXT("\"amenity\":\"Restaurant\"")) + TEXT(",") + TbNode(Lat(0), Lon(80), TEXT("\"amenity\":\"school\",\"shop\":\"bank\"")) + TEXT(",") + TbNode(Lat(0), Lon(90), TEXT("\"amenity\":\"place_of_worship\""))
			+ TEXT(",") + TbNode(Lat(0), Lon(1000), TEXT("\"amenity\":\"fuel\"")) + TEXT(",") + TEXT("{\"type\":\"way\",\"id\":9,\"center\":{\"lat\":29.0,\"lon\":79.0},\"tags\":{\"amenity\":\"restaurant\"}}")
			+ TEXT(",") + TbNode(Lat(1234.567), Lon(-765.4321), TEXT("\"amenity\":\"marketplace\",\"name\":\"Mandi\"")) + TEXT(",") + TbNode(Lat(10), Lon(20), TEXT("\"amenity\":\"bus_station\"")) + TEXT("]}");
		const FString PoisFile = Dir / TEXT("pois.json");
		FFileHelper::SaveStringToFile(Pois, *PoisFile);
		FFileHelper::SaveStringToFile(TEXT("{\r\n \"kits\": [\r\n  {\r\n   \"mesh\": \"A\"\r\n  }\r\n ]\r\n}"), *(Dir / TEXT("kits_template.json")));
		const FString Out = Dir / TEXT("out");
		FString Report, Err;
		const bool bOk = FHtsBuildingInputFiles::Build(PlacesFile, Npz, PoisFile, Dir / TEXT("kits_template.json"), Geo, Out, Report, Err);
		T.Expect(bOk, TEXT("TB04 the whole step runs"), Err);
		FString Json;
		FFileHelper::LoadFileToString(Json, *(Out / TEXT("building_places.json")));
		rapidjson::Document D;
		D.Parse(TCHAR_TO_UTF8(*Json));
		T.Expect(!D.HasParseError() && D.IsObject() && D["places"].IsArray() && D["places"].Size() == 5, TEXT("TB04 five places of the buildings stage are written, the peak is left out"), Json.Left(200));
		auto Get = [&D](int32 I, const char* K) { return D["places"][static_cast<rapidjson::SizeType>(I)][K].GetInt(); };
		if (D.IsObject() && D["places"].IsArray() && D["places"].Size() == 5)
		{
			T.Expect(Get(0, "bld") == 10, TEXT("TB05 a village counts the buildings within 500 m: the 7 at 100 m and the ones at 249, 251 and 499 m, not the one at 501 m"), FString::Printf(TEXT("%d"), Get(0, "bld")));
			T.Expect(Get(1, "bld") == 8, TEXT("TB05 a hamlet within 250 m: the 7 at 100 m and the one at 249 m, not 251 m"), FString::Printf(TEXT("%d"), Get(1, "bld")));
			T.Expect(Get(2, "bld") == 13, TEXT("TB05 a city within 3 km: the 7, the four at 249 to 501 m, and the ones at 2 km and 2.9 km, not the one at 3.1 km"), FString::Printf(TEXT("%d"), Get(2, "bld")));
			T.Expect(Get(3, "bld") == 7, TEXT("TB05 an isolated dwelling counts within 120 m of its own position"), FString::Printf(TEXT("%d"), Get(3, "bld")));
			T.Expect(Get(4, "bld") == 0, TEXT("TB05 a locality far from every building has none"));
			T.Expect(Get(0, "com") == 4 && Get(3, "com") == 4 && Get(4, "com") == 0, TEXT("TB06 shops: amenity restaurant, tourism hotel, shop bank count; a school (that has a shop tag) and a place of worship do not; a way without lat does not; fuel 1 km away is outside the village"), FString::Printf(TEXT("%d %d %d"), Get(0, "com"), Get(3, "com"), Get(4, "com")));
			T.Expect(Get(2, "com") == 6, TEXT("TB06 within 3 km the fuel station at 1 km and the marketplace at 1.5 km count too"), FString::Printf(TEXT("%d"), Get(2, "com")));
		}
		T.Expect(Json.StartsWith(TEXT("{\"places\":[{\"id\":\"village\",\"name\":\"n\",\"type\":\"village\",\"importance\":2,\"x\":1.5,\"y\":-2.0,\"z\":3.25,\"population\":10,\"bld\":10,\"com\":4}")), TEXT("TB07 the file is compact JSON in the key order of the Python tool"), Json.Left(160));
		T.Expect(Json.EndsWith(TEXT("-Task=BuildBuildingInputs (HtsBuildingInputFiles.cpp)\"}")) && !Json.Contains(TEXT("\n")), TEXT("TB07 one line, no newline at the end"));
		FString PoiJson;
		FFileHelper::LoadFileToString(PoiJson, *(Out / TEXT("building_pois.json")));
		const FVector2d Mx = Geo.LatLonToReal(Lat(1234.567), Lon(-765.4321));
		rapidjson::Document Pd;
		Pd.Parse(TCHAR_TO_UTF8(*PoiJson));
		T.Expect(!Pd.HasParseError() && Pd.IsObject() && Pd["pois"].IsArray() && Pd["pois"].Size() == 2 && PoiJson.StartsWith(TEXT("{\"pois\":[{\"kind\":\"marketplace\",\"name\":\"Mandi\",\"x\":")) && PoiJson.Contains(TEXT("{\"kind\":\"bus_station\",\"name\":\"\",\"x\":")) && PoiJson.EndsWith(TEXT("}]}")), TEXT("TB07 marketplaces and bus stations in the order of the file, a missing name is empty"), PoiJson);
		T.Expect(Pd.IsObject() && Pd["pois"].IsArray() && Pd["pois"].Size() == 2 && std::fabs(Pd["pois"][0]["x"].GetDouble() - Mx.X) <= 0.005 + 1e-9 && std::fabs(Pd["pois"][0]["y"].GetDouble() - Mx.Y) <= 0.005 + 1e-9, TEXT("TB07 positions are in real metres, rounded to a centimetre"), PoiJson);
		TArray<uint8> Kits, KitsIn;
		FFileHelper::LoadFileToArray(KitsIn, *(Dir / TEXT("kits_template.json")));
		T.Expect(FFileHelper::LoadFileToArray(Kits, *(Out / TEXT("building_kits.json"))) && Kits == KitsIn && KitsIn.Num() > 20 && Report.Contains(TEXT("1 kits copied")), TEXT("TB08 the kit table is copied as it is, byte for byte"), Report);
		// the text of names and the numbers of Python's repr
		const FString Odd = TEXT("{\"places\":[{\"id\":7,\"name\":\"") + FString(TEXT("\\u00e9")) + TEXT("\",\"type\":\"village\",\"lat\":29.0,\"lon\":79.0,\"x\":0.00001,\"y\":1e16,\"z\":-0.0,\"population\":12.7},")
			+ TEXT("{\"id\":\"b\",\"name\":\"\\u091f \\ud83d\\ude00 \\\" \\\\ \\t \\n \\u0001 \\u007f\",\"type\":\"hamlet\",\"lat\":29.0,\"lon\":79.0,\"x\":123456789012345.6,\"y\":0.0001,\"z\":5,\"importance\":2.5,\"population\":null},{\"id\":\"c\",\"name\":\"\",\"type\":\"hamlet\",\"lat\":29.0,\"lon\":79.0,\"x\":1,\"y\":2,\"z\":3,\"importance\":null,\"population\":1e30}]}");
		FFileHelper::SaveStringToFile(Odd, *(Dir / TEXT("odd_places.json")));
		T.Expect(FHtsBuildingInputFiles::Build(Dir / TEXT("odd_places.json"), Npz, PoisFile, FString(), Geo, Dir / TEXT("out_odd"), Report, Err), TEXT("TB09 places with odd numbers and texts"), Err);
		FString OddJson;
		FFileHelper::LoadFileToString(OddJson, *(Dir / TEXT("out_odd") / TEXT("building_places.json")));
		T.Expect(OddJson.StartsWith(TEXT("{\"places\":[{\"id\":\"7\",\"name\":\"\\u00e9\",\"type\":\"village\",\"importance\":4,\"x\":1e-05,\"y\":1e+16,\"z\":-0.0,\"population\":12,")), TEXT("TB09 an id that is a number becomes text, a missing importance is 4, 0.00001 is 1e-05, 1e16 is 1e+16, -0.0 stays, 12.7 people are 12"), OddJson.Left(200));
		T.Expect(OddJson.Contains(TEXT("\"name\":\"\\u091f \\ud83d\\ude00 \\\" \\\\ \\t \\n \\u0001 \\u007f\"")), TEXT("TB09 names are written as ASCII: Devanagari and a letter beyond the BMP as \\u escapes (surrogate pair), quote, backslash, tab, newline, control characters"), OddJson);
		T.Expect(OddJson.Contains(TEXT("\"x\":123456789012345.6,\"y\":0.0001,\"z\":5,\"population\":0,")) && OddJson.Contains(TEXT("\"importance\":2.5")), TEXT("TB09 a float of 15 digits keeps them, 0.0001 is not in exponent form, an integer z stays an integer, a null population is 0, a float importance stays a float"), OddJson);
		T.Expect(!IFileManager::Get().FileExists(*(Dir / TEXT("out_odd") / TEXT("building_kits.json"))), TEXT("TB09 without a kit template no kit file is written"));
		T.Expect(OddJson.Contains(TEXT("\"importance\":null,")) && OddJson.Contains(TEXT("\"x\":1,\"y\":2,\"z\":3,\"population\":9000000000000000000,")), TEXT("TB09 a null importance is written as null like Python, a population of 1e30 clamps instead of an undefined cast, integers stay integers"), OddJson.Right(300));
		// breaks
		struct FBad { const TCHAR* Places; const TCHAR* Needle; const TCHAR* Name; };
		const FBad Bads[] =
		{
			{ TEXT("{\"nothing\":1}"), TEXT("places"), TEXT("a file without a list of places") },
			{ TEXT("[1,2,3]"), TEXT("places"), TEXT("a places file that is a list") },
			{ TEXT("{\"places\":[{\"type\":\"village\",\"lat\":29,\"lon\":79,\"y\":1,\"z\":1,\"id\":\"a\"}]}"), TEXT("place 1"), TEXT("a place without x") },
			{ TEXT("{\"places\":[{\"lat\":29,\"lon\":79}]}"), TEXT("place 1 has no type"), TEXT("a place without a type") },
			{ TEXT("{\"places\":[{\"type\":5}]}"), TEXT("place 1 has no type"), TEXT("a place whose type is a number") },
			{ TEXT("{\"places\":[{\"type\":\"village\",\"lat\":\"a\",\"lon\":79,\"x\":1,\"y\":1,\"z\":1,\"id\":\"a\"}]}"), TEXT("place 1"), TEXT("a place whose latitude is a text") },
			{ TEXT("{\"places\":[{\"type\":\"village\",\"lat\":29,\"lon\":79,\"x\":1,\"y\":1,\"z\":1}]}"), TEXT("no id"), TEXT("a place without an id") },
			{ TEXT("{\"places\":[{\"type\":\"village\",\"lat\":29,\"lon\":79,\"x\":1,\"y\":1,\"z\":1,\"id\":\"a\",\"name\":5}]}"), TEXT("name"), TEXT("a name that is a number") },
			{ TEXT("{\"places\":[{\"type\":\"village\",\"lat\":29,\"lon\":79,\"x\":1,\"y\":1,\"z\":1,\"id\":\"a\",\"population\":\"many\"}]}"), TEXT("population"), TEXT("a population that is a text") },
			{ TEXT("{\"places\":[{\"type\":\"village\",\"lat\":29,\"lon\":79,\"x\":1,\"y\":1,\"z\":1,\"id\":\"a\",\"importance\":\"high\"}]}"), TEXT("importance"), TEXT("an importance that is a text") },
			{ TEXT("{\"places\":["), TEXT("JSON"), TEXT("a file that stops in the middle") },
		};
		for (const FBad& B : Bads)
		{
			FFileHelper::SaveStringToFile(B.Places, *(Dir / TEXT("bad_places.json")));
			T.Expect(!FHtsBuildingInputFiles::Build(Dir / TEXT("bad_places.json"), Npz, PoisFile, FString(), Geo, Dir / TEXT("out_bad"), Report, Err) && Err.Contains(B.Needle), FString::Printf(TEXT("TB10 %s is an error that says what is wrong"), B.Name), Err);
		}
		T.Expect(!FHtsBuildingInputFiles::Build(Dir / TEXT("no_such.json"), Npz, PoisFile, FString(), Geo, Dir / TEXT("out_bad"), Report, Err) && Err.Contains(TEXT("no_such.json")), TEXT("TB10 a missing places file is named"), Err);
		T.Expect(!FHtsBuildingInputFiles::Build(PlacesFile, Dir / TEXT("no_such.npz"), PoisFile, FString(), Geo, Dir / TEXT("out_bad"), Report, Err) && Err.Contains(TEXT("no_such.npz")), TEXT("TB10 a missing buildings file is named"), Err);
		T.Expect(!FHtsBuildingInputFiles::Build(PlacesFile, Npz, Dir / TEXT("no_such_pois.json"), FString(), Geo, Dir / TEXT("out_bad"), Report, Err) && Err.Contains(TEXT("no_such_pois")), TEXT("TB10 a missing points-of-interest file is named"), Err);
		FFileHelper::SaveStringToFile(TEXT("{\"elements\":5}"), *(Dir / TEXT("bad_pois.json")));
		T.Expect(!FHtsBuildingInputFiles::Build(PlacesFile, Npz, Dir / TEXT("bad_pois.json"), FString(), Geo, Dir / TEXT("out_bad"), Report, Err) && Err.Contains(TEXT("elements")), TEXT("TB10 elements that are not a list are refused"), Err);
		FFileHelper::SaveStringToFile(TEXT("{\"elements\":[1,\"a\",null,{\"lat\":1},{\"tags\":5,\"lat\":1,\"lon\":2},{\"tags\":{\"amenity\":7},\"lat\":1,\"lon\":2}]}"), *(Dir / TEXT("odd_pois.json")));
		T.Expect(FHtsBuildingInputFiles::Build(PlacesFile, Npz, Dir / TEXT("odd_pois.json"), FString(), Geo, Dir / TEXT("out_odd2"), Report, Err), TEXT("TB10 odd elements (numbers, texts, no tags, tags that are a number) are skipped, no crash"), Err);
		FFileHelper::SaveStringToFile(TEXT("{\"kits\":5}"), *(Dir / TEXT("bad_kits.json")));
		T.Expect(!FHtsBuildingInputFiles::Build(PlacesFile, Npz, PoisFile, Dir / TEXT("bad_kits.json"), Geo, Dir / TEXT("out_bad"), Report, Err) && Err.Contains(TEXT("kit")), TEXT("TB10 a kit table that is not one is refused"), Err);
		T.Expect(!FHtsBuildingInputFiles::Build(PlacesFile, Npz, PoisFile, Dir / TEXT("no_kits.json"), Geo, Dir / TEXT("out_bad"), Report, Err) && Err.Contains(TEXT("kit")), TEXT("TB10 a missing kit table is named"), Err);
		const FString BlockedOut = Dir / TEXT("blocked");
		FFileHelper::SaveStringToFile(TEXT("x"), *BlockedOut);
		T.Expect(!FHtsBuildingInputFiles::Build(PlacesFile, Npz, PoisFile, FString(), Geo, BlockedOut, Report, Err) && !Err.IsEmpty(), TEXT("TB10 an output folder that is a file is an error"), Err);
		FFileHelper::SaveStringToFile(TEXT("{\"places\":[]}"), *(Dir / TEXT("empty_places.json")));
		T.Expect(FHtsBuildingInputFiles::Build(Dir / TEXT("empty_places.json"), Npz, PoisFile, FString(), Geo, Dir / TEXT("out_empty"), Report, Err), TEXT("TB10 no places is a valid, empty result"), Err);
		FString EmptyJson;
		FFileHelper::LoadFileToString(EmptyJson, *(Dir / TEXT("out_empty") / TEXT("building_places.json")));
		T.Expect(EmptyJson.StartsWith(TEXT("{\"places\":[],\"note\":")), TEXT("TB10 and it is an empty list"), EmptyJson);
		// no buildings at all, no points of interest
		FFileHelper::SaveArrayToFile(TbZip({ TPair<FString, TArray<uint8>>(TEXT("lat.npy"), TbNpy({})), TPair<FString, TArray<uint8>>(TEXT("lon.npy"), TbNpy({})) }, 0), *(Dir / TEXT("none.npz")));
		FFileHelper::SaveStringToFile(TEXT("{\"elements\":[]}"), *(Dir / TEXT("none_pois.json")));
		T.Expect(FHtsBuildingInputFiles::Build(PlacesFile, Dir / TEXT("none.npz"), Dir / TEXT("none_pois.json"), FString(), Geo, Dir / TEXT("out_none"), Report, Err), TEXT("TB11 a map without a mapped building or point of interest gives zero counts"), Err);
		FString NoneJson;
		FFileHelper::LoadFileToString(NoneJson, *(Dir / TEXT("out_none") / TEXT("building_places.json")));
		T.Expect(NoneJson.Contains(TEXT("\"bld\":0,\"com\":0")) && !NoneJson.Contains(TEXT("\"bld\":1")), TEXT("TB11 every place has 0 and 0"), NoneJson.Left(200));
	}
}
