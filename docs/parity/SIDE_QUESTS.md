# Side quests in the test player

Written by `scripts/side_quests.py` (osk-sim, the whole game code on the computer); `scripts/side_quests.py --all` plays the whole set again.
Every quest with a journal entry outside the main quest has its row. No stage is ever set and no quest started for the player.

- **yes**: played from its own start to its end, all by himself.
- **helped**: from its own start to its end, but there was something he could not do himself (get a thing under the crosshair, find the way
  on foot), so that one thing was done for him. The reason names it. Not counted as played.
- **no**: the stage it came to, and why it stops there.
- **cut**: cannot be had in the original game either; the reason says what in its data shows it.

What a quest wants him to fetch and the shops sell or the fields grow ("bring me 10 fire salts") is put into his pack when he is asked for
it, for he does not trade. What is to be made is really made at the forge, the workbench, the tanning rack or the table.

**181 of 375 are played to the end**, 49 more with a hand, 145 are not; 10 are cut.

## Companions: 17 of 23

| quest | played to the end | stage | reason |
|---|---|---|---|
| C00 | yes | 150 |  |
| C01 | yes | 200 |  |
| C02 | yes | 200 |  |
| C03 | yes | 200 |  |
| C04 | helped | 200 | set down behind the door 1859 units on: no way there on foot |
| C05 | helped | 200 | set down behind the door 1060 units on: no way there on foot |
| C06 | helped | 200 | set down behind the door 944 units on: no way there on foot |
| CR01 | yes | 200 |  |
| CR02 | yes | 200 |  |
| CR03 | cut |  | nothing starts it: no node of the story manager, no script, no dialogue |
| CR04 | yes | 20 |  |
| CR05 | yes | 20 |  |
| CR06 | yes | 200 |  |
| CR07 | helped | 20 | set down behind the door 2302 units on: no way there on foot |
| CR08 | yes | 200 |  |
| CR09 | yes | 20 |  |
| CR10 | yes |  |  |
| CR11 | yes |  |  |
| CR12 | yes | 200 |  |
| CR13 | yes | 100 |  |
| CR14 | yes | 100 |  |
| DA02KillObj | no |  | did not begin |
| CompanionsMiscObjective | yes | 255 |  |
| CompanionsRadiantMiscObjective | cut |  | nothing in the game's data sets another stage of it |
| C00VilkasTrainingQuest | no | 200 | stage 200, not running: no way on, at (-649 -512 64) cell 000165b5 world 0001a26f |

## College of Winterhold: 7 of 33

| quest | played to the end | stage | reason |
|---|---|---|---|
| MG01 | yes | 200 |  |
| MG02 | helped | 200 | 000b7465 (base 000b7464, 96 away, -7 up) never under the crosshair |
| MG03 | helped | 200 | 0004d24c (base 0004d249, 95 away, 83 up) never under the crosshair |
| MG04 | helped | 200 | set down behind the door 334 units on: no way there on foot |
| MG05 | no |  | not played yet |
| MG07 | no |  | not played yet |
| MG08 | no |  | not played yet |
| MGR21 | yes | 200 |  |
| MGR30 | no |  | did not begin: stage 0, not running: no way on, at (37 -2523 -48) cell 0001380e world 0000003c |
| MGRAppJzargo01 | no |  | did not begin: stage 0, running: no way on, at (117217 112476 -7744) cell 00000000 world 0000003c |
| MGRAppOnmund01 | no |  | did not begin: stage 0, running: no way on, at (117218 112478 -7744) cell 00000000 world 0000003c |
| MGRArniel01 | helped | 200 | set down behind the door 520 units on: no way there on foot |
| MGRArniel02 | yes | 200 |  |
| MGRArniel03 | no |  | did not begin: stage 0, not running: no way on, at (37 -2523 -48) cell 0001380e world 0000003c |
| MGRArniel04 | no |  | did not begin: stage 0, not running: no way on, at (37 -2523 -48) cell 0001380e world 0000003c |
| MGRRogue | no |  | did not begin: stage 0, not running: no way on, at (814 -2728 0) cell 0001380e world 0000003c |
| MGRejoinQuest | no |  | did not begin: stage 0, not running: no way on, at (37 -2523 -48) cell 0001380e world 0000003c |
| MGRitual01 | no | 10 | stage 10, running: no way on, at (111684 107233 -8128) cell 00000000 world 0000003c; open objective: 10 "Complete the book Powers of the Elements" |
| MGRitual02 | no | 10 | stage 10, running: no way on, at (117129 112457 -7744) cell 00000000 world 0000003c; open objective: 10 "Bring the Four Master Illusion texts to Drevis Neloren" |
| MGRitual03 | no | 10 | stage 10, running: no way on, at (113866 111664 -6909) cell 00000000 world 0000003c; open objective: 10 "Summon and subdue an Unbound Dremora" |
| MGRitual04 | helped | 200 | set down behind the door 1318 units on: no way there on foot |
| mg06 | no |  | not played yet |
| MG01Pointer | yes | 200 |  |
| MGR01 | yes | 200 |  |
| MGR02 | helped | 200 | 001060cb (base 000fff43, 58 away, 183 up) never under the crosshair |
| MGR10 | yes | 200 |  |
| MGR11 | no |  | did not begin |
| MGR12 | no |  | did not begin: stage 0, not running: no way on, at (814 -2728 0) cell 0001380e world 0000003c |
| MGR20 | helped | 200 | set down behind the door 1591 units on: no way there on foot |
| MGR20B | no |  | did not begin: stage 0, not running: no way on, at (117218 112478 -7744) cell 00000000 world 0000003c |
| MGRAppBrelyna01 | yes | 200 |  |
| MG03_dunFellglowKeepQST | no |  | did not begin: stage 0, not running: 2400 s without a new stage, at (2546 -499 159) cell 00015283 world 0000003c |
| MGRitual05 | no | 10 | stage 10, running: 2400 s without a new stage, at (1052 9200 1171) cell 00022f52 world 0000003c; open objective: 10 "Use Kavohzein's Fang to collect Heartscales" |

## Thieves Guild: 16 of 34

| quest | played to the end | stage | reason |
|---|---|---|---|
| TG00MaulHandler | no |  | did not begin: stage 0, not running: no way on, at (1014 -526 -1568) cell 0002e521 world 0000003c |
| TG00MiscHandler | yes |  |  |
| TG02B | no |  | did not begin: stage 0, not running: no way on, at (25572 -3984 -2982) cell 00000000 world 0001a26f |
| TG04EECHandler | no | 30 | stage 30, running: no way on, at (2110 -1710 64) cell 00016777 world 0000003c |
| TG04Post | yes | 200 |  |
| TGCrownMisc | yes |  |  |
| TGFenceCaravan | no |  | did not begin: stage 0, not running: no way on, at (1167 -1233 -1568) cell 0002e521 world 0000003c |
| TGLarceny | no | 75 |  |
| TG03SP | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| TG00 | helped | 200 | 00020545 does not talk: loaded 1 dead 0 combat 0 scene 1 walks 0 |
| TG01 | helped | 200 | 00019dd0 does not talk: loaded 1 dead 0 combat 0 scene 0 walks 0 |
| TG02 | yes | 200 |  |
| TG03 | yes | 200 |  |
| TG04 | yes | 200 |  |
| TG05 | yes | 200 |  |
| TG06 | yes | 200 |  |
| TG07 | yes | 200 |  |
| TG08A | yes | 200 |  |
| TG08B | helped | 200 | 000527e8 (base 000bddc1, 154 away, -51 up) never under the crosshair |
| TG09 | yes | 200 |  |
| TGBan | no |  | did not begin: stage 0, not running: no way on, at (1014 -526 -1568) cell 0002e521 world 0000003c |
| TGCrown | no |  | did not begin: stage 0, running: 2400 s without a new stage, at (-175807 5852 -3184) cell 00000000 world 00016d71 |
| TGLeadership | no |  | did not begin: stage 0, not running: no way on, at (1167 -1233 -1568) cell 0002e521 world 0000003c |
| TGRBE | yes | 200 |  |
| TGRDU | yes | 200 |  |
| TGRFO | yes | 200 |  |
| TGRGF | no | 10 | stage 10, running: no way on, at (17659 -12348 -4739) cell 00000000 world 0000003c; open objective: 10 "Retrieve Flawless Sapphire from Bjorlam in Whiterun" |
| TGRHC | yes | 200 |  |
| TGRNT | no | 10 | stage 10, running: no way on, at (172869 -97278 10692) cell 00000000 world 00016bb4; open objective: 10 "Steal 500 gold in goods from Whiterun" |
| TGRSL | yes | 200 |  |
| TGTQ01 | no |  | did not begin: stage 0, not running: no way on, at (176879 -97499 10914) cell 00000000 world 00016bb4 |
| TGTQ02 | no |  | did not begin: stage 0, not running: no way on, at (176878 -97499 10914) cell 00000000 world 00016bb4 |
| TGTQ03 | no |  | did not begin: stage 0, not running: no way on, at (176878 -97499 10914) cell 00000000 world 00016bb4 |
| TGTQ04 | no |  | did not begin: stage 0, not running: no way on, at (176822 -97583 10920) cell 00000000 world 00016bb4 |

## Dark Brotherhood: 29 of 39

| quest | played to the end | stage | reason |
|---|---|---|---|
| DB01 | yes | 255 |  |
| DB01Misc | yes | 200 |  |
| DB02 | yes | 200 |  |
| DB02a | yes | 255 |  |
| DB03 | yes | 255 |  |
| DB04 | yes | 255 |  |
| DB04a | yes | 200 |  |
| DB05 | yes | 255 |  |
| DB06 | yes | 255 |  |
| DB07 | yes | 255 |  |
| DB08 | yes | 255 |  |
| DB09 | yes | 255 |  |
| DB10 | yes | 255 |  |
| DB11 | yes | 200 |  |
| DBDestroy | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| DBEviction | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| DBRecurringControlQuest | no |  | did not begin: stage 0, not running: no way on, at (2596 4534 5628) cell 000193ee world 0000003c |
| DBSideContract01 | yes | 255 |  |
| DBSideContract02 | yes | 255 |  |
| DBSideContract03 | yes | 255 |  |
| DBSideContract04 | yes | 255 |  |
| DBSideContract05 | yes | 255 |  |
| DBSideContract06 | yes | 255 |  |
| DBSideContract07 | yes | 255 |  |
| DBSideContract08 | yes | 255 |  |
| DBSideContract09 | yes | 255 |  |
| DBSideContract10 | yes | 255 |  |
| DBSideContract11 | yes | 255 |  |
| DBSideContract12 | yes | 255 |  |
| DBrecurring | yes | 200 |  |
| DarkBrotherhoodSanctuaryRepair | yes | 200 |  |
| DB01MiscObjective | no |  | did not begin: stage 0, not running: 2400 s without a new stage, at (-217 2741 -15) cell 000165a3 world 0001a26f |
| DB01Objective | yes | 200 |  |
| DBOlavaReadingMiscObjective | no |  | did not begin: stage 0, not running: no way on, at (1545 -950 -846) cell 000ad5a1 world 0000003c |
| DBOlavaReadingTreasureObjective | no |  | did not begin: stage 0, not running: no way on, at (-396 -1059 125) cell 0001605e world 0001a26f |
| DBRecurringIntroMisc | cut |  | nothing in the game's data starts it |
| DBTortureTreasureMiscObjective1 | no |  | did not begin: stage 0, not running: no way on, at (2596 4534 5628) cell 000193ee world 0000003c |
| DBTortureTreasureMiscObjective2 | no |  | did not begin: stage 0, not running: no way on, at (2596 4534 5628) cell 000193ee world 0000003c |
| DBTortureTreasureMiscObjective3 | no |  | did not begin: stage 0, not running: no way on, at (2596 4534 5628) cell 000193ee world 0000003c |
| DBTortureTreasureMiscObjective4 | no |  | did not begin: stage 0, not running: no way on, at (2596 4534 5628) cell 000193ee world 0000003c |

## Daedric: 11 of 24

| quest | played to the end | stage | reason |
|---|---|---|---|
| DA01 | yes | 110 |  |
| DA02 | no | 10 | stage 10, running: 2400 s without a new stage, at (162517 26347 -3920) cell 00000000 world 0000003c; open objective: 10 "Lead someone to become trapped by the shrine and slay them" |
| DA03 | helped | 200 | 00052535 (base 0001bfc5, 59 away, -3 up) never under the crosshair |
| DA04 | no | 40 | stage 40, running: 2400 s without a new stage, at (1047 8183 13551) cell 00078124 world 0000003c; open objective: 41 "Harvest High Elf blood"; 42 "Harvest Wood Elf blood" |
| DA05 | helped | 200 | set down behind the door 1183 units on: no way there on foot |
| DA06 | yes | 200 |  |
| DA07 | helped | 100 | set down behind the door 340 units on: no way there on foot |
| DA08 | no |  | did not begin: stage 0, running: no way on, at (54788 -35877 23464) cell 00000000 world 0000003c |
| DA09 | no | 300 | stage 300, running: 2400 s without a new stage, at (10205 -3492 -870) cell 00015255 world 0000003c; open objective: 20 "Guide Meridia's Light through the temple" |
| DA10 | no |  | did not begin: stage 0, not running: no way on, at (-175241 5802 -3325) cell 00000000 world 00016d71 |
| DA11 | no |  | did not begin: stage 0, running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| DA13 | helped | 100 | set down behind the door 6876 units on: no way there on foot |
| DA14 | yes | 200 |  |
| DA15 | no | 100 | stage 100, running: 2400 s without a new stage, at (-3362 7597 1409) cell 00000000 world 00034240; open objective: 100 "Use the Wabbajack to escape from Pelagius's Mind" |
| DA16 | helped | 200 | set down behind the door 12993 units on: no way there on foot |
| DA01Intro | yes | 100 |  |
| DA03Start | yes | 200 |  |
| DA07intro | yes | 200 |  |
| DA08RumorPointer | yes | 20 |  |
| DA10MiscObjective | yes |  |  |
| DA11Intro | yes | 200 |  |
| DA14Start | yes | 70 |  |
| DA15Rumor | yes | 20 |  |
| Da13Intro | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |

## Holds and towns: 16 of 39

| quest | played to the end | stage | reason |
|---|---|---|---|
| MQPaarthurnax | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| BardsCollegeDrum | yes | 200 |  |
| BardsCollegeFlute | helped | 200 | set down behind the door 6247 units on: no way there on foot |
| BardsCollegeLute | helped | 200 | 0004bae2 (base 00022f54, 32 away, -3 up) never under the crosshair |
| MQ201RecoverGearMISC | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| MQ306 | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| MS01MiscObjectives | no |  | did not begin: stage 0, running: no way on, at (-174078 4701 -3432) cell 00000000 world 00016d71 |
| MS05Rumor | yes | 20 |  |
| MS05Start | yes | 10 |  |
| MS06Rumor | yes | 20 |  |
| MS07Rumor | yes | 20 |  |
| MS10MiscObjPointer | no |  | did not begin: stage 0, not running: no way on, at (1400 -898 274) cell 000240b7 world 0000003c |
| MS13Intro | yes | 10 |  |
| T01DegaineFavor | yes | 200 |  |
| T01Intro | yes | 20 |  |
| T03Intro | yes | 20 |  |
| MS06Start | helped | 250 | set down behind the door 7036 units on: no way there on foot |
| T01 | yes | 200 |  |
| T03 | no | 40 | stage 40, running: 2400 s without a new stage, at (20561 -7304 -3650) cell 00000000 world 0001a26f; open objective: 40 "Retrieve Eldergleam sap" |
| t02 | yes | 200 |  |
| BardsCollegePoeticEdda | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| MS01 | helped | 95 | set down behind the door 400 units on: no way there on foot |
| MS02 | yes | 250 |  |
| MS03 | no | 300 | stopped at stage 300 without being completed |
| MS04 | yes | 1000 |  |
| MS05 | helped | 300 | set down behind the door 9029 units on: no way there on foot |
| MS06 | no |  | did not begin: stage 0, not running: no way on, at (-1583 -1124 -330) cell 000ac5d2 world 0000003c |
| MS07 | helped | 250 | set down behind the door 568 units on: no way there on foot |
| MS08 | no | 175 | stage 175, running: 2400 s without a new stage, at (22831 -7663 -3504) cell 00000000 world 0001a26f; open objective: 100 "Kill Kematu"; 175 "Lead Saadia to the Whiterun Stables" |
| MS09 | helped | 200 | set down behind the door 3903 units on: no way there on foot |
| MS10 | yes |  |  |
| MS11 | no |  | did not begin: stage 0, not running: no way on, at (134331 37473 -12214) cell 00000000 world 0001691d |
| MS11b | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| MS12 | yes | 100 |  |
| MS12b | no |  | did not begin: stage 0, not running: no way on, at (1499 -5060 64) cell 0001678c world 0001691d |
| MS13 | yes | 100 |  |
| MS14 | no | 40 | stage 40, running: 2400 s without a new stage, at (-39043 63948 -13905) cell 00000000 world 0000003c; open objective: 40 "Find Helgi after dark" |
| NN01 | no | 20 | stage 20, running: no way on, at (112095 -71703 11512) cell 00000000 world 0000003c; open objective: 10 "Collect Crimson Nirnroot in Blackreach  (0/30)" |
| VC01 | no |  | did not begin: stage 0, running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |

## Dungeons: 12 of 25

| quest | played to the end | stage | reason |
|---|---|---|---|
| dunAngarvundeQST | helped | 255 | set down behind the door 380 units on: no way there on foot |
| dunAnsilvundQST | helped | 100 | set down behind the door 103 units on: no way there on foot |
| dunBlindCliffQST | yes | 100 |  |
| dunFrostflowAbyssQST | helped | 100 | set down 109621 units on: no way there on foot |
| dunFrostmereToggleQST | no |  | did not begin: stage 0, not running: no way on, at (4494 121 -1972) cell 00000000 world 000c97eb |
| dunMistwatchQST | yes | 100 |  |
| dunMossMotherQST | no | 10 |  |
| dunNilheimQST | yes | 100 |  |
| dunRagnvaldQST | yes | 20 |  |
| dunRebelsCairnQST | yes | 30 |  |
| dunRobbersGorgeQST | cut | 50 | nothing in the game's data sets another stage of it |
| dunSleepingTreeCampQST | yes | 3 |  |
| dunSouthfringeQST | yes | 100 |  |
| dunBleakFallsBarrowQST | no | 91 | stage 91, running: 2400 s without a new stage, at (-12999 -47736 4194) cell 00000000 world 0000003c |
| dunForelhostQST | no | 15 | stage 15, running: 2400 s without a new stage, at (1945 9135 1162) cell 00022f52 world 0000003c; open objective: 10 "(Optional) Find Skorm Snow-Strider's journal"; 50 "Obtain Rahgot's mask" |
| dunGauldursonQST | no | 100 |  |
| dunHighGateRuinsQST | no | 150 | stopped at stage 150 without being completed |
| dunHillgrundsTombQST | helped | 200 | set down behind the door 7663 units on: no way there on foot |
| dunNchuandZelQst | yes | 110 |  |
| dunShipwreck04QST | cut |  | nothing in the game's data sets another stage of it |
| dunYngolBarrowQST | no | 100 | stopped at stage 100 without being completed |
| dunDarklightQST | no | 16 | stage 16, running: 2400 s without a new stage, at (2272 1934 6021) cell 0003cbcb world 0000003c; open objective: 10 "Help Illia reach the top of Darklight Tower" |
| dunFrostmereCryptQST | yes | 100 |  |
| dunHunterQST | yes | 100 |  |
| dunTrevasWatchQST | yes | 100 |  |
| dunValthumeQST | yes | 60 |  |
| dunVolunruudQST | helped | 100 | set down behind the door 372 units on: no way there on foot |

## Civil War: 13 of 19

| quest | played to the end | stage | reason |
|---|---|---|---|
| CW01A | yes | 200 |  |
| CW01B | yes | 200 |  |
| CW02A | yes | 200 |  |
| CW02B | yes | 200 |  |
| CW03 | yes | 255 |  |
| CWCampaignObj | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| CWFortSiegeCapital | no |  | did not begin: stage 0, not running: no way on, at (112 2350 -80) cell 000165a3 world 0001a26f |
| CWFortSiegeFort | yes | 300 |  |
| CWMission03 | yes | 255 |  |
| CWMission04 | helped | 255 | 0005d57d (base 000fe52e, 140 away, -76 up) never under the crosshair |
| CWMission07 | yes | 255 |  |
| CWObj | yes | 255 |  |
| CWResolution01 | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| CWResolution02 | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| CWSiegeAttackObj | cut |  | nothing in the game's data starts it |
| CWSiegeDefendObj | cut |  | nothing in the game's data starts it |
| CWSiegeObj | yes | 9999 |  |
| CW00A | yes | 20 |  |
| CW00B | yes | 20 |  |
| CW01AOutfitImperial | no |  | did not begin |
| CWMiscObj | cut |  | nothing in the game's data starts it |
| CWPostWhiterunObj | yes | 100 |  |

## Freeform and favors: 58 of 109

| quest | played to the end | stage | reason |
|---|---|---|---|
| DarkwaterCrossingDerkeethusRescueQuest | no | 20 | stage 20, running: 2400 s without a new stage, at (103434 -47465 -2088) cell 00000000 world 0002c965; open objective: 20 "Get Derkeethus out of the cave." |
| DialogueCidhnaMine | no | 30 |  |
| DialogueSolitudeGuardIntro | no | 10 | stage 10, running: no way on, at (-69449 102777 -9167) cell 00000000 world 0000003c |
| Favor001 | yes | 200 |  |
| Favor013 | yes | 15 |  |
| Favor018 | helped |  | set down 93598 units on: no way there on foot |
| Favor019 | yes | 200 |  |
| Favor104 | no | 200 | stopped at stage 200 without being completed |
| Favor109 | no | 200 | stopped at stage 200 without being completed |
| Favor110 | yes | 200 |  |
| Favor151 | helped | 15 | set down behind the door 996 units on: no way there on foot |
| Favor153 | no | 200 | stopped at stage 200 without being completed |
| Favor154 | yes | 200 |  |
| Favor157 | yes | 15 |  |
| Favor158 | no | 200 | stopped at stage 200 without being completed |
| Favor204 | yes | 15 |  |
| Favor205 | helped | 200 | set down 103967 units on: no way there on foot |
| Favor250 | no | 20 | stopped at stage 200 without being completed |
| Favor252 | no | 200 | stopped at stage 200 without being completed |
| Favor253 | no |  | stage 0, not running: no way on, at (22267 -7507 -3529) cell 00000000 world 0001a26f |
| Favor254 | no | 200 | stopped at stage 200 without being completed |
| Favor255 | no | 200 |  |
| Favor256 | no | 200 | stopped at stage 200 without being completed |
| Favor257 | no | 200 | stopped at stage 200 without being completed |
| Favor258 | yes | 20 |  |
| FavorJarlsMakeFriends | yes |  |  |
| FavorOrcsIntro | helped | 100 | set down 146204 units on: no way there on foot |
| FreeformCaravansA | yes | 200 |  |
| FreeformCidhnaMineA | no | 20 | stage 20, running: 2400 s without a new stage, at (-4889 -1642 -179) cell 00016203 world 00016d71; open objective: 20 "Get a bottle of Skooma for Grisvar" |
| FreeformDragonBridge01 | no |  | did not begin |
| FreeformDushnikhYalA | yes | 20 |  |
| FreeformFalkreathQuest01 | cut |  | the dialogue that starts it asks for IsInFriendStatewithPlayer >= 75, which never comes about |
| FreeformFalkreathQuest03 | yes | 200 |  |
| FreeformFalkreathQuest03B | yes | 200 |  |
| FreeformHeartwoodMill | yes | 200 |  |
| FreeformHighHrothgarA | no |  |  |
| FreeformIvarstead01 | helped | 200 | set down 99960 units on: no way there on foot |
| FreeformIvarstead02 | yes | 200 |  |
| FreeformIvarstead03 | no | 20 | stage 20, running: no way on, at (76499 -65540 10921) cell 00000000 world 0000003c; open objective: 10 "Gather 10 bear pelts for Temba Wide-Arms  (0/10)" |
| FreeformIvarstead04 | helped | 200 | 00019e07 (base 000136c2, 59 away, -4 up) never under the crosshair |
| FreeformKarthwastenA | yes | 100 |  |
| FreeformKolskeggrA | no | 20 | stage 20, running: no way on, at (-153950 13631 -5525) cell 00000000 world 0000003c; open objective: 20 "Tell Pavo that Kolskeggr Mine is cleared" |
| FreeformKynesgroveA | no |  | did not begin |
| FreeformMarkarthD | yes | 200 |  |
| FreeformMarkarthE | yes | 20 |  |
| FreeformMarkarthJ | yes | 20 |  |
| FreeformMarkarthL | yes | 20 |  |
| FreeformMarkarthM | yes | 20 |  |
| FreeformMarkarthN | yes | 20 |  |
| FreeformMarkarthO | helped | 20 | set down behind the door 1389 units on: no way there on foot |
| FreeformMerryfairFarm | yes | 200 |  |
| FreeformMorthalB | no |  | did not begin: stage 0, running: no way on, at (-128 257 20) cell 000138cc world 0000003c |
| FreeformOldHroldanB | helped | 100 | 00076103 (base 00022f54, 50 away, -9 up) never under the crosshair |
| FreeformRiften01 | yes | 200 |  |
| FreeformRiften02 | no | 10 | stage 10, running: 2400 s without a new stage, at (170869 -99764 10744) cell 00000000 world 0000003c |
| FreeformRiften03 | yes | 200 |  |
| FreeformRiften04 | yes | 200 |  |
| FreeformRiften05 | no | 25 | stage 25, running: no way on, at (170098 -96054 10883) cell 00000000 world 0000003c; open objective: 10 "Distribute the Warmth of Mara within Riften (1/20)" |
| FreeformRiften06 | helped | 200 | set down 196434 units on: no way there on foot |
| FreeformRiften07 | yes | 200 |  |
| FreeformRiften08 | yes | 200 |  |
| FreeformRiften09 | helped | 200 | set down behind the door 1073 units on: no way there on foot |
| FreeformRiften10 | yes | 200 |  |
| FreeformRiften11 | helped | 200 | set down 197057 units on: no way there on foot |
| FreeformRiften12 | yes | 200 |  |
| FreeformRiften13 | yes | 200 |  |
| FreeformRiften14 | yes | 200 |  |
| FreeformRiften15 | yes | 200 |  |
| FreeformRiften16 | yes | 200 |  |
| FreeformRiften17 | yes | 200 |  |
| FreeformRiften18 | yes | 200 |  |
| FreeformRiften19 | yes | 200 |  |
| FreeformRiften20 | helped | 200 | set down behind the door 212 units on: no way there on foot |
| FreeformRiften21 | helped | 200 | set down behind the door 9858 units on: no way there on foot |
| FreeformRiften22 | yes | 200 |  |
| FreeformRiftenThane | no | 20 | stage 20, running: no way on, at (-1328 623 64) cell 00016bd2 world 00016bb4; open objective: 20 "Purchase Honeyside from Riften's Steward" |
| FreeformRiverwood01 | yes | 320 |  |
| FreeformSalviusFarmA | yes | 20 |  |
| FreeformSarethiFarm | helped | 200 | 00019e11 (base 00019bfe, 58 away, -0 up) never under the crosshair |
| FreeformShipsDawnstar | yes | 200 |  |
| FreeformShipsWindhelm | yes | 200 |  |
| FreeformShorsStone01 | yes | 200 |  |
| FreeformShorsStone02 | yes | 200 |  |
| FreeformSkyHavenTempleB | no |  | did not begin: stage 0, not running: no way on, at (131526 -1632 3216) cell 00000000 world 00035699 |
| FreeformSkyHavenTempleD | no |  | did not begin: stage 0, running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| FreeformSkyhavenTempleA | no |  | did not begin: stage 0, running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| FreeformSoljundsSinkholeA | yes | 100 |  |
| FreeformStonehillsA | yes | 20 |  |
| FreeformValdDebt | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| FreeformWhiterunQuest01 | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| FreeformWhiterunQuest02 | yes | 255 |  |
| FreeformWhiterunQuest03 | yes | 255 |  |
| FreeformWhiterunQuest04 | yes | 200 |  |
| FreeformWhiterunQuest05 | yes | 255 |  |
| FreeformWindhelmA | yes | 200 |  |
| FreeformWinterholdA | no | 20 | stage 20, running: 2400 s without a new stage, at (3604 -2959 -245) cell 000151f5 world 0000003c |
| HousePurchase | yes | 10 |  |
| JailQuest | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| RelationshipMarriage | no | 15 | stage 15, running: 2400 s without a new stage, at (503 -992 717) cell 00016a08 world 00037edf |
| RelationshipMarriageFIN | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| RoriksteadFreeform | yes | 30 |  |
| SolitudeFreeform01 | helped | 200 | set down 123779 units on: no way there on foot |
| SolitudeFreeform02 | helped | 200 | set down behind the door 216 units on: no way there on foot |
| SolitudeFreeform03 | yes | 200 |  |
| SolitudeFreeform04 | yes | 200 |  |
| SolitudeFreeform06 | yes | 200 |  |
| SolitudeFreeform07 | no |  | did not begin |
| TutorialAlchemy | yes | 20 |  |
| TutorialBlacksmithing | yes | 110 |  |
| TutorialEnchanting | no | 100 | stage 100, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |

## Radiant and world events: 2 of 25

| quest | played to the end | stage | reason |
|---|---|---|---|
| BQ01 | no |  | did not begin: stage 0, not running: no way on, at (33587 -4824 -4262) cell 00000000 world 0000003c |
| BQ02 | no |  | stage 0, not running: no way on, at (33587 -4824 -4262) cell 00000000 world 0000003c |
| BQ03 | yes | 200 |  |
| BQ04 | yes | 200 |  |
| WE100ObjA | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| WE100ObjB | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| WE100ObjC | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| WE100ObjD | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| WE100ObjE | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| WE100ObjF | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| WE100ObjG | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| WE100ObjH | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| WE100ObjI | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| WE100ObjJ | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| WEDA02 | helped | 255 | 00037efc (base 0004a5ee, 139 away, 161 up) never under the crosshair |
| WIAddItem07 | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| WIAssault02 | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| WICastMagic02 | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| WICastMagic03 | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| WICastMagic04 | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| WIChangeLocation03 | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| WIChangeLocation04 | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| WIGamesHideAndSeek | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| WIGamesTag | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| WIKill04 | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |

## Hidden helpers with a journal entry: 0 of 5

| quest | played to the end | stage | reason |
|---|---|---|---|
| DialogueFollower | no |  | did not begin: stage 0, running: no way on, at (23294 -44507 -8) cell 00000000 world 0000003c |
| DialogueTutorial | cut |  | nothing in the game's data sets another stage of it |
| TG00ArrestMonitor | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| TG01ActorKillMonitor | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| TG03ActorKillMonitor | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| TG04ActorKiIllMonitor | no |  | did not begin: stage 0, not running: no way on, at (-4554 -1754 -16) cell 00016bd0 world 00016bb4 |
