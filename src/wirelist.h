#pragma once

#include "wirenets.h"
#include <QCoreApplication>
#include <QVariantMap>
#include <optional>

// Standalone 4200 Series wirelist. Only numbered nets and LABELS can change.
class Wirelist {
    Q_DECLARE_TR_FUNCTIONS(Wirelist)
  public:
    QString parse(const QByteArray &input);
    QString edit(const Wirelist &original, const QVariantMap &updates,
                 const std::optional<QStringList> &rows = std::nullopt);
    const WireNets &nets() const { return connections; }
    const QByteArray &bytes() const { return data; }
    const QVariantMap &names() const { return labels; }
    QVariantMap view(const Wirelist &original) const;
    static bool validLabel(const QString &name);

  private:
    WireNets connections;
    QByteArray data;
    QVariantMap labels;
    QStringList points;
    QMap<QString, int> assignments;
    int header = -1, insertAt = -1;
};
