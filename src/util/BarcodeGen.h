#pragma once

#include <string>
#include <vector>

namespace barcode {

enum class Format {
  QR,
  CODE128,
  CODE39,
  EAN13,
  UPCA,
};

// Parse a format name from JSON ("qr", "code128", "code39", "ean13", "upca").
// Case-insensitive; ignores hyphens/spaces/underscores. Returns Format::CODE128 if unknown.
Format parseFormat(const std::string& raw);

// Human-readable short badge label ("QR", "C128", "C39", "EAN13", "UPCA").
const char* formatBadge(Format fmt);

// Compute EAN-13 / UPC-A check digit for the leading 12 / 11 ASCII digits.
// Returns '\0' if input length is wrong or contains non-digits.
char computeGs1CheckDigit(const std::string& digits);

// Encode a 1D barcode into a sequence of modules (true = black bar, false = white space).
// Includes standard quiet zones on both ends.
// Returns empty vector (and sets *error if non-null) on invalid input.
std::vector<bool> encode1D(Format fmt, const std::string& value, std::string* error = nullptr);

}  // namespace barcode
