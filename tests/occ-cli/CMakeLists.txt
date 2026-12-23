set(OCC_CLI_TARGET_NAME occ-cli)

set(LLVM_LINK_COMPONENTS
  Support
)

# As in lib/CMakeLists.txt: use_eh(TRUE) builds with exceptions, so do not
# reuse LLVM's precompiled headers built without them.
set(LLVM_REQUIRES_EH ON)

add_llvm_executable(${OCC_CLI_TARGET_NAME}
  main.cpp
  common.cpp
  compile.cpp
  IniFiles.cpp
)

target_include_directories(${OCC_CLI_TARGET_NAME} PRIVATE
  "${OPENCL_CLANG_SOURCE_DIR}/interface"
  ${LLVM_INCLUDE_DIRS}
)

find_package(Threads REQUIRED)
target_link_libraries(${OCC_CLI_TARGET_NAME} PRIVATE ${TARGET_NAME} Threads::Threads)
