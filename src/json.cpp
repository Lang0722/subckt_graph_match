#include "sgm/json.h"

#include <charconv>
#include <cmath>
#include <cstdio>
#include <istream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "text.h"

namespace sgm {

bool JsonStream::next(std::string& text) {
  text.clear();
  std::streambuf* const in = in_.rdbuf();
  constexpr int kEnd = std::char_traits<char>::eof();
  int c = in->sbumpc();
  while (c != kEnd && c != '{') {  // between circuits: line breaks, commas, brackets of an array
    if (std::string_view(" \t\r\n,[]\xEF\xBB\xBF").find(static_cast<char>(c)) == std::string_view::npos) {
      throw std::runtime_error(std::string("expected '{', but found '") + static_cast<char>(c) + "'");
    }
    c = in->sbumpc();
  }
  int depth = 0;
  bool quoted = false;
  for (; c != kEnd; c = in->sbumpc()) {
    text.push_back(static_cast<char>(c));
    if (quoted) {
      if (c == '\\') {
        c = in->sbumpc();
        if (c != kEnd) text.push_back(static_cast<char>(c));
      } else if (c == '"') {
        quoted = false;
      }
    } else if (c == '"') {
      quoted = true;
    } else if (c == '{' || c == '[') {
      ++depth;
    } else if ((c == '}' || c == ']') && --depth == 0) {
      return true;
    }
  }
  if (!text.empty()) throw std::runtime_error("the last circuit is cut off");
  return false;
}

namespace {

class Parser {
 public:
  explicit Parser(std::string_view text) : text_(text) {}

  Circuit circuit() {
    Circuit out;
    bool complete = false;
    std::vector<std::string> ports, globals, by_role[3];
    std::vector<Device> devices;
    std::vector<std::string> pins;  // of all devices, one after the other
    std::vector<std::size_t> last_pin;
    object([&](const std::string& key) {
      if (key == "name") {
        out.name = scalar();
      } else if (key == "source") {
        out.source = scalar();
      } else if (key == "ports") {
        ports = names();
      } else if (key == "global") {
        globals = names();
      } else if (key == "signal") {
        by_role[0] = names();
      } else if (key == "power") {
        by_role[1] = names();
      } else if (key == "ground") {
        by_role[2] = names();
      } else if (key == "devices") {
        complete = true;
        array([&] {
          Device d;
          object([&](const std::string& field) {
            if (field == "name") {
              d.name = scalar();
            } else if (field == "type") {
              d.type = scalar();
            } else if (field == "pins") {
              array([&] { pins.push_back(scalar()); });
            } else if (field == "size") {
              d.size = number();
            } else {
              skip_value();
            }
          });
          if (d.type.empty()) fail("a device without a type");
          if (pins.size() == (last_pin.empty() ? 0 : last_pin.back())) fail("a device without pins");
          devices.push_back(std::move(d));
          last_pin.push_back(pins.size());
        });
      } else {
        skip_value();
      }
    });
    if (peek() != '\0') fail("text after the end of the circuit");
    if (!complete) fail("no \"devices\"");

    std::unordered_map<std::string_view, std::uint32_t> index;
    const auto net = [&](const std::string& n) {
      const auto [it, added] = index.try_emplace(n, static_cast<std::uint32_t>(out.nets.size()));
      if (added) out.nets.push_back({n, Role::automatic, false});
      return it->second;
    };
    for (const std::string& n : ports) out.nets[net(n)].port = true;
    for (const std::string& n : globals) out.nets[net(n)].global = true;
    out.devices = std::move(devices);
    std::size_t next = 0;
    for (std::size_t i = 0; i < out.devices.size(); ++i) {
      for (; next < last_pin[i]; ++next) out.devices[i].pins.push_back(net(pins[next]));
    }
    const Role roles[] = {Role::signal, Role::power, Role::ground};
    for (int r = 0; r < 3; ++r) {
      for (const std::string& n : by_role[r]) out.nets[net(n)].role = roles[r];
    }
    return out;
  }

 private:
  [[noreturn]] void fail(const std::string& what) const {
    throw std::runtime_error("not a circuit in JSON: " + what + " at character " + std::to_string(at_ + 1));
  }

  char peek() {
    while (at_ < text_.size() && (text_[at_] == ' ' || (text_[at_] >= '\t' && text_[at_] <= '\r'))) ++at_;
    return at_ < text_.size() ? text_[at_] : '\0';
  }
  void expect(char c) {
    if (peek() != c) fail(std::string("missing '") + c + "'");
    ++at_;
  }

  /// Calls item() for each element of a bracketed list.
  template <class F>
  void list(char open, char close, F&& item) {
    if (++depth_ > 100) fail("nested too deeply");
    expect(open);
    if (peek() == close) {
      ++at_;
    } else {
      for (;;) {
        item();
        if (peek() == close) break;
        expect(',');
      }
      ++at_;
    }
    --depth_;
  }
  template <class F>
  void array(F&& item) {
    list('[', ']', item);
  }
  template <class F>
  void object(F&& field) {
    list('{', '}', [&] {
      const std::string key = quoted();
      expect(':');
      field(key);
    });
  }

  std::vector<std::string> names() {
    std::vector<std::string> out;
    array([&] { out.push_back(scalar()); });
    return out;
  }

  /// A string, or the text of a number: some tools number their nets.
  std::string scalar() { return peek() == '"' ? quoted() : std::string(word()); }

  std::string_view word() {
    peek();
    const std::size_t begin = at_;
    while (at_ < text_.size() && (is_letter(text_[at_]) || is_digit(text_[at_]) || contains("+-.", text_.substr(at_, 1)))) {
      ++at_;
    }
    if (at_ == begin) fail("missing value");
    return text_.substr(begin, at_ - begin);
  }

  double number() {
    const std::string s = scalar();
    if (s == "null") return 0;
    double value = 0;
    if (s.empty() || read_number(s, value) != s.size()) fail("'" + s + "' is not a number");
    return value;
  }

  void skip_value() {
    switch (peek()) {
      case '{': object([&](const std::string&) { skip_value(); }); break;
      case '[': array([&] { skip_value(); }); break;
      default: scalar();
    }
  }

  std::string quoted() {
    expect('"');
    std::string out;
    for (; at_ < text_.size() && text_[at_] != '"'; ++at_) {
      if (text_[at_] != '\\') {
        out.push_back(text_[at_]);
        continue;
      }
      if (++at_ == text_.size()) break;
      switch (text_[at_]) {
        case 'n': out.push_back('\n'); break;
        case 't': out.push_back('\t'); break;
        case 'r': out.push_back('\r'); break;
        case 'b': out.push_back('\b'); break;
        case 'f': out.push_back('\f'); break;
        case 'u': add_unicode(out); break;
        default: out.push_back(text_[at_]);
      }
    }
    if (at_ == text_.size()) fail("a string without an end");
    ++at_;
    return out;
  }

  std::uint32_t hex4() {
    std::uint32_t code = 0;
    if (at_ + 5 > text_.size()) fail("a bad \\u sequence");
    const char* const begin = text_.data() + at_ + 1;
    const auto [end, error] = std::from_chars(begin, begin + 4, code, 16);
    if (error != std::errc() || end != begin + 4) fail("a bad \\u sequence");
    at_ += 4;
    return code;
  }

  void add_unicode(std::string& out) {
    std::uint32_t code = hex4();
    if (code >= 0xD800 && code < 0xE000) {  // half of a pair that stands for one character
      std::uint32_t second = 0;
      if (code < 0xDC00 && text_.substr(at_ + 1, 2) == "\\u") {
        at_ += 2;
        second = hex4();
      }
      if (second < 0xDC00 || second >= 0xE000) fail("a bad \\u sequence");
      code = 0x10000 + ((code - 0xD800) << 10) + (second - 0xDC00);
    }
    const auto add = [&](std::uint32_t byte) { out.push_back(static_cast<char>(byte)); };
    if (code < 0x80) {
      add(code);
    } else if (code < 0x800) {
      add(0xC0 | (code >> 6));
      add(0x80 | (code & 0x3F));
    } else if (code < 0x10000) {
      add(0xE0 | (code >> 12));
      add(0x80 | ((code >> 6) & 0x3F));
      add(0x80 | (code & 0x3F));
    } else {
      add(0xF0 | ((code >> 18) & 0x07));
      add(0x80 | ((code >> 12) & 0x3F));
      add(0x80 | ((code >> 6) & 0x3F));
      add(0x80 | (code & 0x3F));
    }
  }

  std::string_view text_;
  std::size_t at_ = 0;
  int depth_ = 0;
};

}  // namespace

Circuit circuit_from_json(std::string_view text) { return Parser(text).circuit(); }

std::string json_quoted(std::string_view text) {
  std::string out = "\"";
  for (const char c : text) {
    if (c == '"' || c == '\\') {
      out.push_back('\\');
      out.push_back(c);
    } else if (static_cast<unsigned char>(c) < 0x20) {
      char code[8];
      std::snprintf(code, sizeof code, "\\u%04x", static_cast<unsigned>(c));
      out += code;
    } else {
      out.push_back(c);
    }
  }
  out.push_back('"');
  return out;
}

namespace {

/// "[a, b, c]", where text(x) writes one element.
template <class List, class F>
std::string array_of(const List& list, F&& text) {
  std::string out = "[";
  for (const auto& x : list) {
    if (out.size() > 1) out += ", ";
    out += text(x);
  }
  return out + "]";
}

}  // namespace

std::string to_json(const Circuit& circuit) {
  // In JSON, nets are told apart by their names.
  std::vector<std::string> name;
  std::unordered_set<std::string_view> used;
  name.reserve(circuit.nets.size());
  for (const Net& n : circuit.nets) {
    name.push_back(n.name);
    while (name.back().empty() || used.count(name.back()) != 0) name.back() += "#" + std::to_string(name.size() - 1);
    used.insert(name.back());
  }
  std::string out = "{\"name\": " + json_quoted(circuit.name);
  if (!circuit.source.empty()) out += ", \"source\": " + json_quoted(circuit.source);
  const auto add_nets = [&](const char* key, auto&& wanted) {
    std::vector<std::string_view> names;
    for (std::size_t n = 0; n < name.size(); ++n) {
      if (wanted(circuit.nets[n])) names.push_back(name[n]);
    }
    if (!names.empty()) out += std::string(", \"") + key + "\": " + array_of(names, json_quoted);
  };
  add_nets("ports", [](const Net& n) { return n.port; });
  add_nets("global", [](const Net& n) { return n.global; });
  add_nets("power", [](const Net& n) { return n.role == Role::power; });
  add_nets("ground", [](const Net& n) { return n.role == Role::ground; });
  add_nets("signal", [](const Net& n) { return n.role == Role::signal; });
  out += ", \"devices\": " + array_of(circuit.devices, [&](const Device& d) {
    return "{\"name\": " + json_quoted(d.name) + ", \"type\": " + json_quoted(d.type) + ", \"pins\": " +
           array_of(d.pins, [&](std::uint32_t n) { return json_quoted(name.at(n)); }) +
           (d.size > 0 && std::isfinite(d.size) ? ", \"size\": " + number_text(d.size) : "") + "}";
  });
  return out + "}";
}

std::string to_json(const Result& result) {
  const auto rounded = [](double value, double steps) { return number_text(std::round(value * steps) / steps); };
  const auto truth = [](bool value) { return value ? "true" : "false"; };
  const auto group = [&](const DeviceGroup& g) {
    return "{\"type\": " + json_quoted(g.type) + ", \"devices\": " + array_of(g.names, json_quoted) +
           (g.gate.empty() ? "" : ", \"gate\": " + json_quoted(g.gate)) + "}";
  };
  const auto map = [](const std::vector<std::pair<std::string, std::string>>& pairs) {
    std::string out = "{";
    for (const auto& [a, b] : pairs) {
      if (out.size() > 1) out += ", ";
      out += json_quoted(a) + ": " + json_quoted(b);
    }
    return out + "}";
  };
  const auto match = [&](const Match& m) {
    return "{\"example\": " + json_quoted(m.name) + ", \"verdict\": " + json_quoted(to_text(m.verdict)) +
           ", \"same_function\": " + truth(m.same_function) + ", \"np_swapped\": " + truth(m.swapped) +
           ", \"score\": " + rounded(m.score, 10) + ", \"example_found\": " + rounded(m.coverage, 1000) +
           ", \"candidate_explained\": " + rounded(m.purity, 1000) +
           ", \"size_match\": " + (m.size_agreement < 0 ? "null" : rounded(m.size_agreement, 100)) +
           ", \"pin_map\": " + map(m.pins) + ", \"net_map\": " + map(m.nets) + ", \"device_map\": " +
           array_of(m.devices,
                    [](const auto& d) {
                      return "[" + array_of(d.first.names, json_quoted) + ", " + array_of(d.second.names, json_quoted) + "]";
                    }) +
           ", \"extra\": " + array_of(m.extra, group) + ", \"missing\": " + array_of(m.missing, group) +
           ", \"rewired\": " + array_of(m.rewired, json_quoted) + ", \"notes\": " + array_of(m.notes, json_quoted) + "}";
  };
  return "{\"candidate\": " + json_quoted(result.candidate) + ", \"file\": " + json_quoted(result.source) +
         ", \"status\": " + json_quoted(to_text(result.status)) +
         ", \"devices\": " + std::to_string(result.devices.total()) + ", \"matches\": " + array_of(result.matches, match) +
         ", \"notes\": " + array_of(result.notes, json_quoted) + "}";
}

}  // namespace sgm
