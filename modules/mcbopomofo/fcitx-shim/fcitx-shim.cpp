// The fcitx functions McBopomofo's engine calls, for gcin.
#include <fcitx-utils/misc.h>
#include <fcitx-utils/standardpaths.h>
#include <spawn.h>
#include <unistd.h>

#include "../mcbopomofo-core.h"

extern char **environ;

namespace gcin_mcbopomofo {
// set by mcb_new
std::string data_dir, user_dir;
}  // namespace gcin_mcbopomofo

namespace fcitx {

// for the add phrase hook and dictionary services, which gcin leaves off; a
// program is started without a shell, and nothing waits for it
void startProcess(const std::vector<std::string> &args, const std::string &workingDirectory) {
  if (args.empty())
    return;
  std::vector<char *> argv;
  for (auto &a : args)
    argv.push_back(const_cast<char *>(a.c_str()));
  argv.push_back(nullptr);
  (void)workingDirectory;
  pid_t pid;
  posix_spawnp(&pid, argv[0], nullptr, nullptr, argv.data(), environ);
}

static std::string locate_data(const std::string &path) {
  std::string full = gcin_mcbopomofo::data_dir + "/" + path;
  return access(full.c_str(), R_OK) == 0 ? full : std::string();
}

const StandardPaths &StandardPaths::global() {
  static StandardPaths paths;
  return paths;
}

std::string StandardPaths::locate(StandardPathsType, const std::string &path) const {
  return locate_data(path);
}

std::string StandardPaths::userDirectory(StandardPathsType) const {
  return gcin_mcbopomofo::user_dir;
}

const StandardPath &StandardPath::global() {
  static StandardPath paths;
  return paths;
}

std::string StandardPath::locate(Type, const std::string &path) const {
  return locate_data(path);
}

std::string StandardPath::userDirectory(Type) const {
  return gcin_mcbopomofo::user_dir;
}

}  // namespace fcitx
