"""The formats the converter writes (scripts/convert_all.py STAGE_FORMAT) are the ones the game reads (engine/app/data_check.c)."""
import pathlib, re, sys

root = pathlib.Path(__file__).resolve().parent.parent
writes = dict((k, int(v)) for k, v in re.findall(r'"(\w+)": (\d+)', re.search(r"^STAGE_FORMAT = \{(.*?)\}", (root / "scripts/convert_all.py").read_text(), re.S | re.M).group(1)))
reads = dict((k, int(v)) for k, v in re.findall(r'\{"(\w+)", (\d+)(?:, \d+)?\}', (root / "engine/app/data_check.c").read_text()))
wrong = [f"{k}: written {writes.get(k, 1)}, read {reads.get(k)}" for k in sorted(set(writes) | set(reads)) if reads.get(k) != writes.get(k, 1)]
print("\n".join(wrong) or f"{len(reads)} parts agree")
sys.exit(bool(wrong) or not writes)
