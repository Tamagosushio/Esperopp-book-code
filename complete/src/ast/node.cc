#include "epp/ast/node.h"

#include <cstddef>
#include <stdexcept>
#include <utility>

namespace epp::ast {

NodeId Ast::AddNode(Node node) {
  const NodeId node_id{nodes_.size()};
  nodes_.push_back(std::move(node));
  return node_id;
}

const Node& Ast::GetNode(NodeId node_id) const {
  return nodes_.at(node_id.index);
}

std::size_t Ast::NodeCount() const noexcept {
  return nodes_.size();
}

} // namespace epp::ast
