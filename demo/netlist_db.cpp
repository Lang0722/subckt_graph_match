// How to compare netlists that netlist-db has read, in your own program:
//
//     netlist_db EXAMPLES.sp CANDIDATES.sp...
//
// Every circuit in the first file is an example, and those in the other files are the candidates.
#include <cstdio>
#include <deque>
#include <exception>
#include <string>
#include <unordered_set>
#include <vector>

#include "sgm/matcher.h"
#include "sgm/netlist_db.h"

int run(const std::vector<std::string>& files) {
  // All files are parsed together, on all cores. What several of them include is read once.
  const spice::Deck deck = spice::parse_deck(files);
  const sgm::NetlistDbReader reader;  // can take options, and files with cells that the netlists call but do not define

  sgm::Matcher matcher;
  const spice::Netlist examples = spice::build_netlist(deck, 0);
  for (const auto& cell : reader.cells(deck, 0)) {
    if (!cell.called && !cell.wrapper) matcher.add_example(reader.flatten(examples, cell));
  }

  struct Candidate {
    const spice::Netlist& netlist;
    sgm::NetlistDbReader::Cell cell;
  };
  std::vector<Candidate> candidates;
  std::deque<spice::Netlist> netlists;  // a netlist must stay where it is
  std::unordered_set<std::string> seen;
  const auto is_new = [&seen](const std::string& included) { return seen.insert(included).second; };
  for (std::size_t file = 1; file < files.size(); ++file) {
    netlists.push_back(spice::build_netlist(deck, file));
    for (const auto& cell : reader.cells(deck, file, is_new)) {  // takes the cells of an included file only once
      if (!cell.wrapper) candidates.push_back({netlists.back(), cell});  // a wrapper is a transistor of the PDK
    }
  }

  // They are flattened and compared on all cores, and never all of them in memory at once.
  std::size_t next = 0;
  matcher.match_stream(
      [&]() -> sgm::Matcher::Loader {
        if (next == candidates.size()) return nullptr;  // the end
        return [&reader, &c = candidates[next++]] { return reader.flatten(c.netlist, c.cell); };
      },
      [](sgm::Result&& r) {
        std::printf("%-12s %s", r.candidate.c_str(), to_text(r.status));
        if (!r.matches.empty()) std::printf(", %s %s", to_text(r.matches[0].verdict), r.matches[0].name.c_str());
        std::printf("\n");
      });
  for (const std::string& note : reader.notes()) std::fprintf(stderr, "%s\n", note.c_str());
  return 0;
}

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: netlist_db EXAMPLES.sp CANDIDATES.sp...\n");
    return 2;
  }
  try {
    return run({argv + 1, argv + argc});
  } catch (const std::exception& e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
  }
}
