"""Compiles a kernel with each configuration listed in it, without and with
the automatic PCH, and checks that the results are the same: the exit code, the
build log and the output.

Usage: differential.py WORKDIR OCC_CLI KERNEL [occ-cli args...]

The configurations are the "// CONFIG: <Options> ;; <OptionsEx>" lines of the
kernel. All the compilations with the PCH share one disk cache, so a PCH built
for one configuration would be reused for another one if the cache key didn't
tell them apart. The configurations are compiled twice with the PCH, the second
time it comes from the disk cache.
"""

import os
import re
import subprocess
import sys

workdir, occ_cli, kernel = sys.argv[1:4]
common = sys.argv[4:]
cache = os.path.join(workdir, "cache")

configs = re.findall(r"^\s*//\s*CONFIG:(.*);;(.*)$", open(kernel).read(),
                     re.MULTILINE)
assert configs, "no configurations"


def compile(name, options, options_ex, extra=()):
    output = os.path.join(workdir, name + ".bc")
    if os.path.exists(output):
        os.remove(output)
    cmd = [occ_cli, kernel, "--cl-options=-s k.cl " + options.strip(),
           "--cl-options-ex=" + options_ex.strip(), "--print-log",
           "--output=" + output]
    result = subprocess.run(cmd + list(extra) + common,
                            stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    ir = b""
    if os.path.exists(output):
        with open(output, "rb") as f:
            ir = f.read()
    return result.returncode, result.stderr, ir


refs = [compile("ref%d" % i, o, ox) for i, (o, ox) in enumerate(configs)]
failures = []
for run in range(2):
    for i, (options, options_ex) in enumerate(configs):
        pch = compile("pch%d" % i, options, options_ex + " --auto-pch",
                      ["--auto-pch-cache=" + cache])
        if pch != refs[i]:
            failures.append("run %d: '%s' ;; '%s'" % (run, options, options_ex))

if failures:
    sys.exit("different result with the PCH:\n" + "\n".join(failures))
print("%d configurations, %d cache files" % (len(configs), len(
    [f for f in os.listdir(cache) if f.startswith("llvmcache-autopch-")])))
