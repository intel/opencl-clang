// The PCH is stored on disk and reused by other processes. User macros aren't
// part of the PCH, so a PCH built with one value is reused with another one.
// RUN: rm -rf %t.cache
// RUN: %occ-cli %s --cl-options="-s disk-cache.cl -DVALUE=1" --cl-options-ex=--auto-pch --auto-pch-cache=%t.cache %cfg_path --cl-device=%cl_device --output=%t.1.bc
// RUN: ls %t.cache | FileCheck --check-prefix=FILES %s
// RUN: %occ-cli %s --cl-options="-s disk-cache.cl -DVALUE=2" --cl-options-ex=--auto-pch --auto-pch-cache=%t.cache %cfg_path --cl-device=%cl_device --output=%t.2.bc
// RUN: ls %t.cache | FileCheck --check-prefix=FILES %s
// RUN: llvm-dis %t.1.bc -o - | FileCheck --check-prefix=VALUE1 %s
// RUN: llvm-dis %t.2.bc -o - | FileCheck --check-prefix=VALUE2 %s

// A corrupted cache file is ignored and replaced.
// RUN: %python -c "import glob, sys; [open(f, 'wb').write(b'x' * 100) for f in glob.glob(sys.argv[1] + '/llvmcache-autopch-*')]" %t.cache
// RUN: %occ-cli %s --cl-options="-s disk-cache.cl -DVALUE=2" --cl-options-ex=--auto-pch --auto-pch-cache=%t.cache %cfg_path --cl-device=%cl_device --output=%t.3.bc
// RUN: llvm-dis %t.3.bc -o - | FileCheck --check-prefix=VALUE2 %s
// RUN: %python -c "import glob, sys; assert all(open(f, 'rb').read() != b'x' * 100 for f in glob.glob(sys.argv[1] + '/llvmcache-autopch-*'))" %t.cache

// Different extensions need a different PCH.
// RUN: %occ-cli %s --cl-options="-s disk-cache.cl -DVALUE=1" --cl-options-ex="--auto-pch -cl-ext=-cl_khr_fp64" --auto-pch-cache=%t.cache %cfg_path --cl-device=%cl_device --output=%t.4.bc
// RUN: ls %t.cache | FileCheck --check-prefix=FILES2 %s
// RUN: llvm-dis %t.4.bc -o - | FileCheck --check-prefix=NOFP64 %s

// FILES: llvmcache-autopch-
// FILES-NOT: llvmcache-autopch-
// FILES2-COUNT-2: llvmcache-autopch-
// FILES2-NOT: llvmcache-autopch-

// VALUE1: store i32 1
// VALUE2: store i32 2
// NOFP64: store i32 -1
__kernel void test(__global int *out) {
#ifdef cl_khr_fp64
  *out = VALUE;
#else
  *out = -1;
#endif
}
