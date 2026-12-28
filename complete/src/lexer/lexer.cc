#include "epp/lexer/lexer.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "epp/lexer/fixed_token.h"
#include "epp/source/source_range.h"
#include "epp/source/utf8.h"
#include "epp/unicode/x_system.h"

namespace epp::lexer {

namespace {

constexpr std::size_t kMaximumUnicodeEscapeDigitCount = 6;
constexpr char32_t kFirstSurrogate = 0xD800;
constexpr char32_t kLastSurrogate = 0xDFFF;
constexpr char32_t kMaximumUnicodeScalar = 0x10FFFF;

// エスケープシーケンスを読み取った結果を表す。
struct EscapeSequenceResult {
  std::size_t next_byte_offset;
  std::optional<char32_t> value;
  std::optional<LexerError> error;
};

// 引用符内の文字列を読み取った結果を表す。
struct QuotedLiteralContentsResult {
  std::u32string value;
  std::optional<LexerError> error;
};

// scalarが[lower, upper]の区間にあるか判定する。
bool IsInAsciiRange(char32_t scalar, char32_t lower, char32_t upper) {
  return lower <= scalar && scalar <= upper;
}

bool IsAsciiDigit(char32_t scalar) {
  return IsInAsciiRange(scalar, U'0', U'9');
}

bool IsLineBreak(char byte) {
  return byte == '\n' || byte == '\r';
}

bool IsWhitespace(char byte) {
  constexpr std::string_view kWhitespaceBytes = " \t\n\r\f";
  return kWhitespaceBytes.find(byte) != std::string_view::npos;
}

bool IsAsciiLetter(char32_t scalar) {
  return IsInAsciiRange(scalar, U'A', U'Z') || IsInAsciiRange(scalar, U'a', U'z');
}

bool IsEsperantoLetter(char32_t scalar) {
  constexpr std::u32string_view kPrecomposedEsperantoLetters = U"ĈĉĜĝĤĥĴĵŜŝŬŭ";
  return kPrecomposedEsperantoLetters.find(scalar) != std::u32string_view::npos;
}

bool IsIdentifierStart(char32_t scalar) {
  return IsAsciiLetter(scalar) || IsEsperantoLetter(scalar) || scalar == U'_';
}

bool IsIdentifierContinuation(char32_t scalar) {
  return IsIdentifierStart(scalar) || IsAsciiDigit(scalar);
}

bool IsAsciiHexDigit(char byte) {
  return IsAsciiDigit(byte) || IsInAsciiRange(byte, 'a', 'f') || IsInAsciiRange(byte, 'A', 'F');
}

char32_t HexDigitValue(char byte) {
  if (IsInAsciiRange(byte, '0', '9')) {
    return static_cast<char32_t>(byte - '0');
  }
  if (IsInAsciiRange(byte, 'a', 'f')) {
    return static_cast<char32_t>(byte - 'a' + 10);
  }
  return static_cast<char32_t>(byte - 'A' + 10);
}

std::optional<char32_t> DecodeSimpleEscape(char byte) {
  switch (byte) {
    case '\\': return U'\\';
    case '\'': return U'\'';
    case '"': return U'"';
    case 'n': return U'\n';
    case 'r': return U'\r';
    case 't': return U'\t';
    case '0': return U'\0';

    default:
      return std::nullopt;
  }
}

EscapeSequenceResult MakeInvalidEscapeSequenceResult(
  std::size_t escape_begin,
  std::size_t error_end
) {
  return EscapeSequenceResult{
    error_end,
    std::nullopt,
    LexerError{
      LexerErrorKind::kInvalidEscapeSequence,
      source::SourceRange{escape_begin, error_end}
    }
  };
}

EscapeSequenceResult DecodeEscapeSequence(
  std::string_view source_bytes,
  std::size_t escape_begin,
  std::size_t closing_quote_offset
) {
  std::size_t current_offset = escape_begin + 1;
  if (current_offset >= closing_quote_offset) {
    return MakeInvalidEscapeSequenceResult(escape_begin, current_offset);
  }

  const std::optional<char32_t> simple_value = DecodeSimpleEscape(source_bytes[current_offset]);
  if (simple_value.has_value()) {
    return EscapeSequenceResult{current_offset + 1, *simple_value, std::nullopt};
  }
  if (source_bytes[current_offset] != 'u') {
    return MakeInvalidEscapeSequenceResult(escape_begin, current_offset + 1);
  }
  ++current_offset;

  if (current_offset >= closing_quote_offset || source_bytes[current_offset] != '{') {
    const std::size_t error_end = current_offset < closing_quote_offset
      ? current_offset + 1
      : current_offset;
    return MakeInvalidEscapeSequenceResult(escape_begin, error_end);
  }
  ++current_offset;

  std::size_t digit_count = 0;
  char32_t scalar_value = 0;
  while (current_offset < closing_quote_offset && IsAsciiHexDigit(source_bytes[current_offset])) {
    if (digit_count == kMaximumUnicodeEscapeDigitCount) {
      return MakeInvalidEscapeSequenceResult(escape_begin, current_offset + 1);
    }
    scalar_value = scalar_value * 16 + HexDigitValue(source_bytes[current_offset]);
    ++digit_count;
    ++current_offset;
  }

  if (digit_count == 0 || current_offset >= closing_quote_offset || source_bytes[current_offset] != '}') {
    const std::size_t error_end = current_offset < closing_quote_offset
      ? current_offset + 1
      : current_offset;
    return MakeInvalidEscapeSequenceResult(escape_begin, error_end);
  }

  const bool is_surrogate = kFirstSurrogate <= scalar_value && scalar_value <= kLastSurrogate;
  if (is_surrogate || scalar_value > kMaximumUnicodeScalar) {
    return MakeInvalidEscapeSequenceResult(escape_begin, current_offset + 1);
  }

  return EscapeSequenceResult{current_offset + 1, scalar_value, std::nullopt};
}

QuotedLiteralContentsResult DecodeQuotedLiteralContents(
  std::string_view source_bytes,
  std::size_t opening_quote_offset,
  std::size_t closing_quote_offset,
  TokenKind token_kind
) {
  std::size_t current_offset = opening_quote_offset + 1;
  std::u32string value;
  while (current_offset < closing_quote_offset) {
    if (source_bytes[current_offset] == '\\') {
      const EscapeSequenceResult escape_result
        = DecodeEscapeSequence(source_bytes, current_offset, closing_quote_offset);
      if (escape_result.error.has_value()) {
        return QuotedLiteralContentsResult{std::u32string{}, escape_result.error};
      }
      value.push_back(*escape_result.value);
      current_offset = escape_result.next_byte_offset;
      continue;
    }

    const std::optional<source::DecodedUtf8Scalar> decoded = source::DecodeUtf8Scalar(source_bytes, current_offset);
    if (!decoded.has_value()) {
      return QuotedLiteralContentsResult{
        std::u32string{},
        LexerError{LexerErrorKind::kInvalidUtf8, source::SourceRange{current_offset, current_offset + 1}}
      };
    }

    value.push_back(decoded->value);
    current_offset += decoded->byte_count;
  }

  if (token_kind == TokenKind::kCharacterLiteral && value.size() != 1) {
    return QuotedLiteralContentsResult{
      std::u32string{},
      LexerError{
        LexerErrorKind::kInvalidCharacterLiteralLength,
        source::SourceRange{opening_quote_offset, closing_quote_offset + 1}
      }
    };
  }

  return QuotedLiteralContentsResult{std::move(value), std::nullopt};
}

} // namespace

SkipWhitespaceAndCommentsResult SkipWhitespaceAndComments(
  std::string_view source_bytes,
  std::size_t byte_offset
) {
  if (byte_offset >= source_bytes.size()) {
    return SkipWhitespaceAndCommentsResult{
      source_bytes.size(),
      std::nullopt
    };
  }
  std::size_t current_offset = byte_offset;
  while (current_offset < source_bytes.size()) {
    const std::string_view remaining = source_bytes.substr(current_offset);

    if (IsWhitespace(source_bytes[current_offset])) {
      ++current_offset;
      continue;
    }

    if (remaining.starts_with("//")) {
      current_offset += 2;
      while (current_offset < source_bytes.size() && !IsLineBreak(source_bytes[current_offset])) {
        ++current_offset;
      }
      continue;
    }

    if (remaining.starts_with("/*")) {
      const std::size_t comment_begin = current_offset;
      const std::size_t comment_end = source_bytes.find("*/", current_offset + 2);
      if (comment_end == std::string_view::npos) {
        return SkipWhitespaceAndCommentsResult{
          source_bytes.size(),
          LexerError{
            LexerErrorKind::kUnterminatedBlockComment,
            source::SourceRange{comment_begin, source_bytes.size()}
          }
        };
      }
      current_offset = comment_end + 2;
      continue;
    }

    break;
  }

  return SkipWhitespaceAndCommentsResult{current_offset, std::nullopt};
}

std::optional<Token> LexWord(
  std::string_view source_bytes, std::size_t byte_offset
) {
  const std::optional<source::DecodedUtf8Scalar> first_scalar
    = source::DecodeUtf8Scalar(source_bytes, byte_offset);
  if (!first_scalar.has_value()
    || !IsIdentifierStart(first_scalar->value)) {
    return std::nullopt;
  }
  std::u32string candidate;
  candidate.push_back(first_scalar->value);
  std::size_t current_offset = byte_offset + first_scalar->byte_count;
  while (current_offset < source_bytes.size()) {
    const std::optional<source::DecodedUtf8Scalar> decoded
      = source::DecodeUtf8Scalar(source_bytes, current_offset);
    if (!decoded.has_value()
      || !IsIdentifierContinuation(decoded->value)) {
      break;
    }
    candidate.push_back(decoded->value);
    current_offset += decoded->byte_count;
  }
  if (candidate == U"_") {
    return std::nullopt;
  }
  const std::u32string normalized_word
    = unicode::NormalizeIdentifierXSystem(candidate);
  const TokenKind token_kind = ClassifyNormalizedWord(normalized_word);
  std::u32string normalized_identifier;
  if (token_kind == TokenKind::kIdentifier) {
    normalized_identifier = normalized_word;
  }
  return Token{
    token_kind,
    source::SourceRange{byte_offset, current_offset},
    normalized_identifier
  };
}

LexIntegerLiteralResult LexIntegerLiteral(
  std::string_view source_bytes,
  std::size_t byte_offset
) {
  if (byte_offset >= source_bytes.size()
    || !IsAsciiDigit(source_bytes[byte_offset])) {
    return std::monostate{};
  }
  std::size_t current_offset = byte_offset;
  while (current_offset < source_bytes.size()
    && IsAsciiDigit(source_bytes[current_offset])) {
    ++current_offset;
  }
  const std::size_t digits_end_offset = current_offset;
  while (current_offset < source_bytes.size()) {
    const std::optional<source::DecodedUtf8Scalar> decoded
      = source::DecodeUtf8Scalar(source_bytes, current_offset);
    if (!decoded.has_value()
      || !IsIdentifierContinuation(decoded->value)) {
      break;
    }
    current_offset += decoded->byte_count;
  }
  if (current_offset != digits_end_offset) {
    return LexerError{
      LexerErrorKind::kInvalidIntegerLiteral,
      source::SourceRange{byte_offset, current_offset}
    };
  }
  return Token{
    TokenKind::kIntegerLiteral,
    source::SourceRange{byte_offset, current_offset},
    U"",
    IntegerLiteralTokenValue{std::string(
      source_bytes.substr(byte_offset, digits_end_offset - byte_offset)
    )}
  };
}

LexQuotedLiteralResult LexQuotedLiteral(
  std::string_view source_bytes, std::size_t byte_offset
) {
  if (byte_offset >= source_bytes.size()) {
    return std::monostate{};
  }
  const char opening_quote = source_bytes[byte_offset];
  if (opening_quote != '\'' && opening_quote != '"') {
    return std::monostate{};
  }
  const TokenKind token_kind = opening_quote == '\''
    ? TokenKind::kCharacterLiteral
    : TokenKind::kStringLiteral;
  const LexerErrorKind error_kind = opening_quote == '\''
    ? LexerErrorKind::kUnterminatedCharacterLiteral
    : LexerErrorKind::kUnterminatedStringLiteral;
  std::size_t current_offset = byte_offset + 1;
  while (current_offset < source_bytes.size()) {
    const char current_byte = source_bytes[current_offset];
    if (current_byte == opening_quote) {
      QuotedLiteralContentsResult contents_result
        = DecodeQuotedLiteralContents(
            source_bytes, byte_offset, current_offset, token_kind
          );
      if (contents_result.error.has_value()) {
        return *contents_result.error;
      }
      if (token_kind == TokenKind::kCharacterLiteral) {
        return Token{
          token_kind,
          source::SourceRange{byte_offset, current_offset + 1},
          U"",
          contents_result.value.front()
        };
      }
      return Token{
        token_kind,
        source::SourceRange{byte_offset, current_offset + 1},
        U"",
        std::move(contents_result.value)
      };
    }
    if (IsLineBreak(current_byte)) {
      return LexerError{
        error_kind,
        source::SourceRange{byte_offset, current_offset}
      };
    }
    if (current_byte == '\\') {
      ++current_offset;
      if (current_offset >= source_bytes.size()) {
        break;
      }
      if (IsLineBreak(source_bytes[current_offset])) {
        return LexerError{
          error_kind,
          source::SourceRange{byte_offset, current_offset}
        };
      }
    }
    ++current_offset;
  }
  return LexerError{
    error_kind,
    source::SourceRange{byte_offset, source_bytes.size()}
  };
}

LexResult LexSource(
  std::string_view source_bytes,
  std::size_t byte_offset
) {
  LexResult result;
  std::size_t current_offset = byte_offset;
  // トークンを追加し、次の読み取り位置まで進めるラムダ式。
  auto append_token_and_advance = [&](const Token& token) {
    result.tokens.push_back(token);
    current_offset = token.range.end_byte_offset;
  };
  // コメントや引用符内も含め、トークン生成前に全バイトを検証する。
  const std::optional<std::size_t> invalid_offset
    = source::FindInvalidUtf8(source_bytes);
  if (invalid_offset.has_value()) {
    return LexResult{{}, LexerError{
      LexerErrorKind::kInvalidUtf8,
      source::SourceRange{*invalid_offset, *invalid_offset + 1}
    }};
  }
  // エスケープ表記ではなく、ソースへ直接書かれたNULを拒否する。
  const std::size_t nul_offset = source_bytes.find('\0');
  if (nul_offset != std::string_view::npos) {
    return LexResult{{}, LexerError{
      LexerErrorKind::kInvalidCharacter,
      source::SourceRange{nul_offset, nul_offset + 1}
    }};
  }
  while (current_offset < source_bytes.size()) {
    // トークン前の空白とコメントを飛ばす。
    const SkipWhitespaceAndCommentsResult skipped
      = SkipWhitespaceAndComments(source_bytes, current_offset);
    current_offset = skipped.next_byte_offset;
    if (skipped.error.has_value()) {
      result.error = skipped.error;
      return result;
    }
    // 飛ばした結果ソース末尾に到達したら終了。
    if (current_offset >= source_bytes.size()) {
      break;
    }
    // 識別子、予約語、真偽値リテラルか判定する。
    const std::optional<Token> word
      = LexWord(source_bytes, current_offset);
    if (word.has_value()) {
      append_token_and_advance(*word);
      continue;
    }
    auto literal = LexIntegerLiteral(source_bytes, current_offset);
    if (std::holds_alternative<std::monostate>(literal)) {
      literal = LexQuotedLiteral(source_bytes, current_offset);
    }
    if (const auto* error = std::get_if<LexerError>(&literal)) {
      result.error = *error;
      return result;
    }
    if (const auto* token = std::get_if<Token>(&literal)) {
      append_token_and_advance(*token);
      continue;
    }
    // 括弧、区切り記号、演算子か判定する。
    const std::optional<Token> fixed_token
      = LexFixedToken(source_bytes, current_offset);
    if (fixed_token.has_value()) {
      append_token_and_advance(*fixed_token);
      continue;
    }
    // いずれのトークンにも該当しなかった範囲を調べる。
    const std::optional<source::DecodedUtf8Scalar> decoded
      = source::DecodeUtf8Scalar(source_bytes, current_offset);
    if (!decoded.has_value()) {
      result.error = LexerError{
        LexerErrorKind::kInvalidUtf8,
        source::SourceRange{current_offset, current_offset + 1}
      };
      return result;
    }
    result.error = LexerError{
      LexerErrorKind::kInvalidCharacter,
      source::SourceRange{
        current_offset,
        current_offset + decoded->byte_count
      }
    };
    return result;
  }
  // 正常終了時、EOFトークンを末尾に追加する。
  result.tokens.push_back(Token{
    TokenKind::kEndOfFile,
    source::SourceRange{source_bytes.size(), source_bytes.size()},
    U""
  });
  return result;
}

} // namespace epp::lexer
