// NexoTrain route evaluation. Segment cache with a pure binary-search twin.
class NT_EvalResult
{
	vector pos = vector.Zero;
	float tangentX = 0.0;
	float tangentZ = 0.0;
	bool clamped = false;
	int segment = 0;
}
class NT_Route
{
	ref NT_RouteData m_Data;
	string m_LastError = "";
	ref array<int> m_LegPolyIndex = new array<int>;
	ref array<int> m_LegDir = new array<int>;
	ref array<float> m_LegLength = new array<float>;
	ref array<float> m_PolyLength = new array<float>;
	int m_CacheLeg = -1;
	int m_CacheSegment = 0;

	void NT_Route()
	{
		m_CacheLeg = -1;
		m_CacheSegment = 0;
	}
	string LastError()
	{
		return m_LastError;
	}
	bool Load(string path)
	{
		NT_RouteData loaded = new NT_RouteData;
		string err = "";
		bool ok = JsonFileLoader<NT_RouteData>.LoadFile(path, loaded, err);
		if (!ok)
		{
			m_LastError = err;
			Print("[NT] route load failed: " + err);
			return false;
		}
		m_LastError = "";
		return Init(loaded);
	}
	bool Init(NT_RouteData data)
	{
		m_Data = data;
		m_CacheLeg = -1;
		m_CacheSegment = 0;
		m_LegPolyIndex.Clear();
		m_LegDir.Clear();
		m_LegLength.Clear();
		m_PolyLength.Clear();
		if (!m_Data)
			return false;
		if (!m_Data.polylines || !m_Data.legs)
			return false;
		int i = 0;
		for (i = 0; i < m_Data.polylines.Count(); i++)
		{
			NT_Polyline poly = m_Data.polylines.Get(i);
			float plen = 0.0;
			if (poly && poly.samples && poly.samples.Count() > 0)
			{
				array<float> lastRow = poly.samples.Get(poly.samples.Count() - 1);
				if (lastRow && lastRow.Count() > 0)
					plen = lastRow.Get(0);
			}
			m_PolyLength.Insert(plen);
		}
		for (i = 0; i < m_Data.legs.Count(); i++)
		{
			NT_Leg leg = m_Data.legs.Get(i);
			int pidx = -1;
			int dirSign = 1;
			float llen = 0.0;
			if (leg)
			{
				pidx = FindPolyIndex(leg.poly);
				if (leg.to > leg.from)
					dirSign = 1;
				else
					dirSign = -1;
				llen = leg.to - leg.from;
				if (llen < 0.0)
					llen = -llen;
			}
			m_LegPolyIndex.Insert(pidx);
			m_LegDir.Insert(dirSign);
			m_LegLength.Insert(llen);
		}
		return true;
	}
	//! F4 route validation at load. Returns false with a short reason when the route must be rejected.
	bool Validate(out string reason)
	{
		reason = "";
		if (!m_Data)
		{
			reason = "route data missing";
			return false;
		}
		if (!m_Data.consist || m_Data.consist.length_m <= 0.0)
		{
			reason = "consist_length_m not positive";
			return false;
		}
		int i = 0;
		if (m_Data.stations)
		{
			for (i = 0; i < m_Data.stations.Count(); i++)
			{
				NT_Station station = m_Data.stations.Get(i);
				if (!station)
					continue;
				if (station.dwell < 0.0)
				{
					reason = "station dwell negative at " + station.name;
					return false;
				}
				int polyIndex = FindPolyIndex(station.poly);
				if (polyIndex < 0)
				{
					reason = "station names unknown poly " + station.poly;
					return false;
				}
				float polyLen = PolyLength(polyIndex);
				if (station.s < 0.0 || station.s > polyLen)
				{
					reason = "station s outside poly " + station.poly;
					return false;
				}
			}
		}
		if (m_Data.legs)
		{
			for (i = 0; i < m_Data.legs.Count(); i++)
			{
				NT_Leg leg = m_Data.legs.Get(i);
				if (!leg)
					continue;
				int legPolyIndex = FindPolyIndex(leg.poly);
				if (legPolyIndex < 0)
				{
					reason = "leg names unknown poly " + leg.poly;
					return false;
				}
				float legPolyLen = PolyLength(legPolyIndex);
				if (leg.from < 0.0 || leg.from > legPolyLen || leg.to < 0.0 || leg.to > legPolyLen)
				{
					reason = "leg from/to outside poly " + leg.poly;
					return false;
				}
			}
		}
		return true;
	}
	int FindPolyIndex(string polyId)
	{
		if (!m_Data || !m_Data.polylines)
			return -1;
		int i = 0;
		for (i = 0; i < m_Data.polylines.Count(); i++)
		{
			NT_Polyline poly = m_Data.polylines.Get(i);
			if (poly && poly.id == polyId)
				return i;
		}
		return -1;
	}
	NT_RouteData Data()
	{
		return m_Data;
	}
	int LegCount()
	{
		if (!m_Data || !m_Data.legs)
			return 0;
		return m_Data.legs.Count();
	}
	int PolyCount()
	{
		if (!m_Data || !m_Data.polylines)
			return 0;
		return m_Data.polylines.Count();
	}
	int SampleCount()
	{
		int total = 0;
		if (!m_Data || !m_Data.polylines)
			return 0;
		int i = 0;
		for (i = 0; i < m_Data.polylines.Count(); i++)
		{
			NT_Polyline poly = m_Data.polylines.Get(i);
			if (poly && poly.samples)
				total = total + poly.samples.Count();
		}
		return total;
	}
	float ConsistLength()
	{
		if (m_Data && m_Data.consist)
			return m_Data.consist.length_m;
		return 100.0;
	}
	NT_Leg GetLeg(int legIndex)
	{
		if (!m_Data || !m_Data.legs)
			return null;
		if (legIndex < 0 || legIndex >= m_Data.legs.Count())
			return null;
		return m_Data.legs.Get(legIndex);
	}
	NT_Polyline GetPolyline(int polyIndex)
	{
		if (!m_Data || !m_Data.polylines)
			return null;
		if (polyIndex < 0 || polyIndex >= m_Data.polylines.Count())
			return null;
		return m_Data.polylines.Get(polyIndex);
	}
	NT_Polyline GetLegPolyline(int legIndex)
	{
		if (legIndex < 0 || legIndex >= m_LegPolyIndex.Count())
			return null;
		return GetPolyline(m_LegPolyIndex.Get(legIndex));
	}
	int LegPolyIndex(int legIndex)
	{
		if (legIndex < 0 || legIndex >= m_LegPolyIndex.Count())
			return -1;
		return m_LegPolyIndex.Get(legIndex);
	}
	int LegDir(int legIndex)
	{
		if (legIndex < 0 || legIndex >= m_LegDir.Count())
			return 1;
		return m_LegDir.Get(legIndex);
	}
	float LegLength(int legIndex)
	{
		if (legIndex < 0 || legIndex >= m_LegLength.Count())
			return 0.0;
		return m_LegLength.Get(legIndex);
	}
	float PolyLength(int polyIndex)
	{
		if (polyIndex < 0 || polyIndex >= m_PolyLength.Count())
			return 0.0;
		return m_PolyLength.Get(polyIndex);
	}
	float LegPolyLength(int legIndex)
	{
		return PolyLength(LegPolyIndex(legIndex));
	}
	float GetTail(int legIndex)
	{
		NT_Leg leg = GetLeg(legIndex);
		if (!leg)
			return 0.0;
		return leg.tail;
	}
	bool IsReversal(int legIndex)
	{
		int n = LegCount();
		if (n <= 0)
			return false;
		if (legIndex < 0 || legIndex >= n)
			return false;
		int nextIndex = legIndex + 1;
		if (nextIndex >= n)
			nextIndex = 0;
		NT_Leg cur = GetLeg(legIndex);
		NT_Leg nxt = GetLeg(nextIndex);
		if (!cur || !nxt)
			return false;
		if (cur.poly != nxt.poly)
			return false;
		if (LegDir(legIndex) == LegDir(nextIndex))
			return false;
		return true;
	}
	int FindSegmentBinary(NT_Polyline poly, float p)
	{
		if (!poly || !poly.samples || poly.samples.Count() < 2)
			return 0;
		int count = poly.samples.Count();
		int lo = 0;
		int hi = count - 1;
		while (hi - lo > 1)
		{
			int mid = (lo + hi) / 2;
			array<float> row = poly.samples.Get(mid);
			float s = 0.0;
			if (row && row.Count() > 0)
				s = row.Get(0);
			if (s <= p)
				lo = mid;
			else
				hi = mid;
		}
		if (lo > count - 2)
			lo = count - 2;
		return lo;
	}
	float SampleS(NT_Polyline poly, int index)
	{
		if (!poly || !poly.samples)
			return 0.0;
		if (index < 0 || index >= poly.samples.Count())
			return 0.0;
		array<float> row = poly.samples.Get(index);
		if (!row || row.Count() < 1)
			return 0.0;
		return row.Get(0);
	}
	int FindSegmentCached(int legIndex, NT_Polyline poly, float p)
	{
		if (!poly || !poly.samples || poly.samples.Count() < 2)
			return 0;
		int count = poly.samples.Count();
		int lastSeg = count - 2;
		if (m_CacheLeg != legIndex || m_CacheSegment < 0 || m_CacheSegment > lastSeg)
			return FindSegmentBinary(poly, p);
		int seg = m_CacheSegment;
		float segLo = SampleS(poly, seg);
		float segHi = SampleS(poly, seg + 1);
		if (p >= segLo && p <= segHi)
			return seg;
		if (p < segLo)
		{
			if (seg > 0 && p >= SampleS(poly, seg - 1))
				return seg - 1;
			return FindSegmentBinary(poly, p);
		}
		if (seg < lastSeg && p <= SampleS(poly, seg + 2))
			return seg + 1;
		return FindSegmentBinary(poly, p);
	}
	NT_EvalResult EvalSegment(int legIndex, float p, int seg, bool wasClamped)
	{
		NT_EvalResult result = new NT_EvalResult;
		result.clamped = wasClamped;
		result.segment = seg;
		NT_Leg leg = GetLeg(legIndex);
		NT_Polyline poly = GetLegPolyline(legIndex);
		if (!leg || !poly || !poly.samples || poly.samples.Count() < 1)
			return result;
		int dirSign = LegDir(legIndex);
		if (poly.samples.Count() == 1)
			seg = 0;
		else if (seg > poly.samples.Count() - 2)
			seg = poly.samples.Count() - 2;
		if (seg < 0)
			seg = 0;
		array<float> rowA = poly.samples.Get(seg);
		if (!rowA || rowA.Count() < 6)
			return result;
		if (poly.samples.Count() == 1)
		{
			result.pos = Vector(rowA.Get(1), rowA.Get(2), rowA.Get(3));
			result.tangentX = dirSign * rowA.Get(4);
			result.tangentZ = dirSign * rowA.Get(5);
			return result;
		}
		array<float> rowB = poly.samples.Get(seg + 1);
		if (!rowB || rowB.Count() < 6)
			return result;
		float sA = rowA.Get(0);
		float sB = rowB.Get(0);
		float frac = 0.0;
		if (sB > sA)
			frac = (p - sA) / (sB - sA);
		if (frac < 0.0)
			frac = 0.0;
		if (frac > 1.0)
			frac = 1.0;
		float x = rowA.Get(1) + (rowB.Get(1) - rowA.Get(1)) * frac;
		float y = rowA.Get(2) + (rowB.Get(2) - rowA.Get(2)) * frac;
		float z = rowA.Get(3) + (rowB.Get(3) - rowA.Get(3)) * frac;
		float tx = rowA.Get(4) + (rowB.Get(4) - rowA.Get(4)) * frac;
		float tz = rowA.Get(5) + (rowB.Get(5) - rowA.Get(5)) * frac;
		float tlen = Math.Sqrt(tx * tx + tz * tz);
		if (tlen > 0.000001)
		{
			tx = tx / tlen;
			tz = tz / tlen;
		}
		result.pos = Vector(x, y, z);
		result.tangentX = dirSign * tx;
		result.tangentZ = dirSign * tz;
		result.segment = seg;
		return result;
	}
	NT_EvalResult Eval(int legIndex, float sLeg)
	{
		NT_Leg leg = GetLeg(legIndex);
		if (!leg)
		{
			NT_EvalResult missingLegResult = new NT_EvalResult;
			missingLegResult.clamped = true;
			return missingLegResult;
		}
		NT_Polyline poly = GetLegPolyline(legIndex);
		if (!poly)
		{
			NT_EvalResult missingPolyResult = new NT_EvalResult;
			missingPolyResult.clamped = true;
			return missingPolyResult;
		}
		bool clampedFlag = false;
		float legLen = LegLength(legIndex);
		float sClamped = sLeg;
		if (sClamped < 0.0)
		{
			sClamped = 0.0;
			clampedFlag = true;
		}
		if (sClamped > legLen)
		{
			sClamped = legLen;
			clampedFlag = true;
		}
		int dirSign = LegDir(legIndex);
		float p = leg.from + dirSign * sClamped;
		float plen = LegPolyLength(legIndex);
		if (p < 0.0)
		{
			p = 0.0;
			clampedFlag = true;
		}
		if (p > plen)
		{
			p = plen;
			clampedFlag = true;
		}
		int seg = FindSegmentCached(legIndex, poly, p);
		m_CacheLeg = legIndex;
		m_CacheSegment = seg;
		return EvalSegment(legIndex, p, seg, clampedFlag);
	}
	NT_EvalResult EvalBinary(int legIndex, float sLeg)
	{
		NT_Leg leg = GetLeg(legIndex);
		if (!leg)
		{
			NT_EvalResult binaryMissingLegResult = new NT_EvalResult;
			binaryMissingLegResult.clamped = true;
			return binaryMissingLegResult;
		}
		NT_Polyline poly = GetLegPolyline(legIndex);
		if (!poly)
		{
			NT_EvalResult binaryMissingPolyResult = new NT_EvalResult;
			binaryMissingPolyResult.clamped = true;
			return binaryMissingPolyResult;
		}
		bool clampedFlag = false;
		float legLen = LegLength(legIndex);
		float sClamped = sLeg;
		if (sClamped < 0.0)
		{
			sClamped = 0.0;
			clampedFlag = true;
		}
		if (sClamped > legLen)
		{
			sClamped = legLen;
			clampedFlag = true;
		}
		int dirSign = LegDir(legIndex);
		float p = leg.from + dirSign * sClamped;
		float plen = LegPolyLength(legIndex);
		if (p < 0.0)
		{
			p = 0.0;
			clampedFlag = true;
		}
		if (p > plen)
		{
			p = plen;
			clampedFlag = true;
		}
		int seg = FindSegmentBinary(poly, p);
		return EvalSegment(legIndex, p, seg, clampedFlag);
	}
	void ResetCache()
	{
		m_CacheLeg = -1;
		m_CacheSegment = 0;
	}
	NT_EvalResult EvalPoly(NT_Polyline poly, float p)
	{
		NT_EvalResult result = new NT_EvalResult;
		if (!poly || !poly.samples || poly.samples.Count() < 1)
		{
			result.clamped = true;
			return result;
		}
		float plen = 0.0;
		array<float> lastRow = poly.samples.Get(poly.samples.Count() - 1);
		if (lastRow && lastRow.Count() > 0)
			plen = lastRow.Get(0);
		bool wasClamped = false;
		float pc = p;
		if (pc < 0.0)
		{
			pc = 0.0;
			wasClamped = true;
		}
		if (pc > plen)
		{
			pc = plen;
			wasClamped = true;
		}
		result.clamped = wasClamped;
		if (poly.samples.Count() == 1)
		{
			array<float> onlyRow = poly.samples.Get(0);
			if (!onlyRow || onlyRow.Count() < 6)
				return result;
			result.pos = Vector(onlyRow.Get(1), onlyRow.Get(2), onlyRow.Get(3));
			result.tangentX = onlyRow.Get(4);
			result.tangentZ = onlyRow.Get(5);
			return result;
		}
		int seg = FindSegmentBinary(poly, pc);
		result.segment = seg;
		array<float> rowA = poly.samples.Get(seg);
		array<float> rowB = poly.samples.Get(seg + 1);
		if (!rowA || rowA.Count() < 6 || !rowB || rowB.Count() < 6)
			return result;
		float sA = rowA.Get(0);
		float sB = rowB.Get(0);
		float frac = 0.0;
		if (sB > sA)
			frac = (pc - sA) / (sB - sA);
		if (frac < 0.0)
			frac = 0.0;
		if (frac > 1.0)
			frac = 1.0;
		float x = rowA.Get(1) + (rowB.Get(1) - rowA.Get(1)) * frac;
		float y = rowA.Get(2) + (rowB.Get(2) - rowA.Get(2)) * frac;
		float z = rowA.Get(3) + (rowB.Get(3) - rowA.Get(3)) * frac;
		float tx = rowA.Get(4) + (rowB.Get(4) - rowA.Get(4)) * frac;
		float tz = rowA.Get(5) + (rowB.Get(5) - rowA.Get(5)) * frac;
		float tlen = Math.Sqrt(tx * tx + tz * tz);
		if (tlen > 0.000001)
		{
			tx = tx / tlen;
			tz = tz / tlen;
		}
		result.pos = Vector(x, y, z);
		result.tangentX = tx;
		result.tangentZ = tz;
		return result;
	}
	//! Allocation-free poly evaluation: writes the position, returns true when p was clamped.
	bool EvalPolyPos(int polyIndex, float p, out vector pos)
	{
		pos = vector.Zero;
		NT_Polyline poly = GetPolyline(polyIndex);
		if (!poly || !poly.samples || poly.samples.Count() < 1)
			return true;
		int count = poly.samples.Count();
		float plen = poly.samples.Get(count - 1).Get(0);
		bool clamped = false;
		float pc = p;
		if (pc < 0.0)
		{
			pc = 0.0;
			clamped = true;
		}
		if (pc > plen)
		{
			pc = plen;
			clamped = true;
		}
		if (count == 1)
		{
			pos = Vector(poly.samples.Get(0).Get(1), poly.samples.Get(0).Get(2), poly.samples.Get(0).Get(3));
			return clamped;
		}
		int seg = FindSegmentBinary(poly, pc);
		float sA = poly.samples.Get(seg).Get(0);
		float sB = poly.samples.Get(seg + 1).Get(0);
		float frac = 0.0;
		if (sB > sA)
			frac = (pc - sA) / (sB - sA);
		if (frac < 0.0)
			frac = 0.0;
		if (frac > 1.0)
			frac = 1.0;
		float xA = poly.samples.Get(seg).Get(1);
		float yA = poly.samples.Get(seg).Get(2);
		float zA = poly.samples.Get(seg).Get(3);
		float xB = poly.samples.Get(seg + 1).Get(1);
		float yB = poly.samples.Get(seg + 1).Get(2);
		float zB = poly.samples.Get(seg + 1).Get(3);
		pos = Vector(xA + (xB - xA) * frac, yA + (yB - yA) * frac, zA + (zB - zA) * frac);
		return clamped;
	}
	NT_EvalResult EvalPolyIndex(int polyIndex, float p)
	{
		return EvalPoly(GetPolyline(polyIndex), p);
	}
}
