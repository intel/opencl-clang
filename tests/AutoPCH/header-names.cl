// The name of a header is the only thing that --auto-pch changes in the
// output and in the build log. An in-memory header that -include names is
// found in the current directory, so it's named ./name when it's parsed,
// while clang normalizes the names that it writes to a PCH, so it's named
// name when it's loaded from one. That's the same file, and it's in memory
// only. The name is in the debug info, and in the diagnostics of the main
// file that are printed with a location in the header.
// RUN: rm -rf %t.cache
// RUN: %occ-cli %s --header=%S/Inputs/header-names.h --cl-options="-s k.cl -g" --cl-options-ex="-include header-names.h" --print-log %cfg_path --cl-device=%cl_device --output=%t.ref.bc 2> %t.ref.log
// RUN: %occ-cli %s --header=%S/Inputs/header-names.h --cl-options="-s k.cl -g" --cl-options-ex="-include header-names.h --auto-pch" --auto-pch-cache=%t.cache --print-log %cfg_path --cl-device=%cl_device --output=%t.pch.bc 2> %t.pch.log
// RUN: ls %t.cache | FileCheck --check-prefix=FILES %s
// RUN: llvm-dis < %t.ref.bc > %t.ref.ll
// RUN: llvm-dis < %t.pch.bc > %t.pch.ll

// RUN: FileCheck --check-prefix=LOG -DNAME=./header-names.h %s < %t.ref.log
// RUN: FileCheck --check-prefix=LOG -DNAME=header-names.h %s < %t.pch.log
// RUN: FileCheck --check-prefix=IR -DNAME=./header-names.h %s < %t.ref.ll
// RUN: FileCheck --check-prefix=IR -DNAME=header-names.h %s < %t.pch.ll

// Nothing else differs.
// RUN: sed "s|^\./header-names\.h|header-names.h|" %t.ref.log | diff - %t.pch.log
// RUN: sed "s|\"\./header-names\.h\"|\"header-names.h\"|" %t.ref.ll | diff - %t.pch.ll

// FILES: llvmcache-autopch-
// LOG: warning: 'HEADER_MACRO' macro redefined
// LOG: {{^}}[[NAME]]:1:9: note: previous definition is here
// LOG: warning: 'header_value' is deprecated
// LOG: {{^}}[[NAME]]:2:39: note: 'header_value' has been explicitly marked deprecated here
// IR: !DIFile(filename: "[[NAME]]"
#define HEADER_MACRO 2
__kernel void test(__global int *out) { *out = header_value() + HEADER_MACRO; }
