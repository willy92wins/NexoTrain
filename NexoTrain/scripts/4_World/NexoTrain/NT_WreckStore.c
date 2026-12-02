// NexoTrain wreck list loader. Wreck data lives in data/wrecks/<stem>.json:
// {"wrecks": [{"model": "...", "pos": [x, y, z]}, ...]}.
// The profile override is read first, then the PBO path forms the route loader uses.
// An absent file is a valid empty list (F7 spec section 5).
class NT_WreckEntry
{
	string model = "";
	ref array<float> pos = new array<float>;
}

class NT_WreckSet
{
	ref array<ref NT_WreckEntry> wrecks = new array<ref NT_WreckEntry>;
}

class NT_WreckData
{
	static string s_LastSource = "";

	static string ProfilePath(string stem)
	{
		return "$profile:NexoTrain/wrecks/" + stem + ".json";
	}

	static int PboFormCount()
	{
		return 3;
	}

	static string PboPath(int form, string stem)
	{
		if (form == 1)
			return "$mod:NexoTrain/data/wrecks/" + stem + ".json";
		if (form == 2)
			return "NexoTrain\\data\\wrecks\\" + stem + ".json";
		return "NexoTrain/data/wrecks/" + stem + ".json";
	}

	static bool ParseFile(string path, array<string> models, array<vector> positions)
	{
		NT_WreckSet loaded = new NT_WreckSet;
		string err = "";
		bool ok = JsonFileLoader<NT_WreckSet>.LoadFile(path, loaded, err);
		if (!ok)
			return false;
		if (!loaded || !loaded.wrecks)
			return false;
		int i = 0;
		for (i = 0; i < loaded.wrecks.Count(); i++)
		{
			NT_WreckEntry entry = loaded.wrecks.Get(i);
			if (!entry || !entry.pos || entry.pos.Count() < 3)
				continue;
			models.Insert(entry.model);
			positions.Insert(Vector(entry.pos.Get(0), entry.pos.Get(1), entry.pos.Get(2)));
		}
		s_LastSource = path;
		return true;
	}

	// Fills models and positions for the route stem. Returns true with an empty list when
	// no file exists: "a missing file means 0 entries" (F7 spec section 5).
	static bool Fill(string routeStem, array<string> models, array<vector> positions)
	{
		models.Clear();
		positions.Clear();
		s_LastSource = "";
		string profilePath = ProfilePath(routeStem);
		if (FileExist(profilePath))
		{
			if (ParseFile(profilePath, models, positions))
				return true;
		}
		int form = 0;
		for (form = 0; form < PboFormCount(); form++)
		{
			string pboPath = PboPath(form, routeStem);
			if (ParseFile(pboPath, models, positions))
				return true;
		}
		return true;
	}

	// Number of listed wrecks for a stem, for the runner and the regression check.
	static int Count(string routeStem)
	{
		array<string> models = new array<string>;
		array<vector> positions = new array<vector>;
		Fill(routeStem, models, positions);
		return models.Count();
	}
}
