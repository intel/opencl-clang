// Each compilation gets a unique source name, but they share one PCH.
// RUN: rm -rf %t.cache
// RUN: %occ-cli %s --cl-options-ex=--auto-pch --auto-pch-cache=%t.cache --repeat=3 %cfg_path --cl-device=%cl_device --output=%t.bc
// RUN: ls %t.cache | FileCheck %s
// RUN: llvm-dis < %t.bc.2 | FileCheck --check-prefix=NAME %s

// CHECK: llvmcache-autopch-
// CHECK-NOT: llvmcache-autopch-
// NAME: source_filename = "3"
__kernel void test(__global int *out) { *out = 1; }
