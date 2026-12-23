//===--- BuiltInHeaders.h - Built-in OpenCL header manager ------*- C++ -*-===//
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

#ifndef OPENCL_CLANG_BUILTIN_HEADERS_H
#define OPENCL_CLANG_BUILTIN_HEADERS_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/IntrusiveRefCntPtr.h"
#include "llvm/Support/VirtualFileSystem.h"

// The OpenCL headers embedded in the library (opencl-c.h, opencl-c-base.h).

/// The include path of the built-in headers in their file system.
const char *getBuiltInHeadersPath();

/// Returns the file names of the embedded built-in headers.
llvm::ArrayRef<const char *> getBuiltInHeaderNames();

/// Creates an in-memory file system with the built-in headers.
llvm::IntrusiveRefCntPtr<llvm::vfs::InMemoryFileSystem>
createBuiltInHeadersFS();

#endif // OPENCL_CLANG_BUILTIN_HEADERS_H
