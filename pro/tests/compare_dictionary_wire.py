#!/usr/bin/env python3
"""Check the improved dictionary fix changes decoded text, never legacy wire bits."""
import itertools,json,subprocess,sys
cases=[dict(speed=speed,call=call,grid='EM73',selected='',text=text,data=True,identify=False)
       for speed,call,text in itertools.product((0,1,2,4),('K1ABC','K1ABC/P'),
           ('ROSIDS','@ALLCALL','ROSIDS @ALLCALL ROSIDS','HELLO  ROSIDS  WORLD'))]
payload=''.join(json.dumps(c)+'\n' for c in cases)
def run(binary):
    r=subprocess.run([binary],input=payload,text=True,capture_output=True,check=True)
    return [json.loads(line) for line in r.stdout.splitlines()]
pro,legacy=run(sys.argv[1]),run(sys.argv[2]);assert len(pro)==len(legacy)==len(cases)
changed=0
for case,a,b in zip(cases,pro,legacy):
    assert {k:v for k,v in a.items() if k!='frames'}=={k:v for k,v in b.items() if k!='frames'}
    assert len(a['frames'])==len(b['frames'])
    for left,right in zip(a['frames'],b['frames']):
        assert {k:v for k,v in left.items() if k!='text'}=={k:v for k,v in right.items() if k!='text'},case
    corrected=''.join(f['text'] for f in a['frames']);old=''.join(f['text'] for f in b['frames'])
    assert corrected==case['text'],(case,corrected)
    changed+=corrected!=old
assert changed>0,'Fixture did not reproduce the legacy dictionary defect'
print(f'{len(cases)} dictionary wire cases match upstream bits/tones; {changed} legacy display defects corrected')
