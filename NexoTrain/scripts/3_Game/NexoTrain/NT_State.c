// NexoTrain runtime state. Data only; no persistence in F2.
class NT_State
{
	int cycleStartMs = 0;
	int keyframeCursor = 0;
	int legIndex = 0;

	void NT_State()
	{
		cycleStartMs = 0;
		keyframeCursor = 0;
		legIndex = 0;
	}
	void Reset(int startMs)
	{
		cycleStartMs = startMs;
		keyframeCursor = 0;
		legIndex = 0;
	}
}
