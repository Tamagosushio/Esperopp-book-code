#include "epp/runtime/string.h"

#include <unistd.h>

#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <string_view>

#include "write_all.h"

namespace {

[[noreturn]] void Fail(std::string_view message) {
  static_cast<void>(epp::runtime::detail::WriteAll(
    STDERR_FILENO, message.data(), message.size(), ::write
  ));
  std::_Exit(1);
}

} // namespace

extern "C" std::int64_t epp_string_length(std::uint64_t length) {
  if (length > static_cast<std::uint64_t>(
    std::numeric_limits<std::int64_t>::max()
  )) {
    Fail("epp runtime error: string length out of range\n");
  }
  return static_cast<std::int64_t>(length);
}

extern "C" std::uint32_t epp_string_character(
  const std::uint32_t* characters,
  std::uint64_t length,
  std::int64_t index
) {
  if (index < 0 || static_cast<std::uint64_t>(index) >= length) {
    Fail("epp runtime error: string index out of range\n");
  }
  return characters[static_cast<std::uint64_t>(index)];
}
