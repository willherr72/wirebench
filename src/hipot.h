#pragma once
#include <QVariantMap>

// Return display data only. The high-voltage format has no serializer.
QVariantMap inspectHipot(QByteArray bytes);
