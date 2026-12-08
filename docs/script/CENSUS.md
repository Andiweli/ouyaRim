# Papyrus census (Skyrim LE vanilla)

Data: `Skyrim - Misc.bsa` + `Update.bsa` (scripts), `Skyrim.esm` + `Update.esm` (VMAD). Produced by
`osk-script parse / convert / run / census-run` on 2026-12-08. Timings are **HOST** (Apple Silicon, RelWithDebInfo).
Nothing here was measured on a Vita. Full machine report: `/Users/jwalr/OpenSK-Vita-data/scripts_report.txt`.

## Reader / converter
| | |
|---|---|
| `.pex` files | **10,015 parsed, 0 failures** (all version 3.1, game id 1, all with debug info), 11.6 MB |
| objects / functions | 10,015 / 39,217 (674 native declarations) / 209,116 instructions |
| converted | **10,015 / 10,015 classes**, 0 failures, 0.2 s; 50,787 interned names; code 781k words (3.0 MB) |
| scripts.osk | 12.2 MB: index 1.83 MB (names + class directory + native table), class payloads 7.7 MB, bindings 1.35 MB |
| call sites | 89,287 total: **44,267 resolved to natives at convert time**, 44,675 dynamic method calls, 284 script static calls, 61 parent calls; 0 unknown receiver types, 0 unresolved names |
| natives | 674 declared, **456 referenced** by at least one call site |
| opcode mix | cast 31.6k, assign 30.4k, callmethod 44.7k, callnative 44.3k, jmpf 12.8k, jmp 11.1k, return 11.1k, cmp_eq 7.6k, propget 5.6k, propset 2.8k, strcat 1.0k; arithmetic < 2k in total; arrays almost unused (1 array_create in all of vanilla) |
| top dynamic names | onbeginstate/onendstate (10,015 each: GotoState is compiled into every script), setstage 6,584 (Quest.SetStage is a script wrapper over native SetCurrentStageID), getactorref 2,315, getactorreference 1,589, getref 1,487, gotostate 1,109, getstage 853 |

VMAD bindings: **15,947 records parsed, 0 failures, 0 trailing bytes, 0 script names without a compiled class**.
16,148 forms, 19,960 script attachments (2,533 on quest aliases), 51,308 property values, 12,367 fragments.
By record type: INFO 5,540, REFR 5,355, ACTI 1,387, QUST 978, ACHR 822, NPC_ 805, SCEN 577, PACK 324, MGEF 244,
FURN 34, BOOK 28, MISC 11, ARMO 8, WEAP 8, CONT 6, DOOR 5, PERK 5, KEYM 4, FLOR 3, PHZD 3, INGR 1. One layout fact
was verified on real data (UESP disagrees): SCEN phase fragments are `u8 flags, u32 phase, u8 ?, wstring, wstring`.

## Running real scripts (host VM, stub natives)
Natives the engine does not provide yet are stubbed: object-returning stubs hand back fake references, everything
else returns the type default. Implemented for the harness only: Game.GetPlayer, *.GetOwningQuest,
Quest.SetCurrentStageID (records the stage and runs that stage's fragment from the bindings), GetCurrentStageID,
IsStageDone, ReferenceAlias.GetReference, and GetLinkedRef (returns None). Scripts of world forms are attached on
demand through `attach_on_demand`.

- **Every quest stage fragment** (`census-run`, fresh VM per quest): 849 quests, 5,117 stage fragments.
  **4,728 completed with no VM runtime error**, 314 raised a Papyrus runtime error, 72 were still waiting after
  100 s of VM time (polling loops such as `while !Is3DLoaded()` against stubs), and 4 hit the 2M-instruction cap.
  Error kinds: method call on None 1,212, property access on None 642, array index out of range 144, variable
  access without instance 13, fragment not started 3. Almost all are None objects coming from stubs (fake
  references carry no data and no scripts).
- **MQ101 Helgen** (0x0003372B), all 159 stage fragments in order: 0 VM errors. 1.22M instructions, 117,725
  native calls. Almost all of it is one cart-ride polling loop: Utility.Wait ×57,796 and Is3DLoaded ×57,757
  against a stub that never reports loaded. 23 classes loaded, 65 instances, ~24 ms host. Stage 10 alone:
  125 instructions, 62 native calls (MoveTo ×13, EquipItem, Weather.ForceActive, Game.SetInChargen,
  ShowTitleSequenceMenu, FadeOutGame...), 0 errors, 0.04 ms.
- **MQ102** (QF_MQ102_0002BF9C, 22 stages: 628 instructions; QF_MQ102_0004E50D, 37 stages: 1,442 instructions),
  0 errors. Stages cascade into Riverwood intro scene quests and CW quests through SetStage.
- **MQ103** (QF_MQ103_000D0800, 20 stages, 8,126 instructions, 0 errors). MQ103A/MQ103B: 42 stages each, 2 errors
  each. Fragment_5 calls SetStage on property `CWStartObj`, which this VMAD conversion leaves None. Not yet
  checked whether the shipping game has the same problem.
- **dunBleakFallsBarrowQST** (0x000354CC): 3 stages, 0 errors.
- Activators: `defaultActivateSelf` on 0x0001FDDC (OnTriggerEnter → GotoState → Activate) and
  `default2StateActivator` on 0x0001841E (OnActivate → SetOpen → GotoState → PlayAnimation → DisableLinkChain)
  run end to end with correct state transitions.

## VM performance
| Measure | Value |
|---|---|
| HOST tight loop (SumTo, arithmetic + branch, no natives) | **≈227 M instr/s** (2.0M instructions in 8.8 ms) |
| HOST vanilla fragments incl. stub native calls (`census-run`) | **37–86 M instr/s** (varies between runs: many tiny runs, so per-run overhead dominates) |
| Cortex-A9 @ 444 MHz | **estimate only, not measured**: ≈5–15 M instr/s. Assumes 30–90 cycles per bytecode op for an in-order core with a switch-dispatch interpreter, against ≈18 host cycles per op |
| Typical work | one stage fragment = 10–300 instructions + 5–60 native calls; Helgen's busiest stage 10 = 125 instructions |
| 1.5 ms/frame budget on Vita | ≈7k–20k bytecode ops per frame (estimate); the cost will be in the natives (MoveTo, AI, animation), not in the interpreter |
| VM memory (defaults) | fixed tables 993 KB (host build); heap use after all 159 MQ101 stages: 8.3 KB; class code is used in place |

Next measurement: put the `test_script_pex_vm` bench and a stage-fragment loop into a Vita3K/real-Vita VPK (bench/)
and record cycles per op. Only a real-Vita number can replace the estimate.

## Native coverage plan (main-quest start: Helgen → Riverwood → Bleak Falls)
The MQ101/MQ102/MQ103/MQ103A/MQ103B/dunBleakFalls runs called **109 distinct natives**:
65 trivial (T), 26 medium (M), 18 that need a major system (S). The classification is heuristic and was done by
hand; full lists below.

Priority order:
1. **VM-side / state tables (T), do first, mostly <1 day in bulk.** Quest module (SetCurrentStageID →
   fragments, GetCurrentStageID, IsStageDone, Start/Stop/IsRunning, SetActive, objectives: SetObjectiveDisplayed /
   Completed / Failed, CompleteAllObjectives, CompleteQuest). Aliases (ReferenceAlias.GetReference / ForceRefTo /
   Clear, LocationAlias.GetLocation / Clear / ForceLocationTo, filled from QUST alias data, which needs converter
   support for ALST/ALLS/ALFR). Game.GetPlayer, GetForm, GlobalVariable Get/SetValue, Form.HasKeyword, GetBaseObject,
   factions and relationships (IsInFaction, Add/RemoveFromFaction, SetFactionRank, SetRelationshipRank,
   Faction.SetEnemy), actor values (Get/SetActorValue), IsDead, Get/SetLinkedRef (XLKR from the converter),
   Location keyword data, Game.Enable/DisablePlayerControls, SetInChargen and similar flags.
2. **World visibility and placement (M; the world/game modules exist).** Enable/Disable(NoWait), MoveTo (latent
   while the target streams in), MoveToMyEditorLocation, Is3DLoaded (from residency), Lock/SetOpen (door
   animation can stub to an instant state), BlockActivation, Activate (sends OnActivate back through the VM),
   AddToMap, PlaceAtMe.
3. **Inventory and equipment (M/S).** AddItem, RemoveItem, RemoveAllItems, GetItemCount, EquipItem / UnequipItem,
   SetOutfit.
4. **Presentation (M).** Sound.Play / StopInstance and MusicType.Add/Remove (audio H), Message.ShowAsHelpMessage /
   Show, Debug.Notification (UI), FadeOutGame, ShakeCamera/Controller, ImageSpaceModifier, Weather.ForceActive /
   ReleaseOverride. These can be cosmetic no-ops at first.
5. **Major systems (S), each a work package of its own.** Scene.Start/Stop and dialogue (INFO/SCEN fragments are
   already bound), Actor.EvaluatePackage and AI packages (PACK fragments bound), animation graph
   (PlayAnimation(AndWait), PlayIdle, RegisterForAnimationEvent; Helgen depends heavily on these),
   StartCombat/StopCombat, magic (AddSpell/RemoveSpell/Cast), Keyword.SendStoryEvent (story manager),
   SetMotionType (physics), SetRestrained / SetPlayerAIDriven.
   Before full AI exists, Helgen can progress with "instant" implementations: a scene reports done immediately,
   PlayAnimationAndWait returns at once, combat is a no-op.

Top-100 classification: M=29, S=27, T=44

### Natives called in the main-quest-start runs (by runtime call count)
- `utility.wait` x57951 — T (VM)
- `objectreference.is3dloaded` x57757 — M (streaming state)
- `referencealias.getreference` x1234 — T (records/state tables)
- `quest.setcurrentstageid` x274 — T (records/state tables)
- `objectreference.moveto` x254 — M (world placement + streaming)
- `objectreference.disable` x234 — M (world visibility)
- `objectreference.disablenowait` x180 — M (world visibility)
- `game.getplayer` x162 — T (records/state tables)
- `objectreference.enable` x147 — M (world visibility)
- `globalvariable.getvalue` x138 — T (records/state tables)
- `game.getform` x138 — M (form lookup)
- `objectreference.enablenowait` x97 — M (world visibility)
- `scene.stop` x78 — S (scene/quest stop)
- `objectreference.blockactivation` x70 — T (records/state tables)
- `quest.setobjectivedisplayed` x63 — T (records/state tables)
- `scene.start` x59 — S (scenes/dialogue (Scene) or quest start)
- `game.shakecamera` x54 — M (camera)
- `game.shakecontroller` x54 — M (input)
- `actor.evaluatepackage` x52 — S (AI packages)
- `quest.stop` x49 — T (quest state)
- `quest.setobjectivecompleted` x46 — T (records/state tables)
- `actor.equipitem` x42 — S (actor equipment/skinning)
- `actor.kill` x34 — S (combat/death)
- `sound.play` x32 — M (audio / VFX)
- `objectreference.getparentcell` x32 — M (cells)
- `actor.removefromfaction` x32 — T (records/state tables)
- `referencealias.forcerefto` x30 — T (records/state tables)
- `objectreference.lock` x29 — M (doors/locks)
- `objectreference.removeitem` x28 — M (inventory)
- `objectreference.ignorefriendlyhits` x28 — T (records/state tables)
- `actor.setnotshowonstealthmeter` x28 — T (records/state tables)
- `objectreference.movetomyeditorlocation` x27 — M (world placement)
- `musictype.add` x26 — M (music)
- `actor.playidle` x25 — S (animation graph)
- `globalvariable.setvalue` x24 — T (records/state tables)
- `referencealias.clear` x24 — T (records/state tables)
- `actor.isinfaction` x23 — T (records/state tables)
- `actor.setfactionrank` x23 — T (records/state tables)
- `actor.isdead` x22 — T (records/state tables)
- `objectreference.playanimation` x19 — S (animation graph)
- `objectreference.setopen` x18 — M (doors)
- `game.setinchargen` x18 — T (records/state tables)
- `actor.setrelationshiprank` x18 — T (records/state tables)
- `quest.start` x18 — T (quest state)
- `game.disableplayercontrols` x17 — T (records/state tables)
- `actor.setoutfit` x17 — S (actor equipment/skinning)
- `weather.forceactive` x16 — S (weather)
- `locationalias.clear` x16 — T (records/state tables)
- `actor.setactorvalue` x15 — T (records/state tables)
- `game.enableplayercontrols` x15 — T (records/state tables)
- `objectreference.addtomap` x15 — M (map markers)
- `message.showashelpmessage` x14 — M (UI)
- `game.showfirstpersongeometry` x13 — T (records/state tables)
- `objectreference.additem` x13 — M (inventory)
- `objectreference.activate` x13 — T (records/state tables)
- `game.addachievement` x13 — M (platform (no-op))
- `form.haskeyword` x13 — T (records/state tables)
- `objectreference.removeallitems` x12 — M (inventory)
- `game.fadeoutgame` x12 — M (gfx fade)
- `game.showtitlesequencemenu` x12 — M (UI)
- `form.registerforsingleupdate` x12 — T (VM)
- `alias.registerforanimationevent` x10 — S (animation events)
- `actor.getactorvalue` x10 — T (records/state tables)
- `actor.startcombat` x9 — S (combat AI)
- `weather.releaseoverride` x8 — T (records/state tables)
- `faction.setenemy` x8 — T (records/state tables)
- `actor.getcombattarget` x8 — T (records/state tables)
- `actor.stopcombat` x8 — S (combat AI)
- `musictype.remove` x7 — T (records/state tables)
- `actor.setheadtracking` x7 — T (records/state tables)
- `form.unregisterforupdate` x7 — T (VM)
- `actor.removespell` x6 — S (magic)
- `quest.isstagedone` x6 — T (records/state tables)
- `quest.setactive` x6 — T (records/state tables)
- `objectreference.setlocklevel` x5 — T (records/state tables)
- `form.registerforanimationevent` x5 — S (animation events)
- `quest.isrunning` x5 — T (records/state tables)
- `quest.completeallobjectives` x5 — T (records/state tables)
- `quest.setobjectivefailed` x4 — T (records/state tables)
- `game.setplayeraidriven` x3 — T (records/state tables)
- `debug.trace` x3 — T (VM)
- `locationalias.getlocation` x3 — T (records/state tables)
- `objectreference.placeatme` x3 — M (spawning)
- `objectreference.setmotiontype` x2 — S (physics)
- `objectreference.getbaseobject` x2 — T (records/state tables)
- `game.sethudcartmode` x2 — M (UI)
- `game.requestautosave` x2 — T (records/state tables)
- `actorbase.getrace` x2 — T (records/state tables)
- `actor.unequipitem` x2 — T (records/state tables)
- `actor.setrestrained` x2 — S (AI)
- `form.registerforsingleupdategametime` x2 — T (VM)
- `actor.getrelationshiprank` x2 — T (records/state tables)
- `quest.isobjectivecompleted` x2 — T (records/state tables)
- `quest.getcurrentstageid` x2 — T (records/state tables)
- `locationalias.forcelocationto` x2 — T (records/state tables)
- `sound.stopinstance` x1 — T (records/state tables)
- `objectreference.getlinkedref` x1 — T (records/state tables)
- `game.precachechargen` x1 — T (records/state tables)
- `game.showracemenu` x1 — S (UI (race menu))
- `game.requestsave` x1 — T (records/state tables)
- `game.setsittingrotation` x1 — T (records/state tables)
- `game.usinggamepad` x1 — T (records/state tables)
- `objectreference.getitemcount` x1 — M (inventory)
- `location.isloaded` x1 — T (records/state tables)
- `location.getkeyworddata` x1 — T (records/state tables)
- `location.setkeyworddata` x1 — T (records/state tables)
- `keyword.sendstoryevent` x1 — S (story manager)
- `debug.openuserlog` x1 — T (VM)
- `quest.completequest` x1 — T (records/state tables)

## Top 100 natives by static call sites

T = trivial (VM or record/state tables), M = needs an existing or small module, S = needs a major system. Last column but one: calls observed in the main-quest-start runs.

| # | static call sites | native | MQ start runs (calls) | class | needs |
|---|---|---|---|---|---|
| 1 | 4489 | `TopicInfo.GetOwningQuest` | 0 | T | records/state tables |
| 2 | 4145 | `Game.GetPlayer` (global) | 162 | T | records/state tables |
| 3 | 3770 | `ReferenceAlias.GetReference` | 1234 | T | records/state tables |
| 4 | 1580 | `Quest.SetObjectiveDisplayed` | 63 | T | records/state tables |
| 5 | 1571 | `ObjectReference.Disable` | 234 | M | world visibility |
| 6 | 1501 | `ObjectReference.Enable` | 147 | M | world visibility |
| 7 | 1437 | `Quest.SetObjectiveCompleted` | 46 | T | records/state tables |
| 8 | 1251 | `Utility.Wait` (global) | 57951 | T | VM |
| 9 | 1004 | `ObjectReference.AddItem` | 13 | M | inventory |
| 10 | 976 | `ObjectReference.MoveTo` | 254 | M | world placement + streaming |
| 11 | 947 | `Alias.GetOwningQuest` | 0 | T | records/state tables |
| 12 | 914 | `Actor.EvaluatePackage` | 52 | S | AI packages |
| 13 | 837 | `Quest.Stop` | 49 | T | quest state |
| 14 | 830 | `Scene.GetOwningQuest` | 0 | T | records/state tables |
| 15 | 703 | `Scene.Start` | 59 | S | scenes/dialogue (Scene) or quest start |
| 16 | 580 | `ReferenceAlias.ForceRefTo` | 30 | T | records/state tables |
| 17 | 569 | `ObjectReference.GetLinkedRef` | 1 | T | records/state tables |
| 18 | 551 | `ObjectReference.RemoveItem` | 28 | M | inventory |
| 19 | 512 | `ObjectReference.Activate` | 13 | T | records/state tables |
| 20 | 446 | `Actor.RemoveFromFaction` | 32 | T | records/state tables |
| 21 | 423 | `ObjectReference.PlayAnimation` | 19 | S | animation graph |
| 22 | 391 | `ObjectReference.PlaceAtMe` | 3 | M | spawning |
| 23 | 366 | `GlobalVariable.SetValue` | 24 | T | records/state tables |
| 24 | 362 | `Scene.Stop` | 78 | S | scene/quest stop |
| 25 | 316 | `Debug.Trace` (global) | 3 | T | VM |
| 26 | 288 | `LocationAlias.GetLocation` | 3 | T | records/state tables |
| 27 | 285 | `Actor.IsDead` | 22 | T | records/state tables |
| 28 | 270 | `Actor.StartCombat` | 9 | S | combat AI |
| 29 | 265 | `ObjectReference.GetItemCount` | 1 | M | inventory |
| 30 | 260 | `ObjectReference.BlockActivation` | 70 | T | records/state tables |
| 31 | 258 | `ObjectReference.GetDistance` | 0 | M | positions |
| 32 | 240 | `Sound.Play` | 32 | M | audio / VFX |
| 33 | 239 | `Actor.PlayIdle` | 25 | S | animation graph |
| 34 | 233 | `Actor.SetRelationshipRank` | 18 | T | records/state tables |
| 35 | 214 | `ObjectReference.AddToMap` | 15 | M | map markers |
| 36 | 211 | `Message.Show` | 0 | M | UI message box |
| 37 | 192 | `Actor.Kill` | 34 | S | combat/death |
| 38 | 186 | `ReferenceAlias.Clear` | 24 | T | records/state tables |
| 39 | 182 | `Form.UnregisterForUpdate` | 7 | T | VM |
| 40 | 179 | `ObjectReference.Lock` | 29 | M | doors/locks |
| 41 | 178 | `Actor.IsInFaction` | 23 | T | records/state tables |
| 42 | 176 | `ObjectReference.PlayAnimationAndWait` | 0 | S | animation graph |
| 43 | 165 | `EffectShader.Play` | 0 | M | audio / VFX |
| 44 | 164 | `ObjectReference.Delete` | 0 | M | ref lifetime |
| 45 | 161 | `Quest.IsRunning` | 5 | T | records/state tables |
| 46 | 152 | `Quest.IsObjectiveDisplayed` | 0 | T | records/state tables |
| 47 | 152 | `Actor.RemoveSpell` | 6 | S | magic |
| 48 | 151 | `Utility.RandomFloat` (global) | 0 | T | VM |
| 49 | 147 | `Actor.SetActorValue` | 15 | T | records/state tables |
| 50 | 146 | `ObjectReference.DisableNoWait` | 180 | M | world visibility |
| 51 | 141 | `Actor.SetGhost` | 0 | S | combat flags |
| 52 | 139 | `Location.SetKeywordData` | 1 | T | records/state tables |
| 53 | 137 | `GlobalVariable.GetValue` | 138 | T | records/state tables |
| 54 | 132 | `Actor.AddSpell` | 0 | S | magic |
| 55 | 129 | `Quest.Start` | 18 | T | quest state |
| 56 | 129 | `Spell.Cast` | 0 | S | magic |
| 57 | 127 | `VisualEffect.Play` | 0 | M | audio / VFX |
| 58 | 122 | `Form.RegisterForSingleUpdate` | 12 | T | VM |
| 59 | 111 | `Utility.RandomInt` (global) | 0 | T | VM |
| 60 | 110 | `Quest.CompleteAllObjectives` | 5 | T | records/state tables |
| 61 | 107 | `ObjectReference.Is3DLoaded` | 57757 | M | streaming state |
| 62 | 106 | `Package.GetOwningQuest` | 0 | T | records/state tables |
| 63 | 101 | `Quest.FailAllObjectives` | 0 | T | records/state tables |
| 64 | 97 | `Form.HasKeyword` | 13 | T | records/state tables |
| 65 | 95 | `Form.RegisterForUpdate` | 0 | T | VM |
| 66 | 94 | `Actor.EquipItem` | 42 | S | actor equipment/skinning |
| 67 | 94 | `ObjectReference.GetParentCell` | 32 | M | cells |
| 68 | 93 | `EffectShader.Stop` | 0 | S | scene/quest stop |
| 69 | 92 | `ObjectReference.SetOpen` | 18 | M | doors |
| 70 | 90 | `ActorBase.SetEssential` | 0 | M | actor flags |
| 71 | 88 | `Faction.SetEnemy` | 8 | T | records/state tables |
| 72 | 85 | `Game.EnablePlayerControls` (global) | 15 | T | records/state tables |
| 73 | 83 | `Quest.SetObjectiveFailed` | 4 | T | records/state tables |
| 74 | 82 | `Actor.GetCrimeFaction` | 0 | M | crime data |
| 75 | 82 | `Actor.SetAlpha` | 0 | M | render flag |
| 76 | 80 | `ObjectReference.GetAngleZ` | 0 | M | positions |
| 77 | 78 | `ImageSpaceModifier.Apply` | 0 | S | imagespace FX |
| 78 | 75 | `Form.RegisterForAnimationEvent` | 5 | S | animation events |
| 79 | 74 | `Debug.MessageBox` (global) | 0 | M | UI |
| 80 | 73 | `Actor.SetPlayerTeammate` | 0 | S | followers/AI |
| 81 | 72 | `ObjectReference.EnableNoWait` | 97 | M | world visibility |
| 82 | 70 | `VisualEffect.Stop` | 0 | S | scene/quest stop |
| 83 | 70 | `Actor.SetFactionRank` | 23 | T | records/state tables |
| 84 | 69 | `ObjectReference.SetMotionType` | 2 | S | physics |
| 85 | 68 | `Keyword.SendStoryEvent` | 1 | S | story manager |
| 86 | 67 | `ObjectReference.GetCurrentLocation` | 0 | M | locations |
| 87 | 67 | `Game.DisablePlayerControls` (global) | 17 | T | records/state tables |
| 88 | 67 | `Actor.StopCombatAlarm` | 0 | S | combat AI |
| 89 | 67 | `ObjectReference.TranslateTo` | 0 | S | kinematic movement |
| 90 | 65 | `ObjectReference.IsDisabled` | 0 | T | records/state tables |
| 91 | 65 | `Game.AddAchievement` (global) | 13 | M | platform (no-op) |
| 92 | 63 | `ObjectReference.GetBaseObject` | 2 | T | records/state tables |
| 93 | 63 | `Actor.StopCombat` | 8 | S | combat AI |
| 94 | 62 | `Utility.GetCurrentRealTime` (global) | 0 | T | VM |
| 95 | 62 | `Actor.SetRestrained` | 2 | S | AI |
| 96 | 60 | `ObjectReference.DamageObject` | 0 | S | physics/destruction |
| 97 | 57 | `Actor.SetOutfit` | 17 | S | actor equipment/skinning |
| 98 | 57 | `ObjectReference.SetAnimationVariableFloat` | 0 | S | animation graph |
| 99 | 55 | `ObjectReference.GetPositionZ` | 0 | M | positions |
| 100 | 52 | `ObjectReference.GetAngleX` | 0 | M | positions |

