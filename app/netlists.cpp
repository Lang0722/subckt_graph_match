#include "netlists.h"

#include <algorithm>
#include <filesystem>
#include <initializer_list>
#include <stdexcept>
#include <utility>

#include "text.h"

namespace fs = std::filesystem;

namespace {

bool has_extension(const fs::path& path, std::initializer_list<const char*> known) {
  const std::string own = sgm::lower(path.extension().string());
  return std::any_of(known.begin(), known.end(), [&](const char* e) { return own == e; });
}

bool is_json(const fs::path& path) { return has_extension(path, {".json", ".jsonl", ".ndjson"}); }

/// In a folder, only files with the extension of a netlist count.
std::vector<std::string> collect(const std::vector<std::string>& paths) {
  std::vector<std::string> files;
  for (const std::string& path : paths) {
    if (!fs::is_directory(path)) {
      files.push_back(path);
      continue;
    }
    const auto first = static_cast<std::ptrdiff_t>(files.size());
    for (const fs::directory_entry& entry :
         fs::recursive_directory_iterator(path, fs::directory_options::follow_directory_symlink)) {
      if (entry.is_regular_file() &&
          (is_json(entry.path()) ||
           has_extension(entry.path(), {".sp", ".spi", ".spice", ".cir", ".ckt", ".net", ".cdl", ".sub", ".subckt",
                                        ".inc", ".hsp", ".hspice", ".txt"}))) {
        files.push_back(entry.path().string());
      }
    }
    std::sort(files.begin() + first, files.end());
  }
  return files;
}

}  // namespace

Netlists::Netlists(const std::vector<std::string>& paths, const std::vector<std::string>& library,
                   const sgm::SpiceOptions& options, bool top_only)
    : spice_(std::make_unique<sgm::SpiceReader>(options)), top_only_(top_only) {
  const std::vector<std::string> files = collect(paths);
  if (files.empty()) throw std::runtime_error("no netlist files in " + (paths.empty() ? "" : paths.front()));
  for (const std::string& file : files) {
    if (is_json(file)) {
      json_files_.push_back(file);
    } else {
      spice_->read_file(file);
    }
  }
  wanted_ = spice_->cells().size();
  if (wanted_ > 0) {
    for (const std::string& file : collect(library)) spice_->read_file(file);
  }
  cells_ = spice_->cells();
}

std::function<sgm::Circuit()> Netlists::next() {
  while (next_cell_ < wanted_) {
    const std::size_t number = next_cell_++;
    const sgm::SpiceReader::Cell& cell = cells_[number];
    if (cell.wrapper) continue;
    if (top_only_ && (cell.called || cell.included)) {
      only_called_.push_back(cell.name);
      continue;
    }
    return [this, number]() -> sgm::Circuit {
      try {
        return spice_->flatten(number);
      } catch (const std::length_error& e) {
        problem(cells_[number].name, e.what());
        return {cells_[number].name, cells_[number].source, {}, {}};
      }
    };
  }
  std::string text;
  while (stream_ != nullptr || next_file_ < json_files_.size()) {
    if (stream_ == nullptr) {
      json_ = std::ifstream(json_files_[next_file_], std::ios::binary);
      if (!json_) throw std::runtime_error("cannot read " + json_files_[next_file_]);
      ++next_file_;
      stream_ = std::make_unique<sgm::JsonStream>(json_);
      number_ = 0;
    }
    const std::string& file = json_files_[next_file_ - 1];
    bool found = false;
    try {
      found = stream_->next(text);
    } catch (const std::runtime_error& e) {
      throw std::runtime_error(file + ", after circuit " + std::to_string(number_) + ": " + e.what());
    }
    if (!found) {
      stream_ = nullptr;
      continue;
    }
    ++number_;
    std::string place = file + ":" + std::to_string(number_);
    return [this, text = std::move(text), place = std::move(place)]() -> sgm::Circuit {
      sgm::Circuit c;
      try {
        c = sgm::circuit_from_json(text);
      } catch (const std::runtime_error& e) {
        problem(place, e.what());
      }
      if (c.name.empty()) c.name = place;
      if (c.source.empty()) c.source = place;
      return c;
    };
  }
  return nullptr;
}

void Netlists::problem(const std::string& circuit, const char* what) {
  const std::lock_guard<std::mutex> lock(mutex_);
  problems_.push_back(circuit + ": " + what);
}

std::vector<std::string> Netlists::problems() const {
  const std::lock_guard<std::mutex> lock(mutex_);
  return problems_;
}

std::vector<std::string> Netlists::notes() const {
  std::vector<std::string> out;
  if (!only_called_.empty()) {
    std::string names;
    for (std::size_t i = 0; i < std::min<std::size_t>(only_called_.size(), 12); ++i) names += " " + only_called_[i];
    out.push_back("used as cells, not as examples (--all-examples to include them):" + names +
                  (only_called_.size() > 12 ? " ..." : ""));
  }
  const std::vector<std::string> more = spice_->notes();
  out.insert(out.end(), more.begin(), more.end());
  return out;
}

std::vector<std::string> Netlists::undefined() const { return spice_->undefined(); }
