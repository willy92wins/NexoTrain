// NexoTrain performance instrumentation (F7 spec section 1).
// TickCount calibration, per-window histograms, 10 s CSV rows and one row per burst.
// The per-tick path allocates nothing: histograms and counters are member arrays
// created once in Enable, and the tick itself only adds ints and floats.
class NT_PerfHistogram
{
	static const int BIN_COUNT = 2000;
	static const float BIN_MS = 0.005;

	ref array<int> m_Bins;
	int m_Overflow = 0;
	int m_Count = 0;
	float m_SumMs = 0.0;
	float m_MaxMs = 0.0;
	int m_SetTransforms = 0;
	int m_Sweeps = 0;
	int m_SweepCandidates = 0;

	void Init()
	{
		m_Bins = new array<int>;
		int i = 0;
		for (i = 0; i < BIN_COUNT; i++)
			m_Bins.Insert(0);
		Reset();
	}

	void Reset()
	{
		if (!m_Bins)
			return;
		int i = 0;
		for (i = 0; i < BIN_COUNT; i++)
			m_Bins.Set(i, 0);
		m_Overflow = 0;
		m_Count = 0;
		m_SumMs = 0.0;
		m_MaxMs = 0.0;
		m_SetTransforms = 0;
		m_Sweeps = 0;
		m_SweepCandidates = 0;
	}

	void Add(float ms)
	{
		if (!m_Bins)
			return;
		if (ms < 0.0)
			ms = 0.0;
		m_Count = m_Count + 1;
		m_SumMs = m_SumMs + ms;
		if (ms > m_MaxMs)
			m_MaxMs = ms;
		int bin = (int)(ms / BIN_MS);
		if (bin < 0)
			bin = 0;
		if (bin >= BIN_COUNT)
		{
			m_Overflow = m_Overflow + 1;
			return;
		}
		m_Bins.Set(bin, m_Bins.Get(bin) + 1);
	}

	float MeanMs()
	{
		if (m_Count <= 0)
			return 0.0;
		return m_SumMs / (float)m_Count;
	}

	// Nearest-rank p99 over the fixed bins; overflow is reported at the 10 ms edge.
	float P99Ms()
	{
		if (m_Count <= 0)
			return 0.0;
		int target = m_Count * 99 / 100;
		if (target < 1)
			target = 1;
		int acc = 0;
		int i = 0;
		for (i = 0; i < BIN_COUNT; i++)
		{
			acc = acc + m_Bins.Get(i);
			if (acc >= target)
				return ((float)i + 0.5) * BIN_MS;
		}
		return (float)BIN_COUNT * BIN_MS;
	}

	float MaxMs()
	{
		return m_MaxMs;
	}

	int Count()
	{
		return m_Count;
	}
}

class NT_Perf
{
	// Mode indices: 0 is asleep, 1 is active. Burst names use the fixed list below.
	static const int MODE_ASLEEP = 0;
	static const int MODE_ACTIVE = 1;

	static ref NT_PerfHistogram s_WindowAsleep;
	static ref NT_PerfHistogram s_WindowActive;
	static ref NT_PerfHistogram s_CumAsleep;
	static ref NT_PerfHistogram s_CumActive;

	static bool s_Enabled = false;
	static bool s_Calibrated = false;
	static float s_TicksPerMs = 1.0;
	static int s_WindowMs = 10000;
	static string s_RunId = "f7-default";
	static int s_CurrentMode = MODE_ASLEEP;
	static int s_LastFlushMs = 0;
	static int s_EntityCount = 0;

	static ref array<string> s_BurstNames;
	static ref array<int> s_BurstCounts;
	static ref array<float> s_BurstLastMs;
	static ref array<float> s_BurstMaxMs;

	static void InitBursts()
	{
		s_BurstNames = new array<string>;
		s_BurstNames.Insert("wake");
		s_BurstNames.Insert("store");
		s_BurstNames.Insert("crate");
		s_BurstNames.Insert("route_load");
		s_BurstCounts = new array<int>;
		s_BurstLastMs = new array<float>;
		s_BurstMaxMs = new array<float>;
		int i = 0;
		for (i = 0; i < 4; i++)
		{
			s_BurstCounts.Insert(0);
			s_BurstLastMs.Insert(0.0);
			s_BurstMaxMs.Insert(0.0);
		}
	}

	static int BurstIndex(string name)
	{
		if (!s_BurstNames)
			return -1;
		int i = 0;
		for (i = 0; i < s_BurstNames.Count(); i++)
		{
			if (s_BurstNames.Get(i) == name)
				return i;
		}
		return -1;
	}

	static bool Enabled()
	{
		return s_Enabled;
	}

	static int WindowMs()
	{
		return s_WindowMs;
	}

	static float TicksToMs(int ticks)
	{
		if (s_TicksPerMs <= 0.0)
			return 0.0;
		return ticks / s_TicksPerMs;
	}

	static float TicksPerMs()
	{
		return s_TicksPerMs;
	}

	static string CsvPath()
	{
		return "$profile:NexoTrain/perf/" + s_RunId + ".csv";
	}

	// Five windows of 200 ms of GetGame().GetTime(); ticksPerMs is the median of
	// ticks / elapsedMs over the five. The busy wait blocks once, on Enable only.
	static float Calibrate()
	{
		if (!s_WindowAsleep)
			s_WindowAsleep = new NT_PerfHistogram;
		if (!s_CumAsleep)
			s_CumAsleep = new NT_PerfHistogram;
		if (!s_CumActive)
			s_CumActive = new NT_PerfHistogram;
		if (!s_WindowActive)
			s_WindowActive = new NT_PerfHistogram;
		if (!s_WindowAsleep.m_Bins)
			s_WindowAsleep.Init();
		if (!s_WindowActive.m_Bins)
			s_WindowActive.Init();
		if (!s_CumAsleep.m_Bins)
			s_CumAsleep.Init();
		if (!s_CumActive.m_Bins)
			s_CumActive.Init();
		ref array<float> ratios = new array<float>;
		int w = 0;
		for (w = 0; w < 5; w++)
		{
			int startMs = GetGame().GetTime();
			int t0 = TickCount(0);
			while (GetGame().GetTime() - startMs < 200)
			{
			}
			int ticks = TickCount(t0);
			int elapsed = GetGame().GetTime() - startMs;
			float ratio = 0.0;
			if (elapsed > 0)
				ratio = (float)ticks / (float)elapsed;
			ratios.Insert(ratio);
		}
		// Median of five: sort the five and take the middle one.
		int a = 0;
		int b = 0;
		for (a = 0; a < 5; a++)
		{
			for (b = a + 1; b < 5; b++)
			{
				if (ratios.Get(b) < ratios.Get(a))
				{
					float tmp = ratios.Get(a);
					ratios.Set(a, ratios.Get(b));
					ratios.Set(b, tmp);
				}
			}
		}
		float median = ratios.Get(2);
		if (median <= 0.0)
			median = 1.0;
		s_TicksPerMs = median;
		s_Calibrated = true;
		string line = "[NT] PERF_CALIBRATION s0=" + ratios.Get(0).ToString();
		line = line + " s1=" + ratios.Get(1).ToString() + " s2=" + ratios.Get(2).ToString();
		line = line + " s3=" + ratios.Get(3).ToString() + " s4=" + ratios.Get(4).ToString();
		line = line + " median=" + median.ToString() + " ticksPerMs=" + s_TicksPerMs.ToString();
		Print(line);
		return median;
	}

	static void WriteHeader()
	{
		FileHandle handle = OpenFile(CsvPath(), FileMode.WRITE);
		if (handle == 0)
			return;
		string header = "realMs,mode,ticks,meanMs,p99Ms,maxMs,setTransforms,sweeps,sweepCandidates,ntEntities,storeCount,crateItems";
		FPrintln(handle, header);
		CloseFile(handle);
	}

	static void Enable(string runId, int windowS)
	{
		if (s_Enabled)
			return;
		if (runId != "")
			s_RunId = runId;
		if (windowS > 0)
			s_WindowMs = windowS * 1000;
		MakeDirectory("$profile:NexoTrain");
		MakeDirectory("$profile:NexoTrain/perf");
		InitBursts();
		Calibrate();
		WriteHeader();
		s_LastFlushMs = GetGame().GetTime();
		s_CurrentMode = MODE_ASLEEP;
		s_Enabled = true;
	}

	// Live count of NT_* instances, updated by the script constructors and destructors.
	static void RegisterEntityDelta(int delta)
	{
		s_EntityCount = s_EntityCount + delta;
	}

	static int CurrentEntities()
	{
		return s_EntityCount;
	}

	static NT_PerfHistogram WindowHist(int mode)
	{
		if (mode == MODE_ACTIVE)
			return s_WindowActive;
		return s_WindowAsleep;
	}

	static NT_PerfHistogram CumHist(int mode)
	{
		if (mode == MODE_ACTIVE)
			return s_CumActive;
		return s_CumAsleep;
	}

	// Called at the top of the service tick. Returns 0 when disabled.
	static int BeginTick()
	{
		s_CurrentMode = MODE_ASLEEP;
		if (!s_Enabled)
			return 0;
		return TickCount(0);
	}

	static void SetActive(bool active)
	{
		if (active)
			s_CurrentMode = MODE_ACTIVE;
	}

	static void EndTick(int t0)
	{
		if (!s_Enabled)
			return;
		int ticks = TickCount(t0);
		float ms = (float)ticks / s_TicksPerMs;
		NT_PerfHistogram win = WindowHist(s_CurrentMode);
		NT_PerfHistogram cum = CumHist(s_CurrentMode);
		win.Add(ms);
		cum.Add(ms);
	}

	// Window counters. They land on the mode that is current at the call.
	static void AddSetTransform()
	{
		if (!s_Enabled)
			return;
		NT_PerfHistogram win = WindowHist(s_CurrentMode);
		win.m_SetTransforms = win.m_SetTransforms + 1;
		NT_PerfHistogram cum = CumHist(s_CurrentMode);
		cum.m_SetTransforms = cum.m_SetTransforms + 1;
	}

	static void AddSweep(int candidates)
	{
		if (!s_Enabled)
			return;
		NT_PerfHistogram win = WindowHist(s_CurrentMode);
		win.m_Sweeps = win.m_Sweeps + 1;
		win.m_SweepCandidates = win.m_SweepCandidates + candidates;
		NT_PerfHistogram cum = CumHist(s_CurrentMode);
		cum.m_Sweeps = cum.m_Sweeps + 1;
		cum.m_SweepCandidates = cum.m_SweepCandidates + candidates;
	}

	static void AddSweepCandidates(int candidates)
	{
		if (!s_Enabled)
			return;
		NT_PerfHistogram win = WindowHist(s_CurrentMode);
		win.m_SweepCandidates = win.m_SweepCandidates + candidates;
		NT_PerfHistogram cum = CumHist(s_CurrentMode);
		cum.m_SweepCandidates = cum.m_SweepCandidates + candidates;
	}

	static bool FlushDue()
	{
		if (!s_Enabled)
			return false;
		return GetGame().GetTime() - s_LastFlushMs >= s_WindowMs;
	}

	static void WriteCsvRow(string modeName, NT_PerfHistogram hist, int storeCount, int crateItems)
	{
		string line = GetGame().GetTime().ToString() + "," + modeName;
		line = line + "," + hist.Count().ToString();
		line = line + "," + hist.MeanMs().ToString();
		line = line + "," + hist.P99Ms().ToString();
		line = line + "," + hist.MaxMs().ToString();
		line = line + "," + hist.m_SetTransforms.ToString();
		line = line + "," + hist.m_Sweeps.ToString();
		line = line + "," + hist.m_SweepCandidates.ToString();
		line = line + "," + s_EntityCount.ToString();
		line = line + "," + storeCount.ToString() + "," + crateItems.ToString();
		FileHandle handle = OpenFile(CsvPath(), FileMode.APPEND);
		if (handle != 0)
		{
			FPrintln(handle, line);
			CloseFile(handle);
		}
	}

	// Flushes every mode that received ticks in the last window, then resets its histogram.
	static void Flush(int storeCount, int crateItems)
	{
		if (!s_Enabled)
			return;
		int now = GetGame().GetTime();
		if (s_WindowAsleep && s_WindowAsleep.Count() > 0)
		{
			WriteCsvRow("asleep", s_WindowAsleep, storeCount, crateItems);
			s_WindowAsleep.Reset();
		}
		if (s_WindowActive && s_WindowActive.Count() > 0)
		{
			WriteCsvRow("active", s_WindowActive, storeCount, crateItems);
			s_WindowActive.Reset();
		}
		s_LastFlushMs = now;
	}

	static int BeginBurst()
	{
		if (!s_Enabled)
			return 0;
		return TickCount(0);
	}

	// One row per burst occurrence, mode burst_<name>. storeCount and crateItems are
	// not sampled on the burst path and are written as -1.
	static void EndBurst(string name, int t0)
	{
		if (!s_Enabled)
			return;
		int ticks = TickCount(t0);
		float ms = (float)ticks / s_TicksPerMs;
		int idx = BurstIndex(name);
		if (idx >= 0)
		{
			s_BurstCounts.Set(idx, s_BurstCounts.Get(idx) + 1);
			s_BurstLastMs.Set(idx, ms);
			if (ms > s_BurstMaxMs.Get(idx))
				s_BurstMaxMs.Set(idx, ms);
		}
		string modeName = "burst_" + name;
		string line = GetGame().GetTime().ToString() + "," + modeName;
		line = line + ",1," + ms.ToString() + "," + ms.ToString() + "," + ms.ToString();
		line = line + ",0,0,0," + s_EntityCount.ToString() + ",-1,-1";
		FileHandle handle = OpenFile(CsvPath(), FileMode.APPEND);
		if (handle != 0)
		{
			FPrintln(handle, line);
			CloseFile(handle);
		}
	}

	// Cumulative statistics used by the runner to evaluate a mode.
	static void ResetCumulative()
	{
		if (s_CumAsleep)
			s_CumAsleep.Reset();
		if (s_CumActive)
			s_CumActive.Reset();
	}

	static int CumCount(int mode)
	{
		NT_PerfHistogram hist = CumHist(mode);
		if (!hist)
			return 0;
		return hist.Count();
	}

	static float CumMeanMs(int mode)
	{
		NT_PerfHistogram hist = CumHist(mode);
		if (!hist)
			return 0.0;
		return hist.MeanMs();
	}

	static float CumP99Ms(int mode)
	{
		NT_PerfHistogram hist = CumHist(mode);
		if (!hist)
			return 0.0;
		return hist.P99Ms();
	}

	static float CumMaxMs(int mode)
	{
		NT_PerfHistogram hist = CumHist(mode);
		if (!hist)
			return 0.0;
		return hist.MaxMs();
	}

	static int CumSetTransforms(int mode)
	{
		NT_PerfHistogram hist = CumHist(mode);
		if (!hist)
			return 0;
		return hist.m_SetTransforms;
	}

	static int CumSweeps(int mode)
	{
		NT_PerfHistogram hist = CumHist(mode);
		if (!hist)
			return 0;
		return hist.m_Sweeps;
	}

	static int CumSweepCandidates(int mode)
	{
		NT_PerfHistogram hist = CumHist(mode);
		if (!hist)
			return 0;
		return hist.m_SweepCandidates;
	}

	static int BurstCount(string name)
	{
		int idx = BurstIndex(name);
		if (idx < 0)
			return 0;
		return s_BurstCounts.Get(idx);
	}

	static float BurstLastMs(string name)
	{
		int idx = BurstIndex(name);
		if (idx < 0)
			return 0.0;
		return s_BurstLastMs.Get(idx);
	}

	static float BurstMaxMs(string name)
	{
		int idx = BurstIndex(name);
		if (idx < 0)
			return 0.0;
		return s_BurstMaxMs.Get(idx);
	}
}
