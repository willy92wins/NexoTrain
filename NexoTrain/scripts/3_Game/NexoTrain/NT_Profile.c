// NexoTrain motion profile. Stops, keyframes and cyclic sampling.
class NT_Stop
{
	int leg = 0;
	float sLeg = 0.0;
	float dwell = 0.0;
	bool isReversal = false;
	bool isCycleEnd = false;
	int stationIndex = -1;
	int tMs = -1;
}
class NT_Keyframe
{
	int leg = 0;
	float s0 = 0.0;
	float v0 = 0.0;
	float a = 0.0;
	int t0 = 0;
	string phase = "DWELL";
	int dir = 1;
}
class NT_SampleResult
{
	int leg = 0;
	float sLeg = 0.0;
	float v = 0.0;
	string phase = "DWELL";
}
class NT_Profile
{
	ref NT_Route m_Route;
	ref NT_ConfigData m_Cfg;
	ref array<ref NT_Stop> m_Stops = new array<ref NT_Stop>;
	ref array<ref NT_Keyframe> m_Keyframes = new array<ref NT_Keyframe>;
	int m_CycleMs = 0;
	int m_Cursor = 0;
	int m_CursorRawMs = 0;
	bool m_CursorValid = false;
	int m_BuildTimeMs = 0;

	bool Build(NT_Route route, NT_ConfigData cfg)
	{
		m_Route = route;
		m_Cfg = cfg;
		m_Stops.Clear();
		m_Keyframes.Clear();
		m_CycleMs = 0;
		m_BuildTimeMs = 0;
		m_Cursor = 0;
		m_CursorValid = false;
		if (!m_Route || !m_Cfg)
			return false;
		if (m_Route.LegCount() <= 0)
			return false;
		if (!BuildStops())
			return false;
		int runStartLeg = 0;
		float runStartS = 0.0;
		int stopIdx = 0;
		for (stopIdx = 0; stopIdx < m_Stops.Count(); stopIdx++)
		{
			NT_Stop stop = m_Stops.Get(stopIdx);
			float runDist = TravelDistance(runStartLeg, runStartS, stop.leg, stop.sLeg);
			BuildRun(runStartLeg, runStartS, stop, runDist);
			if (stop.isCycleEnd)
				break;
			if (stop.isReversal)
			{
				runStartLeg = stop.leg + 1;
				if (runStartLeg >= m_Route.LegCount())
					runStartLeg = 0;
				runStartS = 0.0;
			}
			else
			{
				runStartLeg = stop.leg;
				runStartS = stop.sLeg;
			}
		}
		m_CycleMs = m_BuildTimeMs;
		ResetCursor();
		if (m_CycleMs <= 0)
			return false;
		if (m_Keyframes.Count() <= 0)
			return false;
		return true;
	}
	int CycleMs()
	{
		return m_CycleMs;
	}
	int StopCount()
	{
		return m_Stops.Count();
	}
	//! Stops defined by F2_SPEC section 3 (station, terminal, maneuver); excludes the zero-dwell cycle-end rest.
	int SpecStopCount()
	{
		int count = 0;
		int i = 0;
		for (i = 0; i < m_Stops.Count(); i++)
		{
			NT_Stop st = m_Stops.Get(i);
			if (st.isCycleEnd && !st.isReversal && st.stationIndex < 0)
				continue;
			count = count + 1;
		}
		return count;
	}
	int KeyframeCount()
	{
		return m_Keyframes.Count();
	}
	NT_Stop GetStop(int index)
	{
		if (index < 0 || index >= m_Stops.Count())
			return null;
		return m_Stops.Get(index);
	}
	NT_Keyframe GetKeyframe(int index)
	{
		if (index < 0 || index >= m_Keyframes.Count())
			return null;
		return m_Keyframes.Get(index);
	}
	float TravelDistance(int startLeg, float startS, int endLeg, float endS)
	{
		int n = m_Route.LegCount();
		if (n <= 0)
			return 0.0;
		float dist = 0.0;
		int cur = startLeg;
		float curS = startS;
		int guard = 0;
		for (guard = 0; guard <= n; guard++)
		{
			if (cur == endLeg)
			{
				dist = dist + (endS - curS);
				return dist;
			}
			dist = dist + (m_Route.LegLength(cur) - curS);
			cur = cur + 1;
			if (cur >= n)
				cur = 0;
			curS = 0.0;
		}
		return dist;
	}
	bool StationInReversalWindow(NT_Leg leg, NT_Station station, float consistLen)
	{
		int dirSign = 1;
		if (leg.to < leg.from)
			dirSign = -1;
		float behind = (leg.to - station.s) * dirSign;
		if (behind < 0.0)
			return false;
		if (behind > consistLen)
			return false;
		return true;
	}
	bool BuildStops()
	{
		m_Stops.Clear();
		int n = m_Route.LegCount();
		NT_RouteData data = m_Route.Data();
		if (!data)
			return false;
		float consistLen = m_Route.ConsistLength();
		bool wantStations = false;
		if (m_Cfg.stopMode == "all")
			wantStations = true;
		int i = 0;
		for (i = 0; i < n; i++)
		{
			NT_Leg leg = m_Route.GetLeg(i);
			if (!leg)
				continue;
			bool reversal = m_Route.IsReversal(i);
			if (wantStations && data.stations)
			{
				ref array<ref NT_Stop> legStops = new array<ref NT_Stop>;
				int si = 0;
				for (si = 0; si < data.stations.Count(); si++)
				{
					NT_Station station = data.stations.Get(si);
					if (!station)
						continue;
					if (!station.stop)
						continue;
					if (station.poly != leg.poly)
						continue;
					float rangeLo = leg.from;
					float rangeHi = leg.to;
					if (rangeHi < rangeLo)
					{
						float tmp = rangeLo;
						rangeLo = rangeHi;
						rangeHi = tmp;
					}
					if (station.s <= rangeLo || station.s >= rangeHi)
						continue;
					if (reversal && StationInReversalWindow(leg, station, consistLen))
						continue;
					NT_Stop st = new NT_Stop;
					st.leg = i;
					st.sLeg = (station.s - leg.from) * m_Route.LegDir(i);
					st.dwell = station.dwell;
					st.isReversal = false;
					st.isCycleEnd = false;
					st.stationIndex = si;
					InsertStopSorted(legStops, st);
				}
				int li = 0;
				for (li = 0; li < legStops.Count(); li++)
					m_Stops.Insert(legStops.Get(li));
			}
			if (reversal)
			{
				float dwell = m_Cfg.dwellManeuver;
				int termStation = -1;
				if (data.stations)
				{
					int ri = 0;
					for (ri = 0; ri < data.stations.Count(); ri++)
					{
						NT_Station rst = data.stations.Get(ri);
						if (!rst)
							continue;
						if (!rst.stop)
							continue;
						if (rst.poly != leg.poly)
							continue;
						if (StationInReversalWindow(leg, rst, consistLen))
						{
							dwell = m_Cfg.dwellTerminal;
							termStation = ri;
							break;
						}
					}
				}
				NT_Stop revStop = new NT_Stop;
				revStop.leg = i;
				revStop.sLeg = m_Route.LegLength(i);
				revStop.dwell = dwell;
				revStop.isReversal = true;
				revStop.isCycleEnd = false;
				revStop.stationIndex = termStation;
				m_Stops.Insert(revStop);
			}
		}
		if (n > 0 && !m_Route.IsReversal(n - 1))
		{
			NT_Stop endStop = new NT_Stop;
			endStop.leg = n - 1;
			endStop.sLeg = m_Route.LegLength(n - 1);
			endStop.dwell = 0.0;
			endStop.isReversal = false;
			endStop.isCycleEnd = true;
			endStop.stationIndex = -1;
			m_Stops.Insert(endStop);
		}
		else if (m_Stops.Count() > 0)
		{
			NT_Stop lastStop = m_Stops.Get(m_Stops.Count() - 1);
			if (lastStop && lastStop.isReversal && lastStop.leg == n - 1)
				lastStop.isCycleEnd = true;
		}
		return true;
	}
	void InsertStopSorted(array<ref NT_Stop> list, NT_Stop st)
	{
		int i = 0;
		for (i = 0; i < list.Count(); i++)
		{
			NT_Stop cur = list.Get(i);
			if (cur && st.sLeg < cur.sLeg)
			{
				list.InsertAt(st, i);
				return;
			}
		}
		list.Insert(st);
	}
	int CeilMs(float totalMs)
	{
		int ms = (int)totalMs;
		if ((float)ms < totalMs)
			ms = ms + 1;
		return ms;
	}
	float SolveDt(float v, float a, float dist)
	{
		if (dist <= 0.0)
			return 0.0;
		if (a == 0.0)
		{
			if (v <= 0.0)
				return 0.0;
			return dist / v;
		}
		float disc = v * v + 2.0 * a * dist;
		if (disc < 0.0)
			disc = 0.0;
		float root = Math.Sqrt(disc);
		return (-v + root) / a;
	}
	void PushKeyframe(int leg, float s, float v, float a, string phase)
	{
		NT_Keyframe kf = new NT_Keyframe;
		kf.leg = leg;
		kf.s0 = s;
		kf.v0 = v;
		kf.a = a;
		kf.t0 = m_BuildTimeMs;
		kf.phase = phase;
		kf.dir = m_Route.LegDir(leg);
		m_Keyframes.Insert(kf);
	}
	//! Distance along the itinerary from (leg, s) to the stop point, summed leg by leg.
	float DistToStop(int leg, float s, NT_Stop stop)
	{
		if (leg == stop.leg && s <= stop.sLeg)
			return stop.sLeg - s;
		float dist = m_Route.LegLength(leg) - s;
		int cur = leg + 1;
		int guard = 0;
		for (guard = 0; guard < m_Route.LegCount(); guard++)
		{
			if (cur >= m_Route.LegCount())
				cur = 0;
			if (cur == stop.leg)
				return dist + stop.sLeg;
			dist = dist + m_Route.LegLength(cur);
			cur = cur + 1;
		}
		return dist;
	}
	void BuildRun(int startLeg, float startS, NT_Stop stop, float runDist)
	{
		if (runDist <= 0.000001)
		{
			stop.tMs = m_BuildTimeMs;
			if (stop.dwell > 0.0)
			{
				PushKeyframe(stop.leg, stop.sLeg, 0.0, 0.0, "DWELL");
				m_BuildTimeMs = m_BuildTimeMs + CeilMs(stop.dwell * 1000.0);
			}
			return;
		}
		float accelDistFull = (m_Cfg.vmax * m_Cfg.vmax) / (2.0 * m_Cfg.accel);
		float brakeDistFull = (m_Cfg.vmax * m_Cfg.vmax) / (2.0 * m_Cfg.brake);
		float accelEnd = 0.0;
		float cruiseEnd = 0.0;
		float cruiseDist = 0.0;
		if (runDist >= accelDistFull + brakeDistFull)
		{
			accelEnd = accelDistFull;
			cruiseDist = runDist - accelDistFull - brakeDistFull;
			cruiseEnd = accelEnd + cruiseDist;
		}
		else
		{
			float vp = Math.Sqrt(2.0 * runDist * m_Cfg.accel * m_Cfg.brake / (m_Cfg.accel + m_Cfg.brake));
			accelEnd = (vp * vp) / (2.0 * m_Cfg.accel);
			cruiseDist = 0.0;
			cruiseEnd = accelEnd;
		}
		int leg = startLeg;
		float s = startS;
		float v = 0.0;
		float x = 0.0;
		string phase = "ACCEL";
		float a = m_Cfg.accel;
		PushKeyframe(leg, s, v, a, phase);
		int guard = 0;
		for (guard = 0; guard < 2000000; guard++)
		{
			float legLen = m_Route.LegLength(leg);
			float pieceCap = legLen - s;
			if (pieceCap < 0.0)
				pieceCap = 0.0;
			// Remaining distance is measured leg-locally to the stop point: a cumulative float
			// over a multi-km run drifts by centimetres and makes the brake start late.
			float remRun = DistToStop(leg, s, stop);
			if (remRun < 0.0)
				remRun = 0.0;
			float pieceDist = pieceCap;
			if (remRun < pieceDist)
				pieceDist = remRun;
			float phaseRem = remRun;
			if (phase == "ACCEL")
				phaseRem = accelEnd - x;
			else if (phase == "CRUISE")
				phaseRem = remRun - brakeDistFull;
			bool legEvent = false;
			bool phaseEvent = false;
			float eventDist = pieceDist;
			if (phaseRem < eventDist)
				eventDist = phaseRem;
			if (eventDist < 0.0)
				eventDist = 0.0;
			// A stop at a leg end (reversal) must end the run, not open a new leg: in BRAKE_STATION
			// the leg end and the stop point are treated as one event within 0.01 m of float error.
			float eventTol = 0.000001;
			if (phase == "BRAKE_STATION")
				eventTol = 0.01;
			if (pieceDist <= phaseRem + eventTol)
				legEvent = true;
			if (phaseRem <= pieceDist + eventTol)
				phaseEvent = true;
			if (phase == "BRAKE_STATION" && phaseEvent)
				eventDist = phaseRem;
			if (eventDist <= 0.000001)
			{
				if (phaseEvent && phase == "BRAKE_STATION")
				{
					stop.tMs = m_BuildTimeMs;
					if (stop.dwell > 0.0)
					{
						PushKeyframe(stop.leg, stop.sLeg, 0.0, 0.0, "DWELL");
						m_BuildTimeMs = m_BuildTimeMs + CeilMs(stop.dwell * 1000.0);
					}
					return;
				}
				if (phaseEvent && phase != "BRAKE_STATION")
				{
					if (phase == "ACCEL")
					{
						if (cruiseDist > 0.000001)
						{
							phase = "CRUISE";
							a = 0.0;
						}
						else
						{
							phase = "BRAKE_STATION";
							a = -m_Cfg.brake;
						}
					}
					else if (phase == "CRUISE")
					{
						phase = "BRAKE_STATION";
						a = -m_Cfg.brake;
					}
					PushKeyframe(leg, s, v, a, phase);
					continue;
				}
				if (legEvent)
				{
					leg = leg + 1;
					if (leg >= m_Route.LegCount())
						leg = 0;
					s = 0.0;
					PushKeyframe(leg, s, v, a, phase);
					continue;
				}
				break;
			}
			float dtExact = SolveDt(v, a, eventDist);
			// The final brake-to-rest is timed from the speed (v / brake): solving the distance
			// quadratic near its vertex amplifies float32 error in the remaining distance.
			if (phase == "BRAKE_STATION" && phaseEvent)
				dtExact = v / m_Cfg.brake;
			int tNext = m_BuildTimeMs + CeilMs(dtExact * 1000.0);
			if (tNext <= m_BuildTimeMs)
				tNext = m_BuildTimeMs + 1;
			float dtq = (float)(tNext - m_BuildTimeMs) * 0.001;
			float travelled = v * dtq + 0.5 * a * dtq * dtq;
			float sEval = s + travelled;
			float vEval = v + a * dtq;
			x = x + travelled;
			if (phase == "BRAKE_STATION" && phaseEvent)
			{
				m_BuildTimeMs = tNext;
				stop.tMs = tNext;
				s = stop.sLeg;
				v = 0.0;
				if (stop.dwell > 0.0)
				{
					PushKeyframe(stop.leg, stop.sLeg, 0.0, 0.0, "DWELL");
					m_BuildTimeMs = m_BuildTimeMs + CeilMs(stop.dwell * 1000.0);
				}
				return;
			}
			if (legEvent)
			{
				float pieceEndS = s + pieceDist;
				leg = leg + 1;
				if (leg >= m_Route.LegCount())
					leg = 0;
				// F2_SPEC section 4: a keyframe opened at a leg boundary starts at s0 = 0.
				s = 0.0;
			}
			else
			{
				s = sEval;
			}
			v = vEval;
			if (v < 0.0)
				v = 0.0;
			if (v > m_Cfg.vmax)
				v = m_Cfg.vmax;
			if (phaseEvent)
			{
				if (phase == "ACCEL")
				{
					if (cruiseDist > 0.000001)
					{
						phase = "CRUISE";
						a = 0.0;
						// CRUISE runs at vmax exactly; the ms-rounded accel end can overshoot it.
						v = m_Cfg.vmax;
					}
					else
					{
						phase = "BRAKE_STATION";
						a = -m_Cfg.brake;
					}
				}
				else if (phase == "CRUISE")
				{
					phase = "BRAKE_STATION";
					a = -m_Cfg.brake;
				}
			}
			m_BuildTimeMs = tNext;
			PushKeyframe(leg, s, v, a, phase);
		}
		stop.tMs = m_BuildTimeMs;
	}
	int WrapTime(int tMs)
	{
		if (m_CycleMs <= 0)
			return 0;
		int wrapped = tMs % m_CycleMs;
		if (wrapped < 0)
			wrapped = wrapped + m_CycleMs;
		return wrapped;
	}
	int FindKeyframeBinary(int tMs)
	{
		int count = m_Keyframes.Count();
		if (count <= 0)
			return 0;
		int lo = 0;
		int hi = count - 1;
		int found = 0;
		while (lo <= hi)
		{
			int mid = (lo + hi) / 2;
			NT_Keyframe kf = m_Keyframes.Get(mid);
			if (kf && kf.t0 <= tMs)
			{
				found = mid;
				lo = mid + 1;
			}
			else
			{
				hi = mid - 1;
			}
		}
		return found;
	}
	NT_SampleResult EvaluateKeyframe(NT_Keyframe kf, int tMs)
	{
		NT_SampleResult result = new NT_SampleResult;
		if (!kf)
			return result;
		float dt = (float)(tMs - kf.t0) * 0.001;
		if (dt < 0.0)
			dt = 0.0;
		float sLeg = kf.s0 + kf.v0 * dt + kf.a * dt * dt * 0.5;
		float v = kf.v0 + kf.a * dt;
		if (v < 0.0)
			v = 0.0;
		if (m_Cfg && v > m_Cfg.vmax)
			v = m_Cfg.vmax;
		float legLen = 0.0;
		if (m_Route)
			legLen = m_Route.LegLength(kf.leg);
		if (sLeg < 0.0)
			sLeg = 0.0;
		if (sLeg > legLen)
			sLeg = legLen;
		result.leg = kf.leg;
		result.sLeg = sLeg;
		result.v = v;
		result.phase = kf.phase;
		return result;
	}
	static int PhaseInt(string phase)
	{
		if (phase == "ACCEL")
			return 1;
		if (phase == "CRUISE")
			return 2;
		if (phase == "BRAKE_STATION")
			return 3;
		return 0;
	}

	//! Allocation-free keyframe lookup for the per-tick service and the client pose.
	bool KeyframeAt(int tMs, out int kfIndex, out int leg, out float s0, out float v0, out float a, out int t0, out int phaseInt, out int dirVal)
	{
		kfIndex = -1;
		leg = 0;
		s0 = 0.0;
		v0 = 0.0;
		a = 0.0;
		t0 = 0;
		phaseInt = 0;
		dirVal = 1;
		if (m_Keyframes.Count() <= 0 || m_CycleMs <= 0)
			return false;
		int wrapped = WrapTime(tMs);
		kfIndex = FindKeyframeBinary(wrapped);
		NT_Keyframe kf = m_Keyframes.Get(kfIndex);
		if (!kf)
			return false;
		leg = kf.leg;
		s0 = kf.s0;
		v0 = kf.v0;
		a = kf.a;
		t0 = kf.t0;
		phaseInt = PhaseInt(kf.phase);
		dirVal = kf.dir;
		return true;
	}

	NT_SampleResult Sample(int tMs)
	{
		NT_SampleResult empty = new NT_SampleResult;
		if (m_Keyframes.Count() <= 0 || m_CycleMs <= 0)
			return empty;
		int wrapped = WrapTime(tMs);
		int idx = FindKeyframeBinary(wrapped);
		return EvaluateKeyframe(m_Keyframes.Get(idx), wrapped);
	}
	void ResetCursor()
	{
		m_Cursor = 0;
		m_CursorRawMs = 0;
		m_CursorValid = false;
	}
	NT_SampleResult SampleIncremental(int tMs)
	{
		NT_SampleResult empty = new NT_SampleResult;
		if (m_Keyframes.Count() <= 0 || m_CycleMs <= 0)
			return empty;
		int wrapped = WrapTime(tMs);
		if (!m_CursorValid || tMs < m_CursorRawMs)
		{
			m_Cursor = FindKeyframeBinary(wrapped);
			m_CursorValid = true;
		}
		else
		{
			NT_Keyframe curKf = m_Keyframes.Get(m_Cursor);
			if (!curKf || wrapped < curKf.t0)
				m_Cursor = FindKeyframeBinary(wrapped);
		}
		while (m_Cursor + 1 < m_Keyframes.Count())
		{
			NT_Keyframe nextKf = m_Keyframes.Get(m_Cursor + 1);
			if (nextKf && nextKf.t0 <= wrapped)
				m_Cursor = m_Cursor + 1;
			else
				break;
		}
		m_CursorRawMs = tMs;
		return EvaluateKeyframe(m_Keyframes.Get(m_Cursor), wrapped);
	}
	NT_SampleResult SampleCursor(int tMs)
	{
		return SampleIncremental(tMs);
	}
}

