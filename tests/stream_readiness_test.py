#!/usr/bin/env python3
"""T-S1 host streaming-readiness test on the real slice (HOST, simulated memory card).

Runs osk-sim with bench/routes/riverwood_approach.route (fly into Riverwood from 4 cells out, then turn 180 deg)
under the storage model OSK_STREAM_SIM=card (3.3 ms + 82 us/KiB per read, hwcal 0.3.0 random reads) and asserts:
  - zero placeholder draws (no object drawn while one of its textures is still loading = no white fallback)
  - the scene becomes complete (every visible object drawable) before the route ends
Reports time to scene complete and appear latency. Exit 77 (ctest skip) without the converted paks.
usage: stream_readiness_test.py OSK_SIM ROUTE_FILE OUT_DIR [DATA_DIR]
"""
import json, os, subprocess, sys

def main():
    sim, route, out = sys.argv[1], sys.argv[2], sys.argv[3]
    data = (sys.argv[4] if len(sys.argv) > 4 else
            os.environ.get('OSK_DATA') or os.path.expanduser('~/OpenSK-Vita-data/'))
    if not data.endswith('/'): data += '/'
    if not os.path.exists(data + 'world_tamriel.osk') or not os.path.exists(data + 'meshes.osk'):
        print('SKIP: no converted paks in', data); return 77
    os.makedirs(out, exist_ok=True)
    if not out.endswith('/'): out += '/'
    env = dict(os.environ, OSK_ROUTE=route, OSK_ROUTE_OUT=out, OSK_STREAM_SIM='card', OSK_ROUTE_ONLY='riverwood_approach')
    env.pop('OSK_RES_LEGACY', None)
    p = subprocess.run([sim, '--data', data, '--frames', '1'], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       timeout=280)
    summ = out + 'bench_riverwood_approach_summary.json'
    if p.returncode != 0 or not os.path.exists(summ):
        sys.stdout.write(p.stdout.decode(errors='replace')[-4000:])
        print('FAIL: osk-sim exit', p.returncode); return 1
    j = json.load(open(summ))
    r, a = j.get('readiness', {}), j.get('appear', {})
    big = a.get('big_ge8px', {})
    print('HOST (simulated memory card) riverwood_approach: frames %d, placeholder draws %s (frames %s), '
          'complete frames %s, max incomplete streak %s ms, reads %s (%s KB), tail hits %s, upgrades %s, downgrades %s'
          % (j['total_frames'], r.get('placeholder_draws'), r.get('placeholder_frames'), r.get('complete_frames'),
             r.get('incomplete_ms_max'), j['stream']['requests'], j['stream']['read_kb'], r.get('tail_hits'),
             r.get('tex_upgrades'), r.get('tex_downgrades')))
    print('appear latency (visible -> drawable, frames @30 Hz): all %s events avg %s max %s; >=8 px %s events avg %s max %s'
          % (a.get('events'), a.get('avg_frames'), a.get('max_frames'), big.get('events'), big.get('avg_frames'),
             big.get('max_frames')))
    ok = True
    if r.get('placeholder_draws', 1) != 0:
        print('FAIL: placeholder (white fallback) draws'); ok = False
    if r.get('complete_frames', 0) <= 0:
        print('FAIL: the scene never became complete'); ok = False
    return 0 if ok else 1

if __name__ == '__main__':
    sys.exit(main())
