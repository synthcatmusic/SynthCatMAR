#!/usr/bin/env python3
"""Compare two trusted locally built SynthCatTests binaries; no remote CI."""
import argparse
import csv
import hashlib
import json
import math
import os
import platform
import statistics
import subprocess
import time
from pathlib import Path

KEY = ('view', 'width', 'height', 'instances', 'rate', 'block', 'fft', 'active', 'resize')
TIMES = tuple(f'{prefix}_{stat}_us' for prefix in ('audio','completion','refresh','frame') for stat in ('mean','p50','p95','max'))
COUNTS = ('audio_n','frames','audio_over','completion_over','refresh_over','frame_over','dropped_samples')
CHECKS = ('finite','images_valid','spectrum_live')


def load_csv(path):
    with Path(path).open(newline='', encoding='utf-8-sig') as file:
        reader = csv.DictReader(file)
        required = set(KEY+TIMES+COUNTS+CHECKS+('period_us',))
        if reader.fieldnames is None or not required.issubset(reader.fieldnames):
            raise ValueError(f'Incomplete header: {path}')
        out = {}
        for row in reader:
            if None in row or any(row[k] is None for k in required):
                raise ValueError(f'Malformed row: {path}')
            key = tuple(row[k] for k in KEY)
            if key in out:
                raise ValueError(f'Duplicate case: {key}')
            num = {k:float(row[k]) for k in TIMES+('period_us',)}
            if any(not math.isfinite(v) or v<0 for v in num.values()) or num['period_us']<=0:
                raise ValueError(f'Invalid timings: {key}')
            num.update({k:int(row[k]) for k in COUNTS+CHECKS})
            if any(num[k]<0 for k in COUNTS) or any(num[k]!=1 for k in CHECKS):
                raise ValueError(f'Functional check failed: {key}')
            if num['audio_n']<=0 or (int(row['width'])>0)!=(num['frames']>0):
                raise ValueError(f'Invalid sample count: {key}')
            if num['audio_over']>num['audio_n'] or num['completion_over']>num['audio_n'] or num['frame_over']>num['frames'] or num['refresh_over']>num['frames']:
                raise ValueError(f'Invalid overrun count: {key}')
            out[key]=num
        if not out:
            raise ValueError(f'Empty CSV: {path}')
        return out


def compare_pairs(pairs):
    parsed = [(load_csv(a),load_csv(b)) for a,b in pairs]
    keys = list(parsed[0][0])
    if any(set(a)!=set(keys) or set(b)!=set(keys) for a,b in parsed):
        raise ValueError('Scenario sets differ; do not compare incompatible benchmarks')
    rows=[]
    for key in keys:
        a=[p[0][key] for p in parsed]; b=[p[1][key] for p in parsed]
        if any(x['audio_n']!=y['audio_n'] or x['frames']!=y['frames'] or x['period_us']!=y['period_us'] for x,y in zip(a,b)):
            raise ValueError(f'Sampling budgets differ: {key}')
        row=dict(zip(KEY,key))
        for k in TIMES:
            row['a_'+k]=statistics.median(x[k] for x in a)
            row['b_'+k]=statistics.median(x[k] for x in b)
            ratios=[y[k]/x[k] for x,y in zip(a,b) if x[k]>0]
            row['ratio_'+k]=statistics.median(ratios) if len(ratios)==len(a) else None
        for k in COUNTS:
            row['a_'+k]=sum(x[k] for x in a); row['b_'+k]=sum(x[k] for x in b)
        rows.append(row)
    totals={side:{k:sum(r[side+'_'+k] for r in rows) for k in COUNTS} for side in ('a','b')}
    return rows,totals


def file_sha(path):
    with Path(path).open('rb') as f:
        return hashlib.file_digest(f,'sha256').hexdigest()


def run_pair(a,b,out,rounds):
    out.mkdir(parents=True,exist_ok=False)
    meta={'baseline':str(a),'candidate':str(b),'baseline_sha256':file_sha(a),'candidate_sha256':file_sha(b),'platform':platform.platform(),'cpu_affinity':sorted(os.sched_getaffinity(0)) if hasattr(os,'sched_getaffinity') else None,'order':[]}
    for name in ('cpu.max','memory.max'):
        p=Path('/sys/fs/cgroup')/name
        if p.exists(): meta[name]=p.read_text().strip()
    (out/'environment.json').write_text(json.dumps(meta,indent=2))
    pairs=[]
    for r in range(rounds):
        for pair in range(2):
            files={x:out/f'{r+1:02d}-{pair+1}-{x}.csv' for x in ('a','b')}
            order=('a','b') if pair==0 else ('b','a')
            for label in order:
                exe=a if label=='a' else b
                cmd=['xvfb-run','-a',str(exe),'--benchmark-plugin'] if platform.system()=='Linux' else [str(exe),'--benchmark-plugin']
                print(f'Pair {r*2+pair+1}: {label}',flush=True)
                start=time.monotonic()
                with files[label].open('w',encoding='utf-8') as f, files[label].with_suffix('.stderr').open('w') as err:
                    p=subprocess.run(cmd,stdout=f,stderr=err,timeout=180)
                meta['order'].append({'pair':r*2+pair+1,'revision':label,'exit':p.returncode,'seconds':time.monotonic()-start})
                (out/'environment.json').write_text(json.dumps(meta,indent=2))
                p.check_returncode(); load_csv(files[label])
            pairs.append((files['a'],files['b']))
    return pairs


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--baseline',type=Path);p.add_argument('--candidate',type=Path)
    p.add_argument('--pair',nargs=2,action='append',type=Path,help='Analyze already collected comparable A/B CSVs instead of executing')
    p.add_argument('--rounds',type=int,default=1,help='Number of complete ABBA rounds (two pairs per round)')
    p.add_argument('--output',type=Path,required=True)
    a=p.parse_args()
    if a.pair:
        if a.baseline or a.candidate:p.error('Choose binaries or existing CSV pairs, not both')
        a.output.mkdir(parents=True,exist_ok=False);pairs=a.pair
    else:
        if not a.baseline or not a.candidate or not 1<=a.rounds<=10:p.error('Two binaries and 1–10 rounds required')
        pairs=run_pair(a.baseline.resolve(),a.candidate.resolve(),a.output,a.rounds)
    rows,totals=compare_pairs(pairs)
    with (a.output/'comparison.csv').open('w',newline='') as f:
        w=csv.DictWriter(f,fieldnames=list(rows[0]));w.writeheader();w.writerows(rows)
    (a.output/'summary.json').write_text(json.dumps({'pairs':len(pairs),'cases':len(rows),'totals':totals,'caveat':'Ratios are median per-pair ratios; per-run p95 medians are not pooled percentiles. Exit 0 is functional sanity, not realtime pass.'},indent=2))
    print(json.dumps(totals,indent=2))

if __name__=='__main__':main()
