// What the cache key consists of. Each compilation below changes one input of
// the base one: the inputs that are in the key give a new PCH file, the others
// share the base one, and an in-memory header that isn't in the PCH is used
// with its current content.
// RUN: rm -rf %t.cache
// RUN: %occ-cli %s --header=%S/Inputs/key/forced.h --header=%S/Inputs/key/app-v1/app.h --cl-options="-s key.cl -DUSER=1" --cl-options-ex="--auto-pch -include forced.h" --auto-pch-cache=%t.cache %cfg_path --cl-device=%cl_device --output=%t.base.bc
// RUN: llvm-dis %t.base.bc -o - | FileCheck -DVALUE=12 --check-prefix=OUT %s
// RUN: ls %t.cache | FileCheck --check-prefix=FILES1 %s

// Not in the key: an in-memory header that no -include names, here one that
// the main file includes. Its new content is used.
// RUN: %occ-cli %s --header=%S/Inputs/key/forced.h --header=%S/Inputs/key/app-v2/app.h --cl-options="-s key.cl -DUSER=1" --cl-options-ex="--auto-pch -include forced.h" --auto-pch-cache=%t.cache %cfg_path --cl-device=%cl_device --output=%t.app.bc
// RUN: llvm-dis %t.app.bc -o - | FileCheck -DVALUE=13 --check-prefix=OUT %s
// RUN: ls %t.cache | FileCheck --check-prefix=FILES1 %s

// Not in the key: the user macros.
// RUN: %occ-cli %s --header=%S/Inputs/key/forced.h --header=%S/Inputs/key/app-v1/app.h --cl-options="-s key.cl -DUSER=5" --cl-options-ex="--auto-pch -include forced.h" --auto-pch-cache=%t.cache %cfg_path --cl-device=%cl_device --output=%t.user.bc
// RUN: llvm-dis %t.user.bc -o - | FileCheck -DVALUE=16 --check-prefix=OUT %s
// RUN: ls %t.cache | FileCheck --check-prefix=FILES1 %s

// Not in the key: the main file.
// RUN: echo '__kernel void other(__global int *out) { *out = FORCED_VALUE; }' > %t.other.cl
// RUN: %occ-cli %t.other.cl --header=%S/Inputs/key/forced.h --header=%S/Inputs/key/app-v1/app.h --cl-options="-s other.cl -DUSER=1" --cl-options-ex="--auto-pch -include forced.h" --auto-pch-cache=%t.cache %cfg_path --cl-device=%cl_device --output=%t.other.bc
// RUN: llvm-dis %t.other.bc -o - | FileCheck -DVALUE=10 --check-prefix=OUT %s
// RUN: ls %t.cache | FileCheck --check-prefix=FILES1 %s

// In the key: the content of a force-included header.
// RUN: %occ-cli %s --header=%S/Inputs/key/forced-v2/forced.h --header=%S/Inputs/key/app-v1/app.h --cl-options="-s key.cl -DUSER=1" --cl-options-ex="--auto-pch -include forced.h" --auto-pch-cache=%t.cache %cfg_path --cl-device=%cl_device --output=%t.forced.bc
// RUN: llvm-dis %t.forced.bc -o - | FileCheck -DVALUE=22 --check-prefix=OUT %s
// RUN: ls %t.cache | FileCheck --check-prefix=FILES2 %s

// In the key: the name of a force-included header.
// RUN: %occ-cli %s --header=%S/Inputs/key/renamed.h --header=%S/Inputs/key/app-v1/app.h --cl-options="-s key.cl -DUSER=1" --cl-options-ex="--auto-pch -include renamed.h" --auto-pch-cache=%t.cache %cfg_path --cl-device=%cl_device --output=%t.renamed.bc
// RUN: llvm-dis %t.renamed.bc -o - | FileCheck -DVALUE=12 --check-prefix=OUT %s
// RUN: ls %t.cache | FileCheck --check-prefix=FILES3 %s

// In the key: the macros that the built-in headers depend on.
// RUN: %occ-cli %s --header=%S/Inputs/key/forced.h --header=%S/Inputs/key/app-v1/app.h --cl-options="-s key.cl -DUSER=1 -Dcl_test_extension" --cl-options-ex="--auto-pch -include forced.h" --auto-pch-cache=%t.cache %cfg_path --cl-device=%cl_device --output=%t.macro.bc
// RUN: ls %t.cache | FileCheck --check-prefix=FILES4 %s

// In the key: the other options (see options.cl for many more).
// RUN: %occ-cli %s --header=%S/Inputs/key/forced.h --header=%S/Inputs/key/app-v1/app.h --cl-options="-s key.cl -DUSER=1 -cl-std=CL2.0" --cl-options-ex="--auto-pch -include forced.h" --auto-pch-cache=%t.cache %cfg_path --cl-device=%cl_device --output=%t.std.bc
// RUN: ls %t.cache | FileCheck --check-prefix=FILES5 %s

// OUT: store i32 [[VALUE]]
// FILES1-COUNT-1: llvmcache-autopch-
// FILES1-NOT: llvmcache-autopch-
// FILES2-COUNT-2: llvmcache-autopch-
// FILES2-NOT: llvmcache-autopch-
// FILES3-COUNT-3: llvmcache-autopch-
// FILES3-NOT: llvmcache-autopch-
// FILES4-COUNT-4: llvmcache-autopch-
// FILES4-NOT: llvmcache-autopch-
// FILES5-COUNT-5: llvmcache-autopch-
// FILES5-NOT: llvmcache-autopch-
#include "app.h"
__kernel void test(__global int *out) { *out = FORCED_VALUE + APP_VALUE + USER; }
