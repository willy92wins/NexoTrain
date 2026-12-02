// NexoTrain wreck remover. Hides the WRP train wrecks that sit in the clearance zone of the active route.
// Matching is by model file name and world position (XZ within 0.1 m), never by object id.
// Runs once at mission start on the server and on each client, so that the static map object is gone on
// both sides (a server-only hide would leave the client mesh and its collision in place).
// GetGame().ObjectDelete does not remove a static WRP object (measured: still present and still hit by a
// BUILDING raycast); clearing VISIBLE and SOLID and destroying the physics body removes its collision.
class NT_WreckRemover
{
	static const float MATCH_TOL = 0.1;
	static const float SEARCH_RADIUS = 1.0;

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
