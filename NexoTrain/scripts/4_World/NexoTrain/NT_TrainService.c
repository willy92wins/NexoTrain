// NexoTrain server train service. Spawns the consist once and moves it by transform within R_act.
// Transform tick (F7 decision: 10 Hz; plan v2 section 6 names a 100 ms tick).
const int NT_TICK_MS = 100;
// Wake ramp: pieces placed and crushed per tick (7 pieces in 4 ticks, within 0.35 s).
const int NT_WAKE_PIECES_PER_TICK = 1;

class NT_TrainService
{
	static ref NT_TrainService s_Instance;

	ref NT_Route m_Route;
	ref NT_Profile m_Profile;
	ref NT_ConsistDef m_ConsistDef;
	ref NT_ConsistPose m_Pose;
	ref NT_StateStore m_StateStore;
	ref NT_LootService m_LootService;
	ref NT_CrateService m_CrateService;
	bool m_LootStarted = false;
	bool m_HasPrevSample = false;
	float m_PrevSampleV = 0.0;
	bool m_PrevStopped = false;
	string m_StopModeUsed = "all";
	// Entities are owned by the engine: the array holds weak references (a ref would try to delete them).
	ref array<NT_Car_Base> m_Pieces = new array<NT_Car_Base>;

	bool m_Started = false;
	bool m_Failed = false;
	string m_FailReason = "";
	string m_RoutePath = "";
	string m_RouteKind = "";
	string m_RouteStem = "";
	int m_RouteHash = 0;
	int m_ConsistHash = 0;
	bool m_HasPublishedKeyframe = false;
	int m_PubLeg = 0;
	float m_PubS0 = 0.0;
	float m_PubV0 = 0.0;
	float m_PubA = 0.0;
	int m_PubT0 = 0;
	int m_PubT0Abs = 0;
	int m_PubPhase = 0;
	int m_PubDir = 1;
	int m_PubCycle = 0;
	int m_LastPublishedTrainMs = 0;
	int m_KeyframeChangeCount = 0;
	int m_SetSynchDirtyCount = 0;

	int m_CycleStartMs = 0;
	int m_TrainElapsedMs = 0;
	int m_LastRealMs = 0;
	int m_LastTransformMs = 0;
	bool m_WasActive = false;
	// Wake ramp: pieces [0, m_WakePlaced) are placed; -1 = no ramp in progress.
	int m_WakePlaced = -1;
	int m_LastAppliedMs = 0;
	int m_SetTransformCount = 0;
	float m_RAct = 1500.0;

	// Front sweep (F5): member created once, and the previous applied lead
	// face kept between ticks. No per-tick allocation on this path.
	ref NT_FrontSweep m_FrontSweep = new NT_FrontSweep;
	vector m_PrevLeadFace = vector.Zero;
	vector m_PrevLeadTrackMid = vector.Zero;
	bool m_HasPrevLeadFace = false;
	int m_PrevLeadIdx = -1;
	bool m_HasAppliedPose = false;
	int m_AppliedLeg = -1;
	float m_AppliedS = -1.0;
	int m_AppliedCycle = -1;
	bool m_PerfWakeTick = false;
	int m_PerfWakeBurstT0 = 0;

#ifdef NEXOTRAIN_TEST
	float NT_TestTimeScale = 1.0;
	string NT_TestRoutePath = "";
	vector NT_TestVirtualObserver = vector.Zero;
	bool NT_TestObserverEnabled = false;
	vector NT_TestPlayerProxy = vector.Zero;
	bool NT_TestPlayerProxyEnabled = false;
	string NT_TestStopModeOverride = "";
#endif

	static NT_TrainService GetInstance()
	{
		return s_Instance;
	}

	static NT_TrainService EnsureInstance()
	{
		if (!s_Instance)
			s_Instance = new NT_TrainService;
		return s_Instance;
	}

	bool IsStarted()
	{
		return m_Started;
	}

	bool IsFailed()
	{
		return m_Failed;
	}

	string FailReason()
	{
		return m_FailReason;
	}

	string RoutePathUsed()
	{
		return m_RoutePath;
	}

	int RouteHashValue()
	{
		return m_RouteHash;
	}

	int ConsistHashValue()
	{
		return m_ConsistHash;
	}

	string RouteKindUsed()
	{
		return m_RouteKind;
	}

	int CycleStartMsValue()
	{
		return m_CycleStartMs;
	}

	int KeyframeChangeCount()
	{
		return m_KeyframeChangeCount;
	}

	int SetSynchDirtyCount()
	{
		return m_SetSynchDirtyCount;
	}

	bool GetPublishedKeyframe(out int leg, out float s0, out float v0, out float a, out int t0Abs, out int phase, out int dirVal, out int cycle, out int serverNowMs)
	{
		leg = m_PubLeg;
		s0 = m_PubS0;
		v0 = m_PubV0;
		a = m_PubA;
		t0Abs = m_PubT0Abs;
		phase = m_PubPhase;
		dirVal = m_PubDir;
		cycle = m_PubCycle;
		serverNowMs = m_LastPublishedTrainMs;
		return m_HasPublishedKeyframe;
	}

	int SetTransformCount()
	{
		return m_SetTransformCount;
	}

	// Whether the most recent transform tick found a player inside R_act.
	bool IsActive()
	{
		return m_WasActive;
	}

	float RActValue()
	{
		return m_RAct;
	}

	// Train elapsed at the most recent transform application, for pose comparison at tick time.
	int LastAppliedMs()
	{
		return m_LastAppliedMs;
	}

	int TrainElapsedMs()
	{
		return m_TrainElapsedMs;
	}

	int CycleMs()
	{
		if (!m_Profile)
			return 0;
		return m_Profile.CycleMs();
	}

	int PieceCount()
	{
		return m_Pieces.Count();
	}

	NT_Car_Base PieceAt(int index)
	{
		if (index < 0 || index >= m_Pieces.Count())
			return null;
		return m_Pieces.Get(index);
	}

	NT_ConsistDef ConsistDef()
	{
		return m_ConsistDef;
	}

	NT_Route Route()
	{
		return m_Route;
	}

	NT_Profile Profile()
	{
		return m_Profile;
	}

	NT_StateStore StateStore()
	{
		return m_StateStore;
	}

	NT_LootService LootService()
	{
		return m_LootService;
	}

	NT_CrateService CrateService()
	{
		return m_CrateService;
	}

	// Stopped means the profile sample at the current train time is a dwell at rest.
	bool TrainStopped()
	{
		if (!m_Profile)
			return false;
		NT_SampleResult sample = m_Profile.Sample(CycleT(m_TrainElapsedMs));
		if (!sample)
			return false;
		if (sample.phase != "DWELL")
			return false;
		return sample.v <= 0.0;
	}

	string StopModeUsed()
	{
		return m_StopModeUsed;
	}

	bool LootLocked()
	{
		if (!m_StateStore)
			return false;
		return m_StateStore.LootLocked();
	}

	float TimeScale()
	{
#ifdef NEXOTRAIN_TEST
		if (NT_TestTimeScale > 0.0)
			return NT_TestTimeScale;
#endif
		return 1.0;
	}

#ifdef NEXOTRAIN_TEST
	void NT_SetTestTimeScale(float scale)
	{
		if (scale > 0.0)
			NT_TestTimeScale = scale;
	}

	// Turns the F7 instrumentation on before the service starts, so the route load is timed.
	static void NT_TestEnablePerf(string runId, int windowS)
	{
		NT_Perf.Enable(runId, windowS);
	}

	static bool NT_TestPerfEnabled()
	{
		return NT_Perf.Enabled();
	}

	static int NT_TestEntityCount()
	{
		return NT_Perf.CurrentEntities();
	}

	void NT_SetTestRoutePath(string path)
	{
		NT_TestRoutePath = path;
	}

	void NT_SetTestObserver(vector pos)
	{
		NT_TestVirtualObserver = pos;
		NT_TestObserverEnabled = true;
	}

	void NT_ClearTestObserver()
	{
		NT_TestObserverEnabled = false;
	}

	void NT_SetTestStopMode(string mode)
	{
		NT_TestStopModeOverride = mode;
	}

	string NT_TestStopMode()
	{
		return m_StopModeUsed;
	}

	void NT_TestClock(out int elapsedMs, out int cycleTms, out int leg, out float sLeg, out float v, out string phase)
	{
		elapsedMs = m_TrainElapsedMs;
		cycleTms = 0;
		leg = -1;
		sLeg = 0.0;
		v = 0.0;
		phase = "";
		if (!m_Profile)
			return;
		cycleTms = CycleT(m_TrainElapsedMs);
		NT_SampleResult sample = m_Profile.Sample(cycleTms);
		if (!sample)
			return;
		leg = sample.leg;
		sLeg = sample.sLeg;
		v = sample.v;
		phase = sample.phase;
	}

	void NT_TestClockAt(int atElapsedMs, out int leg, out float sLeg, out float v, out string phase)
	{
		leg = -1;
		sLeg = 0.0;
		v = 0.0;
		phase = "";
		if (!m_Profile)
			return;
		NT_SampleResult sample = m_Profile.Sample(CycleT(atElapsedMs));
		if (!sample)
			return;
		leg = sample.leg;
		sLeg = sample.sLeg;
		v = sample.v;
		phase = sample.phase;
	}

	void NT_TestLeadPosAt(int atElapsedMs, out vector pos)
	{
		pos = LeadPositionAt(atElapsedMs);
	}

	void NT_TestPieceTransform(int index, out vector pos, out vector dir)
	{
		pos = vector.Zero;
		dir = Vector(0, 0, 1);
		NT_Car_Base car = PieceAt(index);
		if (!car)
			return;
		pos = car.GetPosition();
		dir = car.GetDirection();
	}

	NT_StateStore NT_TestStateStore()
	{
		return m_StateStore;
	}

	void NT_SetTestPlayerProxy(vector pos)
	{
		NT_TestPlayerProxy = pos;
		NT_TestPlayerProxyEnabled = true;
	}

	void NT_ClearTestPlayerProxy()
	{
		NT_TestPlayerProxyEnabled = false;
	}

	bool NT_TestObserverPos(out vector pos)
	{
		pos = NT_TestVirtualObserver;
		return NT_TestObserverEnabled;
	}

	bool NT_TestPlayerProxyPos(out vector pos)
	{
		pos = NT_TestPlayerProxy;
		return NT_TestPlayerProxyEnabled;
	}

	void NT_TestPiecePos(int index, out vector pos)
	{
		pos = vector.Zero;
		NT_Car_Base car = PieceAt(index);
		if (car)
			pos = car.GetPosition();
	}

	NT_LootService NT_TestLootService()
	{
		return m_LootService;
	}

	NT_CrateService NT_TestCrateService()
	{
		return m_CrateService;
	}

	void NT_SetTestCrashAfterReserve(bool on)
	{
		if (m_CrateService)
			m_CrateService.NT_SetTestCrashAfterReserve(on);
	}

	// A fresh crate service over the same train and state, as after a process restart.
	NT_CrateService NT_TestFreshCrateService()
	{
		NT_CrateService fresh = new NT_CrateService;
		fresh.Init(this);
		return fresh;
	}

	int NT_TestSweepKills()
	{
		if (!m_FrontSweep)
			return 0;
		return m_FrontSweep.KillCount();
	}

	int NT_TestSweepDeletes()
	{
		if (!m_FrontSweep)
			return 0;
		return m_FrontSweep.DeleteCount();
	}

	int NT_TestWakeCrushes()
	{
		if (!m_FrontSweep)
			return 0;
		return m_FrontSweep.WakeCrushCount();
	}

	string NT_TestLastImpacts()
	{
		if (!m_FrontSweep)
			return "";
		return m_FrontSweep.LastImpacts();
	}

	int NT_TestLastImpactCount()
	{
		if (!m_FrontSweep)
			return 0;
		return m_FrontSweep.LastImpactCount();
	}
#endif

	void Fail(string reason)
	{
		if (m_Failed)
			return;
		m_Failed = true;
		m_Started = false;
		m_FailReason = reason;
		Print("[NT] train service disabled: " + reason);
	}

	// F7 section 5 disable: one exact line and the mission runs normally.
	void DisableService(string reason)
	{
		if (m_Failed)
			return;
		m_Failed = true;
		m_Started = false;
		m_FailReason = reason;
		Print("[NT] " + reason);
	}

	static bool SameWorld(string routeWorld, string mapWorld)
	{
		string a = routeWorld;
		string b = mapWorld;
		a.ToLower();
		b.ToLower();
		return a == b;
	}

	string ResolveRoutePath()
	{
#ifdef NEXOTRAIN_TEST
		if (NT_TestRoutePath != "")
			return NT_TestRoutePath;
#endif
		return NT_Config.RoutePath();
	}

	// Basename without directory and .json, used to key the wreck data for a test route path.
	string StemFromPath(string path)
	{
		string p = path;
		p.Replace("/", "\\");
		int cut = p.LastIndexOf("\\");
		if (cut >= 0)
			p = p.Substring(cut + 1, p.Length() - cut - 1);
		if (p.Length() > 5)
		{
			if (p.Substring(p.Length() - 5, 5) == ".json")
				p = p.Substring(0, p.Length() - 5);
		}
		return p;
	}

	void Start()
	{
		if (m_Started || m_Failed)
			return;
		if (!GetGame().IsServer())
			return;
		NT_ConfigData cfg = NT_Config.LoadOrCreateDefault();
#ifdef NEXOTRAIN_TEST
		if (NT_TestStopModeOverride != "" && cfg)
			cfg.stopMode = NT_TestStopModeOverride;
#endif
		if (cfg)
			m_StopModeUsed = cfg.stopMode;
		if (cfg && m_FrontSweep)
			m_FrontSweep.Init(cfg.sweepHalfWidth, cfg.sweepMargin);
		if (cfg && cfg.perfLog && !NT_Perf.Enabled())
			NT_Perf.Enable("default", cfg.perfWindowS);
		m_StateStore = new NT_StateStore;
		m_StateStore.Load();
		m_StateStore.WriteCurrent();
		m_Route = new NT_Route;
		int perfRouteT0 = NT_Perf.BeginBurst();
		bool routeLoaded = false;
#ifdef NEXOTRAIN_TEST
		if (NT_TestRoutePath != "")
		{
			m_RoutePath = NT_TestRoutePath;
			m_RouteKind = "test";
			m_RouteStem = StemFromPath(NT_TestRoutePath);
			routeLoaded = m_Route.Load(m_RoutePath);
		}
		else
#endif
		{
			string stem = NT_Config.ActiveRouteStem();
			m_RouteStem = stem;
			if (!NT_RouteLoader.RouteExists(stem))
			{
				NT_Perf.EndBurst("route_load", perfRouteT0);
				DisableService("NT_SERVICE_DISABLED reason=route_missing stem=" + stem);
				return;
			}
			routeLoaded = NT_RouteLoader.LoadRoute(m_Route, stem, m_RoutePath, m_RouteKind);
		}
		if (!routeLoaded)
		{
			NT_Perf.EndBurst("route_load", perfRouteT0);
			Fail("route load failed: " + m_Route.LastError());
			return;
		}
		bool hashOk = false;
		m_RouteHash = NT_RouteHash.FromFile(m_RoutePath, hashOk);
		if (!hashOk)
			m_RouteHash = 0;
		NT_Perf.EndBurst("route_load", perfRouteT0);
		NT_RouteData data = m_Route.Data();
		if (!data)
		{
			Fail("route data missing");
			return;
		}
		if (data.schema != "nexotrain.route/1")
		{
			Fail("route schema invalid");
			return;
		}
		if (!SameWorld(data.world, GetGame().GetWorldName()))
		{
			DisableService("NT_SERVICE_DISABLED reason=world_mismatch route=" + data.world + " map=" + GetGame().GetWorldName());
			return;
		}
		if (m_Route.LegCount() <= 0 || m_Route.PolyCount() <= 0)
		{
			Fail("route has no legs");
			return;
		}
		string routeReason = "";
		if (!m_Route.Validate(routeReason))
		{
			Print("[NT] ROUTE_REJECTED " + routeReason);
			Fail("ROUTE_REJECTED " + routeReason);
			return;
		}
		m_Profile = new NT_Profile;
		if (!m_Profile.Build(m_Route, cfg))
		{
			Fail("profile build failed");
			return;
		}
		m_ConsistDef = new NT_ConsistDef;
		if (!m_ConsistDef.LoadOrDefault(m_Route.ConsistLength()))
		{
			string consistErr = m_ConsistDef.LastError();
			if (consistErr == "CONSIST_TOO_LONG")
				Print("[NT] CONSIST_TOO_LONG consist does not fit route consist length");
			Fail(consistErr);
			return;
		}
		m_Pose = new NT_ConsistPose;
		if (!m_Pose.Init(m_Route, m_ConsistDef))
		{
			Fail("consist pose init failed");
			return;
		}
		m_ConsistHash = 0;
		if (m_ConsistDef.SourcePath() != "" && m_ConsistDef.SourcePath() != "default")
		{
			bool consistHashOk = false;
			m_ConsistHash = NT_RouteHash.FromFile(m_ConsistDef.SourcePath(), consistHashOk);
			if (!consistHashOk)
				m_ConsistHash = 0;
		}
		else
		{
			string canonical = "nexotrain.consist/1 gap=" + m_ConsistDef.GapConfigured().ToString();
			int ci = 0;
			for (ci = 0; ci < m_ConsistDef.Count(); ci++)
			{
				NT_ConsistPieceDef cpiece = m_ConsistDef.Piece(ci);
				if (cpiece)
					canonical = canonical + " " + cpiece.className + ":" + cpiece.length_m.ToString();
			}
			m_ConsistHash = NT_RouteHash.FromText(canonical);
		}
		m_CycleStartMs = GetGame().GetTime();
		m_LastRealMs = m_CycleStartMs;
		m_LastTransformMs = m_CycleStartMs;
		m_TrainElapsedMs = 0;
		if (!SpawnPieces())
		{
			Fail("consist spawn failed");
			CleanupPieces();
			return;
		}
		m_Started = true;
		StartLoot();
		// Wrecks are hidden only when the service runs: a disabled service removes nothing (F7 section 5).
		NT_WreckRemover.Run(m_RouteStem);
		PublishKeyframeToAll(true);
		string info = "[NT] train service started pieces=" + m_Pieces.Count().ToString();
		info = info + " cycleMs=" + m_Profile.CycleMs().ToString();
		info = info + " gapEff=" + m_ConsistDef.GapEff().ToString();
		info = info + " routeHash=" + m_RouteHash.ToString();
		Print(info);
	}

	// Loot start-up creation: depot and crate exist from the start, stores stay lazy.
	void StartLoot()
	{
		if (m_LootStarted)
			return;
		m_LootStarted = true;
		m_LootService = new NT_LootService;
		m_LootService.Init(this);
		m_CrateService = new NT_CrateService;
		m_CrateService.Init(this);
		m_LootService.CreateDepot();
		m_CrateService.CreateCrate();
	}

	// Stop event: the loot reset is evaluated here, once per arrival.
	void OnTrainStop()
	{
		if (m_LootService)
			m_LootService.TryResetAtStop(m_CrateService);
	}

	// Depart event: an open in progress keeps its mutex; the finish check rejects a moving train.
	void OnTrainDepart()
	{
		if (m_StateStore)
			Print("[NT] TRAIN_DEPART lootEpoch=" + m_StateStore.LootEpoch().ToString());
	}

	bool SpawnPieces()
	{
		NT_SampleResult sample = m_Profile.Sample(0);
		m_Pose.SetCycleIndex(0);
		array<ref NT_PiecePose> poses = m_Pose.ComputePoses(sample.leg, sample.sLeg);
		if (poses.Count() != m_ConsistDef.Count())
			return false;
		int flags = ECE_CREATEPHYSICS | ECE_NOPERSISTENCY_WORLD | ECE_NOPERSISTENCY_CHAR;
		int i = 0;
		vector mat[4];
		for (i = 0; i < m_ConsistDef.Count(); i++)
		{
			NT_ConsistPieceDef piece = m_ConsistDef.Piece(i);
			NT_PiecePose pose = poses.Get(i);
			if (!piece || !pose)
				return false;
			Object obj = GetGame().CreateObjectEx(piece.className, pose.pos, flags);
			if (!obj)
				return false;
			NT_Car_Base car = NT_Car_Base.Cast(obj);
			if (!car)
				return false;
			m_Pieces.Insert(car);
			// Transform built inline with the native call (enmath3d.c:150): a script method with
			// an `out vector mat[4]` parameter is the suspected source of the heap corruption.
			Math3D.DirectionAndUpMatrix(pose.dir, Vector(0, 1, 0), mat);
			mat[3] = pose.pos;
			car.SetTransform(mat);
			car.Update();
		}
		return true;
	}

	void CleanupPieces()
	{
		int i = 0;
		for (i = 0; i < m_Pieces.Count(); i++)
		{
			NT_Car_Base car = m_Pieces.Get(i);
			if (car)
				GetGame().ObjectDelete(car);
		}
		m_Pieces.Clear();
	}

	// Track points every `step` metres from the leading end to the tail, at the clock pose.
	// GetPosition() of the pieces is stale outside R_act (they are not moved there), so the
	// loot proximity rules use these points. One profile sample per call; called at stops.
	void FillConsistTrackPoints(array<vector> pts, float step)
	{
		pts.Clear();
		if (!m_Started || !m_Profile || !m_Pose || !m_ConsistDef || step <= 0.0)
			return;
		float total = 0.0;
		int i = 0;
		for (i = 0; i < m_ConsistDef.Count(); i++)
		{
			NT_ConsistPieceDef piece = m_ConsistDef.Piece(i);
			if (piece)
				total = total + piece.length_m;
		}
		if (m_ConsistDef.Count() > 1)
			total = total + m_ConsistDef.GapEff() * (m_ConsistDef.Count() - 1);
		NT_SampleResult sample = m_Profile.Sample(CycleT(m_TrainElapsedMs));
		float d = 0.0;
		vector pos = vector.Zero;
		while (d <= total + 0.001)
		{
			m_Pose.BackWalkPos(sample.leg, sample.sLeg, d, pos);
			pts.Insert(pos);
			d = d + step;
		}
	}

	int CycleT(int elapsedMs)
	{
		int cycle = CycleMs();
		if (cycle <= 0)
			return 0;
		int t = elapsedMs % cycle;
		if (t < 0)
			t = t + cycle;
		return t;
	}

	int TrainNowMs()
	{
		return m_CycleStartMs + m_TrainElapsedMs;
	}

	int Epoch()
	{
		int cycle = CycleMs();
		if (cycle <= 0)
			return 0;
		return m_TrainElapsedMs / cycle;
	}

	vector LeadPosition()
	{
		if (!m_Started || !m_Route || !m_Profile)
			return vector.Zero;
		NT_SampleResult sample = m_Profile.Sample(CycleT(m_TrainElapsedMs));
		NT_EvalResult evalResult = m_Route.Eval(sample.leg, sample.sLeg);
		return evalResult.pos;
	}

	vector LeadPositionAt(int elapsedMs)
	{
		if (!m_Route || !m_Profile)
			return vector.Zero;
		NT_SampleResult sample = m_Profile.Sample(CycleT(elapsedMs));
		NT_EvalResult evalResult = m_Route.Eval(sample.leg, sample.sLeg);
		return evalResult.pos;
	}

	bool AnyPlayerWithin(vector leadPos)
	{
		array<Man> players = new array<Man>;
		GetGame().GetPlayers(players);
		int i = 0;
		for (i = 0; i < players.Count(); i++)
		{
			Man player = players.Get(i);
			if (!player)
				continue;
			if (vector.Distance(player.GetPosition(), leadPos) <= m_RAct)
				return true;
		}
#ifdef NEXOTRAIN_TEST
		if (NT_TestObserverEnabled)
		{
			if (vector.Distance(NT_TestVirtualObserver, leadPos) <= m_RAct)
				return true;
		}
#endif
		return false;
	}

	// Writes the current keyframe of the leading end into every piece. Called on the
	// initial publish and on every keyframe change, and nowhere else.
	void PublishKeyframeToAll(bool initialPublish)
	{
		if (m_Pieces.Count() <= 0 || !m_Profile)
			return;
		int kfIndex = -1;
		int leg = 0;
		float s0 = 0.0;
		float v0 = 0.0;
		float a = 0.0;
		int t0 = 0;
		int phaseInt = 0;
		int dirVal = 1;
		if (!m_Profile.KeyframeAt(CycleT(m_TrainElapsedMs), kfIndex, leg, s0, v0, a, t0, phaseInt, dirVal))
			return;
		int cycleIdx = 0;
		if (CycleMs() > 0)
			cycleIdx = m_TrainElapsedMs / CycleMs();
		int t0Abs = m_CycleStartMs + cycleIdx * CycleMs() + t0;
		int serverNow = TrainNowMs();
		int i = 0;
		for (i = 0; i < m_Pieces.Count(); i++)
		{
			NT_Car_Base car = m_Pieces.Get(i);
			if (!car)
				continue;
			car.NT_PublishKeyframe(leg, s0, v0, a, t0Abs, phaseInt, dirVal, Epoch(), m_RouteHash, m_ConsistHash, i, cycleIdx, m_CycleStartMs);
			m_SetSynchDirtyCount = m_SetSynchDirtyCount + 1;
		}
		m_PubLeg = leg;
		m_PubS0 = s0;
		m_PubV0 = v0;
		m_PubA = a;
		m_PubT0 = t0;
		m_PubT0Abs = t0Abs;
		m_PubPhase = phaseInt;
		m_PubDir = dirVal;
		m_PubCycle = cycleIdx;
		m_LastPublishedTrainMs = serverNow;
		if (!initialPublish && m_HasPublishedKeyframe)
			m_KeyframeChangeCount = m_KeyframeChangeCount + 1;
		m_HasPublishedKeyframe = true;
	}

	void CheckKeyframeChange()
	{
		if (!m_Profile)
			return;
		if (!m_HasPublishedKeyframe)
		{
			PublishKeyframeToAll(true);
			return;
		}
		int kfIndex = -1;
		int leg = 0;
		float s0 = 0.0;
		float v0 = 0.0;
		float a = 0.0;
		int t0 = 0;
		int phaseInt = 0;
		int dirVal = 1;
		if (!m_Profile.KeyframeAt(CycleT(m_TrainElapsedMs), kfIndex, leg, s0, v0, a, t0, phaseInt, dirVal))
			return;
		int cycleIdx = 0;
		if (CycleMs() > 0)
			cycleIdx = m_TrainElapsedMs / CycleMs();
		if (leg != m_PubLeg || t0 != m_PubT0 || cycleIdx != m_PubCycle || phaseInt != m_PubPhase)
			PublishKeyframeToAll(false);
	}

	void ApplyPoses(int elapsedMs)
	{
		NT_Perf.SetActive(true);
		if (!m_WasActive)
		{
			m_PerfWakeTick = true;
			m_PerfWakeBurstT0 = NT_Perf.BeginBurst();
			m_WakePlaced = 0;
			m_HasAppliedPose = false;
		}
		m_LastAppliedMs = elapsedMs;
		NT_SampleResult sample = m_Profile.Sample(CycleT(elapsedMs));
		int cycleIdx = 0;
		if (CycleMs() > 0)
			cycleIdx = elapsedMs / CycleMs();
		// While the train stands still the pose cannot change: skip the transforms and the sweep.
		// SetTransform costs about 0.035 ms per piece (run f7-prof1x), so this saves the dwell time.
		if (m_WakePlaced < 0 && m_WasActive && m_HasAppliedPose && sample.leg == m_AppliedLeg && sample.sLeg == m_AppliedS && cycleIdx == m_AppliedCycle)
		{
			SecEnd(3);
			return;
		}
		m_AppliedLeg = sample.leg;
		m_AppliedS = sample.sLeg;
		m_AppliedCycle = cycleIdx;
		m_HasAppliedPose = true;
		m_Pose.SetCycleIndex(cycleIdx);
		array<ref NT_PiecePose> poses = m_Pose.ComputePoses(sample.leg, sample.sLeg);
		SecEnd(3);
		int i = 0;
		vector mat[4];
		int placeEnd = m_Pieces.Count();
		int crushFrom = -1;
		if (m_WakePlaced >= 0)
		{
			crushFrom = m_WakePlaced;
			placeEnd = m_WakePlaced + NT_WAKE_PIECES_PER_TICK;
			if (placeEnd > m_Pieces.Count())
				placeEnd = m_Pieces.Count();
		}
		for (i = 0; i < placeEnd && i < poses.Count(); i++)
		{
			NT_Car_Base car = m_Pieces.Get(i);
			NT_PiecePose pose = poses.Get(i);
			if (!car || !pose)
				continue;
			// Transform built inline with the native call (enmath3d.c:150): a script method with
			// an `out vector mat[4]` parameter is the suspected source of the heap corruption.
			Math3D.DirectionAndUpMatrix(pose.dir, Vector(0, 1, 0), mat);
			mat[3] = pose.pos;
			car.SetTransform(mat);
			car.Update();
			m_SetTransformCount = m_SetTransformCount + 1;
			NT_Perf.AddSetTransform();
		}
		SecEnd(4);
		if (m_CrateService)
			m_CrateService.FollowCrate();
		SecEnd(5);
		// Front sweep (F5_SPEC sections 1 to 3), after the poses are applied.
		// The trailing end never sweeps: only the leading piece face is used.
		// On the inactive-to-active step the previous face is unknown, so the
		// full body of every piece is wake-crushed instead of swept.
		if (m_FrontSweep && m_ConsistDef && m_Pose)
		{
			int leadIdx = m_Pose.LeadingPieceIndex(sample.leg);
			NT_Car_Base leadCar = PieceAt(leadIdx);
			NT_ConsistPieceDef leadPiece = m_ConsistDef.Piece(leadIdx);
			vector face = vector.Zero;
			vector trackMid = vector.Zero;
			vector dir = Vector(0, 0, 1);
			vector up = Vector(0, 1, 0);
			vector aside = Vector(1, 0, 0);
			float halfLen = 0.0;
			if (m_FrontSweep.ComputeLeadFace(leadCar, leadPiece, face, trackMid, dir, up, aside, halfLen))
			{
				// A reversal swaps the leading end: the previous face belongs to the other end.
				if (leadIdx != m_PrevLeadIdx)
					m_HasPrevLeadFace = false;
				m_PrevLeadIdx = leadIdx;
				if (m_WakePlaced >= 0)
				{
					// Wake ramp (F5_SPEC section 3 v1.2): the batch placed this tick crushes its own
					// volume; the front sweep starts once every piece is placed.
					m_FrontSweep.WakeCrushRange(m_Pieces, m_ConsistDef, crushFrom, placeEnd);
					m_WakePlaced = placeEnd;
					if (m_WakePlaced >= m_Pieces.Count())
						m_WakePlaced = -1;
					m_HasPrevLeadFace = false;
				}
				else if (sample.v > 0.0 && m_HasPrevLeadFace)
				{
					vector moved = face - m_PrevLeadFace;
					m_FrontSweep.Sweep(m_Pose, sample.leg, sample.sLeg, moved.Length() * 1.05 + 0.5, face);
				}
				m_PrevLeadFace = face;
				m_PrevLeadTrackMid = trackMid;
				m_HasPrevLeadFace = true;
			}
		}
		if (m_WakePlaced >= 0 && placeEnd >= m_Pieces.Count())
			m_WakePlaced = -1;
		else if (m_WakePlaced >= 0 && placeEnd > m_WakePlaced)
			m_WakePlaced = placeEnd;
		SecEnd(6);
	}

	// Diagnostic section timers (perfLog only): 0 keyframe, 1 stop sample, 2 lead+active,
	// 3 poses, 4 transforms, 5 crate follow, 6 sweep.
	float m_SecMs[7];
	int m_SecTicks = 0;
	int m_SecT = 0;
	void SecStart()
	{
		m_SecT = TickCount(0);
	}
	void SecEnd(int idx)
	{
		if (!NT_Perf.Enabled())
			return;
		m_SecMs[idx] = m_SecMs[idx] + NT_Perf.TicksToMs(TickCount(m_SecT));
		m_SecT = TickCount(0);
	}
	void SecFlush()
	{
		string line = "[NT] PERF_SECTIONS ticks=" + m_SecTicks.ToString();
		int k = 0;
		for (k = 0; k < 7; k++)
		{
			line = line + " s" + k.ToString() + "=" + m_SecMs[k].ToString();
			m_SecMs[k] = 0;
		}
		Print(line);
		m_SecTicks = 0;
	}

	void Tick()
	{
		int perfT0 = NT_Perf.BeginTick();
		m_PerfWakeTick = false;
		TickBody();
		if (!NT_Perf.Enabled())
			return;
		NT_Perf.EndTick(perfT0);
		if (m_PerfWakeTick)
			NT_Perf.EndBurst("wake", m_PerfWakeBurstT0);
		if (NT_Perf.FlushDue())
		{
			int stores = 0;
			int crateItems = 0;
			if (m_LootService)
				stores = m_LootService.StoreCount();
			if (m_CrateService)
				crateItems = m_CrateService.CrateItemCount();
			NT_Perf.Flush(stores, crateItems);
			SecFlush();
		}
	}

	void TickBody()
	{
		if (!m_Started || m_Failed)
			return;
		if (!GetGame().IsServer())
			return;
		int nowMs = GetGame().GetTime();
		if (m_LastRealMs == 0)
		{
			m_LastRealMs = nowMs;
			m_LastTransformMs = nowMs;
			return;
		}
		int realDelta = nowMs - m_LastRealMs;
		if (realDelta < 0)
			realDelta = 0;
		m_LastRealMs = nowMs;
		if (realDelta > 0)
		{
			float scaled = realDelta * TimeScale();
			m_TrainElapsedMs = m_TrainElapsedMs + (int)scaled;
		}
		// Transforms run on the 50 ms server tick; the clock above advances every frame so
		// a test time scale keeps sub-second clock resolution at the sampling instant.
		if (nowMs - m_LastTransformMs < NT_TICK_MS)
			return;
		m_LastTransformMs = nowMs;
		m_SecTicks = m_SecTicks + 1;
		SecStart();
		CheckKeyframeChange();
		SecEnd(0);
		if (m_CrateService)
			m_CrateService.ProcessPendingDeliver(nowMs);
		// Stop and depart events from the profile sample.
		if (m_Profile)
		{
			NT_SampleResult sample = m_Profile.Sample(CycleT(m_TrainElapsedMs));
			if (sample)
			{
				bool stoppedNow = false;
				if (sample.phase == "DWELL" && sample.v <= 0.0)
					stoppedNow = true;
				if (m_HasPrevSample && stoppedNow && !m_PrevStopped)
					OnTrainStop();
				if (m_HasPrevSample && !stoppedNow && m_PrevStopped)
					OnTrainDepart();
				m_HasPrevSample = true;
				m_PrevStopped = stoppedNow;
				m_PrevSampleV = sample.v;
			}
		}
		SecEnd(1);
		vector leadPos = LeadPosition();
		bool active = AnyPlayerWithin(leadPos);
		SecEnd(2);
		if (!active)
		{
			m_WasActive = false;
			return;
		}
		// Activation and the regular tick both place every piece at the current pose first,
		// so a piece never jumps from a stale pose when a player enters R_act.
		ApplyPoses(m_TrainElapsedMs);
		m_WasActive = true;
		// Lazy stores compare players with the wagon positions, which are stale while the service
		// sleeps and during the wake ramp: only checked once every piece is at the current pose.
		if (m_PrevStopped && m_WakePlaced < 0 && m_LootService)
			m_LootService.TryCreateStoresAtStop();
	}
}
