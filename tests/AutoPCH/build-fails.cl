// The PCH is built without the user macros, so a header that needs one fails
// to precompile. That isn't an error of the compilation, which is valid: it
// compiles without a PCH, with the same result as without --auto-pch and no
// diagnostics.
// RUN: rm -rf %t.cache
// RUN: %occ-cli %s --header=%S/Inputs/needs-user.h --cl-options="-s build-fails.cl -DUSER=7" --cl-options-ex="-include needs-user.h" --print-log %cfg_path --cl-device=%cl_device --output=%t.ref.bc > %t.ref.log 2>&1
// RUN: %occ-cli %s --header=%S/Inputs/needs-user.h --cl-options="-s build-fails.cl -DUSER=7" --cl-options-ex="-include needs-user.h --auto-pch" --auto-pch-cache=%t.cache --repeat=2 --print-log %cfg_path --cl-device=%cl_device --output=%t.pch.bc > %t.pch.log 2>&1
// RUN: FileCheck --check-prefix=LOG %s < %t.ref.log
// RUN: FileCheck --check-prefix=LOG %s < %t.pch.log
// RUN: llvm-dis < %t.ref.bc > %t.ref.ll
// RUN: llvm-dis < %t.pch.bc > %t.pch.ll
// RUN: diff %t.ref.ll %t.pch.ll
// RUN: FileCheck %s < %t.pch.ll

// Nothing is stored for the headers that fail to precompile.
// RUN: ls %t.cache | FileCheck --allow-empty --check-prefix=FILES %s

// LOG-NOT: {{error|warning}}
// LOG: successfully compiled
// LOG-NOT: {{error|warning}}
// CHECK: store i32 7
// FILES-NOT: llvmcache-autopch-
__kernel void test(__global int *out) { *out = header_value(); }
