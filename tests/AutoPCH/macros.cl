// The PCH has the macros of the command line that its headers mention, and
// the compilations that differ only in the other macros share it. The kernel
// records the macros.
// RUN: rm -rf %t && mkdir %t
// RUN: %python %S/Inputs/differential.py %t %occ-cli %s --header=%S/Inputs/macros.h %cfg_path --cl-device=%cl_device | FileCheck %s
// CHECK: 14 configurations, 9 cache files

// CONFIG: ;; -include macros.h
// No header mentions these macros, so these share the PCH of the above.
// CONFIG: -DUSER=1 ;; -include macros.h
// CONFIG: -DUSER=2 -DOTHER ;; -UNONE -include macros.h
// A header tests these macros.
// CONFIG: -DFAST ;; -include macros.h
// CONFIG: ;; -DFAST -include macros.h
// CONFIG: -DDEFAULTED=9 ;; -include macros.h
// A header defines or undefines these macros, so they are as it leaves them,
// not as the command line sets them. The first one gives a warning with a
// note on the command line, so the header isn't precompiled with it (see
// diagnostics.cl).
// CONFIG: -DFIXED=4 ;; -include macros.h
// CONFIG: ;; -UFIXED -include macros.h
// CONFIG: -DREMOVED ;; -include macros.h
// So does the built-in header.
// CONFIG: -DM_PI_F=1.0f ;;
// With the extensions of the device, CL3.0 doesn't compile, so this one has no
// PCH.
// CONFIG: -cl-std=CL3.0 ;; -Ucl_khr_depth_images
// The full built-in header declares a function of this name, so it doesn't
// compile. The full header is parsed anyway, so the first PCH is the one of
// -DM_PI_F above.
// CONFIG: -Dlength=16 -cl-no-declare-builtins ;;
// The redefinition of a macro on the command line is reported, which is a
// warning on the command line.
// CONFIG: -DTWICE=1 -DTWICE=2 ;; -include macros.h
// CONFIG: -DUSER=1 -DUSER=1 ;; -include macros.h

kernel void test(global int *out) {
  int i = 0;
#ifdef STEP
  out[i++] = STEP;
  out[i++] = DEFAULTED;
#ifdef FIXED
  out[i++] = FIXED;
#endif
#endif
#ifdef REMOVED
  out[i++] = 100;
#endif
#ifdef USER
  out[i++] = 200 + USER;
#endif
#ifdef cl_khr_depth_images
  out[i++] = 300;
#endif
#ifdef TWICE
  out[i++] = 400 + TWICE;
#endif
  out[i++] = (int)(M_PI_F * 1000);
  out[i++] = (int)length((float2)(3, 4));
}
