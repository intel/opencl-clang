// The headers that depend on anything but their content aren't precompiled:
// the compilation runs without a PCH, with the same result as without
// --auto-pch, and nothing is stored.

// A test for a file that isn't a force-included header: the PCH is built
// without the other files of the compilation, here an in-memory header.
// RUN: rm -rf %t.cache
// RUN: %occ-cli %s --header=%S/Inputs/not-precompiled/has-include.h --header=%S/Inputs/key/app-v1/app.h --cl-options="-s k.cl" --cl-options-ex="-include has-include.h --auto-pch" --auto-pch-cache=%t.cache --repeat=2 --print-log %cfg_path --cl-device=%cl_device --output=%t.bc > %t.log 2>&1
// RUN: FileCheck --check-prefix=LOG %s < %t.log
// RUN: llvm-dis < %t.bc | FileCheck -DVALUE=11 %s
// RUN: llvm-dis < %t.bc.1 | FileCheck -DVALUE=11 %s
// RUN: ls %t.cache | FileCheck --allow-empty --check-prefix=FILES %s

// __COUNTER__: its value isn't restored from the PCH.
// RUN: %occ-cli %s --header=%S/Inputs/not-precompiled/counter.h --cl-options="-s k.cl" --cl-options-ex="-include counter.h --auto-pch" --auto-pch-cache=%t.cache --repeat=2 --print-log %cfg_path --cl-device=%cl_device --output=%t.bc > %t.log 2>&1
// RUN: FileCheck --check-prefix=LOG %s < %t.log
// RUN: llvm-dis < %t.bc | FileCheck -DVALUE=21 %s
// RUN: llvm-dis < %t.bc.1 | FileCheck -DVALUE=21 %s
// RUN: ls %t.cache | FileCheck --allow-empty --check-prefix=FILES %s

// __DATE__ and __TIME__: they would be the ones of the PCH build.
// RUN: %occ-cli %s --header=%S/Inputs/not-precompiled/time.h --cl-options="-s k.cl" --cl-options-ex="-include time.h --auto-pch" --auto-pch-cache=%t.cache --repeat=2 --print-log %cfg_path --cl-device=%cl_device --output=%t.bc > %t.log 2>&1
// RUN: FileCheck --check-prefix=LOG %s < %t.log
// RUN: llvm-dis < %t.bc | FileCheck -DVALUE=30 %s
// RUN: llvm-dis < %t.bc.1 | FileCheck -DVALUE=30 %s
// RUN: ls %t.cache | FileCheck --allow-empty --check-prefix=FILES %s

// LOG-NOT: {{error|warning}}
// LOG: successfully compiled
// LOG-NOT: {{error|warning}}
// CHECK: store i32 [[VALUE]]
// FILES-NOT: llvmcache-autopch-
__kernel void test(__global int *out) { *out = VALUE; }
