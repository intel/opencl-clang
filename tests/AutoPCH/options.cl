// Compilations with the options that change the PCH must not share it. The
// kernel records the macros and declarations the options affect.
// RUN: rm -rf %t && mkdir %t
// RUN: %python %S/Inputs/differential.py %t %occ-cli %s %cfg_path --cl-device=%cl_device | FileCheck %s
// CHECK: 23 configurations, 20 cache files

// CONFIG: ;;
// User macros don't change the PCH, so this one shares it with the above.
// CONFIG: -DUSER=1 ;;
// CL1.2 is the default, so this one shares the PCH too.
// CONFIG: -cl-std=CL1.2 ;;
// CONFIG: -cl-std=CL2.0 ;;
// With the extensions of the device, CL3.0 and C++ for OpenCL don't compile
// (cl_khr_fp64 without __opencl_c_fp64), so the configurations of these
// without -cl-ext have no PCH.
// CONFIG: -cl-std=CL3.0 ;;
// The optional core features that aren't enabled are undefined with
// -D__undef_<feature>, which the CL3.0 header mentions, so each of these two
// gets a second PCH with these macros.
// CONFIG: -cl-std=CL3.0 ;; -cl-ext=-all -U__IMAGE_SUPPORT__
// CONFIG: -cl-std=CL3.0 ;; -cl-ext=-all,+__opencl_c_generic_address_space,+__opencl_c_images,+__opencl_c_fp64,+cl_khr_fp64
// CONFIG: -cl-std=CLC++2021 ;;
// One of these is the native triple, the default, so it shares the PCH.
// CONFIG: -triple spir-unknown-unknown ;;
// CONFIG: -triple spir64-unknown-unknown ;;
// CONFIG: -g ;;
// CONFIG: -cl-opt-disable ;;
// CONFIG: -cl-fast-relaxed-math ;;
// The option is passed to cc1, so this one gets its own PCH, and a second one
// with -D__FINITE_MATH_ONLY__=1, which it implies and which names a predefined
// macro.
// CONFIG: -cl-finite-math-only ;;
// CONFIG: -cl-unsafe-math-optimizations ;;
// CONFIG: -cl-denorms-are-zero ;;
// CONFIG: -cl-single-precision-constant ;;
// -cl-mad-enable is passed to cc1, so this one gets its own PCH.
// CONFIG: -cl-mad-enable ;;
// The macros the built-in headers depend on are in the PCH.
// CONFIG: -D cl_khr_fp16 ;;
// CONFIG: ;; -U__IMAGE_SUPPORT__ -D__IMAGE_SUPPORT__=0
// CONFIG: ;; -U__IMAGE_SUPPORT__
// CONFIG: -cl-std=CL3.0 ;; -D__opencl_c_images
// CONFIG: -w ;;

#define XSTRINGIFY(x) #x
#define STRINGIFY(x) XSTRINGIFY(x)

__constant char version[] = STRINGIFY(__OPENCL_VERSION__ __OPENCL_C_VERSION__);
#ifdef USER
__constant char user[] = "user";
#endif

kernel void test(global float *out, global int *flags, float a, float b) {
  out[0] = sqrt(a) / b + 1.0;
  out[1] = fma(a, b, out[0]);
  out[2] = native_exp(a);
  int i = 0;
#ifdef __FAST_RELAXED_MATH__
  flags[i++] = 1;
#endif
  flags[i++] = __FINITE_MATH_ONLY__;
#ifdef __OPTIMIZE__
  flags[i++] = 2;
#endif
#ifdef __SPIR64__
  flags[i++] = 3;
#endif
#ifdef __IMAGE_SUPPORT__
  flags[i++] = 4 + __IMAGE_SUPPORT__;
#endif
#ifdef cl_khr_fp64
  flags[i++] = 6;
#endif
#ifdef cl_khr_fp16
  flags[i++] = 7;
  out[3] = vload_half(0, (global half *)out);
#endif
#ifdef __opencl_c_images
  flags[i++] = 8;
#endif
#ifdef __opencl_c_generic_address_space
  flags[i++] = 9;
  out[4] = fract(a, (float *)&out[5]);
#endif
#ifdef __OPENCL_CPP_VERSION__
  flags[i++] = 10;
#endif
  flags[i++] = (int)get_global_id(0);
}
