#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <unordered_set>
#include <utility>

#include "sgm/netlist_db.h"
#include "spice_cells.h"

namespace fs = std::filesystem;

const char* const SpiceCells::kReader =
    "SPICE files are read by netlist-db, by the rules of HSPICE. Each file is a netlist of its own: it finds the cells\n"
    "of other files if it includes them, or with --lib.\n";

namespace {

std::string real_path(const std::string& path) {
  std::error_code error;
  const fs::path real = fs::weakly_canonical(path, error);
  return error ? path : real.string();
}

/// A file that has been parsed, together with others.
struct File {
  std::shared_ptr<const spice::Deck> deck;
  std::size_t top;  // its place among the top files of the deck
  std::once_flag once;
  std::unique_ptr<const spice::Netlist> netlist;

  const spice::Netlist& get() {
    std::call_once(once, [this] { netlist.reset(new const spice::Netlist(spice::build_netlist(*deck, top))); });
    return *netlist;
  }
};

}  // namespace

struct SpiceCells::State {
  State(const sgm::SpiceOptions& options, const std::vector<std::string>& library, int most_threads)
      : reader(options, library), threads(static_cast<unsigned>(std::max(most_threads, 0))) {}

  /// Parses some more files. What they include is read once for all of them, such as the models of a PDK.
  void parse_more() {
    std::vector<std::string> some;
    for (std::uintmax_t bytes = 0; next_file < files.size() && some.size() < 1000 && bytes < 32'000'000; ++next_file) {
      std::error_code error;
      const std::uintmax_t size = fs::file_size(files[next_file], error);
      bytes += error ? 0 : size;
      some.push_back(files[next_file]);
    }
    spice::ParseOptions options;
    options.threads = threads;
    deck = std::make_shared<const spice::Deck>(spice::parse_deck(some, options));
    next_top = 0;
  }

  /// Is an included file new? One that many files include is only looked at once.
  bool is_new(const std::string& path) { return paths.insert(path).second && known.insert(real_path(path)).second; }

  const sgm::NetlistDbReader reader;
  const unsigned threads;
  std::vector<std::string> files;
  std::size_t next_file = 0;
  std::unordered_set<std::string> known, paths;  // files that were given or included
  std::shared_ptr<const spice::Deck> deck;
  std::size_t next_top = 0;
  std::shared_ptr<File> file;
  std::vector<sgm::NetlistDbReader::Cell> cells;  // of this file
  std::size_t next_cell = 0;
};

SpiceCells::SpiceCells(const std::vector<std::string>& files, const std::vector<std::string>& library,
                       const sgm::SpiceOptions& options, int threads)
    : state_(std::make_unique<State>(options, library, threads)) {
  for (const std::string& file : files) {
    if (!std::ifstream(file)) throw std::runtime_error("cannot read " + file);
    if (state_->known.insert(real_path(file)).second) state_->files.push_back(file);
  }
}

SpiceCells::~SpiceCells() = default;

std::optional<SpiceCells::Item> SpiceCells::next() {
  State& s = *state_;
  while (s.next_cell == s.cells.size()) {
    if (s.deck == nullptr || s.next_top == s.deck->top_files.size()) {
      if (s.next_file == s.files.size()) return {};
      s.parse_more();
    }
    s.file = std::make_shared<File>();
    s.file->deck = s.deck;
    s.file->top = s.next_top++;
    s.cells = s.reader.cells(*s.deck, s.file->top, [&s](const std::string& path) { return s.is_new(path); });
    s.next_cell = 0;
  }
  const sgm::NetlistDbReader::Cell& cell = s.cells[s.next_cell++];
  return Item{cell, [&s, file = s.file, cell] { return s.reader.flatten(file->get(), cell); }};
}

std::vector<std::string> SpiceCells::notes() const { return state_->reader.notes(); }
std::vector<std::string> SpiceCells::undefined() const { return state_->reader.undefined(); }
