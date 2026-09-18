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

#ifndef COEVOLUTION_UTILS_CSV_WRITER_H_
#define COEVOLUTION_UTILS_CSV_WRITER_H_

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace coevolution {
namespace utils {

// Header-only CSV writer for scalar and string rows. Not thread-safe; the
// experiment drivers write rows from a single thread.
class CsvWriter {
 public:
  CsvWriter() = default;

  explicit CsvWriter(const std::string& filepath,
                     const std::vector<std::string>& headers = {}) {
    Open(filepath, headers);
  }

  ~CsvWriter() { Close(); }

  // Opens the target CSV file, creates parent directories if needed, and
  // writes optional headers.
  bool Open(const std::string& filepath,
            const std::vector<std::string>& headers = {}) {
    if (out_.is_open()) {
      out_.close();
    }

    std::filesystem::path p(filepath);
    if (p.has_parent_path()) {
      std::error_code ec;
      std::filesystem::create_directories(p.parent_path(), ec);
    }

    out_.open(filepath, std::ios::out | std::ios::trunc);
    if (!out_.is_open()) {
      std::cerr << "CsvWriter: Error opening file " << filepath << std::endl;
      return false;
    }

    if (!headers.empty()) {
      for (size_t i = 0; i < headers.size(); ++i) {
        out_ << headers[i] << (i + 1 < headers.size() ? "," : "\n");
      }
      out_.flush();
    }
    return true;
  }

  void Close() {
    if (out_.is_open()) {
      out_.flush();
      out_.close();
    }
  }

  // Writes a single row from scalar and string arguments.
  template <typename... Args>
  void WriteRow(const Args&... args) {
    if (!out_.is_open()) return;
    size_t index = 0;
    auto write_value = [this, &index](const auto& value) {
      out_ << value;
      if (++index < sizeof...(Args)) {
        out_ << ",";
      }
    };
    (write_value(args), ...);
    out_ << "\n";
    out_.flush();
  }

 private:
  std::ofstream out_;
};

}  // namespace utils
}  // namespace coevolution

#endif  // COEVOLUTION_UTILS_CSV_WRITER_H_
