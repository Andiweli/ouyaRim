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

**247 of 378 are played to the end**, 14 more with a hand, 117 are not; 7 are cut.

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

## College of Winterhold: 22 of 31

| quest | played to the end | stage | reason |
|---|---|---|---|
| MG01 | yes | 200 |  |
| MG02 | yes | 200 |  |
| MG03 | yes | 200 |  |
| MG04 | yes | 200 |  |
| MG05 | yes | 200 |  |
| MG07 | yes | 200 |  |
| MG08 | yes | 200 | set on along his way 1 time |
| MGR21 | no |  | did not begin: stage 0, running: 2400 s without a new stage, at (116452 111780 -7727) cell 00000000 world 0000003c |
| MGR30 | yes | 200 |  |
| MGRAppJzargo01 | yes | 200 |  |
| MGRAppOnmund01 | yes | 200 |  |
| MGRArniel01 | yes | 200 |  |
| MGRArniel02 | helped | 200 | set down behind the door 3222 units on: no way there on foot |
| MGRArniel03 | no |  | did not begin |
| MGRArniel04 | no |  | did not begin |
| MGRRogue | cut |  | nothing in the game's data starts it |
| MGRejoinQuest | yes | 200 |  |
| MGRitual01 | helped | 200 | 0009c8bc (base 0009c8c4, 176 away, -16 up) never under the crosshair |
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
| MGR20 | no | 10 | stage 10, running: 2400 s without a new stage, at (2332 1308 474) cell 00016ea1 world 0000003c; open objective: 10 "Find the copy of Cleansing of the Fane" |
| MGR20B | no |  | did not begin |
| MGRAppBrelyna01 | yes | 200 |  |
| MG03_dunFellglowKeepQST | no | 255 | stage 255, not running: no way on, at (46 -2525 -47) cell 0001380e world 0000003c |
| MGRitual05 | helped | 200 | set down behind the door 2809 units on: no way there on foot |

## Thieves Guild: 24 of 34

| quest | played to the end | stage | reason |
|---|---|---|---|
| TG00MaulHandler | yes |  |  |
| TG00MiscHandler | yes |  |  |
| TG02B | yes | 200 |  |
| TG04EECHandler | yes |  |  |
| TG04Post | yes | 200 |  |
| TGCrownMisc | helped | 200 | set down 93378 units on: no way there on foot |
| TGFenceCaravan | no |  | did not begin |
| TGLarceny | no | 45 | stage 45, running: 2400 s without a new stage, at (-1987 -2673 6432) cell 00016df2 world 00016d71 |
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
| TGBan | no | 10 | stage 10, running: 2400 s without a new stage, at (1174 -1233 -1525) cell 0002e521 world 0000003c |
| TGCrown | no | 20 | stage 20, running: 2400 s without a new stage, at (173396 -100216 11496) cell 00000000 world 00016bb4; open objective: 5 "Become a full member of the Thieves Guild"; 20 "Recover the Stones of Barenziah  (15/24)" |
| TGLeadership | no |  | did not begin |
| TGRBE | yes | 200 |  |
| TGRDU | yes | 200 |  |
| TGRFO | yes | 200 |  |
| TGRGF | yes | 200 |  |
| TGRHC | yes | 200 |  |
| TGRNT | yes | 200 |  |
| TGRSL | yes | 200 |  |
| TGTQ01 | no |  | did not begin: stage 0, not running: no way on, at (176858 -97581 10920) cell 00000000 world 00016bb4 |
| TGTQ02 | no |  | did not begin: stage 0, not running: no way on, at (176858 -97581 10920) cell 00000000 world 00016bb4 |
| TGTQ03 | no |  | did not begin: stage 0, not running: no way on, at (176860 -97581 10920) cell 00000000 world 00016bb4 |
| TGTQ04 | no |  | did not begin: stage 0, not running: no way on, at (176904 -97497 10913) cell 00000000 world 00016bb4 |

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
| DB01MiscObjective | no |  | did not begin |
| DB01Objective | yes |  |  |
| DBOlavaReadingMiscObjective | no |  | did not begin: stage 0, not running: no way on, at (1463 -1022 -870) cell 000ad5a1 world 0000003c |
| DBOlavaReadingTreasureObjective | no |  | did not begin |
| DBRecurringIntroMisc | cut |  | nothing in the game's data starts it |
| DBTortureTreasureMiscObjective1 | helped | 255 | set down behind the door 180 units on: no way there on foot |
| DBTortureTreasureMiscObjective2 | yes | 255 |  |
| DBTortureTreasureMiscObjective3 | yes | 255 |  |
| DBTortureTreasureMiscObjective4 | yes | 200 |  |

## Daedric: 17 of 24

| quest | played to the end | stage | reason |
|---|---|---|---|
| DA01 | no | 30 | stage 30, running: 2400 s without a new stage, at (-1943 4662 -224) cell 00015258 world 0000003c; open objective: 30 "Find Azura's Star" |
| DA02 | no | 10 | stage 10, running: 2400 s without a new stage, at (163591 26199 -3447) cell 00000000 world 0000003c; open objective: 10 "Lead someone to become trapped by the shrine and slay them" |
| DA03 | yes | 200 |  |
| DA04 | helped | 200 | set down behind the door 1084 units on: no way there on foot |
| DA05 | yes | 200 |  |
| DA06 | helped | 200 | carried to 00019e1b, where a scene waits for him |
| DA07 | yes | 100 |  |
| DA08 | yes | 60 |  |
| DA09 | yes |  |  |
| DA10 | yes |  |  |
| DA11 | yes | 100 |  |
| DA13 | yes | 100 |  |
| DA14 | helped | 200 | set down behind the door 2157 units on: no way there on foot |
| DA15 | no | 100 | stage 100, running: 2400 s without a new stage, at (7244 6336 1068) cell 00000000 world 00034240; open objective: 100 "Use the Wabbajack to escape from Pelagius's Mind" |
| DA16 | helped | 200 | set down behind the door 12166 units on: no way there on foot |
| DA01Intro | yes | 100 |  |
| DA03Start | yes | 200 |  |
| DA07intro | yes |  |  |
| DA08RumorPointer | yes | 20 |  |
| DA10MiscObjective | yes |  |  |
| DA11Intro | yes | 200 |  |
| DA14Start | yes | 70 |  |
| DA15Rumor | yes | 20 |  |
| Da13Intro | yes | 100 |  |

## Holds and towns: 27 of 38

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
| MS10MiscObjPointer | no |  | did not begin: stage 0, not running: no way on, at (2021 -1751 64) cell 00016777 world 0000003c |
| MS13Intro | yes | 10 |  |
| T01DegaineFavor | yes | 200 |  |
| T01Intro | no | 10 | stopped at stage 10 without being completed |
| T03Intro | yes |  |  |
| MS06Start | yes | 250 |  |
| T01 | helped | 200 | carried to 00019902, who waits to greet him |
| T03 | yes | 200 |  |
| t02 | yes | 200 |  |
| BardsCollegePoeticEdda | cut |  | nothing in the game's data starts it |
| MS01 | no | 35 | stage 35, running: 2400 s without a new stage, at (-174538 4971 -3306) cell 00000000 world 00016d71; open objective: 20 "Find evidence about Margret"; 25 "Find evidence about Weylin" |
| MS02 | no |  | did not begin |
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
| MS12b | no |  | did not begin: stage 0, not running: no way on, at (1437 -5115 64) cell 0001678c world 0001691d |
| MS13 | yes | 100 |  |
| MS14 | yes | 200 |  |
| NN01 | no | 20 | stage 20, running: no way on, at (112017 -71820 11514) cell 00000000 world 0000003c; open objective: 10 "Collect Crimson Nirnroot in Blackreach  (0/30)" |
| VC01 | no |  | did not begin: stage 0, running: no way on, at (-35451 65876 -13913) cell 00000000 world 0000003c |

## Dungeons: 1 of 27

| quest | played to the end | stage | reason |
|---|---|---|---|
| dunAngarvundeQST | helped | 255 | set down behind the door 5652 units on: no way there on foot |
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
| dunHillgrundsTombQST | helped |  | set down behind the door 1943 units on: no way there on foot |
| dunNchuandZelQst | no |  | not played yet |
| dunShipwreck04QST | no |  | not played yet |
| dunYngolBarrowQST | yes |  |  |
| dunDarklightQST | no |  | not played yet |
| dunFrostmereCryptQST | no |  | not played yet |
| dunHunterQST | no |  | not played yet |
| dunTrevasWatchQST | no |  | not played yet |
| dunValthumeQST | no |  | not played yet |
| dunVolunruudQST | no |  | not played yet |

## Civil War: 14 of 22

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
| CW01AOutfitImperial | no |  | not played yet |
| CWMiscObj | no |  | not played yet |
| CWPostWhiterunObj | yes | 100 |  |

## Freeform and favors: 85 of 108

| quest | played to the end | stage | reason |
|---|---|---|---|
| DarkwaterCrossingDerkeethusRescueQuest | no |  | not played yet |
| DialogueCidhnaMine | no |  | not played yet |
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
| Favor253 | no |  | not played yet |
| Favor254 | no |  | not played yet |
| Favor255 | yes | 20 |  |
| Favor256 | yes | 20 |  |
| Favor257 | yes | 20 |  |
| Favor258 | yes | 20 |  |
| FavorJarlsMakeFriends | yes |  |  |
| FavorOrcsIntro | no |  | not played yet |
| FreeformCaravansA | no |  | not played yet |
| FreeformCidhnaMineA | no |  | not played yet |
| FreeformDragonBridge01 | yes | 20 |  |
| FreeformDushnikhYalA | no |  | not played yet |
| FreeformFalkreathQuest01 | cut |  | the dialogue that starts it asks for IsInFriendStatewithPlayer >= 75, which never comes about |
| FreeformFalkreathQuest03 | yes | 200 |  |
| FreeformFalkreathQuest03B | yes | 200 |  |
| FreeformHeartwoodMill | yes | 200 |  |
| FreeformHighHrothgarA | no |  | not played yet |
| FreeformIvarstead01 | no |  | not played yet |
| FreeformIvarstead02 | yes | 200 |  |
| FreeformIvarstead03 | no |  | not played yet |
| FreeformIvarstead04 | no |  | not played yet |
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
| FreeformMerryfairFarm | no |  | not played yet |
| FreeformMorthalB | yes | 20 |  |
| FreeformOldHroldanB | no |  | not played yet |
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
| FreeformSarethiFarm | no |  | not played yet |
| FreeformShipsDawnstar | yes | 200 |  |
| FreeformShipsWindhelm | yes | 200 |  |
| FreeformShorsStone01 | no |  | not played yet |
| FreeformShorsStone02 | no |  | not played yet |
| FreeformSkyHavenTempleB | yes | 100 |  |
| FreeformSkyHavenTempleD | yes | 100 |  |
| FreeformSkyhavenTempleA | yes | 50 |  |
| FreeformSoljundsSinkholeA | no |  | not played yet |
| FreeformStonehillsA | yes | 20 |  |
| FreeformValdDebt | no |  | not played yet |
| FreeformWhiterunQuest01 | yes | 255 |  |
| FreeformWhiterunQuest02 | yes | 255 |  |
| FreeformWhiterunQuest03 | yes | 255 |  |
| FreeformWhiterunQuest04 | yes | 200 |  |
| FreeformWhiterunQuest05 | yes | 255 |  |
| FreeformWindhelmA | yes | 200 |  |
| FreeformWinterholdA | cut | 20 | Birna's jar, which its last stage asks for, lies only in the developers' own container |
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

## Radiant and world events: 13 of 25

| quest | played to the end | stage | reason |
|---|---|---|---|
| BQ01 | no |  | not played yet |
| BQ02 | no |  | not played yet |
| BQ03 | no |  | not played yet |
| BQ04 | no |  | not played yet |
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
| WIAddItem07 | no |  | not played yet |
| WIAssault02 | no |  | not played yet |
| WICastMagic02 | no |  | not played yet |
| WICastMagic03 | no |  | not played yet |
| WICastMagic04 | yes |  |  |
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
