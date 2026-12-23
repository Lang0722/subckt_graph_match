#include "roles.h"

#include <algorithm>
#include <initializer_list>
#include <string>

#include "text.h"

namespace sgm {
namespace {

using Words = std::initializer_list<std::string_view>;

bool is_one_of(std::string_view word, Words words) {
  return std::find(words.begin(), words.end(), word) != words.end();
}

std::string_view without_digits_at_end(std::string_view s) {
  while (!s.empty() && is_digit(s.back())) s.remove_suffix(1);
  return s;
}

/// "vdd_en", "vss_sense2", "vddok" ... carry the name of a supply but are control or measuring nets.
bool is_control(std::string_view name) {
  if (is_one_of(name, {"vddv", "vssv"})) return true;
  for (std::size_t begin = 0; begin <= name.size();) {
    const std::size_t end = std::min(name.find('_', begin), name.size());
    if (is_one_of(without_digits_at_end(name.substr(begin, end - begin)),
                  {"en", "enb", "enable", "sel", "ok", "good", "pg", "det", "detect", "ctl", "ctrl", "ref", "sense",
                   "sns", "fb", "div", "trim", "virt", "sw"})) {
      return true;
    }
    begin = end + 1;
  }
  const std::string_view head = without_digits_at_end(name);
  const Words tails = {"en", "enb", "sel", "ok", "det", "good", "ref", "sense", "virt"};
  return std::any_of(tails.begin(), tails.end(), [&](std::string_view t) { return ends_with(head, t); });
}

/// A supply name is [prefix]stem[anything], where the prefix is a domain such as "io", "core_" or one of `letters`.
bool has_stem(std::string_view name, std::string_view letters, Words stems) {
  const auto plain = [](char c) { return is_digit(c) || is_letter(c) || c == '_'; };
  if (!std::all_of(name.begin(), name.end(), plain)) return false;
  const auto fits = [&](std::size_t at) {
    return std::any_of(stems.begin(), stems.end(), [&](std::string_view s) { return starts_with(name.substr(at), s); });
  };
  if (fits(0)) return true;
  if (!name.empty() && contains(letters, name.substr(0, 1)) && fits(1)) return true;
  if (starts_with(name, "io") && fits(2)) return true;
  const std::size_t bar = name.find('_');
  return bar != std::string_view::npos && bar >= 1 && bar <= 4 &&
         std::all_of(name.begin(), name.begin() + static_cast<std::ptrdiff_t>(bar), is_letter) && fits(bar + 1);
}

Role role_from_user(std::string_view name, const Options& options) {
  const auto fits = [&](const std::string& pattern) { return fits_pattern(name, lower(pattern)); };
  if (std::any_of(options.ground_names.begin(), options.ground_names.end(), fits)) return Role::ground;
  if (std::any_of(options.power_names.begin(), options.power_names.end(), fits)) return Role::power;
  return Role::automatic;
}

}  // namespace

Role role_from_name(std::string_view raw, const Options& options) {
  const std::string text = lower(raw);
  std::string_view name = text;
  while (ends_with(name, "!")) name.remove_suffix(1);
  if (const Role role = role_from_user(name, options); role != Role::automatic) return role;
  if (name == "0") return Role::ground;
  if (is_control(name)) return Role::automatic;
  if (has_stem(name, "adpsq", {"vss", "gnd", "vgnd", "ground", "vee", "vsub", "vbb", "vkk"})) return Role::ground;
  if (has_stem(name, "adpiq", {"vdd", "vcc", "vpwr", "vpp", "vperi", "vcore", "vary"})) return Role::power;
  return Role::automatic;
}

bool is_global_supply(std::string_view raw, const Options& options) {
  const std::string name = lower(raw);
  return name == "0" || ends_with(name, "!") ||
         is_one_of(name, {"vdd", "vss", "vcc", "vee", "gnd", "avdd", "avss", "dvdd", "dvss", "vddq", "vssq", "vpp",
                          "vbb", "vpwr", "vgnd"}) ||
         role_from_user(name, options) != Role::automatic;
}

}  // namespace sgm
