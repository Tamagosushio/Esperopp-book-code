#include "epp/sema/scope.h"

#include <stdexcept>
#include <cstddef>
#include <optional>
#include <string_view>
#include <utility>

namespace epp::sema {

ScopeStack::ScopeStack() {
  scopes_.push_back(Scope{});
}

void ScopeStack::EnterScope() {
  scopes_.push_back(Scope{});
}

bool ScopeStack::ExitScope() {
  if (scopes_.size() == 1) {
    return false;
  }
  scopes_.pop_back();
  return true;
}

std::optional<VariableSymbolId> ScopeStack::DeclareVariable(
  VariableSymbol symbol
) {
  Scope& current_scope = scopes_.back();
  for (VariableSymbolId symbol_id : current_scope.variable_ids) {
    if (variables_[symbol_id.index].normalized_identifier ==
        symbol.normalized_identifier) {
      return std::nullopt;
    }
  }
  const VariableSymbolId symbol_id{variables_.size()};
  variables_.push_back(std::move(symbol));
  current_scope.variable_ids.push_back(symbol_id);
  return symbol_id;
}

std::optional<VariableSymbolId> ScopeStack::LookupVariable(
  std::u32string_view normalized_identifier
) const {
  for (std::size_t scope_index = scopes_.size();
    scope_index > 0;
    --scope_index
  ) {
    const Scope& scope = scopes_[scope_index - 1];
    for (VariableSymbolId symbol_id : scope.variable_ids) {
      if (variables_[symbol_id.index].normalized_identifier
        == normalized_identifier) {
        return symbol_id;
      }
    }
  }
  return std::nullopt;
}

const VariableSymbol& ScopeStack::GetVariable(
  VariableSymbolId symbol_id
) const {
  return variables_.at(symbol_id.index);
}

} // namespace epp::sema
