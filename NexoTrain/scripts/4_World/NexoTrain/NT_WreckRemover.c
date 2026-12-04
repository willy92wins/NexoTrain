// NexoTrain wreck remover. Hides the objects of the map that sit in the clearance zone of the active route: train wrecks and what stood on them.
// Matching is by model file name and world position (XZ within 0.1 m), never by object id.
// Runs at mission start on the server and on each client, so that the static map object is gone on
// both sides (a server-only hide would leave the client mesh and its collision in place).
// The client unloads the static objects far from the player and loads them again visible and solid (measured),
// so it keeps hiding the listed ones around the camera: ClientFrameWrecks.
// GetGame().ObjectDelete does not remove a static WRP object (measured: still present and still hit by a
// BUILDING raycast); clearing VISIBLE and SOLID and destroying the physics body removes its collision.
class NT_WreckRemover
{
	static const float MATCH_TOL = 0.1;
	static const float SEARCH_RADIUS = 1.0;

	// Beyond this distance from the camera the client does not look at the list.
	static const float CLIENT_RANGE = 1600.0;
	static ref array<string> s_ClientModels;
	static ref array<vector> s_ClientPos;
	static ref array<int> s_ClientNear;
	static int s_ClientNearMs = 0;
	static int s_ClientNext = 0;
	static int s_ClientHides = 0;
	static int s_Removed = 0;
	static int s_Missing = 0;
	static int s_Listed = 0;
	static bool s_Done = false;

	static string BaseName(string shape)
	{
		string lower = shape;
		lower.ToLower();
		lower.Replace("/", "\\");
		int cut = lower.LastIndexOf("\\");
		if (cut >= 0)
			return lower.Substring(cut + 1, lower.Length() - cut - 1);
		return lower;
	}

	//! Object at the listed position whose model file matches, or null.
	static Object FindAt(string model, vector pos)
	{
		array<Object> objects = new array<Object>;
		array<CargoBase> proxies = new array<CargoBase>;
		GetGame().GetObjectsAtPosition(pos, SEARCH_RADIUS, objects, proxies);
		int i = 0;
		for (i = 0; i < objects.Count(); i++)
		{
			Object obj = objects.Get(i);
			if (!obj)
				continue;
			vector p = obj.GetPosition();
			float dx = p[0] - pos[0];
			float dz = p[2] - pos[2];
			if (dx * dx + dz * dz > MATCH_TOL * MATCH_TOL)
				continue;
			if (BaseName(obj.GetShapeName()) == model)
				return obj;
		}
		return null;
	}

	static void Hide(Object obj)
	{
		obj.ClearFlags(EntityFlags.VISIBLE | EntityFlags.SOLID, true);
		if (dBodyIsSet(obj))
			dBodyDestroy(obj);
	}

	//! True when a vertical BUILDING raycast at the listed position still hits this object.
	static bool StillCollides(Object obj, vector pos)
	{
		vector beg = pos + Vector(0, 20, 0);
		vector end = pos - Vector(0, 5, 0);
		Object hitObj = null;
		vector hitPos = vector.Zero;
		vector hitNormal = vector.Zero;
		float frac = 0.0;
		bool hit = DayZPhysics.RayCastBullet(beg, end, PhxInteractionLayers.BUILDING, null, hitObj, hitPos, hitNormal, frac);
		return hit && hitObj == obj;
	}

	//! Removes every listed wreck of the route. Returns the number removed.
	static int Run(string routeStem)
	{
		if (s_Done)
			return s_Removed;
		s_Done = true;
		array<string> models = new array<string>;
		array<vector> positions = new array<vector>;
		if (!NT_WreckData.Fill(routeStem, models, positions))
		{
			Print("[NT] wreck remover: no wreck list for route " + routeStem);
			return 0;
		}
		s_Listed = models.Count();
		if (!GetGame().IsDedicatedServer())
		{
			s_ClientModels = models;
			s_ClientPos = positions;
			s_ClientNear = new array<int>;
		}
		int i = 0;
		for (i = 0; i < models.Count(); i++)
		{
			Object obj = FindAt(models.Get(i), positions.Get(i));
			if (!obj)
			{
				s_Missing = s_Missing + 1;
				continue;
			}
			Hide(obj);
			s_Removed = s_Removed + 1;
		}
		string info = "[NT] wreck remover route=" + routeStem + " listed=" + s_Listed.ToString();
		info = info + " removed=" + s_Removed.ToString() + " missing=" + s_Missing.ToString();
		Print(info);
		return s_Removed;
	}

	//! Client, every frame: one of the listed objects near the camera, in turn (at most 52 within range). Hides the ones the engine loaded again.
	static void ClientFrameWrecks()
	{
		if (!s_ClientPos)
			return;
		int nowMs = GetGame().GetTime();
		int i = 0;
		if (s_ClientNearMs == 0 || nowMs - s_ClientNearMs > 1000)
		{
			s_ClientNearMs = nowMs;
			s_ClientNear.Clear();
			vector eye = GetGame().GetCurrentCameraPosition();
			for (i = 0; i < s_ClientPos.Count(); i++)
			{
				if (vector.DistanceSq(eye, s_ClientPos.Get(i)) < CLIENT_RANGE * CLIENT_RANGE)
					s_ClientNear.Insert(i);
			}
		}
		if (s_ClientNear.Count() == 0)
			return;
		s_ClientNext = s_ClientNext + 1;
		if (s_ClientNext >= s_ClientNear.Count())
			s_ClientNext = 0;
		int w = s_ClientNear.Get(s_ClientNext);
		Object obj = FindAt(s_ClientModels.Get(w), s_ClientPos.Get(w));
		if (!obj)
			return;
		if (!obj.IsFlagSet(EntityFlags.VISIBLE) && !dBodyIsSet(obj))
			return;
		Hide(obj);
		s_ClientHides = s_ClientHides + 1;
	}

	//! Number of listed wrecks that still collide (0 after a successful run).
	static int CountRemaining(string routeStem)
	{
		array<string> models = new array<string>;
		array<vector> positions = new array<vector>;
		if (!NT_WreckData.Fill(routeStem, models, positions))
			return -1;
		int remaining = 0;
		int i = 0;
		for (i = 0; i < models.Count(); i++)
		{
			Object obj = FindAt(models.Get(i), positions.Get(i));
			if (obj && StillCollides(obj, positions.Get(i)))
				remaining = remaining + 1;
		}
		return remaining;
	}
}
