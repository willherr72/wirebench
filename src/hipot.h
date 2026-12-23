#pragma once
#include <QCoreApplication>
#include <QVariantMap>

// A document always starts with a parsed WIRE-only file. Edits are restricted
// to the six DC fields shared by the header and the Standard Settings profile.
class HipotProgram {
    Q_DECLARE_TR_FUNCTIONS(HipotProgram)
  public:
    bool parse(const QByteArray &bytes);
    QString edit(const HipotProgram &original, const QVariantMap &values);
    QStringList changesFrom(const HipotProgram &original) const;
    bool readOnly() const { return info.value("readOnly", true).toBool(); }
    const QByteArray &bytes() const { return data; }
    QVariantMap view() const { return info; }

  private:
    QByteArray data;
    QVariantMap info;
};
