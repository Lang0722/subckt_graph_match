// From the text of a netlist to words.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "text.h"

namespace sgm {

/// Keeps many small texts. They stay where they are.
class TextStore {
 public:
  std::string_view keep(std::string_view text) {
    if (text.empty()) return {};
    if (text.size() > room_) {
      room_ = std::max<std::size_t>(text.size(), 1 << 16);
      blocks_.push_back(std::make_unique<char[]>(room_));
      next_ = blocks_.back().get();
    }
    char* const place = next_;
    std::memcpy(place, text.data(), text.size());
    next_ += text.size();
    room_ -= text.size();
    return {place, text.size()};
  }

 private:
  std::vector<std::unique_ptr<char[]>> blocks_;
  char* next_ = nullptr;
  std::size_t room_ = 0;
};

inline bool is_blank(char c) { return c == ' ' || c == '\t' || c == '\v' || c == '\f'; }

inline std::string_view trim(std::string_view s) {
  while (!s.empty() && is_blank(s.front())) s.remove_prefix(1);
  while (!s.empty() && is_blank(s.back())) s.remove_suffix(1);
  return s;
}

/// Cuts off a "$ comment". CDL puts data behind a '$' as well: $W=1u becomes W=1u, and $[model] becomes cdl_model=model.
std::string_view without_comment(std::string_view line, std::string& scratch);

/// Calls f(line number, text) for each line, without comments and with continuation lines joined.
template <class F>
void for_each_line(std::string_view text, F&& f) {
  std::string joined, scratch;
  std::uint32_t number = 0, start = 0;
  bool open = false, glue = false;
  while (!text.empty()) {
    const std::size_t end = std::min(text.find_first_of("\r\n"), text.size());
    std::string_view line = trim(text.substr(0, end));
    text.remove_prefix(std::min(text.size(), end + (text.substr(end, 2) == "\r\n" ? 2 : 1)));
    ++number;
    if (line.empty() || line[0] == '*') continue;
    line = without_comment(line, scratch);
    if (line.empty()) continue;
    if (glue) {
      joined += line;
    } else if (line[0] == '+') {
      if (!open) start = number;
      open = true;
      joined += ' ';
      joined += line.substr(1);
    } else {
      if (open) f(start, std::string_view(joined));
      open = true;
      start = number;
      joined = line;
    }
    glue = joined.back() == '\\';
    while (glue && !joined.empty() && joined.back() == '\\') joined.pop_back();
  }
  if (open) f(start, std::string_view(joined));
}

/// Splits a line at blanks and commas. Quoted expressions, brackets and name=value stay in one piece, and blanks around
/// the '=' are dropped.
class Words {
 public:
  void split(std::string_view line);
  std::size_t size() const { return words_.size(); }
  std::string_view operator[](std::size_t i) const {
    return std::string_view(text_).substr(words_[i].begin, words_[i].end - words_[i].begin);
  }
  /// Everything in lower case from now on.
  void make_lower() {
    for (char& c : text_) c = lower(c);
  }

 private:
  struct Range {
    std::size_t begin, end;
  };
  std::string text_;
  std::vector<Range> words_;
};

}  // namespace sgm
