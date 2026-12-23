#include "lines.h"

namespace sgm {

std::string_view without_comment(std::string_view line, std::string& scratch) {
  if (line.find('$') == std::string_view::npos) return line;
  scratch.clear();
  char quote = '\0';
  for (std::size_t i = 0; i < line.size(); ++i) {
    const char c = line[i];
    if (quote != '\0') {
      if (c == quote) quote = '\0';
    } else if (c == '\'' || c == '"') {
      quote = c;
    } else if (c == '$' && (i == 0 || is_blank(line[i - 1]) || line[i - 1] == ',')) {
      std::size_t k = i + 1;
      if (const std::size_t close = line.find(']', i); line.substr(k, 1) == "[" && close != std::string_view::npos) {
        scratch += "cdl_model=";
        scratch += trim(line.substr(k + 1, close - k - 1));
        scratch += ' ';
        i = close;
        continue;
      }
      if (line.substr(k, 1) == ".") ++k;
      std::size_t end = k;
      while (end < line.size() && (is_letter(line[end]) || is_digit(line[end]) || line[end] == '_')) ++end;
      const bool name = end > k && !is_digit(line[k]);
      while (end < line.size() && is_blank(line[end])) ++end;
      if (!name || line.substr(end, 1) != "=") break;
      i = k - 1;  // go on with the name
      continue;
    }
    scratch.push_back(c);
  }
  return trim(scratch);
}

void Words::split(std::string_view line) {
  text_.clear();
  words_.clear();
  constexpr std::size_t kNoWord = std::string::npos;
  std::size_t begin = kNoWord;
  const auto finish = [&] {
    if (begin != kNoWord) words_.push_back({begin, text_.size()});
    begin = kNoWord;
  };
  char quote = '\0';
  int depth = 0;
  bool after_equals = false;
  for (const char c : line) {
    if (quote != '\0') {
      if (c == quote) quote = '\0';
    } else if (depth == 0 && (is_blank(c) || c == ',')) {
      if (!after_equals) finish();
      continue;
    } else if (depth == 0 && c == '=') {
      if (begin == kNoWord && !words_.empty()) {  // "w = 1u" is one word
        begin = words_.back().begin;
        words_.pop_back();
      }
      after_equals = true;
    } else {
      after_equals = false;
      if (c == '\'' || c == '"') quote = c;
      if (c == '(' || c == '{') ++depth;
      if ((c == ')' || c == '}') && depth > 0) --depth;
    }
    if (begin == kNoWord) begin = text_.size();
    text_.push_back(c);
  }
  finish();
}

}  // namespace sgm
