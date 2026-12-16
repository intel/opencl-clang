//===--- Frontend.cpp - Clang frontend wrapper implementation ---*- C++ -*-===//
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

#include "opencl-clang/Frontend.h"
#include "opencl-clang/BuiltInHeaders.h"

#include "clang/CodeGen/CodeGenAction.h"
#include "clang/Frontend/CompilerInstance.h"
#include "clang/Frontend/TextDiagnosticPrinter.h"

#include "llvm/Config/llvm-config.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/Support/raw_ostream.h"

#include <memory>

using namespace llvm;

static IntrusiveRefCntPtr<vfs::OverlayFileSystem>
getVFS(ArrayRef<FrontendSource> Sources);

Expected<SmallVector<char>>
compileToOutput(const FrontendInput &Input,
                const SPIRV::TranslatorOpts *SPIRVOpts, std::string &Log) {
  using namespace clang;

  // The context outlives the compiler, which refers to it.
  LLVMContext Ctx;

  raw_string_ostream DiagStream(Log);

  // Set up diagnostics before anything else, so that we can report any errors
  // that occur during initialization. The diagnostics engine takes ownership
  // of the printer.
#if LLVM_VERSION_MAJOR >= 21
  DiagnosticOptions DiagOpts;
  DiagOpts.ShowPresumedLoc = 1;
  auto *DiagPrinter = new TextDiagnosticPrinter(DiagStream, DiagOpts);
#else  // LLVM_VERSION_MAJOR >= 21
  auto DiagOpts = makeIntrusiveRefCnt<DiagnosticOptions>();
  DiagOpts->ShowPresumedLoc = 1;
  auto *DiagPrinter = new TextDiagnosticPrinter(DiagStream, DiagOpts.get());
#endif // LLVM_VERSION_MAJOR >= 21
  IntrusiveRefCntPtr<DiagnosticsEngine> Diags = new DiagnosticsEngine(
      IntrusiveRefCntPtr<DiagnosticIDs>(new DiagnosticIDs()), DiagOpts,
      DiagPrinter);

  CompilerInstance CI;
  CI.setDiagnostics(Diags.get());
  CI.setVerboseOutputStream(DiagStream);

  // Set up the virtual file system and the source manager.
  auto VFS = getVFS(Input.Sources);
#if LLVM_VERSION_MAJOR >= 22
  CI.setVirtualFileSystem(std::move(VFS));
  CI.createFileManager();
  CI.createSourceManager();
#else  // LLVM_VERSION_MAJOR >= 22
  CI.createFileManager(std::move(VFS));
  CI.createSourceManager(CI.getFileManager());
#endif // LLVM_VERSION_MAJOR >= 22

  // Set up the compiler invocation from user args.
  CompilerInvocation::CreateFromArgs(CI.getInvocation(), Input.Args, *Diags);

#if LLVM_VERSION_MAJOR >= 20
  ProcessWarningOptions(*Diags, CI.getDiagnosticOpts(),
                        CI.getFileManager().getVirtualFileSystem());
#else  // LLVM_VERSION_MAJOR >= 20
  ProcessWarningOptions(*Diags, CI.getDiagnosticOpts());
#endif // LLVM_VERSION_MAJOR >= 20

  if (Diags->hasErrorOccurred())
    return createStringError(inconvertibleErrorCode(),
                             "Failed to set up compiler invocation");

  // Compile the source code to LLVM IR.
  auto Action = std::make_unique<EmitLLVMOnlyAction>(&Ctx);
  if (!CI.ExecuteAction(*Action))
    return createStringError(inconvertibleErrorCode(),
                             "Failed to compile source code");

  auto OutputModule = Action->takeModule();
  if (!OutputModule)
    return createStringError(inconvertibleErrorCode(),
                             "Failed to take output module");

  if (SPIRVOpts)
    return writeSPIRV(*OutputModule, *SPIRVOpts);
  return writeBitcode(*OutputModule);
}

static IntrusiveRefCntPtr<vfs::OverlayFileSystem>
getVFS(ArrayRef<FrontendSource> Sources) {
  auto OvlFS =
      makeIntrusiveRefCnt<vfs::OverlayFileSystem>(vfs::getRealFileSystem());
  OvlFS->pushOverlay(createBuiltInHeadersFS());

  // Map memory buffers to a virtual file system
  auto MemFS = makeIntrusiveRefCnt<vfs::InMemoryFileSystem>();
  OvlFS->pushOverlay(MemFS);

  for (const auto &Src : Sources) {
    static constexpr time_t ModTime = 0;

    StringRef Data = Src.Data.rtrim('\0');
    MemFS->addFile(Src.Filename, ModTime,
                   MemoryBuffer::getMemBuffer(Data, Src.Filename));
  }

  return OvlFS;
}
