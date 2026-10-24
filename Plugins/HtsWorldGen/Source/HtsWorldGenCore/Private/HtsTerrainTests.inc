// Tests of the terrain step (included into the anonymous namespace of HtsEnvSelfTest.cpp; uses FRun and the helpers there). The numbers marked "numpy" were printed by the Python tool / numpy 2.5.3.

/** A gzip file of one SRTM tile: 3601 x 3601 big endian int16, every height from Fn(row, col). */
bool TrWriteTile(const FString& File, TFunction<int16(int32, int32)> Fn)
{
	const int32 Size = FHtsTerrainGen::TileSize;
	TArray<uint8> Raw;
	Raw.SetNumUninitialized(Size * Size * 2);
	for (int32 R = 0; R < Size; ++R)
		for (int32 C = 0; C < Size; ++C)
		{
			const uint16 V = static_cast<uint16>(Fn(R, C));
			Raw[(R * Size + C) * 2] = static_cast<uint8>(V >> 8);
			Raw[(R * Size + C) * 2 + 1] = static_cast<uint8>(V & 255);
		}
	int32 PackedSize = FCompression::CompressMemoryBound(NAME_Gzip, Raw.Num());
	TArray<uint8> Packed;
	Packed.SetNumUninitialized(PackedSize);
	if (!FCompression::CompressMemory(NAME_Gzip, Packed.GetData(), PackedSize, Raw.GetData(), Raw.Num())) return false;
	Packed.SetNum(PackedSize);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
	return FFileHelper::SaveArrayToFile(Packed, *File);
}

void TestTerrain(FRun& T, const FString& Work)
{
	const FString Dir = Work / TEXT("terrain");
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	IFileManager::Get().MakeDirectory(*Dir, true);
	// ---- the random numbers of numpy (default_rng(seed).standard_normal)
	{
		TArray<double> A;
		FHtsTerrainGen::StandardNormals(1919, 1000000, A);
		const double First8[8] = { 1.0773213960424897, -0.21350881548364348, -0.4377845817412609, 0.08249502861277518, -1.6600589179216239, 0.9300046025266403, -0.3757958685046941, -0.7044149155280367 };
		bool bFirst = A.Num() == 1000000;
		for (int32 I = 0; I < 8 && bFirst; ++I) bFirst = A[I] == First8[I];
		T.Expect(bFirst, TEXT("TR01 the first eight normal numbers of seed 1919 are the ones of numpy, to the last bit"));
		T.Expect(A.Num() == 1000000 && A[999999] == -1.3951545161767016, TEXT("TR01 the millionth is the one of numpy"));
		double Sum = 0.0, Lo = 0.0, Hi = 0.0;
		int32 Tail = 0;
		for (int32 I = 0; I < A.Num(); ++I)
		{
			if (I < 200000) Sum += A[I];
			Lo = FMath::Min(Lo, A[I]); Hi = FMath::Max(Hi, A[I]);
			if (std::fabs(A[I]) > 3.6541528853610088) ++Tail;
		}
		T.Expect(Sum == -211.68185320111655, TEXT("TR02 the sum of the first 200,000 is the one of numpy"), FString::Printf(TEXT("%.17g"), Sum));
		T.Expect(Lo == -4.813214091732647 && Hi == 5.020214803910878, TEXT("TR02 the extremes of a million draws are the ones of numpy (the tail of the ziggurat is reached)"), FString::Printf(TEXT("%.17g %.17g"), Lo, Hi));
		T.Expect(Tail == 269, TEXT("TR02 269 of a million lie beyond the first layer, as in numpy"), FString::Printf(TEXT("%d"), Tail));
		TArray<double> B;
		FHtsTerrainGen::StandardNormals(42, 3, B);
		T.Expect(B.Num() == 3 && B[0] == 0.30471707975443135 && B[1] == -1.0399841062404955 && B[2] == 0.7504511958064572, TEXT("TR02 seed 42 gives numpy's first three"));
		TArray<double> C;
		FHtsTerrainGen::StandardNormals(1919, 0, C);
		T.Expect(C.Num() == 0, TEXT("TR02 no numbers asked, none made"));
	}
	// ---- heights to the landscape numbers
	{
		FHtsGeoRef Geo;
		const TArray<float> Z = { 400.0f, 400.00488f, 399.99f, 1000.0f, -100.0f, 0.0f, 400.003125f, 400.009375f };
		TArray<uint16> U;
		int64 Clipped = 0;
		FHtsTerrainGen::ToU16(Geo, Z, U, Clipped);
		const uint16 Want[8] = { 32768, 32768, 32767, 65535, 0, 768, 32768, 32769 };
		bool bSame = U.Num() == 8;
		for (int32 I = 0; I < 8 && bSame; ++I) bSame = U[I] == Want[I];
		T.Expect(bSame, TEXT("TR03 heights become the landscape numbers of numpy (400 m = 32768, one step = 1.25 cm, the ends clip)"));
		T.Expect(Clipped == 2, TEXT("TR03 the two heights at the ends of the range are counted"), FString::Printf(TEXT("%lld"), Clipped));
		const TArray<float> Odd = { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity() };
		FHtsTerrainGen::ToU16(Geo, Odd, U, Clipped);
		T.Expect(U.Num() == 3 && U[0] == 0 && U[1] == 65535 && U[2] == 0 && Clipped == 3, TEXT("TR03 a height that is not a number, or infinite, does not crash: 0 / 65535 / 0, all counted as clipped"));
		FHtsTerrainGen::ToU16(Geo, TArray<float>(), U, Clipped);
		T.Expect(U.Num() == 0 && Clipped == 0, TEXT("TR03 no heights, nothing written"));
	}
	// ---- the detail
	{
		FHtsGeoRef Geo;
		Geo.LandscapeVerts = 129;
		const int32 N = Geo.LandscapeVerts;
		TArray<float> Z0, Z1;
		Z0.SetNumUninitialized(N * N);
		for (int32 R = 0; R < N; ++R) for (int32 C = 0; C < N; ++C) Z0[R * N + C] = static_cast<float>(C * C * 0.02 + R * R * 0.005);
		Z1 = Z0;
		FHtsTerrainGen::AddDetail(Geo, Z1);
		struct FProbe { int32 R, C; double D; };
		const FProbe Probes[7] = { { 0, 0, 0.0 }, { 10, 5, -0.06247944012284279 }, { 64, 64, 3.6215758323669434 }, { 100, 120, 0.9002900719642639 }, { 128, 128, -3.3470675945281982 }, { 30, 40, 3.016150712966919 }, { 7, 90, 3.98492693901062 } };
		bool bOk = true;
		FString Bad;
		for (const FProbe& P : Probes)
		{
			const double D = static_cast<double>(Z1[P.R * N + P.C]) - Z0[P.R * N + P.C];
			if (std::fabs(D - P.D) > 1e-4) { bOk = false; Bad += FString::Printf(TEXT(" (%d,%d) %.6f want %.6f;"), P.R, P.C, D, P.D); }
		}
		T.Expect(bOk, TEXT("TR04 the detail of seven vertices is the one of the Python tool"), Bad);
		TArray<uint16> U;
		int64 Clipped = 0;
		FHtsTerrainGen::ToU16(Geo, Z1, U, Clipped);
		int64 Sum = 0;
		for (const uint16 V : U) Sum += V;
		T.Expect(Sum == 198304203 && U[64 * N + 64] == 9250 && U[0] == 768 && U[N * N - 1] == 33268, TEXT("TR04 the landscape numbers of the whole 129 x 129 landscape with detail add up exactly as in numpy"), FString::Printf(TEXT("sum %lld"), Sum));
		int32 Changed = 0;
		for (int32 I = 0; I < N * N; ++I) if (Z1[I] != Z0[I]) ++Changed;
		T.Expect(Changed > 10000 && Changed < N * N, TEXT("TR04 steep ground gets detail, the flat corner stays as it was"), FString::Printf(TEXT("%d changed"), Changed));
		TArray<float> Flat;
		Flat.Init(250.0f, N * N);
		TArray<float> FlatAfter = Flat;
		FHtsTerrainGen::AddDetail(Geo, FlatAfter);
		T.Expect(FlatAfter == Flat, TEXT("TR05 flat ground (a plain, a valley floor) stays exactly flat"));
		TArray<float> Again = Z0;
		FHtsTerrainGen::AddDetail(Geo, Again);
		T.Expect(Again == Z1, TEXT("TR05 the same seed gives the same world"));
		TArray<float> Other = Z0;
		FHtsTerrainGen::AddDetail(Geo, Other, 7);
		T.Expect(!(Other == Z1), TEXT("TR05 another seed gives another detail"));
		// breaks: tiny landscapes, a landscape of cells larger than the largest wavelength, a wrong sized array
		for (const int32 Tiny : { 2, 3, 5 })
		{
			FHtsGeoRef G2;
			G2.LandscapeVerts = Tiny;
			TArray<float> Z;
			Z.Init(10.0f, Tiny * Tiny);
			Z[0] = 90.0f;
			FHtsTerrainGen::AddDetail(G2, Z);
			bool bFinite = true;
			for (const float V : Z) bFinite = bFinite && FMath::IsFinite(V);
			T.Expect(bFinite && Z.Num() == Tiny * Tiny, FString::Printf(TEXT("TR06 a %d x %d landscape gets its detail without a crash"), Tiny, Tiny));
		}
		FHtsGeoRef Wide;
		Wide.LandscapeVerts = 17; Wide.LandscapeQuadM = 500.0;
		TArray<float> ZW;
		ZW.SetNumUninitialized(17 * 17);
		for (int32 I = 0; I < 17 * 17; ++I) ZW[I] = static_cast<float>(I % 17) * 900.0f;
		FHtsTerrainGen::AddDetail(Wide, ZW);
		T.Expect(ZW.Num() == 289, TEXT("TR06 cells of 500 m (larger than every wavelength) do not divide by zero"));
		TArray<float> Wrong;
		Wrong.Init(5.0f, 100);
		FHtsTerrainGen::AddDetail(Geo, Wrong);
		T.Expect(Wrong.Num() == 100 && Wrong[0] == 5.0f && Wrong[99] == 5.0f, TEXT("TR06 an array of the wrong size is left alone"));
		TArray<float> Nan = Z0;
		Nan[N * 10 + 10] = std::numeric_limits<float>::quiet_NaN();
		FHtsTerrainGen::AddDetail(Geo, Nan);
		T.Expect(Nan.Num() == N * N, TEXT("TR06 a height that is not a number does not crash the detail"));
	}
	// ---- the tiles
	{
		const FString Dem = Dir / TEXT("dem");
		T.Expect(TrWriteTile(Dem / TEXT("N29E079.hgt.gz"), [](int32, int32) { return static_cast<int16>(100); }) && TrWriteTile(Dem / TEXT("N29E080.hgt.gz"), [](int32, int32) { return static_cast<int16>(200); }), TEXT("TR07 the test tiles were written"));
		FHtsDemMosaic M;
		FString Err;
		const bool bLoaded = FHtsTerrainGen::LoadMosaic(Dem, 29, 30, 79, 81, M, Err);
		T.Expect(bLoaded && M.Rows == 3601 && M.Cols == 7201 && M.Voids == 0 && M.Grid.Num() == 3601 * 7201, TEXT("TR07 two tiles side by side are one grid of 3601 x 7201"), Err);
		T.Expect(bLoaded && M.Grid[0] == 100 && M.Grid[3599] == 100 && M.Grid[3600] == 200 && M.Grid[7200] == 200 && M.Grid[3600LL * 7201 + 3599] == 100, TEXT("TR07 the shared edge column belongs to the eastern tile (the tile loaded last wins, as in the Python tool)"));
		FHtsDemMosaic M2;
		T.Expect(!FHtsTerrainGen::LoadMosaic(Dem, 29, 30, 79, 82, M2, Err) && Err.Contains(TEXT("N29E081")), TEXT("TR08 a missing tile is named"), Err);
		T.Expect(M2.Grid.Num() == 0, TEXT("TR08 and nothing half read is kept"));
		T.Expect(FFileHelper::SaveStringToFile(TEXT("this is not a gzip file"), *(Dem / TEXT("N30E079.hgt.gz"))), TEXT("TR08 a text file as a tile"));
		T.Expect(!FHtsTerrainGen::LoadMosaic(Dem, 30, 31, 79, 80, M2, Err) && Err.Contains(TEXT("N30E079")) && Err.Contains(TEXT("gzip")), TEXT("TR08 a file that is not gzip is named"), Err);
		{
			TArray<uint8> Small = { 1, 2, 3, 4, 5, 6, 7, 8 };
			int32 PackedSize = FCompression::CompressMemoryBound(NAME_Gzip, Small.Num());
			TArray<uint8> Packed;
			Packed.SetNumUninitialized(PackedSize);
			FCompression::CompressMemory(NAME_Gzip, Packed.GetData(), PackedSize, Small.GetData(), Small.Num());
			Packed.SetNum(PackedSize);
			FFileHelper::SaveArrayToFile(Packed, *(Dem / TEXT("N31E079.hgt.gz")));
			T.Expect(!FHtsTerrainGen::LoadMosaic(Dem, 31, 32, 79, 80, M2, Err) && Err.Contains(TEXT("N31E079")), TEXT("TR08 a gzip file with too little in it (not a 3601 x 3601 tile) is refused"), Err);
		}
		{
			TArray<uint8> Cut;                                                              // an interrupted download: half of a good tile
			FFileHelper::LoadFileToArray(Cut, *(Dem / TEXT("N29E079.hgt.gz")));
			Cut.SetNum(Cut.Num() / 2);
			FFileHelper::SaveArrayToFile(Cut, *(Dem / TEXT("N34E079.hgt.gz")));
			T.Expect(!FHtsTerrainGen::LoadMosaic(Dem, 34, 35, 79, 80, M2, Err) && Err.Contains(TEXT("N34E079")), TEXT("TR08 half of a downloaded tile is refused and named"), Err);
		}
		FFileHelper::SaveArrayToFile(TArray<uint8>(), *(Dem / TEXT("N32E079.hgt.gz")));
		T.Expect(!FHtsTerrainGen::LoadMosaic(Dem, 32, 33, 79, 80, M2, Err) && Err.Contains(TEXT("N32E079")), TEXT("TR08 an empty file is refused"), Err);
		T.Expect(!FHtsTerrainGen::LoadMosaic(Dem, -1, 1, 79, 80, M2, Err) && !FHtsTerrainGen::LoadMosaic(Dem, 29, 29, 79, 80, M2, Err) && !FHtsTerrainGen::LoadMosaic(Dem, 29, 30, 80, 79, M2, Err) && !FHtsTerrainGen::LoadMosaic(Dem, 0, 11, 0, 11, M2, Err), TEXT("TR08 boxes of the southern or western quarter, empty or turned round, and of more than 100 tiles are refused"));
		T.Expect(!FHtsTerrainGen::LoadMosaic(Dir / TEXT("no_such_folder"), 29, 30, 79, 80, M2, Err) && Err.Contains(TEXT("no_such_folder")), TEXT("TR08 a folder that does not exist is named"), Err);
		// the voids: the tiles are void filled already, the guard takes the nearest valid height to the left of the row
		T.Expect(TrWriteTile(Dem / TEXT("N33E079.hgt.gz"), [](int32 R, int32 C) { return static_cast<int16>(R == 7 && C >= 5 && C <= 9 ? -32768 : (R == 8 ? (C == 0 ? -32768 : -32768) : C)); }), TEXT("TR09 a tile with voids was written"));
		FHtsDemMosaic V;
		const bool bVoid = FHtsTerrainGen::LoadMosaic(Dem, 33, 34, 79, 80, V, Err);
		T.Expect(bVoid && V.Voids == 5 + 3601, TEXT("TR09 the voids are counted"), FString::Printf(TEXT("%d"), V.Voids));
		T.Expect(bVoid && V.Grid[7 * 3601 + 5] == 4 && V.Grid[7 * 3601 + 9] == 4 && V.Grid[7 * 3601 + 10] == 10, TEXT("TR09 a void takes the height of the last valid sample to its left"));
		T.Expect(bVoid && V.Grid[8 * 3601 + 0] == -32768 && V.Grid[8 * 3601 + 3600] == -32768, TEXT("TR09 a row without any valid sample stays as it is (as numpy's maximum.accumulate does), no crash"));
		// the heights at the vertices
		FHtsDemMosaic Full;
		T.Expect(FHtsTerrainGen::LoadMosaic(Dem, 29, 30, 79, 80, Full, Err), TEXT("TR10 one tile as a mosaic"));
		for (int32 I = 0; I < Full.Grid.Num(); ++I) Full.Grid[I] = static_cast<int16>((I / 3601) % 3000);          // the height of a sample is its row number
		FHtsGeoRef Geo;
		Geo.Lat0 = 29.5; Geo.Lon0 = 79.5; Geo.LandscapeVerts = 33; Geo.Update();
		TArray<float> Z;
		FHtsTerrainGen::SampleLandscape(Full, Geo, Z);
		const double Lat = Geo.GameToLatLon(FVector2d(0.0, 0.0)).X;
		T.Near(Z[16 * 33 + 16], (30.0 - Lat) * 3600.0 / 10.0, 1e-3, TEXT("TR10 the middle of the landscape reads the row of its latitude, divided by the vertical scale 10"));
		const double LatTop = Geo.GameToLatLon(FVector2d(0.0, -32.0)).X, LatBot = Geo.GameToLatLon(FVector2d(0.0, 32.0)).X;
		T.Near(Z[0 * 33 + 5], (30.0 - LatTop) * 3600.0 / 10.0, 1e-3, TEXT("TR10 row 0 of the landscape is the north"));
		T.Near(Z[32 * 33 + 5], (30.0 - LatBot) * 3600.0 / 10.0, 1e-3, TEXT("TR10 the last row is the south, lower latitudes read higher rows"));
		T.Expect(Z[0 * 33 + 5] < Z[32 * 33 + 5], TEXT("TR10 south of the north edge the rows (and so the heights of this test) grow"));
		// off the mosaic: the edge height continues (clamped), nothing crashes
		FHtsGeoRef Off;
		Off.Lat0 = 40.0; Off.Lon0 = 90.0; Off.LandscapeVerts = 9; Off.Update();
		TArray<float> ZOff;
		FHtsTerrainGen::SampleLandscape(Full, Off, ZOff);
		bool bClamp = ZOff.Num() == 81;
		for (const float F : ZOff) bClamp = bClamp && F == ZOff[0];
		T.Expect(bClamp && ZOff[0] == 0.0f, TEXT("TR10 a landscape far north of the mosaic reads the clamped edge row (0) everywhere"));
		FHtsDemMosaic Empty;
		TArray<float> ZE;
		FHtsTerrainGen::SampleLandscape(Empty, Geo, ZE);
		T.Expect(ZE.Num() == 33 * 33 && ZE[0] == 0.0f, TEXT("TR10 an empty mosaic gives flat ground at 0, no crash"));
	}
	// ---- the whole step on one tile, and what it writes
	{
		const FString Dem = Dir / TEXT("dem2"), Out = Dir / TEXT("out");
		T.Expect(TrWriteTile(Dem / TEXT("N29E079.hgt.gz"), [](int32 R, int32 C) { return static_cast<int16>(1000 + (R % 600) + (C % 400) / 2); }), TEXT("TR11 a tile with hills"));
		FHtsGeoRef Geo;
		Geo.Lat0 = 29.5; Geo.Lon0 = 79.5; Geo.LandscapeVerts = 65; Geo.Update();
		FString Report, Err;
		const bool bBuilt = FHtsTerrainGen::Build(Dem, Out, Geo, 29, 30, 79, 80, Report, Err);
		T.Expect(bBuilt && Report.Contains(TEXT("mosaic 3601 x 3601")) && Report.Contains(TEXT("detail added")), TEXT("TR11 the whole step runs on one tile and reports its numbers"), Err + Report);
		TArray<uint8> R16;
		T.Expect(FFileHelper::LoadFileToArray(R16, *(Out / TEXT("kumaon_base.r16"))) && R16.Num() == 65 * 65 * 2, TEXT("TR11 the r16 file is 65 x 65 two byte values"));
		TArray<float> Zf;
		T.Expect(FHtsCarver::LoadNpyFloat32(Out / TEXT("kumaon_base_z.npy"), 65, Zf, Err), TEXT("TR11 the npy file reads back as a float32 65 x 65 array"), Err);
		TArray<uint8> Npy;
		FFileHelper::LoadFileToArray(Npy, *(Out / TEXT("kumaon_base_z.npy")));
		const int32 HeadLen = Npy.Num() > 10 ? Npy[8] + 256 * Npy[9] : 0;
		T.Expect(Npy.Num() == 10 + HeadLen + 65 * 65 * 4 && (10 + HeadLen) % 64 == 0 && Npy[0] == 0x93 && Npy[1] == 'N', TEXT("TR11 the npy header is aligned to 64 bytes like numpy's"));
		TArray<uint16> Want;
		int64 Clipped = 0;
		FHtsTerrainGen::ToU16(Geo, Zf, Want, Clipped);
		bool bSame = Want.Num() * 2 == R16.Num();
		for (int32 I = 0; I < Want.Num() && bSame; ++I) bSame = R16[2 * I] == (Want[I] & 255) && R16[2 * I + 1] == (Want[I] >> 8);
		T.Expect(bSame, TEXT("TR11 the r16 values are the float heights of the npy file, little endian"));
		FString Json;
		FFileHelper::LoadFileToString(Json, *(Out / TEXT("kumaon_base.json")));
		T.Expect(Json.StartsWith(TEXT("{\r\n \"size\": 65,\r\n \"quad_m\": 2.0,\r\n \"corner_m\": -64.0,\r\n \"actor_z_m\": 400.0,\r\n \"zscale\": 160.0,\r\n \"h_scale\": 19.0,\r\n \"v_scale\": 10.0,\r\n \"lat0\": 29.5,\r\n \"lon0\": 79.5,\r\n \"z_min\": ")), TEXT("TR11 the json of the map has the keys, order, line ends (CR LF) and number format of the Python tool"), Json.Left(120));
		T.Expect(Json.Contains(TEXT("\"clipped_vertices\": 0,\r\n \"voids_filled\": 0,\r\n \"source\": \"SRTM-based 1 arcsec skadi tiles (AWS Open Data elevation-tiles-prod), N29-N29 E079-E079\"\r\n}")) && !Json.EndsWith(TEXT("\n")), TEXT("TR11 it ends with the source of the tiles and no newline after the brace, as json.dump does"), Json.Right(160));
		// the same run again writes the same bytes
		const FString Out2 = Dir / TEXT("out2");
		FString Report2;
		T.Expect(FHtsTerrainGen::Build(Dem, Out2, Geo, 29, 30, 79, 80, Report2, Err), TEXT("TR12 a second run"));
		TArray<uint8> R16b, Npyb;
		FFileHelper::LoadFileToArray(R16b, *(Out2 / TEXT("kumaon_base.r16")));
		FFileHelper::LoadFileToArray(Npyb, *(Out2 / TEXT("kumaon_base_z.npy")));
		T.Expect(R16b == R16 && Npyb == Npy, TEXT("TR12 the same input gives the same files, byte for byte"));
		// breaks of the whole step
		FString Rep3;
		T.Expect(!FHtsTerrainGen::Build(Dir / TEXT("no_dem"), Dir / TEXT("out3"), Geo, 29, 30, 79, 80, Rep3, Err) && !Err.IsEmpty() && !IFileManager::Get().FileExists(*(Dir / TEXT("out3") / TEXT("kumaon_base.r16"))), TEXT("TR12 missing tiles stop the step before anything is written"), Err);
		FHtsGeoRef Odd = Geo;
		Odd.Lat0 = 70.0; Odd.Update();
		T.Expect(FHtsTerrainGen::Build(Dem, Dir / TEXT("out4"), Odd, 29, 30, 79, 80, Rep3, Err), TEXT("TR12 a frame far outside the tiles still gives a file (the edge heights continue), no crash"), Err);
		const FString BlockedOut = Dir / TEXT("blocked");
		FFileHelper::SaveStringToFile(TEXT("x"), *BlockedOut);                                // a file where the output folder should be
		T.Expect(!FHtsTerrainGen::Build(Dem, BlockedOut, Geo, 29, 30, 79, 80, Rep3, Err) && !Err.IsEmpty(), TEXT("TR12 an output folder that is a file is an error, not a crash"), Err);
	}
	// ---- Python's repr of a float, the one number writer of the files
	{
		auto Rep = [](double V) { TArray<char> B; HtsEnv::PutRepr(B, V); B.Add(0); return FString(UTF8_TO_TCHAR(B.GetData())); };
		T.Expect(Rep(29.0) == TEXT("29.0") && Rep(0.1) == TEXT("0.1") && Rep(-8128.0) == TEXT("-8128.0") && Rep(0.0001) == TEXT("0.0001") && Rep(5e-5) == TEXT("5e-05") && Rep(1e16) == TEXT("1e+16") && Rep(1e15) == TEXT("1000000000000000.0") && Rep(-0.0) == TEXT("-0.0") && Rep(123456789012345.6) == TEXT("123456789012345.6") && Rep(1.5e300) == TEXT("1.5e+300"), TEXT("TR14 the number writer prints floats like Python's repr: 29.0, 0.1, 0.0001, 5e-05, 1e+16, 1e15 in full, -0.0"));
	}
	// ---- the tile box of a region
	{
		const FString File = Dir / TEXT("regions.json");
		FFileHelper::SaveStringToFile(TEXT("{\"regions\":{\"uk\":{\"center\":[29.95,79.3],\"download_bbox\":[28.4,77.55,31.5,81.1]},\"bad\":{\"download_bbox\":[1,2,3]},\"text\":{\"download_bbox\":[\"a\",2,3,4]},\"flat\":{\"download_bbox\":[29.0,79.0,30.0,80.0]}}}"), *File);
		int32 La = 0, Lb = 0, Oa = 0, Ob = 0;
		FString Err;
		T.Expect(FHtsTerrainGen::LoadRegionBox(File, TEXT("uk"), La, Lb, Oa, Ob, Err) && La == 28 && Lb == 32 && Oa == 77 && Ob == 82, TEXT("TR13 the tile box of a region is its download box rounded outwards (28.4 .. 31.5 N -> 28..32)"), Err);
		T.Expect(FHtsTerrainGen::LoadRegionBox(File, TEXT("flat"), La, Lb, Oa, Ob, Err) && La == 29 && Lb == 30 && Oa == 79 && Ob == 80, TEXT("TR13 a box on whole degrees stays one tile"), Err);
		T.Expect(!FHtsTerrainGen::LoadRegionBox(File, TEXT("nope"), La, Lb, Oa, Ob, Err) && Err.Contains(TEXT("nope")), TEXT("TR13 an unknown region is named"), Err);
		T.Expect(!FHtsTerrainGen::LoadRegionBox(File, TEXT("bad"), La, Lb, Oa, Ob, Err) && Err.Contains(TEXT("download_bbox")), TEXT("TR13 a box with three numbers is refused"), Err);
		T.Expect(!FHtsTerrainGen::LoadRegionBox(File, TEXT("text"), La, Lb, Oa, Ob, Err), TEXT("TR13 a box with a text in it is refused, not a crash"), Err);
		FFileHelper::SaveStringToFile(TEXT("[1,2,3]"), *(Dir / TEXT("array.json")));
		T.Expect(!FHtsTerrainGen::LoadRegionBox(Dir / TEXT("array.json"), TEXT("uk"), La, Lb, Oa, Ob, Err), TEXT("TR13 a regions file that is a list is refused"), Err);
		T.Expect(!FHtsTerrainGen::LoadRegionBox(Dir / TEXT("missing.json"), TEXT("uk"), La, Lb, Oa, Ob, Err), TEXT("TR13 a missing regions file is an error"), Err);
	}
}
