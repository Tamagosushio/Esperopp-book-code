#include "epp/runtime/output.h"

#include <unistd.h>

#include <stdexcept>
#include <algorithm>
#include <charconv>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <string_view>

#include "write_all.h"

namespace {

char buffer[4096];
std::size_t used = 0;

[[noreturn]] void Fail() {
  constexpr std::string_view message = "epp runtime error: output failure\n";
  static_cast<void>(epp::runtime::detail::WriteAll(
    STDERR_FILENO, message.data(), message.size(), ::write
  ));
  // pending outputの再flushや利用者の終了処理は行わない。
  std::_Exit(1);
}

void Flush() {
  if (!epp::runtime::detail::WriteAll(STDOUT_FILENO, buffer, used, ::write)) {
    Fail();
  }
  used = 0;
}

void Append(std::string_view bytes) {
  while (!bytes.empty()) {
    const auto count = std::min(bytes.size(), sizeof(buffer) - used);
    std::memcpy(buffer + used, bytes.data(), count);
    used += count;
    bytes.remove_prefix(count);
    if (used == sizeof(buffer)) {
      Flush();
    }
  }
}

} // namespace

extern "C" void epp_output_init() {
  struct sigaction action{};
  action.sa_handler = SIG_IGN;
  if (sigemptyset(&action.sa_mask) != 0 || sigaction(SIGPIPE, &action, nullptr) != 0) {
    Fail();
  }
}

extern "C" void epp_output_integer(std::int64_t value) {
  char digits[20];
  const auto result
    = std::to_chars(digits, digits + sizeof(digits), value);
  if (result.ec != std::errc{}) {
    Fail();
  }
  Append(std::string_view{
    digits, static_cast<std::size_t>(result.ptr - digits)
  });
}

extern "C" void epp_output_boolean(std::uint32_t value) {
  Append(value == 0 ? "malvera" : "vera");
}

extern "C" void epp_output_character(std::uint32_t scalar) {
  char bytes[4];
  std::size_t count;
  if (scalar <= 0x7f) {
    bytes[0] = static_cast<char>(scalar);
    count = 1;
  } else if (scalar <= 0x7ff) {
    bytes[0] = static_cast<char>(0xc0 | (scalar >> 6));
    bytes[1] = static_cast<char>(0x80 | (scalar & 0x3f));
    count = 2;
  } else if (scalar <= 0xffff && !(scalar >= 0xd800 && scalar <= 0xdfff)) {
    bytes[0] = static_cast<char>(0xe0 | (scalar >> 12));
    bytes[1] = static_cast<char>(0x80 | ((scalar >> 6) & 0x3f));
    bytes[2] = static_cast<char>(0x80 | (scalar & 0x3f));
    count = 3;
  } else if (scalar >= 0x10000 && scalar <= 0x10ffff) {
    bytes[0] = static_cast<char>(0xf0 | (scalar >> 18));
    bytes[1] = static_cast<char>(0x80 | ((scalar >> 12) & 0x3f));
    bytes[2] = static_cast<char>(0x80 | ((scalar >> 6) & 0x3f));
    bytes[3] = static_cast<char>(0x80 | (scalar & 0x3f));
    count = 4;
  } else {
    Fail();
  }
  Append(std::string_view{bytes, count});
}

extern "C" void epp_output_string(
  const std::uint32_t* scalars,
  std::uint64_t length
) {
  for (std::uint64_t i = 0; i < length; ++i) {
    epp_output_character(scalars[i]);
  }
}

extern "C" void epp_output_flush() {
  Flush();
}

extern "C" void epp_output_finish() {
  epp_output_flush();
}
