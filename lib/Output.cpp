//===--- Output.cpp - LLVM bitcode and SPIR-V output ---------------------===//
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
#include "opencl-clang/SmallVectorStream.h"

#include "llvm/Bitcode/BitcodeWriter.h"
#include "llvm/Support/raw_ostream.h"

#ifdef USE_PREBUILT_LLVM
#include "LLVMSPIRVLib/LLVMSPIRVLib.h"
#else // USE_PREBUILT_LLVM
#include "LLVMSPIRVLib.h"
#endif // USE_PREBUILT_LLVM

#include <ostream>

using namespace llvm;

SmallVector<char> writeBitcode(const Module &M) {
  SmallVector<char> Buffer;
  raw_svector_ostream OS(Buffer);
  WriteBitcodeToFile(M, OS);
  return Buffer;
}

Expected<SmallVector<char>> writeSPIRV(Module &M,
                                       const SPIRV::TranslatorOpts &Opts) {
  SmallVector<char> Output;
  SmallVectorBuffer OutBuffer(Output);
  std::ostream Out(&OutBuffer);

  std::string ErrMsg;
  if (!writeSpirv(&M, Opts, Out, ErrMsg))
    return createStringError(inconvertibleErrorCode(), ErrMsg);

  return Output;
}
