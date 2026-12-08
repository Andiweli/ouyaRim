#!/usr/bin/env python3
"""Summarise an osk_stream IO trace (T-R2).

Host runs write one CSV line per request when OSK_STREAM_TRACE=path is set (engine/asset/stream.c):
  read_id,t_req_us,t_start_us,t_end_us,pak,key,offset,size,prio,queued,members,span_off,span_size
Requests that share a read_id were served by one coalesced read [span_off, span_off + span_size).

  scripts/stream_trace.py TRACE.csv [TRACE2.csv ...] [--json] [--from-us T]

Reports per trace (and per pak): requests, physical reads, request/read size distribution, seek distances between
consecutive reads, sequential share (a read starting where the previous read of the same pak ended), bytes, request
latency (p50/p90/max, late >= 256 ms), and the modelled card time of the read sequence AS ISSUED under both storage
models (card: 3300 us + 82 us/KiB per read; cardseq: contiguous 300 + 85 us/KiB, otherwise max(3300, 900 + 85 us/KiB);
hwcal 0.3.0 fits, HARDWARE_CONSTRAINTS.md). Numbers are HOST trace statistics; modelled times are PREDICTED.
"""
import csv
import json
import sys
from collections import defaultdict

LATE_US = 256_000


def pct(v, p):
    if not v:
        return 0
    v = sorted(v)
    return v[min(len(v) - 1, int(len(v) * p))]


def card_us(size):
    return 3300 + size * 82 / 1024


def cardseq_us(size, seq):
    t = 85 * size / 1024
    return 300 + t if seq else max(3300, 900 + t)


def size_hist(sizes):
    edges = [4 << 10, 16 << 10, 64 << 10, 256 << 10]
    names = ["<4K", "<16K", "<64K", "<256K", ">=256K"]
    h = [0] * 5
    for s in sizes:
        i = 0
        while i < 4 and s >= edges[i]:
            i += 1
        h[i] += 1
    return dict(zip(names, h))


def seek_hist(dists):
    edges = [0, 64 << 10, 1 << 20, 16 << 20]
    names = ["0 (seq)", "<64K", "<1M", "<16M", ">=16M"]
    h = [0] * 5
    for d in dists:
        if d == 0:
            h[0] += 1
            continue
        i = 1
        while i < 4 and d >= edges[i]:
            i += 1
        h[i] += 1
    return dict(zip(names, h))


def analyse(path, from_us=0):
    rows = []
    with open(path) as f:
        for r in csv.DictReader(f):
            for k in ("read_id", "t_req_us", "t_start_us", "t_end_us", "offset", "size", "prio", "queued", "members",
                      "span_off", "span_size"):
                r[k] = int(r[k])
            rows.append(r)
    if from_us:
        t0 = min(r["t_start_us"] for r in rows)
        rows = [r for r in rows if r["t_start_us"] - t0 >= from_us]
    reads = {}
    for r in rows:
        reads.setdefault(r["read_id"], r)
    order = sorted(reads.values(), key=lambda r: r["t_start_us"])
    last_end = {}
    prev_pak = None
    dists, seq_flags, pak_switch = [], [], 0
    per_pak = defaultdict(lambda: {"requests": 0, "reads": 0, "req_bytes": 0, "dev_bytes": 0, "seq": 0, "dists": []})
    t_card = t_seq = 0.0
    for r in order:
        pak = r["pak"]
        if prev_pak is not None and pak != prev_pak:
            pak_switch += 1
        seq = pak in last_end and last_end[pak] == r["span_off"] and prev_pak == pak
        d = abs(r["span_off"] - last_end[pak]) if pak in last_end else None
        if d is not None:
            dists.append(d)
            per_pak[pak]["dists"].append(d)
        seq_flags.append(seq)
        per_pak[pak]["reads"] += 1
        per_pak[pak]["dev_bytes"] += r["span_size"]
        per_pak[pak]["seq"] += seq
        t_card += card_us(r["span_size"])
        t_seq += cardseq_us(r["span_size"], seq)
        last_end[pak] = r["span_off"] + r["span_size"]
        prev_pak = pak
    for r in rows:
        per_pak[r["pak"]]["requests"] += 1
        per_pak[r["pak"]]["req_bytes"] += r["size"]
    lat = [r["t_end_us"] - r["t_req_us"] for r in rows]
    busy = sum(r["t_end_us"] - r["t_start_us"] for r in order)
    span = (max(r["t_end_us"] for r in rows) - min(r["t_req_us"] for r in rows)) if rows else 0
    out = {
        "trace": path,
        "requests": len(rows),
        "reads": len(order),
        "coalesced_reads": sum(1 for r in order if r["members"] > 1),
        "req_mb": round(sum(r["size"] for r in rows) / 1e6, 2),
        "device_mb": round(sum(r["span_size"] for r in order) / 1e6, 2),
        "req_size_p50_kb": round(pct([r["size"] for r in rows], 0.5) / 1024, 1),
        "req_size_p90_kb": round(pct([r["size"] for r in rows], 0.9) / 1024, 1),
        "req_sizes": size_hist([r["size"] for r in rows]),
        "read_sizes": size_hist([r["span_size"] for r in order]),
        "seq_reads": sum(seq_flags),
        "pak_switches": pak_switch,
        "seek": seek_hist(dists),
        "seek_p50_kb": round(pct(dists, 0.5) / 1024),
        "lat_p50_ms": round(pct(lat, 0.5) / 1000, 1),
        "lat_p90_ms": round(pct(lat, 0.9) / 1000, 1),
        "lat_max_ms": round(max(lat) / 1000, 1) if lat else 0,
        "late": sum(1 for x in lat if x >= LATE_US),
        "io_busy_s": round(busy / 1e6, 2),
        "trace_span_s": round(span / 1e6, 2),
        "model_card_s": round(t_card / 1e6, 2),
        "model_cardseq_s": round(t_seq / 1e6, 2),
        "paks": {},
    }
    for pak, p in sorted(per_pak.items(), key=lambda kv: -kv[1]["dev_bytes"]):
        out["paks"][pak] = {"requests": p["requests"], "reads": p["reads"], "req_mb": round(p["req_bytes"] / 1e6, 2),
                            "device_mb": round(p["dev_bytes"] / 1e6, 2), "seq": p["seq"],
                            "seek_p50_kb": round(pct(p["dists"], 0.5) / 1024)}
    return out


def main(argv):
    as_json = "--json" in argv
    from_us = 0
    args = []
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == "--json":
            pass
        elif a == "--from-us":
            from_us = int(argv[i + 1])
            i += 1
        else:
            args.append(a)
        i += 1
    if not args:
        print(__doc__)
        return 2
    res = [analyse(p, from_us) for p in args]
    if as_json:
        print(json.dumps(res, indent=1))
        return 0
    for o in res:
        print(f"== {o['trace']}")
        print(f"  requests {o['requests']}  reads {o['reads']} (coalesced {o['coalesced_reads']}, sequential "
              f"{o['seq_reads']})  requested {o['req_mb']} MB  device {o['device_mb']} MB  pak switches "
              f"{o['pak_switches']}")
        print(f"  request size p50 {o['req_size_p50_kb']} KiB p90 {o['req_size_p90_kb']} KiB  {o['req_sizes']}")
        print(f"  read sizes {o['read_sizes']}")
        print(f"  seek distance (same pak, from previous read end) p50 {o['seek_p50_kb']} KiB  {o['seek']}")
        print(f"  latency p50 {o['lat_p50_ms']} ms p90 {o['lat_p90_ms']} ms max {o['lat_max_ms']} ms  late {o['late']}")
        print(f"  io busy {o['io_busy_s']} s of {o['trace_span_s']} s  modelled: card {o['model_card_s']} s, "
              f"cardseq {o['model_cardseq_s']} s")
        for pak, p in o["paks"].items():
            print(f"    {pak:24s} req {p['requests']:5d} reads {p['reads']:5d} seq {p['seq']:4d} "
                  f"{p['req_mb']:7.2f} MB req {p['device_mb']:7.2f} MB dev  seek p50 {p['seek_p50_kb']} KiB")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
