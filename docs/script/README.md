# Papyrus runtime (Agent S)

Vanilla quests, dialogue and most world interactions are Papyrus scripts. OpenSK-Vita runs them as data: the
compiled `.pex` bytecode is converted offline into a compact, in-place image (`scripts.osk`). A small C11 VM
(`engine/script/`) runs that image under a fixed memory and time budget. No quest is hand-coded (cf. OpenSKY's
~9.5k lines of per-quest C, docs/audit/OPENSKY_AUDIT.md §8).

```
Skyrim - Misc.bsa + Update.bsa  scripts/*.pex ──► pex reader ──► Compiler ──► per-class payloads ┐
Skyrim.esm + Update.esm  VMAD subrecords  ──────► VMAD parser ──► bindings payload ─────────────┼─► scripts.osk
                                                   shared name table + native table ─► index ┘
engine/script VM: index resident, class payloads loaded on demand via a loader callback, bindings in place
```

## Files
| Path | What |
|---|---|
| `docs/script/script_format.h` | **Proposed contract**: index / class / bindings payloads, opcodes, operand encoding, save layout |
| `tools/oskc/pex.{h,cpp}` | Skyrim LE `.pex` reader (big-endian, v3.1, game id 1) |
| `tools/oskc/script_compile.{h,cpp}` | pex → OSK compiler: names, hierarchy, native resolution, registers, jumps |
| `tools/oskc/script_vmad.{h,cpp}` | ESM VMAD → bindings (scripts and property values per form, fragments) |
| `tools/oskc/main_script.cpp` | `osk-script parse / dump / convert / run / census-run` |
| `engine/script/script_vm.{h,c}` | The VM |
| `tests/script_vm_test.cpp`, `tests/script_pex_builder.h`, `tests/script.cmake` | Synthetic PEX writer + reader/compiler/VM tests |
| `docs/script/CENSUS.md` | Vanilla census: top 100 natives, native coverage needed to start the main quest |

## Commands
```
build/host/tools/oskc/osk-script parse                    # parse every vanilla .pex
build/host/tools/oskc/osk-script dump DefaultActivateSelf # disassemble one script
build/host/tools/oskc/osk-script convert                  # -> /Users/jwalr/OpenSK-Vita-data/scripts.osk + scripts_report.txt
build/host/tools/oskc/osk-script run --quest 0x0003372B --all-stages   # MQ101 Helgen, stub natives
build/host/tools/oskc/osk-script run --form 0x0001841E --event OnActivate --trace
build/host/tools/oskc/osk-script run --find default2stateactivator     # forms that attach a class
build/host/tools/oskc/osk-script census-run               # every quest stage fragment once (HOST numbers)
```
`--data <Skyrim/Data>` overrides the default Steam path; `--out` sets the pak path. `run` and `census-run`
only exist when the VM is linked in, which `tests/script.cmake` arranges.

## Formats (summary; details in script_format.h)
- **Names.** Identifiers taking part in dispatch (classes, functions, states, properties, events, VMAD property
  names) are interned once, ASCII-lowercased, in the index. Lookup by string uses a sorted FNV-1a-32 table. String
  literals keep their case and live in each class payload.
- **Class payload** (`osk_scr_class_key(name_id)`): variables (absolute instance slots: `var_base` = sum of the
  ancestors' variable counts), properties (auto → slot, or getter/setter function index), states → method tables
  sorted by name id, functions (params + locals = one register frame, typed), constant pool, type table, literal
  table, and one u32 code stream.
- **Instructions**: `op | argc<<8 | aux<<16`, then argc operand words `kind<<28 | index`. Kinds: REG, VAR,
  CONST, STR, NAME, SELF, NONE (`::NoneVar`), STATE (`::state`), IMM (28-bit int, jump target, native id),
  BOOL. Opcodes 0x00–0x23 keep the pex numbering. 0x24 `CALLNATIVE` is emitted when the converter can prove a
  call's target is a `Native` function in the static receiver type's chain (scripts cannot override natives). That
  covers 44,267 of 89,287 call sites. Jumps are pre-resolved to word offsets.
- **Bindings** (`osk_scr_bindings_key()`): sorted `OskScrBindForm` (form id, record kind) → attachments (class,
  alias+1, property values: int/float/bool/object(form, alias+1)/string/array) + fragments (kind, stage or
  phase index, log entry, class, function).
- **Save** (`osk_script_save/load`): names are stored as strings, so a save survives re-conversion. v1 writes
  instances (form, alias, class, state, variables by name, including strings and arrays), timers, and the frame
  chain of suspended stacks. On load it restores instances, variables, states and timers. Restoring suspended
  stacks needs register snapshots plus a function-identity check after re-conversion, and is not implemented yet.

## VM design
- One caller-provided block, tracked under `OSK_MEM_SCRIPT`. Fixed tables are carved at create time. With the
  defaults (4096 instances, 64 stacks × 512 registers × 48 frames, 256 events, 512 timers, 16384 strings, 1024
  arrays) they take **993 KB on host** (64-bit pointers; less on Vita). The rest of the block is a TLSF heap for
  instance variables, per-class literal maps, dynamic strings and arrays. Instructions never allocate, except
  STRCAT, string casts and ARRAY_CREATE. When the string or array table or the heap runs out, a mark-sweep GC
  collects strings and arrays (roots: instance variables, live registers, queued event arguments).
- **Values**: 8-byte tagged `OskScrValue`. An object is (form id, alias+1): there is no per-object heap
  allocation, and alias scripts are (quest, alias+1).
- **Dispatch**: CALLMETHOD looks for the receiver's instance of the static type (or a subclass). It then looks up
  the method for each class from most derived to least: the current state's method first, then the empty
  state's. Engine base types (ObjectReference, Quest, ...) have no instance, so their script-defined helpers
  (e.g. `ReferenceAlias.GetActorRef`) run with no instance. `GotoState`/`GetState` are ordinary vanilla script
  functions over the magic `::state` operand, so OnEndState/OnBeginState semantics come from the vanilla code.
- **Threads**: each event or call gets a stack. `osk_script_run(vm, dt, budget_us, max_instructions)` fires
  timers (`RegisterForSingleUpdate/RegisterForUpdate` → OnUpdate for that instance), wakes `Utility.Wait`
  sleepers, dispatches queued events and runs ready stacks round-robin in 1024-instruction slices until they are
  all blocked or the budget is spent. A stack keeps its frames across frames (game frames).
- **Natives**: `osk_script_bind_native(vm, "ObjectReference", "MoveTo", fn, user)`. The VM knows only the
  natives that define its own semantics: Wait, Register/UnregisterForUpdate, Debug.Trace, Random*,
  GetCurrentRealTime and GetFormID. Unbound natives go to a default handler; without one, the VM logs once per
  native and returns the type default. A native can return `OSK_SCRIPT_LATENT` and complete later with
  `osk_script_resume(vm, call->stack, value)`; that is how MoveTo, PlayAnimationAndWait and Message.Show will
  work. `osk_script_call_wait()` suspends on the VM clock.
- **Hooks**: `load_class` (asset system), `form_is_a` (casts to engine types such as Actor or Quest), and
  `attach_on_demand`. The last one is called when code casts to or calls a script type on an object that has no
  instance yet; the engine attaches that form's bound scripts.

## Integration (lead)
1. Add to `engine/CMakeLists.txt` after core: `osk_add_module(script DEPS osk_core)`. `tests/script.cmake`
   switches to `osk_script` automatically.
2. Move `docs/script/script_format.h` to `shared/include/osk/script.h`, assign `OSK_ASSET_SCRIPT = 12` in
   `pak.h` (payloads currently use `OSK_ASSET_RAW` with self-describing magics), and update the includes in
   `script_vm.h` and `script_compile.h`.
3. Data: `osk-script convert` → `scripts.osk` (12.2 MB: index 1.83 MB, class payloads 7.7 MB, bindings 1.35 MB).
   On Vita, keep the index and bindings resident (≈3.2 MB) and stream classes through the asset system from
   `load_class`. v1 never unloads classes; an LRU of class payloads is future work.
4. Game side: when a reference or actor becomes active, call
   `osk_script_attach_reference(vm, bindings, ref, base)`. It attaches the base object's scripts first, then the
   reference's own VMAD; for the same class the reference's values win. Quests use
   `osk_script_attach_bound(vm, bindings, quest)`, which also attaches the alias scripts.
   Then send `OnInit` / `OnLoad` / `OnCellLoad` / `OnActivate` / `OnTriggerEnter` via `osk_script_send_event`.
   A quest module implements `Quest.SetCurrentStageID`, records the stage and calls
   `osk_script_run_fragment(vm, bindings, quest, OSK_SCR_FK_STAGE, stage)`. Dialogue calls INFO
   `OSK_SCR_FK_BEGIN/END`, AI calls PACK, scenes call SCEN.
5. Per frame on the game thread: `osk_script_run(vm, dt, 1500 /*us*/, 0)`.

## Census and performance
See [CENSUS.md](CENSUS.md). All performance numbers here are **HOST** (Apple Silicon); none were measured on a Vita.
