# Side quests in the test player

Written by `scripts/side_quests.py` (osk-sim, the whole game code on the computer); `scripts/side_quests.py --all` plays the whole set again.
Every quest with a journal entry outside the main quest has its row. No stage is ever set and no quest started for the player.

- **yes**: played from its own start to its end, all by himself.
- **helped**: from its own start to its end, but there was something he could not do himself (get a thing under the crosshair, find the way
  on foot), so that one thing was done for him. The reason names it. Not counted as played.
- *set on along his way*: he made no headway for 25 s (caught at a corner, a shut door, a crowd), and was put down further along the path
  he was walking, in the same place and at most 40 m on. No quest is moved by it, but it is not walking either, so it is counted.
- **no**: the stage it came to, and why it stops there.
- **cut**: cannot be had in the original game either; the reason says what in its data shows it.

What a quest wants him to fetch and the shops sell or the fields grow ("bring me 10 fire salts") is put into his pack when he is asked for
it, for he does not trade. From one place to another he goes as by fast travel, whether he has been there or not. What is to be made is really made at the forge, the workbench, the tanning rack or the table.

**100 of 385 are played to the end**, 10 more with a hand, 275 are not; 0 are cut.

## Companions: 9 of 25

| quest | played to the end | stage | reason |
|---|---|---|---|
| C00 | yes | 150 |  |
| C01 | yes | 200 |  |
| C02 | yes | 200 |  |
| C03 | yes | 200 |  |
| C04 | helped | 200 | set down behind the door 1765 units on: no way there on foot |
| C05 | yes | 200 |  |
| C06 | helped | 200 | set down behind the door 1727 units on: no way there on foot |
| CR01 | yes |  |  |
| CR02 | no |  | not played yet |
| CR03 | no |  | not played yet |
| CR04 | yes |  |  |
| CR05 | no |  | not played yet |
| CR06 | no |  | not played yet |
| CR07 | no |  | not played yet |
| CR08 | no |  | not played yet |
| CR09 | yes |  |  |
| CR10 | helped |  | set down behind the door 168 units on: no way there on foot |
| CR11 | no |  | not played yet |
| CR12 | no |  | not played yet |
| CR13 | no |  | not played yet |
| CR14 | no |  | not played yet |
| DA02KillObj | no |  | not played yet |
| CompanionsMiscObjective | yes |  |  |
| CompanionsRadiantMiscObjective | no |  | not played yet |
| C00VilkasTrainingQuest | no |  | not played yet |

## College of Winterhold: 7 of 33

| quest | played to the end | stage | reason |
|---|---|---|---|
| MG01 | yes | 200 |  |
| MG02 | yes | 200 |  |
| MG03 | yes | 200 |  |
| MG04 | yes | 200 |  |
| MG05 | yes | 200 |  |
| MG07 | helped | 200 | set down behind the door 3725 units on: no way there on foot |
| MG08 | yes | 200 | set on along his way 1 time |
| MGR21 | no |  | not played yet |
| MGR30 | no |  | not played yet |
| MGRAppJzargo01 | no |  | not played yet |
| MGRAppOnmund01 | no |  | not played yet |
| MGRArniel01 | no |  | not played yet |
| MGRArniel02 | no |  | not played yet |
| MGRArniel03 | no |  | not played yet |
| MGRArniel04 | no |  | not played yet |
| MGRRogue | no |  | not played yet |
| MGRejoinQuest | no |  | not played yet |
| MGRitual01 | no |  | not played yet |
| MGRitual02 | no |  | not played yet |
| MGRitual03 | no |  | not played yet |
| MGRitual04 | no |  | not played yet |
| mg06 | helped | 200 | set down behind the door 13530 units on: no way there on foot |
| MG01Pointer | yes |  |  |
| MGR01 | no |  | not played yet |
| MGR02 | no |  | not played yet |
| MGR10 | no |  | not played yet |
| MGR11 | no |  | not played yet |
| MGR12 | no |  | not played yet |
| MGR20 | no |  | not played yet |
| MGR20B | no |  | not played yet |
| MGRAppBrelyna01 | no |  | not played yet |
| MG03_dunFellglowKeepQST | no |  | not played yet |
| MGRitual05 | no |  | not played yet |

## Thieves Guild: 10 of 34

| quest | played to the end | stage | reason |
|---|---|---|---|
| TG00MaulHandler | yes |  |  |
| TG00MiscHandler | yes |  |  |
| TG02B | no |  | not played yet |
| TG04EECHandler | yes |  |  |
| TG04Post | no |  | not played yet |
| TGCrownMisc | no |  | not played yet |
| TGFenceCaravan | no |  | not played yet |
| TGLarceny | no |  | not played yet |
| TG03SP | no |  | not played yet |
| TG00 | yes | 200 |  |
| TG01 | yes | 200 |  |
| TG02 | yes | 200 |  |
| TG03 | yes | 200 |  |
| TG04 | yes | 200 |  |
| TG05 | yes | 200 |  |
| TG06 | yes | 200 |  |
| TG07 | no | 42 | stage 42, running: 2400 s without a new stage, at (174559 -94880 10534) cell 00000000 world 00016bb4; open objective: 40 "Infiltrate Mercer's House"; 42 "(Optional) Speak to Vex about Vald" |
| TG08A | no |  | did not begin |
| TG08B | no |  | did not begin |
| TG09 | no |  | did not begin |
| TGBan | no |  | not played yet |
| TGCrown | no |  | not played yet |
| TGLeadership | no |  | not played yet |
| TGRBE | no |  | not played yet |
| TGRDU | no |  | not played yet |
| TGRFO | no |  | not played yet |
| TGRGF | no |  | not played yet |
| TGRHC | no |  | not played yet |
| TGRNT | no |  | not played yet |
| TGRSL | no |  | not played yet |
| TGTQ01 | no |  | not played yet |
| TGTQ02 | no |  | not played yet |
| TGTQ03 | no |  | not played yet |
| TGTQ04 | no |  | not played yet |

## Dark Brotherhood: 10 of 40

| quest | played to the end | stage | reason |
|---|---|---|---|
| DB01 | yes | 255 |  |
| DB01Misc | no |  | not played yet |
| DB02 | helped | 200 | set down behind the door 158 units on: no way there on foot |
| DB02a | yes | 255 |  |
| DB03 | yes | 255 |  |
| DB04 | yes | 255 |  |
| DB04a | yes | 200 |  |
| DB05 | no | 10 | stage 10, running: 2400 s without a new stage, at (-59517 109990 -7916) cell 00000000 world 00037edf; open objective: 10 "Kill Vittoria Vici" |
| DB06 | no |  | did not begin |
| DB07 | no |  | did not begin |
| DB08 | no |  | did not begin |
| DB09 | no |  | did not begin |
| DB10 | no |  | did not begin |
| DB11 | no |  | did not begin |
| DBDestroy | no |  | not played yet |
| DBEviction | no |  | not played yet |
| DBRecurringControlQuest | no |  | not played yet |
| DBSideContract01 | yes | 255 |  |
| DBSideContract02 | yes | 255 |  |
| DBSideContract03 | yes | 255 |  |
| DBSideContract04 | yes | 255 |  |
| DBSideContract05 | yes | 255 |  |
| DBSideContract06 | no |  | did not begin |
| DBSideContract07 | no |  | did not begin |
| DBSideContract08 | no |  | did not begin |
| DBSideContract09 | no |  | did not begin |
| DBSideContract10 | no |  | did not begin |
| DBSideContract11 | no |  | did not begin |
| DBSideContract12 | no |  | did not begin |
| DBrecurring | no |  | not played yet |
| DarkBrotherhoodSanctuaryRepair | no |  | not played yet |
| DB01MiscObjective | no |  | not played yet |
| DB01Objective | no |  | not played yet |
| DBOlavaReadingMiscObjective | no |  | not played yet |
| DBOlavaReadingTreasureObjective | no |  | not played yet |
| DBRecurringIntroMisc | no |  | not played yet |
| DBTortureTreasureMiscObjective1 | no |  | not played yet |
| DBTortureTreasureMiscObjective2 | no |  | not played yet |
| DBTortureTreasureMiscObjective3 | no |  | not played yet |
| DBTortureTreasureMiscObjective4 | no |  | not played yet |

## Daedric: 4 of 24

| quest | played to the end | stage | reason |
|---|---|---|---|
| DA01 | no |  | not played yet |
| DA02 | no |  | not played yet |
| DA03 | no |  | not played yet |
| DA04 | no |  | not played yet |
| DA05 | no |  | not played yet |
| DA06 | no |  | not played yet |
| DA07 | no |  | not played yet |
| DA08 | no |  | not played yet |
| DA09 | yes |  |  |
| DA10 | yes |  |  |
| DA11 | no |  | not played yet |
| DA13 | no |  | not played yet |
| DA14 | no |  | not played yet |
| DA15 | no |  | not played yet |
| DA16 | no |  | not played yet |
| DA01Intro | no |  | not played yet |
| DA03Start | no |  | not played yet |
| DA07intro | yes |  |  |
| DA08RumorPointer | no |  | not played yet |
| DA10MiscObjective | yes |  |  |
| DA11Intro | no |  | not played yet |
| DA14Start | no |  | not played yet |
| DA15Rumor | no |  | not played yet |
| Da13Intro | no |  | not played yet |

## Holds and towns: 6 of 39

| quest | played to the end | stage | reason |
|---|---|---|---|
| MQPaarthurnax | no |  | not played yet |
| BardsCollegeDrum | no |  | not played yet |
| BardsCollegeFlute | no |  | not played yet |
| BardsCollegeLute | no |  | not played yet |
| MQ201RecoverGearMISC | no |  | not played yet |
| MQ306 | no |  | not played yet |
| MS01MiscObjectives | yes |  |  |
| MS05Rumor | yes |  |  |
| MS05Start | no |  | not played yet |
| MS06Rumor | yes |  |  |
| MS07Rumor | no |  | not played yet |
| MS10MiscObjPointer | no |  | not played yet |
| MS13Intro | no |  | not played yet |
| T01DegaineFavor | no |  | not played yet |
| T01Intro | no |  | not played yet |
| T03Intro | no |  | not played yet |
| MS06Start | yes | 250 |  |
| T01 | no |  | not played yet |
| T03 | no |  | not played yet |
| t02 | yes | 200 |  |
| BardsCollegePoeticEdda | no |  | not played yet |
| MS01 | no |  | not played yet |
| MS02 | no |  | not played yet |
| MS03 | no |  | not played yet |
| MS04 | no |  | not played yet |
| MS05 | helped | 300 | set down behind the door 9020 units on: no way there on foot |
| MS06 | yes | 250 |  |
| MS07 | no |  | not played yet |
| MS08 | no |  | not played yet |
| MS09 | no |  | not played yet |
| MS10 | no |  | not played yet |
| MS11 | no |  | not played yet |
| MS11b | no |  | not played yet |
| MS12 | no |  | not played yet |
| MS12b | no |  | not played yet |
| MS13 | no |  | not played yet |
| MS14 | no |  | not played yet |
| NN01 | no |  | not played yet |
| VC01 | no |  | not played yet |

## Dungeons: 0 of 27

| quest | played to the end | stage | reason |
|---|---|---|---|
| dunAngarvundeQST | no |  | not played yet |
| dunAnsilvundQST | no |  | not played yet |
| dunBlindCliffQST | no |  | not played yet |
| dunFrostflowAbyssQST | no |  | not played yet |
| dunFrostmereToggleQST | no |  | not played yet |
| dunMistwatchQST | no |  | not played yet |
| dunMossMotherQST | no |  | not played yet |
| dunNilheimQST | no |  | not played yet |
| dunRagnvaldQST | no |  | not played yet |
| dunRebelsCairnQST | no |  | not played yet |
| dunRobbersGorgeQST | no |  | not played yet |
| dunSleepingTreeCampQST | no |  | not played yet |
| dunSouthfringeQST | no |  | not played yet |
| dunBleakFallsBarrowQST | no |  | not played yet |
| dunForelhostQST | no |  | not played yet |
| dunGauldursonQST | no |  | not played yet |
| dunHighGateRuinsQST | no |  | not played yet |
| dunHillgrundsTombQST | no |  | not played yet |
| dunNchuandZelQst | no |  | not played yet |
| dunShipwreck04QST | no |  | not played yet |
| dunYngolBarrowQST | no |  | not played yet |
| dunDarklightQST | no |  | not played yet |
| dunFrostmereCryptQST | no |  | not played yet |
| dunHunterQST | no |  | not played yet |
| dunTrevasWatchQST | no |  | not played yet |
| dunValthumeQST | no |  | not played yet |
| dunVolunruudQST | no |  | not played yet |

## Civil War: 1 of 22

| quest | played to the end | stage | reason |
|---|---|---|---|
| CW01A | no | 1 | stage 1, running: 2400 s without a new stage, at (-402 495 1) cell 000213a0 world 00037edf; open objective: 1 "Clear out Fort Hraggstad" |
| CW01B | no |  | not played yet |
| CW02A | no |  | did not begin |
| CW02B | no |  | not played yet |
| CW03 | no |  | did not begin |
| CWCampaignObj | no |  | not played yet |
| CWFortSiegeCapital | no |  | not played yet |
| CWFortSiegeFort | no |  | did not begin |
| CWMission03 | no |  | did not begin |
| CWMission04 | no |  | did not begin |
| CWMission07 | no |  | did not begin |
| CWObj | no |  | did not begin |
| CWResolution01 | no |  | not played yet |
| CWResolution02 | no |  | not played yet |
| CWSiegeAttackObj | no |  | not played yet |
| CWSiegeDefendObj | no |  | not played yet |
| CWSiegeObj | no |  | did not begin |
| CW00A | yes | 20 |  |
| CW00B | no |  | not played yet |
| CW01AOutfitImperial | no |  | not played yet |
| CWMiscObj | no |  | not played yet |
| CWPostWhiterunObj | no |  | did not begin |

## Freeform and favors: 52 of 110

| quest | played to the end | stage | reason |
|---|---|---|---|
| DarkwaterCrossingDerkeethusRescueQuest | no |  | not played yet |
| DialogueCidhnaMine | no |  | not played yet |
| DialogueSolitudeGuardIntro | no |  | not played yet |
| Favor001 | no |  | not played yet |
| Favor013 | no |  | not played yet |
| Favor018 | no |  | not played yet |
| Favor019 | no |  | not played yet |
| Favor104 | yes | 15 |  |
| Favor109 | yes | 15 |  |
| Favor110 | no |  | not played yet |
| Favor151 | yes | 15 | set on along his way 1 time |
| Favor153 | no |  | not played yet |
| Favor154 | no |  | not played yet |
| Favor157 | yes | 15 | set on along his way 2 times |
| Favor158 | no |  | not played yet |
| Favor204 | no |  | not played yet |
| Favor205 | no |  | not played yet |
| Favor250 | yes | 20 |  |
| Favor252 | yes | 20 |  |
| Favor253 | no |  | not played yet |
| Favor254 | no |  | not played yet |
| Favor255 | no |  | not played yet |
| Favor256 | no |  | not played yet |
| Favor257 | no |  | not played yet |
| Favor258 | no |  | not played yet |
| FavorJarlsMakeFriends | no |  | not played yet |
| FavorOrcsIntro | no |  | not played yet |
| FreeformCaravansA | no |  | not played yet |
| FreeformCidhnaMineA | no |  | not played yet |
| FreeformDragonBridge01 | yes | 20 |  |
| FreeformDushnikhYalA | no |  | not played yet |
| FreeformFalkreathQuest01 | no |  | not played yet |
| FreeformFalkreathQuest03 | no |  | not played yet |
| FreeformFalkreathQuest03B | no |  | not played yet |
| FreeformHeartwoodMill | yes | 200 |  |
| FreeformHighHrothgarA | no |  | not played yet |
| FreeformIvarstead01 | no |  | not played yet |
| FreeformIvarstead02 | yes | 200 |  |
| FreeformIvarstead03 | no |  | not played yet |
| FreeformIvarstead04 | no |  | not played yet |
| FreeformKarthwastenA | yes | 100 |  |
| FreeformKolskeggrA | yes | 100 |  |
| FreeformKynesgroveA | no |  | not played yet |
| FreeformMarkarthD | yes | 200 |  |
| FreeformMarkarthE | yes | 20 |  |
| FreeformMarkarthJ | yes | 20 |  |
| FreeformMarkarthL | yes | 20 |  |
| FreeformMarkarthM | yes | 20 |  |
| FreeformMarkarthN | yes | 20 |  |
| FreeformMarkarthO | helped | 20 | set down behind the door 1354 units on: no way there on foot |
| FreeformMerryfairFarm | no |  | not played yet |
| FreeformMorthalB | no |  | not played yet |
| FreeformOldHroldanB | no |  | not played yet |
| FreeformRiften01 | yes | 200 |  |
| FreeformRiften02 | no | 10 | the run's time was up at stage 10 |
| FreeformRiften03 | helped | 200 | set down behind the door 2916 units on: no way there on foot |
| FreeformRiften04 | yes | 200 |  |
| FreeformRiften05 | yes | 200 |  |
| FreeformRiften06 | yes | 200 |  |
| FreeformRiften07 | yes | 200 |  |
| FreeformRiften08 | yes | 200 |  |
| FreeformRiften09 | no | 20 | stage 20, running: 2400 s without a new stage, at (125 85584 -11220) cell 00000000 world 0000003c; open objective: 10 "Locate Grimsever" |
| FreeformRiften10 | yes | 200 |  |
| FreeformRiften11 | yes | 200 |  |
| FreeformRiften12 | yes | 200 |  |
| FreeformRiften13 | yes | 200 |  |
| FreeformRiften14 | yes | 200 |  |
| FreeformRiften15 | yes | 200 |  |
| FreeformRiften16 | yes | 200 |  |
| FreeformRiften17 | yes | 200 |  |
| FreeformRiften18 | yes | 200 |  |
| FreeformRiften19 | yes | 200 |  |
| FreeformRiften20 | helped | 200 | set down behind the door 42 units on: no way there on foot |
| FreeformRiften21 | yes | 200 |  |
| FreeformRiften22 | yes | 200 |  |
| FreeformRiftenThane | yes | 200 |  |
| FreeformRiverwood01 | yes | 320 |  |
| FreeformSalviusFarmA | no |  | not played yet |
| FreeformSarethiFarm | no |  | not played yet |
| FreeformShipsDawnstar | no |  | not played yet |
| FreeformShipsWindhelm | no |  | not played yet |
| FreeformShorsStone01 | no |  | not played yet |
| FreeformShorsStone02 | no |  | not played yet |
| FreeformSkyHavenTempleB | no |  | not played yet |
| FreeformSkyHavenTempleD | no |  | not played yet |
| FreeformSkyhavenTempleA | no |  | not played yet |
| FreeformSoljundsSinkholeA | no |  | not played yet |
| FreeformStonehillsA | no |  | not played yet |
| FreeformValdDebt | no |  | not played yet |
| FreeformWhiterunQuest01 | yes | 255 |  |
| FreeformWhiterunQuest02 | yes | 255 |  |
| FreeformWhiterunQuest03 | yes | 255 |  |
| FreeformWhiterunQuest04 | yes | 200 |  |
| FreeformWhiterunQuest05 | yes | 255 |  |
| FreeformWindhelmA | no |  | not played yet |
| FreeformWinterholdA | no |  | not played yet |
| HousePurchase | yes |  |  |
| JailQuest | yes |  |  |
| RelationshipMarriage | no |  | not played yet |
| RelationshipMarriageFIN | no |  | not played yet |
| RoriksteadFreeform | yes | 30 |  |
| SolitudeFreeform01 | yes | 200 |  |
| SolitudeFreeform02 | yes | 200 |  |
| SolitudeFreeform03 | yes | 200 |  |
| SolitudeFreeform04 | yes | 200 |  |
| SolitudeFreeform06 | yes | 200 |  |
| SolitudeFreeform07 | yes | 200 |  |
| TutorialAlchemy | no |  | not played yet |
| TutorialBlacksmithing | yes |  |  |
| TutorialEnchanting | no |  | not played yet |

## Radiant and world events: 1 of 25

| quest | played to the end | stage | reason |
|---|---|---|---|
| BQ01 | no |  | not played yet |
| BQ02 | no |  | not played yet |
| BQ03 | no |  | not played yet |
| BQ04 | no |  | not played yet |
| WE100ObjA | no |  | not played yet |
| WE100ObjB | no |  | not played yet |
| WE100ObjC | no |  | not played yet |
| WE100ObjD | no |  | not played yet |
| WE100ObjE | no |  | not played yet |
| WE100ObjF | no |  | not played yet |
| WE100ObjG | no |  | not played yet |
| WE100ObjH | no |  | not played yet |
| WE100ObjI | no |  | not played yet |
| WE100ObjJ | no |  | not played yet |
| WEDA02 | no |  | not played yet |
| WIAddItem07 | no |  | not played yet |
| WIAssault02 | no |  | not played yet |
| WICastMagic02 | no |  | not played yet |
| WICastMagic03 | no |  | not played yet |
| WICastMagic04 | no |  | not played yet |
| WIChangeLocation03 | no |  | not played yet |
| WIChangeLocation04 | no |  | not played yet |
| WIGamesHideAndSeek | no |  | not played yet |
| WIGamesTag | no |  | not played yet |
| WIKill04 | yes |  |  |

## Hidden helpers with a journal entry: 0 of 6

| quest | played to the end | stage | reason |
|---|---|---|---|
| DialogueFollower | no |  | not played yet |
| DialogueTutorial | no |  | not played yet |
| TG00ArrestMonitor | no |  | not played yet |
| TG01ActorKillMonitor | no |  | not played yet |
| TG03ActorKillMonitor | no |  | not played yet |
| TG04ActorKiIllMonitor | no |  | not played yet |
