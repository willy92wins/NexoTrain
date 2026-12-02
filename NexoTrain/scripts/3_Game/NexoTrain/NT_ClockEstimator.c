// NexoTrain client clock, F3C_SPEC section 3 v1.2. Integer milliseconds throughout.
// RPC ids: the high half is 0x4E54 ("NT"), the low half is the clock message number.
// DayZ and vanilla mods use small rpc ids, so 0x4E540001 / 0x4E540002 are unlikely
// to collide with another mod on the same server.
const int NT_RPC_CLOCK_PING = 1314127873;
const int NT_RPC_CLOCK_PONG = 1314127874;

// Client ping / server pong estimator. History is three fixed arrays of 60 kept in
// time order by shifting; nothing here allocates after construction.
class NT_ClockEstimator
{
	static ref NT_ClockEstimator s_Shared;

	int m_HistC[60];
	int m_HistOff[60];
	int m_HistRtt[60];
	int m_Count = 0;
	int m_RatePpm = 0;
	bool m_HasBest = false;
	int m_BestC = 0;
	int m_BestOff = 0;
	bool m_HasOutput = false;
	int m_OutputOff = 0;
	int m_OutputC = 0;
	int m_SampleCount = 0;
	int m_ResetCount = 0;
	int m_LastRtt = 0;

	static NT_ClockEstimator Shared()
	{
		if (!s_Shared)
			s_Shared = new NT_ClockEstimator;
		return s_Shared;
	}

	void Reset()
	{
		m_Count = 0;
		m_RatePpm = 0;
		m_HasBest = false;
		m_BestC = 0;
		m_BestOff = 0;
		m_HasOutput = false;
		m_OutputOff = 0;
		m_OutputC = 0;
		m_SampleCount = 0;
		m_ResetCount = 0;
		m_LastRtt = 0;
	}

	int SampleCount()
	{
		return m_SampleCount;
	}

	int ResetCount()
	{
		return m_ResetCount;
	}

	int RatePpm()
	{
		return m_RatePpm;
	}

	bool HasBest()
	{
		return m_HasBest;
	}

	// Last pong round trip in ms (0 before the first pong), for test evidence logs.
	int LastRtt()
	{
		return m_LastRtt;
	}

	// Offset of the best sample (Target anchor), for test evidence logs.
	int BestOffValue()
	{
		return m_BestOff;
	}

	int BestCValue()
	{
		return m_BestC;
	}

	int AbsI(int v)
	{
		if (v < 0)
			return -v;
		return v;
	}

	int ClampI(int v, int lo, int hi)
	{
		if (v < lo)
			return lo;
		if (v > hi)
			return hi;
		return v;
	}

	// Target(c) of the spec; the caller guarantees a best sample exists.
	int TargetAt(int c)
	{
		int elapsed = c - m_BestC;
		if (elapsed > 60000)
			elapsed = 60000;
		return m_BestOff + (m_RatePpm * elapsed) / 1000000;
	}

	// Index of the min-rtt entry in [startIdx, endIdx); the latest entry wins ties.
	int MinRttIndex(int startIdx, int endIdx)
	{
		int best = -1;
		int i = 0;
		for (i = startIdx; i < endIdx; i++)
		{
			if (best < 0 || m_HistRtt[i] <= m_HistRtt[best])
				best = i;
		}
		return best;
	}

	void OnPong(int clientSendMs, int serverNowMs, int cRecv)
	{
		int rtt = cRecv - clientSendMs;
		if (rtt < 0)
			return;
		int off = serverNowMs + rtt / 2 - cRecv;
		m_LastRtt = rtt;
		m_SampleCount = m_SampleCount + 1;
		if (m_HasBest && AbsI(off - TargetAt(cRecv)) > 2000)
		{
			m_Count = 0;
			m_RatePpm = 0;
			m_HasBest = false;
			m_HasOutput = false;
			m_ResetCount = m_ResetCount + 1;
		}
		if (m_Count >= 60)
		{
			int i = 0;
			for (i = 0; i < 59; i++)
			{
				m_HistC[i] = m_HistC[i + 1];
				m_HistOff[i] = m_HistOff[i + 1];
				m_HistRtt[i] = m_HistRtt[i + 1];
			}
			m_Count = 59;
		}
		m_HistC[m_Count] = cRecv;
		m_HistOff[m_Count] = off;
		m_HistRtt[m_Count] = rtt;
		m_Count = m_Count + 1;
		if (m_Count >= 6)
		{
			int h = m_Count / 2;
			int aIdx = MinRttIndex(0, h);
			int bIdx = MinRttIndex(h, m_Count);
			if (aIdx >= 0 && bIdx >= 0 && m_HistC[bIdx] > m_HistC[aIdx])
			{
				int rate = ((m_HistOff[bIdx] - m_HistOff[aIdx]) * 10000 / (m_HistC[bIdx] - m_HistC[aIdx])) * 100;
				m_RatePpm = ClampI(rate, -20000, 20000);
			}
		}
		int startIdx = m_Count - 10;
		if (startIdx < 0)
			startIdx = 0;
		int bestIdx = MinRttIndex(startIdx, m_Count);
		if (bestIdx >= 0)
		{
			m_HasBest = true;
			m_BestC = m_HistC[bestIdx];
			m_BestOff = m_HistOff[bestIdx];
		}
	}

	// ServerTime(c) of the spec, with the slew bounded to 2 percent of elapsed time.
	// Returns false (unknown) while no best sample exists.
	bool ServerTime(int c, out int serverTime)
	{
		serverTime = c;
		if (!m_HasBest)
			return false;
		int target = TargetAt(c);
		if (!m_HasOutput)
		{
			m_OutputOff = target;
			m_HasOutput = true;
		}
		else
		{
			int step = (c - m_OutputC) / 50;
			m_OutputOff = m_OutputOff + ClampI(target - m_OutputOff, -step, step);
		}
		m_OutputC = c;
		serverTime = c + m_OutputOff;
		return true;
	}
}

// Server half of the clock RPC, kept apart from DayZGame so tests can call it.
class NT_ClockServer
{
	// The pong echoes clientSendMs (the handler copies it into the pong param) and
	// stamps serverNowMs with the current server time.
	static void MakePong(int clientSendMs, out int serverNowMs)
	{
		serverNowMs = GetGame().GetTime();
	}
}

modded class DayZGame
{
	override void OnRPC(PlayerIdentity sender, Object target, int rpc_type, ParamsReadContext ctx)
	{
		super.OnRPC(sender, target, rpc_type, ctx);
		if (rpc_type == NT_RPC_CLOCK_PING)
		{
			if (!GetGame().IsServer())
				return;
			if (!sender || !ctx)
				return;
			Param1<int> pingParam = new Param1<int>(0);
			if (!ctx.Read(pingParam))
				return;
			int serverNowMs = 0;
			NT_ClockServer.MakePong(pingParam.param1, serverNowMs);
			Param2<int, int> pongParam = new Param2<int, int>(pingParam.param1, serverNowMs);
			GetGame().RPCSingleParam(null, NT_RPC_CLOCK_PONG, pongParam, false, sender);
			return;
		}
		if (rpc_type == NT_RPC_CLOCK_PONG)
		{
			if (GetGame().IsServer())
				return;
			if (!ctx)
				return;
			Param2<int, int> recvParam = new Param2<int, int>(0, 0);
			if (!ctx.Read(recvParam))
				return;
			NT_ClockEstimator.Shared().OnPong(recvParam.param1, recvParam.param2, GetGame().GetTime());
		}
	}
}
