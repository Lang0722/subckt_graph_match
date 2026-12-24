#include "arguments.h"

#include <algorithm>
#include <functional>
#include <map>

#include "text.h"

const char* const kHelp = R"(usage: subckt_match --examples PATH... --candidates PATH... [options]

Finds the candidate circuits that have the wiring or the function of an example circuit.
A PATH is a file or a folder. Files named *.json or *.jsonl hold circuits as JSON, all others are read as SPICE.

Input
  --examples PATH...    the circuits to look for
  --candidates PATH...  the circuits to search
  --lib PATH...         SPICE cells that they call. They are not compared themselves
  --all-examples        also use SPICE cells that another example calls or includes as examples
  --map MODEL=TYPE...   the type of a model: nmos pmos mos res cap ind diode npn pnp wire block
  --box CELL[=PINS]...  compare a cell as a closed box. PINS has one letter per pin: pins with the same letter are
                        interchangeable, '-' is not compared. nand2=aab-- is a NAND gate that ignores its supplies
  --power NAME...       more names of supply nets. '*' stands for any characters
  --ground NAME...      more names of ground nets

Comparison
  --ignore-rc           every R and L is a wire and every C is dropped, for netlists extracted from a layout
  --keep-dummies        also compare dummies, decaps and antenna diodes
  --no-swap             do not try the examples with NMOS and PMOS exchanged
  --no-function         compare the wiring only
  --min-score N         NO MATCH below this score (default 65)
  --accept N            LIKELY from this score on (default 85)
  --max-devices N       no score for a pair of more than N x N devices, such as 40 x 100000 (default 2000). Whether it is
                        the same, inside, or has nothing in common is always tested
  --effort N            work limit of each proof, relative to the usual one (default 1). Raise it if a note says that the
                        search budget did not suffice
  --threads N           default: one per core

Output
  --csv FILE            one line for each candidate and match: everything that is proven, and the three best likenesses
  --json FILE           all details, one JSON object per candidate and line
  --html FILE           a report for the browser
  --top N               candidates listed per example on the screen and in the HTML report (default 5)
  --truth FILE          CSV with known answers (candidate,example), to measure the hit rate
  --show NAME           only print how the circuit NAME was understood
  --export FILE         only write the circuits as JSON, the input format for other tools
)";

namespace {

/// "name=value" as two texts, in lower case. The value is empty if there is no "=".
std::pair<std::string, std::string> split(const std::string& item) {
  const std::size_t at = std::min(item.find('='), item.size());
  if (at == 0) throw UsageError("a name is missing in '" + item + "'");
  return {sgm::lower(item.substr(0, at)), at < item.size() ? sgm::lower(item.substr(at + 1)) : ""};
}

}  // namespace

Arguments parse_arguments(const std::vector<std::string>& words) {
  Arguments out;
  using Values = std::vector<std::string>;
  std::map<std::string, std::function<void()>> flags;
  std::map<std::string, std::function<void(const std::string&)>> single;
  std::map<std::string, std::function<void(const Values&)>> several;

  const sgm::DeviceTypes standard = sgm::DeviceTypes::standard();
  const auto append = [](std::vector<std::string>& list) {
    return [&list](const Values& v) { list.insert(list.end(), v.begin(), v.end()); };
  };
  const auto text = [](std::string& target) { return [&target](const std::string& v) { target = v; }; };
  const auto number = [](auto& target, double least, double most) {
    return [&target, least, most](const std::string& v) {
      double value = 0;
      if (sgm::read_number(v, value) != v.size() || value < least || value > most) {
        throw UsageError("'" + v + "' is not a number from " + sgm::number_text(least) + " to " + sgm::number_text(most));
      }
      target = static_cast<std::remove_reference_t<decltype(target)>>(value);
    };
  };

  flags["--help"] = flags["-h"] = [&] { out.help = true; };
  several["--examples"] = append(out.examples);
  several["--candidates"] = append(out.candidates);
  several["--lib"] = append(out.library);
  flags["--all-examples"] = [&] { out.all_examples = true; };
  several["--map"] = [&](const Values& items) {
    for (const std::string& item : items) {
      const auto [name, type] = split(item);
      const sgm::DeviceType* const known = standard.find(type);
      if (known == nullptr && type != "block") {
        throw UsageError("'" + item + "': the type must be one of nmos pmos mos res cap ind diode npn pnp wire block");
      }
      out.spice.models[name] = known != nullptr ? known->name : type;
    }
  };
  several["--box"] = [&](const Values& items) {
    for (const std::string& item : items) {
      const auto [name, pins] = split(item);
      out.spice.models[name] = "block";
      out.options.types.add({sgm::box_type(name), sgm::Behaviour::block, pins, 0, ""});
    }
  };
  several["--power"] = append(out.options.power_names);
  several["--ground"] = append(out.options.ground_names);
  flags["--ignore-rc"] = [&] { out.options.ignore_rc = true; };
  flags["--keep-dummies"] = [&] { out.options.keep_dummies = true; };
  flags["--no-swap"] = [&] { out.options.try_swapped = false; };
  flags["--no-function"] = [&] { out.options.compare_function = false; };
  single["--min-score"] = number(out.options.min_score, 0, 100);
  single["--accept"] = number(out.options.accept, 0, 100);
  single["--max-devices"] = number(out.options.max_devices, 0, 1e9);
  single["--effort"] = number(out.options.effort, 0, 1e6);
  single["--threads"] = number(out.options.threads, 0, 1024);
  single["--csv"] = text(out.csv);
  single["--json"] = text(out.json);
  single["--html"] = text(out.html);
  single["--top"] = number(out.top, 1, 1e6);
  single["--truth"] = text(out.truth);
  single["--show"] = text(out.show);
  single["--export"] = text(out.export_to);

  for (std::size_t i = 0; i < words.size();) {
    std::string name = words[i++];
    Values values;
    if (const std::size_t at = name.find('='); sgm::starts_with(name, "--") && at != std::string::npos) {
      values.push_back(name.substr(at + 1));
      name.resize(at);
    }
    if (const auto it = flags.find(name); it != flags.end()) {
      if (!values.empty()) throw UsageError(name + " takes no value");
      it->second();
      continue;
    }
    const auto one = single.find(name);
    const auto many = several.find(name);
    if (one == single.end() && many == several.end()) throw UsageError("unknown option '" + name + "'");
    while (i < words.size() && !sgm::starts_with(words[i], "--") && (values.empty() || many != several.end())) {
      values.push_back(words[i++]);
    }
    if (values.empty()) throw UsageError(name + " needs a value");
    try {
      if (one != single.end()) {
        one->second(values.front());
      } else {
        many->second(values);
      }
    } catch (const UsageError& e) {
      throw UsageError(name + ": " + e.what());
    }
  }
  out.spice.global_nets = out.options.power_names;
  out.spice.global_nets.insert(out.spice.global_nets.end(), out.options.ground_names.begin(),
                               out.options.ground_names.end());

  const bool nothing = out.examples.empty() && out.candidates.empty();
  const bool only_looks = !out.show.empty() || !out.export_to.empty();
  if (!out.help && (only_looks ? nothing : out.examples.empty() || out.candidates.empty())) {
    throw UsageError("--examples and --candidates are needed");
  }
  return out;
}
