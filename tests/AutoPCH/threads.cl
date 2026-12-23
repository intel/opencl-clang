// Concurrent compilations wait for one build of the PCH and share it.
// RUN: %occ-cli %s --cl-options="-s threads.cl -DVALUE=7" %cfg_path --cl-device=%cl_device --output=%t.ref.bc
// RUN: %occ-cli %s --cl-options="-s threads.cl -DVALUE=7" --cl-options-ex=--auto-pch --repeat=4 --parallel %cfg_path --cl-device=%cl_device --output=%t.bc
// RUN: cmp %t.ref.bc %t.bc
// RUN: cmp %t.ref.bc %t.bc.1
// RUN: cmp %t.ref.bc %t.bc.2
// RUN: cmp %t.ref.bc %t.bc.3

// The same with the disk cache.
// RUN: rm -rf %t.cache
// RUN: %occ-cli %s --cl-options="-s threads.cl -DVALUE=7" --cl-options-ex=--auto-pch --auto-pch-cache=%t.cache --repeat=4 --parallel %cfg_path --cl-device=%cl_device --output=%t.disk.bc
// RUN: cmp %t.ref.bc %t.disk.bc
// RUN: cmp %t.ref.bc %t.disk.bc.3
// RUN: ls %t.cache | FileCheck %s

// CHECK: llvmcache-autopch-
// CHECK-NOT: llvmcache-autopch-
__kernel void test(__global int *out) { *out = VALUE; }
