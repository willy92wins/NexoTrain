// NexoTrain F2 1D core. Configuration defaults and JSONL evidence log.
// Crate loot configuration. The JSON key for an item class is the reserved word
// "class", which cannot be a member name, so the className members stay empty after
// JsonFileLoader and are filled from the raw file text (the consist reader does the same).
class NT_CrateLootDepotClass
{
	string className = "";
	int nominal = 1;
	int min = 0;
}
class NT_CrateLootDepotCfg
{
	// Depot position as "x y z" for the server kit. The runtime depot position stays
	// NT_ConfigData.depotPos; this entry carries the position for types.xml generation.
	string pos = "";
	ref array<ref NT_CrateLootDepotClass> classes = new array<ref NT_CrateLootDepotClass>;
}
class NT_CrateLootListEntry
{
	string className = "";
	float weight = 1.0;
	int min = 1;
	int max = 1;
	ref array<string> attachments = new array<string>;
}
class NT_CrateLootListCfg
{
	int countMin = 3;
	int countMax = 6;
	ref array<ref NT_CrateLootListEntry> entries = new array<ref NT_CrateLootListEntry>;
}
class NT_CrateLootLbcoreCfg
{
	ref array<string> presets = new array<string>;
}
class NT_CrateLootCfg
{
	string mode = "depot";
	int maxItems = 10;
	ref NT_CrateLootDepotCfg depot = new NT_CrateLootDepotCfg;
	ref NT_CrateLootListCfg list = new NT_CrateLootListCfg;
	ref NT_CrateLootLbcoreCfg lbcore = new NT_CrateLootLbcoreCfg;
}
class NT_ConfigData
{
	float vmax = 11.0;
	float accel = 0.5;
	float brake = 0.8;
	float dwellManeuver = 20.0;
	float dwellTerminal = 120.0;
	string stopMode = "all";
	string activeRoute = "red_completa";
	float sweepHalfWidth = 1.6;
	float sweepMargin = 0.3;
	bool clientPose = true;
	int lootCooldownS = 3600;
	float storeRadiusM = 30.0;
	float resetClearM = 150.0;
	// Below dwellManeuver: an open that ends after the departure is rejected.
	float crateOpenS = 10.0;
	// Empty means auto: 30 m beside the itinerary start, on the ground. Otherwise "x y z".
	string depotPos = "";
	// Depot refill: at service start and at each loot reset the depot is topped up to this many
	// loose crate-loot items (the CE does not respawn it without players). 0 disables the refill.
	int depotTarget = 10;
	// F7 performance instrumentation. Off by default; the test runner turns it on.
	bool perfLog = false;
	int perfWindowS = 10;
	// Client only: writes the train pose seen by this client to $profile:NexoTrain/posediag.jsonl.
	// 1 = normal movement. 2 = also plays the 0.9.0-rc3 movement for comparison, 20 s each.
	int poseDiag = 0;
	ref NT_CrateLootCfg crateLoot = new NT_CrateLootCfg;
}
class NT_Config
{
	static ref NT_ConfigData s_Data;
	static bool s_Exists = false;
	static string Path()
	{
		return "$profile:NexoTrain/config.json";
	}
	static NT_ConfigData LoadOrCreateDefault()
	{
		if (s_Data)
			return s_Data;
		s_Data = new NT_ConfigData;
		MakeDirectory("$profile:NexoTrain");
		string err = "";
		if (FileExist(Path()))
		{
			NT_ConfigData loaded = new NT_ConfigData;
			bool ok = JsonFileLoader<NT_ConfigData>.LoadFile(Path(), loaded, err);
			if (ok)
			{
				s_Data = loaded;
				s_Exists = true;
				FillCrateLootClassNames(s_Data, Path());
				return s_Data;
			}
			Print("[NT] config.json load failed: " + err);
			NT_Log.Write("CONFIG.load", "config.json load", "defaults or file values", err, false, false, "FAIL", "");
			return s_Data;
		}
		s_Exists = false;
		return s_Data;
	}
	static bool Exists()
	{
		LoadOrCreateDefault();
		return s_Exists;
	}
	static int FindKey(string text, string needle, int startAt)
	{
		int limit = text.Length() - needle.Length();
		int i = startAt;
		if (i < 0)
			i = 0;
		for (i = i; i <= limit; i++)
		{
			if (text.Substring(i, needle.Length()) == needle)
				return i;
		}
		return -1;
	}
	// Values of the "class" keys in text[startAt, endAt), in file order.
	static void ExtractClassValues(string text, int startAt, int endAt, array<string> values)
	{
		values.Clear();
		if (startAt < 0)
			return;
		if (endAt < 0 || endAt > text.Length())
			endAt = text.Length();
		int searchFrom = startAt;
		while (searchFrom < endAt)
		{
			int keyPos = FindKey(text, "\"class\"", searchFrom);
			if (keyPos < 0 || keyPos >= endAt)
				return;
			int colon = FindKey(text, ":", keyPos);
			if (colon < 0 || colon >= endAt)
				return;
			int quoteA = FindKey(text, "\"", colon + 1);
			if (quoteA < 0 || quoteA >= endAt)
				return;
			int quoteB = FindKey(text, "\"", quoteA + 1);
			if (quoteB < 0 || quoteB > endAt)
				return;
			values.Insert(text.Substring(quoteA + 1, quoteB - quoteA - 1));
			searchFrom = quoteB + 1;
		}
	}
	// The depot section runs to the list key, the list section to the lbcore key.
	static void FillCrateLootClassNames(NT_ConfigData data, string path)
	{
		if (!data || !data.crateLoot)
			return;
		NT_CrateLootCfg lootCfg = data.crateLoot;
		int depotCount = 0;
		int listCount = 0;
		if (lootCfg.depot && lootCfg.depot.classes)
			depotCount = lootCfg.depot.classes.Count();
		if (lootCfg.list && lootCfg.list.entries)
			listCount = lootCfg.list.entries.Count();
		if (depotCount <= 0 && listCount <= 0)
			return;
		bool readOk = false;
		string text = NT_FileText.ReadAll(path, readOk);
		if (!readOk)
			return;
		int depotAt = FindKey(text, "\"depot\"", 0);
		int listAt = FindKey(text, "\"list\"", 0);
		int lbcoreAt = FindKey(text, "\"lbcore\"", 0);
		array<string> values = new array<string>;
		if (depotCount > 0 && depotAt >= 0)
		{
			int depotEnd = listAt;
			if (depotEnd < 0)
				depotEnd = lbcoreAt;
			ExtractClassValues(text, depotAt, depotEnd, values);
			int i = 0;
			for (i = 0; i < depotCount && i < values.Count(); i++)
			{
				NT_CrateLootDepotClass depotClass = lootCfg.depot.classes.Get(i);
				if (depotClass)
					depotClass.className = values.Get(i);
			}
		}
		if (listCount > 0 && listAt >= 0)
		{
			ExtractClassValues(text, listAt, lbcoreAt, values);
			int j = 0;
			for (j = 0; j < listCount && j < values.Count(); j++)
			{
				NT_CrateLootListEntry entry = lootCfg.list.entries.Get(j);
				if (entry)
					entry.className = values.Get(j);
			}
		}
	}
	// Crate loot configuration with the defaults applied. Never null.
	static NT_CrateLootCfg CrateLoot()
	{
		NT_ConfigData data = LoadOrCreateDefault();
		if (data && data.crateLoot)
			return data.crateLoot;
		NT_CrateLootCfg fallback = new NT_CrateLootCfg;
		return fallback;
	}
	static string ActiveRouteStem()
	{
		NT_ConfigData data = LoadOrCreateDefault();
		if (data && data.activeRoute != "")
			return data.activeRoute;
		return "red_completa";
	}
	static int LootCooldownS()
	{
		NT_ConfigData data = LoadOrCreateDefault();
		if (data && data.lootCooldownS > 0)
			return data.lootCooldownS;
		return 3600;
	}
	static float StoreRadiusM()
	{
		NT_ConfigData data = LoadOrCreateDefault();
		if (data && data.storeRadiusM > 0.0)
			return data.storeRadiusM;
		return 30.0;
	}
	static float ResetClearM()
	{
		NT_ConfigData data = LoadOrCreateDefault();
		if (data && data.resetClearM > 0.0)
			return data.resetClearM;
		return 150.0;
	}
	// Loose crate-loot items the depot is topped up to; 0 disables the refill.
	static int DepotTarget()
	{
		NT_ConfigData data = LoadOrCreateDefault();
		if (data && data.depotTarget >= 0)
			return data.depotTarget;
		return 10;
	}
	static float CrateOpenS()
	{
		NT_ConfigData data = LoadOrCreateDefault();
		if (data && data.crateOpenS > 0.0)
			return data.crateOpenS;
		return 10.0;
	}
	// Configured depot position, or vector.Zero for the auto position beside the itinerary start.
	static vector DepotPos()
	{
		NT_ConfigData data = LoadOrCreateDefault();
		if (!data || data.depotPos == "")
			return vector.Zero;
		array<string> parts = new array<string>;
		data.depotPos.Split(" ", parts);
		if (parts.Count() < 3)
			return vector.Zero;
		return Vector(parts.Get(0).ToFloat(), parts.Get(1).ToFloat(), parts.Get(2).ToFloat());
	}
	static string RoutePath()
	{
		NT_ConfigData data = LoadOrCreateDefault();
		string stem = "red_completa";
		if (data && data.activeRoute != "")
			stem = data.activeRoute;
		return "$profile:NexoTrain/" + stem + ".json";
	}
	static bool PerfLog()
	{
		NT_ConfigData data = LoadOrCreateDefault();
		if (!data)
			return false;
		return data.perfLog;
	}
	static int PoseDiag()
	{
		NT_ConfigData data = LoadOrCreateDefault();
		if (!data)
			return 0;
		return data.poseDiag;
	}
	static int PerfWindowS()
	{
		NT_ConfigData data = LoadOrCreateDefault();
		if (data && data.perfWindowS > 0)
			return data.perfWindowS;
		return 10;
	}
}
class NT_Log
{
	static string s_RunId = "f2-default";
	static string s_RutaHash = "";
	static void Init(string runId)
	{
		s_RunId = runId;
		MakeDirectory("$profile:NexoTrain");
		MakeDirectory("$profile:NexoTrain/f2");
	}
	static string FilePath()
	{
		return "$profile:NexoTrain/f2/" + s_RunId + ".jsonl";
	}
	static string Esc(string s)
	{
		string outStr = "";
		int i = 0;
		int n = s.Length();
		for (i = 0; i < n; i++)
		{
			string ch = s.Substring(i, 1);
			if (ch == "\"")
				outStr = outStr + "\\\"";
			else if (ch == "\\")
				outStr = outStr + "\\\\";
			else if (ch == "\n")
				outStr = outStr + "\\n";
			else
				outStr = outStr + ch;
		}
		return outStr;
	}
	static void Write(string fixture, string asercion, string esperado, string observado, bool estimulo, bool control, string resultado, string datosJson)
	{
		string ver = "";
		GetGame().GetVersion(ver);
		string mapa = GetGame().GetWorldName();
		string line = "";
		line = line + "{\"fase\":\"F2\"";
		line = line + ",\"fixture\":\"" + Esc(fixture) + "\"";
		line = line + ",\"build\":\"" + Esc(ver) + "\"";
		line = line + ",\"mapa\":\"" + Esc(mapa) + "\"";
		line = line + ",\"rutaHash\":\"" + Esc(s_RutaHash) + "\"";
		line = line + ",\"asercion\":\"" + Esc(asercion) + "\"";
		line = line + ",\"esperado\":\"" + Esc(esperado) + "\"";
		line = line + ",\"observado\":\"" + Esc(observado) + "\"";
		if (estimulo)
			line = line + ",\"estimulo_aplicado\":true";
		else
			line = line + ",\"estimulo_aplicado\":false";
		if (control)
			line = line + ",\"control_ejecutado\":true";
		else
			line = line + ",\"control_ejecutado\":false";
		line = line + ",\"resultado\":\"" + Esc(resultado) + "\"";
		if (datosJson != "")
			line = line + ",\"datos\":" + datosJson;
		line = line + "}";
		FileHandle fh = OpenFile(FilePath(), FileMode.APPEND);
		if (fh != 0)
		{
			FPrintln(fh, line);
			CloseFile(fh);
		}
	}
	static void Info(string fixture, string asercion, string observado, string datosJson)
	{
		Write(fixture, asercion, "", observado, false, false, "INFO", datosJson);
	}
}
