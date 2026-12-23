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

**295 of 373 are played to the end**, 17 more with a hand, 61 are not; 12 are cut.

## Companions: 11 of 25

| quest | played to the end | stage | reason |
|---|---|---|---|
| C00 | yes | 150 |  |
| C01 | yes | 200 |  |
| C02 | yes | 200 |  |
| C03 | yes | 200 |  |
| C04 | yes | 200 |  |
| C05 | yes | 200 |  |
| C06 | yes | 200 |  |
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

## College of Winterhold: 26 of 31

| quest | played to the end | stage | reason |
|---|---|---|---|
| MG01 | yes | 200 |  |
| MG02 | yes | 200 |  |
| MG03 | yes | 200 |  |
| MG04 | yes | 200 |  |
| MG05 | yes | 200 |  |
| MG07 | yes | 200 |  |
| MG08 | yes | 200 |  |
| MGR21 | yes | 200 |  |
| MGR30 | yes | 200 |  |
| MGRAppJzargo01 | yes | 200 |  |
| MGRAppOnmund01 | yes | 200 |  |
| MGRArniel01 | yes | 200 |  |
| MGRArniel02 | helped | 200 | helped in a fight: 00034811 out of his reach 25 s, killed |
| MGRArniel03 | helped | 255 | helped in a fight: 000cde29 out of his reach 25 s, killed |
| MGRArniel04 | yes | 200 |  |
| MGRRogue | cut |  | nothing in the game's data starts it |
| MGRejoinQuest | yes | 200 |  |
| MGRitual01 | helped | 200 | 0009c8bc (base 0009c8c4, 175 away, -16 up) never under the crosshair |
| MGRitual02 | yes | 200 |  |
| MGRitual03 | yes | 200 |  |
| MGRitual04 | yes | 200 |  |
| mg06 | yes | 200 |  |
| MG01Pointer | yes |  |  |
| MGR01 | yes | 200 |  |
| MGR02 | yes | 200 |  |
| MGR10 | yes | 300 |  |
| MGR11 | yes | 255 |  |
| MGR12 | cut |  | nothing in the game's data starts it |
| MGR20 | no | 10 | stage 10, running: 2400 s without a new stage, at (2450 627 475) cell 00016ea1 world 0000003c; open objective: 10 "Find the copy of Cleansing of the Fane" |
| MGR20B | no |  | did not begin |
| MGRAppBrelyna01 | yes | 200 |  |
| MG03_dunFellglowKeepQST | yes | 255 |  |
| MGRitual05 | yes | 200 |  |

## Thieves Guild: 24 of 34

| quest | played to the end | stage | reason |
|---|---|---|---|
| TG00MaulHandler | yes |  |  |
| TG00MiscHandler | yes |  |  |
| TG02B | yes | 200 |  |
| TG04EECHandler | yes |  |  |
| TG04Post | yes | 200 |  |
| TGCrownMisc | helped | 200 | set down 93379 units on: no way there on foot |
| TGFenceCaravan | no |  | did not begin: stage 0, not running: no way on, at (1214 -1185 -1568) cell 0002e521 world 0000003c |
| TGLarceny | no | 75 | the run's time was up at stage 75 |
| TG03SP | yes | 200 |  |
| TG00 | yes | 200 |  |
| TG01 | yes | 200 |  |
| TG02 | yes | 200 |  |
| TG03 | yes | 200 |  |
| TG04 | yes | 200 |  |
| TG05 | yes | 200 |  |
| TG06 | yes | 200 |  |
| TG07 | yes | 200 |  |
| TG08A | yes | 200 |  |
| TG08B | yes | 200 |  |
| TG09 | yes | 200 |  |
| TGBan | no | 10 | stage 10, running: 2400 s without a new stage, at (-632 -1079 -221) cell 0005b91b world 0000003c |
| TGCrown | no | 20 | stage 20, running: 2400 s without a new stage, at (3458 594 -200) cell 000152c0 world 0000003c; open objective: 5 "Become a full member of the Thieves Guild"; 20 "Recover the Stones of Barenziah  (16/24)" |
| TGLeadership | no |  | did not begin |
| TGRBE | yes | 200 |  |
| TGRDU | yes | 200 |  |
| TGRFO | yes | 200 |  |
| TGRGF | yes | 200 |  |
| TGRHC | yes | 200 |  |
| TGRNT | yes | 200 |  |
| TGRSL | yes | 200 |  |
| TGTQ01 | no |  | did not begin: stage 0, not running: no way on, at (176837 -97520 10913) cell 00000000 world 00016bb4 |
| TGTQ02 | no |  | did not begin: stage 0, not running: no way on, at (176916 -97516 10917) cell 00000000 world 00016bb4 |
| TGTQ03 | no |  | did not begin: stage 0, not running: no way on, at (176892 -97487 10913) cell 00000000 world 00016bb4 |
| TGTQ04 | no |  | did not begin: stage 0, not running: no way on, at (176857 -97546 10920) cell 00000000 world 00016bb4 |

## Dark Brotherhood: 33 of 38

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
| DBDestroy | no |  | did not begin |
| DBEviction | yes | 200 |  |
| DBRecurringControlQuest | cut | 10 | nothing in the game's data sets another stage of it |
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
| DB01MiscObjective | no |  | did not begin: stage 0, not running: 2400 s without a new stage, at (3203 1261 7225) cell 000580a2 world 0001a26f |
| DB01Objective | yes |  |  |
| DBOlavaReadingMiscObjective | no |  | did not begin: stage 0, not running: no way on, at (1463 -1022 -870) cell 000ad5a1 world 0000003c |
| DBOlavaReadingTreasureObjective | no |  | did not begin |
| DBRecurringIntroMisc | cut |  | nothing in the game's data starts it |
| DBTortureTreasureMiscObjective1 | helped | 255 | set down behind the door 700 units on: no way there on foot |
| DBTortureTreasureMiscObjective2 | yes | 255 |  |
| DBTortureTreasureMiscObjective3 | yes | 255 |  |
| DBTortureTreasureMiscObjective4 | yes | 200 |  |

## Daedric: 20 of 24

| quest | played to the end | stage | reason |
|---|---|---|---|
| DA01 | helped | 110 | helped in a fight: fight with 000c7cab over 150 s, beaten down to 10% health |
| DA02 | no | 10 | stage 10, running: 2400 s without a new stage, at (162549 26567 -3983) cell 00000000 world 0000003c; open objective: 10 "Lead someone to become trapped by the shrine and slay them" |
| DA03 | yes | 200 |  |
| DA04 | helped | 200 | helped in a fight: fight with 000ac421 over 150 s, beaten down to 10% health |
| DA05 | yes | 200 |  |
| DA06 | yes | 200 |  |
| DA07 | yes | 100 |  |
| DA08 | yes | 60 |  |
| DA09 | yes |  |  |
| DA10 | yes |  |  |
| DA11 | yes | 100 |  |
| DA13 | yes | 100 |  |
| DA14 | yes | 200 |  |
| DA15 | yes | 200 |  |
| DA16 | helped | 200 | set down behind the door 11758 units on: no way there on foot |
| DA01Intro | yes | 100 |  |
| DA03Start | yes | 200 |  |
| DA07intro | yes |  |  |
| DA08RumorPointer | yes | 20 |  |
| DA10MiscObjective | yes |  |  |
| DA11Intro | yes | 200 |  |
| DA14Start | yes | 70 |  |
| DA15Rumor | yes | 20 |  |
| Da13Intro | yes | 100 |  |

## Holds and towns: 31 of 38

| quest | played to the end | stage | reason |
|---|---|---|---|
| MQPaarthurnax | yes | 100 |  |
| BardsCollegeDrum | yes | 200 |  |
| BardsCollegeFlute | yes | 200 |  |
| BardsCollegeLute | yes | 200 |  |
| MQ201RecoverGearMISC | yes | 100 |  |
| MQ306 | yes | 100 |  |
| MS01MiscObjectives | yes |  |  |
| MS05Rumor | yes |  |  |
| MS05Start | yes | 10 |  |
| MS06Rumor | yes |  |  |
| MS07Rumor | yes | 20 |  |
| MS10MiscObjPointer | no |  | did not begin: stage 0, not running: no way on, at (2336 -1684 64) cell 00016777 world 0000003c |
| MS13Intro | yes | 10 |  |
| T01DegaineFavor | yes | 200 |  |
| T01Intro | yes | 20 |  |
| T03Intro | yes |  |  |
| MS06Start | yes | 250 |  |
| T01 | yes | 200 |  |
| T03 | yes | 200 |  |
| t02 | yes | 200 |  |
| BardsCollegePoeticEdda | cut |  | nothing in the game's data starts it |
| MS01 | yes |  |  |
| MS02 | yes | 250 |  |
| MS03 | helped | 275 | 00097e1f (base 00097e1e, 0 away, -32 up) never under the crosshair |
| MS04 | yes | 1000 |  |
| MS05 | yes | 300 |  |
| MS06 | yes | 250 |  |
| MS07 | yes | 250 |  |
| MS08 | yes | 200 |  |
| MS09 | no | 255 | failed at stage 255 |
| MS10 | yes | 100 |  |
| MS11 | yes | 100 |  |
| MS11b | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| MS12 | yes | 100 |  |
| MS12b | no |  | did not begin: stage 0, not running: no way on, at (1487 -5055 64) cell 0001678c world 0001691d |
| MS13 | yes | 100 |  |
| MS14 | yes | 200 |  |
| NN01 | no | 20 | stage 20, running: no way on, at (112063 -71786 11515) cell 00000000 world 0000003c; open objective: 10 "Collect Crimson Nirnroot in Blackreach  (0/30)" |
| VC01 | no |  | did not begin: stage 0, running: no way on, at (-35451 65876 -13913) cell 00000000 world 0000003c |

## Dungeons: 14 of 25

| quest | played to the end | stage | reason |
|---|---|---|---|
| dunAngarvundeQST | helped | 255 | helped in a fight: 0001a0ca out of his reach 25 s, killed |
| dunAnsilvundQST | yes | 100 |  |
| dunBlindCliffQST | yes | 100 |  |
| dunFrostflowAbyssQST | helped | 100 | set down behind the door 3098 units on: no way there on foot |
| dunFrostmereToggleQST | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| dunMistwatchQST | yes | 100 |  |
| dunMossMotherQST | yes | 60 |  |
| dunNilheimQST | yes | 100 |  |
| dunRagnvaldQST | yes | 20 |  |
| dunRebelsCairnQST | yes | 30 |  |
| dunRobbersGorgeQST | cut | 50 | nothing in the game's data sets another stage of it |
| dunSleepingTreeCampQST | yes | 4 |  |
| dunSouthfringeQST | yes | 100 |  |
| dunBleakFallsBarrowQST | no | 91 | stage 91, running: 2400 s without a new stage, at (-13484 -470 1688) cell 000371dd world 0000003c |
| dunForelhostQST | no | 25 | stage 25, running: 2400 s without a new stage, at (184266 -113750 17936) cell 00000000 world 0000003c; open objective: 50 "Obtain Rahgot's mask" |
| dunGauldursonQST | no | 30 | stage 30, running: 2400 s without a new stage, at (2836 7683 182) cell 00015280 world 0000003c; open objective: 31 "Find the Gauldur Amulet Fragment in Folgunthur"; 32 "Find the Gauldur Amulet Fragment in Geirmund's Hall" |
| dunHighGateRuinsQST | no | 150 | failed at stage 150 |
| dunHillgrundsTombQST | helped | 200 | set down behind the door 1249 units on: no way there on foot |
| dunNchuandZelQst | helped | 110 | set down behind the door 2159 units on: no way there on foot |
| dunShipwreck04QST | cut |  | nothing in the game's data sets another stage of it |
| dunYngolBarrowQST | yes |  |  |
| dunDarklightQST | yes | 40 |  |
| dunFrostmereCryptQST | no | 41 | stage 41, running: 2400 s without a new stage, at (1834 768 0) cell 000abd31 world 0000003c; open objective: 2 "Follow Kyr and Ra'jirr into the tunnels"; 3 "Find the stolen sword" |
| dunHunterQST | yes | 100 |  |
| dunTrevasWatchQST | yes | 100 |  |
| dunValthumeQST | helped | 60 | set down behind the door 2047 units on: no way there on foot |
| dunVolunruudQST | yes | 100 |  |

## Civil War: 15 of 22

| quest | played to the end | stage | reason |
|---|---|---|---|
| CW01A | yes | 200 |  |
| CW01B | yes | 200 |  |
| CW02A | yes | 200 |  |
| CW02B | yes | 200 |  |
| CW03 | yes | 255 |  |
| CWCampaignObj | no |  | not played yet |
| CWFortSiegeCapital | no |  | not played yet |
| CWFortSiegeFort | yes | 300 |  |
| CWMission03 | yes | 255 |  |
| CWMission04 | yes | 255 |  |
| CWMission07 | yes | 255 |  |
| CWObj | yes | 255 |  |
| CWResolution01 | no |  | not played yet |
| CWResolution02 | no |  | not played yet |
| CWSiegeAttackObj | no |  | not played yet |
| CWSiegeDefendObj | no |  | not played yet |
| CWSiegeObj | yes | 9999 |  |
| CW00A | yes | 20 |  |
| CW00B | yes | 20 |  |
| CW01AOutfitImperial | yes | 255 |  |
| CWMiscObj | no |  | not played yet |
| CWPostWhiterunObj | yes | 100 |  |

## Freeform and favors: 97 of 107

| quest | played to the end | stage | reason |
|---|---|---|---|
| DarkwaterCrossingDerkeethusRescueQuest | yes | 200 |  |
| DialogueCidhnaMine | yes | 45 |  |
| DialogueSolitudeGuardIntro | yes |  |  |
| Favor001 | yes | 10 |  |
| Favor013 | yes | 15 |  |
| Favor018 | yes | 15 |  |
| Favor019 | yes | 200 |  |
| Favor104 | yes | 15 |  |
| Favor109 | yes | 15 |  |
| Favor110 | yes | 200 |  |
| Favor151 | yes | 15 |  |
| Favor153 | yes | 15 |  |
| Favor154 | yes | 200 |  |
| Favor157 | yes | 15 |  |
| Favor158 | yes | 15 |  |
| Favor204 | yes | 15 |  |
| Favor205 | yes | 200 |  |
| Favor250 | yes | 20 |  |
| Favor252 | yes | 20 |  |
| Favor253 | no |  | stage 0, not running: no way on, at (22243 -44483 -138) cell 00000000 world 0000003c |
| Favor254 | no | 200 | the run's time was up at stage 200 |
| Favor255 | yes | 20 |  |
| Favor256 | yes | 20 |  |
| Favor257 | yes | 20 |  |
| Favor258 | yes | 20 |  |
| FavorJarlsMakeFriends | yes |  |  |
| FavorOrcsIntro | yes | 100 |  |
| FreeformCaravansA | yes | 200 |  |
| FreeformCidhnaMineA | yes |  |  |
| FreeformDragonBridge01 | yes | 20 |  |
| FreeformDushnikhYalA | yes | 20 |  |
| FreeformFalkreathQuest01 | cut |  | the dialogue that starts it asks for IsInFriendStatewithPlayer >= 75, which never comes about |
| FreeformFalkreathQuest03 | yes | 200 |  |
| FreeformFalkreathQuest03B | yes | 200 |  |
| FreeformHeartwoodMill | yes | 200 |  |
| FreeformHighHrothgarA | helped | 20 | set down behind the door 12418 units on: no way there on foot |
| FreeformIvarstead01 | helped | 200 | set down behind the door 423 units on: no way there on foot |
| FreeformIvarstead02 | yes | 200 |  |
| FreeformIvarstead03 | no | 20 | stage 20, running: no way on, at (76499 -65540 10921) cell 00000000 world 0000003c; open objective: 10 "Gather 10 bear pelts for Temba Wide-Arms  (0/10)" |
| FreeformIvarstead04 | yes | 200 |  |
| FreeformKarthwastenA | yes | 100 |  |
| FreeformKolskeggrA | yes | 100 |  |
| FreeformKynesgroveA | yes | 200 |  |
| FreeformMarkarthD | yes | 200 |  |
| FreeformMarkarthE | yes | 20 |  |
| FreeformMarkarthJ | yes | 20 |  |
| FreeformMarkarthL | yes | 20 |  |
| FreeformMarkarthM | yes | 20 |  |
| FreeformMarkarthN | yes | 20 |  |
| FreeformMarkarthO | yes | 20 |  |
| FreeformMerryfairFarm | yes | 200 |  |
| FreeformMorthalB | yes | 20 |  |
| FreeformOldHroldanB | no | 10 | stage 10, running: 2400 s without a new stage, at (2227 1152 660) cell 000151fa world 0000003c |
| FreeformRiften01 | yes | 200 |  |
| FreeformRiften02 | yes | 200 |  |
| FreeformRiften03 | yes | 200 |  |
| FreeformRiften04 | yes | 200 |  |
| FreeformRiften05 | yes | 200 |  |
| FreeformRiften06 | yes | 200 |  |
| FreeformRiften07 | yes | 200 |  |
| FreeformRiften08 | yes | 200 |  |
| FreeformRiften09 | yes | 200 |  |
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
| FreeformRiften20 | yes | 200 |  |
| FreeformRiften21 | yes | 200 |  |
| FreeformRiften22 | yes | 200 |  |
| FreeformRiftenThane | yes | 200 |  |
| FreeformRiverwood01 | yes | 320 |  |
| FreeformSalviusFarmA | yes | 20 |  |
| FreeformSarethiFarm | yes | 200 |  |
| FreeformShipsDawnstar | yes | 200 |  |
| FreeformShipsWindhelm | yes | 200 |  |
| FreeformShorsStone01 | yes | 200 |  |
| FreeformShorsStone02 | yes | 200 |  |
| FreeformSkyHavenTempleB | yes | 100 |  |
| FreeformSkyHavenTempleD | yes | 100 |  |
| FreeformSkyhavenTempleA | yes | 50 |  |
| FreeformSoljundsSinkholeA | no | 10 | stage 10, running: 2400 s without a new stage, at (2128 3491 11) cell 000151f3 world 0000003c; open objective: 10 "Clear Soljund's Sinkhole of Draugr" |
| FreeformStonehillsA | yes | 20 |  |
| FreeformValdDebt | no |  | did not begin: stage 0, not running: no way on, at (976 -528 -1568) cell 0002e521 world 0000003c |
| FreeformWhiterunQuest01 | yes | 255 |  |
| FreeformWhiterunQuest02 | yes | 255 |  |
| FreeformWhiterunQuest03 | yes | 255 |  |
| FreeformWhiterunQuest04 | yes | 200 |  |
| FreeformWhiterunQuest05 | yes | 255 |  |
| FreeformWindhelmA | yes | 200 |  |
| FreeformWinterholdA | cut | 20 | Birna's jar, which its last stage asks for, lies only in the developers' own container |
| HousePurchase | yes |  |  |
| JailQuest | yes |  |  |
| RelationshipMarriage | no | 15 | stage 15, running: 2400 s without a new stage, at (-341 -1276 23) cell 00016a0e world 00037edf |
| RelationshipMarriageFIN | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| RoriksteadFreeform | yes | 30 |  |
| SolitudeFreeform01 | yes | 200 |  |
| SolitudeFreeform02 | yes | 200 |  |
| SolitudeFreeform03 | yes | 200 |  |
| SolitudeFreeform04 | yes | 200 |  |
| SolitudeFreeform06 | yes | 200 |  |
| SolitudeFreeform07 | yes | 200 |  |
| TutorialAlchemy | yes | 20 |  |
| TutorialBlacksmithing | yes |  |  |
| TutorialEnchanting | cut | 100 | nothing in the game's data starts it |

## Radiant and world events: 23 of 25

| quest | played to the end | stage | reason |
|---|---|---|---|
| BQ01 | no |  | did not begin: stage 0, not running: no way on, at (33933 -4932 -4285) cell 00000000 world 0000003c |
| BQ02 | no |  | did not begin: stage 0, not running: no way on, at (33933 -4932 -4285) cell 00000000 world 0000003c |
| BQ03 | yes | 200 |  |
| BQ04 | yes | 200 |  |
| WE100ObjA | yes | 255 |  |
| WE100ObjB | yes | 255 |  |
| WE100ObjC | yes | 255 |  |
| WE100ObjD | yes | 255 |  |
| WE100ObjE | yes | 255 |  |
| WE100ObjF | yes | 255 |  |
| WE100ObjG | yes | 255 |  |
| WE100ObjH | yes | 255 |  |
| WE100ObjI | yes | 255 |  |
| WE100ObjJ | yes | 255 |  |
| WEDA02 | yes |  |  |
| WIAddItem07 | yes | 100 |  |
| WIAssault02 | yes | 100 |  |
| WICastMagic02 | yes | 255 |  |
| WICastMagic03 | yes | 255 |  |
| WICastMagic04 | yes |  |  |
| WIChangeLocation03 | yes | 255 |  |
| WIChangeLocation04 | yes | 255 |  |
| WIGamesHideAndSeek | yes | 255 |  |
| WIGamesTag | yes | 255 |  |
| WIKill04 | yes |  |  |

## Hidden helpers with a journal entry: 1 of 4

| quest | played to the end | stage | reason |
|---|---|---|---|
| DialogueFollower | cut |  | "... is waiting for you" is never shown: its script only ever takes the objective down (FollowerFollow), nothing puts it up |
| DialogueTutorial | cut |  | nothing in the game's data sets another stage of it |
| TG00ArrestMonitor | yes | 10 |  |
| TG01ActorKillMonitor | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| TG03ActorKillMonitor | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| TG04ActorKiIllMonitor | no |  | did not begin: stage 0, not running: no way on, at (-4606 -1776 -16) cell 00016bd0 world 00016bb4 |
