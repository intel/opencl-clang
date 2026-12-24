// Processes that build the same PCH at the same time store one cache file,
// and leave no temporary files behind.
// RUN: rm -rf %t.cache
// RUN: %occ-cli %s --cl-options="-s processes.cl" %cfg_path --cl-device=%cl_device --output=%t.ref.bc
// RUN: %python %S/Inputs/run-parallel.py 8 %occ-cli %s --cl-options="-s processes.cl" --cl-options-ex=--auto-pch --auto-pch-cache=%t.cache %cfg_path --cl-device=%cl_device --output=%t.{}.bc
// RUN: cmp %t.ref.bc %t.0.bc
// RUN: cmp %t.ref.bc %t.3.bc
// RUN: cmp %t.ref.bc %t.7.bc
// RUN: ls %t.cache | FileCheck --implicit-check-not=llvmcache-autopch- %s

// CHECK: llvmcache-autopch-{{[0-9a-f]+$}}
kernel void test(global int *out) { *out = 1; }
