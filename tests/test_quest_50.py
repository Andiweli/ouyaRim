#!/usr/bin/env python3
"""Quests that a player can finish: the host replay (bench/script/replay.c) plays them on the converted game data with the
engine's quest, script and dialogue modules, and a simulated player that walks, talks, fights and picks things up.

  test_quest_50.py REPLAY [--full] [--data DIR] [--jobs N] [--only NAME...]

Every quest listed has to complete with no forced stage (the replay sets the next stage itself when nothing moves any
more: a quest the player would be stuck in) and no script error. A row is one game, its quests played in that order.
Default: single quests and the first quests of the questlines (under a minute). --full: the whole questlines
and all single quests.
Exit 77 without the data (--data, $OSK_QUEST_DATA, $OSK_DATA or ~/OpenSK-Vita-data)."""
import argparse
import concurrent.futures
import os
import re
import subprocess
import sys
import time

FAST_CHAINS = [
    'MQ101 MQ102 MQ103',  # MQ103 is the Dragonstone: Bleak Falls Barrow, with MS13's golden claw on the way
    'C00 CR01 C01',
    'DB01 DB02',
    'TG00 TG01 TG02 TG03',
    'MG01 MG02',
]
FAST_SINGLE = """
    MQ101DragonAttack MQ201RecoverGearMISC
    MG01Pointer MG01ShoutUpdate MG04 MGR10 MGRAppBrelyna01 MGRAppOnmund01 MGRArniel01 MGRArniel02 MGRArniel04 MGRejoinQuest
    TG02B TGBan TGTQ02
    DB01Misc
    DA05 DA07intro DA11Intro DA13 DA16
    MS01 MS02 MS03 MS04 MS05 MS07 MS12 MS13
    T01 T03Intro
    FreeformIvarstead01 FreeformIvarstead02 FreeformIvarstead04 FreeformRiften03 FreeformRiften06 FreeformRiften10
    FreeformRiften21 FreeformStonehillsA FreeformWhiterunQuest02 FreeformWhiterunQuest03 FreeformWhiterunQuest04
    FreeformWhiterunQuest05 FreeformWinterholdCollegeA
    Favor104 Favor151 Favor158 Favor204
    dunDarklightQST dunForelhostQST dunFrostflowAbyssQST dunHighGateRuinsQST dunHillgrundsTombQST dunMistwatchQST dunNchuandZelQst
    dunTrevasWatchQST dunVolunruudQST
""".split()
FULL_CHAINS = [
    'MQ101 MQ102 MQ103 MQ104 MQ105 MQ106 MQ201 MQ202 MQ203 MQ204 MQ205 MQ206 MQ301 MQ302 MQ303 MQ304 MQ305',
    'MG01 MG02 MG03 MG04 MG05 MG06 MG07 MG08',
    'MG01 MG02 MG03 MGR12 MGR01 MGR02 MGR20 MGR21 MGRitual01',
    'TG00 TG01 TG02 TG03 TG04 TG05 TG06 TG07 TG08A TG08B TG09',
    'DB01 DB02 DB02a DBSideContract01 DBSideContract02 DBSideContract03 DB03 DB04 DB04a DBSideContract04 DBSideContract05 '
    'DB05 DB06 DB07 DBSideContract06 DBSideContract07 DBSideContract08 DB08 DBSideContract09 DBSideContract10 '
    'DBSideContract11 DBSideContract12 DB09 DB10 DB11',
    'C00 CR01 C01 CR04 C03 CR02 C04 C05 C06 CR05 CR07',  # which radiant job is on offer is a (repeatable) roll of the dice
]
FULL_SINGLE = 'DA01 DA06 DA09 DA10 MS06Start MS09 MS10 DBEviction FreeformCaravansA dunAnsilvundQST dunBlindCliffQST'.split()
NEEDS = ('records.osk', 'actor_records.osk', 'quest_ai.osk', 'scripts.osk', 'navmesh.osk', 'soundscape.osk', 'voices.osk', 'voices_generic.osk')
FAMILIES = ('MQ', 'MG', 'TG', 'DB', 'C0', 'DA', 'MS', 'T0', 'Freeform')


def play(replay, data, chain):
    """(quests completed, what is wrong, seconds) of one game."""
    quests = chain.split()
    cmd = [replay, '--data', data, '--quest', quests[0]]
    for q in quests[1:]:
        cmd += ['--then', q]
    cmd += ['--frames', '8000000' if len(quests) > 1 else '1500000', '--walk-speakers', '--verbose']
    t0 = time.time()
    r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, errors='replace')
    log, wrong, done = r.stdout, [], []
    ended = {m[1].upper(): (int(m[2]), int(m[3])) for m in re.finditer(r'HOST chain \w+ (\w+): .*?forced (\d+), final -?\d+ completed (\d)', log)}
    last = re.search(r'HOST replay \w+: started \d+ stages \d+/\d+ \(forced (\d+)\) final -?\d+ completed (\d)', log)
    if last and len(ended) < len(quests):
        ended.setdefault(quests[-1].upper(), (int(last[1]), int(last[2])))
    for q in quests:  # (the data spells MG06 "mg06")
        forced, completed = ended.get(q.upper(), (0, 0))
        if completed and not forced:
            done.append(q)
        else:
            wrong.append(f'{q}: ' + ('not played' if q.upper() not in ended else f'completed {completed}, forced stages {forced}'))
    wrong += [m[0].strip() for m in re.finditer(r'replay: forcing .*', log)][:8]
    errors = [e for e in re.findall(r'W (script error.*)', log) if not any(k in e for k in ORIGINAL_TOO)]
    if errors:
        wrong += [f'{len(errors)} script errors'] + errors[:8]
    if not last:
        wrong.append(f'no result (exit {r.returncode}): ' + log[-400:])
    return done, wrong, time.time() - t0


# None errors of the scripts themselves, which Skyrim logs as well: quests beside the one played, begun as he passes
ORIGINAL_TOO = (
    "'issamelocation' in mq106burialmoundscript.onupdate",          # asks where the player is: nowhere, in the wilds
    "'setav' in qf_dunvaltheimkeepqst_000adfe7.fragment_",          # bandits who are optional and not there
    "'addtofaction' in qf_dunfaldarstoothqst_0004e667.fragment_22", # he left at once: the quest is over, its people let go
    "'isenabled' in magictrap.firetrap",                            # the soul gem was taken out of the trap while it fired
)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('replay')
    ap.add_argument('--full', action='store_true')
    ap.add_argument('--data', default=os.environ.get('OSK_QUEST_DATA') or os.environ.get('OSK_DATA')
                    or os.path.expanduser('~/OpenSK-Vita-data'))
    ap.add_argument('--jobs', type=int, default=min(8, os.cpu_count() or 1))
    ap.add_argument('--only', nargs='*')
    a = ap.parse_args()
    data = os.path.join(a.data, '')
    if not all(os.path.exists(data + f) for f in NEEDS):
        print(f'SKIP: no converted game data in {data}')
        return 77
    games = FULL_CHAINS + FULL_SINGLE + FAST_SINGLE if a.full else FAST_CHAINS + FAST_SINGLE
    if a.only:
        games = [g for g in games if set(g.split()) & set(a.only)]
    done, bad = set(), 0
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as pool:
        for g, (ok, wrong, secs) in zip(games, pool.map(lambda g: play(a.replay, data, g), games)):
            done.update(ok)
            bad += bool(wrong)
            print(f'{"FAIL" if wrong else "ok  "} {secs:6.1f} s  {g}', flush=True)
            for w in wrong:
                print(f'         {w}')
    print(f'{len(done)} different quests completed with no forced stage, {bad} of {len(games)} games with a problem')
    if bad:
        return 1
    if not a.only and (len(done) < 60 or not all(any(q.startswith(f) for q in done) for f in FAMILIES)):
        print('FAIL: at least 60 quests, some of each questline')
        return 1
    return 0


sys.exit(main())
