// NexoTrain front sweep. Swept box ahead of the leading face, server side.
// The broad-phase array, the per-pass kill-once set and the pending-delete
// array are members created once; the per-tick path allocates
// nothing (engine rule 1) and holds engine entities only in weak arrays.
class NT_FrontSweep
{
	float m_HalfWidth = 1.6;
	float m_Margin = 0.3;

	ref array<Object> m_Objects = new array<Object>;
	ref array<Object> m_KillOnce = new array<Object>;
	ref array<Object> m_PendingDelete = new array<Object>;

	int m_KillCount = 0;
	int m_DeleteCount = 0;
	int m_WakeCrushCount = 0;

	string m_LastImpacts = "";
	int m_LastImpactCount = 0;
	string m_PassImpacts = "";
	int m_PassImpactCount = 0;

	void Init(float halfWidth, float margin)
	{
		if (halfWidth > 0.0)
			m_HalfWidth = halfWidth;
		if (margin >= 0.0)
			m_Margin = margin;
	}

	int KillCount()
	{
		return m_KillCount;
	}

	int DeleteCount()
	{
		return m_DeleteCount;
	}

	int WakeCrushCount()
	{
		return m_WakeCrushCount;
	}

	string LastImpacts()
	{
		return m_LastImpacts;
	}

	int LastImpactCount()
	{
		return m_LastImpactCount;
	}

	float Dot3(vector a, vector b)
	{
		return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
	}

	float AbsF(float v)
	{
		if (v < 0.0)
			return -v;
		return v;
	}

	// Leading face from the applied transform (F5_SPEC section 1, as in the F4
	// runner): trackMid is the transform origin moved back down to the track
	// line along the body up axis, face is halfLen ahead of it along facing.
	bool ComputeLeadFace(NT_Car_Base car, NT_ConsistPieceDef piece, out vector face, out vector trackMid, out vector dir, out vector up, out vector aside, out float halfLen)
	{
		face = vector.Zero;
		trackMid = vector.Zero;
		dir = Vector(0, 0, 1);
		up = Vector(0, 1, 0);
		aside = Vector(1, 0, 0);
		halfLen = 0.0;
		if (!car || !piece)
			return false;
		halfLen = piece.length_m * 0.5;
		vector engPos = car.GetPosition();
		vector engDir = car.GetDirection();
		float dirLen = engDir.Length();
		if (dirLen <= 0.000001)
			return false;
		dir = engDir * (1.0 / dirLen);
		vector upAxis = Vector(0, 1, 0) - dir * dir[1];
		float upLen = upAxis.Length();
		if (upLen > 0.000001)
			upAxis = upAxis * (1.0 / upLen);
		else
			upAxis = Vector(0, 1, 0);
		up = upAxis;
		aside = Vector(up[1] * dir[2] - up[2] * dir[1], up[2] * dir[0] - up[0] * dir[2], up[0] * dir[1] - up[1] * dir[0]);
		trackMid = engPos - up * piece.bottomOffset_m;
		face = trackMid + dir * halfLen;
		return true;
	}

	// Narrow phase: object position in the swept-box frame. lon is measured
	// from faceOrigin along dir, lat and vert from trackOrigin.
	bool InBox(vector objPos, vector trackOrigin, vector faceOrigin, vector dir, vector up, vector aside, float lonMin, float lonMax, float vertMin, float vertMax)
	{
		vector relFace = objPos - faceOrigin;
		float lon = Dot3(relFace, dir);
		if (lon < lonMin || lon > lonMax)
			return false;
		vector relTrack = objPos - trackOrigin;
		float lat = Dot3(relTrack, aside);
		if (AbsF(lat) > m_HalfWidth)
			return false;
		float vert = Dot3(relTrack, up);
		if (vert < vertMin || vert > vertMax)
			return false;
		return true;
	}

	void BeginPass()
	{
		m_KillOnce.Clear();
		m_PendingDelete.Clear();
		m_PassImpacts = "";
		m_PassImpactCount = 0;
	}

	void EndPass()
	{
		int i = 0;
		for (i = 0; i < m_PendingDelete.Count(); i++)
		{
			Object target = m_PendingDelete.Get(i);
			if (target)
				GetGame().ObjectDelete(target);
		}
		m_PendingDelete.Clear();
		if (m_PassImpactCount > 0)
		{
			m_LastImpacts = m_PassImpacts;
			m_LastImpactCount = m_PassImpactCount;
		}
	}

	void AddImpact(string kind, string typeName, vector pos)
	{
		string entry = kind + " type=" + typeName;
		entry = entry + " pos=" + pos.ToString();
		if (m_PassImpactCount > 0)
			m_PassImpacts = m_PassImpacts + "; " + entry;
		else
			m_PassImpacts = entry;
		m_PassImpactCount = m_PassImpactCount + 1;
	}

	bool InKillOnce(Object obj)
	{
		int i = 0;
		for (i = 0; i < m_KillOnce.Count(); i++)
		{
			if (m_KillOnce.Get(i) == obj)
				return true;
		}
		return false;
	}

	// One response (F5_SPEC sections 1 and 3). Cast is the inheritance check:
	// it matches the named base class and every class derived from it.
	// Returns true when the object was killed or queued for deletion.
	bool Respond(Object obj, bool wake)
	{
		if (!obj)
			return false;
		if (NT_Car_Base.Cast(obj))
			return false;
		string typeName = obj.GetType();
		if (typeName.IndexOf("NT_") == 0)
			return false;
		vector objPos = obj.GetPosition();
		bool creature = false;
		if (DayZInfected.Cast(obj))
			creature = true;
		if (AnimalBase.Cast(obj))
			creature = true;
		if (PlayerBase.Cast(obj))
			creature = true;
		if (creature)
		{
			if (InKillOnce(obj))
				return false;
			if (obj.GetHealth("", "") <= 0.0)
				return false;
			m_KillOnce.Insert(obj);
			obj.SetHealth("", "", 0);
			m_KillCount = m_KillCount + 1;
			if (wake)
			{
				m_WakeCrushCount = m_WakeCrushCount + 1;
				AddImpact("WAKE_CRUSH", typeName, objPos);
				Print("[NT] WAKE_CRUSH type=" + typeName + " pos=" + objPos.ToString());
			}
			else
			{
				AddImpact("IMPACT_KILL", typeName, objPos);
				Print("[NT] IMPACT_KILL type=" + typeName + " pos=" + objPos.ToString());
			}
			return true;
		}
		bool destroy = false;
		if (CarScript.Cast(obj))
			destroy = true;
		if (BaseBuildingBase.Cast(obj))
			destroy = true;
		if (destroy)
		{
			m_PendingDelete.Insert(obj);
			m_DeleteCount = m_DeleteCount + 1;
			if (wake)
			{
				m_WakeCrushCount = m_WakeCrushCount + 1;
				AddImpact("WAKE_CRUSH", typeName, objPos);
				Print("[NT] WAKE_CRUSH type=" + typeName + " pos=" + objPos.ToString());
			}
			else
			{
				AddImpact("IMPACT_DESTROY", typeName, objPos);
				Print("[NT] IMPACT_DESTROY type=" + typeName + " pos=" + objPos.ToString());
			}
			return true;
		}
		return false;
	}

	// Swept volume for one tick (F5_SPEC section 1), measured along the track: the lead end
	// moved from about segLen behind (leg, sLeg) to (leg, sLeg). A straight box between the
	// two faces misses objects on curves (run f5-1: on-track infected measured at 1.65-1.88 m
	// lateral from a 33 m chord), so each candidate is tested against track points sampled
	// every 0.5 m over that span: horizontal distance <= halfWidth and height -0.5..+4.5 m.
	void Sweep(NT_ConsistPose pose, int leg, float sLeg, float segLen, vector face)
	{
		if (!pose)
			return;
		BeginPass();
		float span = segLen + m_Margin;
		vector tail = vector.Zero;
		pose.BackWalkPos(leg, sLeg, span * 0.5, tail);
		float radius = span * 0.5 + m_HalfWidth + 2.0;
		m_Objects.Clear();
		GetGame().GetObjectsAtPosition3D(tail, radius, m_Objects, null);
		NT_Perf.AddSweep(m_Objects.Count());
		int i = 0;
		for (i = 0; i < m_Objects.Count(); i++)
		{
			Object obj = m_Objects.Get(i);
			if (!obj)
				continue;
			// Cheap type filter first: most broad-phase objects are trees, rails and buildings.
			if (!IsSweepTarget(obj))
				continue;
			if (!NearTrack(pose, leg, sLeg, span, obj.GetPosition()))
				continue;
			Respond(obj, false);
		}
		EndPass();
	}

	bool IsSweepTarget(Object obj)
	{
		if (DayZInfected.Cast(obj) || AnimalBase.Cast(obj) || PlayerBase.Cast(obj))
			return true;
		if (CarScript.Cast(obj) || BaseBuildingBase.Cast(obj))
			return true;
		return false;
	}

	bool NearTrack(NT_ConsistPose pose, int leg, float sLeg, float span, vector objPos)
	{
		vector trackPt = vector.Zero;
		float d = 0.0;
		while (d <= span)
		{
			pose.BackWalkPos(leg, sLeg, d, trackPt);
			float dx = objPos[0] - trackPt[0];
			float dz = objPos[2] - trackPt[2];
			if (dx * dx + dz * dz <= m_HalfWidth * m_HalfWidth)
			{
				float dy = objPos[1] - trackPt[1];
				if (dy >= -0.5 && dy <= 4.5)
					return true;
			}
			d = d + 0.5;
		}
		return false;
	}

	// Wake crush (F5_SPEC section 3): the full body of every piece is tested
	// once, halfLen by halfWidth by 0..4.5 m, with the section 1 responses.
	void WakeCrush(array<NT_Car_Base> pieces, NT_ConsistDef consistDef)
	{
		if (!pieces)
			return;
		WakeCrushRange(pieces, consistDef, 0, pieces.Count());
	}

	// Wake crush of the pieces [fromIdx, toIdx) only (F5_SPEC section 3 v1.2: the wake is spread
	// over several ticks so no single tick pays for the whole consist).
	void WakeCrushRange(array<NT_Car_Base> pieces, NT_ConsistDef consistDef, int fromIdx, int toIdx)
	{
		if (!pieces || !consistDef)
			return;
		BeginPass();
		int pi = 0;
		for (pi = fromIdx; pi < toIdx && pi < pieces.Count(); pi++)
		{
			NT_Car_Base car = pieces.Get(pi);
			NT_ConsistPieceDef piece = consistDef.Piece(pi);
			if (!car || !piece)
				continue;
			vector face = vector.Zero;
			vector trackMid = vector.Zero;
			vector dir = Vector(0, 0, 1);
			vector up = Vector(0, 1, 0);
			vector aside = Vector(1, 0, 0);
			float halfLen = 0.0;
			if (!ComputeLeadFace(car, piece, face, trackMid, dir, up, aside, halfLen))
				continue;
			float radius = halfLen + m_HalfWidth + 2.0;
			m_Objects.Clear();
			GetGame().GetObjectsAtPosition3D(trackMid, radius, m_Objects, null);
			NT_Perf.AddSweepCandidates(m_Objects.Count());
			int i = 0;
			for (i = 0; i < m_Objects.Count(); i++)
			{
				Object obj = m_Objects.Get(i);
				if (!obj)
					continue;
				if (!InBox(obj.GetPosition(), trackMid, trackMid, dir, up, aside, -halfLen, halfLen, 0.0, 4.5))
					continue;
				Respond(obj, true);
			}
		}
		EndPass();
	}
}
