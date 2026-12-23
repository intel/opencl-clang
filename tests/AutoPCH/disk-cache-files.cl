// Invalid cache files are ignored and replaced: empty, shorter than the
// checksum, and with a corrupted byte.
// RUN: rm -rf %t.cache
// RUN: %occ-cli %s --cl-options="-s files.cl" %cfg_path --cl-device=%cl_device --output=%t.ref.bc
// RUN: %occ-cli %s --cl-options="-s files.cl" --cl-options-ex=--auto-pch --auto-pch-cache=%t.cache %cfg_path --cl-device=%cl_device --output=%t.bc
// RUN: %python %S/Inputs/edit-cache.py %t.cache save
// RUN: %python %S/Inputs/edit-cache.py %t.cache empty
// RUN: %occ-cli %s --cl-options="-s files.cl" --cl-options-ex=--auto-pch --auto-pch-cache=%t.cache %cfg_path --cl-device=%cl_device --output=%t.empty.bc
// RUN: cmp %t.ref.bc %t.empty.bc
// RUN: %python %S/Inputs/edit-cache.py %t.cache same
// RUN: %python %S/Inputs/edit-cache.py %t.cache short
// RUN: %occ-cli %s --cl-options="-s files.cl" --cl-options-ex=--auto-pch --auto-pch-cache=%t.cache %cfg_path --cl-device=%cl_device --output=%t.short.bc
// RUN: cmp %t.ref.bc %t.short.bc
// RUN: %python %S/Inputs/edit-cache.py %t.cache same
// RUN: %python %S/Inputs/edit-cache.py %t.cache flip
// RUN: %occ-cli %s --cl-options="-s files.cl" --cl-options-ex=--auto-pch --auto-pch-cache=%t.cache %cfg_path --cl-device=%cl_device --output=%t.flip.bc
// RUN: cmp %t.ref.bc %t.flip.bc
// RUN: %python %S/Inputs/edit-cache.py %t.cache same

kernel void test(global int *out) { *out = 1; }
