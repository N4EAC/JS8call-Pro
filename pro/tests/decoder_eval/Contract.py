#!/usr/bin/env python3
"""Guard opt-in search recall, baseline retention, negative inputs and snapshot identity."""
import hashlib,json,os,subprocess,sys,tempfile
from pathlib import Path
candidate,generator,recordings,snapshot,sequence=sys.argv[1:]
snapshot=Path(snapshot);manifest=json.loads((snapshot/'improved/SOURCE.json').read_text())
for name,digest in manifest['files'].items():assert hashlib.sha256((snapshot/'improved'/name).read_bytes()).hexdigest()==digest,name
for name,digest in json.loads((snapshot/'baseline/SOURCE.json').read_text())['files'].items():assert hashlib.sha256((snapshot/'baseline'/name).read_bytes()).hexdigest()==digest,name
env={k:v for k,v in os.environ.items() if not k.startswith('JS8_')};env['QT_LOGGING_RULES']='*.debug=false'
def run(mode,path,enhanced=False):
 output=subprocess.check_output([candidate,str(mode),str(path)]+(['--enhanced'] if enhanced else []),text=True,env=env,timeout=45)
 return [json.loads(line) for line in output.splitlines() if line.startswith('{')]
def key(event):return event['data'],event['bits'],event['mode']
with tempfile.TemporaryDirectory(prefix='js8pro-decoder-contract-') as directory:
 corpus=Path(directory);subprocess.run([generator,str(corpus)],check=True,env=env,stdout=subprocess.DEVNULL)
 subprocess.run([sequence,str(corpus)],check=True,env=env)
 cases=json.loads((corpus/'manifest.json').read_text());checked=0;negative=0
 gains={'0-overlap-close-3.wav','1-overlap-close-3.wav','4-awgn--22-1.wav'}
 for case in cases:
  if case['category'] not in ('noise','silence','carrier') and case['file'] not in gains and not(case['category']=='awgn' and case['nominal_snr_db_2500hz']==10 and case['seed']==1):continue
  standard=run(case['mode'],corpus/case['file']);enhanced=run(case['mode'],corpus/case['file'],True)
  truth={(x['data'],x['bits'],case['mode']) for x in case['expected']};actual={key(x) for x in enhanced}
  assert not actual-truth,(case['file'],'unexpected frame',actual-truth)
  assert {key(x) for x in standard}<=actual,(case['file'],'lost standard frame')
  for frame in standard:assert frame in enhanced,(case['file'],'changed standard telemetry',frame)
  assert len(enhanced)==len(actual),(case['file'],'duplicate same-window frame')
  if case['file'] in gains:assert actual==truth and len(standard)<len(enhanced),(case['file'],'known improvement lost')
  if not truth:negative+=1
  checked+=1
 for name in ['A_1_4.wav','A_2_5.wav','A_2_3.wav']:
  path=Path(recordings)/name;standard=run(0,path);enhanced=run(0,path,True)
  for event in standard:assert event in enhanced,(name,'lost or modified recorded frame',event)
  checked+=1
 print(f'{checked} windows: baseline retained, three known weak/overlap recoveries, {negative} negative windows clear; pinned sources verified: PASS')
