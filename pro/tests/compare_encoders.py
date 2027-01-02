#!/usr/bin/env python3
"""Independent upstream encoder/formatter, including flags and every tone."""
import itertools
import json
import subprocess
import sys

commands = ["SNR?", "?", "HEARING?", "GRID?", "STATUS?", "INFO?", "AGN?", "DIT DIT", "FB", "HW CPY?", "SK", "RR", "QSL?", "QSL", "NO", "YES", "73", "ACK", "NACK", "SNR -31", "SNR +31", "SNR -60", "SNR +60", "HEARTBEAT SNR -12", "INFO DIPOLE  10 METRES", "STATUS READY", "HEARING K2ZZZ W9XYZ", "GRID EM73AA00AA00", "MSG HELLO  FROM PRO + / ?", "MSG TO:W9XYZ STORE THIS MESSAGE", "QUERY MSGS", "QUERY MSGS?", "QUERY MSG 123", "QUERY CALL W9XYZ?", "CMD :EMAIL-2  :TEST", ">W9XYZ>HELLO *DE* K2ZZZ", "HELLO  BRAVE  NEW WORLD"]
cases = []
for speed, call, to, text in itertools.product((0, 1, 2, 4), ("K1ABC", "K1ABC/P", "EA/K1ABC"), ("N0CALL", "N0CALL/P", "@GROUP"), commands):
    cases.append(dict(speed=speed, call=call, grid="EM73AA", selected="", text=to+" "+text))
for speed, call, text in itertools.product((0,1,2,4,8),("K1ABC","K1ABC/P"),("CQ EM73", "CQ CQ CQ EM73", "CQ DX EM73", "CQ QRP EM73", "CQ CONTEST EM73", "CQ FIELD EM73", "CQ CQ EM73", "HEARTBEAT EM73", "HB EM73", "CQ FM18FW", "HELLO  WORLD", "K1ABC: HELLO", "`RAW TEXT", " CAFÉ + TEST")):
    cases.append(dict(speed=speed, call=call, grid="EM73AA", selected="N0CALL", text=text))
for speed,call in itertools.product((0,1,2,4,8),("K1ABC","K1ABC/P","EA/K1ABC")):
    cases.append(dict(speed=speed,call=call,grid="EM73AA",selected="N0CALL",text=call+": HEARTBEAT EM73"))
cases += [dict(case, identify=False) for case in cases]
for speed in (0,1,2,4,8):
    cases.append(dict(speed=speed,call="K1ABC",grid="EM73",selected="",text="CONTINUED FREE TEXT",identify=False,data=True))
payload = "".join(json.dumps(c)+"\n" for c in cases)
def run(path):
    result = subprocess.run([path], input=payload, text=True, capture_output=True, check=True)
    return [json.loads(line) for line in result.stdout.splitlines()]
pro, upstream = (run(path) for path in sys.argv[1:3])
assert len(pro) == len(upstream) == len(cases)
for case, a, b in zip(cases, pro, upstream):
    assert a == b, (case, a, b)
print(f"{len(cases)} upstream/Pro encoder cases: packed frames, first/last/data flags, formatter text and all 79 tones match")
