// The force-included in-memory headers are in the PCH, which depends on their
// content.
// RUN: rm -rf %t.cache
// RUN: %occ-cli %s --header=%S/Inputs/v1/header.h --cl-options="-s headers.cl" --cl-options-ex="--auto-pch -include header.h" --auto-pch-cache=%t.cache %cfg_path --cl-device=%cl_device --output=%t.1.bc
// RUN: %occ-cli %s --header=%S/Inputs/v2/header.h --cl-options="-s headers.cl" --cl-options-ex="--auto-pch -include header.h" --auto-pch-cache=%t.cache %cfg_path --cl-device=%cl_device --output=%t.2.bc
// RUN: llvm-dis %t.1.bc -o - | FileCheck --check-prefix=V1 %s
// RUN: llvm-dis %t.2.bc -o - | FileCheck --check-prefix=V2 %s

// A header from the real file system is never put into the PCH.
// RUN: %occ-cli %s --cl-options="-s headers.cl -DDISK" --cl-options-ex="--auto-pch -include %S/Inputs/disk.h" --auto-pch-cache=%t.cache --repeat=2 %cfg_path --cl-device=%cl_device --output=%t.3.bc
// RUN: llvm-dis %t.3.bc -o - | FileCheck --check-prefix=DISK %s

// A search path that shadows a built-in header skips the PCH instead of
// silently precompiling the embedded one. The built-in headers are searched
// first, so the result is the same as without the PCH, not 42.
// RUN: rm -rf %t.shadow %t.shadow.cache && mkdir %t.shadow
// RUN: echo '#define M_PI_F 42.0f' > %t.shadow/opencl-c-base.h
// RUN: %occ-cli %s --cl-options="-s headers.cl -DSHADOW -I %t.shadow" %cfg_path --cl-device=%cl_device --output=%t.4.ref.bc
// RUN: %occ-cli %s --cl-options="-s headers.cl -DSHADOW -I %t.shadow" --cl-options-ex="--auto-pch" --auto-pch-cache=%t.shadow.cache %cfg_path --cl-device=%cl_device --output=%t.4.bc
// RUN: cmp %t.4.ref.bc %t.4.bc
// RUN: ls %t.shadow.cache | FileCheck --allow-empty --check-prefix=EMPTY %s

// A force-included header's own directory can also shadow a built-in header
// without -I, as #include "..." searches it first.
// RUN: rm -rf %t.dirshadow %t.dirshadow.cache && mkdir %t.dirshadow
// RUN: echo '#include "opencl-c-base.h"' > %t.dirshadow/inc.h
// RUN: printf '#undef M_PI_F\n#define M_PI_F 42.0f\n' > %t.dirshadow/opencl-c-base.h
// RUN: %occ-cli %s --header=%t.dirshadow/inc.h --header=%t.dirshadow/opencl-c-base.h --cl-options="-s headers.cl -DSHADOW" --cl-options-ex="--auto-pch -include inc.h" --auto-pch-cache=%t.dirshadow.cache %cfg_path --cl-device=%cl_device --output=%t.5.bc
// RUN: llvm-dis %t.5.bc -o - | FileCheck --check-prefix=SHADOW %s
// RUN: ls %t.dirshadow.cache | FileCheck --allow-empty --check-prefix=EMPTY %s

// V1: ret i32 1
// V2: ret i32 2
// DISK: ret i32 3
// SHADOW: store i32 42
// EMPTY-NOT: llvmcache-autopch-
__kernel void test(__global int *out) {
#ifdef DISK
  *out = disk_value();
#elif defined(SHADOW)
  *out = (int)M_PI_F;
#else
  *out = header_value();
#endif
}
