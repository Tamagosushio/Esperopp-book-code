#include "epp/codegen/llvm_ir.h"

#include <stdexcept>
#include <llvm/Support/raw_ostream.h>

#include <string>

#include "llvm_module.h"

namespace epp::codegen {

std::string GenerateLlvmIr(
  const ir::Program& program,
  CodegenOptions options
) {
  llvm::LLVMContext context;
  const auto module = detail::CreateModule(program, context, options);
  detail::VerifyModule(*module);
  std::string text;
  llvm::raw_string_ostream output{text};
  module->print(output, nullptr);
  output.flush();
  return text;
}


} // namespace epp::codegen
