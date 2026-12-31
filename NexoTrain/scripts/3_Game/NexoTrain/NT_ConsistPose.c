// NexoTrain consist pose. Back-walk from the leading end over route polylines, bogie midpoint pose.
class NT_BackPoint
{
	int polyIndex = -1;
	float p = 0.0;
	vector pos = vector.Zero;
	bool clamped = false;
}

class NT_PiecePose
{
	int pieceIndex = -1;
	int orderIndex = -1;
	vector pos = vector.Zero;
	vector dir = Vector(0, 0, 1);
	float yawDeg = 0.0;
	float pitchDeg = 0.0;
	vector bogieFront = vector.Zero;
	vector bogieRear = vector.Zero;
	bool clamped = false;
}

class NT_ConsistPose
{
	ref NT_Route m_Route;
	ref NT_ConsistDef m_Def;
	bool m_LastClamped = false;
	int m_CycleIndex = 0;
	int m_ReversalsPerCycle = -1;
	// Last result of ComputePoseForPiece: model forward and the two bogie points on the rail.
	vector m_LastDir = Vector(0, 0, 1);
	vector m_LastBogieFront = vector.Zero;
	vector m_LastBogieRear = vector.Zero;
	bool m_LastFacingFlip = false;

	bool Init(NT_Route route, NT_ConsistDef consistDef)
	{
		m_Route = route;
		m_RevPrefix = null;
		m_ReversalsPerCycle = -1;
		m_Def = consistDef;
		if (!m_Route || !m_Def)
			return false;
		if (m_Def.Count() <= 0)
			return false;
		return true;
	}

	bool LastClamped()
	{
		return m_LastClamped;
	}

	// Prefix counts of reversals, built once per route: entry i = reversals in legs [0, i).
	// The per-call loop over every leg cost about 2 ms per tick on the 500-leg route (run f7-prof).
	ref array<int> m_RevPrefix;

	int CountReversalsBefore(int leg)
	{
		if (!m_Route)
			return 0;
		int legCount = m_Route.LegCount();
		if (!m_RevPrefix || m_RevPrefix.Count() != legCount + 1)
		{
			m_RevPrefix = new array<int>;
			int running = 0;
			m_RevPrefix.Insert(0);
			int i = 0;
			for (i = 0; i < legCount; i++)
			{
				if (m_Route.IsReversal(i))
					running = running + 1;
				m_RevPrefix.Insert(running);
			}
		}
		int idx = leg;
		if (idx < 0)
			idx = 0;
		if (idx > legCount)
			idx = legCount;
		return m_RevPrefix.Get(idx);
	}

	bool IsOddReversal(int leg)
	{
		// F3_SPEC section 2: parity counts every reversal since the first cycle; one cycle of the
		// default route has an odd number of reversals, so the facing alternates between cycles.
		if (m_ReversalsPerCycle < 0)
			m_ReversalsPerCycle = CountReversalsBefore(m_Route.LegCount());
		int count = CountReversalsBefore(leg) + (m_CycleIndex % 2) * m_ReversalsPerCycle;
		if (count % 2 == 0)
			return false;
		return true;
	}

	//! Cycle number of the next poses (train time / cycle length); sets the facing parity.
	void SetCycleIndex(int cycleIndex)
	{
		m_CycleIndex = cycleIndex;
	}

	int LeadingPieceIndex(int leg)
	{
		if (!m_Def || m_Def.Count() <= 0)
			return 0;
		if (IsOddReversal(leg))
			return m_Def.Count() - 1;
		return 0;
	}

	int OrderToPiece(int orderIndex, int leg)
	{
		int n = 0;
		if (m_Def)
			n = m_Def.Count();
		if (n <= 0)
			return 0;
		if (IsOddReversal(leg))
			return n - 1 - orderIndex;
		return orderIndex;
	}

	// Back-walks are allocation-free: an earlier version returned a new object per call and
	// crashed the server ('Illegal write', runs f3-full/f3-active 2026-12-01) after 18 to 2500
	// calls; the out-parameter version ran 8372 calls without a crash.
	//! Allocation-free back-walk: writes the track point d metres behind (leg, sLeg); returns clamped.
	bool BackWalkPos(int leg, float sLeg, float d, out vector pos)
	{
		pos = vector.Zero;
		if (!m_Route)
			return true;
		int legCount = m_Route.LegCount();
		int curLeg = leg;
		float curS = sLeg;
		float remaining = d;
		float pAt = 0.0;
		float rest = 0.0;
		int prevLeg = 0;
		int guard = 0;
		NT_Leg cur = null;
		for (guard = 0; guard <= legCount + 1; guard++)
		{
			cur = m_Route.GetLeg(curLeg);
			if (!cur)
				return true;
			if (remaining <= curS)
			{
				pAt = cur.from + m_Route.LegDir(curLeg) * (curS - remaining);
				return m_Route.EvalPolyPos(m_Route.LegPolyIndex(curLeg), pAt, pos);
			}
			rest = remaining - curS;
			prevLeg = curLeg - 1;
			if (prevLeg < 0)
				prevLeg = legCount - 1;
			if (m_Route.IsReversal(prevLeg))
			{
				pAt = cur.from - m_Route.LegDir(curLeg) * rest;
				return m_Route.EvalPolyPos(m_Route.LegPolyIndex(curLeg), pAt, pos);
			}
			curLeg = prevLeg;
			curS = m_Route.LegLength(prevLeg);
			remaining = rest;
		}
		return true;
	}

	float NormalizeDeg(float deg)
	{
		float value = deg;
		while (value > 180.0)
			value = value - 360.0;
		while (value <= -180.0)
			value = value + 360.0;
		return value;
	}

	// Poses indexed by consist piece index, for one leading-end sample.
	array<ref NT_PiecePose> ComputePoses(int leg, float sLeg)
	{
		array<ref NT_PiecePose> poses = new array<ref NT_PiecePose>;
		m_LastClamped = false;
		if (!m_Route || !m_Def)
			return poses;
		int n = m_Def.Count();
		int k = 0;
		for (k = 0; k < n; k++)
			poses.Insert(new NT_PiecePose);
		float gapEff = m_Def.GapEff();
		float frontDist = 0.0;
		for (k = 0; k < n; k++)
		{
			int pieceIdx = OrderToPiece(k, leg);
			NT_ConsistPieceDef piece = m_Def.Piece(pieceIdx);
			if (!piece)
				continue;
			float halfLen = piece.length_m * 0.5;
			float dFrontBogie = frontDist + halfLen - piece.bogieHalf_m;
			float dRearBogie = frontDist + halfLen + piece.bogieHalf_m;
			if (dFrontBogie < 0.0)
				dFrontBogie = 0.0;
			vector frontPos = vector.Zero;
			vector rearPos = vector.Zero;
			bool frontClamped = BackWalkPos(leg, sLeg, dFrontBogie, frontPos);
			bool rearClamped = BackWalkPos(leg, sLeg, dRearBogie, rearPos);
			if (frontClamped || rearClamped)
				m_LastClamped = true;
			NT_PiecePose pose = poses.Get(pieceIdx);
			pose.pieceIndex = pieceIdx;
			pose.orderIndex = k;
			pose.bogieFront = frontPos;
			pose.bogieRear = rearPos;
			pose.clamped = frontClamped || rearClamped;
			vector mid = (frontPos + rearPos) * 0.5;
			// bottomOffset is applied along the body's up axis (perpendicular to the bogie line in the
			// vertical plane), as the Python reference does, so the wheels stay on the rails on slopes.
			vector bogieLine = frontPos - rearPos;
			float lineLen = bogieLine.Length();
			vector upAxis = Vector(0, 1, 0);
			if (lineLen > 0.000001)
			{
				vector lineDir = bogieLine * (1.0 / lineLen);
				upAxis = Vector(0, 1, 0) - lineDir * lineDir[1];
				float upLen = upAxis.Length();
				if (upLen > 0.000001)
					upAxis = upAxis * (1.0 / upLen);
				else
					upAxis = Vector(0, 1, 0);
			}
			mid = mid + upAxis * piece.bottomOffset_m;
			pose.pos = mid;
			vector bogieDir = frontPos - rearPos;
			float blen = bogieDir.Length();
			if (blen > 0.000001)
				bogieDir = bogieDir * (1.0 / blen);
			else
				bogieDir = Vector(0, 0, 1);
			vector orientDir = bogieDir;
			bool facingFlip = piece.reversed;
			if (IsOddReversal(leg))
				facingFlip = !facingFlip;
			if (facingFlip)
				orientDir = Vector(-bogieDir[0], -bogieDir[1], -bogieDir[2]);
			pose.dir = orientDir;
			float horiz = Math.Sqrt(orientDir[0] * orientDir[0] + orientDir[2] * orientDir[2]);
			pose.yawDeg = NormalizeDeg(Math.Atan2(orientDir[0], orientDir[2]) * Math.RAD2DEG);
			pose.pitchDeg = Math.Atan2(orientDir[1], horiz) * Math.RAD2DEG;
			poses.Set(pieceIdx, pose);
			frontDist = frontDist + piece.length_m + gapEff;
		}
		return poses;
	}

	//! Allocation-free single-piece pose, mirroring ComputePoses for one piece index.
	//! Yaw and pitch are radians. The caller sets the cycle index first (SetCycleIndex).
	bool ComputePoseForPiece(int leg, float sLeg, int pieceIndex, out vector pos, out float yawRad, out float pitchRad)
	{
		pos = vector.Zero;
		yawRad = 0.0;
		pitchRad = 0.0;
		if (!m_Route || !m_Def)
			return false;
		int n = m_Def.Count();
		if (pieceIndex < 0 || pieceIndex >= n)
			return false;
		int orderIndex = pieceIndex;
		if (IsOddReversal(leg))
			orderIndex = n - 1 - pieceIndex;
		float gapEff = m_Def.GapEff();
		float frontDist = 0.0;
		int k = 0;
		for (k = 0; k < orderIndex; k++)
		{
			int orderedIdx = OrderToPiece(k, leg);
			NT_ConsistPieceDef orderedPiece = m_Def.Piece(orderedIdx);
			if (!orderedPiece)
				return false;
			frontDist = frontDist + orderedPiece.length_m + gapEff;
		}
		NT_ConsistPieceDef piece = m_Def.Piece(pieceIndex);
		if (!piece)
			return false;
		float halfLen = piece.length_m * 0.5;
		float dFrontBogie = frontDist + halfLen - piece.bogieHalf_m;
		float dRearBogie = frontDist + halfLen + piece.bogieHalf_m;
		if (dFrontBogie < 0.0)
			dFrontBogie = 0.0;
		vector frontPos = vector.Zero;
		vector rearPos = vector.Zero;
		BackWalkPos(leg, sLeg, dFrontBogie, frontPos);
		BackWalkPos(leg, sLeg, dRearBogie, rearPos);
		vector mid = (frontPos + rearPos) * 0.5;
		vector bogieLine = frontPos - rearPos;
		float lineLen = bogieLine.Length();
		vector upAxis = Vector(0, 1, 0);
		if (lineLen > 0.000001)
		{
			vector lineDir = bogieLine * (1.0 / lineLen);
			upAxis = Vector(0, 1, 0) - lineDir * lineDir[1];
			float upLen = upAxis.Length();
			if (upLen > 0.000001)
				upAxis = upAxis * (1.0 / upLen);
			else
				upAxis = Vector(0, 1, 0);
		}
		mid = mid + upAxis * piece.bottomOffset_m;
		pos = mid;
		vector bogieDir = frontPos - rearPos;
		float blen = bogieDir.Length();
		if (blen > 0.000001)
			bogieDir = bogieDir * (1.0 / blen);
		else
			bogieDir = Vector(0, 0, 1);
		vector orientDir = bogieDir;
		bool facingFlip = piece.reversed;
		if (IsOddReversal(leg))
			facingFlip = !facingFlip;
		if (facingFlip)
			orientDir = Vector(-bogieDir[0], -bogieDir[1], -bogieDir[2]);
		float horiz = Math.Sqrt(orientDir[0] * orientDir[0] + orientDir[2] * orientDir[2]);
		yawRad = Math.Atan2(orientDir[0], orientDir[2]);
		pitchRad = Math.Atan2(orientDir[1], horiz);
		m_LastDir = orientDir;
		m_LastBogieFront = frontPos;
		m_LastBogieRear = rearPos;
		m_LastFacingFlip = facingFlip;
		return true;
	}

	array<ref NT_PiecePose> ComputePosesForSample(NT_SampleResult sample)
	{
		if (!sample)
			return new array<ref NT_PiecePose>;
		return ComputePoses(sample.leg, sample.sLeg);
	}
}
