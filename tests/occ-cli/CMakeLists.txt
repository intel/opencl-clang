set(OPENCL_CLANG_LIBRARY_NAME ${TARGET_NAME})
set(TARGET_NAME occ-cli)

set(LLVM_LINK_COMPONENTS
  Support
)

# As in lib/CMakeLists.txt: use_eh(TRUE) builds with exceptions, so do not
# reuse LLVM's precompiled headers built without them.
set(LLVM_REQUIRES_EH ON)

# LLVM_REQUIRES_EH turns on RTTI, but the llvm::cl typeinfo is only
# available if LLVM is built with RTTI.
use_rtti(FALSE)

add_llvm_executable(${TARGET_NAME}
  main.cpp
  common.cpp
  compile.cpp
  IniFiles.cpp
)

target_include_directories(${TARGET_NAME} PRIVATE
  "${OPENCL_CLANG_SOURCE_DIR}/interface"
  ${LLVM_INCLUDE_DIRS}
)

find_package(Threads REQUIRED)
target_link_libraries(${TARGET_NAME} PRIVATE ${OPENCL_CLANG_LIBRARY_NAME} Threads::Threads)
