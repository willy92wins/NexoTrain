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
	// crateOpenS of the server config. The client times the open action with it, not with its own file.
	float m_NT_OpenS = 0;
	// Consist index of the wagon that carries the crate, -1 until the server sets it.
	int m_NT_CarPiece = -1;
	static NT_LockedCrate s_NT_ClientCrate;

	void NT_LockedCrate()
	{
		RegisterNetSyncVariableFloat("m_NT_OpenS", 0, 0, 1);
		RegisterNetSyncVariableInt("m_NT_CarPiece");
		s_NT_ClientCrate = this;
	}

	void NT_SetCarPiece(int pieceIndex)
	{
		m_NT_CarPiece = pieceIndex;
		SetSynchDirty();
	}

	// Server and client: the crate stands in the middle of the deck of its wagon.
	void NT_PlaceOnCar(NT_Car_Base flat)
	{
		vector mat[4];
		flat.GetTransform(mat);
		vector offset = Vector(0, 0.774 + 0.05, 0);
		vector pos = mat[3] + mat[0] * offset[0];
		pos = pos + mat[1] * offset[1];
		pos = pos + mat[2] * offset[2];
		vector crateMat[4];
		crateMat[0] = mat[0];
		crateMat[1] = mat[1];
		crateMat[2] = mat[2];
		crateMat[3] = pos;
		SetTransform(crateMat);
		Update();
	}

	// Client only, after the pieces of the frame: the crate moves with the wagon the player sees.
	static void NT_ClientFrameCrate()
	{
		NT_LockedCrate crate = s_NT_ClientCrate;
		if (!crate || crate.m_NT_CarPiece < 0)
			return;
		if (!NT_Car_Base.NT_ClientPoseEnabled() || NT_Car_Base.s_NT_DiagMode != 0)
			return;
		NT_Car_Base flat = NT_Car_Base.NT_KnownPieceByIndex(crate.m_NT_CarPiece);
		if (!flat || !flat.m_NT_HasFramePose)
			return;
		if (vector.DistanceSq(crate.m_NT_LastFlatPos, flat.m_NT_FramePos) < 0.00000001 && vector.DistanceSq(crate.GetPosition(), crate.m_NT_LastCratePos) < 0.000001)
			return;
		crate.NT_PlaceOnCar(flat);
		crate.m_NT_LastFlatPos = flat.m_NT_FramePos;
		crate.m_NT_LastCratePos = crate.GetPosition();
	}

	vector m_NT_LastFlatPos = vector.Zero;
	vector m_NT_LastCratePos = vector.Zero;

	void NT_SetOpenSeconds(float seconds)
	{
		m_NT_OpenS = seconds;
		SetSynchDirty();
	}

	float NT_OpenSeconds()
	{
		if (m_NT_OpenS > 0.0)
			return m_NT_OpenS;
		return NT_Config.CrateOpenS();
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
