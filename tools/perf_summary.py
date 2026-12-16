#!/usr/bin/env python3
"""Summarize a UT99-Shield perf CSV (pulled from the tablet). Usage: perf_summary.py file.csv"""
import csv, statistics as st, sys, collections

def main(fn):
    rd = csv.reader(open(fn)); hdr = next(rd); seen = {}
    for i, h in enumerate(hdr):  # old builds named two columns frame_ms; the 2nd is the GetFrame transform timer
        if h in seen: hdr[i] = 'getframe_ms'
        seen[h] = 1
    rows = [dict(zip(hdr, r)) for r in rd][1:]
    rows = [r for r in rows if r.get('pawns') not in (None, '') and len(r) == len(hdr)]
    F = lambda r, k: float(r[k])
    fm = sorted(F(r, 'frame_ms') for r in rows); n = len(fm)
    print(f'{n} frames, {F(rows[-1], "t"):.0f} s, maps: {dict(collections.Counter(r["map"] for r in rows))}')
    print('frame ms avg %.1f p50 %.1f p95 %.1f p99 %.1f max %.0f' % (st.mean(fm), fm[n//2], fm[int(n*.95)], fm[int(n*.99)], fm[-1]))
    for th in (20, 33.4, 50, 100):
        c = sum(x > th for x in fm); print(f'  >{th} ms: {c} ({100*c/n:.2f}%)')
    cols = [c for c in rows[0] if c.endswith('_ms') and c != 'frame_ms']
    print('\ntimers (ms/frame): avg / max'); [print(f'  {c:12s} {st.mean(F(r,c) for r in rows):7.2f} {max(F(r,c) for r in rows):8.2f}') for c in cols]
    print('\nframe time by meshes drawn: frames avg p95 >20ms%')
    b = collections.defaultdict(list)
    for r in rows:
        m = int(r['meshes']); b['0' if m == 0 else '1-2' if m <= 2 else '3-4' if m <= 4 else '5-8' if m <= 8 else '9+'].append(F(r, 'frame_ms'))
    for k in ['0', '1-2', '3-4', '5-8', '9+']:
        f = sorted(b.get(k, []))
        if f: print(f'  {k:4s} {len(f):6d} {st.mean(f):5.1f} {f[int(len(f)*.95)]:5.1f} {100*sum(x > 20 for x in f)/len(f):5.1f}')
    print('\nworst 15 frames:'); print('  ' + ','.join(rows[0].keys()))
    for r in sorted(rows, key=lambda r: -F(r, 'frame_ms'))[:15]: print('  ' + ','.join(r.values()))

if __name__ == '__main__':
    main(sys.argv[1])
