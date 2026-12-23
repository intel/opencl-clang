// The warnings of the force-included headers are kept with the PCH and
// reported by every compilation that uses it, so the build log is the same as
// without --auto-pch: when the PCH is built, when it's reused in memory and
// when it's loaded from the disk cache by another process.
// RUN: rm -rf %t.cache %t.err.cache
// RUN: %occ-cli %s --header=%S/Inputs/warning.h --cl-options="-s warnings.cl -DUSER" --cl-options-ex="-include warning.h" --print-log %cfg_path --cl-device=%cl_device --output=%t.bc > %t.ref.log 2>&1
// RUN: FileCheck --check-prefix=WARN %s < %t.ref.log
// RUN: %occ-cli %s --header=%S/Inputs/warning.h --cl-options="-s warnings.cl -DUSER" --cl-options-ex="-include warning.h --auto-pch" --auto-pch-cache=%t.cache --print-log %cfg_path --cl-device=%cl_device --output=%t.bc > %t.built.log 2>&1
// RUN: diff %t.ref.log %t.built.log
// RUN: %occ-cli %s --header=%S/Inputs/warning.h --cl-options="-s warnings.cl -DUSER" --cl-options-ex="-include warning.h --auto-pch" --auto-pch-cache=%t.cache --print-log %cfg_path --cl-device=%cl_device --output=%t.bc > %t.disk.log 2>&1
// RUN: diff %t.ref.log %t.disk.log
// RUN: %occ-cli %s --header=%S/Inputs/warning.h --cl-options="-s warnings.cl -DUSER" --cl-options-ex="-include warning.h --auto-pch" --repeat=2 --print-log %cfg_path --cl-device=%cl_device --output=%t.bc 2>&1 | FileCheck --check-prefix=WARN2 %s
// RUN: ls %t.cache | FileCheck --check-prefix=FILES1 %s

// The warning options are part of the cache key: with the warning disabled,
// another PCH is used and the log has no warning.
// RUN: %occ-cli %s --header=%S/Inputs/warning.h --cl-options="-s warnings.cl -DUSER -Wno-#warnings" --cl-options-ex="-include warning.h --auto-pch" --auto-pch-cache=%t.cache --print-log %cfg_path --cl-device=%cl_device --output=%t.bc 2>&1 | FileCheck --check-prefix=NOWARN %s
// RUN: ls %t.cache | FileCheck --check-prefix=FILES2 %s

// The built-in headers are system headers, so they don't warn even with
// -Weverything.
// RUN: %occ-cli %s --cl-options="-s warnings.cl -Weverything -DNO_HEADER" --cl-options-ex=--auto-pch --auto-pch-cache=%t.cache --print-log %cfg_path --cl-device=%cl_device --output=%t.bc 2>&1 | FileCheck --check-prefix=NOWARN %s
// RUN: ls %t.cache | FileCheck --check-prefix=FILES3 %s

// With -Werror the warning is an error, so there's no PCH, and the error is
// reported by the compilation without it.
// RUN: not %occ-cli %s --header=%S/Inputs/warning.h --cl-options="-s warnings.cl -Werror" --cl-options-ex="-include warning.h --auto-pch" --auto-pch-cache=%t.err.cache %cfg_path --cl-device=%cl_device 2>&1 | FileCheck --check-prefix=ERROR %s
// RUN: ls %t.err.cache | FileCheck --allow-empty --check-prefix=FILES0 %s

// WARN: In file included from <built-in>:
// WARN-NEXT: warning.h:1:2: warning: a warning in the header
// WARN-NOT: warning:
// WARN2-COUNT-2: warning.h:1:2: warning: a warning in the header
// WARN2-NOT: warning:
// NOWARN-NOT: warning:
// ERROR: warning.h:1:2: error: a warning in the header
// FILES0-NOT: llvmcache-autopch-
// FILES1-COUNT-1: llvmcache-autopch-
// FILES1-NOT: llvmcache-autopch-
// FILES2-COUNT-2: llvmcache-autopch-
// FILES2-NOT: llvmcache-autopch-
// FILES3-COUNT-3: llvmcache-autopch-
// FILES3-NOT: llvmcache-autopch-
#ifdef NO_HEADER
#define header_value() 1
#endif
__kernel void test(__global int *out) { *out = header_value(); }
