// The diagnostics that are printed with a location on the command line are
// the same as without --auto-pch. The lines of the command line aren't the
// same with a PCH, so the compilations that give such a diagnostic run again
// without the PCH, and the headers that give one aren't precompiled.
// RUN: rm -rf %t && mkdir %t
// RUN: %python %S/Inputs/differential.py %t %occ-cli %s %cfg_path --cl-device=%cl_device | FileCheck %s
// CHECK: 5 configurations, 2 cache files

// CONFIG: ;;
// A note on the command line: where a macro is defined, and what it expands
// to. It's on the second line there, the first one has a macro of the PCH.
// CONFIG: -Dcl_test_macro -DUSER=1 -DREDEFINE_USER ;;
// CONFIG: -Dcl_test_macro -DUSER=1.5 ;;
// A warning on the command line: in the PCH build if the macro is in the PCH,
// which the ones without a name and the ones defined twice are.
// CONFIG: -DUSER=1 -DNO_SPACE+=1 ;;
// CONFIG: -DUSER=1 -DTWICE=1 -DTWICE=2 ;;

#ifdef REDEFINE_USER
#define USER 2
#endif

kernel void test(global int *out) {
  int i = 0;
  out[i++] = 0;
#ifdef USER
  out[i++] = USER;
#endif
}
