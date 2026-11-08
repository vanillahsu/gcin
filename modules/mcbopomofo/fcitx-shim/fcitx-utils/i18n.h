// fcitx's _() for McBopomofo's engine built for gcin
#pragma once
#include <libintl.h>
#include <string>

inline std::string _(const char *text) { return dgettext("gcin", text); }
