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

**216 of 381 are played to the end**, 28 more with a hand, 137 are not; 4 are cut.

## Companions: 12 of 25

| quest | played to the end | stage | reason |
|---|---|---|---|
| C00 | yes | 150 |  |
| C01 | yes | 200 |  |
| C02 | yes | 200 |  |
| C03 | yes | 200 |  |
| C04 | helped | 200 | set down behind the door 2012 units on: no way there on foot |
| C05 | yes | 200 |  |
| C06 | yes | 200 |  |
| CR01 | yes |  |  |
| CR02 | yes |  |  |
| CR03 | no |  | not played yet |
| CR04 | yes |  |  |
| CR05 | helped |  | set down behind the door 472 units on: no way there on foot |
| CR06 | no |  | not played yet |
| CR07 | yes |  |  |
| CR08 | no |  | not played yet |
| CR09 | helped |  | set down 220286 units on: no way there on foot |
| CR10 | helped |  | 00043a7a (base 00026858, 168 away, 175 up) never under the crosshair |
| CR11 | yes |  |  |
| CR12 | no |  | not played yet |
| CR13 | no |  | not played yet |
| CR14 | no |  | not played yet |
| DA02KillObj | no |  | not played yet |
| CompanionsMiscObjective | yes |  |  |
| CompanionsRadiantMiscObjective | no |  | not played yet |
| C00VilkasTrainingQuest | no |  | not played yet |

## College of Winterhold: 8 of 33

| quest | played to the end | stage | reason |
|---|---|---|---|
| MG01 | yes | 200 |  |
| MG02 | yes | 200 | set on along his way 2 times |
| MG03 | yes | 200 |  |
| MG04 | yes | 200 |  |
| MG05 | yes | 200 |  |
| MG07 | helped | 200 | set down behind the door 12274 units on: no way there on foot |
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
| mg06 | yes | 200 |  |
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

## Thieves Guild: 12 of 34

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
| TG05 | yes | 200 | set on along his way 1 time |
| TG06 | yes | 200 |  |
| TG07 | helped | 200 | set down behind the door 444 units on: no way there on foot |
| TG08A | yes | 200 |  |
| TG08B | helped | 200 | set down behind the door 868 units on: no way there on foot |
| TG09 | helped | 200 | taken to the spot 0001a3b7, 75 away: no way there on foot |
| TGBan | no |  | not played yet |
| TGCrown | no |  | not played yet |
| TGLeadership | no |  | not played yet |
| TGRBE | no |  | not played yet |
| TGRDU | no |  | not played yet |
| TGRFO | no |  | not played yet |
| TGRGF | no |  | not played yet |
| TGRHC | no |  | not played yet |
| TGRNT | yes | 200 |  |
| TGRSL | no |  | not played yet |
| TGTQ01 | no |  | not played yet |
| TGTQ02 | no |  | not played yet |
| TGTQ03 | no |  | not played yet |
| TGTQ04 | no |  | not played yet |

## Dark Brotherhood: 26 of 40

| quest | played to the end | stage | reason |
|---|---|---|---|
| DB01 | yes | 255 |  |
| DB01Misc | yes | 200 |  |
| DB02 | helped | 200 | set down behind the door 158 units on: no way there on foot |
| DB02a | yes | 255 |  |
| DB03 | yes | 255 |  |
| DB04 | yes | 255 |  |
| DB04a | yes | 200 |  |
| DB05 | yes | 255 |  |
| DB06 | yes | 255 |  |
| DB07 | yes | 255 | set on along his way 1 time |
| DB08 | yes | 255 |  |
| DB09 | helped | 255 | set down behind the door 406 units on: no way there on foot |
| DB10 | yes | 255 | set on along his way 1 time |
| DB11 | yes | 200 |  |
| DBDestroy | no |  | did not begin |
| DBEviction | yes |  |  |
| DBRecurringControlQuest | no |  | not played yet |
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
| DBrecurring | no |  | not played yet |
| DarkBrotherhoodSanctuaryRepair | no |  | not played yet |
| DB01MiscObjective | no |  | did not begin: stage 0, not running: 2400 s without a new stage, at (3323 769 7217) cell 000580a2 world 0001a26f |
| DB01Objective | yes |  |  |
| DBOlavaReadingMiscObjective | no |  | not played yet |
| DBOlavaReadingTreasureObjective | no |  | not played yet |
| DBRecurringIntroMisc | no |  | not played yet |
| DBTortureTreasureMiscObjective1 | no |  | not played yet |
| DBTortureTreasureMiscObjective2 | no |  | not played yet |
| DBTortureTreasureMiscObjective3 | no |  | not played yet |
| DBTortureTreasureMiscObjective4 | no |  | not played yet |

## Daedric: 20 of 24

| quest | played to the end | stage | reason |
|---|---|---|---|
| DA01 | helped | 110 | set down behind the door 4013 units on: no way there on foot |
| DA02 | no | 10 | stage 10, running: 2400 s without a new stage, at (163939 25534 -3585) cell 00000000 world 0000003c; open objective: 10 "Lead someone to become trapped by the shrine and slay them" |
| DA03 | yes | 200 |  |
| DA04 | yes | 200 | set on along his way 5 times |
| DA05 | yes | 200 |  |
| DA06 | no | 255 | failed at stage 255 |
| DA07 | yes | 100 |  |
| DA08 | yes | 60 |  |
| DA09 | yes |  |  |
| DA10 | yes |  |  |
| DA11 | yes | 100 |  |
| DA13 | yes | 100 |  |
| DA14 | yes | 200 |  |
| DA15 | yes | 200 |  |
| DA16 | helped | 200 | set down behind the door 515 units on: no way there on foot |
| DA01Intro | yes | 100 |  |
| DA03Start | yes | 200 |  |
| DA07intro | yes |  |  |
| DA08RumorPointer | yes | 20 |  |
| DA10MiscObjective | yes |  |  |
| DA11Intro | yes | 200 |  |
| DA14Start | yes | 70 |  |
| DA15Rumor | yes | 20 |  |
| Da13Intro | yes | 100 |  |

## Holds and towns: 26 of 38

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
| MS10MiscObjPointer | yes |  |  |
| MS13Intro | yes | 10 |  |
| T01DegaineFavor | yes | 200 |  |
| T01Intro | yes | 20 |  |
| T03Intro | yes | 20 |  |
| MS06Start | yes | 250 |  |
| T01 | yes | 200 |  |
| T03 | helped | 200 | set down behind the door 382 units on: no way there on foot |
| t02 | yes | 200 |  |
| BardsCollegePoeticEdda | cut |  | nothing in the game's data starts it |
| MS01 | no | 35 | stage 35, running: 2400 s without a new stage, at (-174566 4935 -3306) cell 00000000 world 00016d71; open objective: 20 "Find evidence about Margret"; 25 "Find evidence about Weylin" |
| MS02 | no |  | did not begin |
| MS03 | helped | 275 | 00097e1f (base 00097e1e, 0 away, -32 up) never under the crosshair |
| MS04 | yes | 1000 |  |
| MS05 | no | 75 | stage 75, running: 2400 s without a new stage, at (-531 319 -1136) cell 0001529d world 0000003c; open objective: 75 "Find King Olaf's Verse" |
| MS06 | no | 100 | stage 100, running: 2400 s without a new stage, at (-2309 -338 -226) cell 000261c6 world 00037edf; open objective: 100 "Defeat Potema" |
| MS07 | helped | 250 | set down 115010 units on: no way there on foot |
| MS08 | yes | 200 |  |
| MS09 | yes | 200 |  |
| MS10 | yes | 100 |  |
| MS11 | yes | 100 |  |
| MS11b | no |  | did not begin: stage 0, not running: no way on, at (25573 -3984 -2982) cell 00000000 world 0001a26f |
| MS12 | yes | 100 |  |
| MS12b | no |  | did not begin: stage 0, not running: no way on, at (1638 -5138 109) cell 0001678c world 0001691d |
| MS13 | helped | 100 | set down behind the door 231 units on: no way there on foot |
| MS14 | yes | 200 |  |
| NN01 | no | 20 | stage 20, running: no way on, at (111978 -71937 11519) cell 00000000 world 0000003c; open objective: 10 "Collect Crimson Nirnroot in Blackreach  (0/30)" |
| VC01 | no |  | did not begin: stage 0, running: no way on, at (-35451 65876 -13913) cell 00000000 world 0000003c |

## Dungeons: 13 of 26

| quest | played to the end | stage | reason |
|---|---|---|---|
| dunAngarvundeQST | helped | 255 | set down behind the door 530 units on: no way there on foot |
| dunAnsilvundQST | yes | 100 |  |
| dunBlindCliffQST | yes | 100 |  |
| dunFrostflowAbyssQST | helped | 100 | set down behind the door 3036 units on: no way there on foot |
| dunFrostmereToggleQST | yes | 20 | set on along his way 1 time |
| dunMistwatchQST | yes | 100 |  |
| dunMossMotherQST | yes | 60 |  |
| dunNilheimQST | yes | 100 |  |
| dunRagnvaldQST | helped | 20 | set down behind the door 71 units on: no way there on foot |
| dunRebelsCairnQST | yes | 30 |  |
| dunRobbersGorgeQST | cut | 50 | nothing in the game's data sets another stage of it |
| dunSleepingTreeCampQST | yes | 4 |  |
| dunSouthfringeQST | yes | 100 |  |
| dunBleakFallsBarrowQST | no |  | not played yet |
| dunForelhostQST | yes | 200 | set on along his way 2 times |
| dunGauldursonQST | helped | 255 | 000ececc (base 000ab6ff, 138 away, 95 up) never under the crosshair |
| dunHighGateRuinsQST | no |  | not played yet |
| dunHillgrundsTombQST | yes |  | set on along his way 1 time |
| dunNchuandZelQst | no |  | not played yet |
| dunShipwreck04QST | no |  | not played yet |
| dunYngolBarrowQST | no |  | not played yet |
| dunDarklightQST | yes | 40 |  |
| dunFrostmereCryptQST | yes |  |  |
| dunHunterQST | no |  | not played yet |
| dunTrevasWatchQST | no |  | not played yet |
| dunValthumeQST | no |  | not played yet |
| dunVolunruudQST | helped | 100 | taken to the spot 0008af30, 175 away: no way there on foot |

## Civil War: 14 of 22

| quest | played to the end | stage | reason |
|---|---|---|---|
| CW01A | yes | 200 |  |
| CW01B | yes | 200 |  |
| CW02A | yes | 200 | set on along his way 1 time |
| CW02B | yes | 200 | set on along his way 1 time |
| CW03 | yes | 255 |  |
| CWCampaignObj | no |  | not played yet |
| CWFortSiegeCapital | no |  | not played yet |
| CWFortSiegeFort | yes | 9999 |  |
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

## Freeform and favors: 80 of 108

| quest | played to the end | stage | reason |
|---|---|---|---|
| DarkwaterCrossingDerkeethusRescueQuest | no |  | not played yet |
| DialogueCidhnaMine | no |  | not played yet |
| DialogueSolitudeGuardIntro | no |  | not played yet |
| Favor001 | yes | 10 |  |
| Favor013 | yes | 15 | set on along his way 1 time |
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
| Favor204 | yes | 200 |  |
| Favor205 | helped | 200 | set down behind the door 2533 units on: no way there on foot |
| Favor250 | yes | 20 |  |
| Favor252 | yes | 20 |  |
| Favor253 | no |  | stage 0, not running: no way on, at (19290 -7425 -3600) cell 00000000 world 0000003c |
| Favor254 | no | 200 | stage 0, running: 2400 s without a new stage, at (-3550 -1696 64) cell 0001677c world 0001691d |
| Favor255 | yes | 20 |  |
| Favor256 | yes | 20 |  |
| Favor257 | no | 10 | stage 10, running: no way on, at (158450 47161 -13621) cell 00000000 world 0000003c |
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
| FreeformHighHrothgarA | helped | 20 | set down behind the door 10751 units on: no way there on foot |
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
| FreeformMarkarthO | helped | 20 | set down behind the door 1355 units on: no way there on foot |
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
| FreeformRiften09 | yes | 200 | set on along his way 1 time |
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
| FreeformShipsDawnstar | helped | 200 | set down 104046 units on: no way there on foot |
| FreeformShipsWindhelm | yes | 200 |  |
| FreeformShorsStone01 | no |  | not played yet |
| FreeformShorsStone02 | no |  | not played yet |
| FreeformSkyHavenTempleB | yes | 100 |  |
| FreeformSkyHavenTempleD | yes | 100 |  |
| FreeformSkyhavenTempleA | yes | 50 | set on along his way 3 times |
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
| JailQuest | yes |  | set on along his way 1 time |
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

## Radiant and world events: 5 of 25

| quest | played to the end | stage | reason |
|---|---|---|---|
| BQ01 | no |  | not played yet |
| BQ02 | no |  | not played yet |
| BQ03 | yes |  |  |
| BQ04 | no |  | not played yet |
| WE100ObjA | helped | 255 | set down behind the door 3643 units on: no way there on foot |
| WE100ObjB | helped | 255 | set down behind the door 528 units on: no way there on foot |
| WE100ObjC | helped | 255 | set down behind the door 369 units on: no way there on foot |
| WE100ObjD | no |  |  |
| WE100ObjE | no |  |  |
| WE100ObjF | no |  |  |
| WE100ObjG | no |  |  |
| WE100ObjH | no |  |  |
| WE100ObjI | no |  |  |
| WE100ObjJ | no |  |  |
| WEDA02 | yes |  |  |
| WIAddItem07 | no |  | not played yet |
| WIAssault02 | no |  | not played yet |
| WICastMagic02 | yes |  |  |
| WICastMagic03 | no |  | not played yet |
| WICastMagic04 | yes | 255 |  |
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
