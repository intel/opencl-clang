//===--- OptionParser.h - Option parsing implementation ---------*- C++ -*-===//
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

#ifndef OPENCL_CLANG_OPTIONS_OPTIONPARSER_H
#define OPENCL_CLANG_OPTIONS_OPTIONPARSER_H

#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/SmallVector.h"

#include <cstddef>

/// The build options of a compilation, translated for the Clang frontend.
struct CompileOptions {
  /// The frontend (-cc1) arguments, ending with the source name.
  llvm::SmallVector<llvm::SmallString<32>> CCArgs;
  /// The name of the main source file.
  llvm::SmallString<32> SourceName;
  /// The SPIR-V extensions of the last --spirv-ext= option, each prefixed by
  /// '+' or '-', if HasSPIRVExt is set.
  llvm::SmallVector<llvm::SmallString<64>> SPIRVExts;
  bool HasSPIRVExt = false;
  bool OptDisable = false;
  bool EmitSPIRV = false;
  bool AutoPCH = false;
};

/// Translates the OpenCL build options passed to the Compile() API into the
/// list of the Clang frontend (-cc1) arguments.
///
/// The application supplied options (\p Options) are parsed using the option
/// table defined in Options.td. The options unknown to opencl-clang are
/// ignored, as they may be consumed by other components (e.g. the backend).
/// The extra options supplied by the runtime (\p OptionsEx) are passed to the
/// Clang frontend verbatim, except for the opencl-clang specific ones. Returns
/// false if the options are invalid.
bool parseCompileOptions(const char *Options, const char *OptionsEx,
                         const char *OpenCLVersion, CompileOptions &Opts);

/// Just validates the application supplied OpenCL compile options. The
/// unknown options are reported in \p UnknownOptions.
bool checkCompileOptions(const char *Options, char *UnknownOptions,
                         size_t UnknownOptionsSize);

#endif // OPENCL_CLANG_OPTIONS_OPTIONPARSER_H
