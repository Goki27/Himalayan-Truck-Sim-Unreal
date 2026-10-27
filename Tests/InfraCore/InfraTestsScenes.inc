// Integration and break tests on synthetic maps (included at the end of the anonymous namespace of InfraTests.cpp).
// A Scene is a small map: roads, rail lines, toll nodes, station nodes, houses, a ground function. Run() reads it from files in a temp folder, with the real kit manifests of the project.

	// ================================================================================ a synthetic map
	struct SRoad { int64_t Uid; int Cls; double Width; bool Bridge; std::vector<std::array<double, 3>> Pts; };
	struct SStation { long long Id; std::string Name, Tag; double X, Y; };

	struct Scene
	{
		std::vector<SRoad> Roads;
		std::vector<std::array<double, 4>> Junctions;                 // x, y, z, r
		std::vector<std::vector<std::array<int64_t, 2>>> JArms;       // per junction: (road uid, side 0 = start / 1 = end)
		std::vector<std::array<double, 2>> Tolls;
		std::vector<SStation> Stations;
		std::vector<std::vector<std::array<double, 2>>> Rails;
		std::vector<std::array<double, 2>> Houses;
		std::function<double(double, double)> Ground = [](double, double) { return 100.0; };
		double Lat0 = 29.95, Lon0 = 79.3;
		std::string ExtraControls;                                   // raw JSON elements appended to the controls list (hostile rows)

		/** A straight road with a point about every 5 m, 30 cm above the ground (100 m). */
		void Line(int64_t Uid, int Cls, double Width, double X0, double Y0, double X1, double Y1, bool Bridge = false, double Z0 = 100.3, double Z1 = 100.3)
		{
			SRoad R{ Uid, Cls, Width, Bridge, {} };
			const double L = std::hypot(X1 - X0, Y1 - Y0);
			const int N = std::max(1, static_cast<int>(std::ceil(L / 5.0)));
			for (int I = 0; I <= N; ++I) { const double F = static_cast<double>(I) / N; R.Pts.push_back({ X0 + (X1 - X0) * F, Y0 + (Y1 - Y0) * F, Z0 + (Z1 - Z0) * F }); }
			Roads.push_back(std::move(R));
		}
		/** A circular arc (a bend): centre, radius, angles in degrees. */
		void Arc(int64_t Uid, int Cls, double Width, double Cx, double Cy, double Rad, double A0, double A1)
		{
			SRoad R{ Uid, Cls, Width, false, {} };
			const int N = std::max(2, static_cast<int>(std::fabs(A1 - A0) * Pi / 180.0 * Rad / 5.0));
			for (int I = 0; I <= N; ++I) { const double A = (A0 + (A1 - A0) * I / N) * Pi / 180.0; R.Pts.push_back({ Cx + Rad * std::cos(A), Cy + Rad * std::sin(A), 100.3 }); }
			Roads.push_back(std::move(R));
		}
		void LatLon(double X, double Y, double& Lat, double& Lon) const
		{
			const double MLat = 110574.0, MLon = 111320.0 * std::cos(Lat0 * (Pi / 180.0));
			Lat = Lat0 - Y * 19.0 / MLat; Lon = Lon0 + X * 19.0 / MLon;
		}
		void Junction(double X, double Y, std::vector<std::array<int64_t, 2>> Arms, double R = 5.0) { Junctions.push_back({ X, Y, 100.3, R }); JArms.push_back(std::move(Arms)); }
		std::string NetJson() const
		{
			std::string J = "{\"roads\": [";
			for (size_t I = 0; I < Roads.size(); ++I)
			{
				const SRoad& R = Roads[I];
				if (I) J += ", ";
				J += "{\"uid\": " + std::to_string(R.Uid) + ", \"cls\": " + std::to_string(R.Cls) + ", \"width\": " + D(R.Width) + ", \"bridge\": " + (R.Bridge ? "true" : "false") + ", \"tunnel\": false, \"ref\": \"" + (R.Cls == 0 ? "NH 9" : "") + "\", \"pts\": [";
				for (size_t K = 0; K < R.Pts.size(); ++K) { if (K) J += ", "; J += "[" + D(R.Pts[K][0]) + ", " + D(R.Pts[K][1]) + ", " + D(R.Pts[K][2]) + "]"; }
				J += "]}";
			}
			J += "], \"junctions\": [";
			for (size_t I = 0; I < Junctions.size(); ++I)
			{
				if (I) J += ", ";
				J += "{\"x\": " + D(Junctions[I][0]) + ", \"y\": " + D(Junctions[I][1]) + ", \"z\": " + D(Junctions[I][2]) + ", \"r\": " + D(Junctions[I][3]) + ", \"core_r\": " + D(Junctions[I][3]) + ", \"arms\": [";
				for (size_t K = 0; K < JArms[I].size(); ++K) { if (K) J += ", "; J += "[" + std::to_string(JArms[I][K][0]) + ", " + std::to_string(JArms[I][K][1]) + "]"; }
				J += "]}";
			}
			return J + "]}";
		}
		std::string ControlsJson() const
		{
			std::string J = "{\"controls\":[\n";
			for (size_t I = 0; I < Tolls.size(); ++I)
			{
				double Lat, Lon; LatLon(Tolls[I][0], Tolls[I][1], Lat, Lon);
				J += "{\"id\":" + std::to_string(1000 + I) + ",\"lat\":" + D(Lat, 7) + ",\"lon\":" + D(Lon, 7) + ",\"kind\":\"toll\",\"dir\":\"both\",\"ways\":[1]},\n";
			}
			J += "{\"id\":9,\"lat\":29.9,\"lon\":79.3,\"kind\":\"signals\",\"dir\":\"both\",\"ways\":[1]}";
			if (!ExtraControls.empty()) J += ",\n" + ExtraControls;
			return J + "\n]}";
		}
		std::string PoisJson() const
		{
			std::string J = "{\"version\": 0.6, \"elements\": [\n";
			for (size_t I = 0; I < Stations.size(); ++I)
			{
				double Lat, Lon; LatLon(Stations[I].X, Stations[I].Y, Lat, Lon);
				J += "{\"type\":\"node\",\"id\":" + std::to_string(Stations[I].Id) + ",\"lat\":" + D(Lat, 7) + ",\"lon\":" + D(Lon, 7) + ",\"tags\":{\"railway\":\"" + Stations[I].Tag + "\",\"name\":\"" + Stations[I].Name + "\"}},\n";
			}
			J += "{\"type\":\"node\",\"id\":5,\"lat\":29.9,\"lon\":79.3,\"tags\":{\"amenity\":\"bus_station\"}}";
			return J + "\n]}";
		}
		std::string RailJson() const
		{
			std::string J = "{\"elements\": [\n";
			for (size_t I = 0; I < Rails.size(); ++I)
			{
				if (I) J += ",\n";
				J += "{\"type\":\"way\",\"id\":" + std::to_string(500 + I) + ",\"tags\":{\"railway\":\"rail\"},\"geometry\":[";
				for (size_t K = 0; K < Rails[I].size(); ++K)
				{
					double Lat, Lon; LatLon(Rails[I][K][0], Rails[I][K][1], Lat, Lon);
					if (K) J += ",";
					J += "{\"lat\":" + D(Lat, 7) + ",\"lon\":" + D(Lon, 7) + "}";
				}
				J += "]}";
			}
			return J + "\n]}";
		}
		std::string VillagesJson() const
		{
			std::string J = "{\"SM_House\": [";
			for (size_t I = 0; I < Houses.size(); ++I) { if (I) J += ", "; J += "[" + D(Houses[I][0]) + ", " + D(Houses[I][1]) + ", 100.0, 0.0, 1.0, 1.0, 1.0]"; }
			return J + "]}";
		}
	};

	void Put(const std::string& Path, const std::string& Text)
	{
		fs::create_directories(fs::path(Path).parent_path());
		std::ofstream F(Path, std::ios::binary); F << Text;
	}

	struct Out
	{
		bool Ok = false;
		std::string Error, Dir;
		Result R;
		JValue Manifest, Instances;
		std::vector<std::string> Log;
		bool HaveManifest = false;
	};

	Options OptionsFor(const T& t, const Scene& S, const std::string& Name, bool Toll = true, bool Station = true)
	{
		const std::string Dir = t.Tmp + "/" + Name;
		fs::remove_all(Dir);
		fs::create_directories(Dir);
		Put(Dir + "/net.json", S.NetJson());
		Put(Dir + "/controls.json", S.ControlsJson());
		Put(Dir + "/pois.json", S.PoisJson());
		Put(Dir + "/rail.json", S.RailJson());
		Put(Dir + "/villages.json", S.VillagesJson());
		Options O;
		O.Region = "uttarakhand"; O.HaveCenter = true; O.Lat0 = S.Lat0; O.Lon0 = S.Lon0;
		O.NetFile = Dir + "/net.json"; O.GroundFn = S.Ground; O.OutDir = Dir + "/out";
		if (Toll) O.ControlsFile = Dir + "/controls.json";
		if (Station) { O.PoisFile = Dir + "/pois.json"; O.RailFile = Dir + "/rail.json"; }
		O.VillagesFile = Dir + "/villages.json";
		O.TollKitDir = t.Root + "/Data/Furniture/TollKit"; O.StationKitDir = t.Root + "/Data/Furniture/StationKit"; O.SignKitDir = t.Root + "/Data/Furniture/SignKit";
		O.OverridesFile = Dir + "/overrides.json";
		return O;
	}

	Out Go(const Options& O)
	{
		Out R;
		R.Dir = O.OutDir;
		R.Ok = HtsInfra::Run(O, R.R, [&](const std::string& L) { R.Log.push_back(L); });
		R.Error = R.R.Error;
		std::string Text, E;
		if (HtsSigns::ReadFile(O.OutDir + "/infra_manifest.json", Text) && HtsSigns::ParseJson(Text.data(), Text.size(), R.Manifest, E)) R.HaveManifest = true;
		if (HtsSigns::ReadFile(O.OutDir + "/infra_instances.json", Text)) HtsSigns::ParseJson(Text.data(), Text.size(), R.Instances, E);
		return R;
	}

	const JValue* Toll0(const Out& R) { const JValue* A = R.Manifest.Get("toll"); return (A && A->Size() > 0) ? &A->A[0] : nullptr; }
	size_t Count(const Out& R, const char* Mesh) { const JValue* M = R.Instances.Get(Mesh); return M ? M->Size() : 0; }
	bool CriticalClean(const Out& R) { return R.R.AuditCritical == 0; }
	std::string Unplaced(const Out& R) { std::string S; if (const JValue* U = R.Manifest.Get("unplaced")) for (const JValue& E : U->A) S += E.Str("kind") + ":" + E.Str("reason") + "; "; return S; }

	// ---------------------------------------------------------------- toll: the normal cases
	INFRA_TEST(integration_toll_straight_nh)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -1000, 0, 1000, 0);
		S.Tolls = { { 50, 3 }, { 52, -3 } };                                         // the two directions of one plaza
		const Out R = Go(OptionsFor(t, S, "toll_nh", true, false));
		t.Check(R.Ok, "the run succeeds", R.Error);
		t.Check(R.R.TollSites == 1 && R.R.TollPlaced == 1, "two nodes 6 m apart are one plaza, and it is placed", std::to_string(R.R.TollSites) + " " + std::to_string(R.R.TollPlaced) + " " + Unplaced(R));
		const JValue* P = Toll0(R);
		if (!P) { t.Check(false, "a plaza in the manifest"); return; }
		t.Check(P->Num("lanes", 0) == 2, "a 7 m road gets 2 booth lanes", D(P->Num("lanes", 0)));
		t.Check(std::fabs(P->Num("y", 99)) < 0.5 && std::fabs(P->Num("x", 0) - 50.0) < 120.0, "the plaza stands on the road close to the node", D(P->Num("x", 0)) + " " + D(P->Num("y", 0)));
		t.Check(std::fabs(P->Num("psi", 99)) < 0.5, "heading east = psi 0", D(P->Num("psi", 99)));
		t.Check(std::fabs(P->Num("z", 0) - 100.3) < 0.01, "plaza z = road z", D(P->Num("z", 0)));
		t.Check(Count(R, "SM_HTS_Toll_Island_Core_L12") == 3 && Count(R, "SM_HTS_Toll_Canopy_Span") == 2 && Count(R, "SM_HTS_Toll_Booth_Single") == 1, "3 islands, 2 canopy spans, 1 booth for 2 lanes");
		const JValue* Bz = P->Get("barriers");
		t.Check(Count(R, "SM_HTS_Toll_Boom_Arm_L4p4") == 0 && Bz && Bz->Size() == 2 && Count(R, "SM_HTS_Toll_LaneSign_ETC") == 2, "a boom arm in the manifest (the game spawns it, it moves) and a lane sign row per lane", Bz ? std::to_string(Bz->Size()) : "none");
		t.Check(Count(R, "SM_HTS_Toll_Booth_Single_Glass") == Count(R, "SM_HTS_Toll_Booth_Single") && Count(R, "SM_HTS_Toll_Booth_Single_Glass") == 1, "the glass of the booth is placed as its own mesh with the booth (Nanite draws no translucency)", std::to_string(Count(R, "SM_HTS_Toll_Booth_Single_Glass")));
		t.Check(CriticalClean(R), "no critical audit test failed", std::to_string(R.R.AuditCritical));
		t.Check(R.R.AuditFailed == 0, "no audit test failed at all", std::to_string(R.R.AuditFailed));
		t.Check(R.R.MissingMeshes.empty(), "every mesh has its FBX");
		const JValue* Pads = nullptr; std::string Tx, E; JValue Pd;
		if (HtsSigns::ReadFile(R.Dir + "/infra_pads.json", Tx) && HtsSigns::ParseJson(Tx.data(), Tx.size(), Pd, E)) Pads = &Pd;
		t.Check(Pads && Pads->Size() == 3, "three flat discs for the carve", Pads ? std::to_string(Pads->Size()) : "none");
		if (Pads && Pads->Size() == 3) t.Check(Near(Pads->A[0].Num("z", 0), 100.3, 0.01) && Pads->A[0].Num("r", 0) >= 6.0, "the discs are at road level and wide enough for the plaza", D(Pads->A[0].Num("r", 0)));
	}

	INFRA_TEST(integration_toll_heading_and_side)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		// a road that runs south-west to north-east in the game frame (x east, y south): heading is atan2(dy, dx); the booths of the lanes on the left of the driver lie on the left side
		Scene S; S.Line(1, 0, 7.0, -700, 700, 700, -700);
		S.Tolls = { { 0, 0 } };
		const Out R = Go(OptionsFor(t, S, "toll_diag", true, false));
		const JValue* P = Toll0(R);
		if (!P) { t.Check(false, "placed", Unplaced(R)); return; }
		t.Check(std::fabs(P->Num("psi", 0) + 45.0) < 0.5, "heading -45 deg (toward +x and -y)", D(P->Num("psi", 0)));
		// the lane path of the +x direction runs on the left of the driver: left of a heading toward north-east is north-west = (-1, -1) / sqrt 2 side
		const JValue* Lp = P->Get("lane_paths");
		t.Check(Lp && Lp->Size() == 2, "2 lane paths");
		if (Lp && Lp->Size() == 2)
		{
			const JValue& L0 = Lp->A[0];
			const JValue* Pts = L0.Get("pts");
			const double Dir = L0.Num("dir", 0);
			const size_t Mid = Pts->Size() / 2;
			const double Mx = Pts->V[Mid * 3], My = Pts->V[Mid * 3 + 1];
			const double Px = P->Num("x", 0), Py = P->Num("y", 0);
			const double Along = (Mx - Px) * std::cos(-Pi / 4) + (My - Py) * std::sin(-Pi / 4), Side = -(Mx - Px) * std::sin(-Pi / 4) + (My - Py) * std::cos(-Pi / 4);
			t.Check(std::fabs(Along) < 3.0, "the middle of a lane path is at the plaza centre along the road", D(Along));
			// lane 0 of 2 has its centre at kit y = -2.95 (right of the driver = world +side in the u frame)
			t.Check(Dir < 0 && std::fabs(std::fabs(Side) - 2.95) < 0.2, "lane 0 serves the opposite direction and lies 2.95 m off the centre line", D(Side) + " dir " + D(Dir));
		}
		t.Check(CriticalClean(R), "audit clean", std::to_string(R.R.AuditCritical));
	}

	INFRA_TEST(integration_toll_dual_road)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 14.0, -1500, 0, 1500, 0);
		S.Tolls = { { 0, 0 } };
		const Out R = Go(OptionsFor(t, S, "toll_dual", true, false));
		const JValue* P = Toll0(R);
		if (!P) { t.Check(false, "placed", Unplaced(R)); return; }
		t.Check(P->Num("lanes", 0) == 4, "14 m road: 4 lanes", D(P->Num("lanes", 0)));
		t.Check(Count(R, "SM_HTS_Toll_Booth_Double") == 1 && Count(R, "SM_HTS_Toll_Booth_Single") == 2, "a double booth at the cash lane, single booths elsewhere", std::to_string(Count(R, "SM_HTS_Toll_Booth_Double")) + " " + std::to_string(Count(R, "SM_HTS_Toll_Booth_Single")));
		t.Check(Count(R, "SM_HTS_Toll_LaneSign_Cash") == 1 && Count(R, "SM_HTS_Toll_LaneSign_ETC") == 2 && Count(R, "SM_HTS_Toll_LaneSign_All") == 1, "lane types: 2 electronic, 1 cash, 1 all");
		t.Check(R.R.AuditFailed == 0, "audit clean", std::to_string(R.R.AuditFailed));
	}

	INFRA_TEST(integration_two_plazas)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -3000, 0, 3000, 0);
		S.Tolls = { { -1500, 0 }, { 1500, 4 } };
		const Out R = Go(OptionsFor(t, S, "toll_two", true, false));
		t.Check(R.R.TollSites == 2 && R.R.TollPlaced == 2, "two far nodes are two plazas", Unplaced(R));
		t.Check(R.R.AuditFailed == 0, "audit clean", std::to_string(R.R.AuditFailed));
	}

	// ---------------------------------------------------------------- toll: break attempts
	// A node on a sharp bend (radius 70 m): no straight 130 m of road anywhere near, so the plaza is NOT placed and the run says why.
	INFRA_TEST(break_toll_on_a_bend)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Arc(1, 0, 7.0, 0, 0, 70.0, 0, 270);
		S.Tolls = { { 70, 0 } };
		const Out R = Go(OptionsFor(t, S, "toll_bend", true, false));
		t.Check(R.Ok && R.R.TollPlaced == 0 && R.R.TollUnplaced == 1, "not placed on a hairpin", Unplaced(R));
		t.Check(Unplaced(R).find("bend") != std::string::npos || Unplaced(R).find("straight") != std::string::npos || Unplaced(R).find("short") != std::string::npos, "the reason names the bend", Unplaced(R));
	}

	// A gentle curve (R = 1,000 m): straight enough for the booths (22 m either side), but 46 m back it has bent 1 m away from the straight kit line. The rumble strips and the speed hump
	// (found in the first Play at a plaza: strips floating beside the pavement on grass) are left out where they would not lie on the road; none may stand off the pavement.
	INFRA_TEST(break_toll_approach_furniture_on_a_curve)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene Straight; Straight.Line(1, 0, 7.0, -1000, 0, 1000, 0);
		Straight.Tolls = { { 0, 0 } };
		const Out Rs = Go(OptionsFor(t, Straight, "toll_curve_ref", true, false));
		const size_t Full = Count(Rs, "SM_HTS_Toll_RumbleStrip_W4p0") + Count(Rs, "SM_HTS_Toll_SpeedHump_W4p0");
		t.Check(Rs.R.TollPlaced == 1 && Full >= 4, "reference: on a straight road the strips and humps that fit the paved funnel are placed", std::to_string(Full));
		Scene S; S.Arc(1, 0, 7.0, 0, 1000, 1000.0, 258, 282);                       // the bottom of a circle around (0, 1000): the road passes (0, 0)
		S.Tolls = { { 0, 0 } };
		const Out R = Go(OptionsFor(t, S, "toll_curve", true, false));
		t.Check(R.Ok && R.R.TollPlaced == 1, "the plaza is placed on the gentle curve", Unplaced(R));
		size_t Kept = 0, Off = 0;
		const JValue* Pl = Toll0(R);
		const double Fl = Pl ? Pl->Num("funnel_len", 0) : 0.0;
		for (const char* Mesh : { "SM_HTS_Toll_RumbleStrip_W4p0", "SM_HTS_Toll_SpeedHump_W4p0" })
			if (const JValue* M = R.Instances.Get(Mesh))
				if (M->K == JValue::Kind::Mat)
					for (size_t I = 0; I < M->Size(); ++I)
					{
						++Kept;
						const double Xw = M->V[I * static_cast<size_t>(M->Stride)];
						const double Lat = std::fabs(std::hypot(Xw, M->V[I * static_cast<size_t>(M->Stride) + 1] - 1000.0) - 1000.0);   // distance from the road's own centre line
						if (std::fabs(Xw) > 18.0 + Fl && Lat + 2.0 > 3.5 + 0.35) ++Off;                                                   // beyond the paved funnel only the road is paved
					}
		t.Check(Off == 0, "no strip or hump stands beside the pavement", std::to_string(Off) + " of " + std::to_string(Kept));
		t.Check(Kept < Full, "some were left out where the road has bent away", std::to_string(Kept) + " of " + std::to_string(Full));
		t.Check(CriticalClean(R), "no critical audit test failed", std::to_string(R.R.AuditCritical));
	}

	// First Play with the real truck (2026-10-28): the height gate (8.4 m span, posts 4.0 m off its middle) stood on the centre line of the 14 m road, so its posts stood in the middle of both through lanes (lane centres 3.5 m off the centre line) and the truck stopped on the post after it left lane 2.
	INFRA_TEST(break_toll_height_gate_posts_stay_out_of_the_through_lanes)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 14.0, -1500, 0, 1500, 0);
		S.Tolls = { { 0, 0 } };
		const Out R = Go(OptionsFor(t, S, "toll_gate_posts", true, false));
		t.Check(R.Ok && R.R.TollPlaced == 1, "the plaza is placed on the 14 m road", Unplaced(R));
		const JValue* M = R.Instances.Get("SM_HTS_Toll_HeightGate_S8");
		size_t Gates = 0, Bad = 0;
		double Nearest = 99.0;
		if (M && M->K == JValue::Kind::Mat)
			for (size_t I = 0; I < M->Size(); ++I)
			{
				++Gates;
				const double Y = M->V[I * static_cast<size_t>(M->Stride) + 1];
				for (const double Post : { Y - 4.0, Y + 4.0 })
					for (const double Lane : { -3.5, 3.5 })
					{
						const double Gap = std::fabs(Post - Lane);
						Nearest = std::min(Nearest, Gap);
						if (Gap < 1.3 + 0.5) ++Bad;                                                    // a 2.6 m truck in the middle of its lane keeps 0.5 m from a post
					}
			}
		t.Check(Gates == 2, "a height gate for each direction", std::to_string(Gates));
		t.Check(Bad == 0, "no post of a height gate stands in a through lane (1.8 m from a lane centre at least)", std::to_string(Bad) + " posts too close, nearest " + D(Nearest) + " m");
	}

	// A road that climbs 6 per cent: steeper than a plaza may stand on.
	INFRA_TEST(break_toll_on_a_slope)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -1000, 0, 1000, 0, false, 100.3, 100.3 + 120.0);
		S.Ground = [](double X, double) { return 100.0 + (X + 1000.0) * 0.06; };
		S.Tolls = { { 0, 0 } };
		const Out R = Go(OptionsFor(t, S, "toll_slope", true, false));
		t.Check(R.R.TollPlaced == 0, "not placed on 6 per cent", Unplaced(R));
		t.Check(Unplaced(R).find("steep") != std::string::npos, "the reason says too steep", Unplaced(R));
	}

	// First Play with the real truck (2026-10-28): the plaza lies flat, the road under it climbs 2.2 per cent (inside the 2.5 per cent limit), so the slab stood 0.39 m above the road where the truck came on: a kerb the truck cannot climb.
	// A road under the aprons may differ from the level plaza by LipM (0.12 m) at most: 2.2 per cent is refused, 0.3 per cent (5 cm) is fine.
	INFRA_TEST(break_toll_kerb_at_the_aprons)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -1000, 0, 1000, 0, false, 100.3, 100.3 + 44.0);
		S.Ground = [](double X, double) { return 100.0 + (X + 1000.0) * 0.022; };
		S.Tolls = { { 0, 0 } };
		const Out R = Go(OptionsFor(t, S, "toll_kerb", true, false));
		t.Check(R.R.TollPlaced == 0, "not placed on a 2.2 per cent road: the slab would stand 0.39 m above the road at the entrance", Unplaced(R));
		t.Check(Unplaced(R).find("level under the aprons") != std::string::npos, "the reason says the road is not level under the aprons", Unplaced(R));
		Scene G; G.Line(1, 0, 7.0, -1000, 0, 1000, 0, false, 100.3, 100.3 + 6.0);
		G.Ground = [](double X, double) { return 100.0 + (X + 1000.0) * 0.003; };
		G.Tolls = { { 0, 0 } };
		const Out Rg = Go(OptionsFor(t, G, "toll_gentle", true, false));
		t.Check(Rg.R.TollPlaced == 1, "placed on a 0.3 per cent road (the kerb is 5 cm)", Unplaced(Rg));
	}

	// A toll node on a bridge: only the roads that are not bridges count, so nothing is near.
	INFRA_TEST(break_toll_on_a_bridge)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -1000, 0, 1000, 0, true);
		S.Tolls = { { 0, 0 } };
		const Out R = Go(OptionsFor(t, S, "toll_bridge", true, false));
		t.Check(R.R.TollPlaced == 0 && R.R.TollUnplaced == 1, "no plaza on a bridge", Unplaced(R));
	}

	INFRA_TEST(break_toll_far_from_any_road)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -1000, 0, 1000, 0);
		S.Tolls = { { 0, 500 } };
		const Out R = Go(OptionsFor(t, S, "toll_far", true, false));
		t.Check(R.R.TollPlaced == 0 && Unplaced(R).find("no road within") != std::string::npos, "a node 500 m from the road is not snapped", Unplaced(R));
	}

	// A road only 100 m long: shorter than the plaza and its funnel.
	INFRA_TEST(break_toll_road_too_short)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -30, 0, 30, 0);
		S.Tolls = { { 0, 0 } };
		const Out R = Go(OptionsFor(t, S, "toll_short", true, false));
		t.Check(R.R.TollPlaced == 0 && Unplaced(R).find("short") != std::string::npos, "60 m of road is no place for a plaza", Unplaced(R));
	}

	// A side road crosses at the node: the plaza slides along the road to a place where no other road is within 6 m of it (and still audits clean).
	INFRA_TEST(break_toll_slides_off_a_side_road)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -1500, 0, 1500, 0); S.Line(2, 3, 5.0, 0, -400, 0, 400);
		S.Tolls = { { 0, 0 } };
		const Out R = Go(OptionsFor(t, S, "toll_side", true, false));
		const JValue* P = Toll0(R);
		if (!P) { t.Check(false, "placed somewhere else", Unplaced(R)); return; }
		t.Check(std::fabs(P->Num("x", 0)) > 60.0, "the plaza (funnel 58 m + 6 m clear) is more than 60 m from the crossing", D(P->Num("x", 0)));
		t.Check(R.R.AuditFailed == 0, "audit clean", std::to_string(R.R.AuditFailed));
	}

	// Houses all along both sides of the road for 3 km: nowhere to stand.
	INFRA_TEST(break_toll_houses_everywhere)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -1500, 0, 1500, 0);
		for (double X = -1400; X <= 1400; X += 10.0) { S.Houses.push_back({ X, 9.0 }); S.Houses.push_back({ X, -9.0 }); }
		S.Tolls = { { 0, 0 } };
		const Out R = Go(OptionsFor(t, S, "toll_houses", true, false));
		t.Check(R.R.TollPlaced == 0 && Unplaced(R).find("houses") != std::string::npos, "no plaza among the houses", Unplaced(R));
	}

	// A hillside: the ground rises 0.8 m per metre sideways. The carve would have to cut 5 m: too much earthwork.
	INFRA_TEST(break_toll_on_a_steep_hillside)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -1500, 0, 1500, 0);
		S.Ground = [](double, double Y) { return 100.0 + 0.8 * Y; };
		S.Tolls = { { 0, 0 } };
		const Out R = Go(OptionsFor(t, S, "toll_hill", true, false));
		t.Check(R.R.TollPlaced == 0 && Unplaced(R).find("earthwork") != std::string::npos, "not placed on a steep hillside", Unplaced(R));
	}

	// Hostile controls: NaN, strings, huge numbers, missing fields, a node outside the landscape, a kind that is not toll. Every bad row is counted or skipped, nothing crashes, the good node still gets its plaza.
	INFRA_TEST(break_toll_hostile_controls)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -1500, 0, 1500, 0);
		S.Tolls = { { 0, 0 } };
		S.ExtraControls = "{\"id\":1,\"lat\":\"x\",\"lon\":79.3,\"kind\":\"toll\"},{\"id\":2,\"lat\":1e300,\"lon\":79.3,\"kind\":\"toll\"},{\"id\":3,\"kind\":\"toll\"},{\"id\":4,\"lat\":50.0,\"lon\":100.0,\"kind\":\"toll\"},"
			"{\"id\":-7,\"lat\":29.95,\"lon\":79.3,\"kind\":\"toll\",\"tags\":5},[1,2,3],\"x\",null,{\"kind\":\"toll\",\"lat\":null,\"lon\":null}";
		const Out R = Go(OptionsFor(t, S, "toll_hostile", true, false));
		t.Check(R.Ok, "the run survives hostile rows", R.Error);
		t.Check(R.R.TollPlaced >= 1, "the good node still gets its plaza", Unplaced(R));
	}

	INFRA_TEST(break_toll_controls_garbage)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -1500, 0, 1500, 0);
		Options O = OptionsFor(t, S, "toll_garbage", true, false);
		for (const char* Bad : { "", "[]", "{}", "{\"controls\": 5}", "{\"controls\": [", "not json at all", "{\"controls\": {\"a\": 1}}" })
		{
			Put(O.ControlsFile, Bad);
			Result Rs;
			const bool Ok = HtsInfra::Run(O, Rs, nullptr);
			t.Check(!Ok && !Rs.Error.empty(), std::string("controls file '") + Bad + "': an error with a reason", Rs.Error);
		}
		O.ControlsFile = O.OutDir + "/no_such_file.json";
		Result Rs;
		t.Check(!HtsInfra::Run(O, Rs, nullptr) && !Rs.Error.empty(), "a controls file that is not there", Rs.Error);
	}

	INFRA_TEST(break_toll_no_controls_is_no_plazas)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -1500, 0, 1500, 0);
		Options O = OptionsFor(t, S, "toll_none", true, false);
		O.ControlsFile.clear();
		const Out R = Go(O);
		t.Check(R.Ok && R.R.TollPlaced == 0 && R.R.Instances == 0, "no controls file: no plazas, no error", R.Error);
		Scene S2; S2.Line(1, 0, 7.0, -1500, 0, 1500, 0);
		const Out R2 = Go(OptionsFor(t, S2, "toll_nodes_zero", true, false));
		t.Check(R2.Ok && R2.R.TollSites == 0 && R2.R.Instances == 0, "a controls file without a toll node: nothing placed", R2.Error);
	}

	// 150 toll nodes along 30 km of road in clusters: the run finishes quickly, the audit is clean, spacing holds.
	INFRA_TEST(break_toll_many)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -7900, 0, 7900, 0);
		for (int I = 0; I < 150; ++I) S.Tolls.push_back({ -7500.0 + I * 100.0, (I % 3) * 2.0 });
		const auto T0 = std::chrono::steady_clock::now();
		const Out R = Go(OptionsFor(t, S, "toll_many", true, false));
		const double Sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();
		t.Check(R.Ok && R.R.TollPlaced > 40, "plazas placed", std::to_string(R.R.TollPlaced));
		t.Check(R.R.AuditFailed == 0, "audit clean (spacing, lanes, ground ...)", std::to_string(R.R.AuditFailed));
		t.Check(Sec < 60.0, "under a minute", D(Sec, 1));
	}

	// The same run twice gives the same bytes (no hash order, no clock in the data).
	INFRA_TEST(break_twice_identical)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -1500, 0, 1500, 0); S.Tolls = { { 0, 0 }, { 800, 3 } };
		S.Rails = { { { -600, 400 }, { 600, 400 } } }; S.Stations = { { 77, "Twin Halt", "halt", 20, 410 } };
		Options O1 = OptionsFor(t, S, "twice_a"), O2 = OptionsFor(t, S, "twice_b");
		const Out A = Go(O1), B = Go(O2);
		std::string Ia, Ib, Ma, Mb;
		HtsSigns::ReadFile(O1.OutDir + "/infra_instances.json", Ia); HtsSigns::ReadFile(O2.OutDir + "/infra_instances.json", Ib);
		HtsSigns::ReadFile(O1.OutDir + "/infra_pads.json", Ma); HtsSigns::ReadFile(O2.OutDir + "/infra_pads.json", Mb);
		t.Check(A.Ok && B.Ok && !Ia.empty() && Ia == Ib && Ma == Mb, "instances and pads are byte-identical", std::to_string(Ia.size()) + " " + std::to_string(Ib.size()));
	}

	INFRA_TEST(break_output_folder_blocked)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -1500, 0, 1500, 0); S.Tolls = { { 0, 0 } };
		Options O = OptionsFor(t, S, "blocked");
		Put(t.Tmp + "/blocked/a_file", "x");
		O.OutDir = t.Tmp + "/blocked/a_file";                                       // a FILE where the folder should be
		Result Rs;
		t.Check(!HtsInfra::Run(O, Rs, nullptr) && !Rs.Error.empty(), "an output folder that is a file", Rs.Error);
	}

	INFRA_TEST(break_missing_inputs)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -1500, 0, 1500, 0); S.Tolls = { { 0, 0 } };
		{ Options O = OptionsFor(t, S, "miss_net"); O.NetFile = O.OutDir + "/nothing.json"; Result Rs; t.Check(!HtsInfra::Run(O, Rs, nullptr) && !Rs.Error.empty(), "no network file", Rs.Error); }
		{ Options O = OptionsFor(t, S, "miss_kit"); O.TollKitDir = t.Tmp + "/no_kit"; Result Rs; t.Check(!HtsInfra::Run(O, Rs, nullptr) && Rs.Error.find("kit") != std::string::npos, "no toll kit", Rs.Error); }
		{ Options O = OptionsFor(t, S, "miss_ground"); O.GroundFn = nullptr; O.GroundFile = O.OutDir + "/nothing.r16"; Result Rs; t.Check(!HtsInfra::Run(O, Rs, nullptr) && !Rs.Error.empty(), "no ground file", Rs.Error); }
		{ Options O = OptionsFor(t, S, "miss_region"); O.HaveCenter = false; O.RegionsJson = t.Tmp + "/none.json"; Result Rs; t.Check(!HtsInfra::Run(O, Rs, nullptr) && !Rs.Error.empty(), "no region and no centre", Rs.Error); }
		{ Options O = OptionsFor(t, S, "miss_out"); O.OutDir.clear(); Result Rs; t.Check(!HtsInfra::Run(O, Rs, nullptr) && !Rs.Error.empty(), "no output folder", Rs.Error); }
		{ Options O = OptionsFor(t, S, "miss_villages"); O.VillagesFile = O.OutDir + "/none.json"; const Out R = Go(O); t.Check(R.Ok && R.R.TollPlaced == 1, "a missing villages file is not an error", R.Error); }
		{ Options O = OptionsFor(t, S, "bad_villages"); Put(O.VillagesFile, "{\"x\": [1,"); const Out R = Go(O); t.Check(R.Ok && R.R.TollPlaced == 1, "a broken villages file is a warning, not an error", R.Error); }
	}

	// ---------------------------------------------------------------- stations
	INFRA_TEST(integration_station_halt)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Rails = { { { -800, 0 }, { 800, 0 } } };
		S.Stations = { { 11, "Test Halt", "halt", 40, 6 } };
		const Out R = Go(OptionsFor(t, S, "st_halt", false, true));
		t.Check(R.Ok && R.R.StationsPlaced == 1, "the halt is placed", R.Error + " " + Unplaced(R));
		const JValue* A = R.Manifest.Get("stations");
		if (!A || A->Size() != 1) { t.Check(false, "one station in the manifest"); return; }
		const JValue& St = A->A[0];
		t.Check(St.Str("kind") == "halt" && St.Num("bays", 0) == 8, "a halt of 8 bays", St.Str("kind") + " " + D(St.Num("bays", 0)));
		t.Check(std::fabs(St.Num("y", 99)) < 0.5, "the track axis lies on the rail line", D(St.Num("y", 99)));
		const double Psi = St.Num("psi", 0);
		t.Check(std::fabs(Psi) < 0.5 || std::fabs(std::fabs(Psi) - 180.0) < 0.5, "the platform runs along the rail", D(Psi));
		t.Check(Count(R, "SM_HTS_Stn_Platform_Side_L6") == 8 && Count(R, "SM_HTS_Stn_Ticket_Hut_4p5x3") == 1 && Count(R, "SM_HTS_Stn_Track_Stub_L6") > 8, "8 platform bays, a ticket hut, track");
		t.Check(Count(R, "SM_HTS_Stn_Ticket_Hut_4p5x3_Glass") == 1, "the glass of the ticket hut is placed with it", std::to_string(Count(R, "SM_HTS_Stn_Ticket_Hut_4p5x3_Glass")));
		t.Check(Count(R, "SM_HTS_SignGlyphK_UC_T") >= 1 && Count(R, "SM_HTS_SignGlyphK_UC_H") >= 1, "the name board carries the letters of TEST HALT (sign kit glyphs)", std::to_string(Count(R, "SM_HTS_SignGlyphK_UC_T")));
		t.Check(CriticalClean(R) && R.R.AuditFailed == 0, "audit clean", std::to_string(R.R.AuditFailed) + " " + std::to_string(R.R.AuditCritical));
		t.Check(R.R.MissingMeshes.empty(), "every mesh has its FBX");
	}

	INFRA_TEST(integration_station_platform_side_and_mirror)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		// a road runs 12 m north of the rail line: the platform (solid footprint) must not take it. With the road on the +y side of the heading (south) the kit is mirrored or turned so the platform side is free.
		Scene S; S.Rails = { { { -800, 0 }, { 800, 0 } } }; S.Line(5, 3, 5.0, -800, -12, 800, -12);
		S.Stations = { { 11, "Side Halt", "halt", 40, 3 } };
		const Out R = Go(OptionsFor(t, S, "st_side", false, true));
		const JValue* A = R.Manifest.Get("stations");
		if (!A || A->Size() != 1) { t.Check(false, "placed", Unplaced(R)); return; }
		const JValue& St = A->A[0];
		t.Check(R.R.AuditFailed == 0, "the audit finds no road in the station", std::to_string(R.R.AuditFailed));
		// the platform side is +y of the kit; the world side of the platform must be the south (y > 0) because the road lies in the north
		const double Psi = St.Num("psi", 0) * Pi / 180.0;
		const bool Mir = St.Flag("mirror");
		const double WorldPlatformSide = (Mir ? 1.0 : -1.0) * std::cos(Psi);                // world y of the kit +y direction: (-sin(psi)... see HtsInfraInternal.h: y_u = -y_kit
		t.Check(WorldPlatformSide > 0.0, "the platform stands on the south side, away from the road", D(WorldPlatformSide) + " psi " + D(St.Num("psi", 0)) + (Mir ? " mirrored" : ""));
	}

	INFRA_TEST(integration_station_terminus_at_the_end_of_the_line)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Rails = { { { -900, 0 }, { 300, 0 } } };                           // the line ends at x = 300
		S.Stations = { { 21, "Endpoint", "station", 200, 4 } };
		Options O = OptionsFor(t, S, "st_term");
		Put(O.OverridesFile, "{\"stations\": {\"Endpoint\": {\"kind\": \"terminus\"}}}");
		const Out R = Go(O);
		const JValue* A = R.Manifest.Get("stations");
		if (!A || A->Size() != 1) { t.Check(false, "placed", Unplaced(R)); return; }
		const JValue& St = A->A[0];
		t.Check(St.Str("kind") == "terminus" && St.Num("bays", 0) == 18, "an 18 bay terminus", St.Str("kind") + " " + D(St.Num("bays", 0)));
		t.Check(std::fabs(St.Num("psi", 99)) < 0.5, "the kit looks toward the dead end (+x)", D(St.Num("psi", 99)));
		// the buffer stop of track 0 is at the end of the rail line: world x of the first buffer stop row near 300
		const JValue* Bs = R.Instances.Get("SM_HTS_Stn_Track_Buffer_Stop");
		t.Check(Bs && Bs->Size() == 3, "three buffer stops");
		if (Bs && Bs->Size() == 3 && Bs->K == JValue::Kind::Mat)
		{
			double Mn = 1e9, Mx = -1e9;
			for (size_t I = 0; I < 3; ++I) { Mn = std::min(Mn, Bs->V[I * 7]); Mx = std::max(Mx, Bs->V[I * 7]); }
			t.Check(std::fabs(Mn - 300.0) < 6.0 && std::fabs(Mx - 300.0) < 6.0, "the buffer stops stand at the end of the rail line", D(Mn) + " " + D(Mx));
		}
		t.Check(R.R.AuditFailed == 0, "audit clean", std::to_string(R.R.AuditFailed));
	}

	// A medium station in a town: roads on both sides of the line leave no room for the building, so the smaller recipe (halt) is used instead of no station (found on the real map: Haldwani, Rudrapur, Lalkuan, Kathgodam).
	INFRA_TEST(integration_station_falls_back_to_a_smaller_kind)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Rails = { { { -600, 0 }, { 600, 0 } } };
		S.Line(5, 3, 6.0, -600, 22, 600, 22); S.Line(6, 3, 6.0, -600, -22, 600, -22);
		S.Stations = { { 31, "Big Town", "station", 0, 4 } };
		Options O = OptionsFor(t, S, "st_fall");
		Put(O.OverridesFile, "{\"stations\": {\"Big Town\": {\"kind\": \"medium\"}}}");
		const Out R = Go(O);
		const JValue* A = R.Manifest.Get("stations");
		if (!A || A->Size() != 1) { t.Check(false, "placed with a smaller kind", Unplaced(R)); return; }
		t.Check(A->A[0].Str("kind") == "halt", "the halt recipe was used", A->A[0].Str("kind"));
		t.Check(R.R.AuditFailed == 0, "audit clean", std::to_string(R.R.AuditFailed));
	}

	INFRA_TEST(integration_station_kinds)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S;
		S.Rails = { { { -900, 0 }, { 900, 0 } }, { { -900, 400 }, { 900, 400 } }, { { -900, 800 }, { 900, 800 } } };
		S.Stations = { { 1, "Alpha Junction", "station", 0, 5 }, { 2, "Beta", "halt", 0, 405 }, { 3, "Gamma", "station", 0, 805 } };
		Options O = OptionsFor(t, S, "st_kinds");
		Put(O.OverridesFile, "{\"stations\": {\"Gamma\": {\"kind\": \"terminus\"}}}");
		const Out R = Go(O);
		const JValue* A = R.Manifest.Get("stations");
		t.Check(A && A->Size() == 3, "three stations", Unplaced(R));
		if (A && A->Size() == 3)
		{
			std::map<std::string, std::string> K;
			for (const JValue& E : A->A) K[E.Str("name")] = E.Str("kind");
			t.Check(K["Alpha Junction"] == "medium", "a name with Junction is a medium station", K["Alpha Junction"]);
			t.Check(K["Beta"] == "halt", "a halt tag is a halt", K["Beta"]);
			t.Check(K["Gamma"] == "terminus", "the override makes a terminus", K["Gamma"]);
		}
		t.Check(Count(R, "SM_HTS_Stn_Fob_Deck_L6") == 1 && Count(R, "SM_HTS_Stn_Building_Terminus") == 1 && Count(R, "SM_HTS_Stn_Building_Medium") == 1, "one overbridge, one terminus building, one medium building");
	}

	// Rail line more than 160 m from the station node, no rail file, a rail file full of garbage: every station is reported as not placed, with the reason.
	INFRA_TEST(break_station_without_rail)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Rails = { { { -800, 500 }, { 800, 500 } } }; S.Stations = { { 11, "Far Halt", "halt", 0, 0 } };
		const Out R = Go(OptionsFor(t, S, "st_far"));
		t.Check(R.R.StationsPlaced == 0 && Unplaced(R).find("no rail line within") != std::string::npos, "a rail line 500 m away is not the station's", Unplaced(R));
		Options O = OptionsFor(t, S, "st_norail"); O.RailFile.clear();
		const Out R2 = Go(O);
		t.Check(R2.Ok && R2.R.StationsPlaced == 0 && Unplaced(R2).find("no railway lines") != std::string::npos, "no rail file: not placed, reason given", Unplaced(R2));
		for (const char* Bad : { "", "[]", "{\"elements\": 7}", "{\"elements\": [{\"geometry\": 5}, {\"geometry\": [{\"lat\": 1}]}, 3, \"x\"]}", "{\"elements\": [" })
		{
			Options O3 = OptionsFor(t, S, "st_badrail"); Put(O3.RailFile, Bad);
			const Out R3 = Go(O3);
			t.Check(R3.R.StationsPlaced == 0, std::string("rail file '") + Bad + "': nothing placed, no crash", R3.Error);
		}
	}

	// A rail line that zigzags: no straight 100 m for a platform.
	INFRA_TEST(break_station_on_a_bend)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S;
		std::vector<std::array<double, 2>> Zig;
		for (int I = 0; I < 60; ++I) Zig.push_back({ -300.0 + I * 10.0, (I % 2) * 8.0 });
		S.Rails = { Zig }; S.Stations = { { 11, "Zig Halt", "halt", 0, 4 } };
		const Out R = Go(OptionsFor(t, S, "st_zig"));
		t.Check(R.R.StationsPlaced == 0 && Unplaced(R).find("straight") != std::string::npos, "no platform on a zigzag", Unplaced(R) + " placed " + std::to_string(R.R.StationsPlaced) + " " + (R.Manifest.Get("stations") && R.Manifest.Get("stations")->Size() ? "psi " + D(R.Manifest.Get("stations")->A[0].Num("psi", 0)) + " x " + D(R.Manifest.Get("stations")->A[0].Num("x", 0)) + " y " + D(R.Manifest.Get("stations")->A[0].Num("y", 0)) : std::string()));
	}

	// A river (a lake polygon is not needed: the houses and roads cover it): houses in the footprint on both sides of the line for 1.4 km.
	INFRA_TEST(break_station_houses_everywhere)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Rails = { { { -800, 0 }, { 800, 0 } } }; S.Stations = { { 11, "Town Halt", "halt", 0, 4 } };
		for (double X = -750; X <= 750; X += 6.0) for (double Y = -12.0; Y <= 20.0; Y += 6.0) S.Houses.push_back({ X, Y });
		const Out R = Go(OptionsFor(t, S, "st_houses"));
		t.Check(R.R.StationsPlaced == 0 && Unplaced(R).find("houses") != std::string::npos, "no station in a town of houses", Unplaced(R));
	}

	// A road across the line at the node: the station slides along the line past the road.
	INFRA_TEST(break_station_slides_off_a_road)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Rails = { { { -1200, 0 }, { 1200, 0 } } }; S.Line(5, 3, 6.0, 0, -300, 0, 300); S.Stations = { { 11, "Cross Halt", "halt", 0, 4 } };
		const Out R = Go(OptionsFor(t, S, "st_cross"));
		const JValue* A = R.Manifest.Get("stations");
		if (!A || A->Size() != 1) { t.Check(false, "placed", Unplaced(R)); return; }
		t.Check(std::fabs(A->A[0].Num("x", 0)) > 30.0, "the station is away from the road", D(A->A[0].Num("x", 0)));
		t.Check(R.R.AuditFailed == 0, "audit clean", std::to_string(R.R.AuditFailed));
	}

	// The only rail that is long enough lies beyond the edge of the landscape (|y| > 8128): the station is not placed there (found on the real map: pieces at y = 8205).
	INFRA_TEST(break_station_beyond_the_landscape_edge)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Rails = { { { 0, 8100 }, { 0, 8200 }, { 0, 8290 } } }; S.Stations = { { 11, "Edge Halt", "halt", 0, 7975 } };
		const Out R = Go(OptionsFor(t, S, "st_edge"));
		t.Check(R.R.StationsPlaced == 0 && !Unplaced(R).empty(), "no station outside the landscape, and the reason is listed", Unplaced(R));
		t.Check(R.R.AuditFailed == 0, "audit clean", std::to_string(R.R.AuditFailed));
	}

	// OSM cuts a track into many ways: a platform that lies across the join of two ways must still be placed (found on the real map: Kathgodam, "rail line too short"). A third way at the join (a switch) is not merged.
	INFRA_TEST(integration_station_across_two_rail_ways)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; for (int I = -20; I < 20; ++I) S.Rails.push_back({ { I * 10.0, 0 }, { I * 10.0 + 10.0, 0 } });   // forty ways of 10 m: no way alone holds a platform
		S.Stations = { { 11, "Joined Halt", "halt", 0, 4 } };
		const Out R = Go(OptionsFor(t, S, "st_join"));
		t.Check(R.R.StationsPlaced == 1, "placed over the join of two ways", Unplaced(R));
		t.Check(R.R.AuditFailed == 0, "audit clean", std::to_string(R.R.AuditFailed));
	}

	INFRA_TEST(break_station_at_a_switch_is_not_joined)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		// three ways meet at (0,0): the main line is NOT merged through the switch, so a platform across it does not exist; one slides off along a way
		Scene S; S.Rails = { { { -300, 0 }, { 0, 0 } }, { { 0, 0 }, { 300, 0 } }, { { 0, 0 }, { 300, 40 } } }; S.Stations = { { 11, "Switch Halt", "halt", 0, 4 } };
		const Out R = Go(OptionsFor(t, S, "st_switch"));
		const JValue* A = R.Manifest.Get("stations");
		if (A && A->Size() == 1) t.Check(std::fabs(A->A[0].Num("x", 0)) > 10.0, "not placed across the switch", D(A->A[0].Num("x", 0)));
		t.Check(R.R.AuditFailed == 0, "audit clean", std::to_string(R.R.AuditFailed));
	}

	// Two nodes of one station (station + halt tag 150 m apart): one station. A node at the border of the map and one far outside: ignored.
	INFRA_TEST(break_station_duplicates_and_border)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Rails = { { { -800, 0 }, { 800, 0 } } };
		S.Stations = { { 11, "Same Place", "station", 0, 4 }, { 12, "Same Place Halt", "halt", 150, 4 }, { 13, "Edge", "halt", 8100, 0 }, { 14, "Outside", "halt", 9000, 0 } };
		const Out R = Go(OptionsFor(t, S, "st_dups"));
		t.Check(R.R.StationNodes == 1, "one station for the two nodes; the nodes at and beyond the border are dropped", std::to_string(R.R.StationNodes));
	}

	INFRA_TEST(break_station_unknown_kind)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Rails = { { { -800, 0 }, { 800, 0 } } }; S.Stations = { { 11, "Odd", "station", 0, 4 } };
		Options O = OptionsFor(t, S, "st_odd");
		Put(O.OverridesFile, "{\"stations\": {\"Odd\": {\"kind\": \"airport\"}}}");
		const Out R = Go(O);
		t.Check(R.Ok && R.R.StationsPlaced == 0 && Unplaced(R).find("unknown station kind") != std::string::npos, "an override with a kind the kit does not have", Unplaced(R));
		Put(O.OverridesFile, "{\"stations\": 5, \"skip_stations\": \"x\", \"skip_tolls\": {}}");
		const Out R2 = Go(O);
		t.Check(R2.Ok && R2.R.StationsPlaced == 1, "an overrides file of the wrong types is ignored, not fatal", R2.Error);
		Put(O.OverridesFile, "{\"skip_stations\": [\"Odd\"]}");
		const Out R3 = Go(O);
		t.Check(R3.Ok && R3.R.StationNodes == 0, "skip_stations drops the station", R3.Error);
	}

	// Ground with a 15 m cliff through the station site: no level place along the whole line.
	INFRA_TEST(break_station_on_a_cliff)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Rails = { { { -800, 0 }, { 800, 0 } } }; S.Stations = { { 11, "Cliff", "halt", 0, 4 } };
		S.Ground = [](double, double Y) { return std::fabs(Y) < 4.0 ? 100.0 : 130.0; };            // a trench: the walls rise 30 m on both sides
		const Out R = Go(OptionsFor(t, S, "st_cliff"));
		t.Check(R.R.StationsPlaced == 0 && (Unplaced(R).find("earthwork") != std::string::npos || Unplaced(R).find("step") != std::string::npos), "no station on a cliff", Unplaced(R));
	}

	// The audit finds a damaged manifest: a plaza moved 40 m off its road, a station turned 30 degrees: IN01, IN11 fail. (The audit is independent of the planner.)
	INFRA_TEST(break_audit_finds_damage)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -1500, 0, 1500, 0); S.Tolls = { { 0, 0 } };
		S.Rails = { { { -800, 400 }, { 800, 400 } } }; S.Stations = { { 11, "Damage Halt", "halt", 0, 404 } };
		const Options O = OptionsFor(t, S, "audit_dmg");
		const Out R = Go(O);
		t.Check(R.Ok && R.R.AuditFailed == 0, "the undamaged run audits clean", std::to_string(R.R.AuditFailed));
		std::string Text;
		HtsSigns::ReadFile(O.OutDir + "/infra_manifest.json", Text);
		// move the plaza: replace its "y": value
		JValue M; std::string E;
		HtsSigns::ParseJson(Text.data(), Text.size(), M, E);
		for (auto& Kv : M.O) if (Kv.first == "toll") for (JValue& P : Kv.second.A) for (auto& F : P.O) if (F.first == "y") F.second = JValue::Dbl(40.0);
		for (auto& Kv : M.O) if (Kv.first == "stations") for (JValue& P : Kv.second.A) for (auto& F : P.O) if (F.first == "psi") F.second = JValue::Dbl(30.0);
		std::string Bad; HtsSigns::Serialize(M, Bad, false);
		Put(O.OutDir + "/damaged.json", Bad);
		HtsSigns::AuditReport Rep;
		t.Check(HtsInfra::Audit(O, O.OutDir + "/damaged.json", Rep, nullptr), "the audit runs on the damaged manifest");
		std::set<std::string> Failed; for (const auto& T2 : Rep.Tests) if (!T2.Pass) Failed.insert(T2.Id);
		t.Check(Failed.count("IN01") == 1, "IN01 finds the plaza off its road");
		t.Check(Failed.count("IN11") == 1, "IN11 finds the station turned off the rail");
	}

	INFRA_TEST(unit_cluster_tolls)
	{
		std::vector<TollNode> N;
		for (int I = 0; I < 5; ++I) N.push_back({ 100 + I, I * 30.0, 0.0, "" });           // a chain of 30 m steps: single linkage joins all five
		N.push_back({ 7, 500.0, 0.0, "Far" });
		const std::vector<TollSite> S = ClusterTolls(N, 40.0);
		t.Check(S.size() == 2, "a chain of nodes 30 m apart and one far node: 2 sites", std::to_string(S.size()));
		if (S.size() == 2)
		{
			const TollSite& Ch = S[0].Ids.size() == 5 ? S[0] : S[1];
			const TollSite& Fr = S[0].Ids.size() == 5 ? S[1] : S[0];
			t.Check(Ch.Ids.size() == 5 && Near(Ch.X, 60.0, 1e-9) && Fr.Ids.size() == 1, "the chain is one site at its centre", D(Ch.X));
		}
		t.Check(ClusterTolls({}, 40.0).empty(), "no nodes, no sites");
		std::vector<TollNode> Same = { { 1, 5, 5, "" }, { 2, 5, 5, "" } };
		t.Check(ClusterTolls(Same, 40.0).size() == 1, "two nodes on the same spot are one site");
		t.Check(ClusterTolls(Same, 0.0).size() == 2, "a cluster radius of 0 joins nothing");
	}

	// A road of 90 m: the full plaza (funnel 40 m) and the 24 m / 12 m funnels do not fit, the compact one without funnel does.
	INFRA_TEST(integration_toll_compact_on_a_short_road)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -45, 0, 45, 0);
		S.Tolls = { { 0, 0 } };
		const Out R = Go(OptionsFor(t, S, "toll_compact", true, false));
		const JValue* P = Toll0(R);
		if (!P) { t.Check(false, "placed", Unplaced(R)); return; }
		t.Check(Near(P->Num("funnel_len", -1), 0.0), "the funnel is left out", D(P->Num("funnel_len", -1)));
		t.Check(Count(R, "SM_HTS_Toll_Apron_Wedge_L10") == 0 && Count(R, "SM_HTS_Toll_Canopy_Span") == 2, "no wedge, the canopy and booths are there", std::to_string(Count(R, "SM_HTS_Toll_Apron_Wedge_L10")));
		t.Check(R.R.AuditFailed == 0, "audit clean", std::to_string(R.R.AuditFailed));
		const JValue* Lp = P->Get("lane_paths");
		if (Lp && Lp->Size() == 2)
		{
			const JValue* Pts = Lp->A[0].Get("pts");
			bool Finite = Pts != nullptr; if (Pts) for (const double V : Pts->V) Finite = Finite && std::isfinite(V);
			t.Check(Finite && Pts->Size() >= 6, "the lane paths are finite and have points", Pts ? std::to_string(Pts->Size()) : "none");
		}
	}

	// Options with a value no stage can work with (a step of 0 would loop for ever, a NaN compares false with everything): refused up front with the name of the option.
	INFRA_TEST(break_options_invalid)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -1500, 0, 1500, 0); S.Tolls = { { 0, 0 } };
		const Options Good = OptionsFor(t, S, "opt_bad");
		struct Case { const char* Name; std::function<void(Options&)> Set; };
		const double Nan = std::nan("");
		const Case Cases[] = { { "StepM", [](Options& O) { O.StepM = 0.0; } }, { "StepM", [&](Options& O) { O.StepM = Nan; } }, { "SearchM", [](Options& O) { O.SearchM = -5.0; } }, { "SearchM", [](Options& O) { O.SearchM = 1e9; } },
			{ "SnapM", [](Options& O) { O.SnapM = 1e9; } }, { "MaxLanes", [](Options& O) { O.MaxLanes = 0; } }, { "MinLaneM", [](Options& O) { O.MinLaneM = 0.0; } }, { "MaxGrade", [&](Options& O) { O.MaxGrade = Nan; } },
			{ "MaxBendDeg", [](Options& O) { O.MaxBendDeg = -1.0; } }, { "PlanarM", [](Options& O) { O.PlanarM = 0.0; } }, { "StationSnapM", [](Options& O) { O.StationSnapM = 0.0; } } };
		for (const Case& C : Cases)
		{
			Options O = Good; C.Set(O);
			Result Rs;
			const bool Ok = HtsInfra::Run(O, Rs, nullptr);
			t.Check(!Ok && Rs.Error.find(C.Name) != std::string::npos, std::string("option ") + C.Name + " out of range is refused by name", Rs.Error);
		}
		Result Rs;
		t.Check(HtsInfra::Run(Good, Rs, nullptr) && Rs.TollPlaced == 1, "the default options are fine", Rs.Error);
	}

	// A ground that returns NaN: a comparison with NaN is false, so "earthwork too big" would never fire. The plaza and the station are refused instead of placed on garbage.
	INFRA_TEST(break_ground_nan)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -1500, 0, 1500, 0); S.Tolls = { { 0, 0 } };
		S.Rails = { { { -800, 400 }, { 800, 400 } } }; S.Stations = { { 11, "Nan Halt", "halt", 0, 404 } };
		S.Ground = [](double, double) { return std::nan(""); };
		const Out R = Go(OptionsFor(t, S, "ground_nan"));
		t.Check(R.Ok && R.R.TollPlaced == 0 && R.R.StationsPlaced == 0, "nothing is placed on a ground of NaN", Unplaced(R));
		t.Check(Unplaced(R).find("ground not finite") != std::string::npos, "the reason says so", Unplaced(R));
	}

	// Three runs at once on the same map (the editor and a script, or two scripts): no shared state, identical results.
	INFRA_TEST(break_three_at_once)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -3000, 0, 3000, 0); S.Tolls = { { -1000, 0 }, { 1000, 3 } };
		S.Rails = { { { -800, 400 }, { 800, 400 } } }; S.Stations = { { 11, "Par Halt", "halt", 0, 404 } };
		Options O[3] = { OptionsFor(t, S, "par_a"), OptionsFor(t, S, "par_b"), OptionsFor(t, S, "par_c") };
		Result Rs[3]; bool Ok[3] = { false, false, false };
		std::vector<std::thread> Threads;
		for (int I = 0; I < 3; ++I) Threads.emplace_back([&, I]() { Ok[I] = HtsInfra::Run(O[I], Rs[I], nullptr); });
		for (std::thread& Th : Threads) Th.join();
		std::string A, B, C;
		HtsSigns::ReadFile(O[0].OutDir + "/infra_instances.json", A); HtsSigns::ReadFile(O[1].OutDir + "/infra_instances.json", B); HtsSigns::ReadFile(O[2].OutDir + "/infra_instances.json", C);
		t.Check(Ok[0] && Ok[1] && Ok[2] && !A.empty() && A == B && B == C, "three simultaneous runs write the same bytes", std::to_string(A.size()) + " " + std::to_string(B.size()) + " " + std::to_string(C.size()));
	}

	// An output folder with letters outside ASCII (Hindi, umlauts): the files are written and found.
	INFRA_TEST(break_utf8_output_folder)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -1500, 0, 1500, 0); S.Tolls = { { 0, 0 } };
		Options O = OptionsFor(t, S, "utf8");
		O.OutDir = t.Tmp + "/utf8/ü_ऑउट_out";
		const Out R = Go(O);
		std::error_code Ec;
		t.Check(R.Ok && R.R.TollPlaced == 1 && fs::exists(HtsSigns::Path8(O.OutDir + "/infra_manifest.json"), Ec), "the manifest is written into a folder with a Hindi name", R.Error);
	}

	// Roads with no point, one point, two identical points, next to a normal road: skipped, the normal road still gets its plaza.
	INFRA_TEST(break_degenerate_roads)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S; S.Line(1, 0, 7.0, -1500, 0, 1500, 0);
		S.Roads.push_back({ 2, 3, 5.0, false, {} }); S.Roads.push_back({ 3, 3, 5.0, false, { { 5, 5, 100.0 } } }); S.Roads.push_back({ 4, 3, 5.0, false, { { 9, 9, 100.0 }, { 9, 9, 100.0 } } });
		S.Roads.push_back({ 5, 3, 0.0, false, { { -50, 40, 100.0 }, { 50, 40, 100.0 } } });                       // width 0
		S.Tolls = { { 0, 0 } };
		const Out R = Go(OptionsFor(t, S, "degenerate", true, false));
		t.Check(R.Ok && R.R.TollPlaced == 1, "the plaza is placed in spite of the broken roads", R.Error + " " + Unplaced(R));
	}

	// 60 stations on 20 rail lines: finishes quickly, spacing and audit hold.
	INFRA_TEST(break_stations_many)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S;
		for (int L = 0; L < 20; ++L)
		{
			const double Y = -4000.0 + L * 400.0;
			S.Rails.push_back({ { -2500, Y }, { 2500, Y } });
			for (int K = 0; K < 3; ++K) S.Stations.push_back({ 1000 + L * 10 + K, "Many " + std::to_string(L) + "-" + std::to_string(K), "halt", -1500.0 + K * 1500.0, Y + 6.0 });
		}
		const auto T0 = std::chrono::steady_clock::now();
		const Out R = Go(OptionsFor(t, S, "st_many", false, true));
		const double Sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - T0).count();
		t.Check(R.Ok && R.R.StationsPlaced == 60, "all 60 stations are placed", std::to_string(R.R.StationsPlaced) + " " + Unplaced(R).substr(0, 200));
		t.Check(R.R.AuditFailed == 0, "audit clean", std::to_string(R.R.AuditFailed));
		t.Check(Sec < 60.0, "under a minute", D(Sec, 1));
	}

	// The bend rule on its own (the straightness rule is switched off by a wide MaxDev): a 20 degree kink in the middle of 6 km of road. Mutation check: with the bend rule removed from the stage this test fails.
	INFRA_TEST(break_toll_bend_rule_alone)
	{
		if (!GetKits(t).Ok) { t.Check(false, "kits"); return; }
		Scene S;
		const double K = 20.0 * Pi / 180.0;
		S.Line(1, 0, 7.0, -3000, 0, 0, 0); S.Line(2, 0, 7.0, 0, 0, 3000 * std::cos(K), 3000 * std::sin(K));
		S.Junction(0, 0, { { 1, 1 }, { 2, 0 } }, 2.0);
		S.Tolls = { { 0, 0 } };
		Options O = OptionsFor(t, S, "bend_alone", true, false);
		O.MaxDevM = 20.0; O.SearchM = 10.0;                                          // only places within 15 m of the kink: it is inside even the shortest corridor (22 m)
		const Out R = Go(O);
		{ std::string Lg; for (const std::string& L : R.Log) Lg += L + " | "; t.Check(R.R.TollPlaced == 0 && Unplaced(R).find("bend") != std::string::npos, "a kink of 20 degrees is refused by the bend rule", Unplaced(R) + " LOG " + Lg + " placed " + std::to_string(R.R.TollPlaced) + (Toll0(R) ? " x " + D(Toll0(R)->Num("x", 0)) + " y " + D(Toll0(R)->Num("y", 0)) + " fl " + D(Toll0(R)->Num("funnel_len", -1)) : std::string())); }
		Options O2 = OptionsFor(t, S, "bend_alone2", true, false);
		O2.MaxDevM = 20.0; O2.MaxBendDeg = 40.0; O2.SearchM = 10.0;
		const Out R2 = Go(O2);
		t.Check(R2.R.TollPlaced == 1, "the same road with a bend limit of 40 degrees takes a plaza", Unplaced(R2));
	}
