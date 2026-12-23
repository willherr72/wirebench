#pragma once

#include <QCoreApplication>
#include <QVariantMap>

struct NameSource {
    Q_DECLARE_TR_FUNCTIONS(NameSource)
  public:
    // Reading names does not require a supported electrical test template.
    static QVariantMap read(const QString &path);
};
