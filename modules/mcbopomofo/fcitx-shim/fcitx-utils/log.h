// Stands in for fcitx's logging when McBopomofo's engine is built for gcin:
// each statement writes one line to stderr.
#pragma once
#include <iostream>
#include <sstream>

namespace gcin_mcbopomofo {
struct LogLine {
  std::ostringstream text;
  explicit LogLine(const char *level) { text << "gcin mcbopomofo " << level << ": "; }
  ~LogLine() { std::cerr << text.str() << std::endl; }
  template <class T> LogLine &operator<<(const T &value) {
    text << value;
    return *this;
  }
};
}  // namespace gcin_mcbopomofo

#define FCITX_DECLARE_LOG_CATEGORY(name) struct name##_declared
#define FCITX_DEFINE_LOG_CATEGORY(name, description) struct name##_defined
#define FCITX_LOGC(category, level) ::gcin_mcbopomofo::LogLine(#level)
