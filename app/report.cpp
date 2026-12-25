#include "report.h"

#include <algorithm>
#include <cstdio>
#include <ostream>
#include <stdexcept>
#include <tuple>

#include "text.h"

using sgm::DeviceGroup;
using sgm::Match;
using sgm::Result;
using sgm::Status;
using sgm::Verdict;

std::string fixed(double value, int digits) {
  char text[64];
  std::snprintf(text, sizeof text, "%.*f", digits, value);
  return text;
}

std::ofstream open_output(const std::string& path) {
  std::ofstream out(path, std::ios::binary);
  if (!out) throw std::runtime_error("cannot write " + path);
  return out;
}

namespace {

bool is_proven_same(const Match& m) { return m.verdict == Verdict::identical || m.verdict == Verdict::equivalent; }

std::string title(const Match& m) { return std::string(to_text(m.verdict)) + (m.swapped ? " (N/P swapped)" : ""); }

/// One line on what is different.
std::string difference(const Match& m) {
  if (is_proven_same(m)) return m.swapped ? "same circuit with NMOS and PMOS exchanged" : "same circuit";
  std::string out;
  const auto add = [&](std::size_t number, const char* what) {
    if (number > 0) out += (out.empty() ? "" : ", ") + std::to_string(number) + " " + what;
  };
  add(m.extra.size(), "extra");
  add(m.missing.size(), "missing");
  add(m.rewired.size(), "rewired");
  return !out.empty() ? out : m.nets.empty() ? "wired differently" : "same devices, small wiring differences";
}

std::string text_of(const DeviceGroup& g) {
  return g.type + " " + g.label() + (g.gate.empty() ? "" : " (gate " + g.gate + ")");
}

std::string percent(double share, int digits = 0) { return fixed(100 * share, digits); }

std::string joined(const std::vector<std::string>& list, const char* between) {
  std::string out;
  for (const std::string& x : list) out += (out.empty() ? "" : between) + x;
  return out;
}

/// What is different, and whether another example fits the candidate better.
std::string remark(const Summary::Hit& hit) {
  if (hit.best_example.empty()) return difference(hit.match);
  if (is_proven_same(hit.match) && !hit.match.swapped) return "same circuit, also the same as " + hit.best_example;
  return (hit.match.same_function ? "same function, " : "") + difference(hit.match) + "; closer to " + hit.best_example;
}

const char* meaning(Status status) {
  switch (status) {
    case Status::same: return "proven to be the same circuit as an example";
    case Status::same_function: return "wired differently, but it does the same as an example";
    case Status::likely: return "a variant of an example: high score and a clear lead over the other examples";
    case Status::review: return "similar, too small to be sure, or an example inside a bigger block: look at the differences";
    case Status::no_match: return "nothing in the example set is close";
  }
  return "";
}

/// For columns that line up.
std::string pad(std::string text, std::size_t width, bool right = false) {
  if (text.size() < width) text.insert(right ? 0 : text.size(), width - text.size(), ' ');
  return text;
}

}  // namespace

// -- collecting -------------------------------------------------------------------------------------------------------

void Summary::add_example(const sgm::Circuit& circuit, const sgm::DeviceCount& devices) {
  Example e;
  e.name = circuit.name;
  e.devices = devices.total();
  for (const sgm::Net& n : circuit.nets) {
    if (n.port || n.global) e.ports.push_back(n.name);
  }
  examples_.push_back(std::move(e));
}

void Summary::add(const Result& r) {
  ++candidates_;
  ++count_[static_cast<std::size_t>(r.status)];
  Row row{r.candidate, r.devices.total(), r.status, "", "", "", ""};
  if (!r.matches.empty()) {
    const Match& best = r.matches.front();
    ++examples_[best.example].count[static_cast<std::size_t>(r.status)];
    row.example = best.name;
    row.score = fixed(best.score, 1);
    row.verdict = title(best);
    if (r.matches.size() > 1) row.second = r.matches[1].name + " " + fixed(r.matches[1].score, 1);
  } else if (r.status == Status::review) {
    row.verdict = "too large to tell";
  }
  if (r.status != Status::no_match && matched_.size() < kMostRows) matched_.push_back(row);
  if (rows_.size() < kMostRows) rows_.push_back(std::move(row));

  const auto rank = [](const Match& m) {
    return std::make_tuple(is_proven_same(m) && !m.swapped ? 2 : m.same_function ? 1 : 0, m.score, m.size_agreement);
  };
  for (const Match& m : r.matches) {
    std::vector<Hit>& hits = examples_[m.example].hits;
    const auto place = std::find_if(hits.begin(), hits.end(), [&](const Hit& h) { return rank(h.match) < rank(m); });
    examples_[m.example].more += hits.size() >= top_;
    if (place == hits.end() && hits.size() >= top_) continue;
    const std::string& best = r.matches.front().name;
    hits.insert(place, {r.candidate, r.status, m.example == r.matches.front().example ? "" : best, m});
    if (hits.size() > top_) hits.pop_back();
  }
}

// -- on the screen ----------------------------------------------------------------------------------------------------

void print(std::ostream& out, const Summary& summary) {
  constexpr std::size_t kMostOnScreen = 200;
  std::size_t width = 0;
  for (const Summary::Example& e : summary.examples()) {
    for (const Summary::Hit& h : e.hits) width = std::max(width, h.candidate.size());
  }
  const std::string only = summary.types().empty() ? "" : "  (only " + summary.types() + ")";
  const char* const how = only.empty() ? "reaches the minimum score" : "matches in this way";
  out << "\nBEST CANDIDATES FOR EACH EXAMPLE" << only << "\n";
  for (const Summary::Example& e : summary.examples()) {
    out << "\n" << e.name << "  (" << e.devices << " devices)";
    for (const Status s : kAllStatuses) {
      if (const std::size_t n = e.count[static_cast<std::size_t>(s)]) out << "  " << to_text(s) << " " << n;
    }
    out << "\n";
    if (e.hits.empty()) out << "    no candidate " << how << "\n";
    int number = 0;
    for (const Summary::Hit& h : e.hits) {
      out << pad(std::to_string(++number), 4, true) << ". " << pad(h.candidate, width) << "  "
          << pad(h.best_example.empty() ? to_text(h.status) : "", 13) << pad(fixed(h.match.score, 1), 7, true) << "  "
          << pad(title(h.match), 24) << " " << remark(h) << "\n";
    }
    if (e.more > 0) out << "      and " << e.more << " more, see --top\n";
  }

  out << "\nBEST EXAMPLE FOR EACH CANDIDATE" << only << "\n";
  const std::size_t others = only.empty() ? 0 : summary.count(Status::no_match);
  if (others > 0) out << "  " << others << " of " << summary.candidates() << " candidates do not match in this way\n";
  if (summary.candidates() - others > kMostOnScreen) {
    out << "  not listed, because there are more than " << kMostOnScreen << ". Use --csv, --json or --html\n";
    return;
  }
  if (summary.rows().empty()) return;
  std::vector<std::array<std::string, 7>> table = {
      {"candidate", "devices", "status", "best example", "score", "verdict", "runner-up"}};
  for (const Summary::Row& r : summary.rows()) {
    table.push_back({r.candidate, std::to_string(r.devices), to_text(r.status), r.example.empty() ? "-" : r.example,
                     r.score, r.verdict, r.second});
  }
  std::array<std::size_t, 7> widths{};
  for (const auto& row : table) {
    for (std::size_t k = 0; k < row.size(); ++k) widths[k] = std::max(widths[k], row[k].size());
  }
  for (const auto& row : table) {
    std::string line = " ";
    for (std::size_t k = 0; k < row.size(); ++k) line += " " + pad(row[k], widths[k], k == 1 || k == 4) + " ";
    line.erase(line.find_last_not_of(' ') + 1);
    out << line << "\n";
  }
}

// -- CSV --------------------------------------------------------------------------------------------------------------

namespace {

std::string csv_field(const std::string& text) {
  if (text.find_first_of(",\"\r\n") == std::string::npos) return text;
  std::string out = "\"";
  for (const char c : text) out += c == '"' ? "\"\"" : std::string(1, c);
  return out + "\"";
}

std::vector<std::string> csv_fields(const std::string& line) {
  std::vector<std::string> out(1);
  bool quoted = false;
  for (std::size_t i = 0; i < line.size(); ++i) {
    if (line[i] == '"') {
      if (quoted && i + 1 < line.size() && line[i + 1] == '"') {
        out.back() += line[++i];
      } else {
        quoted = !quoted;
      }
    } else if (line[i] == ',' && !quoted) {
      out.emplace_back();
    } else if (line[i] != '\r') {
      out.back() += line[i];
    }
  }
  return out;
}

}  // namespace

CsvFile::CsvFile(const std::string& path) : out_(open_output(path)) {
  out_ << "candidate,status,rank,example,verdict,same_function,np_swapped,score,example_found_pct,"
          "candidate_explained_pct,size_match_pct,extra,missing,rewired,candidate_devices,notes,file\n";
}

void CsvFile::add(const Result& r) {
  const std::string head = csv_field(r.candidate) + "," + to_text(r.status) + ",";
  const auto tail = [&](std::vector<std::string> notes) {
    notes.insert(notes.end(), r.notes.begin(), r.notes.end());
    return "," + std::to_string(r.devices.total()) + "," + csv_field(joined(notes, "; ")) + "," + csv_field(r.source) + "\n";
  };
  if (r.matches.empty()) out_ << head << ",,,,,,,,,,," << tail({});
  for (std::size_t i = 0; i < r.matches.size(); ++i) {
    const Match& m = r.matches[i];
    out_ << head << i + 1 << "," << csv_field(m.name) << "," << to_text(m.verdict) << "," << (m.same_function ? "yes" : "no")
         << "," << (m.swapped ? "yes" : "no") << "," << fixed(m.score, 1) << "," << percent(m.coverage, 1) << ","
         << percent(m.purity, 1) << "," << (m.size_agreement < 0 ? "" : percent(m.size_agreement)) << "," << m.extra.size()
         << "," << m.missing.size() << "," << m.rewired.size() << tail(m.notes);
  }
}

// -- known answers ----------------------------------------------------------------------------------------------------

Truth::Truth(const std::string& path) {
  std::ifstream in(path);
  if (!in) throw std::runtime_error("cannot read " + path);
  for (std::string line; std::getline(in, line);) {
    std::vector<std::string> fields = csv_fields(line);
    if (fields.size() < 2 || fields[0].empty() || fields[0][0] == '#') continue;
    const std::string name = sgm::lower(fields[0]);
    if (name != "candidate") known_[name] = sgm::lower(fields[1]);
  }
}

void Truth::check(const Result& r) {
  const auto it = known_.find(sgm::lower(r.candidate));
  if (it == known_.end()) return;
  const std::string& want = it->second;
  const std::string got = r.matches.empty() ? "none" : r.matches.front().name;
  bool right;
  if (want == "none") {
    ++unrelated_;
    right = r.status == Status::no_match || r.status == Status::review;
    rejected_ += right;
  } else {
    ++related_;
    right = sgm::contains("|" + want + "|", "|" + sgm::lower(got) + "|");
    right_ += right;
  }
  if (!right) mistakes_.push_back(pad(r.candidate, 28) + " expected " + pad(want, 20) + " got " + got + ", " + to_text(r.status));
}

void Truth::print(std::ostream& out) const {
  out << "\nCHECK AGAINST KNOWN ANSWERS\n  right example ranked first: " << right_ << " of " << related_ << "\n";
  if (unrelated_ > 0) out << "  unrelated circuits not accepted: " << rejected_ << " of " << unrelated_ << "\n";
  for (const std::string& line : mistakes_) out << "    " << line << "\n";
}

// -- HTML -------------------------------------------------------------------------------------------------------------

namespace {

const char* const kPageStart = R"(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Circuit match report</title>
<style>
:root{--bg:#fafaf8;--card:#fff;--fg:#1b1d20;--dim:#5d6166;--line:#dcddd9;
 --same:#14663a;--function:#6b3fa0;--likely:#1a569a;--review:#865500;--none:#5d6166}
@media (prefers-color-scheme:dark){:root{--bg:#141517;--card:#1c1e21;--fg:#e9e9e6;--dim:#a3a7ac;--line:#34373b;
 --same:#74d19a;--function:#c4a3f0;--likely:#86b9f3;--review:#e6b75f;--none:#a3a7ac}}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--fg);font:16px/1.5 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif}
main{max-width:1040px;margin:0 auto;padding:28px 16px 72px}
h1{font-size:1.6rem;margin:0 0 4px}h2{font-size:1.25rem;margin:40px 0 12px}
h3{font-size:1.02rem;margin:0;padding:10px 14px;border-bottom:1px solid var(--line)}
h4{font-size:.85rem;margin:14px 0 4px;color:var(--dim);font-weight:600}
p{margin:4px 0}.dim,small{color:var(--dim);font-weight:400}
code,.n{font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;font-size:.88em;overflow-wrap:anywhere}
.key{list-style:none;padding:0;margin:16px 0}.key li{margin:6px 0}
.s{font-weight:650;white-space:nowrap}.same{color:var(--same)}.function{color:var(--function)}
.likely{color:var(--likely)}.review{color:var(--review)}.none{color:var(--none)}
.ex{background:var(--card);border:1px solid var(--line);border-radius:8px;margin:14px 0;overflow:hidden}
.ex>p{padding:9px 14px}
details+details{border-top:1px solid var(--line)}
summary{cursor:pointer;padding:9px 14px;display:grid;
 grid-template-columns:.8em 3em minmax(8em,1fr) minmax(13em,1.3fr) 2fr;gap:2px 12px;align-items:baseline}
summary::-webkit-details-marker{display:none}summary:hover{background:var(--bg)}
summary::before{content:"\25B8";color:var(--dim)}details[open]>summary::before{content:"\25BE"}
summary:focus-visible{outline:2px solid var(--likely);outline-offset:-2px}
.v{text-align:right;font-variant-numeric:tabular-nums}.body{padding:0 14px 14px 14px}
.body ul{margin:4px 0;padding-left:20px}.pairs{display:flex;flex-wrap:wrap;gap:2px 22px}
.wrap{overflow-x:auto;background:var(--card);border:1px solid var(--line);border-radius:8px}
table{border-collapse:collapse;width:100%;font-size:.93rem}
th,td{text-align:left;padding:7px 12px;border-top:1px solid var(--line);vertical-align:top;white-space:nowrap}
th{border-top:0;color:var(--dim);font-weight:600}td.v,th.v{text-align:right}
input{font:inherit;padding:8px 12px;width:100%;max-width:360px;margin:0 0 12px;border:1px solid var(--line);
 border-radius:6px;background:var(--card);color:var(--fg)}
@media (max-width:640px){summary{grid-template-columns:.8em 3em 1fr}summary .d,summary .t{grid-column:3}}
</style></head><body><main>
)";

const char* const kPageEnd = R"(<script>
document.getElementById('find').addEventListener('input',function(){var q=this.value.toLowerCase();
document.querySelectorAll('#cand tr').forEach(function(r){r.hidden=r.textContent.toLowerCase().indexOf(q)<0})});
</script></main></body></html>
)";

std::string escaped(const std::string& text) {
  std::string out;
  for (const char c : text) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      default: out += c;
    }
  }
  return out;
}

std::string badge(Status status, const std::string& text) {
  static constexpr const char* kStyle[] = {"same", "function", "likely", "review", "none"};
  return std::string("<b class=\"s ") + kStyle[static_cast<std::size_t>(status)] + "\">" + text + "</b>";
}

using Pairs = std::vector<std::pair<std::string, std::string>>;

void write_pairs(std::ostream& out, const char* title, const Pairs& pairs) {
  if (pairs.empty()) return;
  out << "<h4>" << title << "</h4><div class=\"pairs n\">";
  for (const auto& [x, y] : pairs) out << "<span>" << escaped(x) << " = " << escaped(y) << "</span>";
  out << "</div>\n";
}

void write_list(std::ostream& out, const char* title, const std::vector<std::string>& items) {
  if (items.empty()) return;
  out << "<h4>" << title << "</h4><ul>";
  for (const std::string& x : items) out << "<li>" << escaped(x) << "</li>";
  out << "</ul>\n";
}

void write_hit(std::ostream& out, const Summary::Example& example, const Summary::Hit& hit) {
  const Match& m = hit.match;
  out << "<details><summary><span class=\"v\">" << fixed(m.score, 1) << "</span><code>" << escaped(hit.candidate)
      << "</code><span class=\"t\">" << (hit.best_example.empty() ? badge(hit.status, to_text(hit.status)) + " " : "")
      << title(m) << "</span><span class=\"d dim\">" << escaped(remark(hit)) << "</span></summary><div class=\"body\">\n<p class=\"dim\">" << percent(m.coverage) << "% of the example found, "
      << percent(m.purity) << "% of the candidate explained"
      << (m.size_agreement < 0 ? "" : ", device sizes agree to " + percent(m.size_agreement) + "%") << "</p>\n";
  const auto texts = [](const std::vector<DeviceGroup>& groups) {
    std::vector<std::string> list;
    for (const DeviceGroup& g : groups) list.push_back(text_of(g));
    return list;
  };
  write_list(out, "Notes", m.notes);
  write_pairs(out, "Pins that do the same: example = candidate", m.pins);
  write_list(out, "Extra in the candidate", texts(m.extra));
  write_list(out, "Missing in the candidate", texts(m.missing));
  write_list(out, "Connected differently", m.rewired);
  Pairs ports, inner, devices;
  for (const auto& p : m.nets) {
    const bool port = std::find(example.ports.begin(), example.ports.end(), p.first) != example.ports.end();
    (port ? ports : inner).push_back(p);
  }
  for (const auto& [x, y] : m.devices) devices.emplace_back(x.label(), y.label());
  write_pairs(out, "Ports: example = candidate", ports);
  write_pairs(out, "Internal nets", inner);
  write_pairs(out, "Devices: example = candidate", devices);
  out << "</div></details>\n";
}

}  // namespace

void write_html(const std::string& path, const Summary& summary) {
  std::ofstream out = open_output(path);
  const std::string& types = summary.types();
  const std::string only = types.empty() ? "" : ". Only these types of matches are listed: " + types;
  const char* const how = types.empty() ? "reaches the minimum score" : "matches in this way";
  out << kPageStart << "<h1>Circuit match report</h1><p class=\"dim\">" << summary.candidates()
      << " candidates compared with " << summary.examples().size() << " examples" << only << "</p>\n<ul class=\"key\">\n";
  for (const Status s : kAllStatuses) {
    const bool is_other = s == Status::no_match && !types.empty();
    out << "<li>" << badge(s, std::to_string(summary.count(s)) + " " + to_text(s)) << " &nbsp;"
        << (is_other ? "no match of these types" : meaning(s)) << "</li>\n";
  }
  out << "</ul>\n<h2>Best candidates for each example</h2><p class=\"dim\">Score 100 means the same circuit. It is the "
         "average of two shares: how much of the example's wiring is found in the candidate, and how much of the "
         "candidate's wiring the example explains. Open a row for the evidence.</p>\n";
  for (const Summary::Example& e : summary.examples()) {
    out << "<section class=\"ex\"><h3>" << escaped(e.name) << " <small>" << e.devices << " devices</small></h3>\n";
    if (e.hits.empty()) out << "<p class=\"dim\">No candidate " << how << ".</p>\n";
    for (const Summary::Hit& h : e.hits) write_hit(out, e, h);
    if (e.more > 0) out << "<p class=\"dim\">" << e.more << " more candidates match it. --top sets how many are shown.</p>\n";
    out << "</section>\n";
  }
  out << "<h2>Best example for each candidate</h2>\n";
  if (!types.empty() && summary.rows().size() < Summary::kMostRows) {
    out << "<p class=\"dim\">The other " << summary.count(Status::no_match) << " do not match in this way.</p>\n";
  } else if (summary.rows().size() < summary.candidates()) {
    out << "<p class=\"dim\">Only the first " << summary.rows().size() << " candidates that match something are listed.</p>\n";
  }
  out << "<label class=\"dim\" for=\"find\">Filter</label><br><input id=\"find\" placeholder=\"name, status or verdict\">"
         "<div class=\"wrap\"><table><thead><tr><th>Candidate</th><th>Status</th><th>Best example</th>"
         "<th class=\"v\">Score</th><th>Verdict</th><th>Runner-up</th><th class=\"v\">Devices</th></tr></thead>"
         "<tbody id=\"cand\">\n";
  for (const Summary::Row& r : summary.rows()) {
    out << "<tr><td><code>" << escaped(r.candidate) << "</code></td><td>" << badge(r.status, to_text(r.status)) << "</td><td>"
        << escaped(r.example) << "</td><td class=\"v\">" << r.score << "</td><td>" << r.verdict << "</td><td class=\"dim\">"
        << escaped(r.second) << "</td><td class=\"v\">" << r.devices << "</td></tr>\n";
  }
  out << "</tbody></table></div>\n" << kPageEnd;
  if (!out.flush()) throw std::runtime_error("cannot write " + path);
}
