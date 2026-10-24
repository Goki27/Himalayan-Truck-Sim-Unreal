#include "HtsDriver.h"

namespace Hts
{
	const char* ToString(DriverState State)
	{
		static const char* const Names[] = { "Cruise", "Follow", "Overtake", "Squeeze", "YieldToSpot", "YieldWait", "Reverse", "HoldPriority", "WaitAtBend", "Crashed" };
		const size_t I = static_cast<size_t>(State);
		return I < sizeof(Names) / sizeof(Names[0]) ? Names[I] : "?";
	}

	// ---- polygons (body to body gaps) ---------------------------------------------------------------------------------------------------

	namespace
	{
		double Cross3(const Vec2& O, const Vec2& A, const Vec2& B) { return (A.X - O.X) * (B.Y - O.Y) - (A.Y - O.Y) * (B.X - O.X); }

		double SegDist(const Vec2& P, const Vec2& A, const Vec2& B)
		{
			const Vec2 Ab = B - A;
			const double T = Clamp01((P - A).Dot(Ab) / Max(Ab.LengthSq(), 1e-6));
			return (A + Ab * T - P).Length();
		}

		bool SegCross(const Vec2& P1, const Vec2& P2, const Vec2& Q1, const Vec2& Q2)
		{
			const double D1 = Cross3(Q1, Q2, P1), D2 = Cross3(Q1, Q2, P2), D3 = Cross3(P1, P2, Q1), D4 = Cross3(P1, P2, Q2);
			return ((D1 > 0.0) != (D2 > 0.0)) && ((D3 > 0.0) != (D4 > 0.0));
		}

		bool InPoly(const Vec2& P, const Vec2* Q, int N)
		{
			bool bPos = false, bNeg = false;
			for (int I = 0; I < N; ++I)
			{
				const Vec2& A = Q[I];
				const Vec2& B = Q[(I + 1) % N];
				const double Cr = (B.X - A.X) * (P.Y - A.Y) - (B.Y - A.Y) * (P.X - A.X);
				if (Cr > 0.0) bPos = true;
				else if (Cr < 0.0) bNeg = true;
				if (bPos && bNeg) return false;
			}
			return true;
		}

		/** A body whose numbers mean something; the driver ignores any other (a bug elsewhere must not become a crash here). */
		bool Usable(const Body& B)
		{
			return IsFinite(B.S) && IsFinite(B.D) && IsFinite(B.VAlong) && IsFinite(B.HalfLen) && IsFinite(B.HalfWidth) && (B.Dir == 1 || B.Dir == -1) && B.HalfLen >= 0.0 && B.HalfWidth >= 0.0;
		}
	}

	void RectCorners(const Vec2& C, const Vec2& Fwd, double HalfLen, double HalfWidth, Vec2* Out)
	{
		const Vec2 Rt = Fwd.Right();
		Out[0] = C - Fwd * HalfLen + Rt * HalfWidth;
		Out[1] = C + Fwd * HalfLen + Rt * HalfWidth;
		Out[2] = C + Fwd * HalfLen - Rt * HalfWidth;
		Out[3] = C - Fwd * HalfLen - Rt * HalfWidth;
	}

	double RectOverlapDepth(const Vec2* A, const Vec2* B)
	{
		double Depth = Unlimited;
		for (int Which = 0; Which < 2; ++Which)
		{
			const Vec2* R = Which == 0 ? A : B;
			for (int I = 0; I < 2; ++I) // two edge directions of a rectangle are its two axes
			{
				const Vec2 Edge = R[I + 1] - R[I];
				const double Len = Edge.Length();
				if (Len < 1e-9) return 0.0;
				const Vec2 Axis = Edge * (1.0 / Len);
				double MinA = Unlimited, MaxA = -Unlimited, MinB = Unlimited, MaxB = -Unlimited;
				for (int K = 0; K < 4; ++K)
				{
					const double Pa = A[K].Dot(Axis), Pb = B[K].Dot(Axis);
					MinA = Min(MinA, Pa);
					MaxA = Max(MaxA, Pa);
					MinB = Min(MinB, Pb);
					MaxB = Max(MaxB, Pb);
				}
				const double Overlap = Min(MaxA, MaxB) - Max(MinA, MinB);
				if (Overlap <= 0.0) return Overlap;
				Depth = Min(Depth, Overlap);
			}
		}
		return Depth;
	}

	double PolygonGap(const Vec2* A, int Na, const Vec2* B, int Nb)
	{
		if (Na < 3 || Nb < 3) return Unlimited;
		if (InPoly(A[0], B, Nb) || InPoly(B[0], A, Na)) return 0.0;
		double M = Unlimited;
		for (int I = 0; I < Na; ++I)
		{
			const Vec2& A0 = A[I];
			const Vec2& A1 = A[(I + 1) % Na];
			for (int J = 0; J < Nb; ++J)
			{
				const Vec2& B0 = B[J];
				const Vec2& B1 = B[(J + 1) % Nb];
				if (SegCross(A0, A1, B0, B1)) return 0.0;
				M = Min(M, Min(SegDist(A0, B0, B1), SegDist(B0, A0, A1)));
			}
		}
		return M;
	}

	// ---- setup ------------------------------------------------------------------------------------------------------------------------

	void Driver::Init(const VehicleType& InType, const Personality& InPers, double InS, double InD, int InDir, double InV, uint64_t Seed)
	{
		Type = &InType;
		Pers = InPers;
		S = InS;
		D = InD;
		Dir = InDir >= 0 ? 1 : -1;
		V = InV;
		Random.Seed(Seed, 3);
		SpeedFactor = Pers.SpeedFactor.Pick(Random);
		Headway = Pers.TimeHeadway.Pick(Random);
		Reaction = Pers.ReactionTime.Pick(Random);
		Patience = Pers.Patience.Pick(Random);
		StartDelay = Pers.StartDelay.Pick(Random);
		StandstillGap = Pers.StandstillGap.Pick(Random) * (Type->bTwoWheeler ? 0.55 : 1.0);
		AccelFactor = Pers.AccelFactor.Pick(Random);
		LaneBias = Pers.LaneBias.Pick(Random);
		WanderPhase = Random.NextDouble() * 100.0;
		NextThink = 0.0;
		State = DriverState::Cruise;
		StoppedTime = 0.0;
		LastA = 0.0;
		DVel = 0.0;
		StopGap = Unlimited;
		StartAt = -1.0;
		YieldSpot = NoValue;
		bOvertaking = false;
	}

	void Driver::OnRoadChanged(int NewRoadId, double NewS, double NewD, int NewDir)
	{
		RoadId = NewRoadId;
		S = NewS;
		D = NewD;
		Dir = NewDir >= 0 ? 1 : -1;
		bOvertaking = false;
		bAborting = false;
		AbortFor = -1;
		YieldSpot = NoValue;
		WaitTimer = 0.0;
		FollowTimer = 0.0;
		LastBendHonk = -1;
		StartAt = -1.0;
		if (State == DriverState::Overtake || State == DriverState::Squeeze || State == DriverState::YieldToSpot || State == DriverState::YieldWait || State == DriverState::Reverse ||
			State == DriverState::HoldPriority || State == DriverState::WaitAtBend)
			State = DriverState::Cruise;
	}

	Body Driver::ToBody() const
	{
		Body B;
		B.S = S;
		B.D = D;
		B.VAlong = V * Dir;
		B.HalfLen = HalfLen();
		B.HalfWidth = HalfWidth();
		B.Dir = Dir;
		B.Road = RoadId;
		B.AgentId = Id;
		B.State = State;
		return B;
	}

	Participant Driver::ToParticipant(bool bVisible) const
	{
		Participant P;
		P.Id = Id;
		P.Road = RoadId;
		P.S = S;
		P.D = D;
		P.V = V;
		P.Dir = Dir;
		P.HalfLen = HalfLen();
		P.HalfWidth = HalfWidth();
		P.bHeavy = Type->bHeavy;
		P.bTwoWheeler = Type->bTwoWheeler;
		P.bVisible = bVisible;
		P.bWaitingForOther = State == DriverState::HoldPriority;
		return P;
	}

	void Driver::Crash()
	{
		State = DriverState::Crashed;
		V = 0.0;
	}

	// ---- the step -----------------------------------------------------------------------------------------------------------------------

	bool Driver::Tick(const DriverEnv& Env, double Dt)
	{
		if (State == DriverState::Crashed || Type == nullptr || Env.TheRoad == nullptr) return true;
		if (!IsFinite(Dt) || Dt <= 0.0 || !IsFinite(Env.Time)) return true; // a bad clock must not turn into a bad position
		if (Dt > 0.25) Dt = 0.25;                                          // a long frame is driven in the length the model was tuned for
		const Road& R = *Env.TheRoad;
		const bool bThink = Env.Time >= NextThink;
		if (bThink) NextThink = Env.Time + Reaction * (0.6 + 0.4 * Random.NextDouble());
		HonkCooldown -= Dt;
		CourtesyTimer -= Dt;
		if (SecondToot > 0.0 && Env.Time >= SecondToot)
		{
			Toot(Env, false);
			SecondToot = -1.0;
		}

		const double Hw = R.HalfWidth(S);
		// a junction path is a guided one-lane line through the junction: the vehicle keeps its middle and none of the hill-road habits apply
		const bool bPath = (R.FlagsAt(S) & RoadFlag::Junction) != 0;
		const bool bSingle = !bPath && R.SingleLane(S);
		const double A = Type->Acceleration * AccelFactor, B = Type->ComfortBrake;
		StopGap = Unlimited;

		// ---- 1. wanted speed
		double V0 = Type->MaxSpeedKmh / 3.6 * SpeedFactor;
		const double Grade = R.Grade(S, Dir);
		V0 = Min(V0, Type->PowerToWeight / (9.81 * (Max(Grade, 0.0) + 0.015)));
		if (Type->bHeavy && Grade < -0.04) V0 *= Clamp(1.0 - (-Grade - 0.04) * 5.0, 0.45, 1.0);
		const uint8_t Flags = R.FlagsAt(S);
		if ((Flags & RoadFlag::Damaged) != 0) V0 *= 0.8;
		if ((Flags & RoadFlag::Mud) != 0) V0 = Min(V0, Type->bTwoWheeler ? 2.5 : 3.5);
		if (bSingle) V0 = Min(V0, (Type->bTwoWheeler ? 38.0 : 30.0) / 3.6 * SpeedFactor);
		if (Env.bNight) V0 *= 0.85;
		if (Env.bFog) V0 *= 0.8; // on top of the sight-distance cap below: a driver slows for fog even where the road itself has plenty of sight
		if (CourtesyTimer > 0.0) V0 *= 0.7;
		V0 = Min(V0, CurveSpeed(R, B));
		if (Env.SpeedLimit < Unlimited) V0 = Min(V0, Env.SpeedLimit * Clamp(SpeedFactor, 0.8, 1.1)); // the limit is a flow target: careful drivers stay under it, rash ones go over a little
		const double Sight = Env.bFog ? Min(R.Sight(S, Dir), Env.FogVisibilityM) : R.Sight(S, Dir);
		const double Share = Lerp(0.45, 0.75, InverseLerp(1.4, 0.6, Pers.OvertakeSafety));
		if (!bOvertaking) V0 = Min(V0, std::sqrt(2.0 * B * Max(4.0, Sight * Share)));
		if (bOvertaking) V0 = Max(V0, Type->MaxSpeedKmh / 3.6 * SpeedFactor * 1.05);
		V0 = Max(V0, 1.5);

		// blind bend horn: once per bend, by personality
		if (bThink && Sight < 35.0 && R.AbsCurvature(S + Dir * 15.0) > 1.0 / 25.0)
		{
			const int Bend = RoundToInt(S / 40.0);
			if (Bend != LastBendHonk)
			{
				LastBendHonk = Bend;
				if (Random.NextDouble() < Pers.HornAtBends) Honk(Env, Type->bHeavy || Type->IsBus(), "bend");
			}
		}

		// the meeting director's instruction for this vehicle (None = not in a meeting: the single-driver rules below)
		const Plan Pl = Env.Director != nullptr ? Env.Director->PlanFor(Id) : Plan();
		PlanRole = Pl.Role;

		// ---- 2. what is in front, in my path
		double Gap = Unlimited, VL = 0.0;
		Body Lead;
		bool bHasLead = false;
		FindAhead(Env, D, Pl.Role != BrainRole::None ? Pl.Clearance : NoValue, Gap, VL, Lead, bHasLead);
		bool bLeadIsVirtual = false;
		if (Env.bHasVirtualLead && Env.VirtualLeadGap < Gap)
		{
			// the vehicle ahead is beyond the end of this road: it counts for following, not for overtaking
			Gap = Max(Env.VirtualLeadGap, 0.05);
			VL = Env.VirtualLead.VAlong;
			Lead = Env.VirtualLead;
			bHasLead = true;
			bLeadIsVirtual = true;
		}

		// ---- 3. oncoming on a narrow road
		const double LaneD = LaneCentre(R, Hw, bSingle);
		double DTarget = LaneD;
		double VCap = Unlimited;
		if (!Env.bEndsHandledOutside && Dir > 0 && S > R.EndS - 90.0) StopIn(R.EndS - 12.0 - S); // road closed ahead
		Body Onc;
		double OncGap = Unlimited;
		if (NearestOncoming(Env, 160.0, Onc, OncGap))
		{
			// A truck or bus (or the player's truck) swings wide through a hairpin: wait BEFORE the bend until it is through, instead of
			// meeting it inside. Never stop inside the hairpin myself.
			const bool bBigOther = Onc.bIsPlayer || Onc.HalfLen > 3.0;
			const bool bInHairpin = (R.FlagsAt(S) & RoadFlag::Hairpin) != 0;
			// only for one that is actually coming through; a vehicle standing still is an obstacle, not a right of way
			const bool bOncMoving = std::fabs(Onc.VAlong) > 0.4;
			// beside me or just past me: we are passing each other already, he is no longer "coming"
			const bool bAlongside = (Onc.S - S) * Dir <= Onc.HalfLen + HalfLen();
			bool bWaitBend = false;
			double HpStart = 0.0, HpLen = 0.0;
			if (bBigOther && bOncMoving && !bAlongside && !bInHairpin && HairpinAhead(R, 50.0, HpStart, HpLen) && OncGap < HpStart + HpLen + 25.0)
			{
				// who goes first: whoever is nearer the bend (or already in it); a tie -> the one coming down waits
				const double Theirs = OncGap - (HpStart + HpLen);
				const bool bGoingDown = R.Grade(S, Dir) < -0.01;
				bWaitBend = Onc.bIsPlayer || Theirs < HpStart - 3.0 || (std::fabs(Theirs - HpStart) <= 3.0 && bGoingDown) ||
					(Onc.bIsAgent() && Onc.State != DriverState::WaitAtBend && Theirs < HpStart + 8.0);
				// once I have decided to wait I keep waiting while he is still coming (the "who is nearer" test flipped back and forth
				// when both were moving and the vehicle crept, stopped and crept again)
				if (!bWaitBend && State == DriverState::WaitAtBend && !(Onc.bIsAgent() && Onc.State == DriverState::WaitAtBend)) bWaitBend = true;
			}
			const bool bDirected = Pl.Role != BrainRole::None;
			if (bWaitBend)
			{
				double HpStart2 = 0.0, HpLen2 = 0.0;
				HairpinAhead(R, 50.0, HpStart2, HpLen2);
				// the nose stops 2 m before the bend whatever the length
				StopIn(HpStart2 - HalfLen() - 2.0);
				// with a part from the meeting director, his part rules and the bend only adds its stop
				if (!bDirected)
				{
					State = DriverState::WaitAtBend;
					VCap = Min(VCap, 8.0);
					DTarget = EdgeD(R, S, Env.Shoulder);
				}
			}
			if ((!bWaitBend || bDirected) && State == DriverState::WaitAtBend) State = DriverState::Cruise;
			const double Need = Type->Width + Onc.HalfWidth * 2.0 + Env.Settings.PassClearance;
			// if they have stopped or pulled in to let me by, we pass where they are; otherwise the narrowest point anywhere between us
			// decides (we may meet on their half of the gap)
			const bool bTheyMadeRoom = Onc.bIsAgent() ? Onc.bYielding() : std::fabs(Onc.VAlong) < 0.4;
			const double Usable = bTheyMadeRoom ? R.UsableWidth(Onc.S, Env.Shoulder) : MinUsable(R, S, Onc.S, Env.Shoulder);
			const bool bFits = Usable >= Need || bAlongside; // already beside each other and not touching: it fits, carry on
			const bool bTight = Usable < Need + 1.6;
			if (State == DriverState::WaitAtBend)
			{
			}
			else if (Pl.Role != BrainRole::None)
			{
				if (!ExecutePlan(Env, Pl, Dt, bThink, DTarget, VCap)) return false;
			}
			else if (State == DriverState::YieldToSpot || State == DriverState::YieldWait || State == DriverState::Reverse)
			{
				YieldUpdate(Env, R, Onc, OncGap, DTarget, VCap);
			}
			else if (bFits)
			{
				// someone coming on a narrow road (or drifting into my side): both keep well to their own edge early
				const bool bCloseCall = OncGap < 80.0 && (bSingle || std::fabs(Onc.D - LaneD) < Onc.HalfWidth + HalfWidth() + 0.4);
				if (bCloseCall)
				{
					DTarget = EdgeD(R, S, Env.Shoulder);
					if (State == DriverState::Cruise || State == DriverState::Follow) State = DriverState::Squeeze;
				}
				if (bTight && OncGap < 70.0)
				{
					State = DriverState::Squeeze;
					VCap = Env.Settings.SqueezeSpeedKmh / 3.6;
					DTarget = EdgeD(R, S, Env.Shoulder);
				}
				// never drive into someone who has not made room yet: wait (and honk at the player)
				const double Clearance = std::fabs(Onc.D - D) - Onc.HalfWidth - HalfWidth();
				if (OncGap < 25.0 && Clearance < 0.2)
				{
					VCap = Min(VCap, OncGap < 8.0 ? 0.0 : 1.5);
					if (bThink && Onc.bIsPlayer) Honk(Env, true, "blocked");
				}
			}
			else if (OncGap < 120.0)
			{
				const bool bIYield = ShouldYield(Env, R, Onc) && !(Onc.bIsAgent() && Onc.bYielding());
				if (bIYield && StartYield(Env, R, OncGap, Need))
				{
					YieldUpdate(Env, R, Onc, OncGap, DTarget, VCap);
				}
				else
				{
					// priority (or nowhere to go): stop short of the meeting point and wait for them to make room
					State = DriverState::HoldPriority;
					StopIn(OncGap - 14.0);
					DTarget = EdgeD(R, S, Env.Shoulder);
					WaitTimer += Dt;
					if (bThink && WaitTimer > 4.0) Honk(Env, true, "blocked");
					const bool bOtherHolding = Onc.bIsAgent() && Onc.State == DriverState::HoldPriority;
					// stand-off: the one who should give way reverses however far it takes; if it truly cannot, the other driver offers after
					// a while (what really happens on a hill road)
					if (bIYield && WaitTimer > 3.0 && StartYield(Env, R, OncGap, Need, false, 400.0)) WaitTimer = 0.0;
					else if (!bIYield && bOtherHolding && WaitTimer > 15.0 && StartYield(Env, R, OncGap, Need, false, 120.0)) WaitTimer = 0.0;
					else if (WaitTimer > Patience * 2.0 && Onc.bIsPlayer && StartYield(Env, R, OncGap, Need, true)) WaitTimer = 0.0; // gives up and reverses for the player
				}
			}
		}
		else if (Pl.Role != BrainRole::None)
		{
			if (!ExecutePlan(Env, Pl, Dt, bThink, DTarget, VCap)) return false; // e.g. parked for a column still passing behind
		}
		else if (State == DriverState::YieldToSpot || State == DriverState::YieldWait || State == DriverState::Reverse || State == DriverState::HoldPriority || State == DriverState::Squeeze ||
			State == DriverState::WaitAtBend)
		{
			State = DriverState::Cruise;
			YieldSpot = NoValue;
			WaitTimer = 0.0;
			HornSituationOver();
		}

		// ---- 4. overtaking
		const bool bCanMove = State != DriverState::YieldWait && State != DriverState::Reverse;
		if (bAborting)
		{
			AbortUpdate(Env, DTarget, VCap);
		}
		else if (bOvertaking)
		{
			OvertakeUpdate(Env, R, DTarget);
		}
		else if (bCanMove && bHasLead)
		{
			const bool bHeldUp = Gap < 45.0 && VL < V0 - 2.2;
			FollowTimer = bHeldUp ? FollowTimer + Dt : Max(0.0, FollowTimer - Dt * 2.0);
			// Something that stands in the road and is nobody in a line (a parked or broken-down vehicle, a rock): nobody waits for it to move, the driver goes round it at once
			// when the way is clear (a driver behind a queue at a junction waits; a queue is made of agents)
			const bool bObstacleAhead = !bLeadIsVirtual && !Lead.bIsAgent() && !Lead.bIsPlayer && std::fabs(VL) < 0.5 && Gap < 25.0 + 2.5 * Max(V, 0.0);
			if (!bHeldUp && HornSituation == "heldup" && FollowTimer <= 0.0) HornSituationOver();
			// A player with hazards on is not just slowing for a moment -- something is wrong, or he means to let traffic by; a driver
			// stuck behind him tries to pass as though patience had already run out, rather than waiting out the usual timer.
			const bool bPlayerHazardsAhead = Env.bPlayerHazards && Lead.bIsPlayer;
			if (bThink && (FollowTimer > Patience || bObstacleAhead || bPlayerHazardsAhead) && (State == DriverState::Cruise || State == DriverState::Follow) && Pl.Role == BrainRole::None && !bLeadIsVirtual)
				TryOvertake(Env, R, Lead, Gap, VL, V0);
			if (bThink && bHeldUp && Lead.bIsPlayer && FollowTimer > Patience * 0.5) Honk(Env, false, "heldup");
		}
		else
		{
			FollowTimer = Max(0.0, FollowTimer - Dt);
		}

		// ---- 5. courtesy: the player honks or flashes his lights behind me -> make room (producer: "give way when the player signals")
		if (bThink && (Env.bPlayerHonking || Env.bPlayerHeadlightFlash) && Env.bHasPlayer && CourtesyTimer <= 0.0 && Env.Player.Dir == Dir)
		{
			const double Behind = (S - Env.Player.S) * Dir;
			if (Behind > 0.0 && Behind < 70.0 && !bSingle && !bPath && Random.NextDouble() < Pers.Courtesy) CourtesyTimer = 8.0;
		}
		if (CourtesyTimer > 0.0 && !bOvertaking && (State == DriverState::Cruise || State == DriverState::Follow)) DTarget = EdgeD(R, S, Env.Shoulder);

		// A driver does not hold his line to the centimetre: a slow drift of the wanted line, none when standing, none while a director's line or a
		// yield is being followed (those lines are exact). It is added BEFORE the keep-clear rules below, which must have the last word.
		if (Pl.Role == BrainRole::None && !bPath && (State == DriverState::Cruise || State == DriverState::Follow))
		{
			const double Wander = std::sin(Env.Time * 0.35 + WanderPhase) * Pers.Wander + std::sin(Env.Time * 1.3 + WanderPhase * 2.0) * Pers.Wander * 0.3;
			DTarget += Wander * Clamp01(std::fabs(V) / 3.0);
		}

		bool bObstacleCap = false; // set below when the speed towards a standing obstacle that is being passed is set by the obstacle rule (the following law then stays out of it)
		// ---- 5b. everyone coming the other way is where he is: never steer into his actual band - move out as far as the road (or the
		// line the director gave me on the verge) allows, else stop short of him and let the meeting rules sort it out. The same for
		// anything STANDING in or beside my lane whichever way it faces - the stopped player across the road, a wreck, a broken-down car.
		if (State != DriverState::Reverse && Env.Bodies != nullptr)
		{
			const double SignMe = -static_cast<double>(Dir);
			// the gap to leave: 0.35 m, or the one the meeting director plans with when it is smaller (a tight squeeze, two-wheelers, a stuck meeting)
			const double ClearUse = Pl.Role != BrainRole::None && !IsNaN(Pl.Clearance) ? Min(0.35, Pl.Clearance) : 0.35;
			const double Allow = Max(R.HalfWidth(S) + Env.Shoulder * 0.5 + (SignMe < 0.0 ? R.BayLeftAt(S) : R.BayRightAt(S)) - HalfWidth() - 0.1, std::fabs(DTarget));
			const double LatAccEst = (Type->bTwoWheeler ? 2.5 : Type->bHeavy ? 0.8 : 1.4) * Clamp01(std::fabs(V) / 2.5 + 0.25); // as in the steering below
			for (const Body& O : *Env.Bodies)
			{
				if (!Usable(O)) continue;
				if (O.AgentId == Id && O.AgentId >= 0) continue;
				if (O.Road != RoadId) continue;
				if (O.Dir == Dir && std::fabs(O.VAlong) >= 0.5) continue; // same way and moving: the car-following rules handle him
				// same way and standing in traffic: the end of a queue - I stop behind him at the queue gap, I do not steer round him
				if (O.Dir == Dir && O.bIsAgent() && O.State != DriverState::Crashed) continue;
				const double Along = (O.S - S) * Dir;
				if (Along <= -(HalfLen() + O.HalfLen + 3.0) || Along >= 45.0) continue;
				// a pass round him on the other half of the road is under way and both the place I am at and the line I am going to drive leave room beside him: no reason to stop
				// (until the sideways move has really been made the stop mark below holds: the approach is slow, the move is made on the way, and then he is passed)
				if (bOvertaking && std::fabs(O.D - D) - O.HalfWidth - HalfWidth() >= ClearUse && std::fabs(O.D - DTarget) - O.HalfWidth - HalfWidth() >= ClearUse) continue;
				const double NeedD = SignMe * O.D + O.HalfWidth + ClearUse + HalfWidth(); // his edge on my side + clearance + my half width
				if (NeedD <= Allow + 0.01) DTarget = SignMe * Max(DTarget * SignMe, NeedD);
				else if (bOvertaking && O.Dir == Dir && !O.bIsAgent() && Along > 0.0)
				{
					// going round something that stands in my lane: he comes up to it slowly and makes the sideways move on the way (a car cannot move sideways standing still), never closer than half a metre
					const double Dist = Along - O.HalfLen - HalfLen();
					bObstacleCap = true;
					constexpr double MoveSpeed = 2.0;
					VCap = Min(VCap, std::sqrt(MoveSpeed * MoveSpeed + 2.0 * B * Max(Dist - 1.5, 0.0)));
					if (Dist < 1.5) StopIn(Max(Dist - 0.5, 0.0));
				}
				else if (Along > 0.0) StopIn(Along - O.HalfLen - HalfLen() - 4.0);
			}
			// Same way and moving, but beside me or just behind or ahead of my corners: I never steer sideways INTO him (the first brain's
			// vehicle pulled out of a lay-by across a car that was passing it). A body ahead or behind in my lane is the following law's
			// business; this only stops the lateral move towards one that is alongside or about to be.
			for (const Body& O : *Env.Bodies)
			{
				if (!Usable(O)) continue;
				if ((O.AgentId == Id && O.AgentId >= 0) || O.Road != RoadId || O.Dir != Dir) continue;
				// Standing was "handled above" only for what loop 1 actually computed a clearance against: a true fixed body, or an
				// agent that crashed. A same-direction agent that is standing but still driving (queued ahead, not crashed) is
				// explicitly skipped by loop 1 on the assumption the following law keeps me off him -- true once he is my FindAhead
				// lead, which needs our D values already close. Until then (D45: a trailing vehicle whose own DTarget swings toward a
				// parked obstacle, with a slower lead mid-way through its own avoidance swing sitting unseen in that path) nothing else
				// stops me steering straight into him, so he still needs the same-beside-me check below.
				const bool bLoop1Covered = !O.bIsAgent() || O.State == DriverState::Crashed;
				if (std::fabs(O.VAlong) < 0.5 && bLoop1Covered) continue; // genuinely handled above
				const double AlongNow = (O.S - S) * Dir; // + = ahead
				const double LongGap = std::fabs(AlongNow) - O.HalfLen - HalfLen();
				const double Closing = AlongNow < 0.0 ? Max(0.0, O.VAlong * Dir - V) : Max(0.0, V - O.VAlong * Dir);
				if (LongGap > 2.0 + Closing * 3.0) continue; // a lateral move takes a few seconds: look that far
				const double Edge = HalfWidth() + O.HalfWidth + Min(0.3, ClearUse);
				const double Sep = O.D - D; // + = he is to my right
				// Directly ahead or behind in my own lane (overlapping sideways with me, not beside me) is the following law's business: this
				// rule is for the vehicle beside me, or the one in the band I am about to move into.
				if (LongGap >= 0.5 && std::fabs(Sep) < Edge) continue;
				// the sideways drift I already have goes on for a moment after the target changes
				const double Toward = Sep > 0.0 ? Max(0.0, DVel) : Max(0.0, -DVel);
				const double Drift = Toward * Toward / (2.0 * LatAccEst);
				if (Sep > 0.0) DTarget = Min(DTarget, Max(D, O.D - Edge - Drift));
				else DTarget = Max(DTarget, Min(D, O.D + Edge + Drift));
			}
		}

		// A two-wheeler's own lane-split line (LaneCentre's bTwoWheeler branch) is sized purely from the road's half-width,
		// with no reference to where a real wide vehicle happens to be queued: it can undershoot the clearance a car or
		// truck actually needs. If there is room on the paved width to widen it (push further toward the edge; never
		// narrows it, never crosses to the other side) to a safe split past the lead, do that; if the road is simply too
		// narrow for a full-clearance split (the lead already fills it), fall back to the lead's own line instead of a
		// half-clear position between the two -- the same nose-to-tail queuing a car would do, safe by construction.
		// Cars and trucks already follow nose-to-tail by design (their own DTarget lands on the lead's D), so this only
		// touches two-wheelers; and it only engages against a lead at least as wide as a three-wheeler (HalfWidth >=
		// 0.5 m), never against another narrow two-wheeler -- two of those can legitimately filter past an obstacle
		// close side by side (ObstaclesFuzz's own gate exists for exactly that case; a flat clearance rule here grew it
		// from ~2% to ~4% before this guard). Root cause of the 2026-10-24 roundabout contact (D44): a Scooter's own
		// split line put it 0.84 m from a queued Hatchback's D, short of their combined half-width.
		if (Type->bTwoWheeler && !bOvertaking && (State == DriverState::Cruise || State == DriverState::Follow) &&
			(R.FlagsAt(S) & RoadFlag::Junction) == 0 && bHasLead && !bLeadIsVirtual && Lead.Dir == Dir && Lead.HalfWidth >= 0.5)
		{
			const double Side = Dir > 0 ? -1.0 : 1.0; // the side LaneCentre's own bTwoWheeler branch always picks
			const double NeedGap = Lead.HalfWidth + HalfWidth() + 0.25;
			if (Side * (DTarget - Lead.D) < NeedGap)
			{
				const double MaxOut = Max(0.3, Hw - HalfWidth() - 0.1); // never off the paved width
				const double WantedOut = Side * Lead.D + NeedGap;
				DTarget = WantedOut <= MaxOut ? Side * WantedOut : Lead.D;
			}
		}

		if (!IsNaN(Env.ExternalStopIn)) StopIn(Env.ExternalStopIn); // a junction stop line

		// ---- 6. longitudinal: IDM to the vehicle in front, capped by the situation
		double Acc;
		if (State == DriverState::Reverse)
		{
			double Target = -1.6;
			if (!IsNaN(YieldSpot) && (YieldSpot - S) * Dir >= -0.5) Target = 0.0; // reached the wide spot
			if (BehindBlocked(Env, 2.5) || !bReverseAllowed) Target = 0.0;        // last vehicle first: wait for the one behind
			if (RearOccupied(Env, 2.5)) Target = 0.0;                             // and look behind the real rear
			Acc = Clamp((Target - V) * 2.0, -B, B);
			if (Target == 0.0 && std::fabs(V) < 0.1) State = DriverState::YieldWait;
		}
		else
		{
			const double VMax = Min(V0, VCap);
			double Free = 1.0 - std::pow(Max(V, 0.0) / Max(VMax, 0.1), 4.0);
			if (VMax < 0.2) Free = -Max(V, 0.0) * 2.0; // must stop here
			double Inter = 0.0;
			// going round something that stands in the road: the speed towards it is the obstacle rule's business (it comes up slowly and moves out on the way), the following law would hold him
			// standing there until the sideways move is made, and a car cannot make it standing. Once already committed to the pass (bOvertaking, which for a player only ever becomes true after
			// the patience timer gives up on it moving -- bObstacleAhead above stays player-excluded, so a briefly-slowing player is never rushed) a stationary player needs this relief exactly like
			// a stationary wreck does, or the car brakes to a dead stop on approach and then can never finish the sideways move at all -- a permanent stall behind any player who stops anywhere
			// (D46, 2026-10-24: found via Driver_GoesAroundAStoppedPlayerTruckOnAWideRoad, a direct player-vs-wreck analogue of ABodyStandingInHisLaneIsPassedOnTheOtherHalfOfAWideRoad).
			const bool bPassingObstacle = bObstacleCap && bOvertaking && bHasLead && !Lead.bIsAgent() && std::fabs(VL) < 0.5 && Gap > 1.5;
			if (bHasLead && !bPassingObstacle)
			{
				const double S0 = StandstillGap;
				const double SStar = S0 + Max(0.0, V * Headway + V * (V - VL) / (2.0 * std::sqrt(A * B)));
				Inter = (SStar / Max(Gap, 0.1)) * (SStar / Max(Gap, 0.1));
			}
			if (StopGap < Unlimited)
			{
				// a place to stop is a vehicle standing there: the same law brakes for it, early and smoothly, and the vehicle comes to
				// rest on the mark (0.3 m short)
				const double SStop = 0.3 + Max(0.0, V * Headway * 0.5 + V * V / (2.0 * std::sqrt(A * B)));
				Inter = Max(Inter, (SStop / Max(StopGap, 0.1)) * (SStop / Max(StopGap, 0.1)));
			}
			Acc = A * (Free - Inter);
			if (!bHasLead && StopGap == Unlimited) Acc = Max(Acc, -B * 1.5);
			// pulling away after a stop: the way clears, the driver sees it a moment later (his own start delay)
			if (std::fabs(V) < 0.2 && StoppedTime > 0.8 && Acc > 0.2)
			{
				if (StartAt < 0.0) StartAt = Env.Time + StartDelay;
				if (Env.Time < StartAt) Acc = Min(Acc, 0.0);
			}
			else if (V > 0.5 || Acc <= 0.0)
			{
				StartAt = -1.0; // the way closed again before he went: he looks again next time
			}
			Acc = Clamp(Acc, -Type->MaxBrake, A);
			if (State == DriverState::Cruise || State == DriverState::Follow) State = bHasLead && Gap < 60.0 ? DriverState::Follow : DriverState::Cruise;
		}
		// out of reverse with the vehicle still rolling back: the driver brakes it to a stop (V = 0 in one step was a jolt)
		const double VWas = V;
		if (State != DriverState::Reverse && VWas < 0.0) Acc = Max(Acc, Min(Type->MaxBrake, 0.5 - VWas * 4.0));
		// jerk limit: the brakes may bite quickly, but acceleration never jumps between steps
		Acc = MoveTowards(LastA, Acc, (Acc < LastA ? 14.0 : 6.0) * Dt);
		LastA = Acc;
		V += Acc * Dt;
		if (State != DriverState::Reverse) V = VWas < 0.0 ? Min(V, 0.0) : Max(0.0, V);
		StoppedTime = std::fabs(V) < 0.2 ? StoppedTime + Dt : 0.0;
		S += Dir * V * Dt / R.LaneScale(S, D); // V metres of MY lane per second (the outside of a hairpin ran 15 % fast)

		// ---- 7. sideways: steer towards the wanted line like a driver does - the sideways speed builds up and bleeds off under a
		// comfortable sideways acceleration (a steering arc), never a constant-rate slide; faster for bikes
		// A vehicle moves sideways only by driving: at a standstill it barely creeps, except while inching into a niche to let someone by
		const bool bPullingIn = std::fabs(DTarget) > std::fabs(D) + 0.05; // towards the edge
		const double Creep = (State == DriverState::YieldToSpot || State == DriverState::YieldWait) && bPullingIn ? 0.15 : 0.03;
		const double LatRate = (Type->bTwoWheeler ? 2.2 : Type->bHeavy ? 0.9 : 1.4) * Clamp01(std::fabs(V) / 2.5 + Creep);   // top sideways speed
		const double LatAcc = (Type->bTwoWheeler ? 2.5 : Type->bHeavy ? 0.8 : 1.4) * Clamp01(std::fabs(V) / 2.5 + 0.25);   // sideways acceleration
		DbgTarget = DTarget;
		DbgRate = LatRate;
		const double Err = DTarget - D;
		const double VWant = Clamp(Sign(Err) * std::sqrt(2.0 * LatAcc * std::fabs(Err)), -LatRate, LatRate); // the sideways speed from which the target is still reachable without overshoot
		DVel = MoveTowards(DVel, VWant, LatAcc * Dt);
		D += DVel * Dt;
		if (std::fabs(DTarget - D) < 0.02 && std::fabs(DVel) < 0.06)
		{
			D = DTarget;
			DVel = 0.0;
		}
		if (Env.bDebug)
			DebugText = Fmt("V0 %.1f cap %.1f lead %d gap %.1f vL %.1f stop %.1f acc %.2f dT %.2f overtaking %d aborting %d plan %s", V0, VCap < Unlimited ? VCap : -1.0, bHasLead ? 1 : 0, bHasLead ? Gap : -1.0, VL,
				StopGap < Unlimited ? StopGap : -1.0, Acc, DTarget, bOvertaking ? 1 : 0, bAborting ? 1 : 0, ToString(Pl.Role));
		// indicator towards a lane change of more than half a metre (pulling into a niche, moving out to pass)
		const double LaneMove = (DTarget - D) * Dir; // + = to my right
		Indicator = std::fabs(LaneMove) > 0.5 && std::fabs(DVel) > 0.05 ? (LaneMove > 0.0 ? 1 : -1) : 0;
		return true;
	}

	// ---- speed helpers ------------------------------------------------------------------------------------------------------------------

	double Driver::CurveSpeed(const Road& R, double B) const
	{
		const double ALat = Type->ComfortLateral * Pers.Cornering;
		const double Look = Max(40.0, V * V / (2.0 * B) + 25.0);
		double Best = Unlimited;
		for (double X = 0.0; X <= Look; X += 4.0)
		{
			const double K = R.AbsCurvature(S + Dir * X) / R.LaneScale(S + Dir * X, D); // my lane's own radius: tighter on the inside
			if (K < 1e-4) continue;
			const double Vc = std::sqrt(ALat / K);
			Best = Min(Best, std::sqrt(Vc * Vc + 2.0 * B * X));
		}
		return Best;
	}

	/** Normal driving line: keep left (India). On a single lane drive near the middle, slightly left. */
	double Driver::LaneCentre(const Road& R, double Hw, bool bSingle) const
	{
		if ((R.FlagsAt(S) & RoadFlag::Junction) != 0) return 0.0; // the path is the lane
		if (bSingle) return -Dir * Clamp(Hw - HalfWidth() - 0.9 - LaneBias * 0.5, 0.2, 0.8);
		// A real second lane of my own (producer, 2026-10-24): keep to the outer lane, away from the centre line -- the
		// one closer to the centre is for TryOvertake/OvertakeUpdate's own line, not for cruising in. Two-wheelers keep
		// their existing lane-split line below unchanged (filtering already hugs the edge, the same side this would pick).
		const int MyLanes = R.LanesInDir(Dir);
		if (!Type->bTwoWheeler && MyLanes >= 2)
		{
			const double LaneWidth = Hw / static_cast<double>(MyLanes);
			return -Dir * Clamp(Hw - LaneWidth * 0.5, HalfWidth() + 0.2, Hw - 0.2);
		}
		if (Type->bTwoWheeler) return -Dir * Max(0.3, Hw - HalfWidth() - 0.5 - LaneBias);
		// each driver has a line of his own: some hug the edge, some sit towards the middle (LaneBias)
		return -Dir * Clamp(Min(Hw * 0.5, Hw - HalfWidth() - 0.15) - LaneBias, 0.2, Max(0.2, Hw - HalfWidth() - 0.1));
	}

	/** As far to my left as the road (and a lay-by on my side) allows. */
	double Driver::EdgeD(const Road& R, double AtS, double Shoulder) const
	{
		double Edge = R.HalfWidth(AtS) + Shoulder * 0.35;
		Edge += Dir > 0 ? R.BayLeftAt(AtS) : R.BayRightAt(AtS); // a lay-by on my left: the road's left going with the road, its right going against it
		return -Dir * Max(0.0, Edge - HalfWidth() - 0.15);
	}

	bool Driver::HairpinAhead(const Road& R, double Range, double& OutStart, double& OutLength) const
	{
		OutStart = -1.0;
		OutLength = 0.0;
		for (double X = 0.0; X <= Range; X += 2.0)
			if ((R.FlagsAt(S + Dir * X) & RoadFlag::Hairpin) != 0)
			{
				OutStart = X;
				break;
			}
		if (OutStart < 0.0) return false;
		for (double X = OutStart; X < OutStart + 120.0; X += 2.0)
		{
			if ((R.FlagsAt(S + Dir * X) & RoadFlag::Hairpin) == 0) break;
			OutLength = X - OutStart;
		}
		return true;
	}

	double Driver::MinUsable(const Road& R, double From, double To, double Shoulder)
	{
		const double Lo = Min(From, To), Hi = Max(From, To);
		double M = Unlimited;
		for (double X = Lo; X <= Hi + 0.1; X += 4.0) M = Min(M, R.UsableWidth(X, Shoulder));
		return M == Unlimited ? R.UsableWidth(From, Shoulder) : M;
	}

	// ---- perception -----------------------------------------------------------------------------------------------------------------------

	void Driver::FindAhead(const DriverEnv& Env, double AtD, double PlanClearance, double& OutGap, double& OutVL, Body& OutLead, bool& bOutHas) const
	{
		OutGap = Unlimited;
		OutVL = 0.0;
		OutLead = Body();
		bOutHas = false;
		if (Env.Bodies == nullptr) return;
		double Margin = Type->bTwoWheeler ? 0.15 : 0.3;
		// in a meeting the director has chosen how much room to leave between the passing vehicles: a body beside me at that distance is
		// not in my way (the lines it gives are reached to within a few centimetres)
		if (!IsNaN(PlanClearance)) Margin = Min(Margin, Max(0.02, PlanClearance - 0.05));
		const Road& R = *Env.TheRoad;
		for (const Body& O : *Env.Bodies)
		{
			if (!Usable(O)) continue;
			if (O.AgentId == Id && O.AgentId >= 0) continue;
			if (O.Road != RoadId) continue;
			const double Ds = (O.S - S) * Dir;
			if (Ds <= 0.0 || Ds > 250.0) continue;
			// a long body is a straight box laid on a bend: its ends stand out of the lane line by half its length squared times the
			// curvature - a same-way vehicle a little off my line is still in my way there
			const double Bulge = O.Dir == Dir ? Min(1.0, 0.5 * (O.HalfLen * O.HalfLen + HalfLen() * HalfLen()) * Max(R.AbsCurvature(S), R.AbsCurvature(O.S))) : 0.0;
			if (std::fabs(O.D - AtD) >= O.HalfWidth + HalfWidth() + Margin + Bulge) continue;
			double G = Ds - O.HalfLen - HalfLen();
			if (G < 40.0 && G < OutGap)
			{
				// where the bodies really are: along my lane (the inside of a hairpin is shorter than the centre line, the outside
				// longer), and box to box (a straight box on a bend brings its inner corners closer than the lane arc says)
				G = R.LaneLength(S, O.S, (AtD + O.D) * 0.5) - O.HalfLen - HalfLen();
				G = Min(G, BoxGap(R, O));
			}
			if (G < OutGap)
			{
				OutGap = G;
				OutVL = O.VAlong * Dir;
				OutLead = O;
				bOutHas = true;
			}
		}
		if (bOutHas) OutGap = Max(OutGap, 0.05);
	}

	/** Body-to-body gap to another road user: both are rectangles laid on the road at their places, along its direction there. */
	double Driver::BoxGap(const Road& R, const Body& O) const
	{
		Vec2 Pa[4], Pb[4];
		const Vec3 Ca = R.Pos(S, D), Cb = R.Pos(O.S, O.D);
		RectCorners(Ca.XY(), R.Tangent(S), HalfLen(), HalfWidth(), Pa);
		RectCorners(Cb.XY(), R.Tangent(O.S), O.HalfLen, O.HalfWidth, Pb);
		return PolygonGap(Pa, 4, Pb, 4);
	}

	bool Driver::NearestOncoming(const DriverEnv& Env, double Range, Body& OutOnc, double& OutGap) const
	{
		OutOnc = Body();
		OutGap = Unlimited;
		bool bHas = false;
		if (Env.Bodies == nullptr) return false;
		for (const Body& O : *Env.Bodies)
		{
			if (!Usable(O)) continue;
			if ((O.AgentId == Id && O.AgentId >= 0) || O.Dir == Dir || O.Road != RoadId) continue;
			const double Ds = (O.S - S) * Dir;
			if (Ds <= -(O.HalfLen + HalfLen() + 3.0) || Ds > Range) continue; // still alongside until both rears are clear
			const double G = Max(0.0, Ds - O.HalfLen - HalfLen());
			if (G < OutGap)
			{
				OutGap = G;
				OutOnc = O;
				bHas = true;
			}
		}
		return bHas;
	}

	/** Something with a body in a box behind my real rear, in my own band: a driver reversing watches the mirror. */
	bool Driver::RearOccupied(const DriverEnv& Env, double Clear) const
	{
		if (Env.Bodies == nullptr) return false;
		const double Len = Clear + Max(0.0, -V) * 1.5;
		for (const Body& O : *Env.Bodies)
		{
			if (!Usable(O)) continue;
			if ((O.AgentId == Id && O.AgentId >= 0) || O.Road != RoadId) continue;
			const double Behind = (S - O.S) * Dir - HalfLen() - O.HalfLen; // gap between my rear and his front... measured behind me
			if (Behind <= -O.HalfLen * 2.0 || Behind >= Len) continue;
			if (std::fabs(O.D - D) < HalfWidth() + O.HalfWidth + 0.4) return true;
		}
		return false;
	}

	/** Somebody close behind me in my lane: nearer than `Clear`, or coming up fast enough to be there within 1.5 s. */
	bool Driver::BehindBlocked(const DriverEnv& Env, double Clear) const
	{
		if (Env.Bodies == nullptr) return false;
		for (const Body& O : *Env.Bodies)
		{
			if (!Usable(O)) continue;
			if ((O.AgentId == Id && O.AgentId >= 0) || O.Road != RoadId) continue;
			const double Ds = (S - O.S) * Dir;
			if (Ds <= 0.0) continue;
			if (std::fabs(O.D - D) >= O.HalfWidth + HalfWidth() + 0.3) continue;
			const double Closing = Max(0.0, O.VAlong * Dir) + Max(0.0, -V); // he comes towards me, I go towards him
			if (Ds - O.HalfLen - HalfLen() < Clear + Closing * 1.5) return true;
		}
		return false;
	}

	// ---- the meeting director's instruction ------------------------------------------------------------------------------------------------

	bool Driver::ExecutePlan(const DriverEnv& Env, const Plan& P, double Dt, bool bThink, double& DTarget, double& VCap)
	{
		if (!IsNaN(P.DTarget)) DTarget = P.DTarget;
		const double StopIn_ = !IsNaN(P.StopAtS) ? (P.StopAtS - S) * Dir : Unlimited;
		bReverseAllowed = true;
		switch (P.Role)
		{
		case BrainRole::Pass:
			VCap = Min(VCap, P.SpeedCap);
			if (StopIn_ < Unlimited) StopIn(StopIn_);
			if (State == DriverState::YieldToSpot || State == DriverState::YieldWait || State == DriverState::Reverse || State == DriverState::HoldPriority || State == DriverState::Squeeze)
				State = DriverState::Cruise;
			YieldSpot = NoValue;
			break;
		case BrainRole::Squeeze:
		case BrainRole::Crawl:
			State = DriverState::Squeeze;
			VCap = Min(VCap, P.SpeedCap);
			break;
		case BrainRole::PullAhead:
			State = DriverState::YieldToSpot;
			YieldSpot = P.TargetS;
			StopIn((YieldSpot - S) * Dir);
			VCap = Min(VCap, 6.0);
			break;
		case BrainRole::Reverse:
			State = DriverState::Reverse;
			YieldSpot = P.TargetS;
			bReverseAllowed = P.SpeedCap > 0.0;
			break;
		case BrainRole::Wait:
			State = DriverState::YieldWait;
			VCap = 0.0;
			break;
		case BrainRole::Hold:
			State = DriverState::HoldPriority;
			if (StopIn_ < Unlimited) StopIn(StopIn_);
			WaitTimer += Dt;
			break;
		case BrainRole::Respawn:
			return false;
		case BrainRole::PhaseThrough:
			if (State == DriverState::HoldPriority || State == DriverState::YieldWait || State == DriverState::Reverse || State == DriverState::YieldToSpot || State == DriverState::Squeeze) State = DriverState::Cruise;
			YieldSpot = NoValue;
			break;
		default:
			break;
		}
		if (P.bHonk && bThink) Honk(Env, true, "blocked");
		return true;
	}

	// ---- single-lane etiquette -------------------------------------------------------------------------------------------------------------

	bool Driver::ShouldYield(const DriverEnv& Env, const Road& R, const Body& Onc) const
	{
		const double MyGrade = (R.Point(S + Dir * 30.0).Z - R.Point(S).Z) / 30.0;
		if (Env.Settings.bUphillRightOfWay && std::fabs(MyGrade) > 0.015) return MyGrade < 0.0; // going down gives way
		// flat: the smaller vehicle gives way; the player in a truck is big
		const double Mine = Type->Length * Type->Width, Theirs = Onc.HalfLen * Onc.HalfWidth * 4.0;
		if (std::fabs(Mine - Theirs) > 1.0) return Mine < Theirs;
		return Dir < 0;
	}

	bool Driver::StartYield(const DriverEnv& Env, const Road& R, double OncGap, double Need, bool bForce, double MaxReverse)
	{
		if (IsYielding()) return true;
		// a wide spot ahead, before we meet
		for (double X = 0.0; X < Max(0.0, OncGap * 0.5 - 8.0); X += 3.0)
		{
			const double Sx = S + Dir * X;
			if (R.UsableWidth(Sx, Env.Shoulder) >= Need)
			{
				YieldSpot = Sx + Dir * HalfLen();
				State = DriverState::YieldToSpot;
				return true;
			}
		}
		// or behind me: reverse to it (a careful hill driver does this rather than block the road)
		for (double X = 4.0; X < MaxReverse; X += 3.0)
		{
			const double Sx = S - Dir * X;
			if (Sx < 0.0 || Sx > R.Length()) break;
			if (R.UsableWidth(Sx, Env.Shoulder) >= Need)
			{
				YieldSpot = Sx - Dir * HalfLen() * 0.2;
				State = DriverState::Reverse;
				return true;
			}
		}
		if (bForce)
		{
			YieldSpot = S;
			State = DriverState::YieldWait;
			return true;
		}
		return false;
	}

	void Driver::YieldUpdate(const DriverEnv& Env, const Road& R, const Body& Onc, double OncGap, double& DTarget, double& VCap)
	{
		// the one I made room for has gone (turned off, despawned) and the next one is still beyond the range where I would give way:
		// no reason to stand aside any more
		const int Who = Onc.bIsAgent() ? Onc.AgentId : (Onc.bIsPlayer ? -2 : -3);
		const bool bSame = Who == YieldFor;
		if (!bSame)
		{
			if (OncGap > 120.0)
			{
				State = DriverState::Cruise;
				YieldSpot = NoValue;
				WaitTimer = 0.0;
				return;
			}
			YieldFor = Who;
		}
		DTarget = EdgeD(R, IsNaN(YieldSpot) ? S : YieldSpot, Env.Shoulder);
		if (State == DriverState::YieldToSpot)
		{
			const double ToSpot = (YieldSpot - S) * Dir;
			StopIn(ToSpot);
			VCap = Min(VCap, 6.0);
			if (ToSpot <= 0.5 && V < 0.3) State = DriverState::YieldWait;
		}
		else if (State == DriverState::YieldWait)
		{
			VCap = 0.0;
		}
		// the other vehicle has gone past: carry on
		if ((Onc.S - S) * Dir < -Onc.HalfLen)
		{
			State = DriverState::Cruise;
			YieldSpot = NoValue;
		}
	}

	// ---- overtaking -------------------------------------------------------------------------------------------------------------------------

	void Driver::TryOvertake(const DriverEnv& Env, const Road& R, const Body& Lead, double Gap, double VL, double V0)
	{
		if (Type->bHeavy && VL > 3.0) return; // trucks do not race each other uphill
		if (Env.Bodies == nullptr) return;
		if (Lead.bConvoy) return; // a convoy moves as a block: nobody overtakes it
		// a gap to cut back into in front of the one I pass: never past a standing queue, never past someone the meeting director is holding,
		// never past the end of the road
		if (Lead.bIsAgent() && !(Lead.State == DriverState::Cruise || Lead.State == DriverState::Follow)) return;

		// the time a pass takes: the closing speed builds up from what it is now at the vehicle's own pace (the first brain assumed the full
		// speed at once, and a motorbike was still beside a bus when the oncoming truck arrived)
		const double Rel = Max(V0 * 1.05 - Max(VL, 0.0), 2.5);
		const double U = Clamp(V - Max(VL, 0.0), 0.0, Rel);
		const double AccPass = Max(0.3, Type->Acceleration * AccelFactor * 0.85);
		const double VEnd = Max(VL, 0.0) + Rel; // about the speed I have when the pass is done

		// The platoon I would have to pass: the lead, and every vehicle ahead of it that is too close to settle back in between (the first brain
		// cut back in between two buses at 17 m/s and drove into the second one). The room I need after the last one: my length, a margin, and the
		// distance to drop from my speed to his at a comfortable braking.
		double PassLen = Gap + Lead.HalfLen * 2.0 + Type->Length + (Type->bTwoWheeler ? 8.0 : 16.0);
		Body Last = Lead;
		bool bSettled = false;
		for (int Iter = 0; Iter < 8 && !bSettled; ++Iter)
		{
			const Body* Next = nullptr;
			double NextGap = Unlimited;
			for (const Body& O : *Env.Bodies)
			{
				if (!Usable(O) || O.Road != RoadId || (O.AgentId == Id && O.AgentId >= 0)) continue;
				if (Lead.bIsAgent() ? O.AgentId == Lead.AgentId : O.bIsPlayer) continue;
				if (Last.bIsAgent() && O.AgentId == Last.AgentId) continue;
				const double Ds = (O.S - Last.S) * Dir;
				if (Ds <= 0.0) continue;
				if (std::fabs(O.D - Last.D) >= O.HalfWidth + Last.HalfWidth + 0.8) continue; // not in the same lane band
				const double G = Ds - O.HalfLen - Last.HalfLen;
				if (G < -0.5) continue;
				if (G < NextGap)
				{
					NextGap = G;
					Next = &O;
				}
			}
			if (Next == nullptr)
			{
				bSettled = true;
				break;
			}
			const double VN = Next->VAlong * Dir;
			const double Need = Type->Length + 8.0 + Max(0.0, VEnd * VEnd - VN * VN) / (2.0 * 2.5);
			if (NextGap >= Need)
			{
				bSettled = true;
				break;
			}
			// the pass has to go on past this one too; a standing vehicle or one that is not driving normally ends the idea
			if (Next->Dir != Dir) return;
			if (std::fabs(VN) < 1.0 && Next->bIsAgent()) return; // a standing vehicle that is somebody (a queue): never past it; a row of parked vehicles or rocks is passed in one go
			if (Next->bIsAgent() && !(Next->State == DriverState::Cruise || Next->State == DriverState::Follow)) return;
			PassLen += NextGap + Next->HalfLen * 2.0;
			Last = *Next;
		}
		if (!bSettled) return; // a long platoon with no gap in it: not worth the risk

		const double TAcc = (Rel - U) / AccPass;
		const double DAcc = 0.5 * (U + Rel) * TAcc;
		double T = DAcc >= PassLen ? (-U + std::sqrt(U * U + 2.0 * AccPass * PassLen)) / AccPass : TAcc + (PassLen - DAcc) / Rel;
		// round something that stands in the road he comes up to it slowly and makes the sideways move on the way (see the obstacle rule below): the pass takes as long as that; a stationary
		// player is no different from a stationary wreck here (D46) -- only an AgentId (a steerable AI driver, which can itself move again any moment) is excluded
		if (!Lead.bIsAgent() && std::fabs(VL) < 0.5) T = Max(T, PassLen / 4.0);
		const double MyTravel = Max(VL, 0.0) * T + PassLen;
		const double Required = MyTravel + 13.0 * T; // + an unseen car coming at ~50 km/h
		// A second lane of my own (producer, 2026-10-24): the whole pass stays on my own side of the road, so there is no
		// oncoming risk to see far enough for -- but only while the lane genuinely holds for the whole manoeuvre; a lane
		// that ends is a narrower road joined at the next junction (LanesFwd/LanesBwd are per road, not per sample), so
		// requiring the pass to finish before R.EndS is also "never start a pass you cannot finish before it merges back".
		const bool bOwnSecondLane = R.LanesInDir(Dir) >= 2 && (Dir > 0 ? S + MyTravel <= R.EndS : S - MyTravel >= 0.0);
		if (!bOwnSecondLane && R.Sight(S, Dir) < Required * Pers.OvertakeSafety) return;
		if (Dir > 0 ? S + MyTravel > R.EndS - Env.OvertakeEndMargin : S - MyTravel < Env.OvertakeEndMargin) return;
		for (double X = 0.0; X < MyTravel; X += 6.0) // the whole move on a wide enough road
		{
			const double Sx = S + Dir * X;
			if (R.UsableWidth(Sx, Env.Shoulder) < Type->Width + Lead.HalfWidth * 2.0 + 1.2) return;
			if ((R.FlagsAt(Sx) & RoadFlag::Hairpin) != 0) return;
		}
		const double PassD = Lead.D + Dir * (Lead.HalfWidth + HalfWidth() + 0.6);
		for (const Body& O : *Env.Bodies) // anyone coming in the lane I need
		{
			if (!Usable(O)) continue;
			if ((O.AgentId == Id && O.AgentId >= 0) || O.Road != RoadId) continue;
			if (Lead.bIsAgent() ? O.AgentId == Lead.AgentId : (O.bIsPlayer && Lead.bIsPlayer)) continue;
			const double Ds = (O.S - S) * Dir;
			if (Ds <= 0.0) continue;
			const bool bInPassLane = std::fabs(O.D - PassD) < O.HalfWidth + HalfWidth() + 0.4;
			if (!bInPassLane) continue;
			const double Closing = Max(0.0, -O.VAlong * Dir);
			if (Ds < MyTravel + Closing * T + 10.0) return;
		}
		bOvertaking = true;
		OvertakeTargetS = Lead.S;
		State = DriverState::Overtake;
		if (Random.NextDouble() < 0.15) Honk(Env, false, "overtake"); // "horn OK please"
	}

	void Driver::OvertakeUpdate(const DriverEnv& Env, const Road& R, double& DTarget)
	{
		// Which body are we passing? A vehicle ahead of me that is close behind the one I am passing belongs to the same platoon: the pass goes on
		// to it (the first brain finished the pass at the first bus and merged back in 5 m behind the second). Else the nearest same-direction
		// body alongside or just behind.
		constexpr double PlatoonGap = 25.0; // bumper gap ahead of me within which a vehicle is still part of the platoon I am passing
		bool bHasPassing = false;
		Body Passing;
		double Best = Unlimited;
		bool bAheadMember = false;
		if (Env.Bodies != nullptr)
			for (const Body& O : *Env.Bodies)
			{
				if (!Usable(O)) continue;
				if ((O.AgentId == Id && O.AgentId >= 0) || O.Road != RoadId) continue;
				if (O.Dir != Dir && !(O.bIsPlayer && std::fabs(O.VAlong) < 0.5)) continue;
				const double Ds = (O.S - S) * Dir;
				if (Ds < -(O.HalfLen + HalfLen() + 8.0) || Ds > 60.0) continue;
				const double GapAhead = Ds - O.HalfLen - HalfLen();
				const bool bMember = Ds > 0.0 && GapAhead < PlatoonGap && std::fabs(O.D - D) < O.HalfWidth + HalfWidth() + 3.5; // ahead of me and in or next to my way
				// a platoon member ahead beats anything alongside or behind; among equals the nearest wins
				if ((bMember && !bAheadMember) || (bMember == bAheadMember && std::fabs(Ds) < Best))
				{
					Best = std::fabs(Ds);
					Passing = O;
					bHasPassing = true;
					bAheadMember = bMember;
				}
			}
		const double Lane = -LaneCentre(R, R.HalfWidth(S), false);
		DTarget = bHasPassing ? Passing.D + Dir * (Passing.HalfWidth + HalfWidth() + 0.7) : Lane;
		// danger: someone in my passing lane ahead closing fast -> abort and tuck back in
		if (Env.Bodies != nullptr)
			for (const Body& O : *Env.Bodies)
			{
				if (!Usable(O)) continue;
				if ((O.AgentId == Id && O.AgentId >= 0) || O.Dir == Dir || O.Road != RoadId) continue;
				const double Ds = (O.S - S) * Dir;
				if (Ds <= 0.0 || Ds > 90.0) continue;
				if (std::fabs(O.D - D) < O.HalfWidth + HalfWidth() + 0.5 && Ds < 25.0 + V * 2.5)
				{
					bOvertaking = false;
					State = DriverState::Follow;
					Honk(Env, true, "abort");
					// still beside the vehicle I was passing? Then I hold my line and drop back behind it, instead of swinging into it
					if (bHasPassing)
					{
						bAborting = true;
						AbortFor = Passing.bIsAgent() ? Passing.AgentId : (Passing.bIsPlayer ? -2 : -3);
						AbortBodyS = Passing.S;
						AbortBodyHalfLen = Passing.HalfLen;
					}
					return;
				}
			}
		if (!bHasPassing)
		{
			bOvertaking = false;
			State = DriverState::Cruise;
			return;
		}
		const double Ahead = (S - Passing.S) * Dir;
		if (Ahead > Passing.HalfLen + HalfLen() + 6.0)
		{
			bOvertaking = false;
			State = DriverState::Cruise;
			FollowTimer = 0.0;
			return;
		}
		// the end of the road is near and I am not clear of him: the pass is given up (side by side the two of us would meet the same junction path)
		const double ToEnd = Dir > 0 ? R.EndS - S : S;
		if (Env.OvertakeEndMargin > 15.0 && ToEnd < 0.7 * Env.OvertakeEndMargin + V * V / (2.0 * Max(Type->ComfortBrake, 1.0)))
		{
			bOvertaking = false;
			State = DriverState::Follow;
			bAborting = true;
			AbortFor = Passing.bIsAgent() ? Passing.AgentId : (Passing.bIsPlayer ? -2 : -3);
						AbortBodyS = Passing.S;
						AbortBodyHalfLen = Passing.HalfLen;
		}
	}

	void Driver::AbortUpdate(const DriverEnv& Env, double& DTarget, double& VCap)
	{
		if (AbortFor == -3)
		{
			// the pass is given up (an oncoming vehicle, the end of the road) beside something that stands in the road: behind it he goes back into his lane and the stop mark
			// holds him; beside it he cannot drop back (it does not move) and must not swing into it: he holds his line and goes on past it; clear of it the normal rules take over
			const double AheadOf = (S - AbortBodyS) * Dir;
			const double ReachOf = AbortBodyHalfLen + HalfLen();
			if (AheadOf > ReachOf + 3.0 || AheadOf < -(ReachOf + 2.0))
			{
				bAborting = false;
				return;
			}
			DTarget = D;
			State = DriverState::Follow;
			return;
		}
		const Body* P = nullptr;
		if (Env.Bodies != nullptr)
			for (const Body& O : *Env.Bodies)
			{
				if (!Usable(O) || O.Road != RoadId) continue;
				if ((AbortFor >= 0 && O.AgentId == AbortFor) || (AbortFor == -2 && O.bIsPlayer))
				{
					P = &O;
					break;
				}
			}
		if (P == nullptr)
		{
			bAborting = false;
			return;
		}
		const double Ahead = (S - P->S) * Dir; // + = I am ahead of him
		const double Reach = P->HalfLen + HalfLen();
		if (Ahead > Reach + 3.0 || Ahead < -(Reach + 2.0))
		{
			bAborting = false; // clear ahead of him, or clear behind him: the normal rules take over
			return;
		}
		DTarget = D; // moving sideways now is moving into him
		VCap = Min(VCap, Max(0.0, P->VAlong * Dir - 3.0));
		State = DriverState::Follow;
	}

	// ---- horn -----------------------------------------------------------------------------------------------------------------------------------

	/**
	 * Honks like a person: the same situation (key) gets one honk at once, another after 8-25 s (patience / impatience), a third one
	 * later, then silence until the situation changes.
	 */
	void Driver::Honk(const DriverEnv& Env, bool bDoubleToot, const char* Situation)
	{
		if (!Type->bHasHorn || HonkCooldown > 0.0) return;
		if (HornSituation != Situation)
		{
			HornSituation = Situation;
			HornCount = 0;
			HornNext = 0.0;
		}
		if (Env.Time < HornNext) return;
		const bool bBend = HornSituation == "bend", bCrash = HornSituation == "crash";
		if (!bBend && !bCrash && HornCount >= 2) return;
		if (Env.HornSlot && !Env.HornSlot(bCrash)) return; // traffic as a whole honks rarely
		++HornCount;
		const double Wait = Lerp(25.0, 8.0, Pers.Impatience) * (0.7 + 0.6 * Random.NextDouble());
		HornNext = Env.Time + (bBend ? 6.0 : Wait * HornCount);
		HonkCooldown = 2.5;
		Toot(Env, bDoubleToot);
		if (bDoubleToot) SecondToot = Env.Time + 0.28;
	}

	void Driver::HornSituationOver()
	{
		HornSituation.clear();
		HornCount = 0;
		HornNext = 0.0;
	}

	void Driver::Toot(const DriverEnv& Env, bool bDouble)
	{
		if (Env.Events == nullptr) return;
		DriverEvent E;
		E.What = bDouble ? DriverEvent::Kind::DoubleHonk : DriverEvent::Kind::Honk;
		E.AgentId = Id;
		E.Situation = HornSituation;
		Env.Events->push_back(std::move(E));
	}
}
