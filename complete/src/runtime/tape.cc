#include "epp/runtime/tape.h"

#include <unistd.h>

#include <stdexcept>
#include <cstdlib>
#include <new>
#include <string_view>

#include "write_all.h"

namespace {

struct Cell {
  Cell* left = nullptr;
  Cell* right = nullptr;
  std::int64_t value = 0;
};

Cell origin;
Cell* head = &origin;
[[noreturn]] void Fail() {
  constexpr std::string_view message = "epp runtime error: tape allocation failure\n";
  static_cast<void>(epp::runtime::detail::WriteAll(
    STDERR_FILENO, message.data(), message.size(), ::write
  ));
  std::_Exit(1);
}

} // namespace

extern "C" std::int64_t epp_tape_step(
  std::int64_t value, std::uint32_t right
) {
  head->value = value;
  auto*& next = right ? head->right : head->left;
  if (!next) {
    next = new (std::nothrow) Cell;
    if (!next) {
      Fail();
    }
    (right ? next->left : next->right) = head;
  }
  head = next;
  return head->value;
}

extern "C" void epp_tape_finish() {
  while (head->left) {
    head = head->left;
  }
  while (head) {
    auto* next = head->right;
    if (head != &origin) {
      delete head;
    }
    head = next;
  }
  origin = {};
  head = &origin;
}
