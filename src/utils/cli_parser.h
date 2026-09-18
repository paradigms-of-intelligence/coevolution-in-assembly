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

#ifndef COEVOLUTION_UTILS_CLI_PARSER_H_
#define COEVOLUTION_UTILS_CLI_PARSER_H_

#include <cctype>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace coevolution {
namespace utils {

// Option specification for formatted help output.
struct CliOption {
  std::string flag;
  std::string description;
  std::string default_value;

  CliOption(std::string f, std::string d, std::string def = "")
      : flag(std::move(f)),
        description(std::move(d)),
        default_value(std::move(def)) {}
};

// Header-only, zero-dependency command line argument parser.
class CliParser {
 public:
  CliParser() = default;

  CliParser(int argc, char* argv[]) {
    Parse(argc, const_cast<const char* const*>(argv));
  }

  CliParser(int argc, const char* const argv[]) { Parse(argc, argv); }

  // Parses command-line arguments.
  void Parse(int argc, const char* const argv[]) {
    if (argc > 0 && argv != nullptr) {
      program_name_ = argv[0];
    }
    for (int i = 1; i < argc; ++i) {
      std::string arg = argv[i];
      if (arg.empty()) continue;

      if (arg == "--help" || arg == "-h") {
        has_help_ = true;
        flags_["help"] = "true";
        flags_["h"] = "true";
        continue;
      }

      if (arg.rfind("--", 0) == 0) {
        std::string content = arg.substr(2);
        size_t eq_pos = content.find('=');
        if (eq_pos != std::string::npos) {
          std::string key = content.substr(0, eq_pos);
          std::string val = content.substr(eq_pos + 1);
          flags_[key] = val;
        } else {
          // Treat a following token as this flag's value unless it looks like
          // another flag. A leading '-' followed by a digit or '.' is a
          // negative number, not a flag, so --seed -1 stays expressible.
          if (i + 1 < argc && IsValueToken(argv[i + 1])) {
            flags_[content] = argv[i + 1];
            ++i;
          } else {
            flags_[content] = "true";
          }
        }
      } else if (arg.rfind("-", 0) == 0 && arg.size() > 1) {
        std::string content = arg.substr(1);
        size_t eq_pos = content.find('=');
        if (eq_pos != std::string::npos) {
          std::string key = content.substr(0, eq_pos);
          std::string val = content.substr(eq_pos + 1);
          flags_[key] = val;
        } else {
          // Treat a following token as this flag's value unless it looks like
          // another flag. A leading '-' followed by a digit or '.' is a
          // negative number, not a flag, so --seed -1 stays expressible.
          if (i + 1 < argc && IsValueToken(argv[i + 1])) {
            flags_[content] = argv[i + 1];
            ++i;
          } else {
            flags_[content] = "true";
          }
        }
      } else {
        positional_args_.push_back(arg);
      }
    }
  }

  // True when a token should be consumed as a value rather than read as the
  // next flag.
  static bool IsValueToken(const char* tok) {
    if (tok == nullptr || tok[0] == '\0') return true;
    if (tok[0] != '-') return true;
    return std::isdigit(static_cast<unsigned char>(tok[1])) || tok[1] == '.';
  }

  // Reports a bad flag value and exits. Never returns.
  [[noreturn]] static void Fail(const std::string& name,
                                const std::string& value,
                                const std::string& reason) {
    std::cerr << "error: value \"" << value << "\" for --" << name << " "
              << reason << "\n";
    std::exit(2);
  }

  // Parses a "HxW" dimension string such as "512x1024". Returns false when
  // the string is not two positive integers separated by 'x'.
  static bool ParseSize(const std::string& value, int* height, int* width) {
    size_t x = value.find('x');
    if (x == std::string::npos || x == 0 || x + 1 >= value.size()) {
      return false;
    }
    std::istringstream h_stream(value.substr(0, x));
    std::istringstream w_stream(value.substr(x + 1));
    char leftover;
    if (!(h_stream >> *height) || (h_stream >> leftover)) return false;
    if (!(w_stream >> *width) || (w_stream >> leftover)) return false;
    return *height > 0 && *width > 0;
  }

  // Rejects a negative count where only zero or more makes sense.
  static void RequireNonNegative(const std::string& name, long long value) {
    if (value < 0) {
      std::cerr << "error: --" << name << " must be >= 0, got " << value
                << "\n";
      std::exit(2);
    }
  }

  // Rejects a non-positive count where at least one is required.
  static void RequirePositive(const std::string& name, long long value) {
    if (value < 1) {
      std::cerr << "error: --" << name << " must be >= 1, got " << value
                << "\n";
      std::exit(2);
    }
  }

  // Checks if a flag was passed.
  bool Has(const std::string& name) const {
    return flags_.find(name) != flags_.end();
  }

  // Returns boolean status of a flag.
  bool GetFlag(const std::string& name, bool default_val = false) const {
    auto it = flags_.find(name);
    if (it == flags_.end()) return default_val;
    std::string v = it->second;
    for (char& c : v) {
      c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    if (v == "true" || v == "1" || v == "yes" || v == "on" || v.empty()) {
      return true;
    }
    if (v == "false" || v == "0" || v == "no" || v == "off") {
      return false;
    }
    // Anything else used to be silently treated as true, so --disable_ldir
    // banana turned the flag on and the run looked entirely normal.
    Fail(name, it->second,
         "is not a boolean (expected true/false, 1/0, yes/no, on/off)");
    return default_val;
  }

  // Returns parsed value for a flag, or default_val if absent.
  //
  // A value that is present but unparseable is a fatal error rather than a
  // silent fall back to the default: these binaries reproduce published
  // figures, and quietly running with a different parameter than the one
  // the user typed is the worst available outcome.
  template <typename T>
  T Get(const std::string& name, const T& default_val) const {
    auto it = flags_.find(name);
    if (it == flags_.end()) return default_val;
    // istringstream would wrap a negative value into an unsigned type, so
    // --seed -1 must be rejected rather than silently become 2^64-1.
    if (std::is_unsigned<T>::value && !it->second.empty() &&
        it->second[0] == '-') {
      Fail(name, it->second, "must not be negative");
    }
    std::istringstream iss(it->second);
    T val;
    if (!(iss >> val)) {
      Fail(name, it->second, "could not be parsed as a number");
    }
    // Reject trailing garbage, so --epochs 10x does not silently become 10.
    char leftover;
    if (iss >> leftover) {
      Fail(name, it->second, "has trailing characters after the value");
    }
    return val;
  }

  // Specialization for std::string.
  std::string Get(const std::string& name,
                  const std::string& default_val) const {
    auto it = flags_.find(name);
    if (it == flags_.end()) return default_val;
    return it->second;
  }

  // Specialization for const char*.
  std::string Get(const std::string& name, const char* default_val) const {
    return Get(name, std::string(default_val));
  }

  // Specialization for bool.
  bool Get(const std::string& name, bool default_val) const {
    return GetFlag(name, default_val);
  }

  // Returns true if -h or --help was specified.
  bool HelpRequested() const { return has_help_ || Has("help") || Has("h"); }

  // Extracts the flag name from a help-table entry such as
  // "--penalty_coeff <float>" or "--mode".
  static std::string FlagKey(const std::string& flag) {
    size_t start = flag.find_first_not_of('-');
    if (start == std::string::npos) return "";
    size_t end = flag.find_first_of(" \t=<", start);
    return flag.substr(start, end == std::string::npos ? end : end - start);
  }

  // Exits if any flag on the command line is not one this binary declares.
  // A misspelled flag used to be ignored in silence, so the run proceeded with
  // the default and reported success while measuring something else entirely.
  void RequireKnown(const std::vector<CliOption>& options) const {
    for (const auto& entry : flags_) {
      if (entry.first == "help" || entry.first == "h") continue;
      bool known = false;
      for (const auto& opt : options) {
        if (FlagKey(opt.flag) == entry.first) {
          known = true;
          break;
        }
      }
      if (!known) {
        std::cerr << "error: unknown flag --" << entry.first
                  << "\nrun with --help to list the accepted flags\n";
        std::exit(2);
      }
    }
  }

  // Validates the command line against the declared options, then prints help
  // if it was requested. Returns true when the caller should exit.
  bool HandleOptions(const std::string& description,
                     const std::vector<CliOption>& options,
                     bool force_help = false) const {
    RequireKnown(options);
    if (HelpRequested() || force_help) {
      PrintHelp(description, options);
      return true;
    }
    return false;
  }

  // Prints formatted help message with options list.
  void PrintHelp(
      const std::string& description,
      const std::vector<std::pair<std::string, std::string>>& options) const {
    std::cout << "Usage: " << program_name_ << " [options]\n\n";
    if (!description.empty()) {
      std::cout << description << "\n\n";
    }
    std::cout << "Options:\n";
    std::cout << "  -h, --help                          Show this help message "
                 "and exit\n";
    for (const auto& opt : options) {
      std::cout << "  " << opt.first;
      if (opt.first.length() < 34) {
        std::cout << std::string(34 - opt.first.length(), ' ');
      } else {
        std::cout << "\n                                    ";
      }
      std::cout << opt.second << "\n";
    }
    std::cout << std::endl;
  }

  // Overload for CliOption list.
  void PrintHelp(const std::string& description,
                 const std::vector<CliOption>& options) const {
    std::vector<std::pair<std::string, std::string>> opts;
    opts.reserve(options.size());
    for (const auto& o : options) {
      std::string desc_str = o.description;
      if (!o.default_value.empty()) {
        desc_str += " (default: " + o.default_value + ")";
      }
      opts.emplace_back(o.flag, desc_str);
    }
    PrintHelp(description, opts);
  }

  // Positional non-flag arguments.
  const std::vector<std::string>& PositionalArgs() const {
    return positional_args_;
  }

  const std::string& ProgramName() const { return program_name_; }

 private:
  std::string program_name_ = "program";
  bool has_help_ = false;
  std::map<std::string, std::string> flags_;
  std::vector<std::string> positional_args_;
};

}  // namespace utils
}  // namespace coevolution

#endif  // COEVOLUTION_UTILS_CLI_PARSER_H_
