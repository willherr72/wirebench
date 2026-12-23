#pragma once

#include <QCoreApplication>
#include <QVariantMap>

// Standalone 4200 Series wirelist. Keep everything outside LABELS opaque.
class Wirelist {
    Q_DECLARE_TR_FUNCTIONS(Wirelist)
  public:
    QString parse(const QByteArray &input);
    QString edit(const Wirelist &original, const QVariantMap &updates);
    const QByteArray &bytes() const { return data; }
    const QVariantMap &names() const { return labels; }
    QVariantMap view(const Wirelist &original) const;
    static bool validLabel(const QString &name);

  private:
    QByteArray data;
    QVariantMap labels;
    QStringList points;
    QMap<QString, int> assignments;
    int header = -1, insertAt = -1;
};
