#include <stdio.h>
#include "gcin-qt6.h"
#include "../util.h"

QGcinPlatformInputContext *QGcinPlatformInputContextPlugin::create(const QString& system, const QStringList& paramList)
{
    Q_UNUSED(paramList);
    dbg("QGcinPlatformInputContextPlugin::create()\n");

    if (system.compare(QStringLiteral("gcin"), Qt::CaseInsensitive) == 0)
        return new QGcinPlatformInputContext;
    return nullptr;
}
