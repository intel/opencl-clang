// RUN: %occ-cli %s --cl-options="-cl-no-declare-builtins" --cl-device=%cl_device %cfg_path --output=%t.bc
// RUN: llvm-dis %t.bc -o - | FileCheck %s

// With -cl-no-declare-builtins the full opencl-c.h is parsed, which declares
// native_sin(float). Check that the mangled builtin name is in the output.

__kernel void test(__global float *p) {
  *p = native_sin(*p);
}
// CHECK: @_Z10native_sinf
