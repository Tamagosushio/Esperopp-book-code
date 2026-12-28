#include "epp/codegen/object.h"

#include <llvm/ADT/SmallVector.h>
#include <llvm/IR/LegacyPassManager.h>
#include <llvm/MC/TargetRegistry.h>
#include <llvm/Support/CodeGen.h>
#include <llvm/Support/TargetSelect.h>
#include <llvm/Support/raw_ostream.h>
#include <llvm/Target/TargetMachine.h>
#include <llvm/Target/TargetOptions.h>
#include <llvm/TargetParser/Host.h>

#include <memory>
#include <stdexcept>
#include <string>

#include "llvm_module.h"

namespace epp::codegen {

std::vector<char> GenerateObject(
  const ir::Program& program,
  CodegenOptions options
) {
  static const bool initialized =
    !llvm::InitializeNativeTarget()
    && !llvm::InitializeNativeTargetAsmPrinter();
  if (!initialized) {
    throw std::runtime_error{"native LLVM target initialization failed"};
  }

  const std::string triple = llvm::sys::getDefaultTargetTriple();
  std::string error;
  const auto* target = llvm::TargetRegistry::lookupTarget(triple, error);
  if (target == nullptr) {
    throw std::runtime_error{"LLVM target lookup failed: " + error};
  }
  const llvm::TargetOptions target_options;
  const std::unique_ptr<llvm::TargetMachine> machine{
    target->createTargetMachine(
      triple, "generic", "", target_options, llvm::Reloc::PIC_
    )
  };
  if (!machine) {
    throw std::runtime_error{"LLVM target machine creation failed"};
  }

  llvm::LLVMContext context;
  const auto module = detail::CreateModule(program, context, options);
  module->setTargetTriple(triple);
  module->setDataLayout(machine->createDataLayout());
  detail::VerifyModule(*module);

  llvm::SmallVector<char, 0> bytes;
  llvm::raw_svector_ostream output{bytes};
  llvm::legacy::PassManager passes;
  if (machine->addPassesToEmitFile(
    passes, output, nullptr, llvm::CGFT_ObjectFile
  )) {
    throw std::runtime_error{"LLVM target cannot emit object code"};
  }
  passes.run(*module);
  return std::vector<char>{bytes.begin(), bytes.end()};
}

} // namespace epp::codegen
