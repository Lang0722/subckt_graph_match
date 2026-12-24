// Circuits and results as JSON.
#include <cctype>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string_view>

#include "check.h"
#include "circuits.h"
#include "sgm/json.h"

using namespace sgm;

namespace {

/// A strict reader that only says whether a text is correct JSON.
class Validator {
 public:
  static bool accepts(std::string_view text) {
    Validator v(text);
    return v.value() && v.space() && v.at_ == text.size();
  }

 private:
  explicit Validator(std::string_view text) : text_(text) {}
  char now() const { return at_ < text_.size() ? text_[at_] : '\0'; }
  bool space() {
    while (now() == ' ' || now() == '\n' || now() == '\t' || now() == '\r') ++at_;
    return true;
  }
  bool take(std::string_view word) {
    if (text_.substr(at_, word.size()) != word) return false;
    at_ += word.size();
    return true;
  }
  bool digits() {
    const std::size_t begin = at_;
    while (std::isdigit(static_cast<unsigned char>(now())) != 0) ++at_;
    return at_ > begin;
  }
  bool number() {
    take("-");
    if (!take("0") && !digits()) return false;
    if (take(".") && !digits()) return false;
    if (take("e") || take("E")) {
      if (!take("+")) take("-");
      return digits();
    }
    return true;
  }
  bool string() {
    if (!take("\"")) return false;
    for (; now() != '"'; ++at_) {
      if (at_ >= text_.size() || static_cast<unsigned char>(now()) < 0x20) return false;
      if (now() != '\\') continue;
      ++at_;
      if (now() == 'u') {
        for (int k = 0; k < 4; ++k) {
          ++at_;
          if (std::isxdigit(static_cast<unsigned char>(now())) == 0) return false;
        }
      } else if (std::string_view("\"\\/bfnrt").find(now()) == std::string_view::npos) {
        return false;
      }
    }
    ++at_;
    return true;
  }
  bool list(char close, bool keys) {
    ++at_;
    if (space() && now() == close) return take(std::string_view(&close, 1));
    for (;;) {
      if (keys && !(space() && string() && space() && take(":"))) return false;
      if (!value() || !space()) return false;
      if (now() == close) return take(std::string_view(&close, 1));
      if (!take(",")) return false;
    }
  }
  bool value() {
    space();
    switch (now()) {
      case '{': return list('}', true);
      case '[': return list(']', false);
      case '"': return string();
      default: return take("true") || take("false") || take("null") || number();
    }
  }

  std::string_view text_;
  std::size_t at_ = 0;
};

std::string error_of(std::string_view text) {
  try {
    circuit_from_json(text);
  } catch (const std::runtime_error& e) {
    return e.what();
  }
  return "";
}

std::vector<std::string> cut(const std::string& text) {
  std::istringstream in(text);
  JsonStream stream(in);
  std::vector<std::string> out;
  for (std::string one; stream.next(one);) out.push_back(one);
  return out;
}

/// The names of all pins, device by device.
std::string text_of(const Circuit& c) {
  std::ostringstream out;
  out << c.name << " " << c.source;
  for (const Device& d : c.devices) {
    out << " | " << d.name << " " << d.type << " " << d.size;
    for (const std::uint32_t n : d.pins) {
      out << " " << c.nets[n].name << ":" << static_cast<int>(c.nets[n].role) << (c.nets[n].port ? "p" : "")
          << (c.nets[n].global ? "g" : "");
    }
  }
  return out.str();
}

}  // namespace

TEST("json: circuits come back as they were") {
  for (const char* file : {"examples", "variants", "others"}) {
    for (const Circuit& c : check::library(file)) {
      const std::string text = to_json(c);
      CHECK(Validator::accepts(text), c.name);
      CHECK(text.find('\n') == std::string::npos, c.name);
      CHECK_EQUAL(text_of(circuit_from_json(text)), text_of(c));
    }
  }
}

TEST("json: odd names") {
  Circuit c;
  c.name = "quote \" backslash \\ line\nbreak tab\t bell\a \xC3\xA4 \xF0\x9F\x98\x80";
  c.source = "C:\\netlists\\a.sp";
  c.nets = {{"a[0]", Role::power, true}, {"/x/y", Role::ground, false, true}, {"\x01", Role::signal, true, true}};
  c.devices = {{"{", "res", {0, 1}, 1e-300}, {"]", "}", {1, 2, 2, 0}, 0}};
  const std::string text = to_json(c);
  CHECK(Validator::accepts(text), text);
  CHECK_EQUAL(text_of(circuit_from_json(text)), text_of(c));
  CHECK_EQUAL(cut(text + text).size(), 2u);
  const Circuit d = circuit_from_json(R"({"name": "\u00e4\ud83d\ude00\/\"\\\n", "devices": []})");
  CHECK_EQUAL(d.name, "\xC3\xA4\xF0\x9F\x98\x80/\"\\\n");
}

TEST("json: nets without a name of their own stay apart") {
  Circuit c;
  c.nets = {{"", Role::automatic, true}, {"", Role::automatic, false}, {"n", Role::automatic, false},
            {"n", Role::automatic, false}, {"n#3", Role::automatic, false}};
  c.devices = {{"r1", "res", {0, 1}, 5}, {"r2", "res", {1, 2}, std::numeric_limits<double>::infinity()},
               {"r3", "res", {2, 3}, std::numeric_limits<double>::quiet_NaN()}, {"r4", "res", {3, 4}, -1}};
  const std::string text = to_json(c);
  CHECK(Validator::accepts(text), text);
  const Circuit back = circuit_from_json(text);
  CHECK_EQUAL(back.nets.size(), 5u);
  CHECK(back.devices[1].pins == c.devices[1].pins && back.devices[3].pins == c.devices[3].pins, text);
  CHECK_EQUAL(back.devices[1].size + back.devices[2].size, 0);
}

TEST("json: what other tools may write") {
  const Circuit c = circuit_from_json(R"(  {
    "version": {"major": 1, "list": [1, 2.5, -3e4, true, null, {}, []]}, "name": "x", "ports": [1, "b"], "global": [0],
    "devices": [ {"pins": [1, "b", 0], "size": null, "type": "nmos", "extra": [[]]},
                 {"type": "res", "name": 12, "pins": ["b", 7], "size": "1.5e3"} ], "power": ["b"], "comment": ""
  }  )");
  CHECK_EQUAL(text_of(c), "x  |  nmos 0 1:0p b:2p 0:0g | 12 res 1500 b:2p 7:0");
}

TEST("json: errors say what and where") {
  CHECK_EQUAL(error_of(R"({"devices": [{"pins": ["a"]}]})"), "not a circuit in JSON: a device without a type at character 29");
  CHECK_EQUAL(error_of(R"({"devices": [{"type": "res"}]})"), "not a circuit in JSON: a device without pins at character 29");
  CHECK_EQUAL(error_of(R"({"name": "x"})"), "not a circuit in JSON: no \"devices\" at character 14");
  CHECK_EQUAL(error_of(R"({"devices": []} x)"), "not a circuit in JSON: text after the end of the circuit at character 17");
  CHECK_EQUAL(error_of(R"({"devices": [{"type": "res", "pins": ["a", "b"], "size": "10k"}]})"),
              "not a circuit in JSON: '10k' is not a number at character 63");
  for (const char* text : {"", "{", "[]", "{]", "{\"devices\"}", "{\"devices\": }", "{\"devices\": [}", "{\"devices\": [{]}",
                           "{\"devices\": [], }", "{\"devices\": [] \"name\": 1}", "{\"name\": \"x", "{\"name\": \"\\u12\"}",
                           "{\"name\": \"\\ud800\", \"devices\": []}", "{\"name\": \"\\ud800\\u0041\", \"devices\": []}",
                           "{\"name\": \"\\udc00\", \"devices\": []}", "{devices: []}", "{\"devices\": [{\"type\": \"a\" \"pins\": [1]}]}"}) {
    CHECK(!error_of(text).empty(), text);
  }
  std::string deep = R"({"x": )";
  for (int k = 0; k < 100000; ++k) deep += "[";
  CHECK(error_of(deep).find("nested too deeply") != std::string::npos);
}

TEST("json: a stream of circuits in any arrangement") {
  const std::string a = R"({"name": "a}{\"", "devices": []})", b = R"({"devices": [{"type": "x", "pins": [1]}]})";
  for (const std::string& text : {a + "\n" + b + "\n", "[" + a + ",\n " + b + "]", a + b, "\xEF\xBB\xBF" + a + "\r\n\r\n" + b}) {
    const std::vector<std::string> parts = cut(text);
    CHECK(parts.size() == 2 && parts[0] == a && parts[1] == b, text);
  }
  CHECK(cut("").empty() && cut(" \n[ ]").empty());
  for (const std::string& text : {a + "\n" + b.substr(0, 20), std::string("circuit x"), a + " ; " + b}) {
    bool refused = false;
    try {
      cut(text);
    } catch (const std::runtime_error&) {
      refused = true;
    }
    CHECK(refused, text);
  }
}

TEST("json: results are correct JSON") {
  check::Random random(41);
  Matcher matcher;
  for (Circuit c : check::library("examples")) {
    c.name += " \"x\"";
    matcher.add_example(c);
  }
  for (const char* file : {"variants", "others"}) {
    for (Circuit c : check::library(file)) {
      for (Net& n : c.nets) n.name += random.chance(0.1) ? "\\" : "";
      const std::string text = to_json(matcher.match(c));
      CHECK(Validator::accepts(text), text);
      CHECK(text.find('\n') == std::string::npos, c.name);
    }
  }
  // Sizes that are no numbers must not spoil the result.
  CircuitBuilder b("odd sizes");
  b.device("res", "r1", {"a", "b"}, std::numeric_limits<double>::infinity());
  b.device("res", "r2", {"a", "b"}, std::numeric_limits<double>::quiet_NaN()).device("res", "r3", {"b", "c"}, -5);
  const Circuit odd = b.build();
  Matcher other;
  other.add_example(odd);
  const std::string text = to_json(other.match(odd));
  CHECK(Validator::accepts(text) && text.find("\"size_match\": null") != std::string::npos, text);
}

TEST("json: every field of a result") {
  Result r;
  r.candidate = "c";
  r.source = "f.sp:3";
  r.status = Status::likely;
  r.devices = {3, 2, 1};
  r.notes = {"general"};
  Match m;
  m.name = "e";
  m.verdict = Verdict::similar;
  m.swapped = true;
  m.score = 91.25;
  m.coverage = 0.95;
  m.purity = 0.8754;
  m.size_agreement = 0.414;
  m.pins = {{"a", "x"}};
  m.nets = {{"b", "y"}, {"c", "z"}};
  m.devices = {{{"nmos", {"m1"}, "g"}, {"nmos", {"m2", "m3"}, "h"}}};
  m.extra = {{"nmos", {"m9"}, "en"}, {"res", {"r1", "r2"}, ""}};
  m.rewired = {"m1 = m2: moved"};
  m.notes = {"note"};
  r.matches = {m};
  CHECK_EQUAL(to_json(r),
              R"({"candidate": "c", "file": "f.sp:3", "status": "LIKELY", "devices": 6, "matches": [{"example": "e", )"
              R"("verdict": "SIMILAR", "same_function": false, "np_swapped": true, "score": 91.3, "example_found": 0.95, )"
              R"("candidate_explained": 0.875, "size_match": 0.41, "pin_map": {"a": "x"}, "net_map": {"b": "y", "c": "z"}, )"
              R"("device_map": [[["m1"], ["m2", "m3"]]], "extra": [{"type": "nmos", "devices": ["m9"], "gate": "en"}, )"
              R"({"type": "res", "devices": ["r1", "r2"]}], "missing": [], "rewired": ["m1 = m2: moved"], "notes": ["note"]}], )"
              R"("notes": ["general"]})");
}
