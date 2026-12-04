// NexoTrain consist definition. Pieces listed front to back, piece 0 at the leading end.
class NT_ConsistPieceDef
{
	string className = "";
	float length_m = 0.0;
	float bogieHalf_m = 0.0;
	float bottomOffset_m = 0.0;
	bool reversed = false;
	string role = "";
	bool store = false;
}

class NT_ConsistFile
{
	string schema = "nexotrain.consist/1";
	float gap_m = 0.5;
	ref array<ref NT_ConsistPieceDef> pieces = new array<ref NT_ConsistPieceDef>;
}

class NT_ConsistDef
{
	ref NT_ConsistFile m_File = new NT_ConsistFile;
	float m_SumLength = 0.0;
	float m_GapEff = 0.0;
	float m_RouteLength = 0.0;
	string m_LastError = "";
	bool m_FromFile = false;
	string m_SourcePath = "";

	string LastError()
	{
		return m_LastError;
	}

	bool FromFile()
	{
		return m_FromFile;
	}

	string SourcePath()
	{
		return m_SourcePath;
	}

	static string FilePath()
	{
		return "$profile:NexoTrain/consist.json";
	}

	// Measured defaults per car class (2026-12-01):
	// - bottomOffset: height of the model origin above the route line. The head of the rails is 1.064 m above the line;
	//   the wheels touch 1.034 m above it (flange 0.03 m below the head). Depth of the wheels under the origin, from the
	//   meshes: 742 2.166, box 1.588, tanker 1.762, flat 0.383.
	// - bogieHalf: lowest collision-geometry clusters from upward raycasts: 742 +-3.1, tanker +-3.3.
	//   The box and flat geometry has no wheels, so they keep 0.32 * length (unmeasured).
	static float MeasuredBottomOffset(string className)
	{
		if (className.IndexOf("WagonBox") >= 0)
			return 2.62;
		if (className.IndexOf("WagonFlat") >= 0)
			return 1.42;
		if (className.IndexOf("WagonTanker") >= 0)
			return 2.8;
		if (className.IndexOf("742") >= 0)
			return 3.2;
		return 0.0;
	}
	static float MeasuredBogieHalf(string className, float length)
	{
		if (className.IndexOf("742") >= 0)
			return 3.1;
		if (className.IndexOf("WagonTanker") >= 0)
			return 3.3;
		return 0.32 * length;
	}

	static bool DefaultStoreFor(string className)
	{
		if (className.IndexOf("WagonBox") >= 0)
			return true;
		if (className.IndexOf("WagonTanker") >= 0)
			return true;
		return false;
	}

	void AddPiece(string className, float length, bool reversedFlag, string role)
	{
		NT_ConsistPieceDef piece = new NT_ConsistPieceDef;
		piece.className = className;
		piece.length_m = length;
		piece.bogieHalf_m = MeasuredBogieHalf(className, length);
		piece.bottomOffset_m = MeasuredBottomOffset(className);
		piece.reversed = reversedFlag;
		piece.role = role;
		piece.store = DefaultStoreFor(className);
		m_File.pieces.Insert(piece);
	}

	void BuildDefault()
	{
		m_File = new NT_ConsistFile;
		m_File.schema = "nexotrain.consist/1";
		m_File.gap_m = 0.5;
		AddPiece("NT_Car_742Blue", 13.29, false, "loco");
		AddPiece("NT_Car_WagonBox", 14.51, false, "wagon");
		AddPiece("NT_Car_WagonTanker", 11.33, false, "wagon");
		AddPiece("NT_Car_WagonFlat", 17.19, false, "wagon");
		AddPiece("NT_Car_WagonTanker", 11.33, false, "wagon");
		AddPiece("NT_Car_WagonBox", 14.51, false, "wagon");
		AddPiece("NT_Car_742Red", 13.29, true, "loco");
		m_FromFile = false;
		m_SourcePath = "default";
	}

	// Loads $profile:NexoTrain/consist.json when present, then the PBO copies in
	// NT_RouteLoader form order, otherwise builds the mod default.
	// Returns false when a present file cannot be parsed or fails validation.
	bool LoadOrDefault(float routeLength)
	{
		m_RouteLength = routeLength;
		if (FileExist(FilePath()))
		{
			if (LoadFromPath(FilePath(), routeLength))
			{
				NT_RouteLoader.RecordConsistSource(FilePath(), "profile");
				return true;
			}
			return false;
		}
		int form = 0;
		for (form = 0; form < NT_RouteLoader.PboConsistFormCount(); form++)
		{
			string pboPath = NT_RouteLoader.PboConsistPath(form);
			if (LoadFromPath(pboPath, routeLength))
			{
				NT_RouteLoader.RecordConsistSource(pboPath, "pbo" + form.ToString());
				return true;
			}
			if (m_LastError == "CONSIST_TOO_LONG")
				return false;
		}
		BuildDefault();
		NT_RouteLoader.RecordConsistSource(m_SourcePath, "default");
		return Validate(routeLength);
	}

	int FindText(string text, string needle, int startAt)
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

	// The JSON key for a piece class is the reserved word "class", which cannot be a member
	// name, so JsonFileLoader leaves className empty and the names are read from the raw text.
	void FillClassNames(string path)
	{
		bool readOk = false;
		string text = NT_FileText.ReadAll(path, readOk);
		if (!readOk)
			return;
		int searchFrom = 0;
		int pieceIdx = 0;
		while (pieceIdx < Count())
		{
			NT_ConsistPieceDef piece = m_File.pieces.Get(pieceIdx);
			if (!piece)
				return;
			if (piece.className != "")
			{
				pieceIdx = pieceIdx + 1;
				continue;
			}
			int keyPos = FindText(text, "\"class\"", searchFrom);
			if (keyPos < 0)
				return;
			int colon = FindText(text, ":", keyPos);
			if (colon < 0)
				return;
			int quoteA = FindText(text, "\"", colon + 1);
			if (quoteA < 0)
				return;
			int quoteB = FindText(text, "\"", quoteA + 1);
			if (quoteB < 0)
				return;
			piece.className = text.Substring(quoteA + 1, quoteB - quoteA - 1);
			searchFrom = quoteB + 1;
			pieceIdx = pieceIdx + 1;
		}
	}

	// The "store" key is optional in consist.json: WagonBox and WagonTanker default to true.
	void FillStoreFlags(string path)
	{
		bool readOk = false;
		string text = NT_FileText.ReadAll(path, readOk);
		if (!readOk)
			return;
		int searchFrom = 0;
		int pieceIdx = 0;
		while (pieceIdx < Count())
		{
			NT_ConsistPieceDef piece = m_File.pieces.Get(pieceIdx);
			if (!piece)
				return;
			int classKey = FindText(text, "\"class\"", searchFrom);
			if (classKey < 0)
				return;
			int nextClass = FindText(text, "\"class\"", classKey + 1);
			int storeKey = FindText(text, "\"store\"", classKey);
			if (storeKey >= 0 && (nextClass < 0 || storeKey < nextClass))
			{
				int colon = FindText(text, ":", storeKey);
				if (colon >= 0)
				{
					string tail = text.Substring(colon + 1, 8);
					if (tail.IndexOf("true") >= 0)
						piece.store = true;
					else if (tail.IndexOf("false") >= 0)
						piece.store = false;
				}
			}
			else
			{
				piece.store = DefaultStoreFor(piece.className);
			}
			if (nextClass < 0)
				return;
			searchFrom = nextClass;
			pieceIdx = pieceIdx + 1;
		}
	}

	bool LoadFromPath(string path, float routeLength)
	{
		m_RouteLength = routeLength;
		NT_ConsistFile loaded = new NT_ConsistFile;
		string err = "";
		bool ok = JsonFileLoader<NT_ConsistFile>.LoadFile(path, loaded, err);
		if (!ok)
		{
			m_LastError = err;
			return false;
		}
		m_File = loaded;
		m_FromFile = true;
		m_SourcePath = path;
		FillClassNames(path);
		FillStoreFlags(path);
		return Validate(routeLength);
	}

	bool Validate(float routeLength)
	{
		m_RouteLength = routeLength;
		m_SumLength = 0.0;
		m_GapEff = 0.0;
		if (!m_File || !m_File.pieces || m_File.pieces.Count() <= 0)
		{
			m_LastError = "consist has no pieces";
			return false;
		}
		if (m_File.schema != "" && m_File.schema != "nexotrain.consist/1")
		{
			m_LastError = "unknown consist schema: " + m_File.schema;
			return false;
		}
		int i = 0;
		for (i = 0; i < m_File.pieces.Count(); i++)
		{
			NT_ConsistPieceDef piece = m_File.pieces.Get(i);
			if (!piece)
			{
				m_LastError = "consist piece is null";
				return false;
			}
			if (piece.className == "")
			{
				m_LastError = "consist piece has no class";
				return false;
			}
			if (piece.length_m <= 0.0)
			{
				m_LastError = "consist piece has no length";
				return false;
			}
			if (piece.bogieHalf_m <= 0.0)
				piece.bogieHalf_m = MeasuredBogieHalf(piece.className, piece.length_m);
			if (piece.bottomOffset_m == 0.0)
				piece.bottomOffset_m = MeasuredBottomOffset(piece.className);
			if (piece.bogieHalf_m > piece.length_m * 0.5)
				piece.bogieHalf_m = piece.length_m * 0.5;
			m_SumLength = m_SumLength + piece.length_m;
		}
		int n = m_File.pieces.Count();
		if (n > 1)
		{
			if (routeLength <= 0.0)
			{
				m_LastError = "route consist length is not positive";
				return false;
			}
			m_GapEff = (routeLength - m_SumLength) / (n - 1);
		}
		else
		{
			m_GapEff = m_File.gap_m;
		}
		if (m_GapEff < m_File.gap_m)
		{
			m_LastError = "CONSIST_TOO_LONG";
			return false;
		}
		return true;
	}

	int Count()
	{
		if (!m_File || !m_File.pieces)
			return 0;
		return m_File.pieces.Count();
	}

	bool PieceStore(int index)
	{
		NT_ConsistPieceDef piece = Piece(index);
		if (!piece)
			return false;
		return piece.store;
	}

	NT_ConsistPieceDef Piece(int index)
	{
		if (!m_File || !m_File.pieces)
			return null;
		if (index < 0 || index >= m_File.pieces.Count())
			return null;
		return m_File.pieces.Get(index);
	}

	float SumLength()
	{
		return m_SumLength;
	}

	float GapEff()
	{
		return m_GapEff;
	}

	float GapConfigured()
	{
		if (!m_File)
			return 0.5;
		return m_File.gap_m;
	}

	float RouteLength()
	{
		return m_RouteLength;
	}
}
