#include "expression.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "text.h"

namespace sgm {
namespace {

/// The factor that the letters behind a number stand for. Further letters are a unit and mean nothing.
double scale(std::string_view letters) {
  if (starts_with(letters, "meg")) return 1e6;
  if (starts_with(letters, "mil")) return 25.4e-6;
  switch (letters.empty() ? '\0' : letters[0]) {
    case 't': return 1e12;
    case 'g': return 1e9;
    case 'x': return 1e6;
    case 'k': return 1e3;
    case 'm': return 1e-3;
    case 'u': return 1e-6;
    case 'n': return 1e-9;
    case 'p': return 1e-12;
    case 'f': return 1e-15;
    case 'a': return 1e-18;
    default: return 1;
  }
}

/// Length of the number at the start of the text, with its letters.
std::size_t scaled_number(std::string_view text, double& value) {
  const std::size_t digits = read_number(text, value);
  if (digits == 0) return 0;
  std::size_t end = digits;
  while (end < text.size() && is_letter(text[end])) ++end;
  value *= scale(text.substr(digits, end - digits));
  return end;
}

std::string_view without_quotes(std::string_view text) {
  constexpr std::string_view around = " \t'\"";
  const std::size_t begin = text.find_first_not_of(around);
  return begin == std::string_view::npos ? std::string_view() : text.substr(begin, text.find_last_not_of(around) - begin + 1);
}

/// A parser by recursive descent. After the first mistake good_ is false and the result means nothing.
class Expression {
 public:
  Expression(std::string_view text, const Scope& scope, int& steps, int depth)
      : text_(text), scope_(scope), steps_(steps), depth_(depth) {}

  std::optional<double> run() {
    const double value = sum();
    blanks();
    if (!good_ || at_ != text_.size() || !std::isfinite(value)) return std::nullopt;
    return value;
  }

 private:
  void blanks() {
    while (at_ < text_.size() && (text_[at_] == ' ' || text_[at_] == '\t')) ++at_;
  }
  bool take(std::string_view what) {
    blanks();
    if (!starts_with(text_.substr(at_), what)) return false;
    at_ += what.size();
    return true;
  }
  double fail() {
    good_ = false;
    at_ = text_.size();
    return 0;
  }

  double sum() {
    double value = product();
    for (;;) {
      if (take("+")) {
        value += product();
      } else if (take("-")) {
        value -= product();
      } else {
        return value;
      }
    }
  }
  double product() {
    double value = factor();
    for (;;) {
      if (take("*")) {
        value *= factor();
      } else if (take("/")) {
        value /= factor();
      } else {
        return value;
      }
    }
  }
  double factor() {
    if (--steps_ < 0 || depth_ > 60) return fail();
    ++depth_;
    const double value = take("-") ? -factor() : take("+") ? factor() : power();
    --depth_;
    return value;
  }
  double power() {
    const double value = atom();
    return take("**") || take("^") ? std::pow(value, factor()) : value;
  }

  double atom() {
    if (take("(") || take("{")) {
      const double value = sum();
      return take(")") || take("}") ? value : fail();
    }
    if (at_ == text_.size()) return fail();
    double value = 0;
    if (const std::size_t length = scaled_number(text_.substr(at_), value); length > 0) {
      at_ += length;
      return value;
    }
    const std::size_t begin = at_;
    while (at_ < text_.size() && (is_letter(text_[at_]) || is_digit(text_[at_]) || text_[at_] == '_')) ++at_;
    const std::string_view name = text_.substr(begin, at_ - begin);
    if (name.empty()) return fail();
    return take("(") ? call(name) : look_up(name);
  }

  double look_up(std::string_view name) {
    for (const auto& [key, value] : scope_.given) {
      if (key == name) return value;
    }
    std::string_view text;
    if (scope_.own != nullptr) {
      const auto it = std::find_if(scope_.own->rbegin(), scope_.own->rend(), [&](const Parameter& p) { return p.name == name; });
      if (it != scope_.own->rend()) text = it->text;
    }
    if (text.empty() && scope_.global != nullptr) {
      const auto it = scope_.global->find(name);
      if (it != scope_.global->end()) text = it->second;
    }
    if (text.empty()) return fail();
    const std::optional<double> value = Expression(without_quotes(text), scope_, steps_, depth_ + 3).run();
    return value ? *value : fail();
  }

  double call(std::string_view name) {
    double x[2] = {0, 0};
    std::size_t count = 0;
    double least = 0, most = 0;
    do {
      const double value = sum();
      least = count == 0 ? value : std::min(least, value);
      most = count == 0 ? value : std::max(most, value);
      if (count < std::size(x)) x[count] = value;
      ++count;
    } while (take(","));
    if (!take(")")) return fail();
    if (name == "min") return least;
    if (name == "max") return most;
    if (count == 2 && (name == "pow" || name == "pwr")) return std::pow(x[0], x[1]);
    if (count != 1) return fail();
    if (name == "abs") return std::abs(x[0]);
    if (name == "sqrt") return std::sqrt(x[0]);
    if (name == "exp") return std::exp(x[0]);
    if (name == "log" || name == "ln") return std::log(x[0]);
    if (name == "log10") return std::log10(x[0]);
    if (name == "int") return std::trunc(x[0]);
    if (name == "floor") return std::floor(x[0]);
    if (name == "ceil") return std::ceil(x[0]);
    if (name == "nint" || name == "round") return std::round(x[0]);
    return fail();
  }

  std::string_view text_;
  const Scope& scope_;
  int& steps_;  // left for this expression and all that it refers to
  int depth_;   // of nested brackets and names
  std::size_t at_ = 0;
  bool good_ = true;
};

}  // namespace

std::optional<double> spice_number(std::string_view text) {
  double value = 0;
  if (text.empty() || scaled_number(text, value) != text.size()) return std::nullopt;
  return value;
}

std::optional<double> spice_value(std::string_view text, const Scope& scope) {
  text = without_quotes(text);
  if (const std::optional<double> plain = spice_number(text)) return plain;
  int steps = 2000;
  return Expression(text, scope, steps, 0).run();
}

}  // namespace sgm
