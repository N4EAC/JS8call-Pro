#!/usr/bin/env python3
"""Wall-clock soak of production workers against local mocks; never opens a real rig/audio device."""
import argparse, concurrent.futures, json, os, subprocess, threading, time
from pathlib import Path
from soak_support import read_rss
p=argparse.ArgumentParser();p.add_argument('--build',type=Path,required=True);p.add_argument('--output',type=Path,required=True);p.add_argument('--seconds',type=int,default=900);a=p.parse_args()
if not 10<=a.seconds<=86400:raise SystemExit('Choose 10–86400 seconds')
a.output.mkdir(parents=True,exist_ok=True);build=a.build.resolve();start=time.monotonic();deadline=start+a.seconds;active={};lock=threading.Lock();samples=[];cancel=threading.Event()
def lane(name,binary,repeat=False):
    count=0;results=[]
    with (a.output/(name+'.log')).open('w') as log:
        while not cancel.is_set():
            args=[str(build/binary)]+([] if repeat else ['--soak-seconds',str(a.seconds)])
            process=subprocess.Popen(args,stdout=log,stderr=subprocess.STDOUT)
            with lock:active[name]=process
            try:code=process.wait(timeout=150 if repeat else a.seconds+60)
            except subprocess.TimeoutExpired:process.kill();process.wait();code=-999
            with lock:active.pop(name,None)
            count+=1;results.append(code);log.write(f'\nRUN {count} EXIT {code}\n');log.flush()
            if code or not repeat or time.monotonic()>=deadline:break
    if results[-1]:cancel.set()
    return {'lane':name,'runs':count,'exit_codes':results,'elapsed_seconds':round(time.monotonic()-start,2)}
with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
    work=[pool.submit(lane,'tci-audio','js8pro-tci-tests'),pool.submit(lane,'cat-recovery','js8pro-recovery-tests'),pool.submit(lane,'messaging','js8pro-messaging-soak'),pool.submit(lane,'transmit-sequencing','js8pro-transmit-tests',True)]
    last_print=0
    while not all(f.done() for f in work):
        with lock:children={name:proc.pid for name,proc in active.items()}
        for name,pid in children.items():
            rss=read_rss(pid)
            if rss is not None:samples.append({'seconds':round(time.monotonic()-start,2),'lane':name,'pid':pid,'rss_kib':rss})
        elapsed=time.monotonic()-start
        if elapsed-last_print>=30:print(f'Soak {elapsed:.0f}/{a.seconds}s; active: '+', '.join(children),flush=True);last_print=elapsed
        (a.output/'memory.json').write_text(json.dumps(samples,indent=2)+'\n')
        if cancel.is_set():
            with lock:
                for process in active.values():process.terminate()
        time.sleep(5)
    results=[f.result() for f in work]
checks=[]
for name in ['tci-audio','cat-recovery','messaging']:
    data=[s['rss_kib'] for s in samples if s['lane']==name and s['seconds']>=min(180,a.seconds/2)]
    growth=max(data)-min(data) if data else 0
    checks.append({'lane':name,'post_warmup_growth_kib':growth if data else None,'limit_kib':65536,'pass':growth<=65536 if data else None,'status':'measured' if data else 'unavailable'})
functional_pass=all(all(c==0 for c in r['exit_codes']) for r in results)
passed=functional_pass and all(c['pass'] is not False for c in checks)
report={'requested_seconds':a.seconds,'wall_seconds':round(time.monotonic()-start,2),'pass':passed,'functional_pass':functional_pass,'memory_available':all(c['status']=='measured' for c in checks),'lanes':results,'memory_checks':checks,'hardware':'loopback/mock only; no physical RX/TX/CAT/PTT'}
(a.output/'summary.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2),flush=True)
raise SystemExit(0 if passed else 1)
