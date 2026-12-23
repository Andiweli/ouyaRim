# Values against the original

Every number that decides how play goes: where the engine has it, what Skyrim LE does, and whether they agree. The original
is Skyrim.esm / Update.esm (record or game setting named) and TESV.exe 1.9.32 (`0x..` is the routine). **ok** = the same;
**fixed** = it was wrong, with what it was; **open** = known to differ; **?** = not known.

`scripts/value_reference.py` works out tables of cases from the records, without the engine's code;
`tests/value_tables_test.c` runs the engine on them (`ctest -R test_value_tables`).

## Skills and levels (`engine/game/skills.c`)

| Value | Original | |
|---|---|---|
| Curves of the 18 skills | AVIF AVSK | ok, table `curve` |
| Experience to the next skill level | mult x level^1.95 + offset, `0x75fe10` | ok, table `need` |
| One use | amount x use mult + use offset, then "Modify Skill Use" (stones, rest), `0x760250` | ok, table `uses` |
| Character experience of a skill level | the new level, `0x75fe80`, fXPPerSkillRank 1 | ok |
| Next character level | 75 + 25 x level, `0x7601a0` | ok, tables `level`, `leveled` |
| Level gain | 10 of one attribute, +5 carry weight with stamina, one perk point | ok |
| Racial skills | 15 + RACE DATA | ok, table `race` |
| Lesson, skill book, IncrementSkill | gives what is missing and puts the earlier share back, `0x7605f0` | fixed: progress to the next level was lost |
| Price of a lesson | level x 10 x 1 / 3 / 5 (to 50 / 75 / above) + 50, 5 a level | ok, table `training` |
| Trainer's limit | CLAS DATA | ok |

## What teaches how much

| Use | Original | |
|---|---|---|
| Hit with a weapon | damage of the WEAP record alone, `0x6e6fc0`; no temper, arrow, draw, perk; nothing for no damage or on a follower | fixed: tempering, arrow and draw counted |
| Unarmed | nothing | ok |
| Blow taken, blocked | Block: what guard and armour stopped, before the difficulty | fixed: only the guard's share |
| Blow taken, not blocked | Light or Heavy Armor: the whole blow; a die of six names the piece, chest twice, no shield, bare = nothing | fixed: always the kind most pieces have, also when blocked; table `struck` |
| Bash | Block 5 with a shield, 1 with a weapon | fixed: 5 always |
| Sneaking unseen | 0.625 a second, near an observer; out of a fight only on the move, `0x739db0` | fixed: standing still taught too |
| Hidden again in a fight | 2.5, `0x733140` | fixed: nothing |
| Sneak attack | 30, with a bow 2.5 | ok |
| Lock opened, pick broken | 2 / 3 / 5 / 8 / 13, 0.25 | ok, table `lock_xp` |
| Pickpocketing | worth of all of it ^0.8, at least 1, `0x59ba00` | fixed: no exponent (1000 gold: 1000, really 251); table `pickpocket_xp` |
| Trade | worth of ONE of what changes hands, both ways, `0x843510` | fixed: price of the whole stack |
| Persuade, intimidate, bribe | 75 x Speech (scripts) | ok |
| Forge | 25 + 3 x (worth x count)^0.65, `0x59ba40`; nothing at pot, smelter, rack (FURN WBDT names no skill) | ok, table `make_xp` |
| Tempering | gain x (25 + 8 x worth^0.6) | ok, table `temper_xp` |
| Potion made / failed | its worth / 5 | ok |
| Ingredient eaten | a twentieth of its effects' cost, `0x406070` | fixed: nothing; table `eaten_xp` |
| Item enchanted | 1 (x 900), whatever it is, `0x852d70` | fixed: by the soul, 0.05 to 0.6 |
| Enchantment learnt | cost x 0.0025, `0x853146` | ok |
| Weapon recharged | charge x 0.0002 | ok |
| Spells | per effect: cost x MGEF usage multiplier, `0x4098a0`; effects that work on something (damage, healing, wards ..) by the share they did, others per target or second; scrolls, staffs, powers, shouts nothing | fixed: by the spell's cost only; table `spell_xp` |

## Magic (`engine/magic`)

| Value | Original | |
|---|---|---|
| Cost of a spell | the effects' costs added up unless set by hand, `0x406ef0` | fixed: the stored, often old number (Incinerate 171, really 298; Fireball 86, 133; Detect Life 200, 100); table `spell_cost` |
| Cost of an effect | base x (magnitude x duration / 10)^1.1, `0x59bd10` | fixed: durations under 10 s counted as 10 s |
| Casting time | the slowest effect's, `0x409ab0` | fixed: stored number (Conjure Familiar 0, really 0.5 s); table `spell_time` |
| Ward | fills by its magnitude a second to 1.3 x, waits 0.5 s after a hit, `0x6545a0` | fixed: twice as fast, to 1 x only |
