#include "epp/frontend/analyze.h"

#include <stdexcept>
#include <utility>

namespace epp::frontend {

SourceAnalysisResult AnalyzeSource(const source::SourceFile& source) {
  const auto lex_result = lexer::LexSource(
    source.Bytes(), source.StartPosition().byte_offset
  );
  if (lex_result.error.has_value()) {
    return *lex_result.error;
  }
  ast::Ast ast;
  parser::TokenCursor cursor(lex_result.tokens);
  const auto parse_result = parser::ParseCompilationUnit(cursor, ast);
  if (const auto* error
    = std::get_if<parser::ParserError>(&parse_result)) {
    return *error;
  }
  const auto unit_id = std::get<ast::NodeId>(parse_result);
  const auto& unit = std::get<ast::CompilationUnit>(
    ast.GetNode(unit_id).data
  );
  auto program_result = sema::AnalyzeProgram(unit, ast);
  if (const auto* error = std::get_if<sema::Error>(&program_result)) {
    return *error;
  }
  return AnalyzedSource{
    std::move(ast),
    unit_id,
    std::get<sema::AnalyzedProgram>(std::move(program_result))
  };
}

} // namespace epp::frontend
