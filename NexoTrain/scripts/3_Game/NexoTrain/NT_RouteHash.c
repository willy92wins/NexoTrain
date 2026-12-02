// NexoTrain route hash. FNV-1a 32-bit over the route file bytes, and raw file text access.
class NT_FileText
{
	static string ReadAll(string path, out bool readOk)
	{
		readOk = false;
		string text = "";
		// No FileExist gate: it does not see every PBO path form, while OpenFile does.
		FileHandle handle = OpenFile(path, FileMode.READ);
		if (handle == 0)
			return text;
		// One ReadFile call, as JsonFileLoader does (jsonfileloader.c:19): FGets on the
		// single-line ~1 MB route is the suspected cause of heap corruption 0xc0000374.
		ReadFile(handle, text, 100000000);
		CloseFile(handle);
		readOk = true;
		return text;
	}
}

class NT_RouteHash
{
	// Printable ASCII codes 32 to 126, in order, for byte lookup without a char-code API.
	static string Charset()
	{
		return " !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~";
	}

	static int ByteOf(string ch)
	{
		if (ch == "\n")
			return 10;
		if (ch == "\r")
			return 13;
		if (ch == "\t")
			return 9;
		int idx = Charset().IndexOf(ch);
		if (idx < 0)
			return 63;
		return idx + 32;
	}

	// F3_SPEC v1.1 section 5: the engine's native string hash (enstring.c:223) mixed with the
	// length. A per-character FNV loop over ~1 MB did not finish within the freeze-check window.
	static int FromText(string text)
	{
		return text.Hash() ^ (text.Length() * 16777619);
	}

	static int FromFile(string path, out bool readOk)
	{
		string text = NT_FileText.ReadAll(path, readOk);
		if (!readOk)
			return 0;
		return FromText(text);
	}
}
