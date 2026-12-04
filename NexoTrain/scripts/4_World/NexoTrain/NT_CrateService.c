// NexoTrain crate service. One locked crate on the first flat wagon, opened for one lot per epoch.
class NT_CrateService
{
	ref NT_TrainService m_Train;
	NT_LockedCrate m_Crate;
	int m_FlatPieceIndex = -1;
	int m_MutexOpener = 0;
	bool m_MutexHeld = false;
	int m_LotsDelivered = 0;
	int m_LastFillCount = 0;
	// Epoch whose lot is in the open crate but not marked delivered yet; -1 = none.
	int m_PendingDeliverEpoch = -1;
	int m_PendingDeliverMs = 0;
	bool m_TestCrashAfterReserve = false;
	// Reused fill buffer: the fill runs on an open, not on the per-tick path.
	ref array<EntityAI> m_FillItems = new array<EntityAI>;
	// Crate loot mode state, validated once at service start.
	bool m_LootValidated = false;
	bool m_LootValid = true;
	bool m_LootFallback = false;
	string m_LootMode = "depot";
	int m_MaxItems = 10;
	int m_LastCapRemoved = 0;

	void Init(NT_TrainService train)
	{
		m_Train = train;
	}

	NT_LockedCrate Crate()
	{
		return m_Crate;
	}

	int FlatPieceIndex()
	{
		return m_FlatPieceIndex;
	}

	int LotsDelivered()
	{
		return m_LotsDelivered;
	}

	int LastFillCount()
	{
		return m_LastFillCount;
	}

	bool MutexHeld()
	{
		return m_MutexHeld;
	}

	int CrateItemCount()
	{
		return NT_LootService.CargoItemCount(m_Crate);
	}

	bool CrateLocked()
	{
		if (!m_Crate)
			return false;
		return m_Crate.NT_IsLocked();
	}

	int FindFlatPiece()
	{
		if (!m_Train)
			return -1;
		NT_ConsistDef consist = m_Train.ConsistDef();
		int i = 0;
		for (i = 0; i < m_Train.PieceCount(); i++)
		{
			NT_ConsistPieceDef piece = null;
			if (consist)
				piece = consist.Piece(i);
			if (piece && piece.className.IndexOf("WagonFlat") >= 0)
				return i;
			NT_Car_Base car = m_Train.PieceAt(i);
			if (car && car.GetType().IndexOf("WagonFlat") >= 0)
				return i;
		}
		return -1;
	}

	// One crate per train, at service start on the first flat wagon. A restart never
	// makes a new lot: with crateOpened set for the epoch the crate starts open and empty.
	void CreateCrate()
	{
		if (m_Crate || !m_Train)
			return;
		m_FlatPieceIndex = FindFlatPiece();
		if (m_FlatPieceIndex < 0)
		{
			Print("[NT] CRATE_NO_FLAT_WAGON");
			return;
		}
		NT_Car_Base flat = m_Train.PieceAt(m_FlatPieceIndex);
		if (!flat)
			return;
		vector spawnPos = flat.GetPosition() + Vector(0, 5, 0);
		int flags = ECE_NOPERSISTENCY_WORLD | ECE_NOPERSISTENCY_CHAR;
		Object obj = GetGame().CreateObjectEx("NT_LockedCrate", spawnPos, flags);
		m_Crate = NT_LockedCrate.Cast(obj);
		if (!m_Crate)
		{
			Print("[NT] CRATE_CREATE_FAILED");
			return;
		}
		m_Crate.DisableSimulation(true);
		m_Crate.NT_SetOpenSeconds(NT_Config.CrateOpenS());
		m_Crate.NT_SetCarPiece(m_FlatPieceIndex);
		NT_StateStore stateStore = m_Train.StateStore();
		if (stateStore && stateStore.CrateOpened())
			m_Crate.Open();
		else
			m_Crate.Close();
		FollowCrate();
		ValidateCrateLoot();
		Print("[NT] CRATE_CREATED piece=" + m_FlatPieceIndex.ToString() + " opened=" + m_Crate.IsOpen().ToString());
	}

	static bool ClassExists(string className)
	{
		if (className == "")
			return false;
		if (GetGame().ConfigIsExisting("CfgVehicles " + className))
			return true;
		if (GetGame().ConfigIsExisting("CfgWeapons " + className))
			return true;
		if (GetGame().ConfigIsExisting("CfgMagazines " + className))
			return true;
		return false;
	}

	// Validation once at service start. An invalid configuration never stops the open:
	// the crate is delivered empty and the A/B state is written as for a normal lot.
	void ValidateCrateLoot()
	{
		if (m_LootValidated)
			return;
		m_LootValidated = true;
		m_LootValid = true;
		m_LootFallback = false;
		NT_CrateLootCfg lootCfg = NT_Config.CrateLoot();
		m_MaxItems = 10;
		if (lootCfg && lootCfg.maxItems > 0)
			m_MaxItems = lootCfg.maxItems;
		string mode = "depot";
		if (lootCfg && lootCfg.mode != "")
			mode = lootCfg.mode;
		if (mode != "depot" && mode != "list" && mode != "lbcore")
		{
			m_LootMode = mode;
			m_LootValid = false;
			Print("[NT] CRATE_LOOT_INVALID reason=mode");
			return;
		}
		if (mode == "lbcore")
		{
#ifdef LBmaster_Core
			m_LootMode = "lbcore";
			if (lootCfg && lootCfg.lbcore && lootCfg.lbcore.presets)
			{
				int p = 0;
				for (p = 0; p < lootCfg.lbcore.presets.Count(); p++)
				{
					string presetName = lootCfg.lbcore.presets.Get(p);
					LB_PresetBase preset = null;
					if (LB_PresetLoader.Get)
						preset = LB_PresetLoader.Get.GetPreset(presetName);
					if (!preset)
					{
						m_LootValid = false;
						Print("[NT] CRATE_LOOT_INVALID reason=preset name=" + presetName);
						return;
					}
				}
			}
			string lbLine = "[NT] CRATE_LOOT_MODE mode=lbcore";
			lbLine = lbLine + " maxItems=" + m_MaxItems.ToString();
			Print(lbLine);
			return;
#else
			m_LootFallback = true;
			m_LootMode = "depot";
			Print("[NT] CRATE_LOOT_FALLBACK reason=lbcore_missing");
			mode = "depot";
#endif
		}
		if (mode == "depot")
		{
			m_LootMode = "depot";
			if (lootCfg && lootCfg.depot && lootCfg.depot.classes)
			{
				int d = 0;
				for (d = 0; d < lootCfg.depot.classes.Count(); d++)
				{
					NT_CrateLootDepotClass depotClass = lootCfg.depot.classes.Get(d);
					string depotName = "";
					if (depotClass)
						depotName = depotClass.className;
					if (!ClassExists(depotName))
					{
						m_LootValid = false;
						Print("[NT] CRATE_LOOT_INVALID reason=class name=" + depotName);
						return;
					}
				}
			}
			string depotLine = "[NT] CRATE_LOOT_MODE mode=depot";
			depotLine = depotLine + " maxItems=" + m_MaxItems.ToString();
			Print(depotLine);
			return;
		}
		m_LootMode = "list";
		if (lootCfg && lootCfg.list && lootCfg.list.entries)
		{
			int e = 0;
			for (e = 0; e < lootCfg.list.entries.Count(); e++)
			{
				NT_CrateLootListEntry entry = lootCfg.list.entries.Get(e);
				string entryName = "";
				if (entry)
					entryName = entry.className;
				if (!ClassExists(entryName))
				{
					m_LootValid = false;
					Print("[NT] CRATE_LOOT_INVALID reason=class name=" + entryName);
					return;
				}
				if (entry && entry.attachments)
				{
					int a = 0;
					for (a = 0; a < entry.attachments.Count(); a++)
					{
						string attName = entry.attachments.Get(a);
						if (!ClassExists(attName))
						{
							m_LootValid = false;
							Print("[NT] CRATE_LOOT_INVALID reason=class name=" + attName);
							return;
						}
					}
				}
			}
		}
		string listLine = "[NT] CRATE_LOOT_MODE mode=list";
		listLine = listLine + " maxItems=" + m_MaxItems.ToString();
		Print(listLine);
	}

	// Rolls use the engine random (enmath.c: RandomFloat01, RandomIntInclusive). A custom
	// generator with "(float)(a % b)" did not compile in the engine ("Unknown operator '%'").
	float NextRandom01()
	{
		return Math.RandomFloat01();
	}

	int RollInt(int lo, int hi)
	{
		if (hi < lo)
		{
			int swap = lo;
			lo = hi;
			hi = swap;
		}
		return Math.RandomIntInclusive(lo, hi);
	}

	NT_CrateLootListEntry PickListEntry(NT_CrateLootCfg lootCfg)
	{
		if (!lootCfg || !lootCfg.list || !lootCfg.list.entries)
			return null;
		float totalWeight = 0.0;
		int i = 0;
		for (i = 0; i < lootCfg.list.entries.Count(); i++)
		{
			NT_CrateLootListEntry entry = lootCfg.list.entries.Get(i);
			if (entry && entry.weight > 0.0)
				totalWeight = totalWeight + entry.weight;
		}
		if (totalWeight <= 0.0)
			return null;
		float roll = NextRandom01() * totalWeight;
		float acc = 0.0;
		for (i = 0; i < lootCfg.list.entries.Count(); i++)
		{
			NT_CrateLootListEntry candidate = lootCfg.list.entries.Get(i);
			if (!candidate || candidate.weight <= 0.0)
				continue;
			acc = acc + candidate.weight;
			if (roll < acc)
				return candidate;
		}
		return lootCfg.list.entries.Get(lootCfg.list.entries.Count() - 1);
	}

	// Depot fill: the CE depot instances move into the crate cargo, as before.
	int FillFromDepot(NT_LootService loot)
	{
		loot.CollectDepotItems(m_FillItems);
		int moved = 0;
		int i = 0;
		for (i = 0; i < m_FillItems.Count(); i++)
		{
			EntityAI item = m_FillItems.Get(i);
			if (!item)
				continue;
			item.ServerTakeEntityToTargetCargo(m_Crate, item);
			if (item.GetHierarchyParent() == m_Crate)
				moved = moved + 1;
		}
		return moved;
	}

	// List fill: weighted picks created directly in the crate cargo. Nominal is not
	// consulted in this mode.
	int FillFromList(NT_CrateLootCfg lootCfg)
	{
		if (!lootCfg || !lootCfg.list || !m_Crate)
			return 0;
		int countMin = lootCfg.list.countMin;
		int countMax = lootCfg.list.countMax;
		if (countMin < 0)
			countMin = 0;
		if (countMax < countMin)
			countMax = countMin;
		int picks = RollInt(countMin, countMax);
		int created = 0;
		int pick = 0;
		for (pick = 0; pick < picks; pick++)
		{
			NT_CrateLootListEntry entry = PickListEntry(lootCfg);
			if (!entry || entry.className == "")
				continue;
			int amount = RollInt(entry.min, entry.max);
			if (amount < 0)
				amount = 0;
			int k = 0;
			for (k = 0; k < amount; k++)
			{
				EntityAI item = m_Crate.GetInventory().CreateEntityInCargo(entry.className);
				if (!item)
					continue;
				created = created + 1;
				if (entry.attachments)
				{
					int a = 0;
					for (a = 0; a < entry.attachments.Count(); a++)
						item.GetInventory().CreateAttachment(entry.attachments.Get(a));
				}
			}
		}
		return created;
	}

#ifdef LBmaster_Core
	// LBCore fill: the named presets spawn into the crate inventory.
	int FillFromLbcore(NT_CrateLootCfg lootCfg)
	{
		if (!lootCfg || !lootCfg.lbcore || !m_Crate)
			return 0;
		if (!LB_PresetLoader.Get)
			return 0;
		array<string> presetNames = new array<string>;
		int i = 0;
		if (lootCfg.lbcore.presets)
		{
			for (i = 0; i < lootCfg.lbcore.presets.Count(); i++)
				presetNames.Insert(lootCfg.lbcore.presets.Get(i));
		}
		array<LB_PresetBase> presets = LB_PresetLoader.Get.FindPresets(presetNames);
		if (!presets || presets.Count() <= 0)
			return 0;
		int before = CrateItemCount();
		LB_PresetBase.SpawnPresets(null, presets, m_Crate);
		int after = CrateItemCount();
		return after - before;
	}
#endif

	// Top-level cargo cap for every mode, applied after the fill.
	void ApplyCrateCap()
	{
		m_LastCapRemoved = 0;
		if (!m_Crate)
			return;
		int removed = NT_LootService.ApplyCargoCap(m_Crate, m_MaxItems);
		m_LastCapRemoved = removed;
		if (removed > 0)
			Print("[NT] CRATE_CAP removed=" + removed.ToString());
	}

	// Crate transform is the flat wagon transform with the deck offset (0, 0.774 + 0.05, 0)
	// in wagon deck space, applied on every piece-transform tick of the train service.
	void FollowCrate()
	{
		if (!m_Crate || !m_Train || m_FlatPieceIndex < 0)
			return;
		NT_Car_Base flat = m_Train.PieceAt(m_FlatPieceIndex);
		if (!flat)
			return;
		m_Crate.NT_PlaceOnCar(flat);
	}

	// Validation shared by the action and the test runner. No log here: the begin and
	// finish paths log CRATE_OPEN_REJECTED so a poll does not repeat the line.
	bool ServerCanOpen(vector playerPos, int openerId, out string reason)
	{
		reason = "";
		if (!m_Crate || !m_Train)
		{
			reason = "no_crate";
			return false;
		}
		if (!m_Crate.NT_IsLocked())
		{
			reason = "crate_open";
			return false;
		}
		NT_StateStore stateStore = m_Train.StateStore();
		if (!stateStore)
		{
			reason = "no_state";
			return false;
		}
		if (stateStore.CrateOpened())
		{
			reason = "already_opened";
			return false;
		}
		if (stateStore.LotEpoch() == stateStore.LootEpoch() && stateStore.LotState() != 0)
		{
			reason = "lot_reserved";
			return false;
		}
		if (!m_Train.TrainStopped())
		{
			reason = "train_moving";
			return false;
		}
		if (vector.Distance(playerPos, m_Crate.GetPosition()) > 2.5)
		{
			reason = "too_far";
			return false;
		}
		if (m_MutexHeld && m_MutexOpener != openerId)
		{
			reason = "mutex";
			return false;
		}
		return true;
	}

	void LogRejected(string reason)
	{
		Print("[NT] CRATE_OPEN_REJECTED reason=" + reason);
	}

	// Start of an open: validate and take the mutex for this opener.
	bool BeginOpen(vector playerPos, int openerId, out string reason)
	{
		if (!ServerCanOpen(playerPos, openerId, reason))
		{
			LogRejected(reason);
			return false;
		}
		m_MutexHeld = true;
		m_MutexOpener = openerId;
		return true;
	}

	void ReleaseMutex(int openerId)
	{
		if (m_MutexHeld && m_MutexOpener == openerId)
		{
			m_MutexHeld = false;
			m_MutexOpener = 0;
		}
	}

	// Cancel: crate stays locked with no items, the mutex is released.
	void CancelOpen(int openerId)
	{
		ReleaseMutex(openerId);
	}

	// Finish of an open: durable reservation first, then the fill, then the delivered write.
	// The whole call is one timed burst (F7 section 1).
	bool FinishOpen(vector playerPos, int openerId, out string reason)
	{
		int perfT0 = NT_Perf.BeginBurst();
		bool ok = FinishOpenRun(playerPos, openerId, reason);
		NT_Perf.EndBurst("crate", perfT0);
		return ok;
	}

	bool FinishOpenRun(vector playerPos, int openerId, out string reason)
	{
		reason = "";
		if (!m_MutexHeld || m_MutexOpener != openerId)
		{
			reason = "mutex";
			LogRejected(reason);
			return false;
		}
		if (!ServerCanOpen(playerPos, openerId, reason))
		{
			LogRejected(reason);
			ReleaseMutex(openerId);
			return false;
		}
		NT_StateStore stateStore = m_Train.StateStore();
		NT_LootService loot = m_Train.LootService();
		if (!stateStore || !loot)
		{
			reason = "no_service";
			LogRejected(reason);
			ReleaseMutex(openerId);
			return false;
		}
		int epoch = stateStore.LootEpoch();
		if (!stateStore.ReserveLot(epoch))
		{
			reason = "reserve_failed";
			LogRejected(reason);
			ReleaseMutex(openerId);
			return false;
		}
		// Fresh read-back of the reservation, as written to the A/B slot.
		NT_StateStore verify = new NT_StateStore;
		verify.Load();
		if (verify.LotEpoch() != epoch || verify.LotState() != 1)
		{
			reason = "reserve_failed";
			LogRejected(reason);
			ReleaseMutex(openerId);
			return false;
		}
#ifdef NEXOTRAIN_TEST
		if (m_TestCrashAfterReserve)
		{
			// Simulated crash after the reservation: no fill, no open, mutex lost with the process.
			m_TestCrashAfterReserve = false;
			m_MutexHeld = false;
			m_MutexOpener = 0;
			Print("[NT] CRATE_CRASH_AFTER_RESERVE epoch=" + epoch.ToString());
			reason = "crash_after_reserve";
			return false;
		}
#endif
		ValidateCrateLoot();
		m_LastFillCount = 0;
		m_LastCapRemoved = 0;
		int moved = 0;
		if (m_LootValid)
		{
			NT_CrateLootCfg fillCfg = NT_Config.CrateLoot();
			m_Crate.NT_SetServerFilling(true);
			if (m_LootMode == "list")
				moved = FillFromList(fillCfg);
			else if (m_LootMode == "lbcore")
			{
#ifdef LBmaster_Core
				moved = FillFromLbcore(fillCfg);
#else
				moved = FillFromDepot(loot);
#endif
			}
			else
				moved = FillFromDepot(loot);
			m_Crate.NT_SetServerFilling(false);
			ApplyCrateCap();
		}
		m_LastFillCount = CrateItemCount();
		m_Crate.Open();
		// The delivered mark is a second durable write: it goes to a later tick so one tick never
		// pays for both. A crash in between reads as a reserved lot, which is never made again.
		m_PendingDeliverEpoch = epoch;
		m_PendingDeliverMs = GetGame().GetTime();
		m_LotsDelivered = m_LotsDelivered + 1;
		ReleaseMutex(openerId);
		Print("[NT] CRATE_OPENED epoch=" + epoch.ToString() + " items=" + m_LastFillCount.ToString());
		return true;
	}

	// Second half of an open, from the service tick: marks the reserved lot as delivered.
	void ProcessPendingDeliver(int nowMs)
	{
		if (m_PendingDeliverEpoch < 0 || !m_Train)
			return;
		if (nowMs - m_PendingDeliverMs < NT_TICK_MS)
			return;
		int epoch = m_PendingDeliverEpoch;
		m_PendingDeliverEpoch = -1;
		NT_StateStore stateStore = m_Train.StateStore();
		// A reset in between owns the state now: the mark of the old epoch must not land on it.
		if (!stateStore || stateStore.LootEpoch() != epoch || stateStore.LotEpoch() != epoch || stateStore.LotState() != 1)
			return;
		int perfT0 = NT_Perf.BeginBurst();
		bool ok = stateStore.SetLotDelivered(epoch);
		if (ok)
		{
			NT_StateStore verifyDone = new NT_StateStore;
			verifyDone.Load();
			if (verifyDone.LotState() != 2 || !verifyDone.CrateOpened())
				ok = false;
		}
		NT_Perf.EndBurst("crate_mark", perfT0);
		if (!ok)
			Print("[NT] CRATE_DELIVER_WRITE_FAILED epoch=" + epoch.ToString());
	}

	// Reset side of the crate: left items deleted, crate closed and locked again.
	void ResetCrateForNewEpoch()
	{
		m_PendingDeliverEpoch = -1;
		m_MutexHeld = false;
		m_MutexOpener = 0;
		if (!m_Crate)
			return;
		NT_LootService.DeleteAllCargoItems(m_Crate);
		m_Crate.Close();
	}

	// State seen by a fresh service after a crash between reservation and fill.
	bool LotLostForCurrentEpoch()
	{
		if (!m_Train)
			return false;
		NT_StateStore stateStore = m_Train.StateStore();
		if (!stateStore)
			return false;
		if (stateStore.LotEpoch() == stateStore.LootEpoch() && stateStore.LotState() == 1)
			return true;
		return false;
	}

#ifdef NEXOTRAIN_TEST
	void NT_SetTestCrashAfterReserve(bool on)
	{
		m_TestCrashAfterReserve = on;
	}

	bool NT_TestCrashAfterReserve()
	{
		return m_TestCrashAfterReserve;
	}

	bool NT_TestLootValid()
	{
		ValidateCrateLoot();
		return m_LootValid;
	}

	string NT_TestLootMode()
	{
		ValidateCrateLoot();
		return m_LootMode;
	}

	bool NT_TestLootFallback()
	{
		ValidateCrateLoot();
		return m_LootFallback;
	}

	int NT_TestMaxItems()
	{
		ValidateCrateLoot();
		return m_MaxItems;
	}

	int NT_TestCapRemoved()
	{
		return m_LastCapRemoved;
	}
#endif
}
