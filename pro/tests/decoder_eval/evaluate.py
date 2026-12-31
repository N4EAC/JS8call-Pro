#!/usr/bin/env python3
"""Offline, sequential decoder comparison with known frame truth and cold-run latency."""
import argparse, collections, hashlib, json, os, statistics, subprocess, time
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--baseline',required=True);p.add_argument('--improved',required=True);p.add_argument('--candidate');p.add_argument('--corpus',required=True);p.add_argument('--recordings',required=True);p.add_argument('--output',required=True);p.add_argument('--limit',type=int);args=p.parse_args()
corpus=Path(args.corpus);cases=json.loads((corpus/'manifest.json').read_text())
if args.limit:cases=cases[:args.limit]
for file in sorted(Path(args.recordings).glob('*.wav')):cases.append(dict(file=str(file.resolve()),mode=4 if file.name.startswith('E_') else 0,category='recorded',expected=None))
executables={'baseline':args.baseline,'improved':args.improved}
if args.candidate:executables.update(candidate=args.candidate,enhanced=args.candidate)
env={k:v for k,v in os.environ.items() if not k.startswith('JS8_')};env['QT_LOGGING_RULES']='*.debug=false'
results=[]
for index,case in enumerate(cases):
    path=Path(case['file']);path=path if path.is_absolute() else corpus/path
    for label,executable in executables.items():
        started=time.perf_counter();row={'decoder':label,'case':path.name,'category':case['category'],'mode':case['mode'],'expected':case['expected']}
        try:
            command=[str(Path(executable).resolve()),str(case['mode']),str(path)]+(['--enhanced'] if label=='enhanced' else [])
            run=subprocess.run(command,capture_output=True,text=True,timeout=30,env=env)
            row['exit_code']=run.returncode;row['events']=[json.loads(line) for line in run.stdout.splitlines() if line.startswith('{')]
            if run.stderr:row['stderr']=run.stderr[-4000:]
        except subprocess.TimeoutExpired:row.update(exit_code='timeout',events=[])
        row['elapsed_ms']=round((time.perf_counter()-started)*1000,3)
        truth={(x['data'],x['bits']) for x in case['expected'] or []};observed={(x['data'],x['bits']) for x in row['events']}
        if case['expected'] is not None:row.update(recovered=len(truth&observed),missed=len(truth-observed),unexpected=sorted(observed-truth))
        results.append(row)
    if (index+1)%4==0:print(f'{index+1}/{len(cases)} windows compared',flush=True)
    Path(args.output).parent.mkdir(parents=True,exist_ok=True)
    Path(args.output).write_text(json.dumps({'method':'sequential cold process per window; includes FFT/worker initialization; 30s timeout; no JS8_* environment overrides','results':results},indent=2)+'\n')
summary={}
for label in executables:
    rows=[r for r in results if r['decoder']==label];groups={}
    for group in sorted({r['category'] for r in rows}):
        selected=[r for r in rows if r['category']==group];known=[r for r in selected if r['expected'] is not None]
        groups[group]={'windows':len(selected),'recovered':sum(r['recovered'] for r in known),'expected':sum(len(r['expected']) for r in known),'unexpected':sum(len(r['unexpected']) for r in known),'median_ms':round(statistics.median(r['elapsed_ms'] for r in selected),2),'max_ms':max(r['elapsed_ms'] for r in selected)}
    summary[label]={'windows':len(rows),'failures':sum(r['exit_code']!=0 for r in rows),'groups':groups}
artifact={'method':'sequential cold process per window; includes FFT/worker initialization; 30s timeout; clean JS8_* environment','manifest_sha256':hashlib.sha256((corpus/'manifest.json').read_bytes()).hexdigest(),'summary':summary,'results':results}
Path(args.output).write_text(json.dumps(artifact,indent=2)+'\n');print(json.dumps(summary,indent=2),flush=True)
