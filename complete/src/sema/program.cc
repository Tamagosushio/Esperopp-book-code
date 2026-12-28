#include "epp/sema/program.h"

#include <stdexcept>
#include <optional>
#include <utility>

#include "epp/sema/function.h"

namespace epp::sema {

ProgramAnalysisResult AnalyzeProgram(
  const ast::CompilationUnit& compilation_unit,
  const ast::Ast& ast
) {
  FunctionTable function_table;
  static_cast<void>(function_table.DeclareFunction(FunctionSymbol{
    U"eligi", {}, std::nullopt, {}, BuiltInFunction::kOutput
  }));
  static_cast<void>(function_table.DeclareFunction(FunctionSymbol{
    U"legi", {}, BuiltInType::kString, {}, BuiltInFunction::kInput
  }));
  static_cast<void>(function_table.DeclareFunction(FunctionSymbol{
    U"longi", {BuiltInType::kString}, BuiltInType::kInteger, {},
    BuiltInFunction::kStringLength
  }));
  static_cast<void>(function_table.DeclareFunction(FunctionSymbol{
    U"literi", {BuiltInType::kString, BuiltInType::kInteger},
    BuiltInType::kCharacter, {}, BuiltInFunction::kStringCharacter
  }));
  static_cast<void>(function_table.DeclareFunction(FunctionSymbol{
    U"bendpaŝi",
    {BuiltInType::kInteger, BuiltInType::kBoolean},
    BuiltInType::kInteger,
    {},
    BuiltInFunction::kTapeStep
  }));
  std::vector<FunctionSymbolId> function_ids;
  const auto unit_result = AnalyzeCompilationUnit(
    compilation_unit, ast, function_table, &function_ids
  );
  if (unit_result) {
    return *unit_result;
  }
  const auto entry = AnalyzeEntryPoint(function_table);
  if (const auto* error = std::get_if<Error>(&entry)) {
    return *error;
  }
  return AnalyzedProgram{
    std::move(function_table),
    std::get<FunctionSymbolId>(entry),
    std::move(function_ids)
  };
}

} // namespace epp::sema
