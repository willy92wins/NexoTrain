// NexoTrain loot service. Lazy wagon stores, the CE loot depot and the loot reset.
class NT_LootService
{
	ref array<vector> m_TrackPts = new array<vector>;
	ref NT_TrainService m_Train;
	// Engine entities are held weak: the array container is ref, its elements are not.
	ref array<NT_CargoStore> m_Stores = new array<NT_CargoStore>;
	ref array<int> m_StorePieces = new array<int>;
	NT_LootDepot m_Depot;
	vector m_DepotPos = vector.Zero;
	bool m_DepotCreated = false;
	ref array<string> m_DepotClassNames = new array<string>;
	// Reused query buffers: no allocation on the per-tick proximity path.
	ref array<Man> m_Players = new array<Man>;
	ref array<Object> m_QueryObjects = new array<Object>;
	ref array<CargoBase> m_QueryCargos = new array<CargoBase>;

	void Init(NT_TrainService train)
	{
		m_Train = train;
	}

	NT_TrainService Train()
	{
		return m_Train;
	}

	int StoreCount()
	{
		int count = 0;
		int i = 0;
		for (i = 0; i < m_Stores.Count(); i++)
		{
			if (m_Stores.Get(i))
				count = count + 1;
		}
		return count;
	}

	NT_CargoStore StoreForPiece(int pieceIndex)
	{
		int i = 0;
		for (i = 0; i < m_Stores.Count(); i++)
		{
			if (m_StorePieces.Get(i) == pieceIndex)
				return m_Stores.Get(i);
		}
		return null;
	}

	bool HasStoreForPiece(int pieceIndex)
	{
		return StoreForPiece(pieceIndex) != null;
	}

	NT_LootDepot Depot()
	{
		return m_Depot;
	}

	vector DepotPos()
	{
		return m_DepotPos;
	}

	// Depot loot classes: crateLoot.depot.classes from config when set, else the four defaults
	// that the test mission and the kit use.
	static void DepotClassNames(array<string> outNames)
	{
		outNames.Clear();
		NT_ConfigData data = NT_Config.LoadOrCreateDefault();
		if (data && data.crateLoot && data.crateLoot.depot && data.crateLoot.depot.classes)
		{
			int i = 0;
			for (i = 0; i < data.crateLoot.depot.classes.Count(); i++)
			{
				NT_CrateLootDepotClass depotClass = data.crateLoot.depot.classes.Get(i);
				if (depotClass && depotClass.className != "")
					outNames.Insert(depotClass.className);
			}
		}
		if (outNames.Count() > 0)
			return;
		outNames.Insert("BandageDressing");
		outNames.Insert("DuctTape");
		outNames.Insert("SewingKit");
		outNames.Insert("Battery9V");
	}

	static bool IsCrateLootClass(string typeName)
	{
		array<string> names = new array<string>;
		DepotClassNames(names);
		return names.Find(typeName) >= 0;
	}

	static int CargoItemCount(EntityAI entity)
	{
		if (!entity)
			return 0;
		CargoBase cargo = entity.GetInventory().GetCargo();
		if (!cargo)
			return 0;
		return cargo.GetItemCount();
	}

	// Deletes cargo items beyond the first keep items and returns how many were removed.
	static int ApplyCargoCap(EntityAI entity, int keep)
	{
		if (!entity)
			return 0;
		CargoBase cargo = entity.GetInventory().GetCargo();
		if (!cargo)
			return 0;
		int total = cargo.GetItemCount();
		if (total <= keep)
			return 0;
		int removed = 0;
		int i = 0;
		for (i = total - 1; i >= keep; i--)
		{
			EntityAI item = cargo.GetItem(i);
			if (item)
			{
				GetGame().ObjectDelete(item);
				removed = removed + 1;
			}
		}
		return removed;
	}

	static void DeleteAllCargoItems(EntityAI entity)
	{
		if (!entity)
			return;
		CargoBase cargo = entity.GetInventory().GetCargo();
		if (!cargo)
			return;
		int i = 0;
		for (i = cargo.GetItemCount() - 1; i >= 0; i--)
		{
			EntityAI item = cargo.GetItem(i);
			if (item)
				GetGame().ObjectDelete(item);
		}
	}

	// Near means an alive player, the F4 test observer, or the F6 test player proxy.
	bool AnyNear(vector pos, float radius)
	{
		if (!m_Train)
			return false;
		m_Players.Clear();
		GetGame().GetPlayers(m_Players);
		int i = 0;
		for (i = 0; i < m_Players.Count(); i++)
		{
			PlayerBase player = PlayerBase.Cast(m_Players.Get(i));
			if (!player)
				continue;
			if (!player.IsAlive())
				continue;
			if (vector.Distance(player.GetPosition(), pos) <= radius)
				return true;
		}
#ifdef NEXOTRAIN_TEST
		vector observerPos = vector.Zero;
		if (m_Train.NT_TestObserverPos(observerPos))
		{
			if (vector.Distance(observerPos, pos) <= radius)
				return true;
		}
		vector proxyPos = vector.Zero;
		if (m_Train.NT_TestPlayerProxyPos(proxyPos))
		{
			if (vector.Distance(proxyPos, pos) <= radius)
				return true;
		}
#endif
		return false;
	}

	bool AnyNearAnyPiece(float radius)
	{
		if (!m_Train)
			return false;
		m_Train.FillConsistTrackPoints(m_TrackPts, 5.0);
		int i = 0;
		for (i = 0; i < m_TrackPts.Count(); i++)
		{
			if (AnyNear(m_TrackPts.Get(i), radius))
				return true;
		}
		return false;
	}

	// Depot at the configured position, or 30 m beside the first piece on the ground.
	void CreateDepot()
	{
		if (m_DepotCreated)
			return;
		m_DepotCreated = true;
		if (!m_Train)
			return;
		vector pos = NT_Config.DepotPos();
		if (pos == vector.Zero)
		{
			NT_Car_Base first = m_Train.PieceAt(0);
			if (!first)
				return;
			vector leadPos = first.GetPosition();
			vector dir = first.GetDirection();
			vector aside = Vector(-dir[2], 0, dir[0]);
			float asideLen = aside.Length();
			if (asideLen > 0.000001)
				aside = aside * (1.0 / asideLen);
			pos = leadPos + aside * 30.0;
			pos[1] = GetGame().SurfaceY(pos[0], pos[2]);
		}
		else if (pos[1] <= 0.0)
		{
			pos[1] = GetGame().SurfaceY(pos[0], pos[2]);
		}
		m_DepotPos = pos;
		int flags = ECE_NOPERSISTENCY_WORLD | ECE_NOPERSISTENCY_CHAR;
		Object obj = GetGame().CreateObjectEx("NT_LootDepot", pos, flags);
		m_Depot = NT_LootDepot.Cast(obj);
		if (!m_Depot)
		{
			Print("[NT] DEPOT_CREATE_FAILED pos=" + pos.ToString());
			return;
		}
		string info = "[NT] DEPOT_CREATED pos=" + pos.ToString();
		Print(info);
		RefillDepot();
	}

	// Tops the depot up to NT_Config.DepotTarget() loose items. The CE spawns the depot only on
	// a fresh storage (InitialSpawn) and runs no respawn cycle without players, so after the
	// first lots it stays empty. Each class is capped at its share of the target, so the depot
	// mix stays even. Items are regular CE instances (lifetime from types.xml).
	int RefillDepot()
	{
		int target = NT_Config.DepotTarget();
		if (target <= 0 || !m_DepotCreated || !m_Depot)
			return 0;
		array<EntityAI> items = new array<EntityAI>;
		int total = CollectDepotItems(items);
		array<string> classes = new array<string>;
		DepotClassNames(classes);
		int perClassCap = (target + classes.Count() - 1) / classes.Count();
		array<int> counts = new array<int>;
		int i = 0;
		int c = 0;
		for (c = 0; c < classes.Count(); c++)
			counts.Insert(0);
		for (i = 0; i < items.Count(); i++)
		{
			string typeName = items.Get(i).GetType();
			for (c = 0; c < classes.Count(); c++)
			{
				if (classes.Get(c) == typeName)
					counts.Set(c, counts.Get(c) + 1);
			}
		}
		int added = 0;
		bool progress = true;
		while (total < target && progress)
		{
			progress = false;
			for (c = 0; c < classes.Count() && total < target; c++)
			{
				if (counts.Get(c) >= perClassCap)
					continue;
				vector spawnPos = m_DepotPos + Vector(Math.RandomFloat(-3.0, 3.0), 0, Math.RandomFloat(-3.0, 3.0));
				spawnPos[1] = GetGame().SurfaceY(spawnPos[0], spawnPos[2]);
				Object obj = GetGame().CreateObjectEx(classes.Get(c), spawnPos, ECE_PLACE_ON_SURFACE);
				if (!obj)
					continue;
				counts.Set(c, counts.Get(c) + 1);
				total = total + 1;
				added = added + 1;
				progress = true;
			}
		}
		Print("[NT] DEPOT_REFILL added=" + added.ToString() + " total=" + total.ToString() + " target=" + target.ToString());
		return added;
	}

	// CE loot instances currently lying in the depot area, for the crate fill and the tests.
	int CollectDepotItems(array<EntityAI> outItems)
	{
		outItems.Clear();
		if (!m_DepotCreated)
			return 0;
		m_QueryObjects.Clear();
		m_QueryCargos.Clear();
		GetGame().GetObjectsAtPosition3D(m_DepotPos, 15.0, m_QueryObjects, m_QueryCargos);
		DepotClassNames(m_DepotClassNames);
		int i = 0;
		for (i = 0; i < m_QueryObjects.Count(); i++)
		{
			EntityAI item = EntityAI.Cast(m_QueryObjects.Get(i));
			if (!item)
				continue;
			if (m_DepotClassNames.Find(item.GetType()) < 0)
				continue;
			if (item.GetHierarchyParent())
				continue;
			outItems.Insert(item);
		}
		return outItems.Count();
	}

	int DepotItemCount()
	{
		array<EntityAI> items = new array<EntityAI>;
		return CollectDepotItems(items);
	}

	// One lazy store: world creation with ECE_EQUIP_CARGO, cap, then move into the slot.
	bool CreateStoreForPiece(int pieceIndex)
	{
		int perfT0 = NT_Perf.BeginBurst();
		if (!m_Train)
		{
			NT_Perf.EndBurst("store", perfT0);
			return false;
		}
		NT_Car_Base wagon = m_Train.PieceAt(pieceIndex);
		if (!wagon)
		{
			NT_Perf.EndBurst("store", perfT0);
			return false;
		}
		vector spawnPos = wagon.GetPosition() + Vector(0, 5, 0);
		int flags = ECE_EQUIP_CARGO | ECE_NOPERSISTENCY_WORLD | ECE_NOPERSISTENCY_CHAR;
		Object obj = GetGame().CreateObjectEx("NT_CargoStore", spawnPos, flags);
		NT_CargoStore store = NT_CargoStore.Cast(obj);
		if (!store)
		{
			Print("[NT] STORE_CREATE_FAILED piece=" + pieceIndex.ToString());
			NT_Perf.EndBurst("store", perfT0);
			return false;
		}
		int removed = ApplyCargoCap(store, 12);
		if (removed > 0)
			Print("[NT] STORE_CAP piece=" + pieceIndex.ToString() + " removed=" + removed.ToString());
		int slotId = InventorySlots.GetSlotIdFromString("NT_Store");
		store.ServerTakeEntityToTargetAttachmentEx(wagon, store, slotId);
		if (wagon.GetInventory().FindAttachment(slotId) != store)
		{
			Print("[NT] STORE_ATTACH_FAILED piece=" + pieceIndex.ToString());
			GetGame().ObjectDelete(store);
			NT_Perf.EndBurst("store", perfT0);
			return false;
		}
		store.NT_Seal();
		m_Stores.Insert(store);
		m_StorePieces.Insert(pieceIndex);
		Print("[NT] STORE_CREATED piece=" + pieceIndex.ToString() + " items=" + CargoItemCount(store).ToString());
		NT_Perf.EndBurst("store", perfT0);
		return true;
	}

	// Called on the train tick while stopped: stores appear for store wagons near a player.
	void TryCreateStoresAtStop()
	{
		if (!m_Train || !m_Train.IsStarted())
			return;
		if (!m_Train.TrainStopped())
			return;
		NT_ConsistDef consist = m_Train.ConsistDef();
		if (!consist)
			return;
		float radius = NT_Config.StoreRadiusM();
		int i = 0;
		for (i = 0; i < m_Train.PieceCount(); i++)
		{
			if (!consist.PieceStore(i))
				continue;
			if (HasStoreForPiece(i))
				continue;
			NT_Car_Base wagon = m_Train.PieceAt(i);
			if (!wagon)
				continue;
			// Only wagons with the slot in config can hold a store.
			if (wagon.GetInventory().FindAttachment(InventorySlots.GetSlotIdFromString("NT_Store")))
				continue;
			if (!AnyNear(wagon.GetPosition(), radius))
				continue;
			CreateStoreForPiece(i);
		}
	}

	void DeleteAllStores()
	{
		int i = 0;
		for (i = 0; i < m_Stores.Count(); i++)
		{
			NT_CargoStore store = m_Stores.Get(i);
			if (store)
			{
				DeleteAllCargoItems(store);
				GetGame().ObjectDelete(store);
			}
		}
		m_Stores.Clear();
		m_StorePieces.Clear();
	}

	// Loot reset, evaluated by the train service on a stop event. Never on a restart:
	// train time restarts at zero, so now minus lootEpochTime cannot reach the cooldown then.
	bool TryResetAtStop(NT_CrateService crateService)
	{
		if (!m_Train)
			return false;
		NT_StateStore stateStore = m_Train.StateStore();
		if (!stateStore)
			return false;
		int nowSec = m_Train.TrainElapsedMs() / 1000;
		int elapsed = nowSec - stateStore.LootEpochTime();
		if (elapsed < NT_Config.LootCooldownS())
			return false;
		if (AnyNearAnyPiece(NT_Config.ResetClearM()))
			return false;
		DeleteAllStores();
		if (crateService)
			crateService.ResetCrateForNewEpoch();
		if (!stateStore.ResetLootEpoch(nowSec))
		{
			Print("[NT] RESET_STATE_WRITE_FAILED");
			return false;
		}
		Print("[NT] LOOT_RESET epoch=" + stateStore.LootEpoch().ToString());
		RefillDepot();
		return true;
	}
}
