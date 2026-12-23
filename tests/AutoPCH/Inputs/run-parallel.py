"""Runs a command N times in parallel, replacing {} with the run index.

Usage: run-parallel.py N command [args...]
Fails if any of the runs fails.
"""

import subprocess
import sys

n = int(sys.argv[1])
procs = [
    subprocess.Popen([arg.replace("{}", str(i)) for arg in sys.argv[2:]])
    for i in range(n)
]
sys.exit(max(p.wait() != 0 for p in procs))
