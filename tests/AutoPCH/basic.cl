// The PCH doesn't change the generated IR, also when it's reused in memory.
// RUN: %occ-cli %s --cl-options="-s basic.cl -DVALUE=42" %cfg_path --cl-device=%cl_device --output=%t.ref.bc
// RUN: %occ-cli %s --cl-options="-s basic.cl -DVALUE=42" --cl-options-ex=--auto-pch --repeat=3 %cfg_path --cl-device=%cl_device --output=%t.pch.bc
// RUN: llvm-dis < %t.ref.bc -o %t.ref.ll
// RUN: llvm-dis < %t.pch.bc -o %t.pch.ll
// RUN: diff %t.ref.ll %t.pch.ll
// RUN: cmp %t.pch.bc %t.pch.bc.2
// RUN: FileCheck %s < %t.pch.ll

// CHECK: define {{.*}} @test
// CHECK: call {{.*}} @_Z13get_global_idj
// CHECK: store i32 42
__kernel void test(__global int *out) {
#ifdef cl_khr_fp64
  out[get_global_id(0)] = VALUE;
#endif
}
