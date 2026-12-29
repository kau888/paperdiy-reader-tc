#include "BarcodeGen.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>

namespace barcode {
namespace {

std::string normalizeFormat(const std::string& raw) {
  std::string out;
  out.reserve(raw.size());
  for (char c : raw) {
    if (c == '-' || c == '_' || c == ' ') continue;
    out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
  }
  return out;
}

bool isAllDigits(const std::string& s) {
  if (s.empty()) return false;
  return std::all_of(s.begin(), s.end(), [](unsigned char c) { return c >= '0' && c <= '9'; });
}

void appendQuietZone(std::vector<bool>& out, int modules) {
  for (int i = 0; i < modules; ++i) out.push_back(false);
}

void appendPattern(std::vector<bool>& out, const char* widths, bool startBlack = true) {
  bool black = startBlack;
  for (const char* p = widths; *p != '\0'; ++p) {
    const int w = *p - '0';
    for (int i = 0; i < w; ++i) out.push_back(black);
    black = !black;
  }
}

void appendBits(std::vector<bool>& out, const char* bits) {
  for (const char* p = bits; *p != '\0'; ++p) {
    out.push_back(*p == '1');
  }
}

// ============================================================================
// Code 128 (Auto Subset B / C) — ISO/IEC 15417
// ============================================================================
// Standard 107 bar/space width patterns (each symbol is 11 modules, Stop is 13).
const char* const kCode128Patterns[107] = {
    "212222", "222122", "222221", "121223", "121322", "131222", "122213", "122312", "132212", "221213",
    "221312", "231212", "112232", "122132", "122231", "113222", "123122", "123221", "223211", "221132",
    "221231", "213212", "223112", "312131", "311222", "321122", "321221", "312212", "322112", "322211",
    "212123", "212321", "232121", "111323", "131123", "131321", "112313", "132113", "132311", "211313",
    "231113", "231311", "112133", "112331", "132131", "113123", "113321", "133121", "313121", "211331",
    "231131", "213113", "213311", "213131", "311123", "311321", "331121", "312113", "312311", "332111",
    "314111", "221411", "431111", "111224", "111422", "121124", "121421", "141122", "141221", "112214",
    "112412", "122114", "122411", "142112", "142211", "241211", "221114", "413111", "241112", "134111",
    "111242", "121142", "121241", "114212", "124112", "124211", "411212", "421112", "421211", "212141",
    "214121", "412121", "111143", "111341", "131141", "114113", "114311", "411113", "411311", "113141",
    "114131", "311141", "411131", "211412", "211214", "211232", "2331112",
};

constexpr int kCode128CodeC = 99;
constexpr int kCode128CodeB = 100;
constexpr int kCode128StartB = 104;
constexpr int kCode128StartC = 105;
constexpr int kCode128Stop = 106;

size_t countLeadingDigits(const std::string& s, size_t pos) {
  size_t count = 0;
  while (pos + count < s.size() && s[pos + count] >= '0' && s[pos + count] <= '9') {
    ++count;
  }
  return count;
}

std::vector<bool> encodeCode128(const std::string& value, std::string* error) {
  if (value.empty()) {
    if (error) *error = "Empty Code 128 value";
    return {};
  }
  for (unsigned char c : value) {
    if (c < 32 || c > 126) {
      if (error) *error = "Code 128 supports printable ASCII only";
      return {};
    }
  }

  std::vector<int> symbols;
  size_t i = 0;
  bool inSubsetC = false;
  if (countLeadingDigits(value, 0) >= 4 || (value.size() == 2 && countLeadingDigits(value, 0) == 2)) {
    symbols.push_back(kCode128StartC);
    inSubsetC = true;
  } else {
    symbols.push_back(kCode128StartB);
  }

  while (i < value.size()) {
    const size_t digits = countLeadingDigits(value, i);
    if (inSubsetC) {
      if (digits >= 2) {
        const int pair = (value[i] - '0') * 10 + (value[i + 1] - '0');
        symbols.push_back(pair);
        i += 2;
      } else {
        symbols.push_back(kCode128CodeB);
        inSubsetC = false;
      }
    } else {
      if (digits >= 4 && (digits % 2 == 0 || i + digits < value.size())) {
        symbols.push_back(kCode128CodeC);
        inSubsetC = true;
      } else {
        symbols.push_back(static_cast<unsigned char>(value[i]) - 32);
        ++i;
      }
    }
  }

  int checksum = symbols[0];
  for (size_t idx = 1; idx < symbols.size(); ++idx) {
    checksum += static_cast<int>(idx) * symbols[idx];
  }
  symbols.push_back(checksum % 103);
  symbols.push_back(kCode128Stop);

  std::vector<bool> out;
  out.reserve(20 + symbols.size() * 11 + 2);
  appendQuietZone(out, 10);
  for (int sym : symbols) {
    appendPattern(out, kCode128Patterns[sym], true);
  }
  appendQuietZone(out, 10);
  return out;
}

// ============================================================================
// Code 39 — ISO/IEC 16388
// ============================================================================
struct Code39Entry {
  char ch;
  const char* pattern;  // 9 elements: bar, space, bar, space, bar, space, bar, space, bar ('n'/'w')
};

const Code39Entry kCode39Table[] = {
    {'0', "nnnwwnwnn"}, {'1', "wnnwnnnnw"}, {'2', "nnwwnnnnw"}, {'3', "wnwwnnnnn"}, {'4', "nnnwwnnnw"},
    {'5', "wnnwwnnnn"}, {'6', "nnwwwnnnn"}, {'7', "nnnwnnwnw"}, {'8', "wnnwnnwnn"}, {'9', "nnwwnnwnn"},
    {'A', "wnnnnwnnw"}, {'B', "nnwnnwnnw"}, {'C', "wnwnnwnnn"}, {'D', "nnnnwwnnw"}, {'E', "wnnnwwnnn"},
    {'F', "nnwnwwnnn"}, {'G', "nnnnnwwnw"}, {'H', "wnnnnwwnn"}, {'I', "nnwnnwwnn"}, {'J', "nnnnwwwnn"},
    {'K', "wnnnnnnww"}, {'L', "nnwnnnnww"}, {'M', "wnwnnnnwn"}, {'N', "nnnnwnnww"}, {'O', "wnnnwnnwn"},
    {'P', "nnwnwnnwn"}, {'Q', "nnnnnnwww"}, {'R', "wnnnnnwwn"}, {'S', "nnwnnnwwn"}, {'T', "nnnnwnwwn"},
    {'U', "wwnnnnnnw"}, {'V', "nwwnnnnnw"}, {'W', "wwwnnnnnn"}, {'X', "nwnnwnnnw"}, {'Y', "wwnnwnnnn"},
    {'Z', "nwwnwnnnn"}, {'-', "nwnnnnwnw"}, {'.', "wwnnnnwnn"}, {' ', "nwwnnnwnn"}, {'$', "nwnwnwnnn"},
    {'/', "nwnwnnnwn"}, {'+', "nwnnnwnwn"}, {'%', "nnnwnwnwn"}, {'*', "nwnnwnwnn"},
};

const char* findCode39Pattern(char c) {
  const char up = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  for (const auto& entry : kCode39Table) {
    if (entry.ch == up) return entry.pattern;
  }
  return nullptr;
}

void appendCode39Char(std::vector<bool>& out, const char* pat) {
  for (int i = 0; i < 9; ++i) {
    const bool black = (i % 2) == 0;
    const int width = (pat[i] == 'w') ? 3 : 1;
    for (int j = 0; j < width; ++j) out.push_back(black);
  }
}

std::vector<bool> encodeCode39(const std::string& value, std::string* error) {
  if (value.empty()) {
    if (error) *error = "Empty Code 39 value";
    return {};
  }
  for (char c : value) {
    if (c == '*' || !findCode39Pattern(c)) {
      if (error) *error = "Invalid character for Code 39";
      return {};
    }
  }

  std::vector<bool> out;
  appendQuietZone(out, 10);
  appendCode39Char(out, findCode39Pattern('*'));
  out.push_back(false);
  for (size_t i = 0; i < value.size(); ++i) {
    appendCode39Char(out, findCode39Pattern(value[i]));
    out.push_back(false);
  }
  appendCode39Char(out, findCode39Pattern('*'));
  appendQuietZone(out, 10);
  return out;
}

// ============================================================================
// EAN-13 & UPC-A — GS1 Standard
// ============================================================================
const char* const kEanL[10] = {"0001101", "0011001", "0010011", "0111101", "0100011",
                               "0110001", "0101111", "0111011", "0110111", "0001011"};
const char* const kEanG[10] = {"0100111", "0110011", "0011011", "0100001", "0011101",
                               "0111001", "0000101", "0010001", "0001001", "0010111"};
const char* const kEanR[10] = {"1110010", "1100110", "1101100", "1000010", "1011100",
                               "1001110", "1010000", "1000100", "1001000", "1110100"};
const char* const kEanParity[10] = {"LLLLLL", "LLGLGG", "LLGGLG", "LLGGGL", "LGLLGG",
                                    "LGGLLG", "LGGGLL", "LGLGLG", "LGLGGL", "LGGLGL"};

std::vector<bool> encodeEan13Digits(const std::string& d13) {
  std::vector<bool> out;
  out.reserve(115);
  appendQuietZone(out, 9);
  appendBits(out, "101");  // Start guard
  const int first = d13[0] - '0';
  const char* parity = kEanParity[first];
  for (int i = 0; i < 6; ++i) {
    const int digit = d13[1 + i] - '0';
    appendBits(out, parity[i] == 'L' ? kEanL[digit] : kEanG[digit]);
  }
  appendBits(out, "01010");  // Center guard
  for (int i = 0; i < 6; ++i) {
    const int digit = d13[7 + i] - '0';
    appendBits(out, kEanR[digit]);
  }
  appendBits(out, "101");  // End guard
  appendQuietZone(out, 9);
  return out;
}

std::vector<bool> encodeEan13(const std::string& value, std::string* error) {
  if (!isAllDigits(value) || (value.size() != 12 && value.size() != 13)) {
    if (error) *error = "EAN-13 requires 12 or 13 digits";
    return {};
  }
  const std::string base = value.substr(0, 12);
  const char check = computeGs1CheckDigit(base);
  if (value.size() == 13 && value[12] != check) {
    if (error) *error = "Invalid EAN-13 check digit";
    return {};
  }
  return encodeEan13Digits(base + check);
}

std::vector<bool> encodeUpca(const std::string& value, std::string* error) {
  if (!isAllDigits(value) || (value.size() != 11 && value.size() != 12)) {
    if (error) *error = "UPC-A requires 11 or 12 digits";
    return {};
  }
  const std::string base = value.substr(0, 11);
  const char check = computeGs1CheckDigit(base);
  if (value.size() == 12 && value[11] != check) {
    if (error) *error = "Invalid UPC-A check digit";
    return {};
  }
  // UPC-A is structurally identical to EAN-13 with leading '0'.
  return encodeEan13Digits("0" + base + check);
}

}  // namespace

Format parseFormat(const std::string& raw) {
  const std::string n = normalizeFormat(raw);
  if (n == "qr" || n == "qrcode") return Format::QR;
  if (n == "code39" || n == "c39") return Format::CODE39;
  if (n == "ean13" || n == "ean") return Format::EAN13;
  if (n == "upca" || n == "upc") return Format::UPCA;
  return Format::CODE128;
}

const char* formatBadge(const Format fmt) {
  switch (fmt) {
    case Format::QR:
      return "QR";
    case Format::CODE128:
      return "C128";
    case Format::CODE39:
      return "C39";
    case Format::EAN13:
      return "EAN13";
    case Format::UPCA:
      return "UPCA";
  }
  return "C128";
}

char computeGs1CheckDigit(const std::string& digits) {
  if (!isAllDigits(digits) || (digits.size() != 11 && digits.size() != 12)) {
    return '\0';
  }
  int sum = 0;
  // Walk right-to-left: rightmost payload digit has weight 3, alternating 3,1,3,1...
  int weight = 3;
  for (int i = static_cast<int>(digits.size()) - 1; i >= 0; --i) {
    sum += (digits[i] - '0') * weight;
    weight = (weight == 3) ? 1 : 3;
  }
  const int check = (10 - (sum % 10)) % 10;
  return static_cast<char>('0' + check);
}

std::vector<bool> encode1D(const Format fmt, const std::string& value, std::string* error) {
  switch (fmt) {
    case Format::CODE128:
      return encodeCode128(value, error);
    case Format::CODE39:
      return encodeCode39(value, error);
    case Format::EAN13:
      return encodeEan13(value, error);
    case Format::UPCA:
      return encodeUpca(value, error);
    case Format::QR:
      if (error) *error = "Use QrUtils for QR format";
      return {};
  }
  return {};
}

}  // namespace barcode
