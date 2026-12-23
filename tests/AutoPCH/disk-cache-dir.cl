// The cache directory is created if it doesn't exist.
// RUN: rm -rf %t.dir
// RUN: %occ-cli %s --cl-options-ex=--auto-pch --auto-pch-cache=%t.dir/a/b %cfg_path --cl-device=%cl_device
// RUN: ls %t.dir/a/b | FileCheck --check-prefix=FILE %s
// FILE: llvmcache-autopch-

// A cache directory that can't be created is rejected.
// RUN: rm -rf %t.file && echo > %t.file
// RUN: not %occ-cli %s --cl-options-ex=--auto-pch --auto-pch-cache=%t.file/cache %cfg_path --cl-device=%cl_device 2>&1 | FileCheck --check-prefix=CONFIG %s
// CONFIG: Failed to configure the auto-PCH cache

// A read-only cache directory only disables storing the PCH.
// UNSUPPORTED: system-windows
// RUN: rm -rf %t.ro && mkdir %t.ro && chmod 555 %t.ro
// RUN: %occ-cli %s --cl-options="-s dir.cl" %cfg_path --cl-device=%cl_device --output=%t.ref.bc
// RUN: %occ-cli %s --cl-options="-s dir.cl" --cl-options-ex=--auto-pch --auto-pch-cache=%t.ro %cfg_path --cl-device=%cl_device --output=%t.ro.bc
// RUN: chmod 755 %t.ro
// RUN: cmp %t.ref.bc %t.ro.bc

kernel void test(global int *out) { *out = 1; }
