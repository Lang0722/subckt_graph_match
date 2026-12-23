// Small helpers for names and numbers.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace sgm {

inline char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

inline std::string lower(std::string_view text) {
  std::string out(text);
  for (char& c : out) c = lower(c);
  return out;
}

inline bool is_digit(char c) { return c >= '0' && c <= '9'; }
inline bool is_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

inline bool starts_with(std::string_view text, std::string_view head) { return text.substr(0, head.size()) == head; }
inline bool ends_with(std::string_view text, std::string_view tail) {
  return text.size() >= tail.size() && text.substr(text.size() - tail.size()) == tail;
}
inline bool contains(std::string_view text, std::string_view part) { return text.find(part) != std::string_view::npos; }

/// True if the whole text fits the pattern, where '*' stands for any characters and '?' for exactly one.
bool fits_pattern(std::string_view text, std::string_view pattern);

/// Reads the decimal number that the text begins with, such as "-1.5e-3", whatever the locale is. Returns its length, or
/// 0 if there is none.
std::size_t read_number(std::string_view text, double& value);
/// The shortest text that gives the same number when it is read again.
std::string number_text(double value);

}  // namespace sgm
