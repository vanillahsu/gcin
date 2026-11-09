// McBopomofo's settings, which gcin-tools' setup window writes to
// ~/.gcin/config/mcbopomofo.json and the module reads. The keyboard and the
// selection keys are gcin's phonetic ones.
#ifndef MCBOPOMOFO_CONF_H
#define MCBOPOMOFO_CONF_H

#include <glib.h>

#include "mcbopomofo-core.h"

#define MCBOPOMOFO_CONF "mcbopomofo.json"

// newly allocated
char *mcbopomofo_conf_path();

// McBopomofo's defaults where the file or a key is missing
void mcbopomofo_conf_load(McbOptions *options);
gboolean mcbopomofo_conf_save(const McbOptions *options);

#endif
