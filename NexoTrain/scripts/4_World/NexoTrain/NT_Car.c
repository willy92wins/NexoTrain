// NexoTrain rail car piece. House-derived static train piece moved by transform on the server.
class NT_Car_Base extends House
{
	int m_NT_Leg = 0;
	float m_NT_S0 = 0.0;
	float m_NT_V0 = 0.0;
	float m_NT_A = 0.0;
	int m_NT_T0 = 0;
	int m_NT_Phase = 0;
	int m_NT_Dir = 1;
	int m_NT_Epoch = 0;
	int m_NT_RouteHash = 0;
	int m_NT_ConsistHash = 0;
	int m_NT_PieceIndex = 0;
	int m_NT_Cycle = 0;
	int m_NT_CycleStartMs = 0;

	// Last pose written by OnNetworkTransformUpdate on the client (F3 client test evidence).
	// Plain value members only: the frame path stores into them without allocating.
	vector m_NT_LastComputedPos = vector.Zero;
	vector m_NT_LastComputedYpr = vector.Zero;
	bool m_NT_HasComputedPose = false;
	int m_NT_ComputedCount = 0;
	int m_NT_LastComputedClientMs = 0;

	// Last pose applied by the frame update on the client.
	vector m_NT_FramePos = vector.Zero;
	bool m_NT_HasFramePose = false;
	// Pose test only: 0 normal, 1 network callback without the frame update (as 0.9.0-rc3), 2 as 1 with the pitch negated.
	static int s_NT_DiagMode = 0;

	static ref NT_Route s_NT_ClientRoute;
	static ref NT_ConsistDef s_NT_ClientConsist;
	static ref NT_ConsistPose s_NT_ClientPose;
	static ref array<NT_Car_Base> s_NT_KnownPieces;
	static string s_NT_ClientRoutePath = "";
	static string s_NT_ClientRouteKind = "";
	static bool s_NT_ClientStateTried = false;
	static bool s_NT_ClientStateReady = false;
	static int s_NT_LocalRouteHash = 0;
	static bool s_NT_HasLocalRouteHash = false;
	static bool s_NT_MismatchLogged = false;
	// Live instance counter (F7 section 1): static ints kept by the constructor and destructor.
	static int s_NT_LiveCount = 0;

	void NT_Car_Base()
	{
		NT_RegisterKnownPiece(this);
		RegisterNetSyncVariableInt("m_NT_Leg");
		// Float range with min == max has no quantisation, so s0 keeps full float precision.
		RegisterNetSyncVariableFloat("m_NT_S0", 0, 0, 1);
		RegisterNetSyncVariableFloat("m_NT_V0", 0, 0, 1);
		RegisterNetSyncVariableFloat("m_NT_A", 0, 0, 1);
		RegisterNetSyncVariableInt("m_NT_T0");
		RegisterNetSyncVariableInt("m_NT_Phase");
		RegisterNetSyncVariableInt("m_NT_Dir");
		RegisterNetSyncVariableInt("m_NT_Epoch");
		RegisterNetSyncVariableInt("m_NT_RouteHash");
		RegisterNetSyncVariableInt("m_NT_ConsistHash");
		RegisterNetSyncVariableInt("m_NT_PieceIndex");
		RegisterNetSyncVariableInt("m_NT_Cycle");
		RegisterNetSyncVariableInt("m_NT_CycleStartMs");
	}

	void ~NT_Car_Base()
	{
	}

	// Live count follows the engine lifecycle (EEInit/EEDelete, entityai.c:905/946): a script
	// destructor count reached 250 in a 40 min soak while the services held at most 13, so the
	// engine callbacks are the counted signal.
	override void EEInit()
	{
		super.EEInit();
		s_NT_LiveCount = s_NT_LiveCount + 1;
		NT_Perf.RegisterEntityDelta(1);
	}

	override void EEDelete(EntityAI parent)
	{
		super.EEDelete(parent);
		s_NT_LiveCount = s_NT_LiveCount - 1;
		NT_Perf.RegisterEntityDelta(-1);
	}

	static int NT_LiveCount()
	{
		return s_NT_LiveCount;
	}

	// Server write of one keyframe into this piece. SetSynchDirty is called only here,
	// on the keyframe events named in F3C_SPEC section 2; the clock goes by RPC.
	void NT_PublishKeyframe(int leg, float s0, float v0, float a, int t0, int phase, int dirVal, int epoch, int routeHash, int consistHash, int pieceIndex, int cycle, int cycleStartMs)
	{
		m_NT_Leg = leg;
		m_NT_S0 = s0;
		m_NT_V0 = v0;
		m_NT_A = a;
		m_NT_T0 = t0;
		m_NT_Phase = phase;
		m_NT_Dir = dirVal;
		m_NT_Epoch = epoch;
		m_NT_RouteHash = routeHash;
		m_NT_ConsistHash = consistHash;
		m_NT_PieceIndex = pieceIndex;
		m_NT_Cycle = cycle;
		m_NT_CycleStartMs = cycleStartMs;
		SetSynchDirty();
	}

	// One estimator per client, shared by every piece and fed by the pong RPC.
	static NT_ClockEstimator NT_ClientClock()
	{
		return NT_ClockEstimator.Shared();
	}

	// Registry of the pieces this side knows about. On the client these are the replicated
	// instances; the test logger enumerates them from here. Entries are weak references,
	// like the service piece array, so a deleted piece reads back as null and is pruned.
	static void NT_RegisterKnownPiece(NT_Car_Base piece)
	{
		if (!piece)
			return;
		if (!s_NT_KnownPieces)
			s_NT_KnownPieces = new array<NT_Car_Base>;
		int i = 0;
		for (i = 0; i < s_NT_KnownPieces.Count(); i++)
		{
			if (s_NT_KnownPieces.Get(i) == piece)
				return;
		}
		s_NT_KnownPieces.Insert(piece);
	}

	static void NT_PruneKnownPieces()
	{
		if (!s_NT_KnownPieces)
			return;
		int i = s_NT_KnownPieces.Count() - 1;
		for (i = i; i >= 0; i--)
		{
			if (!s_NT_KnownPieces.Get(i))
				s_NT_KnownPieces.Remove(i);
		}
	}

	static int NT_KnownPieceCount()
	{
		if (!s_NT_KnownPieces)
			return 0;
		return s_NT_KnownPieces.Count();
	}

	static NT_Car_Base NT_KnownPieceAt(int index)
	{
		if (!s_NT_KnownPieces)
			return null;
		if (index < 0 || index >= s_NT_KnownPieces.Count())
			return null;
		return s_NT_KnownPieces.Get(index);
	}

	static string NT_ClientRouteKindUsed()
	{
		return s_NT_ClientRouteKind;
	}

	static string NT_ClientRoutePathUsed()
	{
		return s_NT_ClientRoutePath;
	}

	static int NT_LocalRouteHashValue()
	{
		return s_NT_LocalRouteHash;
	}

	static bool NT_HasLocalRouteHashValue()
	{
		return s_NT_HasLocalRouteHash;
	}

	static bool NT_MismatchLoggedFlag()
	{
		return s_NT_MismatchLogged;
	}

	bool NT_HasComputedPose()
	{
		return m_NT_HasComputedPose;
	}

	vector NT_LastComputedPos()
	{
		return m_NT_LastComputedPos;
	}

	vector NT_LastComputedYpr()
	{
		return m_NT_LastComputedYpr;
	}

	int NT_ComputedCount()
	{
		return m_NT_ComputedCount;
	}

	int NT_LastComputedClientMs()
	{
		return m_NT_LastComputedClientMs;
	}

	static bool NT_EnsureClientState()
	{
		if (s_NT_ClientStateReady)
			return true;
		if (s_NT_ClientStateTried)
			return false;
		s_NT_ClientStateTried = true;
		s_NT_ClientRoute = new NT_Route;
		string usedPath = "";
		string usedKind = "";
		string stem = NT_Config.ActiveRouteStem();
		if (!NT_RouteLoader.LoadRoute(s_NT_ClientRoute, stem, usedPath, usedKind))
		{
			Print("[NT] client route load failed for stem " + stem);
			return false;
		}
		s_NT_ClientRoutePath = usedPath;
		s_NT_ClientRouteKind = usedKind;
		s_NT_ClientConsist = new NT_ConsistDef;
		if (!s_NT_ClientConsist.LoadOrDefault(s_NT_ClientRoute.ConsistLength()))
		{
			Print("[NT] client consist load failed: " + s_NT_ClientConsist.LastError());
			return false;
		}
		s_NT_ClientPose = new NT_ConsistPose;
		if (!s_NT_ClientPose.Init(s_NT_ClientRoute, s_NT_ClientConsist))
		{
			Print("[NT] client consist pose init failed");
			return false;
		}
		bool hashOk = false;
		s_NT_LocalRouteHash = NT_RouteHash.FromFile(usedPath, hashOk);
		s_NT_HasLocalRouteHash = hashOk;
		if (!hashOk)
			s_NT_LocalRouteHash = 0;
		s_NT_ClientStateReady = true;
		return true;
	}

	bool NT_ClientRouteMismatch()
	{
		if (!NT_EnsureClientState())
			return false;
		if (!s_NT_HasLocalRouteHash)
			return false;
		if (m_NT_RouteHash == 0)
			return false;
		if (s_NT_LocalRouteHash == m_NT_RouteHash)
			return false;
		return true;
	}

	// Pose of this piece at the client time, from the synced keyframe and the estimated server clock.
	// The model forward and the bogie points of the result stay in s_NT_ClientPose.
	bool NT_ClientEvalPose(int clientNowMs, out vector pos, out float yawRad, out float pitchRad)
	{
		pos = vector.Zero;
		yawRad = 0.0;
		pitchRad = 0.0;
		if (!NT_EnsureClientState())
			return false;
		if (m_NT_T0 == 0)
			return false;
		int serverTimeMs = 0;
		if (!NT_ClientClock().ServerTime(clientNowMs, serverTimeMs))
			return false;
		float dt = (serverTimeMs - m_NT_T0) * 0.001;
		// The next keyframe arrives late by the network delay: a braking train stops, it never rolls back.
		if (m_NT_A < 0.0)
		{
			float stopT = -m_NT_V0 / m_NT_A;
			if (dt > stopT)
				dt = stopT;
		}
		// A keyframe can arrive a little before its time.
		if (dt < -0.5 || (dt < 0.0 && m_NT_V0 <= 0.0))
			dt = 0.0;
		float sLeg = m_NT_S0 + m_NT_V0 * dt + m_NT_A * dt * dt * 0.5;
		int leg = m_NT_Leg;
		int cycle = m_NT_Cycle;
		int legCount = s_NT_ClientRoute.LegCount();
		float legLen = s_NT_ClientRoute.LegLength(leg);
		if (legLen <= 0.0)
			return false;
		// Keep rolling into the neighbour leg while its keyframe is on the way. Only a reversal holds the train.
		int guard = 0;
		while (sLeg > legLen && guard < 8)
		{
			guard = guard + 1;
			if (s_NT_ClientRoute.IsReversal(leg))
			{
				sLeg = legLen;
				break;
			}
			sLeg = sLeg - legLen;
			leg = leg + 1;
			if (leg >= legCount)
			{
				leg = 0;
				cycle = cycle + 1;
			}
			legLen = s_NT_ClientRoute.LegLength(leg);
		}
		if (sLeg < 0.0)
		{
			if (leg > 0 && !s_NT_ClientRoute.IsReversal(leg - 1))
			{
				leg = leg - 1;
				sLeg = sLeg + s_NT_ClientRoute.LegLength(leg);
			}
			if (sLeg < 0.0)
				sLeg = 0.0;
		}
		s_NT_ClientPose.SetCycleIndex(cycle);
		return s_NT_ClientPose.ComputePoseForPiece(leg, sLeg, m_NT_PieceIndex, pos, yawRad, pitchRad);
	}

	// Client only. The engine calls OnNetworkTransformUpdate when a network update arrives, not every
	// frame (entity.c:60), so the visible movement is made here, once per rendered frame.
	void NT_ClientFrame(int clientNowMs)
	{
		vector posePos = vector.Zero;
		float yawRad = 0.0;
		float pitchRad = 0.0;
		if (!NT_ClientEvalPose(clientNowMs, posePos, yawRad, pitchRad))
			return;
		vector poseDir = s_NT_ClientPose.m_LastDir;
		if (m_NT_HasFramePose && vector.DistanceSq(posePos, m_NT_FramePos) < 0.00000001 && vector.DistanceSq(GetPosition(), posePos) < 0.000001)
			return;
		vector mat[4];
		Math3D.DirectionAndUpMatrix(poseDir, Vector(0, 1, 0), mat);
		mat[3] = posePos;
		SetTransform(mat);
		Update();
		m_NT_FramePos = posePos;
		m_NT_HasFramePose = true;
	}

	static bool NT_ClientPoseEnabled()
	{
		NT_ConfigData cfg = NT_Config.LoadOrCreateDefault();
		if (cfg && !cfg.clientPose)
			return false;
		return true;
	}

	// One call per client frame: every known piece, then the crate on its wagon.
	static void NT_ClientFrameAll()
	{
		if (!NT_ClientPoseEnabled() || s_NT_DiagMode != 0)
			return;
		if (!s_NT_KnownPieces)
			return;
		int nowMs = GetGame().GetTime();
		int i = 0;
		bool lost = false;
		for (i = 0; i < s_NT_KnownPieces.Count(); i++)
		{
			NT_Car_Base car = s_NT_KnownPieces.Get(i);
			if (!car)
			{
				lost = true;
				continue;
			}
			if (!car.NT_ClientRouteMismatch())
				car.NT_ClientFrame(nowMs);
		}
		if (lost)
			NT_PruneKnownPieces();
	}

	static NT_Car_Base NT_KnownPieceByIndex(int pieceIndex)
	{
		if (!s_NT_KnownPieces)
			return null;
		int i = 0;
		for (i = 0; i < s_NT_KnownPieces.Count(); i++)
		{
			NT_Car_Base car = s_NT_KnownPieces.Get(i);
			if (car && car.m_NT_T0 != 0 && car.m_NT_PieceIndex == pieceIndex)
				return car;
		}
		return null;
	}

	override bool OnNetworkTransformUpdate(out vector pos, out vector ypr)
	{
		if (GetGame().IsServer())
			return false;
		NT_RegisterKnownPiece(this);
		if (!NT_ClientPoseEnabled())
			return false;
		if (NT_ClientRouteMismatch())
		{
			if (!s_NT_MismatchLogged)
			{
				s_NT_MismatchLogged = true;
				Print("[NT] ROUTE_MISMATCH client route hash differs from server, native transform kept");
			}
			return false;
		}
		vector posePos = vector.Zero;
		float yawRad = 0.0;
		float pitchRad = 0.0;
		if (!NT_ClientEvalPose(GetGame().GetTime(), posePos, yawRad, pitchRad))
			return false;
		// Mode 2 of the pose test writes the other pitch sign, to measure which one the engine wants.
		if (s_NT_DiagMode == 2)
			pitchRad = -pitchRad;
		pos = posePos;
		ypr = Vector(yawRad, pitchRad, 0.0);
		// Kept for the client test logger: value members only, no allocation on this path.
		m_NT_LastComputedPos = posePos;
		m_NT_LastComputedYpr = ypr;
		m_NT_HasComputedPose = true;
		m_NT_ComputedCount = m_NT_ComputedCount + 1;
		m_NT_LastComputedClientMs = GetGame().GetTime();
		return true;
	}
}

class NT_Car_742Blue extends NT_Car_Base {}
class NT_Car_742Red extends NT_Car_Base {}
class NT_Car_WagonBox extends NT_Car_Base {}
class NT_Car_WagonFlat extends NT_Car_Base {}
class NT_Car_WagonTanker extends NT_Car_Base {}
class NT_Car_742Blue_FFB extends NT_Car_742Blue {}
class NT_Car_WagonFlat_FFB extends NT_Car_WagonFlat {}
