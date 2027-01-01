#!/usr/bin/env python3
"""Every program of the lit family that item_prog_q can choose before the snow switch has a snow twin: without one a thing loses its
snow the moment another switch acts on it (issue #249: stones in the light of a single flame)."""
import re
import sys

s = open(sys.argv[1], encoding="utf-8").read()
at = s.index("int gfx_program_snow(int idx) {")
twins = dict(re.findall(r'\{"(\w+)", "(\w*_snow_\w+)"\}', s[at:s.index("\n}\n", at)]))
names = set(re.findall(r'"(lit(?:nm)?(?:_spec)?(?:_pl[124v])?(?:_fast)?_[vf])"', s))
names |= {n.replace("_pl2_v", "_plv_v") for n in names if n.startswith("litnm")}  # gfx_program_plv makes the name
lost = sorted(n for n in names if n not in twins)
wrong = sorted((a, b) for a, b in twins.items() if a.replace("_spec", "").replace("litnm_", "litnm_snow_").replace("lit_", "lit_snow_") != b)
print(f"{len(names)} programs, {len(twins)} snow twins; without: {lost}; to another light: {wrong}")
sys.exit(bool(lost or wrong) or len(names) < 15)
