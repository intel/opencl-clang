//===--- Frontend.h - Clang frontend wrapper interface ----------*- C++ -*-===//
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

#ifndef OPENCL_CLANG_FRONTEND_H
#define OPENCL_CLANG_FRONTEND_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/IR/Module.h"
#include "llvm/Support/Error.h"

#include <string>

namespace clang {
class DiagnosticConsumer;
class DiagnosticOptions;
} // namespace clang
namespace llvm {
class raw_ostream;
} // namespace llvm
namespace SPIRV {
class TranslatorOpts;
} // namespace SPIRV

struct FrontendSource {
  FrontendSource(const char *Data, const char *Filename)
      : Data(Data), Filename(Filename) {}
  FrontendSource(const char *Data, llvm::StringRef Filename)
      : Data(Data), Filename(Filename) {}

  llvm::StringRef Data;
  llvm::StringRef Filename;
};

struct FrontendInput {
  llvm::ArrayRef<FrontendSource> Sources;
  llvm::ArrayRef<const char *> Args;
  /// Use an automatically built precompiled header (see AutoPCH.h).
  bool AutoPCH = false;
};

/// Creates the printer of the build log diagnostics to \p OS and sets
/// \p Opts up for it. \p Opts must outlive the printer. \p DependsOnPCH is
/// set when a diagnostic is printed in another way with a PCH than without.
clang::DiagnosticConsumer *createLogPrinter(llvm::raw_ostream &OS,
                                            clang::DiagnosticOptions &Opts,
                                            bool &DependsOnPCH);

/// Compiles \p Input and serializes the module: as SPIR-V if \p SPIRVOpts
/// isn't null, as LLVM bitcode otherwise. The diagnostics are written to
/// \p Log.
llvm::Expected<llvm::SmallVector<char>>
compileToOutput(const FrontendInput &Input,
                const SPIRV::TranslatorOpts *SPIRVOpts, std::string &Log);

/// Serializes \p M as LLVM bitcode.
llvm::SmallVector<char> writeBitcode(const llvm::Module &M);

/// Translates \p M to SPIR-V.
llvm::Expected<llvm::SmallVector<char>>
writeSPIRV(llvm::Module &M, const SPIRV::TranslatorOpts &Opts);

#endif // OPENCL_CLANG_FRONTEND_H
