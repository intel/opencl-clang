// A bare -W enables the extra warnings, as -Wextra does in clang and gcc, and
// doesn't take the next option as its value.
// RUN: not %occ-cli %s --cl-options="-W -Werror" %cfg_path --cl-device=%cl_device --output=%t.bc 2>&1 | FileCheck %s

// CHECK: error: comparison of integers of different signs
__kernel void test(__global int *out, int a, uint b) { *out = a < b; }
