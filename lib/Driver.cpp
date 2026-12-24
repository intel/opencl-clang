//===--- Driver.cpp - OpenCL Clang Driver -----------------------*- C++ -*-===//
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

#include "opencl-clang/AutoPCH.h"
#include "opencl-clang/BinaryResult.h"
#include "opencl-clang/Frontend.h"
#include "opencl-clang/Options/OptionParser.h"

#include "opencl-clang/OpenCLClang.h"

#include "llvm/ADT/StringMap.h"
#include "llvm/Support/ManagedStatic.h"
#include "llvm/Support/TargetSelect.h"

#ifdef USE_PREBUILT_LLVM
#include "LLVMSPIRVLib/LLVMSPIRVOpts.h"
#else // USE_PREBUILT_LLVM
#include "LLVMSPIRVOpts.h"
#endif // USE_PREBUILT_LLVM

#include <algorithm>
#include <memory>
#include <optional>

#if defined _DEBUG
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <thread>
#endif

using namespace llvm;
using namespace Intel::OpenCL::ClangFE;

static SPIRV::TranslatorOpts
getSPIRVTranslatorOpts(const CompileOptions &CompileOpts);

// The LLVM libraries user is expected to call llvm_shutdown before the static
// objects are destroyed, so it is registered with atexit. This function
// mustn't be invoked from a static object constructor, from a DllMain function
// (Windows specific), or from a function w\ __attribute__ ((constructor))
// (Linux specific).
static void initializeLLVM() {
  [[maybe_unused]] static int Init = [] {
    atexit([]() { llvm::llvm_shutdown(); });
    llvm::InitializeAllTargets();
    llvm::InitializeAllAsmPrinters();
    llvm::InitializeAllAsmParsers();
    llvm::InitializeAllTargetMCs();
    return 0;
  }();
}

static bool compile(CompileOptions &Opts, const char *ProgramSource,
                    const char **InputHeaders, unsigned NumInputHeaders,
                    const char **InputHeadersNames,
                    IOCLFEBinaryResult **BinaryResult) {
  initializeLLVM();

  bool Success = false;

  // Prepare the input for the frontend action.
  SmallVector<FrontendSource> Sources;

  StringRef SourceName = Opts.SourceName;
  Sources.emplace_back(ProgramSource, SourceName);

  for (unsigned I = 0; I < NumInputHeaders; ++I)
    Sources.emplace_back(InputHeaders[I], InputHeadersNames[I]);

  auto &CCArgs = Opts.CCArgs;
  SmallVector<const char *> Args;
  Args.reserve(CCArgs.size());
  llvm::transform(CCArgs, std::back_inserter(Args),
                  [](auto &Arg) { return Arg.c_str(); });
  FrontendInput Input = {Sources, Args, Opts.AutoPCH};

  auto Result = std::make_unique<OCLFEBinaryResult>();
  Result->setIRType(IrTypeCompiledObject);
  Result->setIRName(SourceName);
  Result->setResult(CL_COMPILE_PROGRAM_FAILURE);

  // Run the Clang frontend and serialize the generated LLVM module into the
  // requested output format: SPIR-V or LLVM bitcode.
  std::string Log;
  std::optional<SPIRV::TranslatorOpts> SPIRVOpts;
  if (Opts.EmitSPIRV)
    SPIRVOpts = getSPIRVTranslatorOpts(Opts);
  auto ExpectedOutput =
      compileToOutput(Input, SPIRVOpts ? &*SPIRVOpts : nullptr, Log);

  if (ExpectedOutput) {
    Success = true;
    Result->setIRBuffer(std::move(*ExpectedOutput));
    Result->setResult(CL_SUCCESS);
  } else {
    Log.append("\n");
    Log.append(toString(ExpectedOutput.takeError()));
  }

  Result->setLog(std::move(Log));

  if (BinaryResult)
    *BinaryResult = Result.release();
  return Success;
}

// Builds the SPIR-V extensions status map from the list of the extensions
// specified by the --spirv-ext= option.
static SPIRV::TranslatorOpts::ExtensionsStatusMap
getSPIRVExtStatus(ArrayRef<SmallString<64>> SPIRVExts) {
  // Map name -> id for known extensions
  static const StringMap<SPIRV::ExtensionID> NameToID = {
#define EXT(X) {#X, SPIRV::ExtensionID::X},
#ifdef USE_PREBUILT_LLVM
#include "LLVMSPIRVLib/LLVMSPIRVExtensions.inc"
#else // USE_PREBUILT_LLVM
#include "LLVMSPIRVExtensions.inc"
#endif // USE_PREBUILT_LLVM
#undef EXT
  };

  // Set the initial state: assume that any known extension is disallowed.
  using ExtensionsStatusMap = SPIRV::TranslatorOpts::ExtensionsStatusMap;
  ExtensionsStatusMap Map;
  for (const auto &It : NameToID)
    Map[It.second] = ExtensionsStatusMap::mapped_type();

  for (StringRef Ext : SPIRVExts) {
    bool Enabled = Ext.front() == '+';
    StringRef ExtName = Ext.drop_front();

    if (ExtName == "all") {
      // Update status for all known extensions
      for (const auto &It : NameToID)
        Map[It.second] = Enabled;
      continue;
    }

    // Ignore unknown extensions, as targets may support non-standard SPIR-V
    // extensions. Do not reject them; this approach is more tolerant.
    auto It = NameToID.find(ExtName);
    if (It != NameToID.end())
      Map[It->second] = Enabled;
  }

  return Map;
}

static SPIRV::TranslatorOpts
getSPIRVTranslatorOpts(const CompileOptions &CompileOpts) {
  SPIRV::TranslatorOpts::ExtensionsStatusMap SPIRVExtStatusMap;
  if (CompileOpts.HasSPIRVExt)
    SPIRVExtStatusMap = getSPIRVExtStatus(CompileOpts.SPIRVExts);

  SPIRV::TranslatorOpts Opts(SPIRV::VersionNumber::MaximumVersion,
                             SPIRVExtStatusMap);

  if (!CompileOpts.HasSPIRVExt)
    Opts.enableAllExtensions();
  if (!CompileOpts.OptDisable)
    Opts.setMemToRegEnabled(true);
  Opts.setPreserveOCLKernelArgTypeMetadataThroughString(true);

  return Opts;
}

static void printCompileOptions(const char *Options, const char *OptionsEx,
                                const char *OpenCLVersion, const char *Source) {
#ifdef _DEBUG
  static int ID = 0;

  if (!getenv("CCLANG_OPTIONS_DIR"))
    return;

  std::string OptionsDir = getenv("CCLANG_OPTIONS_DIR");

  std::stringstream LogPath;
  LogPath << OptionsDir << "/log_" << std::this_thread::get_id() << "_" << ID
          << ".txt";
  std::cout << LogPath.str() << std::endl;

  // Creating log file
  std::ofstream LogFile(LogPath.str(), std::ios::out);

  if (!LogFile.is_open()) {
    std::cout << "[ERROR] Can't create log file" << std::endl;
    return;
  }

  LogFile << "Options=" << Options << std::endl;
  LogFile << "OptionsEx=" << OptionsEx << std::endl;
  LogFile << "OpenCLVersion=" << OpenCLVersion << std::endl;
  LogFile << Source;
  ++ID;
  LogFile.close();
#endif
}

extern "C" CC_DLL_EXPORT int
Compile(const char *ProgramSource, const char **InputHeaders,
        unsigned NumInputHeaders, const char **InputHeadersNames,
        const char * /*PCHBuffer*/, size_t /*PCHBufferSize*/,
        const char *Options, const char *OptionsEx, const char *OpenCLVersion,
        IOCLFEBinaryResult **BinaryResult) {
  // Capturing cclang compile options
  printCompileOptions(Options, OptionsEx, OpenCLVersion, ProgramSource);

  if (BinaryResult)
    *BinaryResult = nullptr;

  try {
    CompileOptions Opts;
    if (!parseCompileOptions(Options, OptionsEx, OpenCLVersion, Opts))
      return CL_INVALID_BUILD_OPTIONS;

    if (!compile(Opts, ProgramSource, InputHeaders, NumInputHeaders,
                 InputHeadersNames, BinaryResult))
      return CL_COMPILE_PROGRAM_FAILURE;
  } catch (std::bad_alloc &) {
    return CL_OUT_OF_HOST_MEMORY;
  }

  return CL_SUCCESS;
}

extern "C" CC_DLL_EXPORT bool CheckCompileOptions(const char *Options,
                                                  char *UnknownOptions,
                                                  size_t UnknownOptionsSize) {
  try {
    return checkCompileOptions(Options, UnknownOptions, UnknownOptionsSize);
  } catch (std::bad_alloc &) {
    if (UnknownOptions && UnknownOptionsSize > 0)
      std::fill_n(UnknownOptions, UnknownOptionsSize, '\0');
    return false;
  }
}

extern "C" CC_DLL_EXPORT bool
ConfigureAutoPCHDiskCache(const char *Directory,
                          unsigned long long MaxSizeBytes,
                          const char *HeaderId) {
  try {
    return autopch::configureDiskCache(Directory ? Directory : "", MaxSizeBytes,
                                       HeaderId ? HeaderId : "");
  } catch (std::bad_alloc &) {
    return false;
  }
}

extern "C" CC_DLL_EXPORT void
ConfigureAutoPCHMemoryCache(unsigned long long MaxSizeBytes) {
  autopch::configureMemoryCache(MaxSizeBytes);
}
