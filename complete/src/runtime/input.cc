#include "epp/runtime/input.h"

#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <new>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "epp/runtime/output.h"
#include "epp/source/utf8.h"
#include "write_all.h"

namespace {

std::vector<std::vector<std::uint32_t>> lines;

[[noreturn]] void Fail(std::string_view message) {
  static_cast<void>(epp::runtime::detail::WriteAll(
    STDERR_FILENO, message.data(), message.size(), ::write
  ));
  std::_Exit(1);
}

std::string ReadLine() {
  std::string bytes;
  while (true) {
    char byte;
    const auto count = ::read(STDIN_FILENO, &byte, 1);
    if (count < 0 && errno == EINTR) {
      continue;
    }
    if (count < 0) {
      Fail("epp runtime error: input failure\n");
    }
    if (count == 0) {
      if (bytes.empty()) {
        Fail("epp runtime error: end of input\n");
      }
      return bytes;
    }
    if (byte == '\n') {
      if (!bytes.empty() && bytes.back() == '\r') {
        bytes.pop_back();
      }
      return bytes;
    }
    bytes.push_back(byte);
  }
}

} // namespace

extern "C" void epp_input_line(
  const std::uint32_t** scalars,
  std::uint64_t* length
) {
  epp_output_flush();
  try {
    const std::string bytes = ReadLine();
    std::vector<std::uint32_t> values;
    std::size_t offset = 0;
    while (offset < bytes.size()) {
      const auto decoded = epp::source::DecodeUtf8Scalar(bytes, offset);
      if (!decoded) {
        Fail("epp runtime error: invalid UTF-8 input\n");
      }
      values.push_back(static_cast<std::uint32_t>(decoded->value));
      offset += decoded->byte_count;
    }
    lines.push_back(std::move(values));
    *scalars = lines.back().data();
    *length = static_cast<std::uint64_t>(lines.back().size());
  } catch (const std::bad_alloc&) {
    Fail("epp runtime error: input allocation failure\n");
  } catch (const std::length_error&) {
    Fail("epp runtime error: input allocation failure\n");
  }
}

extern "C" void epp_input_finish() {
  lines.clear();
}
