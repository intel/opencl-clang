// The in-memory cache keeps the PCHs up to its size limit, dropping the least
// recently used ones. --auto-pch-runs=<ids> compiles once per id, the key
// depending on the id, with the disk cache in <dir>/<i>: a compilation that
// finds its PCH in memory doesn't touch the disk, so <dir>/<i> gets a file if
// and only if compilation i missed the in-memory cache. A PCH is ~160 KB.

// The default limit keeps both PCHs: a is still in memory for the third run.
// RUN: rm -rf %t.default
// RUN: %occ-cli %s --cl-options-ex=--auto-pch --auto-pch-cache=%t.default --auto-pch-runs=a,b,a %cfg_path --cl-device=%cl_device
// RUN: ls %t.default/0 | FileCheck --check-prefix=MISS %s
// RUN: ls %t.default/1 | FileCheck --check-prefix=MISS %s
// RUN: ls %t.default/2 | FileCheck --allow-empty --check-prefix=HIT %s

// Room for one PCH: b replaces a, which is built again.
// RUN: rm -rf %t.one
// RUN: %occ-cli %s --cl-options-ex=--auto-pch --auto-pch-cache=%t.one --auto-pch-memory=250000 --auto-pch-runs=a,b,a %cfg_path --cl-device=%cl_device
// RUN: ls %t.one/0 | FileCheck --check-prefix=MISS %s
// RUN: ls %t.one/1 | FileCheck --check-prefix=MISS %s
// RUN: ls %t.one/2 | FileCheck --check-prefix=MISS %s

// Room for two PCHs: c replaces b, the least recently used one, not a, the
// oldest one.
// RUN: rm -rf %t.two
// RUN: %occ-cli %s --cl-options-ex=--auto-pch --auto-pch-cache=%t.two --auto-pch-memory=400000 --auto-pch-runs=a,b,a,c,a,b %cfg_path --cl-device=%cl_device
// RUN: ls %t.two/0 | FileCheck --check-prefix=MISS %s
// RUN: ls %t.two/1 | FileCheck --check-prefix=MISS %s
// RUN: ls %t.two/2 | FileCheck --allow-empty --check-prefix=HIT %s
// RUN: ls %t.two/3 | FileCheck --check-prefix=MISS %s
// RUN: ls %t.two/4 | FileCheck --allow-empty --check-prefix=HIT %s
// RUN: ls %t.two/5 | FileCheck --check-prefix=MISS %s

// A limit below the size of a PCH keeps none, but the compilations still use
// the PCH that they get.
// RUN: rm -rf %t.none
// RUN: %occ-cli %s --cl-options-ex=--auto-pch --auto-pch-cache=%t.none --auto-pch-memory=1 --auto-pch-runs=a,a --output=%t.bc %cfg_path --cl-device=%cl_device
// RUN: ls %t.none/0 | FileCheck --check-prefix=MISS %s
// RUN: ls %t.none/1 | FileCheck --check-prefix=MISS %s
// RUN: llvm-dis < %t.bc.1 | FileCheck --check-prefix=IR %s

// MISS: llvmcache-autopch-
// HIT-NOT: llvmcache-autopch-
// IR: store i32 1
__kernel void test(__global int *out) { *out = 1; }
