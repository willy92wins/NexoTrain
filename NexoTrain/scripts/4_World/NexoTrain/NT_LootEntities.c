// NexoTrain loot entities. Server-filled cargo store, locked crate and CE loot depot.
class NT_CargoStore extends Container_Base
{
	bool m_NT_Sealed = false;
	static int s_NT_LiveCount = 0;

	void NT_CargoStore()
	{
	}

	void ~NT_CargoStore()
	{
	}

	// Live count follows the engine lifecycle (EEInit/EEDelete, entityai.c:905/946): a script
	// destructor count reached 250 in a 40 min soak while the services held at most 13, so the
	// engine callbacks are the counted signal.
	override void EEInit()
	{
		super.EEInit();
		s_NT_LiveCount = s_NT_LiveCount + 1;
		NT_Perf.RegisterEntityDelta(1);
	}

	override void EEDelete(EntityAI parent)
	{
		super.EEDelete(parent);
		s_NT_LiveCount = s_NT_LiveCount - 1;
		NT_Perf.RegisterEntityDelta(-1);
	}

	static int NT_LiveCount()
	{
		return s_NT_LiveCount;
	}

	void NT_Seal()
	{
		m_NT_Sealed = true;
	}

	bool NT_IsSealed()
	{
		return m_NT_Sealed;
	}

	override bool CanReceiveItemIntoCargo(EntityAI item)
	{
		if (m_NT_Sealed)
			return false;
		return super.CanReceiveItemIntoCargo(item);
	}

	override bool CanReceiveAttachment(EntityAI attachment, int slotId)
	{
		if (m_NT_Sealed)
			return false;
		return super.CanReceiveAttachment(attachment, slotId);
	}

	override bool CanPutInCargo(EntityAI parent)
	{
		return false;
	}

	override bool CanPutIntoHands(EntityAI parent)
	{
		return false;
	}
}

class NT_LockedCrate extends GunCase_ColorBase
{
	bool m_NT_ServerFilling = false;
	static int s_NT_LiveCount = 0;

	void NT_LockedCrate()
	{
	}

	void ~NT_LockedCrate()
	{
	}

	// Live count follows the engine lifecycle (EEInit/EEDelete, entityai.c:905/946): a script
	// destructor count reached 250 in a 40 min soak while the services held at most 13, so the
	// engine callbacks are the counted signal.
	override void EEInit()
	{
		super.EEInit();
		s_NT_LiveCount = s_NT_LiveCount + 1;
		NT_Perf.RegisterEntityDelta(1);
	}

	override void EEDelete(EntityAI parent)
	{
		super.EEDelete(parent);
		s_NT_LiveCount = s_NT_LiveCount - 1;
		NT_Perf.RegisterEntityDelta(-1);
	}

	static int NT_LiveCount()
	{
		return s_NT_LiveCount;
	}

	void NT_SetServerFilling(bool filling)
	{
		m_NT_ServerFilling = filling;
	}

	bool NT_IsServerFilling()
	{
		return m_NT_ServerFilling;
	}

	bool NT_IsLocked()
	{
		return !IsOpen();
	}

	override bool CanReceiveItemIntoCargo(EntityAI item)
	{
		if (m_NT_ServerFilling)
		{
			if (GetHealthLevel() == GameConstants.STATE_RUINED)
				return false;
			return true;
		}
		return false;
	}

	override bool CanReceiveAttachment(EntityAI attachment, int slotId)
	{
		if (m_NT_ServerFilling)
			return super.CanReceiveAttachment(attachment, slotId);
		return false;
	}

	override bool CanPutInCargo(EntityAI parent)
	{
		return false;
	}

	override bool CanPutIntoHands(EntityAI parent)
	{
		return false;
	}

	override void SetActions()
	{
		super.SetActions();
		AddAction(ActionNT_OpenCrate);
	}
}

class NT_LootDepot extends House
{
	static int s_NT_LiveCount = 0;

	void NT_LootDepot()
	{
	}

	void ~NT_LootDepot()
	{
	}

	// Live count follows the engine lifecycle (EEInit/EEDelete, entityai.c:905/946): a script
	// destructor count reached 250 in a 40 min soak while the services held at most 13, so the
	// engine callbacks are the counted signal.
	override void EEInit()
	{
		super.EEInit();
		s_NT_LiveCount = s_NT_LiveCount + 1;
		NT_Perf.RegisterEntityDelta(1);
	}

	override void EEDelete(EntityAI parent)
	{
		super.EEDelete(parent);
		s_NT_LiveCount = s_NT_LiveCount - 1;
		NT_Perf.RegisterEntityDelta(-1);
	}

	static int NT_LiveCount()
	{
		return s_NT_LiveCount;
	}
}
