#!/usr/bin/env python3
"""T-P4 host test: no synchronous file read on the game thread after init (real slice, HOST).

Each game-thread osk_file_read_at / osk_file_open stalls the frame on the Vita memory card (~3.3 ms per random request,
HARDWARE_CONSTRAINTS.md). T-P3 counts them (engine/platform file counters); this test runs osk-sim on the walk, the
flythrough and the interior route (door travel in and out) under the memory-card storage model (OSK_STREAM_SIM=card:
streamed data arrives late, so the async paths really wait; paced to 30 Hz, the three routes run in parallel, ~40 s)
and fails if any route has a game-thread sync
file call, counting every frame from the route start (settle / travel frames included: summary
hitch_attribution.sync_io_route), not only the recorded CSV frames (sync_io_total).
It also fails when a route draws more than it may (ROUTES): each draw costs the render thread ~10 us on the Vita.
Find the caller of a failure with OSK_SYNC_IO_TRACE=1 (osk-sim prints a backtrace per counted call).
Exit 77 (ctest skip) without the converted paks.
usage: sync_io_test.py OSK_SIM ROUTES_DIR OUT_DIR [DATA_DIR]
"""
import json, os, subprocess, sys

# and the draws a frame may have on average: 1.3.0 had 642, 814 and 220 (each cloud bank around the mountains was one, and the
# walks stuttered on the Vita); without them 525, 700 and 220
ROUTES = {'riverwood_walk': 580, 'riverwood_whiterun_flythrough': 760, 'riverwood_interior': 250}


def main():
    sim, routes_dir, out = sys.argv[1], sys.argv[2], sys.argv[3]
    data = (sys.argv[4] if len(sys.argv) > 4 else
            os.environ.get('OSK_DATA') or os.path.expanduser('~/OpenSK-Vita-data/'))
    if not data.endswith('/'): data += '/'
    for pak in ('world_tamriel.osk', 'meshes.osk', 'scripts.osk', 'records.osk'):
        if not os.path.exists(data + pak):
            print('SKIP: no', pak, 'in', data); return 77
    os.makedirs(out, exist_ok=True)
    if not out.endswith('/'): out += '/'
    procs = {}
    for r in ROUTES:  # one process per route (cold start each, like bench_slice.sh), run in parallel
        env = dict(os.environ, OSK_ROUTE=os.path.join(routes_dir, r + '.route'), OSK_ROUTE_OUT=out,
                   OSK_STREAM_SIM='card')
        env.pop('OSK_SYNC_IO_TRACE', None)
        procs[r] = subprocess.Popen([sim, '--data', data, '--frames', '1'], env=env, stdout=subprocess.PIPE,
                                    stderr=subprocess.STDOUT)
    ok = True
    for r, p in procs.items():
        log, _ = p.communicate(timeout=280)
        summ = out + 'bench_%s_summary.json' % r
        if p.returncode != 0 or not os.path.exists(summ):
            sys.stdout.write(log.decode(errors='replace')[-3000:])
            print('FAIL: %s: osk-sim exit %d' % (r, p.returncode)); ok = False; continue
        j = json.load(open(summ))
        h = j.get('hitch_attribution', {})
        run, rec = h.get('sync_io_route'), h.get('sync_io_total')
        print('HOST %s (card model): %d frames, game-thread sync file calls %s from route start (%s in recorded frames)'
              % (r, j.get('total_frames', 0), run, rec))
        if j.get('total_frames', 0) < 300 or j.get('tracking', {}).get('blocked'):
            print('FAIL: %s: route did not run through (frames %d, blocked %s)' % (r, j.get('total_frames', 0),
                                                                                  j.get('tracking', {}).get('blocked')))
            ok = False
        draws = j.get('counters', {}).get('draw_calls', {}).get('avg', 0)
        if not 0 < draws <= ROUTES[r]:
            print('FAIL: %s: %.0f draws a frame, at most %d are allowed' % (r, draws, ROUTES[r])); ok = False
        if run is None or rec is None:
            print('FAIL: %s: summary has no sync_io_route / sync_io_total' % r); ok = False
        elif run != 0 or rec != 0:
            print('FAIL: %s: synchronous file IO on the game thread (rerun with OSK_SYNC_IO_TRACE=1 for call stacks)' % r)
            ok = False
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
