// NexoTrain route and consist file resolution. Profile first, then the copies shipped in the PBO.
class NT_RouteLoader
{
	static string s_LastRoutePath = "";
	static string s_LastRouteKind = "";
	static string s_LastConsistPath = "";
	static string s_LastConsistKind = "";

	static string ProfileRoutePath(string stem)
	{
		return "$profile:NexoTrain/" + stem + ".json";
	}

	static string ProfileConsistPath()
	{
		return "$profile:NexoTrain/consist.json";
	}

	// Path forms tried for the PBO route copy, in order. Form 0 is the form F3C_SPEC section 1
	// asks to verify first; the runner records which form loads.
	static int PboRouteFormCount()
	{
		return 3;
	}

	static string PboRoutePath(int form, string stem)
	{
		if (form == 1)
			return "$mod:NexoTrain/data/routes/" + stem + ".json";
		if (form == 2)
			return "NexoTrain\\data\\routes\\" + stem + ".json";
		return "NexoTrain/data/routes/" + stem + ".json";
	}

	static int PboConsistFormCount()
	{
		return 3;
	}

	static string PboConsistPath(int form)
	{
		if (form == 1)
			return "$mod:NexoTrain/data/consist.json";
		if (form == 2)
			return "NexoTrain\\data\\consist.json";
		return "NexoTrain/data/consist.json";
	}

	static string LastRoutePath()
	{
		return s_LastRoutePath;
	}

	static string LastRouteKind()
	{
		return s_LastRouteKind;
	}

	static string LastConsistPath()
	{
		return s_LastConsistPath;
	}

	static string LastConsistKind()
	{
		return s_LastConsistKind;
	}

	// Loads the route for stem: the profile override first, then each PBO path form.
	// The path and kind that worked are kept in LastRoutePath and LastRouteKind.
	static bool LoadRoute(NT_Route route, string stem, out string usedPath, out string usedKind)
	{
		usedPath = "";
		usedKind = "";
		if (!route)
			return false;
		string profilePath = ProfileRoutePath(stem);
		if (FileExist(profilePath))
		{
			if (route.Load(profilePath))
			{
				usedPath = profilePath;
				usedKind = "profile";
				s_LastRoutePath = usedPath;
				s_LastRouteKind = usedKind;
				Print("[NT] route source kind=profile path=" + usedPath);
				return true;
			}
		}
		int form = 0;
		for (form = 0; form < PboRouteFormCount(); form++)
		{
			string pboPath = PboRoutePath(form, stem);
			if (route.Load(pboPath))
			{
				usedPath = pboPath;
				usedKind = "pbo" + form.ToString();
				s_LastRoutePath = usedPath;
				s_LastRouteKind = usedKind;
				Print("[NT] route source kind=" + usedKind + " path=" + usedPath);
				return true;
			}
		}
		s_LastRoutePath = "";
		s_LastRouteKind = "";
		return false;
	}

	// True when any route file exists for stem (profile override or one of the PBO forms).
	static bool RouteExists(string stem)
	{
		if (FileExist(ProfileRoutePath(stem)))
			return true;
		int form = 0;
		for (form = 0; form < PboRouteFormCount(); form++)
		{
			if (FileExist(PboRoutePath(form, stem)))
				return true;
		}
		return false;
	}

	// Loads the route for stem and compares its world to the running world, case-insensitive.
	// An absent or unreadable file is not compatible, so callers do no work on it.
	static bool CompatibleWithWorld(string stem)
	{
		NT_Route probe = new NT_Route;
		string usedPath = "";
		string usedKind = "";
		if (!LoadRoute(probe, stem, usedPath, usedKind))
			return false;
		NT_RouteData data = probe.Data();
		if (!data)
			return false;
		string routeWorld = data.world;
		string mapWorld = GetGame().GetWorldName();
		routeWorld.ToLower();
		mapWorld.ToLower();
		return routeWorld == mapWorld;
	}

	static void RecordConsistSource(string path, string kind)
	{
		s_LastConsistPath = path;
		s_LastConsistKind = kind;
		Print("[NT] consist source kind=" + kind + " path=" + path);
	}
}
