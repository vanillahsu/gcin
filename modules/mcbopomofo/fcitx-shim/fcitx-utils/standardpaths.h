// fcitx's data paths for McBopomofo's engine built for gcin: the tables gcin
// installs, and McBopomofo's directory under ~/.gcin.
#pragma once
#include <string>

namespace fcitx {
enum class StandardPathsType { PkgData };

class StandardPaths {
 public:
  static const StandardPaths &global();
  std::string locate(StandardPathsType type, const std::string &path) const;
  std::string userDirectory(StandardPathsType type) const;
};

// the API before fcitx 5.1.13, which PathCompat.h uses with USE_LEGACY_FCITX5_API_STANDARDPATH
class StandardPath {
 public:
  enum class Type { PkgData };
  static const StandardPath &global();
  std::string locate(Type type, const std::string &path) const;
  std::string userDirectory(Type type) const;
};
}  // namespace fcitx
