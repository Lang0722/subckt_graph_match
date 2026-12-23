#include "text.h"

#include <charconv>
#include <limits>
#include <locale>
#include <sstream>
#include <system_error>

namespace sgm {

bool fits_pattern(std::string_view text, std::string_view pattern) {
  std::size_t t = 0, p = 0, star = std::string_view::npos, resume = 0;
  while (t < text.size()) {
    if (p < pattern.size() && pattern[p] == '*') {
      star = p++;
      resume = t;
    } else if (p < pattern.size() && (pattern[p] == '?' || pattern[p] == text[t])) {
      ++p;
      ++t;
    } else if (star != std::string_view::npos) {  // let the last '*' swallow one more character
      p = star + 1;
      t = ++resume;
    } else {
      return false;
    }
  }
  while (p < pattern.size() && pattern[p] == '*') ++p;
  return p == pattern.size();
}

std::size_t read_number(std::string_view text, double& value) {
  std::size_t end = 0;
  const auto digits = [&] {
    const std::size_t begin = end;
    while (end < text.size() && is_digit(text[end])) ++end;
    return end - begin;
  };
  if (end < text.size() && (text[end] == '+' || text[end] == '-')) ++end;
  std::size_t count = digits();
  if (end < text.size() && text[end] == '.') {
    ++end;
    count += digits();
  }
  if (count == 0) return 0;
  if (const std::size_t before = end; end < text.size() && (text[end] == 'e' || text[end] == 'E')) {
    ++end;
    if (end < text.size() && (text[end] == '+' || text[end] == '-')) ++end;
    if (digits() == 0) end = before;  // the 'e' belongs to something else
  }
  const std::size_t begin = text[0] == '+' ? 1 : 0;
#ifdef __cpp_lib_to_chars
  if (std::from_chars(text.data() + begin, text.data() + end, value).ec == std::errc::result_out_of_range) {
    const std::size_t e = text.substr(0, end).find_first_of("eE");
    const bool tiny = e != std::string_view::npos && text[e + 1] == '-';
    value = tiny ? 0 : (text[0] == '-' ? -1 : 1) * std::numeric_limits<double>::max();
  }
#else  // not every standard library can do this for floating-point numbers yet
  std::istringstream in(std::string(text.substr(begin, end - begin)));
  in.imbue(std::locale::classic());
  in >> value;
#endif
  return end;
}

std::string number_text(double value) {
#ifdef __cpp_lib_to_chars
  char text[32];
  return {text, std::to_chars(text, text + sizeof text, value).ptr};
#else
  for (int digits = 15;; ++digits) {  // 17 are always enough
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out.precision(digits);
    out << value;
    double same = 0;
    if (digits == 17 || (read_number(out.str(), same) > 0 && same == value)) return out.str();
  }
#endif
}

}  // namespace sgm
