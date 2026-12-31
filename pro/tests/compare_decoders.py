"""Compare the native wrapper with the original modem on actual recordings."""
import json
from pathlib import Path
import subprocess
import sys

native, reference, recordings = sys.argv[1:]
total = 0
for path in sorted(Path(recordings).glob('*.wav')):
    mode = '4' if path.name.startswith('E_') else '0'
    def run(executable):
        output = subprocess.check_output([executable, mode, str(path)], text=True, timeout=90)
        return sorted((json.loads(line) for line in output.splitlines() if line.startswith('{')),
                      key=lambda d: (d['data'], d['bits'], d['snr'], d['freq']))
    actual, expected = run(native), run(reference)
    assert len(actual) == len(expected), (path.name, actual, expected)
    for a, b in zip(actual, expected):
        assert (a['data'], a['bits'], a['mode'], a['snr']) == (b['data'], b['bits'], b['mode'], b['snr']), (path.name, a, b)
        assert abs(a['freq']-b['freq']) < .01 and abs(a['dt']-b['dt']) < .001, (path.name, a, b)
    total += len(actual)
    print(f'{path.name}: {len(actual)} decode events match upstream', flush=True)
assert total > 0, 'Recordings produced no decodes'
print(f'{total} decode events verified against upstream', flush=True)
