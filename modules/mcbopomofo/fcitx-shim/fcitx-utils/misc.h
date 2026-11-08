// fcitx's startProcess for McBopomofo's engine built for gcin
#pragma once
#include <string>
#include <vector>

namespace fcitx {
void startProcess(const std::vector<std::string> &args, const std::string &workingDirectory = {});
}
