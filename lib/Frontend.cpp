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
#include "opencl-clang/AutoPCH.h"
#include "opencl-clang/BuiltInHeaders.h"

#include "clang/Basic/SourceManager.h"
#include "clang/CodeGen/CodeGenAction.h"
#include "clang/Frontend/CompilerInstance.h"
#include "clang/Frontend/TextDiagnosticPrinter.h"
#include "clang/Lex/PreprocessorOptions.h"

#include "llvm/Config/llvm-config.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/Support/raw_ostream.h"

#include <memory>

using namespace llvm;

static IntrusiveRefCntPtr<vfs::OverlayFileSystem>
getVFS(ArrayRef<FrontendSource> Sources);

// Returns true if a diagnostic at \p Loc is printed in another way with a PCH
// than without: its location is on the command line or in another buffer that
// isn't a file, where the line depends on the macros that are in the PCH.
static bool dependsOnPCH(const clang::SourceManager &SM,
                         clang::SourceLocation Loc) {
  auto DependsOnPCH = [&](clang::SourceLocation Loc) {
    clang::PresumedLoc Presumed = SM.getPresumedLoc(Loc);
    return Presumed.isValid() &&
           StringRef(Presumed.getFilename()).starts_with("<");
  };

  // A location in a macro expansion is printed with the ones of the macros.
  for (; Loc.isMacroID(); Loc = SM.getImmediateMacroCallerLoc(Loc))
    if (DependsOnPCH(SM.getSpellingLoc(Loc)))
      return true;
  return DependsOnPCH(Loc);
}

namespace {
// The printer of the build log.
struct LogPrinter : clang::TextDiagnosticPrinter {
  using TextDiagnosticPrinter::TextDiagnosticPrinter;
  bool *DependsOnPCH = nullptr;

  void HandleDiagnostic(clang::DiagnosticsEngine::Level Level,
                        const clang::Diagnostic &Info) override {
    if (Info.hasSourceManager() && Info.getLocation().isValid())
      *DependsOnPCH |=
          dependsOnPCH(Info.getSourceManager(), Info.getLocation());
    TextDiagnosticPrinter::HandleDiagnostic(Level, Info);
  }
};
} // namespace

clang::DiagnosticConsumer *createLogPrinter(raw_ostream &OS,
                                            clang::DiagnosticOptions &Opts,
                                            bool &DependsOnPCH) {
  Opts.ShowPresumedLoc = 1;
  auto *Printer = new LogPrinter(OS, &Opts);
  Printer->DependsOnPCH = &DependsOnPCH;
  return Printer;
}

// Configures \p Invocation to use \p PCH, which is made available through
// \p VFS. \p PCH must outlive the compilation. These are the settings of
// PrecompiledPreamble::AddImplicitPreamble() for an empty preamble.
static void usePCH(clang::CompilerInvocation &Invocation,
                   vfs::OverlayFileSystem &VFS, const autopch::HeaderPCH &PCH) {
  std::string Path =
      std::string(getBuiltInHeadersPath()) + "opencl-clang-auto.pch";
  auto PCHFS = makeIntrusiveRefCnt<vfs::InMemoryFileSystem>();
  PCHFS->addFileNoOwn(Path, /*ModificationTime=*/0,
                      MemoryBufferRef(PCH.Data, Path));
  VFS.pushOverlay(PCHFS);

  clang::PreprocessorOptions &PPOpts = Invocation.getPreprocessorOpts();
  PPOpts.ImplicitPCHInclude = Path;
  PPOpts.PrecompiledPreambleBytes = {0, true};
  PPOpts.DisablePCHOrModuleValidation =
      clang::DisableValidationForModuleKind::PCH;
  PPOpts.UsePredefines = false;
  // clang defines the macros of the command line after it loads the PCH, so
  // leave only the ones that aren't in it.
  PPOpts.Macros = PCH.UserMacros;
}

// Compiles the input, with an automatic PCH if \p AutoPCH is set, and
// serializes the module, printing the diagnostics to \p Log. Sets \p Retry if
// the compilation used a PCH and has to run again without it: it failed, or
// its log depends on the PCH.
static Expected<SmallVector<char>>
compile(const FrontendInput &Input, const SPIRV::TranslatorOpts *SPIRVOpts,
        bool AutoPCH, bool &Retry, std::string &Log) {
  using namespace clang;

  // The context and the PCH outlive the compiler, which refers to them.
  LLVMContext Ctx;
  autopch::HeaderPCH PCH;

  raw_string_ostream DiagStream(Log);
  bool LogDependsOnPCH = false;

  // Set up diagnostics before anything else, so that we can report any errors
  // that occur during initialization. The diagnostics engine takes ownership
  // of the printer.
  auto DiagOpts = makeIntrusiveRefCnt<DiagnosticOptions>();
  DiagnosticConsumer *DiagPrinter =
      createLogPrinter(DiagStream, *DiagOpts, LogDependsOnPCH);
  IntrusiveRefCntPtr<DiagnosticsEngine> Diags = new DiagnosticsEngine(
      IntrusiveRefCntPtr<DiagnosticIDs>(new DiagnosticIDs()), DiagOpts,
      DiagPrinter);

  CompilerInstance CI;
  CI.setDiagnostics(Diags.get());
  CI.setVerboseOutputStream(DiagStream);

  // Set up the virtual file system and the source manager.
  auto VFS = getVFS(Input.Sources);
  CI.createFileManager(VFS);
  CI.createSourceManager(CI.getFileManager());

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

  // The sources after the main file are the in-memory headers.
  if (AutoPCH)
    PCH = autopch::getPCH(CI.getInvocation(), Input.Sources.drop_front(), *VFS);
  if (PCH) {
    usePCH(CI.getInvocation(), *VFS, PCH);
    // The headers aren't parsed again, so report their diagnostics here, where
    // parsing them would.
    DiagStream << PCH.Log;
  }
  // If the PCH is used, any failure may be due to it.
  Retry = bool(PCH);

  // Compile the source code to LLVM IR.
  auto Action = std::make_unique<EmitLLVMOnlyAction>(&Ctx);
  if (!CI.ExecuteAction(*Action))
    return createStringError(inconvertibleErrorCode(),
                             "Failed to compile source code");

  auto OutputModule = Action->takeModule();
  if (!OutputModule)
    return createStringError(inconvertibleErrorCode(),
                             "Failed to take output module");
  Retry = PCH && LogDependsOnPCH;
  if (Retry)
    return createStringError(inconvertibleErrorCode(),
                             "The build log depends on the PCH");

  if (SPIRVOpts)
    return writeSPIRV(*OutputModule, *SPIRVOpts);
  return writeBitcode(*OutputModule);
}

Expected<SmallVector<char>>
compileToOutput(const FrontendInput &Input,
                const SPIRV::TranslatorOpts *SPIRVOpts, std::string &Log) {
  bool Retry = false;
  Expected<SmallVector<char>> Output =
      compile(Input, SPIRVOpts, Input.AutoPCH, Retry, Log);
  if (!Retry)
    return Output;

  // The PCH must change neither the result nor the log of a compilation, so
  // compile again without it, which also reports the errors as usual.
  consumeError(Output.takeError());
  Log.clear();
  return compile(Input, SPIRVOpts, /*AutoPCH=*/false, Retry, Log);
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
