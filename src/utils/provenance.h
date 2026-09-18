// Copyright 2026 Google LLC
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#ifndef COEVOLUTION_UTILS_PROVENANCE_H_
#define COEVOLUTION_UTILS_PROVENANCE_H_

#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace coevolution {
namespace utils {

// Writes the sidecar that records how a results CSV was produced.
//
// Every CSV under results/ is accompanied by <name>.meta.json, and the plotting
// scripts refuse to render a panel whose sidecar is missing. A figure that
// cannot state the scale it was produced at is indistinguishable from one
// produced at the scale of the paper, which is the confusion this whole format
// exists to prevent.
class Provenance {
 public:
  Provenance(const std::string& binary, int argc, char* argv[]) {
    Set("binary", binary);
    std::string command;
    for (int i = 0; i < argc; ++i) {
      command += (i ? " " : "");
      command += argv[i];
    }
    Set("argv", command);
#ifdef COEVOLUTION_GIT_SHA
    Set("git_sha", COEVOLUTION_GIT_SHA);
#endif
  }

  void Set(const std::string& key, const std::string& value) {
    strings_[key] = value;
  }
  void Set(const std::string& key, long long value) { numbers_[key] = value; }
  void Set(const std::string& key, double value) { reals_[key] = value; }
  void SetBool(const std::string& key, bool value) { bools_[key] = value; }

  // Writes <csv_path minus .csv>.meta.json next to the CSV it describes.
  bool WriteFor(const std::string& csv_path) const {
    std::string stem = csv_path;
    const std::string suffix = ".csv";
    if (stem.size() > suffix.size() &&
        stem.compare(stem.size() - suffix.size(), suffix.size(), suffix) == 0) {
      stem.resize(stem.size() - suffix.size());
    }
    std::ofstream out(stem + ".meta.json");
    if (!out.is_open()) return false;

    out << "{\n";
    bool first = true;
    for (const auto& kv : strings_) {
      Comma(out, &first);
      out << "  \"" << kv.first << "\": \"" << Escape(kv.second) << "\"";
    }
    for (const auto& kv : numbers_) {
      Comma(out, &first);
      out << "  \"" << kv.first << "\": " << kv.second;
    }
    for (const auto& kv : reals_) {
      Comma(out, &first);
      out << "  \"" << kv.first << "\": " << kv.second;
    }
    for (const auto& kv : bools_) {
      Comma(out, &first);
      out << "  \"" << kv.first << "\": " << (kv.second ? "true" : "false");
    }
    out << "\n}\n";
    return true;
  }

 private:
  static void Comma(std::ofstream& out, bool* first) {
    if (!*first) out << ",\n";
    *first = false;
  }

  static std::string Escape(const std::string& value) {
    std::string escaped;
    escaped.reserve(value.size());
    for (char c : value) {
      if (c == '"' || c == '\\') escaped += '\\';
      escaped += c;
    }
    return escaped;
  }

  std::map<std::string, std::string> strings_;
  std::map<std::string, long long> numbers_;
  std::map<std::string, double> reals_;
  std::map<std::string, bool> bools_;
};

}  // namespace utils
}  // namespace coevolution

#endif  // COEVOLUTION_UTILS_PROVENANCE_H_
