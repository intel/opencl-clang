// Errors are reported the same way with --auto-pch.
// RUN: not %occ-cli %s --cl-options="-s errors.cl" %cfg_path --cl-device=%cl_device > %t.ref.txt 2>&1
// RUN: not %occ-cli %s --cl-options="-s errors.cl" --cl-options-ex=--auto-pch %cfg_path --cl-device=%cl_device > %t.pch.txt 2>&1
// RUN: FileCheck %s < %t.pch.txt
// RUN: %python -c "import sys; a, b = (open(f).read().replace('--auto-pch', '') for f in sys.argv[1:]); assert a.split() == b.split(), (a, b)" %t.ref.txt %t.pch.txt

// CHECK: error: use of undeclared identifier 'undeclared'
// CHECK-NOT: error:
__kernel void test(__global int *out) { *out = undeclared; }
