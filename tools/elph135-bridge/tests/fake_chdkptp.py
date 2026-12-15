#!/usr/bin/env python3
"""Pretends to be 'chdkptp -c -e!dofile(bridge.lua)': prints some noise, then speaks the bridge.lua line protocol on stdin/stdout
using the simulated mailbox of bridge.MockLink. Used by test_bridge.py and handy to try bridge.py without a camera:
    py bridge.py --chdkptp "python tests/fake_chdkptp.py"
Environment: FAKE_DIE_AFTER=N exits after N commands; FAKE_NOBOX_S=S answers 'no mailbox' for the first S seconds."""
import os, sys, time
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
from bridge import MockLink

die_after = int(os.environ.get('FAKE_DIE_AFTER', '0'))
nobox_s = float(os.environ.get('FAKE_NOBOX_S', '0'))
t_start = time.time()
link = MockLink(); link.start()
print('connected: Canon PowerShot ELPH 135, max packet size 512', flush=True)   # noise, must be ignored
print('@ready', flush=True)
n = 0
for line in sys.stdin:
    line = line.strip()
    if line == 'Q':
        print('@bye', flush=True)
        break
    n += 1
    if die_after and n > die_after:
        sys.exit(3)
    if line.startswith('P') and time.time() - t_start < nobox_s:
        print('@err no mailbox here (magic=00000000). Is the game running, not paused, and A/DOOMMBX.OFF absent?', flush=True)
        continue
    print('some other chdkptp output line', flush=True)                            # more noise
    print('@' + link.call(line), flush=True)
