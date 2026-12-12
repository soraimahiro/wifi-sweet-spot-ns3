"""Replay the 15 recorded decision streams without running ns-3."""
from pathlib import Path
import hashlib
import json
import subprocess
import tempfile

tools = Path(__file__).resolve().parent
lib = tools.parent / 'lib'
checks = json.loads((tools / 'frame-replay.json').read_text())['checks']
with tempfile.TemporaryDirectory() as temp:
    binary = Path(temp) / 'replay'
    subprocess.run(['c++', '-std=c++23', '-O2', '-I'+str(lib),
                    lib/'frame-deadline-engine.cc', tools/'test-frame-balanced-replay.cc',
                    '-o', binary], check=True)
    for case in checks:
        result = subprocess.check_output([binary, str(case['N']), str(case['variant'])])
        if hashlib.sha256(result).hexdigest() != case['sha256']:
            raise ValueError(case)
print('All 15 decision replays matched.')
