//===--- AutoPCH.h - Automatic precompiled headers --------------*- C++ -*-===//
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
//
// Automatic precompiled headers (the --auto-pch option): the force-included
// headers (the default OpenCL header and the in-memory headers that -include
// names) are precompiled once and reused by the compilations that have the
// same cache key. The PCH is built from these headers only, so the key
// determines its content. It's cached in memory and, with
// ConfigureAutoPCHDiskCache(), on disk.
//
// This is an optimization only: headers that can't be precompiled are parsed
// as usual, and the output and the build log are the same as without a PCH,
// but for the name of an in-memory header with a relative path that -include
// names, in the debug info and in the diagnostics located in it: ./name when
// the header is parsed, name when it's loaded from the PCH.
//
//===----------------------------------------------------------------------===//

#ifndef OPENCL_CLANG_AUTOPCH_H
#define OPENCL_CLANG_AUTOPCH_H

#include "opencl-clang/Frontend.h"

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/VirtualFileSystem.h"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace clang {
class CompilerInvocation;
} // namespace clang

namespace autopch {

/// A PCH of the force-included headers, or no PCH if Blob is null.
struct HeaderPCH {
  /// The cached blob that holds Data (the PCH) and Log.
  std::shared_ptr<const llvm::MemoryBuffer> Blob;
  llvm::StringRef Data;
  /// The diagnostics of the headers, printed as in the build log.
  llvm::StringRef Log;
  /// The -D/-U options of the compilation that aren't in the PCH, as in
  /// clang::PreprocessorOptions::Macros. The compilation that uses the PCH
  /// must have only these.
  std::vector<std::pair<std::string, bool>> UserMacros;

  explicit operator bool() const { return Blob != nullptr; }
};

/// Returns the PCH of the force-included headers of \p Invocation, from the
/// cache or built on a miss, or no PCH if they can't be precompiled. \p Headers
/// are the in-memory headers available to the compilation, of which the ones
/// named by -include are precompiled. \p VFS is the compilation's file system,
/// used to detect search paths that shadow a built-in or force-included header.
HeaderPCH getPCH(const clang::CompilerInvocation &Invocation,
                 llvm::ArrayRef<FrontendSource> Headers,
                 llvm::vfs::FileSystem &VFS);

/// Enables the on-disk cache in \p Directory, or disables it if \p Directory
/// is empty, and makes \p HeaderId part of the cache key instead of the
/// content of the force-included headers if it isn't empty. See
/// ConfigureAutoPCHDiskCache() in OpenCLClang.h.
bool configureDiskCache(llvm::StringRef Directory, uint64_t MaxSizeBytes,
                        llvm::StringRef HeaderId);

/// Sets the size limit of the in-memory cache, 0 meaning the default. See
/// ConfigureAutoPCHMemoryCache() in OpenCLClang.h.
void configureMemoryCache(uint64_t MaxSizeBytes);

} // namespace autopch

#endif // OPENCL_CLANG_AUTOPCH_H
