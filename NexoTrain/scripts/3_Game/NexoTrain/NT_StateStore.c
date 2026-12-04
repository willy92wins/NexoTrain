// NexoTrain persisted state. A/B slots with alternating write and read-back verify.
class NT_StateData
{
	int rev = 0;
	int lootEpoch = 0;
	int lootEpochTime = 0;
	bool crateOpened = false;
	int lotEpoch = -1;
	int lotState = 0;
}
class NT_StateStore
{
	ref NT_StateData m_State = new NT_StateData;
	int m_LastSlot = -1;
	bool m_LootLocked = false;
	bool m_CorruptStart = false;

	static string PathA()
	{
		return "$profile:NexoTrain/state.A.json";
	}
	static string PathB()
	{
		return "$profile:NexoTrain/state.B.json";
	}
	static string PathForSlot(int slot)
	{
		if (slot == 1)
			return PathB();
		return PathA();
	}
	NT_StateData State()
	{
		return m_State;
	}
	int Rev()
	{
		if (!m_State)
			return 0;
		return m_State.rev;
	}
	int LootEpoch()
	{
		if (!m_State)
			return 0;
		return m_State.lootEpoch;
	}
	bool CrateOpened()
	{
		if (!m_State)
			return false;
		return m_State.crateOpened;
	}
	int LotEpoch()
	{
		if (!m_State)
			return -1;
		return m_State.lotEpoch;
	}
	int LotState()
	{
		if (!m_State)
			return 0;
		return m_State.lotState;
	}
	int LootEpochTime()
	{
		if (!m_State)
			return 0;
		return m_State.lootEpochTime;
	}
	bool LootLocked()
	{
		return m_LootLocked;
	}
	bool CorruptStart()
	{
		return m_CorruptStart;
	}
	int StartLeg()
	{
		return 0;
	}
	int LastSlot()
	{
		return m_LastSlot;
	}
	static bool TryLoadSlot(int slot, out NT_StateData data)
	{
		data = new NT_StateData;
		string path = PathForSlot(slot);
		if (!FileExist(path))
			return false;
		string err = "";
		NT_StateData loaded = new NT_StateData;
		bool ok = JsonFileLoader<NT_StateData>.LoadFile(path, loaded, err);
		if (!ok)
			return false;
		if (!loaded || loaded.rev < 1)
			return false;
		data = loaded;
		return true;
	}
	void Load()
	{
		MakeDirectory("$profile:NexoTrain");
		m_State = new NT_StateData;
		m_LastSlot = -1;
		m_LootLocked = false;
		m_CorruptStart = false;
		NT_StateData dataA;
		NT_StateData dataB;
		bool validA = TryLoadSlot(0, dataA);
		bool validB = TryLoadSlot(1, dataB);
		if (validA && validB)
		{
			if (dataB.rev > dataA.rev)
			{
				m_State = dataB;
				m_LastSlot = 1;
			}
			else
			{
				m_State = dataA;
				m_LastSlot = 0;
			}
			return;
		}
		if (validA)
		{
			m_State = dataA;
			m_LastSlot = 0;
			return;
		}
		if (validB)
		{
			m_State = dataB;
			m_LastSlot = 1;
			return;
		}
		m_State = new NT_StateData;
		m_State.rev = 0;
		m_LastSlot = -1;
		if (!FileExist(PathA()) && !FileExist(PathB()))
		{
			Print("[NT] STATE_NEW");
			return;
		}
		// Whether the lot of this epoch was made is unknown: it counts as reserved, like after a crash
		// between the reservation and the delivery, so it is not made twice. The next loot reset frees it.
		m_State.lotEpoch = m_State.lootEpoch;
		m_State.lotState = 1;
		m_LootLocked = true;
		m_CorruptStart = true;
		Print("[NT] STATE_CORRUPT_START_LEG0");
	}
	bool WriteCurrent()
	{
		MakeDirectory("$profile:NexoTrain");
		if (!m_State)
			m_State = new NT_StateData;
		int slot = 0;
		if (m_LastSlot == 0)
			slot = 1;
		else if (m_LastSlot == 1)
			slot = 0;
		else
			slot = 0;
		NT_StateData nextState = new NT_StateData;
		nextState.rev = m_State.rev + 1;
		nextState.lootEpoch = m_State.lootEpoch;
		nextState.lootEpochTime = m_State.lootEpochTime;
		nextState.crateOpened = m_State.crateOpened;
		nextState.lotEpoch = m_State.lotEpoch;
		nextState.lotState = m_State.lotState;
		string crateText = "false";
		if (nextState.crateOpened)
			crateText = "true";
		string text = "{\"rev\":" + nextState.rev.ToString();
		text = text + ",\"lootEpoch\":" + nextState.lootEpoch.ToString();
		text = text + ",\"lootEpochTime\":" + nextState.lootEpochTime.ToString();
		text = text + ",\"crateOpened\":" + crateText;
		text = text + ",\"lotEpoch\":" + nextState.lotEpoch.ToString();
		text = text + ",\"lotState\":" + nextState.lotState.ToString() + "}";
		string path = PathForSlot(slot);
		FileHandle handle = OpenFile(path, FileMode.WRITE);
		if (handle == 0)
		{
			Print("[NT] STATE_WRITE_VERIFY_FAILED");
			return false;
		}
		FPrintln(handle, text);
		CloseFile(handle);
		NT_StateData verify;
		if (!TryLoadSlot(slot, verify))
		{
			Print("[NT] STATE_WRITE_VERIFY_FAILED");
			return false;
		}
		if (verify.rev != nextState.rev || verify.lootEpoch != nextState.lootEpoch || verify.lootEpochTime != nextState.lootEpochTime || verify.crateOpened != nextState.crateOpened || verify.lotEpoch != nextState.lotEpoch || verify.lotState != nextState.lotState)
		{
			Print("[NT] STATE_WRITE_VERIFY_FAILED");
			return false;
		}
		m_State = nextState;
		m_LastSlot = slot;
		return true;
	}
	bool BumpLootEpoch()
	{
		if (!m_State)
			m_State = new NT_StateData;
		m_State.lootEpoch = m_State.lootEpoch + 1;
		m_State.lootEpochTime = GetGame().GetTime() / 1000;
		return WriteCurrent();
	}
	// Durable reservation for one loot epoch: lotState 1, read back by WriteCurrent.
	bool ReserveLot(int epoch)
	{
		if (!m_State)
			m_State = new NT_StateData;
		if (m_State.lotEpoch == epoch && m_State.lotState != 0)
			return false;
		m_State.lotEpoch = epoch;
		m_State.lotState = 1;
		return WriteCurrent();
	}
	// Delivered lot: lotState 2 and crateOpened, read back by WriteCurrent.
	bool SetLotDelivered(int epoch)
	{
		if (!m_State)
			m_State = new NT_StateData;
		m_State.lotEpoch = epoch;
		m_State.lotState = 2;
		m_State.crateOpened = true;
		return WriteCurrent();
	}
	// Reset for a new loot epoch at train time nowTrainSec: epoch advances, lot cleared.
	bool ResetLootEpoch(int nowTrainSec)
	{
		if (!m_State)
			m_State = new NT_StateData;
		m_State.lootEpoch = m_State.lootEpoch + 1;
		m_State.lootEpochTime = nowTrainSec;
		m_State.crateOpened = false;
		m_State.lotEpoch = -1;
		m_State.lotState = 0;
		return WriteCurrent();
	}
	bool SetCrateOpened(bool opened)
	{
		if (!m_State)
			m_State = new NT_StateData;
		if (m_State.crateOpened == opened)
			return true;
		m_State.crateOpened = opened;
		return WriteCurrent();
	}
}
