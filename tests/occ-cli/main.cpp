/*****************************************************************************\

Copyright(c) Intel Corporation(2009 - 2016).

INTEL MAKES NO WARRANTY OF ANY KIND REGARDING THE CODE.THIS CODE IS
LICENSED ON AN "AS IS" BASIS AND INTEL WILL NOT PROVIDE ANY SUPPORT,
ASSISTANCE, INSTALLATION, TRAINING OR OTHER SERVICES.INTEL DOES NOT
PROVIDE ANY UPDATES, ENHANCEMENTS OR EXTENSIONS.INTEL SPECIFICALLY
DISCLAIMS ANY WARRANTY OF MERCHANTABILITY, NONINFRINGEMENT, FITNESS FOR ANY
PARTICULAR PURPOSE, OR ANY OTHER WARRANTY.Intel disclaims all liability,
including liability for infringement of any proprietary rights, relating to
use of the code.No license, express or implied, by estoppel or otherwise,
to any intellectual property rights is granted herein.

\file main.cpp

\*****************************************************************************/

#include "main.h"

#include "llvm/Support/CommandLine.h"
#include "llvm/Support/raw_ostream.h"

#include <algorithm>
#include <iostream>
#include <string>

using namespace llvm;
using namespace std;

cl::OptionCategory &getOccCliCategory() {
  static cl::OptionCategory Category("occ-cli options");
  return Category;
}

namespace {
cl::opt<string> Method("method", cl::init("compile"),
                       cl::value_desc("methodName"),
                       cl::desc("Method to run (Compile, CheckCompileOptions)"),
                       cl::cat(getOccCliCategory()));
} // namespace

int main(int argc, char *argv[]) {
  try {
    cl::HideUnrelatedOptions(getOccCliCategory());
    cl::ParseCommandLineOptions(argc, argv, "OpenCL Clang CLI\n");

    if (argc == 1) {
      cl::PrintHelpMessage(/*Hidden=*/false, /*Categorized=*/true);
      return 0;
    }

    string method = Method;
    transform(method.begin(), method.end(), method.begin(), ::tolower);

    if (method == "compile")
      return compile();
    if (method == "checkcompileoptions")
      return checkCompileOptions();

    cerr << "Undefined method " << method << "!" << endl;
    return -1;
  } catch (std::exception &e) {
    // catch std::bad_array_new_length and std::bad_alloc
    cerr << e.what() << endl;
    return -1;
  }
}
