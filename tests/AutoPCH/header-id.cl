// The header id supplied by the caller is in the cache key instead of the
// content of the force-included headers.
// RUN: rm -rf %t.cache
// RUN: %occ-cli %s --header=%S/Inputs/v1/header.h --cl-options="-s header-id.cl" --cl-options-ex="--auto-pch -include header.h" --auto-pch-cache=%t.cache --auto-pch-header-id=one %cfg_path --cl-device=%cl_device --output=%t.1.bc
// RUN: llvm-dis %t.1.bc -o - | FileCheck --check-prefix=V1 %s

// The same id: the PCH of the first content is used.
// RUN: %occ-cli %s --header=%S/Inputs/v2/header.h --cl-options="-s header-id.cl" --cl-options-ex="--auto-pch -include header.h" --auto-pch-cache=%t.cache --auto-pch-header-id=one %cfg_path --cl-device=%cl_device --output=%t.2.bc
// RUN: llvm-dis %t.2.bc -o - | FileCheck --check-prefix=V1 %s
// RUN: ls %t.cache | FileCheck --check-prefix=ONE %s

// Another id: a new PCH.
// RUN: %occ-cli %s --header=%S/Inputs/v2/header.h --cl-options="-s header-id.cl" --cl-options-ex="--auto-pch -include header.h" --auto-pch-cache=%t.cache --auto-pch-header-id=two %cfg_path --cl-device=%cl_device --output=%t.3.bc
// RUN: llvm-dis %t.3.bc -o - | FileCheck --check-prefix=V2 %s
// RUN: ls %t.cache | FileCheck --check-prefix=TWO %s

// V1: ret i32 1
// V2: ret i32 2
// ONE: llvmcache-autopch-
// ONE-NOT: llvmcache-autopch-
// TWO-COUNT-2: llvmcache-autopch-
// TWO-NOT: llvmcache-autopch-
__kernel void test(__global int *out) { *out = header_value(); }
