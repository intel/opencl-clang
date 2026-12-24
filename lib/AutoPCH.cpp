//===--- AutoPCH.cpp - Automatic precompiled headers ----------------------===//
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
// The PCH is built with clang's precompiled preamble machinery, using an empty
// preamble: the force-included headers are processed before the main file, so
// they end up in the PCH, while no byte of the user's source does.
//
// Macros: a -D/-U option is in the PCH, and in the cache key, only if the
// headers mention the name of its macro, so that the compilations that differ
// only in the other macros share one PCH. The PCH is built with the macros
// that the built-in headers depend on (see isPCHMacro) and comes with the
// identifiers that its preprocessor has seen; if one of them names another
// macro of the command line, the PCH is built again with that macro. clang
// defines the macros of the command line after it loads the PCH, so the ones
// that are in the PCH are removed from the compilation that uses it.
//
// Diagnostics: the log of the PCH build is kept with the PCH and added to the
// log of each compilation that uses it. Headers that give an error, or a
// diagnostic whose location is printed in another way with a PCH (see
// dependsOnPCH() in Frontend.cpp), aren't precompiled, and a compilation that
// gives such a diagnostic runs again without the PCH.
//
// The cache maps a key to a blob: the PCH, a null byte, the log, the sorted
// hashes of the identifiers (4 bytes each), the size of the log and the number
// of the hashes (8 bytes each), all little endian. clang requires the PCH to
// be aligned and null-terminated, so it's first and followed by a null byte.
// The blobs are in a process-wide in-memory cache, then, if configured, in an
// on-disk cache shared by all processes. Over their size limits, the in-memory
// cache drops the least recently used blobs, the on-disk one the least
// recently accessed files.
//
//===----------------------------------------------------------------------===//

#include "opencl-clang/AutoPCH.h"
#include "opencl-clang/BuiltInHeaders.h"

#include "clang/Basic/CharInfo.h"
#include "clang/Basic/CodeGenOptions.h"
#include "clang/Basic/Diagnostic.h"
#include "clang/Basic/DiagnosticIDs.h"
#include "clang/Basic/DiagnosticOptions.h"
#include "clang/Basic/IdentifierTable.h"
#include "clang/Frontend/CompilerInstance.h"
#include "clang/Frontend/CompilerInvocation.h"
#include "clang/Frontend/FrontendOptions.h"
#include "clang/Frontend/PrecompiledPreamble.h"
#include "clang/Lex/HeaderSearchOptions.h"
#include "clang/Lex/PPCallbacks.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Lex/PreprocessorOptions.h"
#include "clang/Serialization/PCHContainerOperations.h"

#include "llvm/ADT/Optional.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/Support/CachePruning.h"
#include "llvm/Support/DJB.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/HashBuilder.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/SHA256.h"
#include "llvm/Support/StringSaver.h"
#include "llvm/Support/raw_ostream.h"

#include <algorithm>
#include <chrono>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace llvm;
using namespace clang;

// The hash of the sources of opencl-clang, see lib/CMakeLists.txt.
extern const char OpenCLClangSourceHash[];

namespace {
constexpr uint64_t DefaultMaxDiskCacheSize = 1ULL << 30;    // 1 GiB
constexpr uint64_t DefaultMaxMemoryCacheSize = 64ULL << 20; // 64 MiB

// Size of the SHA-256 hash appended to each on-disk file to detect corruption.
constexpr size_t HashSize = 32;

// Returns the name of the macro of a -D or -U option, or an empty string if
// it isn't a plain identifier.
StringRef getMacroName(StringRef Macro) {
  StringRef Name =
      Macro.take_while([](char C) { return isAsciiIdentifierContinue(C); });
  StringRef Rest = Macro.substr(Name.size());
  if (Name.empty() || !isAsciiIdentifierStart(Name.front()) ||
      !(Rest.empty() || Rest.front() == '=' || Rest.front() == '('))
    return {};
  return Name;
}

// Returns true for the macros that the built-in headers depend on: the OpenCL
// version, extension, feature and image support ones, and the one that
// -cl-fast-relaxed-math defines.
bool isPCHMacro(StringRef Name) {
  return Name.startswith("cl_") || Name.startswith("__opencl_c_") ||
         Name.startswith("__OPENCL_") || Name == "__IMAGE_SUPPORT__" ||
         Name == "__FAST_RELAXED_MATH__" || Name.startswith("__undef_");
}

std::string computeKey(CompilerInvocation &Invocation,
                       ArrayRef<FrontendSource> Headers, StringRef HeaderId) {
  // The source hash covers the built-in headers, which are embedded.
  HashBuilder<SHA256, support::little> Hasher;
  Hasher.add(StringRef(OpenCLClangSourceHash), HeaderId);

  // The clang version.
  Hasher.add(Invocation.getModuleHash());

  // All the options, except for the ones naming the main file, which is unique
  // for each compilation.
  FrontendOptions &FEOpts = Invocation.getFrontendOpts();
  CodeGenOptions &CGOpts = Invocation.getCodeGenOpts();
  auto Inputs = std::exchange(FEOpts.Inputs, {});
  std::string MainFileName = std::exchange(CGOpts.MainFileName, {});
  SmallVector<const char *, 32> Args;
  BumpPtrAllocator Alloc;
  StringSaver Saver(Alloc);
  Invocation.generateCC1CommandLine(
      Args, [&](const Twine &Arg) { return Saver.save(Arg).data(); });
  Hasher.addRange(std::vector<std::string>(Args.begin(), Args.end()));
  FEOpts.Inputs = std::move(Inputs);
  CGOpts.MainFileName = std::move(MainFileName);

  // The header id, if any, identifies the content of the force-included
  // headers, which only OptionsEx can name.
  for (const FrontendSource &H : Headers) {
    Hasher.add(H.Filename);
    if (HeaderId.empty())
      Hasher.add(H.Data.rtrim('\0'));
  }

  return toHex(Hasher.final(), /*LowerCase=*/true);
}

struct BlobParts {
  StringRef PCH;
  StringRef Log;
  // The sorted hashes of the identifiers.
  ArrayRef<support::ulittle32_t> Identifiers;
};

// Splits a blob into its parts, or returns std::nullopt if it's malformed.
std::optional<BlobParts> splitBlob(StringRef Blob) {
  if (Blob.size() < 2 * sizeof(uint64_t) + 1)
    return std::nullopt;
  StringRef Body = Blob.drop_back(2 * sizeof(uint64_t));
  uint64_t LogSize = support::endian::read64le(Body.end());
  uint64_t NumIdentifiers =
      support::endian::read64le(Body.end() + sizeof(uint64_t));
  if (NumIdentifiers > (Body.size() - 1) / sizeof(uint32_t))
    return std::nullopt;
  Body = Body.drop_back(NumIdentifiers * sizeof(uint32_t));
  if (LogSize > Body.size() - 1)
    return std::nullopt;
  StringRef PCH = Body.drop_back(LogSize + 1);
  if (Body[PCH.size()] != '\0')
    return std::nullopt;
  return BlobParts{
      PCH, Body.take_back(LogSize),
      ArrayRef<support::ulittle32_t>(
          reinterpret_cast<const support::ulittle32_t *>(Body.end()),
          NumIdentifiers)};
}

// The in-memory LRU cache of the blobs, which deduplicates concurrent builds.
class MemoryCache {
public:
  // Returns the blob of \p Key, calling \p Load if it isn't cached. Concurrent
  // calls with the same key wait for a single \p Load, whose null result is
  // cached too.
  std::shared_ptr<const MemoryBuffer>
  getOrLoad(StringRef Key, function_ref<std::unique_ptr<MemoryBuffer>()> Load) {
    std::shared_ptr<Entry> E = getEntry(Key);
    std::call_once(E->Once, [&] {
      E->Blob = Load();
      std::lock_guard<std::mutex> Lock(Mutex);
      E->Size = Key.size() + (E->Blob ? E->Blob->getBufferSize() : 0);
      Size += E->Size;
      evictLocked();
    });
    return E->Blob;
  }

  void setMaxSize(uint64_t MaxSizeBytes) {
    std::lock_guard<std::mutex> Lock(Mutex);
    MaxSize = MaxSizeBytes;
    evictLocked();
  }

private:
  // Filled in once by the first caller.
  struct Entry {
    std::once_flag Once;
    std::shared_ptr<const MemoryBuffer> Blob;

    // Guarded by Mutex. Size is 0 until Blob is filled in, so that the entry
    // isn't evicted before.
    uint64_t LastUse = 0;
    uint64_t Size = 0;
  };

  std::shared_ptr<Entry> getEntry(StringRef Key) {
    std::lock_guard<std::mutex> Lock(Mutex);
    std::shared_ptr<Entry> &E = Entries[Key];
    if (!E)
      E = std::make_shared<Entry>();
    E->LastUse = ++UseCount;
    return E;
  }

  // Removes the least recently used entries until the cache is within its
  // size limit. A removed entry stays alive for the compilations that use it.
  void evictLocked() {
    while (Size > MaxSize) {
      auto LRU = Entries.end();
      for (auto I = Entries.begin(), E = Entries.end(); I != E; ++I)
        if (I->second->Size &&
            (LRU == E || I->second->LastUse < LRU->second->LastUse))
          LRU = I;
      Size -= LRU->second->Size;
      Entries.erase(LRU);
    }
  }

  std::mutex Mutex;
  StringMap<std::shared_ptr<Entry>> Entries;
  uint64_t Size = 0;
  uint64_t MaxSize = DefaultMaxMemoryCacheSize;
  uint64_t UseCount = 0;
};

// The on-disk cache of the blobs, shared by all processes, or no cache if
// default-constructed.
class DiskCache {
public:
  DiskCache() = default;
  DiskCache(std::string Directory, uint64_t MaxSizeBytes)
      : Directory(std::move(Directory)), MaxSizeBytes(MaxSizeBytes) {}

  // Returns the blob of \p Key, calling \p Build and storing its non-null
  // result if the file is missing or corrupted, or if there is no cache.
  std::unique_ptr<MemoryBuffer>
  getOrBuild(StringRef Key,
             function_ref<std::unique_ptr<MemoryBuffer>()> Build) const {
    if (Directory.empty())
      return Build();
    if (std::unique_ptr<MemoryBuffer> Blob = load(Key))
      return Blob;
    std::unique_ptr<MemoryBuffer> Blob = Build();
    if (Blob)
      store(Key, *Blob);
    return Blob;
  }

private:
  // Returns the blob of the file, or null if it's missing or corrupted. Only
  // the hash and the blob format are checked, see ConfigureAutoPCHDiskCache().
  std::unique_ptr<MemoryBuffer> load(StringRef Key) const {
    // Read the file instead of mapping it, as it may be replaced or pruned by
    // another process.
    std::string Path = getPath(Key);
    ErrorOr<std::unique_ptr<MemoryBuffer>> File =
        MemoryBuffer::getFile(Path, /*IsText=*/false,
                              /*RequiresNullTerminator=*/false,
                              /*IsVolatile=*/true);
    if (!File || (*File)->getBufferSize() < HashSize)
      return nullptr;

    StringRef Data = (*File)->getBuffer();
    StringRef Blob = Data.drop_back(HashSize);
    if (toStringRef(SHA256::hash(arrayRefFromStringRef(Blob))) !=
            Data.take_back(HashSize) ||
        !splitBlob(Blob))
      return nullptr;

    // Mark the file as recently used for pruneCache(), also on relatime and
    // noatime filesystems.
    int FD;
    if (!sys::fs::openFileForReadWrite(Path, FD, sys::fs::CD_OpenExisting,
                                       sys::fs::OF_None)) {
      (void)sys::fs::setLastAccessAndModificationTime(
          FD, std::chrono::system_clock::now());
      sys::Process::SafelyCloseFileDescriptor(FD);
    }
    return MemoryBuffer::getMemBufferCopy(Blob);
  }

  void store(StringRef Key, const MemoryBuffer &Blob) const {
    // Write to a temporary file and rename it, so that other processes never
    // see a partially written file. Its name is subject to pruneCache() too,
    // so that a file left behind by a crashed process is removed eventually.
    SmallString<256> TempModel(Directory);
    sys::path::append(TempModel, "llvmcache-autopch-%%%%%%%%.tmp");
    Expected<sys::fs::TempFile> Temp = sys::fs::TempFile::create(TempModel);
    if (!Temp) {
      consumeError(Temp.takeError());
      return;
    }

    bool Written;
    {
      raw_fd_ostream OS(Temp->FD, /*shouldClose=*/false);
      OS << Blob.getBuffer()
         << toStringRef(SHA256::hash(arrayRefFromStringRef(Blob.getBuffer())));
      OS.flush();
      Written = !OS.has_error();
      OS.clear_error();
    }
    if (Error E = Written ? Temp->keep(getPath(Key)) : Temp->discard())
      consumeError(std::move(E));

    // Prune after every store: by default, pruneCache() does nothing if it has
    // pruned the directory in the last 20 minutes.
    CachePruningPolicy Policy;
    Policy.Interval = std::chrono::seconds(0);
    Policy.MaxSizeBytes = MaxSizeBytes;
    (void)pruneCache(Directory, Policy);
  }

  std::string getPath(StringRef Key) const {
    // The "llvmcache-" prefix makes the file subject to pruneCache().
    SmallString<256> Path(Directory);
    sys::path::append(Path, "llvmcache-autopch-" + Key);
    return std::string(Path);
  }

  std::string Directory;
  uint64_t MaxSizeBytes = 0;
};

MemoryCache TheMemoryCache;

// Set by ConfigureAutoPCHDiskCache().
struct DiskCacheConfig {
  DiskCache Disk;
  std::string HeaderId;
};

std::mutex DiskCacheConfigMutex;
DiskCacheConfig TheDiskCacheConfig;

DiskCacheConfig getDiskCacheConfig() {
  std::lock_guard<std::mutex> Lock(DiskCacheConfigMutex);
  return TheDiskCacheConfig;
}

// Collects the identifiers that the preprocessor has seen, and finds out if
// the headers depend on more than their content, so can't be in a PCH.
struct HeaderCallbacks : PreambleCallbacks {
  std::vector<uint32_t> Identifiers;
  bool IsReproducible = true;

  // A file that isn't one of the headers may exist for the compilation.
  struct FileChecks : PPCallbacks {
    bool &IsReproducible;

    explicit FileChecks(bool &IsReproducible)
        : IsReproducible(IsReproducible) {}

    void HasInclude(SourceLocation, StringRef, bool,
                    Optional<FileEntryRef> File,
                    SrcMgr::CharacteristicKind) override {
      IsReproducible &= File.hasValue();
    }
  };

  std::unique_ptr<PPCallbacks> createPPCallbacks() override {
    return std::make_unique<FileChecks>(IsReproducible);
  }

  void AfterExecute(CompilerInstance &CI) override {
    // __DATE__ and __TIME__ are the ones of the PCH build, and the value of
    // __COUNTER__ isn't restored from a PCH that is loaded without validation.
    Preprocessor &PP = CI.getPreprocessor();
    IsReproducible &= !PP.SawDateOrTime() && PP.getCounterValue() == 0;

    for (const auto &Entry : PP.getIdentifierTable())
      Identifiers.push_back(djbHash(Entry.getKey()));
    llvm::sort(Identifiers);
    Identifiers.erase(std::unique(Identifiers.begin(), Identifiers.end()),
                      Identifiers.end());
  }
};

// Builds the blob of the PCH of the headers, or returns null if they have
// errors or can't be in a PCH.
std::unique_ptr<MemoryBuffer> buildPCH(const CompilerInvocation &Invocation,
                                       ArrayRef<FrontendSource> Headers) {
  // Only the built-in and the force-included headers are available, so that
  // the cache key determines the PCH: including any other file is an error.
  auto VFS =
      makeIntrusiveRefCnt<vfs::OverlayFileSystem>(createBuiltInHeadersFS());
  auto HeadersFS = makeIntrusiveRefCnt<vfs::InMemoryFileSystem>();
  VFS->pushOverlay(HeadersFS);
  for (const FrontendSource &H : Headers)
    HeadersFS->addFile(
        H.Filename, /*ModificationTime=*/0,
        MemoryBuffer::getMemBuffer(H.Data.rtrim('\0'), H.Filename));

  // The log of the headers, with the warning options of the invocation.
  std::string Log;
  raw_string_ostream LogStream(Log);
  bool LogDependsOnPCH = false;
  auto DiagOpts = makeIntrusiveRefCnt<DiagnosticOptions>();
  DiagnosticConsumer *Printer =
      createLogPrinter(LogStream, *DiagOpts, LogDependsOnPCH);
  auto Diags = makeIntrusiveRefCnt<DiagnosticsEngine>(
      makeIntrusiveRefCnt<DiagnosticIDs>(), DiagOpts, Printer);

  std::unique_ptr<MemoryBuffer> MainFile = MemoryBuffer::getMemBuffer("");
  HeaderCallbacks Callbacks;
  ErrorOr<PrecompiledPreamble> Preamble = PrecompiledPreamble::Build(
      Invocation, MainFile.get(),
      PreambleBounds(/*Size=*/0, /*PreambleEndsAtStartOfLine=*/true), *Diags,
      VFS, std::make_shared<PCHContainerOperations>(), /*StoreInMemory=*/true,
      Callbacks);
  // A diagnostic located on the command line would be printed in another way
  // by a compilation that parses the headers, which has all the macros there.
  if (!Preamble || Diags->hasErrorOccurred() || !Callbacks.IsReproducible ||
      LogDependsOnPCH)
    return nullptr;

  // PrecompiledPreamble doesn't expose the PCH bytes, but makes them available
  // to a compilation through a VFS. They aren't null-terminated.
  CompilerInvocation Scratch(Invocation);
  IntrusiveRefCntPtr<vfs::FileSystem> ScratchFS =
      makeIntrusiveRefCnt<vfs::InMemoryFileSystem>();
  Preamble->AddImplicitPreamble(Scratch, ScratchFS, MainFile.get());
  std::unique_ptr<MemoryBuffer> PCH = std::move(*ScratchFS->getBufferForFile(
      Scratch.getPreprocessorOpts().ImplicitPCHInclude, /*FileSize=*/-1,
      /*RequiresNullTerminator=*/false));

  std::unique_ptr<WritableMemoryBuffer> Blob =
      WritableMemoryBuffer::getNewUninitMemBuffer(
          PCH->getBufferSize() + 1 + Log.size() +
          Callbacks.Identifiers.size() * sizeof(uint32_t) +
          2 * sizeof(uint64_t));
  char *Out = copy(PCH->getBuffer(), Blob->getBufferStart());
  *Out++ = '\0';
  Out = copy(Log, Out);
  for (uint32_t Hash : Callbacks.Identifiers) {
    support::endian::write32le(Out, Hash);
    Out += sizeof(uint32_t);
  }
  support::endian::write64le(Out, Log.size());
  support::endian::write64le(Out + sizeof(uint64_t),
                             Callbacks.Identifiers.size());
  return Blob;
}

// Returns true if any include search directory outside the built-in headers
// contains a file that could shadow a built-in or force-included header.
bool hasShadowedHeader(const HeaderSearchOptions &HSOpts,
                       ArrayRef<FrontendSource> Forced, vfs::FileSystem &VFS) {
  StringRef BuiltInDir = StringRef(getBuiltInHeadersPath()).rtrim("/\\");
  auto HasShadowIn = [&](StringRef Dir) {
    if (Dir.rtrim("/\\") == BuiltInDir)
      return false;
    for (StringRef Name : getBuiltInHeaderNames()) {
      SmallString<256> Path(Dir);
      sys::path::append(Path, Name);
      if (VFS.exists(Path))
        return true;
    }
    for (const FrontendSource &H : Forced) {
      if (!sys::path::is_relative(H.Filename))
        continue;
      SmallString<256> Path(Dir);
      sys::path::append(Path, H.Filename);
      auto St = VFS.status(Path);
      if (!St)
        continue;
      auto Own = VFS.status(H.Filename);
      if (!Own || St->getUniqueID() != Own->getUniqueID())
        return true;
    }
    return false;
  };

  for (const HeaderSearchOptions::Entry &E : HSOpts.UserEntries)
    if (HasShadowIn(E.Path))
      return true;
  // #include "..." in a force-included header searches its own directory first.
  for (const FrontendSource &H : Forced) {
    StringRef Dir = sys::path::parent_path(H.Filename);
    if (HasShadowIn(Dir.empty() ? "." : Dir))
      return true;
  }
  return false;
}
} // namespace

autopch::HeaderPCH autopch::getPCH(const CompilerInvocation &Invocation,
                                   ArrayRef<FrontendSource> Headers,
                                   vfs::FileSystem &VFS) {
  CompilerInvocation PCHInvocation(Invocation);
  PreprocessorOptions &PPOpts = PCHInvocation.getPreprocessorOpts();
  const auto Macros = PPOpts.Macros;
  const DiskCacheConfig Config = getDiskCacheConfig();

  // Only the in-memory headers that -include names are in the PCH, not the
  // ones that e.g. the main file includes.
  SmallVector<FrontendSource> Forced;
  copy_if(Headers, std::back_inserter(Forced), [&](const FrontendSource &H) {
    return is_contained(PPOpts.Includes, H.Filename);
  });

  if (hasShadowedHeader(Invocation.getHeaderSearchOpts(), Forced, VFS))
    return {};

  // The macros that are in the PCH. To start with, the ones that the built-in
  // headers depend on, the ones with several options, as these depend on each
  // other, and the options that don't name a plain identifier.
  StringSet<> PCHMacros;
  StringMap<unsigned> NumOptions;
  for (const auto &Macro : Macros)
    ++NumOptions[getMacroName(Macro.first)];
  for (const auto &Macro : Macros)
    if (StringRef Name = getMacroName(Macro.first);
        Name.empty() || isPCHMacro(Name) || NumOptions[Name] > 1)
      PCHMacros.insert(Name);
  auto IsInPCH = [&](const auto &Macro) {
    return PCHMacros.contains(getMacroName(Macro.first));
  };

  for (;;) {
    PPOpts.Macros.clear();
    copy_if(Macros, std::back_inserter(PPOpts.Macros), IsInPCH);

    std::string Key = computeKey(PCHInvocation, Forced, Config.HeaderId);
    std::shared_ptr<const MemoryBuffer> Blob =
        TheMemoryCache.getOrLoad(Key, [&] {
          return Config.Disk.getOrBuild(
              Key, [&] { return buildPCH(PCHInvocation, Forced); });
        });
    if (!Blob)
      return {};
    BlobParts Parts = *splitBlob(Blob->getBuffer());

    // The headers may depend on the other macros that they mention, so get
    // the PCH that has these too. Its headers may mention more macros in turn.
    bool IsComplete = true;
    for (const auto &Macro : Macros)
      if (StringRef Name = getMacroName(Macro.first);
          std::binary_search(Parts.Identifiers.begin(), Parts.Identifiers.end(),
                             djbHash(Name)))
        IsComplete &= !PCHMacros.insert(Name).second;
    if (!IsComplete)
      continue;

    HeaderPCH PCH{Blob, Parts.PCH, Parts.Log, {}};
    copy_if(Macros, std::back_inserter(PCH.UserMacros), std::not_fn(IsInPCH));
    return PCH;
  }
}

void autopch::configureMemoryCache(uint64_t MaxSizeBytes) {
  TheMemoryCache.setMaxSize(MaxSizeBytes ? MaxSizeBytes
                                         : DefaultMaxMemoryCacheSize);
}

bool autopch::configureDiskCache(StringRef Directory, uint64_t MaxSizeBytes,
                                 StringRef HeaderId) {
  DiskCacheConfig Config{{}, HeaderId.str()};
  if (!Directory.empty()) {
    if (sys::fs::create_directories(Directory))
      return false;
    Config.Disk = DiskCache(
        Directory.str(), MaxSizeBytes ? MaxSizeBytes : DefaultMaxDiskCacheSize);
  }

  std::lock_guard<std::mutex> Lock(DiskCacheConfigMutex);
  TheDiskCacheConfig = std::move(Config);
  return true;
}
