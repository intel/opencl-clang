//===--- OptionParserTest.cpp - Option parser tests -------------*- C++ -*-===//
//
// Copyright (c) Intel Corporation (2026).
//
// INTEL MAKES NO WARRANTY OF ANY KIND REGARDING THE CODE. THIS CODE IS
// LICENSED ON AN "AS IS" BASIS AND INTEL WILL NOT PROVIDE ANY SUPPORT,
// ASSISTANCE, INSTALLATION, TRAINING OR OTHER SERVICES. INTEL DOES NOT
// PROVIDE ANY UPDATES, ENHANCEMENTS OR EXTENSIONS. INTEL SPECIFICALLY
// DISCLAIMS ANY WARRANTY OF MERCHANTABILITY, NONINFRINGEMENT, FITNESS FOR ANY
// PARTICULAR PURPOSE, OR ANY OTHER WARRANTY. Intel disclaims all liability,
// including liability for infringement of any proprietary rights, relating to
// use of the code. No license, express or implied, by estoppel or otherwise,
// to any intellectual property rights is granted herein.
//
//===----------------------------------------------------------------------===//

// Unit tests for the option parser (opencl-clang/Options/OptionParser.h): the
// translation of the OpenCL build options into the Clang frontend arguments,
// and the validation of the application supplied options.

#include "opencl-clang/Options/OptionParser.h"

#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/Twine.h"
#include "gtest/gtest.h"

using namespace llvm;

namespace {

using ArgsT = SmallVectorImpl<SmallString<32>>;

bool contains(const ArgsT &Args, StringRef Arg) {
  return is_contained(Args, Arg);
}

// Returns true if the argument \p Arg is directly followed by \p Value.
bool containsPair(const ArgsT &Args, StringRef Arg, StringRef Value) {
  for (size_t I = 0; I + 1 < Args.size(); ++I)
    if (Args[I] == Arg && Args[I + 1] == Value)
      return true;
  return false;
}

// ---------------------------------------------------------------------------
// Default arguments
// ---------------------------------------------------------------------------

TEST(OptionParser, DefaultArgs) {
  CompileOptions Opts;
  ASSERT_TRUE(parseCompileOptions("", "", "120", Opts));
  auto &Args = Opts.CCArgs;

  EXPECT_TRUE(containsPair(Args, "-D", "__OPENCL_VERSION__=120"));
  EXPECT_TRUE(containsPair(Args, "-x", "cl"));
  EXPECT_TRUE(containsPair(Args, "-triple", OPENCL_CLANG_NATIVE_TRIPLE));
  EXPECT_TRUE(containsPair(Args, "-isystem", "/mock-include/opencl-clang/"));
  EXPECT_TRUE(containsPair(Args, "-include", "opencl-c.h"));
  EXPECT_TRUE(contains(Args, "-cl-kernel-arg-info"));
  EXPECT_TRUE(contains(Args, "-fno-caret-diagnostics"));
  EXPECT_TRUE(contains(Args, "-disable-llvm-passes"));
  EXPECT_TRUE(contains(Args, "-fgnu89-inline"));
  EXPECT_TRUE(contains(Args, "-Werror=implicit-function-declaration"));

  // OpenCL C 1.2 is used by default and all the extensions are disabled.
  EXPECT_TRUE(contains(Args, "-cl-std=CL1.2"));
  EXPECT_TRUE(contains(Args, "-cl-ext=-all"));

  EXPECT_FALSE(Opts.EmitSPIRV);
  EXPECT_FALSE(Opts.AutoPCH);
  EXPECT_FALSE(Opts.OptDisable);
  EXPECT_FALSE(Opts.HasSPIRVExt);
}

TEST(OptionParser, OptionalCoreFeaturesAreUndefined) {
  CompileOptions Opts;
  ASSERT_TRUE(
      parseCompileOptions("-cl-std=CL3.0 -D__opencl_c_read_write_images",
                          "-D__opencl_c_atomic_scope_device", "300", Opts));
  auto &Args = Opts.CCArgs;
  for (StringRef Feature : {"__opencl_c_work_group_collective_functions",
                            "__opencl_c_atomic_order_seq_cst",
                            "__opencl_c_atomic_scope_all_devices"})
    EXPECT_TRUE(contains(Args, ("-D__undef_" + Feature).str()))
        << Feature.str();
  // The features defined in the options are kept.
  EXPECT_FALSE(contains(Args, "-D__undef___opencl_c_read_write_images"));
  EXPECT_FALSE(contains(Args, "-D__undef___opencl_c_atomic_scope_device"));
}

TEST(OptionParser, SourceNameIsTheLastArgument) {
  CompileOptions Opts;
  ASSERT_TRUE(parseCompileOptions("", "-DFOO", "120", Opts));
  ASSERT_FALSE(Opts.CCArgs.empty());
  EXPECT_EQ(Opts.CCArgs.back(), Opts.SourceName);
}

TEST(OptionParser, SourceNamesAreUnique) {
  CompileOptions Opts1;
  CompileOptions Opts2;
  ASSERT_TRUE(parseCompileOptions("", "", "120", Opts1));
  ASSERT_TRUE(parseCompileOptions("", "", "120", Opts2));
  EXPECT_FALSE(Opts1.SourceName.empty());
  EXPECT_NE(Opts1.SourceName, Opts2.SourceName);
}

// ---------------------------------------------------------------------------
// OpenCL C version
// ---------------------------------------------------------------------------

TEST(OptionParser, SupportedClStdIsForwarded) {
  for (StringRef Std : {"CL1.1", "CL1.2", "CL2.0", "CL3.0", "CL3.1", "CLC++",
                        "CLC++1.0", "CLC++2021"}) {
    CompileOptions Opts;
    std::string Opt = ("-cl-std=" + Std).str();
    ASSERT_TRUE(parseCompileOptions(Opt.c_str(), "", "300", Opts)) << Opt;
    EXPECT_EQ(llvm::count(Opts.CCArgs, Opt), 1u) << Opt;
    EXPECT_EQ(
        llvm::count_if(Opts.CCArgs,
                       [](StringRef Arg) { return Arg.find("-cl-std=") == 0; }),
        1)
        << Opt;
  }
}

TEST(OptionParser, UnsupportedClStdIsIgnored) {
  for (const char *Opt : {"-cl-std=CL1.0", "-cl-std=CL1.3"}) {
    CompileOptions Opts;
    ASSERT_TRUE(parseCompileOptions(Opt, "", "120", Opts)) << Opt;
    EXPECT_FALSE(contains(Opts.CCArgs, Opt)) << Opt;
    EXPECT_TRUE(contains(Opts.CCArgs, "-cl-std=CL1.2")) << Opt;
  }
}

TEST(OptionParser, CppForOpenCLDisablesGNU89Inline) {
  CompileOptions Opts;
  ASSERT_TRUE(parseCompileOptions("-cl-std=CLC++2021", "", "300", Opts));
  EXPECT_FALSE(contains(Opts.CCArgs, "-fgnu89-inline"));
}

// ---------------------------------------------------------------------------
// Application supplied options
// ---------------------------------------------------------------------------

TEST(OptionParser, UnknownOptionsAreIgnored) {
  // Unknown / target-specific backend options must not fail
  // parseCompileOptions(): they are silently ignored so they can be consumed
  // elsewhere.
  CompileOptions Opts;
  ASSERT_TRUE(parseCompileOptions(
      "-cl-intel-256-GRF-per-thread -pch-cpu -cl-ext=+cl_khr_fp64 input.cl", "",
      "120", Opts));
  auto &Args = Opts.CCArgs;
  EXPECT_FALSE(contains(Args, "-cl-intel-256-GRF-per-thread"));
  EXPECT_FALSE(contains(Args, "-pch-cpu"));
  EXPECT_FALSE(contains(Args, "-cl-ext=+cl_khr_fp64"));
  EXPECT_FALSE(contains(Args, "input.cl"));
}

TEST(OptionParser, PreprocessorOptionsAreForwarded) {
  CompileOptions Opts;
  ASSERT_TRUE(parseCompileOptions(
      R"(-D FOO=1 -DBAR -D"BAZ=a b" -I /inc -I/inc2)", "", "120", Opts));
  auto &Args = Opts.CCArgs;
  EXPECT_TRUE(contains(Args, "-DFOO=1"));
  EXPECT_TRUE(contains(Args, "-DBAR"));
  EXPECT_TRUE(contains(Args, "-DBAZ=a b"));
  EXPECT_TRUE(contains(Args, "-I/inc"));
  EXPECT_TRUE(contains(Args, "-I/inc2"));
}

TEST(OptionParser, WarningOptionsAreForwarded) {
  CompileOptions Opts;
  ASSERT_TRUE(
      parseCompileOptions("-w -Werror -Wno-error=foo", "", "120", Opts));
  auto &Args = Opts.CCArgs;
  EXPECT_TRUE(contains(Args, "-w"));
  EXPECT_TRUE(contains(Args, "-Werror"));
  // Only -w and -Werror are supported, the other -W options are ignored.
  EXPECT_FALSE(contains(Args, "-Wno-error=foo"));
}

TEST(OptionParser, MathOptionsAreForwarded) {
  CompileOptions Opts;
  ASSERT_TRUE(parseCompileOptions(
      "-cl-single-precision-constant -cl-fp32-correctly-rounded-divide-sqrt "
      "-cl-mad-enable -cl-no-signed-zeros -cl-unsafe-math-optimizations "
      "-cl-finite-math-only -cl-uniform-work-group-size",
      "", "120", Opts));
  auto &Args = Opts.CCArgs;
  for (StringRef Opt :
       {"-cl-single-precision-constant",
        "-cl-fp32-correctly-rounded-divide-sqrt", "-cl-mad-enable",
        "-cl-no-signed-zeros", "-cl-unsafe-math-optimizations",
        "-cl-finite-math-only"})
    EXPECT_TRUE(contains(Args, Opt)) << Opt.str();
  EXPECT_TRUE(containsPair(Args, "-D", "__FINITE_MATH_ONLY__=1"));
}

TEST(OptionParser, DenormsAreZero) {
  CompileOptions Opts;
  ASSERT_TRUE(parseCompileOptions("-cl-denorms-are-zero", "", "120", Opts));
  EXPECT_TRUE(contains(Opts.CCArgs, "-fdenormal-fp-math=preserve-sign"));
  EXPECT_FALSE(contains(Opts.CCArgs, "-cl-denorms-are-zero"));
}

TEST(OptionParser, FastRelaxedMathDefinesMacro) {
  CompileOptions Opts;
  ASSERT_TRUE(parseCompileOptions("-cl-fast-relaxed-math", "", "120", Opts));
  auto &Args = Opts.CCArgs;
  EXPECT_TRUE(contains(Args, "-cl-fast-relaxed-math"));
  EXPECT_TRUE(containsPair(Args, "-D", "__FAST_RELAXED_MATH__=1"));
}

TEST(OptionParser, OptDisable) {
  CompileOptions Opts;
  ASSERT_TRUE(parseCompileOptions("-cl-opt-disable", "", "120", Opts));
  EXPECT_TRUE(Opts.OptDisable);
  EXPECT_TRUE(contains(Opts.CCArgs, "-cl-opt-disable"));
}

TEST(OptionParser, DebugInfo) {
  for (const char *Opt : {"-g", "-profiling"}) {
    CompileOptions Opts;
    ASSERT_TRUE(parseCompileOptions(Opt, "", "120", Opts)) << Opt;
    EXPECT_TRUE(contains(Opts.CCArgs, "-debug-info-kind=limited")) << Opt;
    EXPECT_TRUE(contains(Opts.CCArgs, "-dwarf-version=4")) << Opt;
    EXPECT_FALSE(contains(Opts.CCArgs, "-gno-column-info")) << Opt;
  }
}

TEST(OptionParser, LineTablesOnly) {
  CompileOptions Opts;
  ASSERT_TRUE(parseCompileOptions("-gline-tables-only", "", "120", Opts));
  EXPECT_TRUE(contains(Opts.CCArgs, "-debug-info-kind=line-tables-only"));
  EXPECT_TRUE(contains(Opts.CCArgs, "-dwarf-version=4"));
}

TEST(OptionParser, TripleOverride) {
  CompileOptions Opts;
  ASSERT_TRUE(
      parseCompileOptions("-triple spir-unknown-unknown", "", "120", Opts));
  EXPECT_TRUE(containsPair(Opts.CCArgs, "-triple", "spir-unknown-unknown"));
  EXPECT_EQ(llvm::count(Opts.CCArgs, "-triple"), 1u);
}

TEST(OptionParser, SourceNameOverride) {
  CompileOptions Opts;
  ASSERT_TRUE(parseCompileOptions(R"(-s "C:\path with spaces\kernel.cl")", "",
                                  "120", Opts));
#ifdef _WIN32
  EXPECT_EQ(Opts.SourceName, "c:/path with spaces/kernel.cl");
#else
  EXPECT_EQ(Opts.SourceName, "C:/path with spaces/kernel.cl");
#endif
  EXPECT_TRUE(containsPair(Opts.CCArgs, "-main-file-name", "kernel.cl"));
  EXPECT_EQ(Opts.CCArgs.back(), Opts.SourceName);
}

TEST(OptionParser, IgnoredOptions) {
  CompileOptions Opts;
  ASSERT_TRUE(parseCompileOptions("-x spir -spir-std=1.2 -cl-no-subgroup-ifp "
                                  "-cl-kernel-arg-info -target-triple spir "
                                  "-cl-uniform-work-group-size",
                                  "", "120", Opts));
  auto &Args = Opts.CCArgs;
  EXPECT_FALSE(contains(Args, "spir"));
  EXPECT_FALSE(contains(Args, "-spir-std=1.2"));
  EXPECT_FALSE(contains(Args, "-cl-no-subgroup-ifp"));
  EXPECT_FALSE(contains(Args, "-cl-uniform-work-group-size"));
  EXPECT_EQ(llvm::count(Args, "-cl-kernel-arg-info"), 1u);
  EXPECT_EQ(llvm::count(Args, "-x"), 1u);
}

TEST(OptionParser, EmitSPIRVIsIgnoredInOptions) {
  CompileOptions Opts;
  ASSERT_TRUE(parseCompileOptions("-emit-spirv", "", "120", Opts));
  EXPECT_FALSE(Opts.EmitSPIRV);
}

// ---------------------------------------------------------------------------
// Extra options supplied by the runtime
// ---------------------------------------------------------------------------

TEST(OptionParser, OptionsExAreForwardedVerbatim) {
  CompileOptions Opts;
  ASSERT_TRUE(parseCompileOptions(
      "", R"(-cl-ext=-all,+cl_khr_fp64 -foo -I C:\dir\ "-DSTR=a b")", "120",
      Opts));
  auto &Args = Opts.CCArgs;
  EXPECT_TRUE(contains(Args, "-cl-ext=-all,+cl_khr_fp64"));
  EXPECT_TRUE(contains(Args, "-foo"));
  EXPECT_TRUE(containsPair(Args, "-I", R"(C:\dir\)"));
  EXPECT_TRUE(contains(Args, "-DSTR=a b"));
}

TEST(OptionParser, EmitSPIRV) {
  for (const char *Opt : {"-emit-spirv", "--emit-spirv"}) {
    CompileOptions Opts;
    ASSERT_TRUE(parseCompileOptions("", Opt, "120", Opts)) << Opt;
    EXPECT_TRUE(Opts.EmitSPIRV) << Opt;
    EXPECT_FALSE(contains(Opts.CCArgs, Opt)) << Opt;
  }
}

TEST(OptionParser, AutoPCH) {
  for (const char *Opt : {"-auto-pch", "--auto-pch"}) {
    CompileOptions Opts;
    ASSERT_TRUE(parseCompileOptions("", Opt, "120", Opts)) << Opt;
    EXPECT_TRUE(Opts.AutoPCH) << Opt;
    EXPECT_FALSE(contains(Opts.CCArgs, Opt)) << Opt;
  }
}

TEST(OptionParser, OptDisableInOptionsEx) {
  CompileOptions Opts;
  ASSERT_TRUE(parseCompileOptions("", "-cl-opt-disable", "120", Opts));
  EXPECT_TRUE(Opts.OptDisable);
  EXPECT_TRUE(contains(Opts.CCArgs, "-cl-opt-disable"));
}

TEST(OptionParser, SPIRVExt) {
  CompileOptions Opts;
  ASSERT_TRUE(parseCompileOptions("", "--spirv-ext=+SPV_KHR_foo,-SPV_KHR_bar",
                                  "120", Opts));
  EXPECT_TRUE(Opts.HasSPIRVExt);
  auto &Exts = Opts.SPIRVExts;
  ASSERT_EQ(Exts.size(), 2u);
  EXPECT_EQ(Exts[0], "+SPV_KHR_foo");
  EXPECT_EQ(Exts[1], "-SPV_KHR_bar");
  for (StringRef Arg : Opts.CCArgs)
    EXPECT_FALSE(Arg.contains("spirv-ext")) << Arg.str();
}

TEST(OptionParser, LastSPIRVExtWins) {
  CompileOptions Opts;
  ASSERT_TRUE(parseCompileOptions(
      "", "--spirv-ext=+all -spirv-ext=-SPV_KHR_bar", "120", Opts));
  auto &Exts = Opts.SPIRVExts;
  ASSERT_EQ(Exts.size(), 1u);
  EXPECT_EQ(Exts[0], "-SPV_KHR_bar");
}

TEST(OptionParser, InvalidSPIRVExtIsRejected) {
  for (const char *Opt :
       {"--spirv-ext=", "--spirv-ext=SPV_KHR_foo", "--spirv-ext=+"}) {
    CompileOptions Opts;
    EXPECT_FALSE(parseCompileOptions("", Opt, "120", Opts)) << Opt;
  }
}

// ---------------------------------------------------------------------------
// check()
// ---------------------------------------------------------------------------

TEST(OptionParser, CheckAcceptsKnownOptions) {
  char UnknownOptions[256] = {};
  EXPECT_TRUE(checkCompileOptions("-cl-std=CL3.1 -cl-mad-enable -D FOO -I /inc "
                                  "-Werror -spir-std=1.2",
                                  UnknownOptions, sizeof(UnknownOptions)));
}

TEST(OptionParser, CheckReportsUnknownOptions) {
  char UnknownOptions[256] = {};
  EXPECT_FALSE(checkCompileOptions("-cl-mad-enable -foo -cl-std=CL1.3 -bar",
                                   UnknownOptions, sizeof(UnknownOptions)));
  EXPECT_STREQ(UnknownOptions, "-foo -cl-std=CL1.3 -bar ");
}

TEST(OptionParser, CheckReportsInputs) {
  char UnknownOptions[256] = {};
  EXPECT_FALSE(checkCompileOptions("-cl-mad-enable input.cl", UnknownOptions,
                                   sizeof(UnknownOptions)));
  EXPECT_STREQ(UnknownOptions, "input.cl ");
}

TEST(OptionParser, CheckReportsMissingArgument) {
  char UnknownOptions[256] = {};
  EXPECT_FALSE(checkCompileOptions("-cl-mad-enable -s", UnknownOptions,
                                   sizeof(UnknownOptions)));
  EXPECT_STREQ(UnknownOptions, "-s");
}

TEST(OptionParser, CheckTruncatesTheReport) {
  char UnknownOptions[5];
  EXPECT_FALSE(
      checkCompileOptions("-foobar", UnknownOptions, sizeof(UnknownOptions)));
  EXPECT_STREQ(UnknownOptions, "-foo");
}

} // namespace
