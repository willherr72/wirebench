#pragma once
#include <QCoreApplication>
#include <QVariantMap>
#include <optional>

// A draft always starts with a parsed WIRE-only file. Wire order and physical
// pin names are independent of the connected groups derived from those wires.
class HipotProgram {
    Q_DECLARE_TR_FUNCTIONS(HipotProgram)
  public:
    bool parse(const QByteArray &bytes);
    struct Edits {
        QVariantMap settings, names;
        std::optional<QStringList> wires;
    };
    QString edit(const HipotProgram &original, const Edits &edits);
    QStringList netChangesFrom(const HipotProgram &original) const;
    QStringList changesFrom(const HipotProgram &original) const;
    bool readOnly() const { return info.value("readOnly", true).toBool(); }
    const QByteArray &bytes() const { return data; }
    QVariantMap view() const { return info; }

  private:
    QByteArray data;
    QVariantMap info;
};
