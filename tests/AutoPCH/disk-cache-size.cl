// The cache is pruned to its size limit. A PCH is bigger than 1 KB, so none is
// kept, but the compilation works.
// RUN: rm -rf %t.cache
// RUN: %occ-cli %s --cl-options="-s size.cl" %cfg_path --cl-device=%cl_device --output=%t.ref.bc
// RUN: %occ-cli %s --cl-options="-s size.cl" --cl-options-ex=--auto-pch --auto-pch-cache=%t.cache --auto-pch-cache-size=1000 %cfg_path --cl-device=%cl_device --output=%t.bc
// RUN: cmp %t.ref.bc %t.bc
// RUN: ls %t.cache | FileCheck %s

// So is it by every compilation that stores a PCH, here one of another key.
// RUN: %occ-cli %s --cl-options="-s size.cl -cl-std=CL2.0" --cl-options-ex=--auto-pch --auto-pch-cache=%t.cache --auto-pch-cache-size=1000 %cfg_path --cl-device=%cl_device --output=%t.cl20.bc
// RUN: ls %t.cache | FileCheck %s

// Reading a cached PCH updates its access time so pruning stays LRU even on
// relatime/noatime filesystems (where a read within 24h does not update atime).
// RUN: rm -rf %t.lru
// RUN: %occ-cli %s --cl-options="-s size.cl" --cl-options-ex=--auto-pch --auto-pch-cache=%t.lru %cfg_path --cl-device=%cl_device --output=%t.lru1.bc
// RUN: %python -c "import glob, os, time; t = int(time.time()) - 60; [os.utime(p, (t, t)) for p in glob.glob(r'%t.lru/llvmcache-autopch-*')]"
// RUN: %occ-cli %s --cl-options="-s size.cl" --cl-options-ex=--auto-pch --auto-pch-cache=%t.lru %cfg_path --cl-device=%cl_device --output=%t.lru2.bc
// RUN: %python -c "import glob, os, time; fs = glob.glob(r'%t.lru/llvmcache-autopch-*'); assert len(fs) == 1 and os.stat(fs[0]).st_atime >= time.time() - 30"

// CHECK-NOT: llvmcache-autopch-
kernel void test(global int *out) { *out = 1; }
