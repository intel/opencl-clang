// A compilation that runs again without the PCH gives the same output as
// without --auto-pch. Here, the note of the redefined macro is on the command
// line, which makes it run again (see diagnostics.cl), and the first run has
// compiled the function, which made the type of the structure. The second run
// makes the type under the same name.
// RUN: %occ-cli %s --cl-options="-s retry.cl -DUSER=1" --print-log %cfg_path --cl-device=%cl_device --output=%t.ref.bc > %t.ref.log 2>&1
// RUN: %occ-cli %s --cl-options="-s retry.cl -DUSER=1" --cl-options-ex=--auto-pch --print-log %cfg_path --cl-device=%cl_device --output=%t.pch.bc > %t.pch.log 2>&1
// RUN: FileCheck --check-prefix=LOG %s < %t.pch.log
// RUN: llvm-dis < %t.ref.bc > %t.ref.ll
// RUN: llvm-dis < %t.pch.bc > %t.pch.ll
// RUN: diff %t.ref.ll %t.pch.ll
// RUN: FileCheck %s < %t.pch.ll

// LOG: warning: 'USER' macro redefined
// LOG: <command line>:1:9: note: previous definition is here
// CHECK: %struct.S = type { i32, float }
// CHECK: getelementptr inbounds{{.*}} %struct.S, ptr
struct S {
  int a;
  float b;
};
int get(struct S *s) { return s->a; }
#define USER 2
__kernel void test(__global int *out) {
  struct S s = {USER, 0};
  *out = get(&s);
}
