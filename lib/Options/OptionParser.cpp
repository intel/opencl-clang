//===--- OptionParser.cpp - Option parsing implementation -------*- C++ -*-===//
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

#include "opencl-clang/Options/OptionParser.h"
#include "opencl-clang/BuiltInHeaders.h"
#include "opencl-clang/Options/CommandLine.h"
#include "opencl-clang/Options/Options.h"

#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/Twine.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Support/Allocator.h"
#include "llvm/Support/StringSaver.h"
#include "llvm/Support/raw_ostream.h"

#include <algorithm>
#include <atomic>

using namespace llvm;

namespace {
#ifndef OPENCL_CLANG_NATIVE_TRIPLE
#error "OPENCL_CLANG_NATIVE_TRIPLE must be defined by the build system"
#endif // OPENCL_CLANG_NATIVE_TRIPLE
const char DefaultTargetTriple[] = OPENCL_CLANG_NATIVE_TRIPLE;

// Counter used to generate unique source names.
std::atomic<int> ProgID{1};

class ParserHelper {
public:
  ParserHelper() : Saver(Alloc) {}

  opt::InputArgList parse(const char *Options) {
    SmallVector<const char *> Args;
    tokenizeCommandLine(Options, Saver, Args);
    return getOptTable().ParseArgs(Args, MissingArgIndex, MissingArgCount);
  }

  StringSaver &getSaver() { return Saver; }

  unsigned MissingArgIndex = 0;
  unsigned MissingArgCount = 0;

private:
  BumpPtrAllocator Alloc;
  StringSaver Saver;
};

// Validates a value against the accepted values declared for the option in
// Options.td (via the Values<> field). An option that declares no values
// accepts anything.
bool isSupportedValue(const opt::Arg *A) {
  auto Supported =
      getOptionValuesSplit(static_cast<OptionID>(A->getOption().getID()));
  return Supported.empty() || is_contained(Supported, A->getValue());
}

// Parses the value of the --spirv-ext= option. The expected format is a comma
// separated list of the extension names, each one prefixed by '+' or '-'.
bool parseSPIRVExtOption(StringRef Value,
                         SmallVectorImpl<SmallString<64>> &Exts) {
  SmallVector<StringRef, 32> ExtList;
  SplitString(Value, ExtList, ",");

  bool Valid = !ExtList.empty();
  for (StringRef Ext : ExtList) {
    if (Ext.size() < 2 || (Ext.front() != '+' && Ext.front() != '-')) {
      Valid = false;
      break;
    }
    Exts.emplace_back(Ext);
  }

  if (!Valid)
    errs() << "Invalid value of --spirv-ext, expected format is:\n"
           << "\t--spirv-ext=+EXT_NAME,-EXT_NAME\n";
  return Valid;
}
} // namespace

static void handleOption(const opt::Arg *A, const opt::InputArgList &ParsedArgs,
                         CompileOptions &Opts, SmallString<32> &Triple,
                         bool &CLStdSet, bool &CppStdUsed);
static void initDefaultOCLArgs(CompileOptions &Opts, StringRef OCLVersion,
                               StringRef Triple, bool CLStdSet,
                               bool CppStdUsed);
static bool handleOptionEx(StringRef Arg, CompileOptions &Opts);
static void undefOptionalCoreFeatures(CompileOptions &Opts);

bool parseCompileOptions(const char *Options, const char *OptionsEx,
                         const char *OpenCLVersion, CompileOptions &Opts) {
  Opts = {};

  ParserHelper Helper;
  opt::InputArgList ParsedArgs = Helper.parse(Options);

  Opts.SourceName = Twine(ProgID++).str();
  SmallString<32> Triple(DefaultTargetTriple);
  bool CLStdSet = false;
  bool CppStdUsed = false;

  for (const opt::Arg *A : ParsedArgs)
    handleOption(A, ParsedArgs, Opts, Triple, CLStdSet, CppStdUsed);

  initDefaultOCLArgs(Opts, OpenCLVersion, Triple, CLStdSet, CppStdUsed);

  // Add the extended options verbatim.
  SmallVector<const char *> ArgsEx;
  tokenizeCommandLine(OptionsEx, Helper.getSaver(), ArgsEx, " \t", '"',
                      /*Escape=*/'\0');
  for (StringRef Arg : ArgsEx)
    if (!handleOptionEx(Arg, Opts))
      return false;

  undefOptionalCoreFeatures(Opts);

  // Add the source name to the options as an input file.
  assert(!Opts.SourceName.empty() && "Empty source name.");
  Opts.CCArgs.push_back(Opts.SourceName);

  return true;
}

bool checkCompileOptions(const char *Options, char *UnknownOptions,
                         size_t UnknownOptionsSize) {
  ParserHelper Helper;
  opt::InputArgList ParsedArgs = Helper.parse(Options);

  // The buffer is optional, and the report is truncated to fit it.
  auto Report = [&](StringRef Str) {
    if (UnknownOptions && UnknownOptionsSize > 0) {
      std::fill_n(UnknownOptions, UnknownOptionsSize, '\0');
      std::copy_n(Str.data(), std::min(Str.size(), UnknownOptionsSize - 1),
                  UnknownOptions);
    }
    return false;
  };

  if (Helper.MissingArgCount > 0)
    return Report(ParsedArgs.getArgString(Helper.MissingArgIndex));

  // The options with an unsupported value are reported as unknown ones.
  std::string Unknown;
  for (const opt::Arg *A : ParsedArgs)
    if (A->getOption().getID() == OPT_UNKNOWN || !isSupportedValue(A))
      Unknown += A->getAsString(ParsedArgs) + ' ';
  if (!Unknown.empty())
    return Report(Unknown);

  // Input options are not supported.
  std::string Inputs;
  for (const opt::Arg *A : ParsedArgs.filtered(OPT_INPUT))
    Inputs += A->getAsString(ParsedArgs) + ' ';
  if (!Inputs.empty())
    return Report(Inputs);

  return true;
}

static void handleOption(const opt::Arg *A, const opt::InputArgList &ParsedArgs,
                         CompileOptions &Opts, SmallString<32> &Triple,
                         bool &CLStdSet, bool &CppStdUsed) {
  auto &CCArgs = Opts.CCArgs;
  auto &SourceName = Opts.SourceName;
  switch (A->getOption().getID()) {
  default:
    // Ignore the unknown options and unexpected inputs. They must not break
    // the compilation, as they may be consumed by other components. They are
    // reported separately by CheckCompileOptions.
    break;
  case OPT_w:
  case OPT_D:
  case OPT_I:
  case OPT_Werror:
  case OPT_cl_single_precision_constant:
  case OPT_cl_fp32_correctly_rounded_divide_sqrt:
  case OPT_cl_mad_enable:
  case OPT_cl_no_signed_zeros:
  case OPT_cl_uniform_work_group_size:
  case OPT_cl_unsafe_math_optimizations:
    CCArgs.emplace_back(A->getAsString(ParsedArgs));
    break;
  case OPT_cl_finite_math_only:
    CCArgs.emplace_back(A->getAsString(ParsedArgs));
    CCArgs.emplace_back("-D");
    CCArgs.emplace_back("__FINITE_MATH_ONLY__=1");
    break;
  case OPT_cl_opt_disable:
    CCArgs.emplace_back(A->getAsString(ParsedArgs));
    Opts.OptDisable = true;
    break;
  case OPT_cl_denorms_are_zero:
    CCArgs.emplace_back("-fdenormal-fp-math=preserve-sign");
    break;
  case OPT_cl_fast_relaxed_math:
    CCArgs.emplace_back(A->getAsString(ParsedArgs));
    CCArgs.emplace_back("-D");
    CCArgs.emplace_back("__FAST_RELAXED_MATH__=1");
    break;
  case OPT_cl_std:
    // An unsupported value is ignored, so the default OpenCL C version is
    // used.
    if (!isSupportedValue(A))
      break;
    CLStdSet = true;
    // Specifying -fgnu89-inline is not allowed for C++ for OpenCL.
    if (StringRef(A->getValue()).find("CLC++") == 0)
      CppStdUsed = true;
    CCArgs.emplace_back(A->getAsString(ParsedArgs));
    break;
  case OPT_s: {
    StringRef NewSourceName = A->getValue();
    if (!NewSourceName.empty()) {
      SourceName = NewSourceName;
      // Normalize path to contain forward slashes
      std::replace(SourceName.begin(), SourceName.end(), '\\', '/');
#ifdef _WIN32
      // On Windows only, normalize the file name to lower case, since LLVM
      // saves buffer names in a case-sensitive manner, while other Windows
      // tools don't.
      SourceName = SourceName.str().lower();
#endif // _WIN32
    }
    StringRef Name = SourceName;
    CCArgs.emplace_back("-main-file-name");
    CCArgs.emplace_back(Name.substr(Name.rfind('/') + 1));
    break;
  }
  case OPT_triple:
    Triple = A->getValue();
    break;
  case OPT_x:
  case OPT_target_triple:
  case OPT_spir_std:
  case OPT_cl_no_subgroup_ifp:
  case OPT_cl_kernel_arg_info:
    // For SPIR, the kernel argument info is always created. The other options
    // are ignored.
    break;
  case OPT_coverage:
  case OPT_profiling:
  case OPT_gline_tables_only:
    CCArgs.emplace_back("-debug-info-kind=line-tables-only");
    CCArgs.emplace_back("-dwarf-version=4");
    break;
  case OPT_g:
    CCArgs.emplace_back("-debug-info-kind=limited");
    CCArgs.emplace_back("-dwarf-version=4");
#ifdef _WIN32
    // Do not use column information on Windows.
    CCArgs.emplace_back("-gno-column-info");
#endif // _WIN32
    break;
  }
}

static void initDefaultOCLArgs(CompileOptions &Opts, StringRef OCLVersion,
                               StringRef Triple, bool CLStdSet,
                               bool CppStdUsed) {
  auto &CCArgs = Opts.CCArgs;
  if (!CLStdSet)
    CCArgs.emplace_back("-cl-std=CL1.2");

  CCArgs.emplace_back("-D");
  CCArgs.push_back(SmallString<32>({"__OPENCL_VERSION__=", OCLVersion}));
  CCArgs.emplace_back("-x");
  CCArgs.emplace_back("cl");

  CCArgs.emplace_back("-cl-kernel-arg-info");
  CCArgs.emplace_back("-fno-caret-diagnostics");
  CCArgs.emplace_back("-emit-llvm-bc");

  CCArgs.emplace_back("-triple");
  CCArgs.push_back(Triple);

  CCArgs.emplace_back("-isystem");
  CCArgs.emplace_back(getBuiltInHeadersPath());

  CCArgs.emplace_back("-include");
  CCArgs.emplace_back("opencl-c.h");

  // Don't optimize in the frontend
  // clang defaults to -O0, and in that mode, does not produce IR that is
  // intended to be optimized (e.g. produces 'optnone' attribute), so we are
  // using '-disable-llvm-passes' to get out the unoptimized IR.
  CCArgs.emplace_back("-disable-llvm-passes");

  // Specifying the option makes clang emit function body for functions
  // marked with inline keyword.
  if (!CppStdUsed)
    CCArgs.emplace_back("-fgnu89-inline");

  // Do not support all extensions by default. Support for a particular
  // extension should be enabled by passing a '-cl-ext' option in OptionsEx.
  CCArgs.emplace_back("-cl-ext=-all");

  // OpenCL v2.0 s6.9.u - Implicit function declaration is not supported.
  // Behavior of clang is changed and now there is only warning about
  // implicit function declarations. To be more user friendly and avoid
  // unexpected indirect function calls in BE, let's force this warning to
  // error.
  CCArgs.emplace_back("-Werror=implicit-function-declaration");
}

static void undefOptionalCoreFeatures(CompileOptions &Opts) {
  // "opencl-c-base.h" unconditionally enables a list of so-called "optional
  // core" language features. We need to undef those that aren't explicitly
  // defined within the compilation command (which would suggest that the
  // target platform supports the corresponding feature).
  static const char *const OptionalCoreFeatures[] = {
      "__opencl_c_work_group_collective_functions",
      "__opencl_c_atomic_order_seq_cst",
      "__opencl_c_atomic_scope_device",
      "__opencl_c_atomic_scope_all_devices",
      "__opencl_c_read_write_images",
  };
  for (StringRef Feature : OptionalCoreFeatures) {
    SmallString<64> Define({"-D", Feature});
    if (!is_contained(Opts.CCArgs, Define))
      Opts.CCArgs.push_back(SmallString<32>({"-D__undef_", Feature}));
  }
}

static bool handleOptionEx(StringRef Arg, CompileOptions &Opts) {
  auto &CCArgs = Opts.CCArgs;
  StringRef Opt = Arg;
  Opt.consume_front("-");
  // Support -- prefix as well.
  Opt.consume_front("-");

  if (Opt == "emit-spirv") {
    Opts.EmitSPIRV = true;
    return true;
  }

  if (Opt == "auto-pch") {
    Opts.AutoPCH = true;
    return true;
  }

  if (Opt.consume_front("spirv-ext=")) {
    // The last --spirv-ext= option overrides the previous ones.
    Opts.HasSPIRVExt = true;
    Opts.SPIRVExts.clear();
    return parseSPIRVExtOption(Opt, Opts.SPIRVExts);
  }

  if (Opt == "cl-opt-disable")
    Opts.OptDisable = true;

  CCArgs.emplace_back(Arg);
  return true;
}
