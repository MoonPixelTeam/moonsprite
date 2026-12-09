#pragma once
#include <charconv>
#include <cmath>
#include <string>

namespace moon {
// ECMAScript's decimal/scientific thresholds for Number-to-string.
inline std::string javascriptNumberToString(double n) {
  if (n == 0)
    return "0";
  if (std::isnan(n))
    return "NaN";
  if (std::isinf(n))
    return n < 0 ? "-Infinity" : "Infinity";
  char buffer[64];
  const auto encoded = std::to_chars(buffer, buffer + 64, std::abs(n), std::chars_format::general);
  std::string raw(buffer, encoded.ptr);
  const auto e = raw.find('e');
  const int exponent = e == std::string::npos ? 0 : std::stoi(raw.substr(e + 1));
  const auto mantissa = raw.substr(0, e);
  const auto dot = mantissa.find('.');
  std::string digits = mantissa;
  if (dot != std::string::npos)
    digits.erase(dot, 1);
  int decimal = int(dot == std::string::npos ? mantissa.size() : dot) + exponent;
  while (digits.size() > 1 && digits.front() == '0') {
    digits.erase(digits.begin());
    --decimal;
  }
  while (digits.size() > 1 && digits.back() == '0')
    digits.pop_back();
  std::string out = n < 0 ? "-" : "";
  if (std::abs(n) >= 1e-6 && std::abs(n) < 1e21) {
    if (decimal <= 0)
      return out + "0." + std::string(-decimal, '0') + digits;
    if (decimal >= int(digits.size()))
      return out + digits + std::string(decimal - int(digits.size()), '0');
    return out + digits.substr(0, decimal) + "." + digits.substr(decimal);
  }
  out += digits[0];
  if (digits.size() > 1)
    out += "." + digits.substr(1);
  const auto scientific = decimal - 1;
  return out + "e" + (scientific >= 0 ? "+" : "-") + std::to_string(std::abs(scientific));
}
} // namespace moon
