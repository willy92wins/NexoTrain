# NexoTrain: loot of the locked crate (server install)

The crate loot is set in a single place: the `crateLoot` entry of the server's `NexoTrain/config.json` (server profile folder, `$profile:NexoTrain/config.json`). Changing the classes means editing that file only; for the `depot` mode, run the kit afterwards so the mission files follow.

At start the server validates the entry and logs one line:
- `CRATE_LOOT_MODE mode=...` when it is valid;
- `CRATE_LOOT_INVALID reason=mode|class|preset name=...` otherwise: the crate then opens empty, and nothing crashes.

Keep the sections of `crateLoot` in the order `depot`, `list`, `lbcore`. The `"class"` keys are read from the file text, because `class` is a reserved word in Enforce, and a different order can attach class names to the wrong section.

The crate holds at most `maxItems` top-level items. The default is 10, the measured capacity of the GunCase; extras are removed and logged as `CRATE_CAP`.

## Mode `depot` (default; own cap, `depotTarget`)
The items are real CE instances lying in a small loot depot near the start of the route. When a player opens the crate, those instances move into it.
- The Central Economy fills the depot only on a fresh storage (InitialSpawn). Without players it runs no respawn cycle, so NexoTrain refills the depot itself: at service start and after each loot reset it tops the loose items within 15 m of the depot up to `depotTarget` (top-level config key, default 10, `0` turns the refill off). Each class of `depot.classes` is capped at `ceil(depotTarget / number of classes)`. The server logs `DEPOT_REFILL added=N total=M target=T`.
- The bound is this own cap, not the global CE nominal of those classes: at most `depotTarget` loose items in the depot, and at most `maxItems` per lot in the crate. The refilled items get their lifetime from `types.xml`.
- `nominal` 0 in `types.xml` does not keep a class out of the crate: the refill creates every class of `depot.classes`. To exclude one, remove it from that list.

1. Copy `config.example.depot.json` into the server's `NexoTrain/config.json`, or merge its `crateLoot` entry, and edit `depot.classes`:
   - `class`;
   - optional `nominal`;
   - optional `min`.

   `depot.pos` is `"x y z"`. Take `y` from the server log line `DEPOT_CREATED pos=<x, y, z>`.
2. Apply the mission part from this folder (Python 3), dry run first:
   ```
   python apply_crate_kit.py "<mpmissions>\dayzOffline.chernarusplus" "<profile>\NexoTrain\config.json" --dry-run
   python apply_crate_kit.py "<mpmissions>\dayzOffline.chernarusplus" "<profile>\NexoTrain\config.json"
   ```
   - `db/types.xml`: every listed class gets `usage NexoTrain` **only**, so it exists only through the train, plus its nominal and min.
   - `cfglimitsdefinition.xml`: adds the `NexoTrain` usage.
   - `mapgroupproto.xml` / `mapgrouppos.xml`: the `NT_LootDepot` group, with 20 points, at `depot.pos`.
   - On the first write it keeps a backup of each file as `*.bak-nexotrain-crate`. To undo, restore those backups. Re-running replaces the depot entries; it does not duplicate them.
3. Restart the server. A CE wipe is not needed, but the classes already on the map stay until they despawn.

## Mode `list` (direct list; does NOT respect the nominal)
The server creates the items itself when the crate is opened. The CE does not count them against nominal until they exist, so a busy server can go over the nominal of those classes.

- Copy `config.example.list.json` and edit `list`:
  - `countMin` / `countMax`: how many picks;
  - `entries`: `class`, `weight`, `min` / `max` copies per pick, optional `attachments`.
- No mission change. The kit says so and writes nothing.

## Mode `lbcore` (LBmaster Core presets)
- Needs the LBmaster Core mod loaded on the server. NexoTrain does not require it: it compiles and runs without it.
- `lbcore.presets` lists preset names from `LBmaster/Config/Common/ItemPresets.json`.
- If LBCore is not loaded, the server logs `CRATE_LOOT_FALLBACK reason=lbcore_missing` and uses the `depot` mode.
- An unknown preset name gives `CRATE_LOOT_INVALID reason=preset` and an empty crate.
- A fresh LBCore install (tested with 4.5.3) writes `ItemPresets.json` with an empty `presetLists`, so no preset exists yet. Create one first, with the in-game LBmaster admin menu (Loadout editor), or by hand in `presetLists`: one category whose `base` holds the preset (`presetName`, `items` = names of item presets) and whose `items` holds one item preset per class (`presetName`, `itemname` = class name). Then put that `presetName` in `lbcore.presets` and restart.
- No mission change.

## What has been measured
See the summary in `NexoTrain_dev/tests/` (runs `crate-*`). The player-facing part (opening the crate in game) is in the player session document.
