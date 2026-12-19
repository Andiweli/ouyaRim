# Inventory and items (T-I1)

Core item gameplay for the Riverwood/Whiterun slice:
- the player inventory, with equip and use;
- loose world items that the player picks up, with taken refs persisted;
- containers and dead actors that the player loots, with LVLI resolution;
- the inventory and transfer screens;
- save chunks and quest hooks.

Module: `engine/inventory/` (`osk_inventory`). Pure C, all storage static, no per-frame allocation.

## Layout

| File | Contents |
|------|----------|
| `inventory.h` | public API |
| `inv_internal.h` | shared internals (record tables, cache) |
| `item_db.c` | record lookup: `osk_items_init`, `osk_items_get` (512-entry cache), `osk_items_armor_model`, `osk_item_effect_av` |
| `inventory.c` | stacks, weight, categories, the player inventory, equip slots, use/effects, INVT save |
| `loot.c` | LVLI/CONT/NPC_ resolution, the container store, LOOT save |
| `world_items.c` | the loaded-cell item index, ray pick, taken set, dropped piles, WITM save |

Records come from the existing paks; no new tables were needed, and neither `build_data.sh` nor `osk-records` was run.
- **records.osk:** WEAP, ARMO, AMMO, MISC, KEYM, BOOK, ALCH, INGR, SLGM, CONT, LVLI, OTFT, NPC_, STRP.
- **actor_records.osk:** ARMA and ASTR.

`rec_lookup.c` now opens ASTR without a key column, the same as STRP. Before this, ASTR failed to open and ARMA model
paths could not be resolved.

## Budgets (static)

| Item | Budget |
|------|--------|
| Player inventory | 256 stacks |
| Container store | 96 containers x 48 stacks; untouched entries are evicted LRU (they re-resolve), modified ones are kept |
| World item index | 1536 refs in loaded cells |
| Taken set | 4096 refs |
| Dropped piles | 64 |
| Item info cache | 512 forms |
| Total static | about 202 KB (HOST, `osk_inventory_static_bytes()`, printed by test_inventory) |

## Rules

- **Starting inventory:** `osk_inv_player_reset()` gives G1's iron set (helmet, armour, gauntlets, boots) plus an
  iron sword and iron shield, all equipped. No starting gold.
- **Equip:** equipping drives `osk_inv_equip_stats()` (weapon damage, armour rating), which app.c feeds into combat,
  and `osk_body_set_equipment()`, which swaps the player_body meshes. Slot rules:
  - one weapon hand plus shield;
  - a two-handed weapon unequips the shield;
  - armour replaces any item sharing a biped slot bit.

  Bows, crossbows and staves return `OSK_ERR_UNSUPPORTED` because there is no ranged combat yet.
- **Use:** potions, food and ingredients apply only their restore Health/Stamina/Magicka effects:
  - an instant effect, or
  - over time through `osk_inv_effects_tick`, at most 3600 s.

  Other MGEFs are ignored.
- **LVLI resolution:** deterministic for a seed from `osk_loot_seed(ref)`.
  - First the chance-none roll.
  - Flag 0x1 (all levels) treats the player level as unlimited.
  - Flag 0x2 (each item in count) rolls once per count.
  - Flag 0x4 (use all) takes every eligible entry. Otherwise one random entry is taken among those with
    level <= the player level.
  - Nested lists recurse, up to 8 levels deep.
  - Global-variable chance-none (LVLG) is not read.
- **Containers:** the CONT item list is resolved once per ref, with nested LVLIs, and kept in the container store.
  Later opens show the stored contents. The `respawn` flag is not handled.
- **Corpses:** a dead actor's NPC_ inventory, plus the death items list, is resolved the same way and stored under
  the actor's ref.
- **Non-playable items:** unnamed and non-playable items are skipped during loot resolution. Gold is always kept.
- **Pick and occlusion:**
  - `osk_witems_pick` intersects the camera ray with a sphere around each loose item (radius from the item bounds,
    clamped to 14..64 units).
  - The reach is the activation reach (`fActivatePickLength`, 180 units).
  - An item is rejected only if the world occluder hit (the existing activation ray) is nearer than
    `t - max(1.5 r, 40)`. The slack is there because small items often sit inside their support mesh's collision
    hull, such as the cabbage in the Riverwood hand cart.
- **Ownership:** refs with an owner become a "steal" marker. The prompt and transfer screen show STEAL, and the
  stack gets `OSK_INV_STOLEN`. There is no crime system. XOWN/XCNT ownership is not in the converted data yet, so
  `owned` is 0 for all real refs.

## World refs

`osk_world_set_ref_candidate_fn` lets the inventory module mark loose item refs, and plants or purses that are gone once
picked (`OSK_WUSE_PICKUP`: `OSK_HARVESTF_GONE` in 'UHRV'), as needing the ref-state callback. Other plants stay. A
taken ref then reports disabled, and the renderer and collision drop it. `osk_world_ref_state_changed()` re-evaluates
the masks after a take or a save load, so taken items stay hidden after a reload or a cell reload.

## UI (engine/ui/ui_inventory.c)

Opening:
- **Inventory:** the tween ITEMS entry, the pause menu INVENTORY entry (index 4), or holding SELECT for 0.35 s in game.
- **Transfer screen:** CROSS on a container or corpse prompt. The app posts an `OskAppLootRequest`, and main_vita
  opens the screen.

| Screen | Controls |
|--------|----------|
| Inventory | LEFT/RIGHT category (All, Weapons, Apparel, Potions, Food, Ingredients, Books, Keys, Misc). UP/DOWN select. CROSS equip/unequip or use. SQUARE drops 1 (gold: the whole stack). CIRCLE back. START resumes the game. |
| Container | LEFT/RIGHT switch column. UP/DOWN select. CROSS transfers the whole stack. TRIANGLE takes all. CIRCLE/START close. Quest items cannot be stored. |

The list index arrays are rebuilt only when the inventory revision changes. Each screen draws 16 rows plus the details
of the selected item, and costs about 527 to 560 text quads (budget 1536).

## Save chunks

INVT, WITM and LOOT. Layouts are in docs/save/SAVE_FORMAT.md. They are tested by:
- test_app_save (synthetic: perturb, then load);
- test_inventory (blob round trips and corrupt-input clamps);
- `osk-sim --save-test` with real data (taken refs, +gold, container edits, then compare the CRCs after load).

## Quest hooks

- `OskQuestItemFns` routes AddItem/RemoveItem/GetItemCount, and the GetItemCount/GetGold conditions, for the player to
  the real inventory.
- Picking up an item, or a container transfer to the player, calls `osk_app_item_acquired`. That fires the 'AIPL'
  story event, with acquire type 1 (steal) or 0 (container), and logs one line.

## Capture / test drivers

- **`osk-sim --autoloot` (HOST):** in still mode, takes the nearest loose item, opens the nearest container, kills the
  nearest actor at frame 600 and loots it. It prints the HOST item stats and checks that taken refs are hidden.
- **`autoloot.txt` in ux0:data/opensk (Vita3K/hardware):** `osk_app_items_autoloot(1)` walks three targets (item,
  container, corpse) in 9 steps. Each target gets approach, aim, then a CROSS press. The UI auto-closes the transfer
  screen after 4 s and takes all. With the content `corpse`, it starts at the corpse target. Always launch through
  `scripts/vita3k_run.sh` (muted), and remove the trigger file afterwards.

## Measurements

The HOST numbers are from the Mac dev host and do not predict the Vita. The EMULATOR numbers are for correctness only.

| What | Label | Value |
|------|-------|-------|
| World index build, 1536 synthetic refs | HOST | 4.6-5.1 us |
| Pick over 1536 entries | HOST | 2.3-2.4 us |
| Pick over the real Riverwood index (62 entries) | HOST | ~1 us |
| Activation (items part, per frame) | HOST | 3-6 us |
| `osk_witems_frame`, per frame | HOST | typically 1-2 us, max 188-268 us (on cell load re-index) |
| Container resolve (synthetic) | HOST | 2.0-2.1 us |
| Alvor's merchant chest (0x78C0D, 31 stacks), cold | HOST | 97-873 us (one file-cold first run: 7.4 ms) |
| Alvor's merchant chest, warm | HOST | 52-59 us |
| Riverwood barrel (0x12DF8), open + resolve | HOST | 7-31 us |
| Corpse loot: wolf 0x9F361 (Wolf Pelt) / Embry (8 stacks) / Alvor | HOST | 10 / 27 / 983 us |
| UI list build | HOST | max 5-6 us |
| UI draw | HOST | 13-21 us |
| UI text quads (inventory / container) | HOST | ~527 / ~560 of 1536 |
| Static memory | HOST | ~202 KB |
| Record key columns resident (16 tables) | HOST | ~67 KB |
| Cabbage take | EMULATOR | 281-1465 us (correctness only) |

EMULATOR captures (Vita3K, `--window-shot`, kept in the data folder, never committed):
- **Item pickup:** "TAKE CABBAGE" prompt, then "CABBAGE ADDED". Draws go 201 -> 200 as the cabbage disappears.
- **Barrel transfer screen.**
- **Dead wolf:** "SEARCH WOLF" prompt, then the WOLF / WOLF PELT transfer screen.
- **Inventory screen,** from the autoui tour.

## Limitations

- No ownership data in the converted records, so the steal marker never fires on real refs.
- No ranged weapons (bows, crossbows, staves cannot be equipped). No enchantments, and no MGEFs besides restore
  effects.
- LVLG (global chance-none) is not read, and container respawn is not handled.
- Books cannot be read; they are inventory items only.
- The first open of a container does synchronous pak row reads (HOST up to ~1 ms; 7.4 ms once file-cold). The game is
  paused while the screen is open, but a hitch on the Vita is possible. A hardware measurement is still needed.
- The MISC token "craftMult" appears in some corpse loot (Embry). It looks non-playable but has a name.
- There is no barter or vendor UI, and no weight limit. Weight is only displayed.
